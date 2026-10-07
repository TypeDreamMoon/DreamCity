# From text to a city in the level

A city is compiled with everything it names, built, and baked into an asset an actor draws.

## Packages

Files name each other by package. `@scope/rest` lives under the root registered for `scope`, `/Game/rest` under the
root of `Game`; the extension is added when the package has none. `FDreamCityPackages::Default()` registers
`dreamcity` as the plugin's `Library` folder and `Game` as the project's `DCity` folder.

The library holds a city to start from: `@dreamcity/cities/Island`, the modern island with its coast and arterials
drawn point by point, its grammars (`@dreamcity/grammars/Kyoto.dcg`, `NY_Tower.dcg`) and their kits
(`@dreamcity/kits/Kyoto_A`, `Tower`), whose slots are boxes until they are given meshes.

## Compiling

`DreamCity::Project::CompileCity(File, Sources)` compiles the `.dct` at `File`, each import as a `.dcg`, and each
grammar's `Kit` as a `.dck`. Text is read through `IDreamCityTextFiles` (the disk unless a table is given), splines
through `IDreamCityDctSplines`, mesh bounds through `IDreamCityDckMeshes`. Every file read is kept with the 64-bit
XXH3 of its text, so a compiled city can tell when it is stale, and every diagnostic names the file it is about
(`file:line:col: severity code: message`). A grammar a district or a landmark names but no import holds is a warning
(`DCT2092`) and its lots stay open; a package outside every root (`DCT8002`) or a file that is not there (`DCT8003`)
is an error against the file that names it.

`DreamCity::Project::BuildCity(City)` lays the city out and expands every lot whose grammar it holds, the lots in
parallel; each expansion's diagnostics carry the lot and the grammar's file.

## Baking

`DreamCity::Project::Bake(City, Built, Data, MeshExists)` fills a `UDreamCityData`:

- the layout -- network, blocks, lots -- with its identities, and the files it was compiled from;
- surfaces as triangles of one kind and material: each block's ground a little below the streets, carriageways and
  junction faces, sidewalks, crossings and medians, paint as thin strips a little above, and the grammars' polygons by
  material;
- kit pieces as transforms grouped by mesh. A slot's mesh is the kit's. A slot with no mesh, or a mesh `MeshExists`
  does not know, is the engine's unit cube made the slot's box, where the slot's pivot puts it.

`ADreamCityActor` draws the asset: the surfaces as one dynamic mesh with a material slot per kind (a named material
when it loads, a muted colour otherwise), the pieces as an instanced mesh per mesh. What it draws is transient: it is
made when the actor is registered and again whenever the asset's `Revision` changes, and never saved with the level.

## The commandlet

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 compile -City @dreamcity/cities/Island
```

runs `-run=DreamCityCompile -City=<file or package> [-Asset=/Game/...] [-Map=/Game/...] [-NoMap]` headlessly. It
compiles with the meshes' real bounds, builds, bakes into `/Game/DreamCity/<city>` and, unless the map is already
there, saves `/Game/DreamCity/<city>_Map` with a movable sun, a sky light, an atmosphere, fog and an actor drawing the
city; the editor opens it looking down over the whole city. It fails when the city does not compile or nothing can be
saved; a lot whose grammar fails is reported and left empty. Like `build` and `test`, it refuses to run while an
editor has the project open.
