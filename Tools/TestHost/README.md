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
DreamCityTestHost/                        (<host>, anywhere outside this repository)
  DreamCityTestHost.uproject              from Template/
  Config/DefaultEngine.ini                from Template/
  Config/DefaultGame.ini                  from Template/
  Source/DreamCityTestHost*.Target.cs     from Template/
  Source/DreamCityTestHost/               from Template/ -- the primary game module: the smoke run, the shot tour,
                                          the host's commandlets and its play-in-editor test
  Plugins/DreamCity/                      this repository
  Plugins/PCGExtendedToolkit/             a clone of the fork, at the commit pcgex.json pins
  .dreamcity-testhost.json                what the host was made from
```

The template lives in `Tools/TestHost/Template/`, outside the plugin's `Source/`, so UnrealBuildTool never
mistakes its `.Build.cs` or `.Target.cs` files for the plugin's own.

## Importing a modelled kit

`-run=DreamCityImportMeshes -Source=<folder of .fbx> -Dest=/Game/DreamCity/Kits/<Kit> [-Only=Name,...]
[-NoCollision=Name,... | @file] [-Fresh]` imports a kit modelled elsewhere, one static mesh a file, and gives each what a
body meets of it: the collision its file brings, where it has `UCX_` nodes; none for a mesh `-NoCollision` names -- a
name a line in a file, `#` a comment, by convention `DCity/kits/<Kit>.nocollision.txt` -- which its package's metadata
says (`DreamCity.Collision = None`); else boxes storey by storey, as the library's kits have
(`DreamCity::KitMeshes::CollideAsSolids`). The test `DreamCityHost.ImportedKitPiecesCollideNoWiderThanTheyStand` holds
every imported piece to it, and below 2 m to no box wider than the piece stands.

`DreamCityHost.CityDay.TheDemosInteractionStepsAndASaveTakenBack` runs the interaction steps of v3's "a city's day" demo
headless, as every whole check of a host runs its tests: a player sits on an empty seat, a bin kicked over, a lamp knocked down
-- its light out -- a carton carried 4 m and put down, an open shop's door opened at noon; then saved, a new round begun, and
loaded, all of it as it was, each said in numbers. On TokyoDay, where its demo route has its pieces; `DREAMCITY_CITYDAY_CITY`
names another city, of which the first of each kind is taken. Not run where the city is not in the host.

`DreamCityHost.CityDay.TheMorningPeopleGoToTheStationsTheTrafficGrowsTheShopsOpen` runs the demo's morning the same way: a
crowd and a traffic about the city's stations, the clock held at six and then put on to half past eight (Life.md). It says, at
each hour, how many people are out, how many go somewhere and how many of those to a station, how many are on their way to
work or school, the vehicles, the shops open, and the shops' front windows, signs and shutters as their hours have them; and
holds the morning to three times the people, a fifth of those going somewhere going to a station (hardly any at six), half as
much traffic again, twice the shops open and half as many front windows lit again. The same city, the same variable.

`DreamCityHost.CityDay.AnNpcWalksRoundALampKnockedDownAndAQuestFindsASeatAndADoor` runs the demo's sixth step so: a lamp of
its route knocked down, a game's NPC -- a character the engine's AI walks -- goes from one end of it to the other on the
navigation mesh, round it, and comes there; stood up again, where it lay is clear. A city alone has no mesh, its map has, so the
test builds one over the ground round the lamp, its tiles and voxels as a map's (`Docs/Navigation.md`), made again as the game
runs where what is marked on it changes. Then a quest's script asks the city for the nearest empty seat -- the nearest of all
taken first by someone else -- and for the door of an address by its street's name and its number, and finds its plate and the
piece of its door there.

`DreamCityHost.CityDay.WindowsAreLitAsTheHourHasThemAndTheFarViewStaysFromFarOff` runs its seventh: the hour the world's clock
is held at is the hour the materials are told, and of the city's windows, lit as the materials light them by it, far more at
eight in the evening than at three in the morning -- homes, shops' fronts and offices each said; and from 4 km off, at each
quality that draws a far view, its outlines and its lights all drawn, none hidden or cut off by distance.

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
- **The host's module** is the template's, whole: its `Source/DreamCityTestHost/` -- the smoke run, the shot tour, the
  commandlets, the play-in-editor test, its rules -- is not in any host's own version control, and copies left to grow
  apart in each host drift (a game target that no longer built went unnoticed). A tool is added or changed in
  `Template/Source/DreamCityTestHost/` and committed with the plugin, and every host brought up to it with `-Force`;
  a host's own change to its copy shows as a file that differs. Raise `$TemplateVersion` in the script with any change
  under `Template/`.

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

