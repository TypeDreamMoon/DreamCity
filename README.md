# Dream City

Procedural cities authored as text, on Unreal Engine 5.8.

- `.dct` lays a city out: the network (hand-drawn arterials, rivers, rings), districts and the rules that
  fill them.
- `.dcg` grammars grow the buildings on the lots: masses, facades, roofs; profiles in the same files dress the
  roads with lamps, trees and kerbs.
- `.dck` lists the kit the grammars build from, and stays in step with the kit editor both ways.

Identities are derived from names and topology, never from coordinates or the seed, so a hand edit to one
building survives changing a global parameter and compiling again. Geometry runs on
[PCGEx](https://github.com/PCGEx/PCGExtendedToolkit) clusters, through a fork that carries only patches
meant to go back upstream.

Status: a city builds from text and shows in the level as massing. Roads go in and come out as a planarized network,
blocks and lots with stable identities; fills lay grids, patchworks, organic lanes and streets along a tensor field
inside blocks, and a pipeline refines what they laid; junctions are shaped and near ones merged; roads get their
surfaces, sidewalks, crossings and paint; and a lot expands through a compiled `.dcg` grammar into kit instances,
polygons and roofs. A road class's street profile, written and run as a grammar is, lines each road between its
junctions with kit pieces -- lamps, trees, bollards, kerbs -- bent along its centreline. Lots pass to and from PCG as
polygons, road networks as PCGEx clusters.
Zoning builds a whole city from its definition: districts chosen by expressions, their fills, reservations, lot
rules, heights and grammars, compiled from `.dct` text. A city compiles with the grammars and kits it names, bakes
into an asset and is drawn by an actor; `dcc.ps1 compile` puts the library's island into a project as an asset and a
map. A city reads its splines from the level, bakes into the cells of a partitioned world and keeps hand edits as
overrides. Its asset keeps the grammars and kits it was grown with, so a packaged game grows the buildings again, the
baked ones to the bit: through the Expand Building PCG node, or cell by cell around the player.

- [Docs/Architecture.md](Docs/Architecture.md): decisions the code depends on.
- [Docs/PCGEx.md](Docs/PCGEx.md): what DreamCity knows about PCGEx and how it calls it.
- [Docs/City.md](Docs/City.md): a city from its definition and from `.dct` text: road classes, districts, zoning in
  two levels.
- [Docs/Layout.md](Docs/Layout.md): roads to network, the pipeline that refines it, blocks and lots, and how their
  identities are made.
- [Docs/Fills.md](Docs/Fills.md): grids, patchworks, organic lanes and tensor fields inside a block.
- [Docs/Roads.md](Docs/Roads.md): junction merging and shaping, and road surfaces.
- [Docs/Grammar.md](Docs/Grammar.md): the building grammar -- compiled form, operators, fitter, roofs, identities --
  and street profiles.
- [Docs/Kits.md](Docs/Kits.md): the `.dck` language -- slots, their axes and bounds, categories -- the kit editor,
  importing a kit and importing City Sample's shape grammars.
- [Docs/Project.md](Docs/Project.md): packages, compiling a city with what it names, baking, the actor and the
  commandlet.
- [Docs/Overrides.md](Docs/Overrides.md): what hands change -- overrides by identity, hand edits in baked cells,
  lots let go of.
- [Docs/Runtime.md](Docs/Runtime.md): a city at run time -- what its asset keeps, the Expand Building node and PCG's
  time slicing, growing cells around the player and what a cell costs a frame.
- [Docs/Traffic.md](Docs/Traffic.md): traffic at run time -- the lane and walk graphs, driving, the lights, vehicles
  coming and going round the players, and drawing them.
- [Docs/Crowd.md](Docs/Crowd.md): people at run time -- walking the walkways, crossing the roads, people near the
  players as actors, knocked down and getting up.
- [Docs/Agents.md](Docs/Agents.md): what the traffic, the crowd and the trains share -- the decisions a game or a
  behaviour answers for them, one city clock, finding one another, and events told as gameplay tags.
- [Docs/Behaviour.md](Docs/Behaviour.md): what vehicles, people and trains do, as StateTrees -- giving them one, the
  rules they set and the questions they answer, what they can use, the events they hear and tell, and what does not compile.
- [Docs/Transit.md](Docs/Transit.md): rail lines and stations -- writing them, laying and baking them, moving a station
  by hand, and the trains that run on them by a timetable.
- [Docs/Environment.md](Docs/Environment.md): what a city is to what grows round it -- where it built, how far from it
  and from its edge, its ground -- the City Environment PCG node, and writing the city into a landscape.
- [CONTRIBUTING.md](CONTRIBUTING.md): the two repositories, the fork, tests, goldens and commits.

## Modules

| Module | Type | |
| --- | --- | --- |
| `DreamCityCore` | Runtime | identities, seeds, random streams and noise, the lot handed to grammars, diagnostics; no PCG, no PCGEx |
| `DreamCityGrammar` | Runtime | the building grammar at run time: compiled grammars, kits as grammars see them, the fitter, roofs, expanding a lot; no PCG, no PCGEx |
| `DreamCityElements` | Runtime | the city elements, callable from PCG graphs and from the compiler alike |
| `DreamCityAgents` | Runtime | what traffic and people share: the lane and walk graphs, a fixed step, a pool of agents, tiers by distance to the players; a world's city clock, agents and events; and running their behaviours, as StateTrees |
| `DreamCityTraffic` | Runtime | vehicles driving the lanes, the lights, and the component that keeps them going round the players; the trains on the rail lines |
| `DreamCityTrafficChaos` | Runtime | a Chaos wheeled vehicle the traffic drives; the plugin's only use of Chaos Vehicles |
| `DreamCityCrowd` | Runtime | people walking the walkways and crossing the roads with the traffic, and the component that keeps them going round the players |
| `DreamCityCompiler` | UncookedOnly | `dcc`: the front ends, the stage scheduler, the commandlet |
| `DreamCityEditor` | Editor | kit editor, override workflow, diagnostics; the checks agents' behaviours compile with |
| `DreamCityStateTreeEditor` | Editor | what DreamStateTree text needs of agents' behaviours; empty in a project without DreamStateTree |
| `DreamCityTests` | UncookedOnly | every automated test |

## Building and testing

DreamCity is developed in its own host project, which carries the PCGEx fork next to it; see
[Tools/TestHost/README.md](Tools/TestHost/README.md).

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 build
pwsh -NoProfile -File Tools\dcc.ps1 test
pwsh -NoProfile -File Tools\dcc.ps1 compile -City @dreamcity/cities/Island
```

## What it has been run on

| Engine | Target | How far |
| --- | --- | --- |
| UE 5.8.2 built from source | Win64 editor, Development | built, every test, the library cities compiled and baked into maps; a Win64 cook of those maps; the game run with a real GPU for screenshots (`dcc.ps1 shot`) |
| UE 5.8.2 as the launcher installs it | Win64 editor, Development | built without warnings, every test, the library cities compiled (`dcc.ps1 ci`) |
| UE 5.8.2 as the launcher installs it | Win64 game, Shipping | the island cooked and packaged, baked and grown at run time, and flown over for five minutes each with frame times and memory measured ([Tools/TestHost/README.md](Tools/TestHost/README.md), A packaged game) |

Each against the PCGEx fork commit [Tools/TestHost/pcgex.json](Tools/TestHost/pcgex.json) pins. The runtime modules also
allow Mac, Linux, iOS, Android, PS5 and Xbox Series: none of those has been built or run. A new engine or PCGEx is
taken up in a host of its own first, the whole gate run there, and the pin moved only with it green.
