# Dream City

Procedural cities authored as text, on Unreal Engine 5.8.

- `.dct` lays a city out: the network (hand-drawn arterials, rivers, rings), districts and the rules that
  fill them.
- `.dcg` grammars grow the buildings on the lots: masses, facades, roofs.
- `.dck` lists the kit the grammars build from, and stays in step with the kit editor both ways.

Identities are derived from names and topology, never from coordinates or the seed, so a hand edit to one
building survives changing a global parameter and compiling again. Geometry runs on
[PCGEx](https://github.com/PCGEx/PCGExtendedToolkit) clusters, through a fork that carries only patches
meant to go back upstream.

Status: groundwork. The plugin builds in its host project against a pinned PCGEx fork. Its tests pin down
the PCGEx behaviour DreamCity relies on, run a baseline layout chain (roads to blocks to lots) against
goldens, and hold a collection of junction cases that junction shaping will be measured against. The
building grammar works end to end: `.dcg` sources compile, and a lot expands into kit instances, polygons and
roofs with stable identities. The `.dct` and `.dck` languages and DreamCity's own elements are not written yet.

- [Docs/Architecture.md](Docs/Architecture.md): decisions the code depends on.
- [Docs/PCGEx.md](Docs/PCGEx.md): what DreamCity knows about PCGEx and how it calls it.
- [Docs/Grammar.md](Docs/Grammar.md): the building grammar -- compiled form, operators, fitter, roofs, identities.
- [CONTRIBUTING.md](CONTRIBUTING.md): the two repositories, the fork, tests, goldens and commits.

## Modules

| Module | Type | |
| --- | --- | --- |
| `DreamCityCore` | Runtime | identities, seeds and random streams, compiled city data; no PCG, no PCGEx |
| `DreamCityGrammar` | Runtime | the building grammar at run time: compiled grammars, kits as grammars see them, the fitter, roofs, expanding a lot; no PCG, no PCGEx |
| `DreamCityElements` | Runtime | the city elements, callable from PCG graphs and from the compiler alike |
| `DreamCityCompiler` | UncookedOnly | `dcc`: the front ends, the stage scheduler, the commandlet |
| `DreamCityEditor` | Editor | kit editor, override workflow, diagnostics |
| `DreamCityTests` | UncookedOnly | every automated test |

## Building and testing

DreamCity is developed in its own host project, which carries the PCGEx fork next to it; see
[Tools/TestHost/README.md](Tools/TestHost/README.md).

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 build
pwsh -NoProfile -File Tools\dcc.ps1 test
```
