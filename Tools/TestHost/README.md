# DreamCity test host

The Unreal project DreamCity is developed and tested in. It holds DreamCity and the PCGEx fork DreamCity
builds on, and nothing else.

## Why a project of its own

- **PCGEx is large.** About forty modules; no working project should have to carry it just so DreamCity
  builds. The host carries it once.
- **"The project builds" is not "the plugin builds".** The host enables DreamCity, PCGEx and the engine's
  PCG, so a dependency DreamCity forgot to declare fails here instead of being satisfied by some other
  plugin a working project happens to enable.
- **A working project's editor can stay open.** The host has its own `Binaries/` and `Intermediate/`, so it
  builds and runs tests without touching DLLs another editor has loaded.

## Layout

```
DreamCityTestHost/                        (I:\UnrealProject_Moon\DEV_58\DreamCityTestHost)
  DreamCityTestHost.uproject              from Template/
  Config/DefaultEngine.ini                from Template/
  Config/DefaultGame.ini                  from Template/
  Source/DreamCityTestHost*.Target.cs     from Template/
  Source/DreamCityTestHost/               from Template/ -- an empty primary game module
  Plugins/DreamCity/                      this repository
  Plugins/PCGExtendedToolkit/             a clone of the fork, at the commit pcgex.json pins
  .dreamcity-testhost.json                what the host was made from
```

The template lives in `Tools/TestHost/Template/`, outside the plugin's `Source/`, so UnrealBuildTool never
mistakes its `.Build.cs` or `.Target.cs` files for the plugin's own.

## Creating or checking it

```powershell
pwsh -NoProfile -File Tools\TestHost\New-DreamCityTestHost.ps1 -WhatIf   # report only
pwsh -NoProfile -File Tools\TestHost\New-DreamCityTestHost.ps1
```

Run from this repository inside a host, it needs no arguments. To make a second host elsewhere, pass
`-Root <dir>` and `-Branch <branch>`: `Plugins/DreamCity` is then created as a git worktree of this
repository. It is safe to run again at any time; exit code 0 means the host matches the template, 2 that
it is usable but differs (a file kept, PCGEx not at the pinned commit), 1 that a check failed.

- **PCGEx** is cloned from the URL in `pcgex.json` and checked out at its pinned commit, with the
  upstream repository added as a fetch-only remote. An existing checkout is never reset: if it is on
  another commit, the script says so and leaves it. Move the pin only together with a green test run.
- **Template files** that differ from the template are listed and kept; `-Force` replaces them and keeps
  each old file as `<name>.bak-<timestamp>`.

## Building and testing

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 build
pwsh -NoProfile -File Tools\dcc.ps1 test                            # every DreamCity test
pwsh -NoProfile -File Tools\dcc.ps1 test -Filter DreamCity.PCGEx     # one group
```

The editor target uses the **shared** build environment: engine modules already built are linked as they
are, and only the host module, DreamCity and PCGEx are compiled. `build` passes `-NoEngineChanges`, so a
build that would have to rebuild an engine module stops before its first action and lists the engine
files it would have written. That happens when an engine plugin nobody built recently is out of date:
the first host build found `PCGGeometryScriptInterop` (which PCGEx's topology module needs) older than the
engine's shared PCH. `build -AllowEngineChanges` rebuilds such a module once; it rewrote the engine's
module manifests but kept their BuildId, so no other project on the engine had to rebuild.

`test` runs the editor headlessly (`-nullrhi`). It succeeds only when the editor exits with code 0, at least one
controller result is `Success`, every result succeeds, and the automation runner's final queue-completion summary
accounts for every result. A crash after a passing test, an incomplete run, or a filter matching no tests fails.
The startup echo of `-TestExit` does not count as completion. The full log is `Saved/Logs/DreamCityTest.log` and the
report goes to `Saved/DreamCity/TestReport`. Every command refuses to run while an editor has the host project open:
one whose command line names the `.uproject`, found through CIM (`Win32_Process`). Where CIM cannot be loaded -- a
shell without access to WMI's native client makes `Get-CimInstance` throw -- one that has loaded a DLL from inside
the host's directory counts instead; an editor whose modules cannot be read is warned about, not taken for either.

The verdict parser and the editor check have regression checks that need only PowerShell 7, with no host project or
engine:

```powershell
pwsh -NoProfile -File Tools\Tests\Test-DccTestVerdict.ps1
pwsh -NoProfile -File Tools\Tests\Test-DccEditorHolders.ps1
```

`dcc.ps1 ci` runs every `Tools\Tests\Test-*.ps1` before building the host.

Never build the game target (`DreamCityTestHost`) casually: a game target against a source engine is
monolithic, which compiles the whole engine into this project.

## The derived data cache

The host has no derived-data-cache configuration: on this engine the cache is the machine-wide local Zen
store, shared by every project. `Config/DefaultEngine.ini` copies DevTest's renderer and shader-format
settings verbatim because they feed the shader cache keys; change one and the first launch with a real
RHI compiles every shader again.
