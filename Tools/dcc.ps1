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
              -Preview only lets the city actor draw it, -HLOD builds the map's HLODs afterwards, -NavMesh sets
              up and builds its navigation, a chunk a cell where its cells changed (-AllNavigation: all), -FarCells the
              asset's far cells for a city grown at run time (-FarCellSize, cm); -Offline builds and
              bakes it for an offline render: tiled roofs laid tile by tile, those at an edge cut out of their meshes
      status  say whether a city's asset (-City, -Asset) is still what its sources compile to: exit 0 when it is, 2
              when a .dct, .dcg or .dck it was compiled from changed or went since the bake, its grammars were baked in
              a form this build no longer reads, or an older DreamCity saved it; with no -City, the same for every city
              asset in the project, one line each, exit 2 when any should be baked again
      verify  compile and build a city (-City), with a map's splines if -Map names one, and write nothing but a
              report: every diagnostic with its file, line and column, as JSON (-Report, by default
              Saved\DreamCity\Verify\<city>.json)
      shot    run a map in -game off screen, the camera at -Camera "X Y Z Pitch Yaw Roll" (cm, degrees), and save a
              screenshot to -Out; -Warm <seconds> only runs it that long first, so shaders compile and meshes stream
              before the shot is taken; -Exec "cmd,cmd" runs console commands first, as r.EyeAdaptation.MethodOverride 3
      kitmeshes
              make the library's kit meshes and materials again, into the plugin's Content
      graphs  make the library's PCG graphs again (/DreamCity/PCG/PCG_DreamCityBuildings), into the plugin's Content
      import-sgd
              import a shape grammar definition (-Sgd, an object path such as
              /CitySamplePCG/PCG/DataAssets/Buildings/CHA/SGD_CHA_A) as a kit (-Kit, a package such as
              @game/kits/CHA_A) and a building grammar (-Grammar, a package such as @game/grammars/CHA_A) -- a road's
              cross-section as a street profile, dressing each sidewalk or the carriageway as its slots say or -Part
              (Sidewalk or Road) says; both are compiled before they are written, and a file already there is replaced
              only with -Force
      ci      the gate: check the tools, build, run every test, compile each library city into an asset (no map), and
              fail if any step fails or a golden comparison left a .actual file behind

    The project is found by walking up from -Project or from this script (which lives in
    <Host>\Plugins\DreamCity\Tools); the engine comes from the .uproject's EngineAssociation: a source build's GUID
    as registered, or an installed engine's version ("5.8") as the launcher installed it.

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
    pwsh -NoProfile -File Tools\dcc.ps1 verify -City @dreamcity/cities/Island

.EXAMPLE
    pwsh -NoProfile -File Tools\dcc.ps1 kitmeshes

.EXAMPLE
    pwsh -NoProfile -File Tools\dcc.ps1 import-sgd -Sgd /CitySamplePCG/PCG/DataAssets/Buildings/CHA/SGD_CHA_A -Kit @game/kits/CHA_A -Grammar @game/grammars/CHA_A

