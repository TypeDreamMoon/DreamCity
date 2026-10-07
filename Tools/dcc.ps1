#Requires -Version 7.0
<#
.SYNOPSIS
    Headless driver for DreamCity: build the host, run the automation tests and compile cities without opening the
    editor.

.DESCRIPTION
    Commands
      build   build the host's editor target (the host module, DreamCity, the PCGEx fork)
      test    run the DreamCity automation tests headlessly (-nullrhi) and print the verdict
      compile compile a city (-City), bake it into an asset under the project's /Game and into a map;
              -Preview only lets the city actor draw it, -HLOD builds the map's HLODs afterwards
      kitmeshes
              make the library's kit meshes and materials again, into the plugin's Content

    The project is found by walking up from -Project or from this script (which lives in
    <Host>\Plugins\DreamCity\Tools); the engine comes from the .uproject's EngineAssociation.

    build passes -NoEngineChanges: the host shares the engine's build products, and a build that would
    have to rebuild an engine module stops before its first action and lists what it would have
    written, instead of rebuilding modules other projects use. Pass -AllowEngineChanges to let it.

    Every command refuses to run while an editor has the host project open: a build would fail to
    replace the loaded plugin DLLs, and a second editor on the same project fights the first.

.EXAMPLE
    pwsh -NoProfile -File Tools\dcc.ps1 build

.EXAMPLE
    pwsh -NoProfile -File Tools\dcc.ps1 test -Filter DreamCity.Smoke

.EXAMPLE
    pwsh -NoProfile -File Tools\dcc.ps1 compile -City @dreamcity/cities/Island

.EXAMPLE
    pwsh -NoProfile -File Tools\dcc.ps1 kitmeshes
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidateSet('build', 'test', 'compile', 'kitmeshes')]
    [string] $Command,

    # test: automation test filter (default: every DreamCity test).
    [string] $Filter = 'DreamCity',

    # compile: the .dct, relative to the project, or a package ("@dreamcity/cities/Island").
    [string] $City,

    # compile: the asset and the map to write, /Game/... (default /Game/DreamCity/<city> and <asset>_Map).
    [string] $Asset,
    [string] $Map,

    # compile: draw the city with the city actor only, instead of baking it into cells.
    [switch] $Preview,

    # compile: build the map's HLODs once the city is baked into it.
    [switch] $HLOD,

    # Path to the .uproject. Omitted = the host this script sits in.
    [string] $Project,

    # build: allow the build to rebuild engine modules.
    [switch] $AllowEngineChanges,

    # Print the raw output instead of the filtered view.
    [switch] $Raw
)

Set-StrictMode -Version 3.0
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $false

# ---------------------------------------------------------------- project and engine

function Find-Project([string] $Start) {
    $Directory = (Resolve-Path $Start).Path
    if (Test-Path $Directory -PathType Leaf) {
        if ($Directory.EndsWith('.uproject')) { return $Directory }
        $Directory = Split-Path -Parent $Directory
    }
    while ($Directory) {
        $Found = Get-ChildItem -LiteralPath $Directory -Filter '*.uproject' -File -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($Found) { return $Found.FullName }
        $Parent = Split-Path -Parent $Directory
        if (-not $Parent -or $Parent -eq $Directory) { break }
        $Directory = $Parent
    }
    throw "No .uproject found above '$Start'. Pass -Project."
}

$UProject = if ($Project) { Find-Project $Project } else { Find-Project $PSScriptRoot }
$ProjectDirectory = Split-Path -Parent $UProject
$ProjectName = [System.IO.Path]::GetFileNameWithoutExtension($UProject)

$Association = (Get-Content -LiteralPath $UProject -Raw | ConvertFrom-Json).EngineAssociation
$EngineRoot = $null
try { $EngineRoot = (Get-ItemProperty -LiteralPath 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -Name $Association -ErrorAction Stop).$Association } catch { }
if (-not $EngineRoot) { throw "EngineAssociation '$Association' is not registered on this machine." }
$BuildBatch = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$EditorCommand = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'

# An editor with this very project open holds the plugin DLLs; any other editor is none of our business.
$Holders = @(Get-CimInstance Win32_Process -Filter "Name LIKE 'UnrealEditor%'" -ErrorAction SilentlyContinue |
    Where-Object { $_.CommandLine -and $_.CommandLine.IndexOf($UProject, [System.StringComparison]::OrdinalIgnoreCase) -ge 0 })
if ($Holders.Count -gt 0) {
    throw "An editor has $ProjectName open (process $($Holders[0].ProcessId)). Close it first."
}

