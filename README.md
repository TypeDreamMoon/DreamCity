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

Status: early. The plugin builds, and its tests pin down the PCGEx behaviour it relies on; the languages
and the elements are not written yet.

## Modules

| Module | Type | |
| --- | --- | --- |
| `DreamCityCore` | Runtime | identities, seeds and random streams, compiled city data; no PCG, no PCGEx |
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
