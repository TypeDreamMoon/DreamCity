#Requires -Version 7.0
<#
.SYNOPSIS
    Creates or refreshes the DreamCity test host: the minimal Unreal project DreamCity is developed and
    tested in, with the PCGEx fork next to it in Plugins\.

.DESCRIPTION
    DreamCity depends on a fork of PCGEx, a large plugin no working project should have to carry just to
    build DreamCity. The host is a project of its own: Plugins\DreamCity is this repository (or a worktree
    of it) and Plugins\PCGExtendedToolkit is a clone of the fork, pinned by Tools\TestHost\pcgex.json.

    The script is idempotent. Run it again at any time and it only reports.

      1. Checks, before touching anything: git is on PATH, the host root is not on drive C, the engine
         the template names exists.
      2. Plugins\DreamCity: when the script runs from inside <Root>\Plugins\DreamCity there is nothing to
         do. Otherwise the folder must be a worktree of this repository, or it is created with
         "git worktree add" on -Branch.
      3. Plugins\PCGExtendedToolkit: cloned from the pinned URL and checked out at the pinned commit
         when missing. An existing checkout is never reset or switched; if its origin or its commit
         differs from the pin, that is reported.
      4. Copies Template\ into the root. A missing file is written; a file whose content matches is left
         alone (line endings and a byte-order mark do not count); a file that differs is listed and kept,
         unless -Force, which backs it up next to itself (<name>.bak-<timestamp>) and replaces it.
      5. Writes <Root>\.dreamcity-testhost.json, only when something in it changed.
      6. Prints the commands that build the host and run the tests.

.PARAMETER Root
    The host project directory. Defaults to the project this script sits in when it runs from
    <Root>\Plugins\DreamCity\Tools\TestHost; otherwise it must be given. Must not be on drive C.

.PARAMETER Branch
    Only used when Plugins\DreamCity has to be created as a worktree: the branch to check out there.

.PARAMETER EngineRoot
    The engine directory. By default it is looked up from the template .uproject's EngineAssociation as
    Tools\dcc.ps1 looks it up: a source build's GUID as registered, or an installed engine's version ("5.8") as
    the launcher installed it.

.PARAMETER Force
    Replace template files that differ from the template, keeping a backup of each.

.NOTES
    Exit codes:
      0  the host matches the template and every check passed;
      1  a check failed; the failure is printed, and nothing after the failing step was done;
      2  the host is usable but does not match: files differ and were kept (no -Force), the PCGEx
         checkout is not at the pinned commit, or -WhatIf found something it would have written.