function Write-Filtered([string[]] $Lines, [string[]] $KeepPatterns) {
    if ($Raw) { $Lines | Write-Output; return }
    $Seen = @{}
    foreach ($Line in $Lines) {
        $Keep = $false
        foreach ($Pattern in $KeepPatterns) { if ($Line -match $Pattern) { $Keep = $true; break } }
        if (-not $Keep) { continue }
        $Clean = ($Line -replace '^\[[^\]]*\]\[\s*\d+\]', '').Trim()
        if ($Seen.ContainsKey($Clean)) { continue }
        $Seen[$Clean] = $true
        Write-Output $Clean
    }
}

switch ($Command) {
    'build' {
        $Target = "${ProjectName}Editor"
        $Arguments = @($Target, 'Win64', 'Development', "-Project=$UProject", '-WaitMutex', '-NoHotReloadFromIDE')
        if (-not $AllowEngineChanges) { $Arguments += '-NoEngineChanges' }
        Write-Output "Building $Target ..."
        $Started = Get-Date
        $Output = & $BuildBatch @Arguments 2>&1
        $Code = $LASTEXITCODE
        $Lines = @($Output | ForEach-Object { "$_" })
        # A refused engine change prints its header and then one engine path per line.
        Write-Filtered $Lines @(': error ', ': fatal error ', 'error LNK', 'Error:', 'ERROR:', 'would modify the following',
            ('^\s*' + [regex]::Escape($EngineRoot)), 'Result: ', 'Total execution time', 'is up to date')
        $Warnings = @($Lines | Where-Object { $_ -match ': warning ' }).Count
        Write-Output ("build exit {0}, {1} compiler warning line(s), {2:n0} s" -f $Code, $Warnings, ((Get-Date) - $Started).TotalSeconds)
        exit $Code
    }
    'test' {
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        # No Quit in ExecCmds: it would fire the moment the tests are queued. -TestExit is what makes the
        # process leave once the queue drains. The controller writes one Result={Success|Fail} line per
        # test; those counts are the verdict, the process exit code only says whether it survived.
        $Report = Join-Path $ProjectDirectory 'Saved\DreamCity\TestReport'
        $Arguments = @($UProject, "-ExecCmds=Automation RunTests $Filter", '-TestExit=Automation Test Queue Empty',
            "-ReportExportPath=$Report", '-log=DreamCityTest.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        $Output = & $EditorCommand @Arguments 2>&1
        $EditorExit = $LASTEXITCODE
        $Lines = @($Output | ForEach-Object { "$_" })
        if ($Raw) { $Lines | Write-Output }

        $Passed = @($Lines | Where-Object { $_.Contains('Result={Success}') }).Count
        $Failed = @($Lines | Where-Object { $_.Contains('Result={Fail}') }).Count
        if (-not $Raw) {
            Write-Filtered $Lines @('Result=\{Fail\}', 'LogAutomationController: Error', 'Fatal', 'Assertion failed', 'LogDreamCity: (Error|Warning)')
        }
        Write-Output ("{0} passed, {1} failed (editor exit {2}); log: {3}" -f $Passed, $Failed, $EditorExit, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityTest.log'))
        if ($Passed -eq 0 -and $Failed -eq 0) {
            Write-Warning "No test ran (editor exit $EditorExit). Check the filter, or run with -Raw to see why the editor stopped."
            exit 1
        }
        exit $Failed
    }
    'compile' {
        if (-not $City) { throw 'compile needs -City.' }
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        $Arguments = @($UProject, '-run=DreamCityCompile', "-City=$City", '-log=DreamCityCompile.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        if ($Asset) { $Arguments += "-Asset=$Asset" }
        if ($Map) { $Arguments += "-Map=$Map" }
        if ($Preview) { $Arguments += '-Preview' }
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'Fatal', 'Assertion failed')
        Write-Output ("compile exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityCompile.log'))
        if ($Code -ne 0 -or -not $HLOD) { exit $Code }

        # The map the commandlet wrote to, as it works it out, and the engine's HLOD builder on it.
        $MapPath = if ($Map) { $Map } elseif ($Asset) { "${Asset}_Map" } else { '/Game/DreamCity/{0}_Map' -f [System.IO.Path]::GetFileNameWithoutExtension(($City -split '[\\/]')[-1]) }
        $Arguments = @($UProject, $MapPath, '-run=WorldPartitionBuilderCommandlet', '-Builder=WorldPartitionHLODsBuilder',
            '-AllowCommandletRendering', '-log=DreamCityHLOD.log', '-unattended', '-nopause', '-nosplash', '-NoLiveCoding')
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('HLOD actors', 'LogWorldPartitionBuilder: Error', 'Fatal', 'Assertion failed')
        Write-Output ("hlod exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityHLOD.log'))
        exit $Code
    }
    'kitmeshes' {
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        $Arguments = @($UProject, '-run=DreamCityKitMeshes', '-log=DreamCityKitMeshes.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'Fatal', 'Assertion failed')
        Write-Output ("kitmeshes exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityKitMeshes.log'))
        exit $Code
    }
}