.EXAMPLE
    pwsh -NoProfile -File Tools\dcc.ps1 ci
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory, Position = 0)]
    [ValidateSet('build', 'test', 'compile', 'status', 'verify', 'shot', 'kitmeshes', 'graphs', 'import-sgd', 'ci')]
    [string] $Command,

    # test: automation test filter (default: every DreamCity test).
    [string] $Filter = 'DreamCity',

    # compile: the .dct, relative to the project, or a package ("@dreamcity/cities/Island").
    [string] $City,

    # compile and status: the asset (and, compiling, the map) to write, /Game/... (default /Game/DreamCity/<city> and <asset>_Map).
    [string] $Asset,
    [string] $Map,

    # compile: draw the city with the city actor only, instead of baking it into cells.
    [switch] $Preview,

    # compile: build and bake the city for an offline render rather than a game.
    [switch] $Offline,

    # compile: build the map's HLODs once the city is baked into it.
    [switch] $HLOD,

    # compile: set the map's navigation up for the city (a partitioned navigation mesh, a chunk a cell) and build it,
    # only the chunks whose cells changed since the last build (Docs/Navigation.md); -AllNavigation builds every chunk.
    [switch] $NavMesh,
    [switch] $AllNavigation,

    # compile: make the asset's far cells once it is baked, for a city grown at run time (Docs/Runtime.md, Far cells);
    # at FarCellSize (cm) when it is given, else the size they were made at last, else 128 m.
    [switch] $FarCells,
    [double] $FarCellSize = 0,

    # compile: write the asset only, no map.
    [switch] $NoMap,

    # verify (and compile): where the JSON report goes.
    [string] $Report,

    # compile and verify: grow every lot a grammar builds with this one (the city must import it): the same lots
    # in another style. import-sgd: the grammar's package, which names its file and the grammar in it.
    [string] $Grammar,

    # import-sgd: the shape grammar definition, an object path; the kit's package; replace files already there; which part
    # of a street a road's cross-section dresses, when not as its slots say.
    [string] $Sgd,
    [string] $Kit,
    [switch] $Force,
    [ValidateSet('', 'Sidewalk', 'Road')]
    [string] $Part = '',

    # shot: where the camera stands, "X Y Z Pitch Yaw Roll"; the PNG to write; how long to run first, seconds.
    [string] $Camera,
    [string] $Out,
    [int] $Warm = 0,

    # shot: console commands to run before the camera moves, comma-separated.
    [string] $Exec,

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

# A source build is registered under its GUID; an installed engine ("5.8") is where the launcher put it, or else where
# its installer recorded it.
function Find-Engine([string] $Association) {
    try {
        $Root = (Get-ItemProperty -LiteralPath 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -Name $Association -ErrorAction Stop).$Association
        if ($Root) { return $Root }
    } catch { }
    $Launcher = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path -LiteralPath $Launcher) {
        $Installed = (Get-Content -LiteralPath $Launcher -Raw | ConvertFrom-Json).InstallationList |
            Where-Object { $_.AppName -eq "UE_$Association" -and (Test-Path -LiteralPath $_.InstallLocation) } | Select-Object -First 1
        if ($Installed) { return $Installed.InstallLocation }
    }
    try {
        $Root = (Get-ItemProperty -LiteralPath "HKLM:\SOFTWARE\EpicGames\Unreal Engine\$Association" -Name InstalledDirectory -ErrorAction Stop).InstalledDirectory
        if ($Root) { return $Root }
    } catch { }
    return $null
}

$Association = (Get-Content -LiteralPath $UProject -Raw | ConvertFrom-Json).EngineAssociation
$EngineRoot = Find-Engine $Association
if (-not $EngineRoot) { throw "EngineAssociation '$Association' is not registered on this machine." }
$BuildBatch = Join-Path $EngineRoot 'Engine\Build\BatchFiles\Build.bat'
$EditorCommand = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'