#>
[CmdletBinding(SupportsShouldProcess = $true)]
param(
    [string] $Root = '',
    [string] $Branch = '',
    [string] $EngineRoot = '',
    [switch] $Force
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'
# git's exit code is checked by hand after every call; it must not become an exception.
$PSNativeCommandUseErrorActionPreference = $false

# Bump whenever anything under Template\ changes, so a host records which template it was made from.
$TemplateVersion = 34
$ProjectFileName = 'DreamCityTestHost.uproject'
$MetadataFileName = '.dreamcity-testhost.json'
$MinimumFreeGigabytes = 20

$Pending = 0

function Write-Step([string] $Message) { Write-Host ''; Write-Host "== $Message" }
function Write-Info([string] $Message) { Write-Host "   $Message" }
function Stop-WithFailure([string[]] $Messages) {
    foreach ($Message in $Messages) { [Console]::Error.WriteLine("ERROR: $Message") }
    exit 1
}

function ConvertTo-NormalPath([string] $Path) {
    if ([string]::IsNullOrWhiteSpace($Path)) { return '' }
    $Full = [System.IO.Path]::GetFullPath($Path.Trim().Replace('/', '\'))
    $Trimmed = $Full.TrimEnd('\')
    if ($Trimmed.Length -eq 2 -and $Trimmed[1] -eq ':') { return $Trimmed + '\' }
    return $Trimmed
}

function Test-SamePath([string] $A, [string] $B) {
    return [string]::Equals((ConvertTo-NormalPath $A), (ConvertTo-NormalPath $B), [System.StringComparison]::OrdinalIgnoreCase)
}

function Resolve-PhysicalPath([string] $Path) {
    # Follows links and junctions along the path, so the drive that comes back is the one the bytes
    # really land on. A part that does not exist yet is appended as it is.
    $Full = ConvertTo-NormalPath $Path
    $PathRoot = [System.IO.Path]::GetPathRoot($Full)
    $Current = $PathRoot
    $Parts = @($Full.Substring($PathRoot.Length).Split('\', [System.StringSplitOptions]::RemoveEmptyEntries))
    for ($Index = 0; $Index -lt $Parts.Count; $Index++) {
        $Candidate = Join-Path $Current $Parts[$Index]
        $Item = Get-Item -LiteralPath $Candidate -Force -ErrorAction SilentlyContinue
        if ($null -eq $Item) {
            return ConvertTo-NormalPath (Join-Path $Current (($Parts[$Index..($Parts.Count - 1)]) -join '\'))
        }
        $Hops = 0
        while ($null -ne $Item -and $Item.LinkType -and $Hops -lt 16) {
            $Target = @($Item.Target)[0]
            if ([string]::IsNullOrWhiteSpace($Target)) { break }
            if (-not [System.IO.Path]::IsPathRooted($Target)) { $Target = Join-Path (Split-Path -Parent $Candidate) $Target }
            $Candidate = ConvertTo-NormalPath $Target
            $Item = Get-Item -LiteralPath $Candidate -Force -ErrorAction SilentlyContinue
            $Hops++
        }
        $Current = $Candidate
    }
    return ConvertTo-NormalPath $Current
}

function Get-DriveName([string] $Path) {
    return ([System.IO.Path]::GetPathRoot((ConvertTo-NormalPath $Path))).TrimEnd('\').ToUpperInvariant()
}

function Invoke-Git {
    param([Parameter(Mandatory)] [string] $WorkingDirectory, [Parameter(Mandatory)] [string[]] $Arguments, [switch] $AllowFailure)
    $Previous = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        $Output = & git -C $WorkingDirectory @Arguments 2>&1
        $ExitCode = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = $Previous }
    $Text = (@($Output) | Where-Object { $null -ne $_ } | ForEach-Object { $_.ToString() }) -join "`n"
    if ($ExitCode -ne 0 -and -not $AllowFailure) {
        throw "git $($Arguments -join ' ') (in $WorkingDirectory) failed with exit code $ExitCode.`n$Text"
    }
    return [pscustomobject]@{ ExitCode = $ExitCode; Output = $Text.Trim() }
}

function Get-HeadName([string] $Directory) {
    # symbolic-ref also answers on a branch with no commit yet, where rev-parse HEAD fails.
    $Symbolic = Invoke-Git -WorkingDirectory $Directory -Arguments @('symbolic-ref', '--quiet', '--short', 'HEAD') -AllowFailure
    if ($Symbolic.ExitCode -eq 0) { return $Symbolic.Output }
    return 'a detached HEAD at ' + (Invoke-Git -WorkingDirectory $Directory -Arguments @('rev-parse', '--short', 'HEAD')).Output
}

function ConvertTo-ComparableText([byte[]] $Bytes) {
    return [System.Text.Encoding]::UTF8.GetString($Bytes).TrimStart([char]0xFEFF).Replace("`r`n", "`n")
}

function Get-FirstDifference([string] $Existing, [string] $Wanted) {
    $A = $Existing -split "`n"; $B = $Wanted -split "`n"
    for ($Index = 0; $Index -lt [Math]::Max($A.Count, $B.Count); $Index++) {
        $Left = if ($Index -lt $A.Count) { $A[$Index] } else { '<end of file>' }
        $Right = if ($Index -lt $B.Count) { $B[$Index] } else { '<end of file>' }
        if ($Left -cne $Right) { return "line $($Index + 1)" }
    }
    return 'no line differs'
}

# ------------------------------------------------------------------------------------------ preflight

Write-Step 'Checking before changing anything'

$TemplateDirectory = Join-Path $PSScriptRoot 'Template'
$TemplateProject = Join-Path $TemplateDirectory $ProjectFileName
$PinPath = Join-Path $PSScriptRoot 'pcgex.json'
$RepoTop = ConvertTo-NormalPath (Join-Path $PSScriptRoot '..\..')

if (-not (Get-Command git -CommandType Application -ErrorAction SilentlyContinue)) { Stop-WithFailure @('git is not on PATH.') }
if (-not (Test-Path -LiteralPath $TemplateProject -PathType Leaf)) { Stop-WithFailure @("The template is missing: $TemplateProject") }
if (-not (Test-Path -LiteralPath $PinPath -PathType Leaf)) { Stop-WithFailure @("The PCGEx pin is missing: $PinPath") }
$Pin = Get-Content -LiteralPath $PinPath -Raw | ConvertFrom-Json

if ([string]::IsNullOrWhiteSpace($Root)) {
    # <Root>\Plugins\DreamCity\Tools\TestHost: the repository's parent is Plugins, and its parent the host.
    $PluginsDirectory = Split-Path -Parent $RepoTop
    if ((Split-Path -Leaf $RepoTop) -ne 'DreamCity' -or (Split-Path -Leaf $PluginsDirectory) -ne 'Plugins') {
        Stop-WithFailure @("This repository is not at <Root>\Plugins\DreamCity ($RepoTop); pass -Root.")
    }
    $Root = Split-Path -Parent $PluginsDirectory
}
$Root = ConvertTo-NormalPath $Root
$DreamCityPath = Join-Path $Root 'Plugins\DreamCity'
$PCGExPath = Join-Path $Root 'Plugins\PCGExtendedToolkit'
Write-Info "Host root:  $Root"
Write-Info "Repository: $RepoTop"

$RootPhysical = Resolve-PhysicalPath $Root
if ((Get-DriveName $Root) -eq 'C:' -or (Get-DriveName $RootPhysical) -eq 'C:') {
    Stop-WithFailure @("The host root must not be on drive C ($Root -> $RootPhysical). Pass -Root on another drive.")
}
if (Test-Path -LiteralPath $Root -PathType Container) {
    $Other = @(Get-ChildItem -LiteralPath $Root -Filter '*.uproject' -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -ne $ProjectFileName })
    if ($Other.Count -gt 0) { Stop-WithFailure @("$Root already holds another project ($($Other[0].Name)).") }
}

$EngineAssociation = [string](Get-Content -LiteralPath $TemplateProject -Raw | ConvertFrom-Json).EngineAssociation
if ([string]::IsNullOrWhiteSpace($EngineRoot)) {
    # As Tools\dcc.ps1 finds it: a source build is registered under its GUID; an installed engine ("5.8") is where the
    # launcher put it, or else where its installer recorded it.
    try {
        $EngineRoot = (Get-ItemProperty -LiteralPath 'HKCU:\Software\Epic Games\Unreal Engine\Builds' -Name $EngineAssociation -ErrorAction Stop).$EngineAssociation
    }
    catch { $EngineRoot = '' }
    $Launcher = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if ([string]::IsNullOrWhiteSpace($EngineRoot) -and (Test-Path -LiteralPath $Launcher)) {
        $Installed = (Get-Content -LiteralPath $Launcher -Raw | ConvertFrom-Json).InstallationList |
            Where-Object { $_.AppName -eq "UE_$EngineAssociation" -and (Test-Path -LiteralPath $_.InstallLocation) } | Select-Object -First 1
        if ($Installed) { $EngineRoot = [string]$Installed.InstallLocation }
    }
    if ([string]::IsNullOrWhiteSpace($EngineRoot)) {
        try {
            $EngineRoot = (Get-ItemProperty -LiteralPath "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$EngineAssociation" -Name InstalledDirectory -ErrorAction Stop).InstalledDirectory
        }
        catch { $EngineRoot = '' }
    }
    if ([string]::IsNullOrWhiteSpace($EngineRoot)) { Stop-WithFailure @("EngineAssociation '$EngineAssociation' is not registered on this machine. Pass -EngineRoot.") }
}
$EngineRoot = ConvertTo-NormalPath $EngineRoot
if (-not (Test-Path -LiteralPath (Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat') -PathType Leaf)) {
    Stop-WithFailure @("No engine at $EngineRoot. Pass -EngineRoot.")
}
Write-Info "Engine:     $EngineRoot"

try {
    $Drive = [System.IO.DriveInfo]::new((Get-DriveName $RootPhysical))
    $Free = [Math]::Round($Drive.AvailableFreeSpace / 1GB, 1)
    Write-Info "Free space on $($Drive.Name): $Free GB"
    if ($Free -lt $MinimumFreeGigabytes) { Write-Warning "Only $Free GB free; the first build compiles all of PCGEx and needs several." }
}
catch { Write-Info 'Could not read the free space.' }

# ------------------------------------------------------------------------------------------ DreamCity

Write-Step 'Plugins\DreamCity'

$RepoCommon = ConvertTo-NormalPath (Invoke-Git -WorkingDirectory $RepoTop -Arguments @('rev-parse', '--path-format=absolute', '--git-common-dir')).Output
if (Test-SamePath $DreamCityPath $RepoTop) {
    $Head = Get-HeadName $RepoTop
    Write-Info "This repository itself, on $Head."
}
elseif (Test-Path -LiteralPath $DreamCityPath) {
    $Common = Invoke-Git -WorkingDirectory $DreamCityPath -Arguments @('rev-parse', '--path-format=absolute', '--git-common-dir') -AllowFailure
    if ($Common.ExitCode -ne 0 -or -not (Test-SamePath $Common.Output $RepoCommon)) {
        Stop-WithFailure @("$DreamCityPath exists but is not a worktree of $RepoTop. It is left as it is.")
    }
    $Head = Get-HeadName $DreamCityPath
    Write-Info "Existing worktree, on $Head."
}
else {
    if ([string]::IsNullOrWhiteSpace($Branch)) {
        Stop-WithFailure @("$DreamCityPath does not exist. Pass -Branch to create it as a worktree of $RepoTop.")
    }
    $Pending++
    if ($PSCmdlet.ShouldProcess($DreamCityPath, "git worktree add (branch $Branch)")) {
        New-Item -ItemType Directory -Path (Split-Path -Parent $DreamCityPath) -Force | Out-Null
        $Added = Invoke-Git -WorkingDirectory $RepoTop -Arguments @('worktree', 'add', $DreamCityPath, $Branch) -AllowFailure
        if ($Added.ExitCode -ne 0) { Stop-WithFailure @('git worktree add failed:', $Added.Output) }
        $Pending--
        Write-Info "Created the worktree on $Branch."
    }
}

# ------------------------------------------------------------------------------------------ PCGEx

Write-Step 'Plugins\PCGExtendedToolkit'

$PCGExCommit = ''
if (-not (Test-Path -LiteralPath $PCGExPath)) {
    $Pending++
    if ($PSCmdlet.ShouldProcess($PCGExPath, "git clone $($Pin.url) at $($Pin.commit)")) {
        New-Item -ItemType Directory -Path (Split-Path -Parent $PCGExPath) -Force | Out-Null
        $Cloned = Invoke-Git -WorkingDirectory (Split-Path -Parent $PCGExPath) -Arguments @('clone', '--branch', $Pin.branch, $Pin.url, $PCGExPath) -AllowFailure
        if ($Cloned.ExitCode -ne 0) { Stop-WithFailure @('git clone failed:', $Cloned.Output) }
        # The branch is moved to the pinned commit: the fork may be ahead of what DreamCity was tested with.
        Invoke-Git -WorkingDirectory $PCGExPath -Arguments @('checkout', '-B', $Pin.branch, $Pin.commit) | Out-Null
        Invoke-Git -WorkingDirectory $PCGExPath -Arguments @('remote', 'add', 'upstream', $Pin.upstream) | Out-Null
        Invoke-Git -WorkingDirectory $PCGExPath -Arguments @('remote', 'set-url', '--push', 'upstream', 'DISABLED') | Out-Null
        $Pending--
        Write-Info "Cloned at $($Pin.commit.Substring(0, 9)); upstream added fetch-only."
    }
}
if (Test-Path -LiteralPath $PCGExPath) {
    $Origin = Invoke-Git -WorkingDirectory $PCGExPath -Arguments @('remote', 'get-url', 'origin') -AllowFailure
    if ($Origin.ExitCode -ne 0) { Stop-WithFailure @("$PCGExPath exists but is not a git clone. It is left as it is.") }
    if ($Origin.Output.TrimEnd('/') -ne ([string]$Pin.url).TrimEnd('/')) {
        Write-Warning "origin of $PCGExPath is $($Origin.Output), not the pinned $($Pin.url)."
        $Pending++
    }
    $PCGExCommit = (Invoke-Git -WorkingDirectory $PCGExPath -Arguments @('rev-parse', 'HEAD')).Output
    if ($PCGExCommit -ne $Pin.commit) {
        Write-Warning "PCGEx is at $($PCGExCommit.Substring(0, 9)), the pin is $($Pin.commit.Substring(0, 9)). Left as it is; move it yourself, or update Tools\TestHost\pcgex.json after a green run."
        $Pending++
    }
    else { Write-Info "At the pinned commit $($Pin.commit.Substring(0, 9))." }
    $Dirty = (Invoke-Git -WorkingDirectory $PCGExPath -Arguments @('status', '--porcelain')).Output
    if ($Dirty) { Write-Info "It has $(@($Dirty -split "`n").Count) uncommitted change(s)." }
}

# ------------------------------------------------------------------------------------------ template

Write-Step 'Project files from the template'

$Stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$Kept = 0
foreach ($File in @(Get-ChildItem -LiteralPath $TemplateDirectory -Recurse -File | Sort-Object FullName)) {
    $Relative = [System.IO.Path]::GetRelativePath($TemplateDirectory, $File.FullName)
    $Destination = Join-Path $Root $Relative
    $Wanted = [System.IO.File]::ReadAllBytes($File.FullName)
    if (-not (Test-Path -LiteralPath $Destination -PathType Leaf)) {
        $Pending++
        if ($PSCmdlet.ShouldProcess($Destination, 'Create from the template')) {
            New-Item -ItemType Directory -Path (Split-Path -Parent $Destination) -Force | Out-Null
            [System.IO.File]::WriteAllBytes($Destination, $Wanted)
            $Pending--
        }
        Write-Info "created:   $Relative"
        continue
    }
    $Existing = ConvertTo-ComparableText ([System.IO.File]::ReadAllBytes($Destination))
    $Target = ConvertTo-ComparableText $Wanted
    if ($Existing -ceq $Target) { Write-Info "unchanged: $Relative"; continue }
    $Where = Get-FirstDifference $Existing $Target
    if ($Force) {
        $Pending++
        if ($PSCmdlet.ShouldProcess($Destination, "Replace (differs at $Where), keeping $([System.IO.Path]::GetFileName($Destination)).bak-$Stamp")) {
            Copy-Item -LiteralPath $Destination -Destination "$Destination.bak-$Stamp" -Force
            [System.IO.File]::WriteAllBytes($Destination, $Wanted)
            $Pending--
        }
        Write-Info "replaced:  $Relative (differed at $Where)"
    }
    else {
        $Pending++
        $Kept++
        Write-Info "DIFFERS, kept as it is: $Relative (at $Where)"
    }
}
if ($Kept -gt 0) { Write-Warning "$Kept file(s) differ from the template and were left alone. Run again with -Force to replace them." }

# ------------------------------------------------------------------------------------------ metadata

Write-Step "Host metadata ($MetadataFileName)"

$MetadataPath = Join-Path $Root $MetadataFileName
$Metadata = [ordered]@{
    schema            = 1
    templateVersion   = $TemplateVersion
    dreamCityPath     = $DreamCityPath
    gitCommonDir      = $RepoCommon
    pcgexPath         = $PCGExPath
    pcgexUrl          = [string]$Pin.url
    pcgexPinnedCommit = [string]$Pin.commit
    engineAssociation = $EngineAssociation
    engineRoot        = $EngineRoot
    createdBy         = 'Plugins/DreamCity/Tools/TestHost/New-DreamCityTestHost.ps1'
}
$Json = ($Metadata | ConvertTo-Json -Depth 3) + "`n"
$Current = if (Test-Path -LiteralPath $MetadataPath -PathType Leaf) { [System.IO.File]::ReadAllText($MetadataPath) } else { '' }
if ($Current.Replace("`r`n", "`n") -ceq $Json) { Write-Info 'Unchanged.' }
else {
    $Pending++
    if ($PSCmdlet.ShouldProcess($MetadataPath, 'Write the host metadata')) {
        New-Item -ItemType Directory -Path $Root -Force | Out-Null
        [System.IO.File]::WriteAllText($MetadataPath, $Json, [System.Text.UTF8Encoding]::new($false))
        $Pending--
        Write-Info "Written (template version $TemplateVersion)."
    }
}

# ------------------------------------------------------------------------------------------ next

Write-Step 'Next'
$Dcc = Join-Path $DreamCityPath 'Tools\dcc.ps1'
Write-Info 'Build the host, then run the tests in it:'
Write-Info "  pwsh -NoProfile -File `"$Dcc`" build"
Write-Info "  pwsh -NoProfile -File `"$Dcc`" test"
Write-Info 'The first build compiles all of PCGEx (about forty modules) and DreamCity; engine modules are reused as they are.'

if ($Pending -gt 0) { exit 2 }
exit 0