## A packaged game

`build` and `test` use the editor target only. The game target (`DreamCityTestHost`) is built to package a Shipping
game for a smoke run, and for nothing else: against a source engine a game target is monolithic, which compiles the
whole engine into this project. Against an installed engine it links the engine's prebuilt libraries, and refuses
target settings that would change their build environment (`bUseLoggingInShipping` among them) -- so a shipping game
logs nothing, and the smoke run writes what it found to files of its own.

**The cities.** Compile the island twice, once baked and once for the runtime component to grow:

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 compile -City '@dreamcity/cities/Island' -Asset /Game/DreamCitySmoke/Island -Map /Game/DreamCitySmoke/Island_Map
pwsh -NoProfile -File Tools\dcc.ps1 compile -City '@dreamcity/cities/Island' -Asset /Game/DreamCitySmoke/IslandGrown -Map /Game/DreamCitySmoke/IslandGrown_Map -Preview
```

**The package.** From the engine, with both maps cooked:

```powershell
& <engine>\Engine\Build\BatchFiles\RunUAT.bat BuildCookRun -project=<host>\DreamCityTestHost.uproject -noP4 `
    -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -archive -archivedirectory=<package> `
    -map=/Game/DreamCitySmoke/Island_Map+/Game/DreamCitySmoke/IslandGrown_Map -nocompileeditor -unattended -utf8output