# An editor with this very project open holds the plugin DLLs; any other editor is none of our business. Where CIM
# cannot be loaded, an editor that has loaded a DLL from the project counts instead (EditorHolders.ps1).
. (Join-Path $PSScriptRoot 'EditorHolders.ps1')
$Editors = Get-DreamCityEditorHolders -UProject $UProject
foreach ($Unchecked in $Editors.Unchecked) {
    Write-Warning "Could not read the modules of editor process $Unchecked to tell whether it has $ProjectName open."
}
if ($Editors.Holders.Count -gt 0) {
    throw "An editor has $ProjectName open (process $($Editors.Holders[0])). Close it first."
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
        # No Quit in ExecCmds: it would fire the moment the tests are queued. Require the editor to survive,
        # the controller's tests to pass, and the command-line runner to confirm the whole queue completed.
        . (Join-Path $PSScriptRoot 'TestVerdict.ps1')
        $Report = Join-Path $ProjectDirectory 'Saved\DreamCity\TestReport'
        $Arguments = @($UProject, "-ExecCmds=Automation RunTests $Filter", '-TestExit=Automation Test Queue Empty',
            "-ReportExportPath=$Report", '-log=DreamCityTest.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        $Output = & $EditorCommand @Arguments 2>&1
        $EditorExit = $LASTEXITCODE
        $Lines = @($Output | ForEach-Object { "$_" })
        if ($Raw) { $Lines | Write-Output }

        $Verdict = Get-DreamCityTestVerdict -EditorExit $EditorExit -Lines $Lines
        $Passed = $Verdict.Passed
        $Failed = $Verdict.Failed
        if (-not $Raw) {
            Write-Filtered $Lines @('Result=\{Fail\}', 'LogAutomationController: Error', 'Fatal', 'Assertion failed', 'LogDreamCity: (Error|Warning)')
        }
        Write-Output ("{0} passed, {1} failed (editor exit {2}); log: {3}" -f $Passed, $Failed, $EditorExit, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityTest.log'))
        foreach ($Reason in $Verdict.Reasons) { Write-Warning $Reason }
        exit $Verdict.ExitCode
    }
    'compile' {
        if (-not $City) { throw 'compile needs -City.' }
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        $Arguments = @($UProject, '-run=DreamCityCompile', "-City=$City", '-log=DreamCityCompile.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        if ($Asset) { $Arguments += "-Asset=$Asset" }
        if ($Map) { $Arguments += "-Map=$Map" }
        if ($Preview) { $Arguments += '-Preview' }
        if ($Offline) { $Arguments += '-Offline' }
        if ($NoMap) { $Arguments += '-NoMap' }
        if ($Report) { $Arguments += "-Report=$Report" }
        if ($Grammar) { $Arguments += "-Grammar=$Grammar" }
        if ($FarCellSize -gt 0) { $Arguments += "-FarCells=$FarCellSize" } elseif ($FarCells) { $Arguments += '-FarCells' }
        if ($NavMesh) { $Arguments += '-NavMesh' }
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'Fatal', 'Assertion failed')
        Write-Output ("compile exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityCompile.log'))
        if ($Code -ne 0 -or -not ($HLOD -or $NavMesh)) { exit $Code }

        # The map the commandlet wrote to, as it works it out.
        $MapPath = if ($Map) { $Map } elseif ($Asset) { "${Asset}_Map" } else { '/Game/DreamCity/{0}_Map' -f [System.IO.Path]::GetFileNameWithoutExtension(($City -split '[\\/]')[-1]) }
        if ($NavMesh) {
            # Its navigation, by DreamCity's builder: a chunk a cell, only those whose cells changed, or all with
            # -AllNavigation (Docs/Navigation.md, Building it).
            $Arguments = @($UProject, $MapPath, '-run=WorldPartitionBuilderCommandlet', '-Builder=DreamCityNavigationBuilder',
                '-log=DreamCityNavigation.log', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
            if ($AllNavigation) { $Arguments += '-All' }
            $Output = & $EditorCommand @Arguments 2>&1
            $Code = $LASTEXITCODE
            Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'LogWorldPartitionBuilder: Error', 'Fatal', 'Assertion failed')
            Write-Output ("navigation exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityNavigation.log'))
            if ($Code -ne 0 -or -not $HLOD) { exit $Code }
        }

        # The engine's HLOD builder on it.
        $Arguments = @($UProject, $MapPath, '-run=WorldPartitionBuilderCommandlet', '-Builder=WorldPartitionHLODsBuilder',
            '-AllowCommandletRendering', '-log=DreamCityHLOD.log', '-unattended', '-nopause', '-nosplash', '-NoLiveCoding')
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('HLOD actors', 'LogWorldPartitionBuilder: Error', 'Fatal', 'Assertion failed')
        Write-Output ("hlod exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityHLOD.log'))
        exit $Code
    }
    'status' {
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        $Arguments = @($UProject, '-run=DreamCityCompile', '-Status', '-log=DreamCityStatus.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        if ($City) { $Arguments += "-City=$City" } else { $Arguments += '-All' }
        if ($Asset) { $Arguments += "-Asset=$Asset" }
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        if ($Raw) { $Output | ForEach-Object { "$_" } | Write-Output }
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'Fatal', 'Assertion failed')
        Write-Output ("status exit {0}" -f $Code)
        exit $Code
    }
    'verify' {
        if (-not $City) { throw 'verify needs -City.' }
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        $Name = [System.IO.Path]::GetFileNameWithoutExtension(($City -split '[\\/]')[-1])
        $ReportPath = if ($Report) { $Report } else { Join-Path $ProjectDirectory "Saved\DreamCity\Verify\$Name.json" }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $ReportPath) | Out-Null
        if (Test-Path -LiteralPath $ReportPath) { Remove-Item -LiteralPath $ReportPath }
        $Arguments = @($UProject, '-run=DreamCityCompile', "-City=$City", '-Verify', "-Report=$ReportPath", '-log=DreamCityVerify.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        if ($Map) { $Arguments += "-Map=$Map" } else { $Arguments += '-NoMap' }
        if ($Grammar) { $Arguments += "-Grammar=$Grammar" }
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        if ($Raw) { $Output | ForEach-Object { "$_" } | Write-Output }
        if (-not (Test-Path -LiteralPath $ReportPath)) {
            Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'Fatal', 'Assertion failed')
            Write-Output ("verify exit {0}, no report; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityVerify.log'))
            exit ([Math]::Max($Code, 1))
        }
        # The report, as a compiler prints it: errors, then warnings by how often they are said.
        $Said = Get-Content -LiteralPath $ReportPath -Raw | ConvertFrom-Json
        foreach ($Diagnostic in @($Said.diagnostics | Where-Object { $_.severity -ne 'info' } | Sort-Object { $_.severity -ne 'error' }, { -$_.count })) {
            $Where = if ($Diagnostic.file) { '{0}:{1}:{2}: ' -f $Diagnostic.file, $Diagnostic.line, $Diagnostic.column } else { '' }
            $Times = if ($Diagnostic.count -gt 1) { " (x$($Diagnostic.count))" } else { '' }
            Write-Output ("{0}{1} {2}: {3}{4}" -f $Where, $Diagnostic.severity, $Diagnostic.code, $Diagnostic.message, $Times)
        }
        $Counts = if ($Said.compiled) { ", {0} blocks, {1} lots, {2} pieces, {3} along the streets" -f $Said.blocks, $Said.lots, $Said.pieces, $Said.streetPieces } else { ', does not compile' }
        Write-Output ("verify exit {0}: {1} errors, {2} warnings{3}; report: {4}" -f $Code, $Said.errors, $Said.warnings, $Counts, $ReportPath)
        exit $Code
    }
    'shot' {
        if (-not $Map -or -not $Camera) { throw 'shot needs -Map and -Camera.' }
        if ($Warm -le 0 -and -not $Out) { throw 'shot needs -Out, or -Warm to run without one.' }
        $Game = Join-Path $EngineRoot 'Engine\Binaries\Win64\UnrealEditor.exe'
        $Shots = Join-Path $ProjectDirectory 'Saved\Screenshots'
        New-Item -ItemType Directory -Force -Path $Shots | Out-Null
        $Before = @(Get-ChildItem -LiteralPath $Shots -Recurse -Filter *.png | ForEach-Object FullName)
        $Commands = "EnableCheats,BugItGo $Camera"
        if ($Exec) { $Commands = "$Exec,$Commands" }
        if ($Warm -le 0) { $Commands += ',HighResShot 1' }
        # Far off to the right of any screen, so the window never shows on anyone's desktop.
        $Arguments = @("`"$UProject`"", $Map, '-game', '-windowed', '-ResX=1600', '-ResY=900', '-WinX=8000', '-WinY=100',
            '-unattended', '-nosplash', '-NoLiveCoding', "`"-ExecCmds=$Commands`"")
        $Process = Start-Process -FilePath $Game -ArgumentList $Arguments -PassThru
        try {
            if ($Warm -gt 0) {
                Start-Sleep -Seconds $Warm
                Write-Output "shot: ran $Map for $Warm s"
                exit 0
            }
            $Deadline = (Get-Date).AddSeconds(240)
            while ((Get-Date) -lt $Deadline) {
                Start-Sleep -Seconds 2
                $New = @(Get-ChildItem -LiteralPath $Shots -Recurse -Filter *.png | Where-Object { $Before -notcontains $_.FullName })
                if ($New.Count -gt 0) {
                    Start-Sleep -Seconds 2
                    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Out) | Out-Null
                    Copy-Item -LiteralPath $New[0].FullName -Destination $Out -Force
                    Write-Output "shot: $Out"
                    exit 0
                }
                if ($Process.HasExited) { Write-Output "shot: the game left before a screenshot (exit $($Process.ExitCode))"; exit 1 }
            }
            Write-Output 'shot: no screenshot within 240 s'
            exit 1
        }
        finally {
            # Only the process this command started.
            if (-not $Process.HasExited) { Stop-Process -Id $Process.Id -Force }
        }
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
    'graphs' {
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        $Arguments = @($UProject, '-run=DreamCityGraphs', '-log=DreamCityGraphs.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'Fatal', 'Assertion failed')
        Write-Output ("graphs exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityGraphs.log'))
        exit $Code
    }
    'import-sgd' {
        if (-not $Sgd -or -not $Kit -or -not $Grammar) { throw 'import-sgd needs -Sgd, -Kit and -Grammar.' }
        if (-not (Test-Path -LiteralPath $EditorCommand)) { throw "UnrealEditor-Cmd.exe not found at '$EditorCommand'." }
        $Arguments = @($UProject, '-run=DreamCityImportSgd', "-Sgd=$Sgd", "-Kit=$Kit", "-Grammar=$Grammar", '-log=DreamCityImportSgd.log',
            '-stdout', '-FullStdOutLogOutput', '-unattended', '-nopause', '-nosplash', '-nullrhi', '-NoLiveCoding')
        if ($Force) { $Arguments += '-Force' }
        if ($Part) { $Arguments += "-Part=$Part" }
        $Output = & $EditorCommand @Arguments 2>&1
        $Code = $LASTEXITCODE
        Write-Filtered @($Output | ForEach-Object { "$_" }) @('LogDreamCity: ', 'Fatal', 'Assertion failed')
        Write-Output ("import-sgd exit {0}; log: {1}" -f $Code, (Join-Path $ProjectDirectory 'Saved\Logs\DreamCityImportSgd.log'))
        exit $Code
    }
    'ci' {
        # Each step is this script again, so it prints and fails as it would alone; a failed build stops the rest.
        $Started = Get-Date
        Write-Output '== tool tests'
        foreach ($ToolTest in Get-ChildItem -LiteralPath (Join-Path $PSScriptRoot 'Tests') -Filter 'Test-*.ps1' -File | Sort-Object Name) {
            & pwsh -NoProfile -File $ToolTest.FullName
            if ($LASTEXITCODE -ne 0) {
                Write-Output "ci failed: tool tests, $($ToolTest.Name) (exit $LASTEXITCODE)"
                exit 1
            }
        }
        $PluginDirectory = Split-Path -Parent $PSScriptRoot
        $Steps = @(@{ Name = 'build'; Arguments = @('build') }, @{ Name = 'test'; Arguments = @('test') })
        foreach ($Dct in Get-ChildItem -LiteralPath (Join-Path $PluginDirectory 'Library\cities') -Filter '*.dct' -File) {
            $Steps += @{ Name = "compile $($Dct.BaseName)"; Arguments = @('compile', '-City', "@dreamcity/cities/$($Dct.BaseName)", '-Asset', "/Game/DreamCityCI/$($Dct.BaseName)", '-NoMap') }
        }
        $Failures = [System.Collections.Generic.List[string]]::new()
        foreach ($Step in $Steps) {
            Write-Output "== $($Step.Name)"
            & pwsh -NoProfile -File $PSCommandPath @($Step.Arguments) -Project $UProject
            if ($LASTEXITCODE -ne 0) {
                $Failures.Add("$($Step.Name) (exit $LASTEXITCODE)")
                if ($Step.Name -eq 'build') { break }
            }
        }
        # A golden that differs writes <name>.actual next to it; one left behind is a comparison nobody settled.
        foreach ($Leftover in Get-ChildItem -LiteralPath (Join-Path $PluginDirectory 'Tests') -Filter '*.actual' -File -Recurse) {
            $Failures.Add("golden differs: $($Leftover.FullName)")
        }
        $Elapsed = ((Get-Date) - $Started).TotalSeconds
        if ($Failures.Count -gt 0) {
            Write-Output ("ci failed in {0:n0} s:" -f $Elapsed)
            $Failures | ForEach-Object { Write-Output "  $_" }
            exit 1
        }
        Write-Output ("ci passed in {0:n0} s" -f $Elapsed)
        exit 0
    }
}
