# From text to a city in the level

A city is compiled with everything it names, built, and baked into an asset an actor draws.

## Packages

Files name each other by package. `@scope/rest` lives under the root registered for `scope`, `/Game/rest` under the
root of `Game`; the extension is added when the package has none. `FDreamCityPackages::Default()` registers
`dreamcity` as the plugin's `Library` folder and `Game` as the project's `DCity` folder.

The library holds cities to start from: `@dreamcity/cities/Island`, the modern island with its coast and arterials
drawn point by point, its grammars (`@dreamcity/grammars/Kyoto.dcg`, `NY_Tower.dcg`) and their kits
(`@dreamcity/kits/Kyoto_A`, `Tower`), the street profiles its arterials and collectors are dressed with
(`@dreamcity/grammars/Streets.dcg`, from `@dreamcity/kits/Street`) and the yards its homes are dressed with
(`@dreamcity/grammars/Yards.dcg`, from `@dreamcity/kits/Yard`); `@dreamcity/cities/Medieval`, a walled market town with
its fields, built by `@dreamcity/grammars/Medieval.dcg` from `@dreamcity/kits/Medieval`, its old town's yards dressed with the
same yards; and `@dreamcity/cities/Wards`, two wards on one grid, one kept and one let go, their streets, buildings and
squares by `@dreamcity/grammars/Wards.dcg` (`City.md`, The district's character). Beside them, what people set out and the
tales a street tells, `@dreamcity/grammars/Life.dcg` from `@dreamcity/kits/Life` (`Grammar.md`, Street profiles), which a city
imports to name `CafeStreet` as a class's profile, `Washing` as a district's yard grammar and `MarketSquare` as its
`PlazaGrammar`. The kits' slots name meshes and materials in the
plugin's own content, made by `dcc.ps1 kitmeshes` (`Kits.md`); the life kit's are boxes of their sizes but for its furniture.

## Compiling

`DreamCity::Project::CompileCity(File, Sources)` compiles the `.dct` at `File`, each import as a `.dcg`, and each
grammar's `Kit` as a `.dck`. Text is read through `IDreamCityTextFiles` (the disk unless a table is given), splines
through `IDreamCityDctSplines`, the zones laid over the city through `IDreamCityZoneSource`, mesh bounds through
`IDreamCityDckMeshes`. Every file read is kept with the 64-bit
XXH3 of its text -- by its package, `@scope/rest.ext`, when a root holds it, so it is found again wherever the roots
are -- so a compiled city can tell when it is stale (below), and every diagnostic names the file it is about and,
where it can, the line and column (`file:line:col: severity code: message`). A grammar a district, a landmark or
a wall names but no import holds is a warning (`DCT2092`), said where the city first names it, and its lots stay open;
a package outside every root (`DCT8002`) or a file that is not there (`DCT8003`) is an error against the file that
names it, at the `import` or at the grammar's `Kit`; a grammar two imports hold (`DCT2002`) is said at its
declaration in the second.

`DreamCity::Project::BuildCity(City)` lays the city out -- its blocks cut into lots side by side -- and expands every
lot whose grammar it holds, the lots in parallel; each expansion's diagnostics carry the lot and the grammar's file. The
built city says how long its layout, its buildings and its streets took (`LayoutSeconds`, `BuildingsSeconds`,
`StreetsSeconds`): the layout is most of it, the lots most of the layout. What the layout finds -- overlapping
roads and junctions, roads left out, landmarks in the way (`Layout.md`, `Roads.md`, `City.md`) -- is said against the
`.dct`, at the statement making the first of the things it is about that the file makes; its identities stay as they
are. `DreamCity::BuildCity` notes what of the definition each road and block came from (`FDreamCityOrigins`), and the
`.dct` compile where it says each (`FDreamCityDefinition::DrawnAt`, the districts' and landmarks' positions) and what it
calls each road it draws (`DrawnNames`):

| What a diagnostic is about | Where it is said |
| --- | --- |
| a road drawn in the text (`line(...)`, `polygon(...)`, `circle(...)`, `rect(...)`), read from `spline("...")` or `splines("...")`, the boundary, water or a wall -- or a piece of one the boundary, the water or the wall cut | the statement drawing it |
| a street a district's fill laid, or a piece of one | the district's `Fill` |
| a block, or a lot | the `Lots` it is cut by (a patch that gives none, its district's), else its `district` |
| a landmark's lot | its `landmark` |
| a sub-edge | its road, as above |
| a node | the first road through it, in identity order, that has a place |

A diagnostic about nothing the file makes -- `DCT5102`, `DCT5901`, or a `DCT5207` whose junctions were merged into
others before it was said -- has the `.dct` as its file and no line. `DCT8005`, no ground to stand on, is said at
`Ground`.

### Stale cities

`DreamCity::Project::ChangedSources(Data->Sources)` lists the sources a baked city was compiled from whose text is
not what was compiled any more, or that are gone: a package looked for where the roots put it now, anything else at
its file. Any edit counts, a comment too, since only compiling again can tell whether it changes the city. Splines
drawn in the level are not sources and are not checked; compiling with them is what reads them, and a city follows
them in the editor instead (below). The editor tells of a
city that has fallen behind when a map is opened and whenever a `.dct`, `.dcg` or `.dck` under the roots is written:
a notification for each out-of-date city actor of the level, naming what changed, with a link that compiles it.
`dcc.ps1 status -City <city> [-Asset /Game/...]` says the same headlessly: exit 0 when the asset is up to date, 2 when
it is not, 1 when there is no asset. In the editor, a city compiled with its level is out of date too once what it read of the level is not what is there now
(`UDreamCityData::LevelFingerprint`, `DreamCity::Project::LevelFingerprint`): the Dream City splines and paint at the
paths it read and in the folders among them, the actors of its ground, its zones and its plots, each by its properties and
its components' -- moved, reshaped, a rule or a property edited, renamed, added or deleted, whether in this session or in
a map opened since; sculpting a landscape it stands on is not seen. It also counts as out of date an asset whose grammars were baked in a form this
build no longer reads (`FDreamCityExpansion::bUnreadable`: written before its schema was written beside it, by a build
whose structs differed, so the asset cannot grow its lots at run time; [Runtime.md](Runtime.md)) and one made at an
older data version that lacks what a bake now would give it (`UDreamCityData::LackingSince`): what later versions bake
for every city -- its lanes, its kerbs, how its roads come into junctions, ... -- and what they bake from what it has --
the lamps of its tunnels, the crossings of its rail lines on the ground, the portals of those under it, the places people
wait at its bus stops, what it read of its level, the ways out of its lots, what its fills laid in its blocks, its streets'
dressing settled among itself (`City.md`, Settling), which of its pieces it draws by day alone and which by night
(`Runtime.md`, By night). What a later
version bakes only for a city whose sources ask for it, an asset whose sources are as they were does not lack: they could
not have asked for it then. An asset is made at the data version it was saved at while it is as it was read, and at this
build's once it is baked again in the editor (`UDreamCityData::MadeVersion`). An older asset that lacks nothing is up to
date as it is, and saving it again writes it at the latest version. `dcc.ps1 status` with no
`-City` checks every city asset in the project (`-run=DreamCityCompile -Status -All`), one line each with its reasons,
and exits 2 when any should be baked again: after an upgrade of DreamCity, the list of what to bake. What it lacks it
gets only from its sources: the sources are the city, and baking again is the rest of the migration
(`DreamCityEditor::WhyToBakeAgain`, `DreamCity.Editor.Status.*`).

## Baking

`DreamCity::Project::Bake(City, Built, Data, MeshExists)` fills a `UDreamCityData`:

- the layout -- network, blocks, lots -- with its identities, and the files it was compiled from;
- surfaces as triangles of one kind and material: each block's ground a little below the streets, carriageways and
  junction faces, sidewalks, crossings and medians, paint as thin strips a little above, and the grammars' polygons by
  material;
- what holds a raised road up, as surfaces of the `Viaduct` kind: the slab under its surfaces and its piers
  (`Roads.md`, A raised road's structure), over the ground drawn under them;
- kit pieces as transforms grouped by mesh. A slot's mesh is the kit's, turned into the scope's axes and stretched
  along them as the grammar fit the slot's box, whichever of its own axes the mesh was modelled along. A slot with no
  mesh, or a mesh `MeshExists` does not know, is the engine's unit cube made the slot's box, where the slot's pivot puts
  it -- a slot with no mesh in the materials it and its rule give it, a box standing in for a mesh not there in the box's own;
- what the street profiles placed along the roads (`UDreamCityData::StreetPieces`): placed as the kit pieces are, with
  their slots' materials and the palettes each road drew from, grouped by mesh and materials apart from the lots' pieces,
  each under its road's sub-edge;
- a piece laid with `Fit = Deform` where its scope is bent -- one that names the curve to be bent along
  (`FDreamCityGrammarInstance::Deform`, an entry of the expansion's `Deforms`; a placed piece carries it as `Bend`) -- as surface, not as an instance: the triangles of its mesh's source, placed,
  cut where they cross a joint of the curve, each corner gone where the curve puts it
  (`DreamCity::Project::DeformPiece`), into the city's surfaces in the materials the piece is made of -- in a game's bake
  and an offline one alike, so the preview and the baked cells draw the same. A lot's piece made so, bent or cut where its
  tiling ends (`CutPiece`), is kept apart as well, its triangles by its identity (`UDreamCityData::MadePieces`, data
  version 30), for a lot grown again at run time to draw it so ([Runtime.md](Runtime.md)). A street profile's go into the city's
  surfaces too, of a kind of their own (`StreetPiece`) that is not a building's, so that a city grown at run time draws
  them with its streets and grows only its buildings again (`Runtime.md`). They are untinted: a tint is custom data of
  an instance, and a surface has none. A mesh with no source to read, or a box standing in for a mesh, is laid on its
  chord as an instance;
- what a surface drawn from a mesh keeps of each vertex, so that it is drawn as the mesh would be: the mesh is read as
  the engine builds it to draw it (its own build settings deciding what is computed and what is kept as authored, and
  without lightmap coordinates, which pieces merged into a surface cannot share), and each vertex keeps its normal, its
  tangent with the sign of its binormal, its colour when the mesh has one that is not white, and the texture coordinates
  past the first (`FDreamCitySurfaceMesh::Normals`, `Tangents`, `Colors`, `ExtraUVs`; the first texture coordinate is
  in cm, as every surface's, the others as authored). A bent piece's normals and tangents are turned with the frame of
  the curve at the vertex -- a normal goes by the inverse transpose of it, so a wall stays square to its normal however the
  road bends and shears it -- and a cut piece's by the transform that placed it. The ground, the streets and the
  grammars' polygons keep none of it, are as small as they were, and cost two bytes when written; a mesh without
  colours or tangents gives a surface without them, and the target keeps a surface per material and layout. Data saved
  before reads as it was, and counts as saved by an older DreamCity;
- what growing the lots again needs once the compiler is gone (`UDreamCityData::Expansion`): the compiled grammars and
  kits, the pieces hands changed, and the meshes `MeshExists` did not know, written in bulk. Placing a piece is
  `DreamCity::PlacePiece` (`DreamCityBuildings.h`), the one function the bake and everything after it share, so a lot
  grown again with `DreamCity::GrowBuilding` is the baked building to the bit (`Runtime.md`).

`ADreamCityActor` is the city in a level: its `Source`, its asset, and a preview of the asset, drawn in squares
`PreviewCellSize` wide (100 m; `UDreamCityData::SplitIntoCells`, below) -- in each, the surfaces as one dynamic mesh with
a material slot per kind, the pieces, the lots' and the street profiles', as an instanced mesh per mesh. A street
surface asks for the plugin's `/DreamCity/Materials/Streets/MI_<Kind>`, a building surface for the material its grammar
named; whatever does not load is drawn in a muted colour. A surface that kept what a mesh authored is drawn with it --
normals, tangents, colours and the other texture coordinates; the normals and tangents of the rest are computed along
their texture. The preview is transient: made when the actor is registered
and again whenever the asset is baked again, never saved with the level. Drawn again (`Redraw`), a square's surfaces are
made anew only where their fingerprint changed, and of its pieces only those no longer there go and those new come --
a gone piece's instance moved to where a new one stands -- so a city compiled again while a spline is dragged redraws
what moved rather than the city; **Rebuild** draws it all again. Pieces are drawn without collision: making a piece's
body in the physics scene costs twenty times drawing it. Once the city has not changed for 0.3 s they get it, a few
thousand a frame (`SettleCollision`), and in a game at once (`DreamCity.Editor.Preview.*`).

## Into the level for good: cells

`DreamCityEditor::BakeCells` splits the asset into square cells (`UDreamCityData::SplitIntoCells`: triangles by
their centroid, pieces by their origin; 128 m, the default runtime grid's cell) and gives each an
`ADreamCityCellActor`: the cell's surfaces as a static mesh asset of its own beside the city's asset
(`<asset>_Worlds/<map>_<hash>/Cells/SM_Cell_<x>_<y>`, collision from the mesh so the streets can
be walked on; a section whose surface kept what a mesh authored is written with it, and a mesh holding any such section
is built without computing normals and tangents over it, only where none were kept, which is the polygons' and the
streets' -- those computed along the texture without MikkTSpace, as there is nothing else to blend over. The channels
the mesh has past the first are the mesh's own, so its second is what the engine takes for lightmap coordinates, as for
the piece itself; none are generated; it builds in the background, the next cell laid while it does, and the bake saves
once every mesh and its distance field is built. A cell is large, and a mesh's distance field has at most so many voxels
along a side, which a cell's has already: most of a bake of a large city goes on them. The city's `DistanceFields` says
how finely they are built: `Full`, as any mesh; `Half`, half as many voxels along the cell's longest side, each as large
along every side -- some 2 m in a cell of 128 m -- built several times faster, for software tracing and distance field
shadows and occlusion a little coarser; `Off`, none, which hardware ray tracing does without. Changing it builds every
cell again) and its pieces as an
instanced mesh per mesh, each piece's identity and baked transform kept in order -- the lots' in `Pieces`, what the
street profiles placed in `StreetPieces`. Everything is saved with the level,
so a partitioned world streams the city cell by cell. The cells stay out of HLODs: the grid's default layer would copy
every piece's instance into its HLOD, and a city draws its own far view (`Far.md`; a city grown at run time, `Runtime.md`,
Far cells). A bake keeps its buildings' masses for it, and the cell bake their cells (`Far.md`). A bake made with an
HLOD layer (`FDreamCityBakeOptions::HLODLayer`) puts its cells in that layer. A bake updates the cell actors an earlier bake of the same asset made,
in place, so their packages keep their names; cells now empty are removed in memory, with their actor and mesh packages
left dirty. Saving deletes those files; an unsaved bake leaves the previous files intact. Undoing a bake that removed
cells -- **Bake Into Cells** in the Details panel is one transaction -- brings them back with their meshes, which are
assets again; redoing it retires them again. The city actor's preview is turned off, and stays off: ticking `bPreview` in
the Details panel -- or giving a previewing actor a city -- for a city that has baked cells in the level is undone at
once, with the reason in the Dream City message log and a notification, as `-Preview` refuses such a map (below).
What hands change --
overrides, hand edits in the cells, lots let go of -- is `Overrides.md`. A city can also be grown at run time
instead, cell by cell around the player, from its asset alone (`Runtime.md`).

Each map owns separate cell meshes and detached-lot meshes (`Lots/SM_Lot_<id>` under that same root), so two maps can
bake the same city with different cell sizes without changing each other's geometry. `<map>` is the map's name, cut
to 32 characters, and `<hash>` 16 hexadecimal digits of the XXH64 of its full package name and persistent package
GUID: the GUID survives reloads and distinguishes unsaved maps that reuse an untitled name, the full name copied maps
that keep their GUID, and however deep the map lies, the paths stay short enough to cook. Meshes remain under the
city's content mount even before the map is saved. In a partitioned world a bake loads only its own city's cell and lot actors, whose
descriptors name their city (`DreamCityCity`); actors saved before descriptors did are loaded to be read until they
are saved again. Rebaking an older map moves its cells off the shared `<asset>_Cells` meshes. Those legacy meshes,
legacy `<asset>_Lots` meshes, and namespaces left behind by Save As are kept while another map may still use them.
Existing detached lot actors remain untouched. Once no map uses one of those meshes any more -- it is on disk, no
package the asset registry knows of refers to it, and nothing has it loaded, as an unsaved map's are -- a bake of the
city removes it (`DreamCityEditor::RemoveUnusedMeshes`): so the old shared meshes go once every map that drew them has
been baked again and saved. In the editor nothing goes while the registry is still finding assets; a commandlet's bake
searches them all first.

## In the editor

Draw roads, a coast or an area as Dream City splines (Place Actors: Dream City Spline), put them in an outliner folder
and name them in the `.dct` by folder and label (`City.md`). Divide the city into areas with Dream City Zone actors
(`City.md`, Zones): nothing names them, and every city of the level whose name they do not exclude reads them. Add a Dream City actor, set its `Source` to the `.dct`
(a file relative to the project, or a package) and press **Compile**: it compiles with the level's splines and the
meshes' real bounds, builds, bakes into the actor's asset -- a new one under `/Game/DreamCity` when it has none -- and
draws it. Diagnostics go to the Dream City message log, each with its file, line and column. **Bake Into Cells**
compiles the same way and bakes the city into cell actors in the level (below); save the level to keep them. Every
compile in the editor also writes what it found to `Saved/DreamCity/Diagnostics/<source>.json`, the commandlet's
report (below) with the fingerprints of the sources it read, for a text editor to read.

**Tools > Dream City** lists the cities of the level: each one's source, whether it is up to date or what changed
since, how many errors and warnings it has, and when it last compiled and how long that took. Below, what the chosen
city's last compile found -- this session's, or the report on disk when it is of the sources the asset was baked
from -- filtered by severity or text; double-click one to open its line in VS Code (`DreamCityEditor::OpenSource`:
VS Code's command line on the PATH or where its installer puts it, else what the system opens the file with).
**Compile**, **Bake Into Cells**, **Open Source** and **Select** act on the chosen city. **Live**
(`bRemakeWhenSourcesChange`) compiles a city again, quietly, as soon as one of its sources is written -- what is saved
in a text editor shows in the level -- and tries again on every write while it does not compile; a city baked into cells
is baked into them again, as following the level bakes it. **Level** is `bRemakeWhenLevelChanges` (below).
**Show Traffic** on the city's actor draws its lanes, the ways across its junctions and its walkways over it
(`Roads.md`, What moves along the streets).

### Offline

`bOffline` on the city's actor -- `-Offline` for the commandlet and `dcc.ps1 compile` -- builds and bakes a city for an
offline render rather than a game. A tiled surface whose piece names a `Flat` material lays its pieces instead of one
polygon, and a piece at a tiling's edge is cut out of its mesh: the triangles of the mesh's source, placed, cut by
walls along the edge of what the polygon holds of its cell, go into the city's surfaces in the materials the piece is
made of (`DreamCity::Project::CutPiece`), keeping what the mesh was built with at each vertex as above. A mesh with no
source to read is laid whole. A city grown at run time is a
game's whatever it was baked as.

### Following the level

A compile remembers what of the level it read, as the `.dct` names it (`UDreamCityData::LevelPaths`): each spline's
folder and label, each folder `splines()` read -- whether or not anything was there -- and the city's ground. In the
editor, a change to an actor at one of those paths, or anywhere in a folder of them -- moved, reshaped, a property
edited, renamed or moved to another folder (by where it was as well as where it is), added or deleted -- marks the
cities that read it, and the end of the frame compiles each marked city again once (`DreamCityReevaluation.h`). Where an
actor was is remembered from the moment its level has it: when a map opens, a level is added, the actor is spawned or
a world partition streams it in, so the first rename of a ground actor loaded later marks the readers of its old path
too. While
a spline or a point of it is dragged, a city drawn as a preview follows it every frame; a city baked into cells is
baked again when the drag ends. Made again this way, a city shows no progress and writes nothing to the message log;
its report is written as always. `bRemakeWhenLevelChanges` on the actor turns it off
(`DreamCity.City.LevelEdits.*`): such a city is then only told of, once a change ends, as having fallen behind its level.

A Dream City Plot (`City.md`, Plots) is followed the same way, whatever paths the city reads: it is a landmark of the cities
it is for, so moving it, reshaping it (a box's extent, a spline's points), editing its setback, grammar or height, renaming it,
adding it and deleting it make those cities again -- while it is dragged, those drawn as previews. A plot given another city
makes the one it leaves as well (`DreamCity.Editor.Plots.*`, `DreamCity.City.Plots.*`). A plot that claims a lot the city
generated (`Overrides.md`, Claiming a lot) is no landmark and is not read: it follows the city instead, going to its lot each
time the city is made again.

A Dream City Zone (`City.md`, Zones) is followed as a plot is, by no path: a zone drawn, moved, reshaped, ruled differently,
renamed (its path is its place in the order of two zones of one priority), deleted, or put back by an undo marks the cities
it is for -- the one its `City` names, else the city actor of its own level -- and a zone given another city makes the one it
leaves as well. Dragged, it marks only the cities drawn as previews, as a spline does; each is made once at the end of the
frame (`DreamCity.Editor.LevelEdits.*`). What a zone edit does not change is not made again: the caches key on the lots' rules and
values, so a height or a setback edit cuts no block again and grows only the buildings of the lots it covers, a party or
reservation edit cuts only the blocks it covers, and only a district lays streets out again
(`DreamCity.City.Zones.AZoneEditCutsAndLaysOutAgainOnlyWhatItChanges`).

Made again, a city does again only what changed. Its builds keep, for the next, what they made under the bytes it was
made from (`FDreamCityBuildCache`). A road network is fused, and a layout's blocks found and streets shaped, from the
roads and the settings of those stages alone, so a network or a layout begun from the roads and settings of an earlier
build is taken as it was, to the bit (`FDreamCityLayoutCache`: an entry holds the bytes it was made from, and is taken only
when they are the same). Every block's lots are kept under a fingerprint of what cutting it read (`FDreamCityLotCache`): a
block whose streets, rules and seed are as they were is taken as it was, and only the blocks a moved spline reaches are
cut again -- in each round of the layout, too, which drops dead ends a junction swallowed and lays the city out again. Every
lot's building is kept under a fingerprint of the lot, its grammar and its kit (`FDreamCityGrowCache`), and a lot whose
shape, grammar and kit are as they were is not grown again. The bake keeps every lot's polygons and pieces as it gathered them, and every junction's triangles (`FDreamCityBakeCache`),
under a fingerprint of what gathering them read -- the lot's building, the slots of its kit, the hands on its pieces,
whether the meshes they ask for are there; the face of the junction, its kerbs and the cuts its roads make in it -- and
gathers a lot or a junction again only when one of those changed; the asset comes out the same as one baked from nothing,
in content and in order, with the same identities. A lot with a piece cut out of its mesh or bent along a curve is kept
too, with what each mesh it read was then -- its source as last committed, the settings it is built with, its materials
-- and gathered again once one of those is not. The preview then draws again only what moved (above). A compile asked for by hand starts afresh.

A rule, a height, a grammar or a dab of paint changed, with the roads left alone, fuses and shapes nothing again: the
island is built in 16 ms where it took 41, the medieval town in 60 ms where it took 141 (the rule changes its lots,
which are cut again, and their buildings grown again). Built again unchanged, the island takes 12 ms and the medieval
town 21, growing their buildings 5 ms and 4 where it took 9 and 12. A road moved gains little from the layout cache --
fusing a level is the whole level's work, not a road's, and every round of the layout fuses it again -- but the levels it
is not on are taken as PCGEx fused them before (`FDreamCityLevelCache`, under the lines each level gave PCGEx): a ramp of
an interchange moved fuses that ramp's level again and nothing else, and a street moved fuses the ground and none of the
raised or sunken roads. Only the blocks a moved road reaches are cut again, and the lots on them grown and baked again: moving a point of an arterial a few metres builds the
island in 47 ms and the medieval town in 100, and remakes them, baked and drawn, in 0.10 s and 0.19 s (the Tokyo quarter
(152 lots) in 0.03 s). Of that the island's bake is 16 ms, where gathering every lot and junction took 44, and the
medieval town's 34 ms, where it took 59. What is left is mostly fusing the network, cutting the blocks the road reaches
and growing and baking the lots on them. The caches hold what the last build made, 77 MB beside the asset for the
island's 118 000 pieces and 87 MB for the medieval town's 117 000 (`DreamCity.City.LotCache.*`,
`DreamCity.City.LayoutCache.*`, `DreamCity.City.GrowCache.*`, `DreamCity.City.BakeCache.*`,
`DreamCity.Editor.Preview.*`).

### Painting a city

The **Dream City Paint** editor mode paints a Dream City Paint actor (`City.md`, Paint): the one chosen in the mode,
else the one selected, else the first in the level. **Add Paint to the Level** makes one at the origin, labelled
Zoning, with a layer called Zone. The mode's panel lists the paint's layers -- choose the one the brush lays, rename
one (what `paint()` reads changes with it), remove one, add another; a layer's colour is in the actor's details -- and
sets the brush: its radius in metres, how much a dab adds, 0 to 1, and how much of the radius it paints whole. The left
mouse button paints where the cursor is, on what it points at -- a roof, a street -- else on the paint's plane; Shift
rubs out, and with Alt the button is the camera's. A stroke is one edit to undo. While the mode is on, the paint is
drawn over the level in its layers' colours, seen through what stands on it, the chosen layer the strongest. A city
drawn as a preview whose `.dct` reads the paint follows each dab as the stroke is made; a city baked into cells is
baked again when the stroke ends.

### Moving a city's roads

The **Dream City Roads** editor mode moves a city's roads by hand and writes what moved into its `.dct` (`Overrides.md`, Roads
moved in the text): the city chosen in the mode, else the one selected, else the first in the level. While it is on, the roads
within 500 m of the view are drawn over the streets -- a fill's dark slate, pale grey where the view is unlit, those a hand
moved amber, those the text draws blue, the road picked twice as wide -- as many pixels wide however near or far the view,
and their junctions are handles,
drawn over the roads' lines: a click on a junction, or a point or a + of the road picked, or a few pixels from one, takes it
rather than the road through it. What a click finds is drawn again in each viewport whenever the handles change -- a road
picked, a handle let go of, the text written, the city made again -- not only when its view moves, so a + just come or a
junction put back is found where it now is
(`DreamCity.Editor.RoadEdits.WhatAClickFindsIsDrawnAgainWheneverTheHandlesChangeNotOnlyWhenTheViewMoves`).
Drag a junction to move it: one where only roads the text draws meet moves in both their lines, a point added where none
stands. Click a road to pick it, then drag one of its points, or a green one between two, to bend it there -- a road the text
draws, to move a point of its line or add one; a road a fill laid has a green one halfway along each stretch of it 4 m long or
more, or halfway between two junctions where it has none. A drag is more than 3 pixels either way from where the button went
down, measured where it is let go too, so a short or quick one that brought the editor no move of the mouse still moves it, to
where it was let go; nearer is a click, and the panel says so and that nothing was written
(`DreamCity.Editor.RoadEdits.APressLetGoMoreThanThreePixelsAwayIsADragAndOneNearerSaysItWroteNothing`). A city made by a DreamCity that kept no record of the roads its fills
laid is made again when the mode first reads it, saying so: until then none of them can be bent or taken out. A click that finds no handle picks nothing the city made, its cells' and lots'
actors; the city itself and the rest of the level are picked as ever. Delete takes the point picked out, or the road picked
where a fill laid it; **Draw a Lane** lays a small road point by point, Enter to end it, of the class the panel names -- the
city's Local unless another is chosen, else its narrowest. The
panel lists the city's edits, each with what its last compile said of it -- applied, following another, left out, meeting
nothing -- to go to or take out, and takes out at once those that meet nothing. Each change is one step to undo, the file
written and the city made again. A file written elsewhere since the city was last made from it is not written: the change
was worked out on the city as made, not on that text's, so the mode says so, makes the city again from the file and reads it
again, and the change is made anew on what comes out. A file written elsewhere since the mode read it is likewise read again
rather than written over, and an undo does not write over it either. Nothing is kept in the level
(`DreamCity.Editor.RoadEdits.*`).

### Drawing a city's roads as splines

A city whose roads its `.dct` writes out point by point, `Name = line(...)`, has them drawn as Dream City splines in its map
by `-run=DreamCityDrawRoads -City=<file> [-Map=/Game/...] [-Folder=<City>/Roads] [-Write]`, so a hand can shape them in the
level (above, Following the level). Each road of the network becomes a spline labelled with its name in the folder, its
points as written -- each a straight one, heights kept, closed where the road is -- and its identity, the hash of its name a
road written in the text has, so every block and lot that hangs off it is kept; its statement becomes
`spline("Folder/Name", Class = ..., Level = ..., Title = ...)`. Without `-Write` it says what it would draw and changes
nothing; a spline already at one of the paths stops it. With it, it builds the city from the text as it was and from the
splines, and writes the map and the `.dct` -- the text as it was kept beside it, `<file>.before-splines` -- only where the
two are the same city, every lot in identity and outline. A road it draws is a polyline to start with: a point switched to a
curve in the viewport is read as the curve, within 10 cm. The map defaults to the asset's, `/Game/DreamCity/<file name>_Map`.

## The commandlet

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 compile -City @dreamcity/cities/Island
```

runs `-run=DreamCityCompile -City=<file or package> [-Asset=/Game/...] [-Map=/Game/...] [-NoMap | -Preview]
[-CellSize=<cm>] [-FarCells[=<cm>]] [-NavMesh] [-DiscardHandEdits] [-Verify] [-Report=<file.json>] [-Grammar=<name>]` headlessly.
`-NavMesh` sets the map up for the city's navigation once it is baked -- a partitioned navigation mesh, its bounds over the
city, its data in chunks a cell each (`Navigation.md`, The map); `dcc.ps1 compile -NavMesh` then builds it, only the chunks
whose cells changed (`Navigation.md`, Building it). Without `-NavMesh`, a map whose navigation the bake left behind is told
so (`DCF1005`).
`-FarCells` makes the asset's far cells once it is baked, for a city grown at run time to draw far away (`Runtime.md`, Far
cells): at the size given, else the size they were made at last, else 128 m. `-Grammar`
grows every lot a grammar builds with the one named instead -- the same lots in another style, for comparing styles --
through overrides that last only the run; the city must import it, and reserved lots and landmarks keep theirs. The asset defaults to `/Game/DreamCity/<file name>`, the map to the asset's path and
`_Map`. A map that is already there is loaded first and the city's splines, and the plots for its city actor (`City.md`,
Plots), are read from it; a new one is a partitioned world with a movable sun, a sky light, an atmosphere and fog, and the
editor opens it looking down over the whole city. The city actor there is set to the new asset (or one is added), the
city baked into cells (only drawn by the actor with `-Preview`) and everything saved. `-Preview` is rejected before compilation or saving when that city
already has baked cells in the target map, including unloaded partition cells; use a fresh map for preview or compile
the existing map without `-Preview`. Other cities' cells do not block a preview, and `-Verify` remains read-only. The
editor asks the same question (`DreamCityEditor::CanPreviewCity`) of the Details panel (`DreamCityPreviewGuard.h`).
`dcc.ps1 compile -HLOD` then runs the engine's HLOD builder on the
map (`WorldPartitionBuilderCommandlet -Builder=WorldPartitionHLODsBuilder`, which renders, so it takes a few minutes), for
what else the map holds: the city's cells stay out of HLODs (Into the level for good: cells, above). It fails when the city does
not compile or nothing can be saved; a lot whose grammar fails is reported and left empty. It logs how long the build
took, part by part, and the bake. Like `build` and `test`, it refuses to run while an editor has the project open.

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 verify -City @dreamcity/cities/Island [-Map /Game/...]
```

compiles and builds the city, with the map's splines and ground when `-Map` names one, and writes nothing but its
report (`-Verify -Report`): JSON with the city, when, whether it compiled, the sources it read with the fingerprints
of their text, its errors and warnings, its blocks, lots and pieces, and every diagnostic -- code, severity, message,
file, line, column, how many times it was said and the identities it is about. `dcc.ps1` prints the report as a
compiler would, errors first, and leaves it at `Saved\DreamCity\Verify\<city>.json`; the exit code is 1 when the city
has errors. `compile` writes the same report where it is told with `-Report`, and otherwise where a compile in the
editor would, `Saved/DreamCity/Diagnostics/<source>.json`.

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 shot -Map /Game/DreamCity/Island_Map -Camera "-19000 -19000 4500 -40 55 0" -Warm 120
pwsh -NoProfile -File Tools\dcc.ps1 shot -Map /Game/DreamCity/Island_Map -Camera "-19000 -19000 4500 -40 55 0" -Out Saved\Island.png
```

runs a map in `-game`, its window far off every screen, the camera where `-Camera` puts it (`X Y Z Pitch Yaw Roll`,
cm and degrees), and saves a 1600 x 900 screenshot to `-Out`. A first run on a machine compiles shaders while it draws:
`-Warm` runs the map that long and takes nothing, so the shot after it is not white.

## Auditing a city

```powershell
UnrealEditor-Cmd.exe <project> -run=DreamCityAudit -Asset=/Game/.../City [-Out=<folder>] [-Cell=12800] [-Voxel=25] [-NoHidden] [-Top=15]
```

says what a baked city holds and what of it no one can see (`DreamCity::Project::AuditCity`, `DreamCityAudit.h`), into
`<City>.json` and `<City>.md` in `Out` -- the project's `Saved/DreamCityAudit` unless it says -- and the log. It reads the
city's asset as the bake left it -- the lots' pieces, the dressing's, the lots let go of, every surface -- so what it counts is
what the cells draw, to the piece (`DreamCity.Audit.WhatACityHoldsIsCountedAsTheBakeHoldsIt`):

- every piece once, with the triangles of its mesh as the engine builds it to draw it -- the engine's cube, 12, for a piece
  with none or one not there -- by mesh, by kit slot, by source (a lot's building, the streets' dressing, ground dressed of its
  own, a lot let go of) and by square cell of `-Cell`, a city grown at run time's far cell, by its origin as the bake splits
  them; and the triangles of the surfaces by kind. A kit slot is named from the kits the city keeps, those its lots grow with:
  a piece of the dressing, whose kit is not kept, goes by its mesh's name;
- what is hidden, with its identity, its lot, its mesh and where it stands. **In a building**: for each lot with a building,
  every piece and surface about it is laid into voxels `-Voxel` cm across -- the earth under the lot's base solid -- and the
  outside flooded in from its sides and top; a piece of the lot, or one standing on its ground, none of whose voxels is the
  outside's or touches it is shut in -- a crate inside walls and a roof, and a wall two buildings stand back to back against,
  seen from neither (`DreamCity.Audit.WhatIsShutInABuildingOrSunkUnderTheGroundIsFound`). A building's glass is as closed as
  its walls, and so is a crack narrower than a voxel: the corner of a tower in the few centimetres between it and the next is
  found, as no one sees into it. One open anywhere -- an arcade, a doorway -- lets the outside in: some of what is hidden
  may not be found. **Under the ground**: a lot's piece whose top lies 2 cm or more under the lot's base, and a
  piece of the dressing whose top lies so under the surface of the streets or the ground at its foot nearest its origin.

In the editor, **Window > Tools > Dream City Audit** (`DreamCity.Audit` in the console) audits the selected city actor's city,
else the first in the level: its summary, and what is hidden in it a row each -- why, of what, its mesh, where -- a row clicked
taking the level's viewports to the piece (`DreamCity.Editor.Audit.TheTabListsWhatIsHiddenAndTakesTheViewportsToIt`). It is the
editor's own Slate, needing nothing else.

A city that says `DropHidden = true;` is baked without what an audit finds hidden: the pieces shut in its buildings and sunk
under its ground are taken out of its lots' pieces and its dressing's, said in the log, and kept by identity in its asset
(`FDreamCityExpansion::Culled`), so a lot grown again at run time lays none of them either; everything else is baked as it
would be without (`DreamCity.Audit.ACityThatDropsWhatIsHiddenIsBakedAndGrownWithoutIt`). A lot let go of is the hands', and
keeps all it has.

What no one walking the city sees -- a piece on a roof, in a closed yard -- is not looked for. Finding it means looking from
every place people walk, a few metres apart at eye height, at every piece within reach past every building: some 10^11 steps
of a ray through the voxels for the island's hundred thousand pieces and few hundred places each, unless pieces are looked at a
cell at a time, or the city is drawn from each place into a picture of identities on the graphics card -- and a roof's piece,
which no one walking sees, is still seen from the air, from a window, from a raised road. It is left to the audit's reader.

## The gate

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 ci
```

runs the dependency-free PowerShell tool checks, builds the host, runs every DreamCity test, and compiles every city
in the library into an asset of its own under `/Game/DreamCityCI` (`compile -NoMap`); it fails if any step fails,
including an incomplete automation run or a nonzero editor exit, or if a golden comparison left a `.actual` file
under `Tests` that nobody reviewed. The grammar goldens (`Tests/Grammar`) include `Operators.dcg`, which uses every
operator, rule tail, terminal, mesh fit and fit-string element the language has; the test that expands it fails when
one is added that it does not use.

## Packaging

A city in a packaged game -- the cities to compile for it, the package, a smoke run and what can go wrong on the way
-- is in `Tools/TestHost/README.md`, A packaged game.