```

The cook writes to the machine-wide Zen store. A shell that may not write under `%LOCALAPPDATA%` -- a sandboxed one --
fails the cook as it writes the store's oplog; for such a shell, add `bUseZenStore=False` under
`[/Script/UnrealEd.ProjectPackagingSettings]` in the host's `Config/DefaultGame.ini` for the cook, and take it out
again after. The template leaves it out.

Where the packaging can go wrong:

- **A shell with a proxy.** With `HTTP_PROXY` set, the stage step's requests to the local Zen server at `[::1]:8558`
  go through the proxy -- `NO_PROXY` listing `::1` does not except the bracketed address -- and staging fails after
  three tries, "ZenServer is not running", though the cook went well and `zen status` says it is. Clear `HTTP_PROXY`
  and `HTTPS_PROXY` for the one process, and stage again with `-skipcook` in place of `-cook`.
- **Another build running.** UnrealBuildTool runs one at a time per engine; the build step of BuildCookRun does not
  wait for another to finish, and fails ("ConflictingInstance"). Build the game target first, waiting its turn, and
  package without `-build`:
  `& <engine>\Engine\Build\BatchFiles\Build.bat DreamCityTestHost Win64 Development -Project=<host>\DreamCityTestHost.uproject -WaitMutex`.
- **The host's own tools.** A tool in the host's module that uses the editor or DreamCity's compiler
  (`DreamCityCompiler` is UncookedOnly) keeps it inside `#if WITH_EDITOR`, and those modules among the dependencies only
  `if (Target.bBuildEditor)`; otherwise the game target fails as UnrealBuildTool reads its rules ("Unable to instantiate
  UnrealEd module for non-editor targets"), or as it compiles.
- **Assets named only at run time.** The cook takes what the maps refer to. What DreamCity's own code loads by path --
  the far view's masters, the signals' lamps, the shutters, the fallback figure and the rest -- each city's asset names
  among its `RuntimeAssets` (`DreamCity::RuntimeAssets`, each module naming its own as it starts), so it goes with the
  city. An asset a test names only on the command line -- a vehicle given to the shot tour -- is cooked by folder:
  `-cookdir=<host>\Content\<folder>`, as many as needed joined by `+`.
- **Off drive C.** UAT writes its logs under `%APPDATA%` unless `uebp_LogFolder` names another folder; a packaged game
  keeps its `Saved` -- logs, screenshots, the smoke run's reports -- under `%LOCALAPPDATA%` unless run with
  `-userdir=<folder>`.

**A Development package.** Development keeps the game's log and console, for looking into a city in a packaged game:
`-clientconfig=Development` in place of `Shipping`, `-abslog=<file>` to the run. The run is the same; checks the smoke
run does not make go on the command line -- `-ExecCmds="DreamCity.Season 2.4 0.8,DreamCity.Wind 6 0 0.8"` for autumn
and a gusty wind, say. The host's shot tour (`Source/DreamCityTestHost/DreamCityShotTour.h`) runs in a packaged game
too: `-DreamCityShotMap=<map>` opens the map it tours, `-DreamCityShotAgents` puts
traffic and people on it, and `-DreamCityShotPackages=<package>+<package>` writes down whether each package is in the
game and what of it loads -- what the game was cooked with.

**The run.**

```powershell
<package>\Windows\DreamCityTestHost.exe -DreamCitySmokeMap=/Game/DreamCitySmoke/Island_Map -DreamCitySmoke=300 -windowed -ResX=1600 -ResY=900 -nosound
<package>\Windows\DreamCityTestHost.exe -DreamCitySmokeMap=/Game/DreamCitySmoke/IslandGrown_Map -DreamCityGrow -DreamCitySmoke=300 -windowed -ResX=1600 -ResY=900 -nosound
```

A packaged game opens its default map whatever map its command line names, so `-DreamCitySmokeMap` opens the city's
map from there. The view then flies circles over the city, in towards its middle and out past its edge, for 20 seconds
of warm-up (`-DreamCitySmokeWarmup`) and then the seconds given; `-DreamCityGrow` puts a runtime component on the
city's actor. The game quits by itself and leaves `<map>_<mode>.json` and three screenshots in
`%LOCALAPPDATA%\DreamCityTestHost\Saved\DreamCitySmoke\`: frame, GPU, game- and render-thread times (mean, p50, p95,
p99, max), how many frames took longer than 33, 50 and 100 ms, memory in use and its trend over the second half, the
data version the city was made at against this build's and what it lacks for being older (`dataVersion`,
`latestDataVersion`, `lacking`; the log says the same), and for a grown city how many lots the runtime placed and its
dearest update, phase by phase. Two cities whose maps have the same name write the same report; run them apart and
keep each. A cooked game reads the version a city was made at as the editor does: the cook saves every package again at
its own version, and the city keeps what made it as it is saved (`UDreamCityData::MadeAt`). The frames a screenshot is
read back in are the run's own doing and are left out, and counted. Every other frame over 50 ms is written down
(`hitches`) with what came between it and the frame before: garbage collections and their time, levels added to and
removed from the world -- a partitioned world's cells streaming -- the runtime component's own time, how many objects
there were, and where the view was. A map that cannot be opened leaves `travel_failure.txt` instead.

**First measurements.** UE 5.8.2 installed, Shipping, D3D12, RTX 4070 Ti SUPER, 1600×900, 300 s after the warm-up:

| | frame mean / p99 / max | GPU mean / p99 | frames > 33 / 50 / 100 ms | memory end / peak | second-half trend |
|---|---|---|---|---|---|
| baked | 4.8 / 10.0 / 201 ms | 4.0 / 5.6 ms | 98 / 27 / 5 | 2567 / 2830 MB | −103 MB/min |
| grown | 5.6 / 8.3 / 182 ms | 5.0 / 7.1 ms | 24 / 5 / 3 | 3874 / 4269 MB | −151 MB/min |

Memory does not grow. Three of the frames over 100 ms in each run were the run's own screenshots, read back a
quarter, half and three quarters of the way: the run now leaves them out, and an editor build's run of the grown city
without them had no frame over 50 ms. The baked run's other two came before the run wrote down what came with each; the
next run will say. In the grown city the runtime's dearest update took 27.6 ms: adding three lots' pieces to their
instanced meshes at once, each piece a body in the physics scene, and dropping a cell took 22 ms the same way. Pieces
are now added and taken out at most `PiecesPerFrame` (1000) an update ([Docs/Runtime.md](../../Docs/Runtime.md)).

## The derived data cache

The host has no derived-data-cache configuration: on this engine the cache is the machine-wide local Zen
store, shared by every project. `Config/DefaultEngine.ini` copies DevTest's renderer and shader-format
settings verbatim because they feed the shader cache keys; change one and the first launch with a real
RHI compiles every shader again.

## Physics

`Config/DefaultEngine.ini` steps the physics scene in parts, at most 1/60 s each and six to a frame, as a
game with the traffic should (`Docs/Traffic.md`, The physics scene must keep up): stepped whole, a frame
longer than 1/30 s leaves the vehicles near the camera behind the rest of the traffic.
