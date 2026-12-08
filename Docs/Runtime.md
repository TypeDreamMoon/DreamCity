# A city at run time

A compiled city is consumed two ways. Baked, it is in the level for good: cell actors, saved with the map, streamed by
the world partition (`Project.md`). Grown, it is made again where it is needed, from its asset alone: in a PCG graph by
the Expand Building node, or cell by cell around the player by `UDreamCityRuntimeComponent`. Both ways make the same
buildings to the bit, for the same asset: the asset keeps what the bake grew the lots with, and one function places
every piece, for the bake and for everything after it.

## What the asset keeps

`UDreamCityData::Points` holds the places people and vehicles go to (`FDreamCityPoint`): every point a grammar or a street
profile marked (`Grammar.md`, Points), on its lot or its road; and, on every lot that is built, or for something, and
marked no door, a door the bake made in the middle of its front, at the line its building stands back to -- an inner lot's
on its longest side -- and, on open ground, an entry in the middle of each street side (`bMade`). Among them is what is no
place to go to, whose tags one list holds, `DreamCity::Places::NotPlaces` (`DreamCityPlaces.h`): a rail along a kerb
(`barrier`), a signal head (`signal`), a lamp (`light`), a street's or, on its lot, one over a shop's front, which the
night lights (By night, below), a public speaker (`speaker`, Query.md, Marked points), an advertisement's face (`ad`, Grammar.md, Ads), and a screen's face (`screen`), kept with the `Size` its point gave it
(`FDreamCityPoint::Size`), where a game may draw a live picture over the screen the kit draws -- the library's bus shelters
mark each face of their advertisements (`Grammar.md`) -- and the bridge to DreamGUI, a plugin of its own in
`Extras/DreamCityDreamGUI` (its `README.md`), stands a world widget at the nearest few turned to the view, fading back to
the kit's screen as they go farther off -- over a face that shows an ad's picture too, the page the ad's brand is given
(`DreamCity::Adverts::BrandOf`), or none, the picture alone; Dream City builds and runs without it. A feature that marks a point for anything but people and vehicles to go to -- a screen, a
light -- adds its tag to that list, or the crowd and the traffic are sent to it. A city grown at
run time grows its buildings' meshes again but keeps the points the bake kept, so its lamps are the bake's. Each lot keeps
what it is for and its story (`FDreamCityLot::Use`, `Story`). Data version 11.

`UDreamCityData::StreetDoors` holds how many doors and driveways open onto each side of each road on the ground, by what the
doors open into -- shops, homes, anything else -- with how long its street line runs (`FDreamCityStreetDoors`,
`DreamCityDoors.h`; `City.md`, Ways out), and `DoorsAlong(Road, bRight)` finds a side by its road's identity and side, as
`FDreamCityConnection::Road` and `bRight` name it: what the crowd and a game read of how busy a street's frontage is. Each
connection says what its door opens into (`FDreamCityConnection::Door`). Data version 39.

`UDreamCityData::Interaction` holds how its pieces are used (Kits.md, How a piece is used; `DreamCityInteraction.h`): an item for
every piece of the lots and of the dressing whose slot says points, a react, carry or door block, at the very transform it is
drawn with, and for every point a grammar marked for someone to use (Grammar.md, Points someone uses), where it was marked --
which is then no place among `Points`. Each item keeps its identity, its transform, its kind -- a template of its slot's, in the
frame its transform places (`FDreamCityInteractionTemplate`) -- what it is (`ItemFlags`), the lot or road it stands on, and the
points of the city's that are its own: a lamp's light, an ad's face and a screen standing in a piece that reacts, the door
point before a door. Kept in bulk, a column each of what items have, sorted by the 16 m cell it stands in and then by
identity: 81 B an item -- identities 16 B each, the transform unquantized -- and about 13 B more for the links and the cells,
some 7 MB for a city of 80,000 items. `DreamCity::Interaction::SpotsOf` lays out an item's points where they are as it stands -- one
laid again every so far as many times as fit along its piece, stretched as it is -- each upright, facing as someone there
faces, with the sides it is come to from; `ItemsIn`, `FindItems` and `FindSpots` find them by cell, by what they are and by
distance across the ground, nearest first, as finding them one by one finds them
(`DreamCity.Interact.Index.FindingThemIsFindingEachOne`). The places people go to (`Agents.md`, Places) take every point of
them as a place, tagged its kind and its own tags: the city's people sit on a bench's seats. Nothing of it runs until something
asks. `DreamCity.Interact.Debug 1` in the console draws, each frame, the points within `DreamCity.Interact.DebugReach`
(30 m) of the view of every city in every world -- each point's room, the way someone there faces, the sides it is come to
from -- and the boxes of the pieces that react and of the doors, in muted colours; `DreamCity.Interact.Report` says, of each
city, how many items it keeps and of what kinds, how many points of each kind, how many react, are carried and are doors, and
how many stand to a cell at the most and on the whole (`DreamCity::Interaction::Report`). Data version 48: a city made before has none, whatever its kits say, until it is baked again
(`DreamCity.Interact.Bake.EveryPieceThatIsUsedIsKeptWhereItIsDrawn`).

`UDreamCityData::Expansion` holds, as the bake left them:

- the city's compiled grammars and the kits they are built from (the compiler, `DreamCityCompiler`, is UncookedOnly and
  never ships);
- the overrides of pieces -- hidden, moved, given another mesh -- by instance identity;
- every mesh the bake asked for and did not find: a piece of one is a box, as it was baked.

A lot's own overrides (another grammar, lot.* values) are already in the asset's lots, and a lot let go of
(`Overrides.md`) grows nothing: it has an actor of its own.

The expansion is written in bulk, as the asset's surfaces and pieces are: the structs' properties in binary, each name
once, behind a fingerprint of the structs' layout and beside a schema of it, each struct's properties in order by name
and kind (`DreamCityBinarySchema.h`) -- 26 KB for the library's island, two grammars and two kits. A build whose
structs are as the fingerprint says reads it straight back; one whose structs have changed since reads it by the
schema, field by field by name: a field added since keeps its default, one gone or of another kind it cannot take is
passed over, an integer becomes a floating point, an enumerator is found by its name. An asset written before there
was a schema (data version 28 and older) whose fingerprint does not match reads as empty and says so
(`LogDreamCity`); baking it again brings it back.

The asset also keeps the meshes and materials drawing may load as soft references in `RuntimeAssets`, outside the
bulk data. Cooking follows those references even when the level has no baked cell actors: kit alternatives, palettes,
overrides, street pieces, polygon materials and the fallback box and material are included; and, for a city with trees
or maps of where its ground's fallen leaves lie, what its leaves are drawn with -- the falling, stirred and whirled leaves'
Niagara systems and the leaf's material -- which the city actor's leaves component names only in code, where no level
saves it. A bake refreshes the list; loading or saving an older city rebuilds it from the data it already holds.

`DreamCity::GrowBuilding(Lot, Expansion)` (`DreamCityBuildings.h`) expands one lot with the grammar it names and that
grammar's kit and places its pieces with `DreamCity::PlacePiece`: the mesh given by hand, else the slot's, else the
rule's; turned into the scope's axes and stretched along them; the engine's unit cube made the slot's box where there is
no mesh; moved by hand last. It runs on any thread. Pinned by `DreamCity.Runtime.Expand.*`: the whole small test town,
with every kind of override, grown again from its asset and gathered as the bake gathers, is the baked town, every
transform to the bit and every triangle. A piece laid with `Fit = Deform` where its scope is bent, and one cut where its
tiling ends, the bake draws as triangles of its mesh -- bent along the curve, keeping the mesh's normals, tangents,
colours and texture coordinates, or cut out of it (`Project.md`, Baking) -- and a lot grown at run time has no mesh
source to bend or cut, a cooked game keeping none; so the bake keeps those triangles in the asset as well, by the piece's
identity (`UDreamCityData::MadePieces`), and the run-time component, growing the lot again, draws them instead of
laying the piece, as the baked cells do (`FDreamCityBuildingTarget::MadeOf`). The Expand Building and City Street Pieces
nodes, which give points, still give such a piece on its chord.

## A lot's collision

A city of a few thousand buildings lays close on a million pieces. Each with a body of its own, a cell streaming in stalls
the game: the physics takes in every new body as it steps, on one thread, tens of milliseconds a cell, the game waiting on it.
So the pieces of a lot that stand still give their meshes' simple shapes to bodies of the lot's own, a few for the lot where
it had hundreds; what the street profiles place that stands still gives them to its stretch of road's, the sub-edge it keeps as
its lot; and only what must stand alone keeps a body of its own -- how each piece collides as its slot says, or as where it
stands says (`Kits.md`, How a piece collides). Below, a lot is either. A city of three million pieces, each a body, is so some
35 thousand bodies of its lots' and roads' -- two million shapes -- and 23 thousand pieces of their own: street lights and
bicycles whose convex shapes fill too little of their boxes.

- **Each shape where its piece stands.** A merged piece's mesh gives its spheres, boxes and capsules, and a convex shape as its
  box where it fills enough of it (`DreamCity::Collision::ShapesOf`), each moved to where the piece stands; stretched unevenly,
  a sphere or capsule is the box round it. Nothing of them is cooked: a lot's body is spheres, boxes and capsules alone.
- **Boxes made one.** Boxes of one plane, size and turn that meet edge to edge -- a wall's panels, along it and up it -- are one
  box, which remembers each panel's part of it; a box wholly in another, a window's frame in its wall, is left out.
- **Bodies a hit tells apart.** A lot's shapes of one physical material are a body, of no more than 255 shapes
  (`MaxShapesPerBody`: a hit tells its shape by a byte, `FHitResult::ElementIndex`), more bodies for more, from the ground
  up; a lot of more than eight bodies in a cell is said (`DCF1001`), most likely of too many materials.
- **Baked with the cell.** A baked cell keeps a component a body (`UDreamCityLotCollisionComponent`, `ADreamCityCellActor::
  LotCollision`), its body setup its own, nothing to cook; the instanced meshes of its merged pieces collide with nothing
  and are drawn as before. A city grown at run time merges each cell as it is grown, before it is told drawn, and its bodies
  go with it. A cell baked before lots were merged keeps a body a piece until it is baked again (`DCF1003`, said as it is).
- **A hit is a piece.** A hit on a lot's body is the piece where it hit (`DreamCity::Collision::PieceOf`,
  `UDreamCityLotCollisionComponent::PieceAt`): its shape's piece, or, on a box made of several, the one whose part holds the
  point. The world's interaction resolves such a hit so (`Interaction.md`, Pieces changed). `Hit.Component` is the lot's body
  and `Hit.Item` no instance; a trace that asks for complex collision meets the simple shapes; a piece that must be hit as its
  mesh is says `Collision = Own`.
- **A piece hidden.** A piece hidden, drawn with another mesh or moved has the shapes that are its alone put off with it, and
  on again as it is put back (`DreamCity::Collision::SetPieceCollision`, what the interaction calls through
  `DreamCity::Drawn::SetPieceCollision`). A panel in a box made of several cannot be: its wall stays. A piece the game hides
  that must go with its collision says `Collision = Apart` -- a shop's front a room opens -- its shapes then never made one
  with another's, nor left out within one. A piece that moves -- knocked over, carried, broken -- keeps a body of its own
  whatever its `Collision` says (`Kits.md`, `DCK2351`).
- **Moved by hand.** A cell played in the editor whose merged pieces were moved by hand since it was baked has their
  collision where the bake left them until the edits are adopted and the city baked again (`DCF1002`).

Pinned by `DreamCity.Collision.*`: what a kit says, how a group's pieces collide where it says nothing, the shapes a mesh gives,
boxes made one and those left out, bodies of no more than 255, a hit found again as its piece, a piece put off and on in a world
being played, a baked cell's bodies and a grown one's.

## The ground looked down at

A game looking down -- for where a mark lands, a foot stands, a thing dropped comes to rest -- finds a city's ground by
`DreamCity::Ground` (`DreamCityGround.h`):

- `CollisionAt(World, Point)`: whether the ground of what the world draws of its cities collides under Point yet
  (`EDreamCityGroundCollision`): a cell drawn there whose ground collides (`Ready`); one drawn whose ground is still being cooked
  (`Cooking`); or none drawn there (`NotDrawn`). A baked cell's ground, a mesh cooked as the city was baked, collides as it
  streams in; a grown cell's, or a preview's in a game, is cooked as it is drawn on another thread and collides a few frames
  on -- or in the frame it is drawn where the project says so (`UDreamCityGroundSettings::bCollideAtOnce`, Project Settings,
  Dream City Ground), at the cost of the cooking then.
- `HeightsAt(City, Point, Out)` and `HeightAt(City, Point, Z, Below)`: the layers of a city's ground over a point from its asset
  (`UDreamCityData::Surfaces`), drawn or not -- a raised road's over the street under it, highest first; what faces up, of the
  kinds that are ground (`IsGround`: not a building's, a wall's or a pier's, a lamp, a wire, glass, rails or lettering) -- and the
  highest no higher than Below: what a ray down finds there once its cell collides, to two centimetres, but for a piece standing
  on it. Its triangles are found by a grid of 8 m made the first time a city is asked of, kept beside it, made again as the city
  is baked again; any thread.
- `Trace(World, Point, Options, Out)`: a ray down (`FDreamCityGroundTrace`): on a channel, hitting anything; or the city's
  ground alone, traced down past what its cells' surfaces draw that is no ground -- a roof, a wire over the street -- from as high
  as Options says, under a raised road finding the street.

The ground a cell draws collides on every channel (`BlockAll`); what it draws as decals -- the road's paint -- on none, so a ray
down passes through it. Pinned by `DreamCity.Ground.*`: the layers of a test town and a raised road over it, and the town drawn
looked down at a metre apart everywhere, on Visibility and on Camera, never stopping at a decal, to two centimetres of its
asset's height, in the frame it is drawn where the project says so.

## In PCG

| Data | As | Where |
| --- | --- | --- |
| A lot | a Polygon2D, its fields as `DC/*` attributes | `DreamCityLotData.h` |
| A road network | a PCGEx cluster and its roads as paths | `DreamCityNetworkData.h`, `PCGEx.md` |
| A building's pieces | points | Expand Building |
| A building's polygons | a dynamic mesh | Expand Building |
| A road's street pieces | points | City Street Pieces |
| The streets and the ground | a dynamic mesh | City Surfaces |

**Expand Building** (`UDreamCityExpandBuildingSettings`, a runtime module, so a packaged game can run it) takes lots on
its Lots pin and the city's asset (`City`, overridable) and gives, per lot and in their order, a point data with the
lot's tags: a point per piece at the piece's transform, with `DC/Mesh` (the mesh as a soft object path -- a box names
`/Engine/BasicShapes/Cube.Cube`, stretched to its slot as the bake draws it), `DC/InstanceId`, `DC/LotId`, and
`DC/Material0`, `DC/Material1` and on -- each material slot's material as its kit slot and palettes make it, none for
the mesh's own; always at least four of them, so a spawner set to four finds every one -- `DC/Tint`, the piece's
tint as a linear colour, white when its rule gives none, `DC/Grime` and `DC/Rise`, its grime and how high it stands
over its ground (`Kits.md`, Grime), 0 when it has none -- a window's rise whatever its grime -- and `DC/Light`, a window's
light (`Kits.md`, Lit windows), 0 for any other piece. A Static Mesh Spawner set to take its mesh from `DC/Mesh`, its
material overrides from those and its instance data from `DC/Tint`, `DC/Grime`, `DC/Rise` and `DC/Light` (the instance data
packer by attribute) draws them; it knows nothing of decals, which it draws as its own settings say. On its `Polygons` pin it gives what the lots' grammars made of polygons -- a `poly()`, a roof, a tiling's cut
edge -- every lot's of the execution in one dynamic mesh (`UPCGDynamicMeshData`), gathered as the bake gathers them, a
section per material in the material it is drawn in: as many triangles as the bake drew of them. The materials, and the
first material of every mesh a kit or a rule names, which a tiling's cut edge is drawn in, are found when the node
prepares, so nothing is loaded on a worker; a mesh given by hand to a piece whose cut edge is drawn in it is the one thing
looked up there. The PCG Geometry Script Interop plugin's Spawn Dynamic Mesh draws it. The asset is loaded on the game
thread; lots grow on any. Preparation snapshots the expansion and detached lot identities on the game thread, so every time
slice uses the same revision even if the editor rebakes the asset during generation. The expansion is not copied per
execution: every execution and runtime component of one revision shares one immutable copy
(`UDreamCityData::GetExpansionSnapshot`), made again when the revision changes or the asset is loaded or undone. The
node is not cached: a bake changes the asset under the same path.

**City Lots** (`UDreamCityCityLotsSettings`) gives the lots Expand Building takes: those of the city's asset whose
corners' centre lies in the bounds the graph runs in -- a partition's cell on a partitioned component, by X and Y and
half-open, as a city grown by the component below counts it -- one Polygon2D per lot in the asset's order, the lots let
go of left out; with `bInBounds` off, or no bounds, every lot (`DreamCity::LotsInBounds`). Preparation copies the selected
lots before worker execution, so replacing the source arrays cannot invalidate a running node. Each lot is tagged with
the bake it was taken from (`DC/Revision=<n> <asset>`, `DreamCity::RevisionTag`). The two nodes prepare at their own
times, so an asset baked in between would grow lots of one bake with grammars of the next: Expand Building says so in
the log and on the node, once an execution, and the next execution grows the lots with the grammars they were baked
with.

**City Street Pieces** (`UDreamCityStreetPiecesSettings`) gives what the street profiles placed along the roads -- lamps,
trees, bollards, kerbs, which the bake keeps apart from the lots' pieces in `UDreamCityData::StreetPieces`, with what the
open ground's and the yards' grammars placed (`City.md`, Yards) -- as the same
points Expand Building gives, so one spawner draws both: a point per piece at the transform the bake gave it, with
`DC/Mesh`, `DC/Material0` and on, `DC/Tint`, `DC/Grime`, `DC/Rise`, `DC/Light`, `DC/Shown`, `DC/InstanceId` and, as `DC/LotId`, the road's sub-edge it
stands on -- a yard's piece its lot --
(`DreamCityPieceData.h` writes them for both nodes). They are not grown again, so there is nothing to feed it: it takes
the pieces whose origins lie in the bounds the graph runs in -- a partition's cell on a partitioned component, by X and Y
and half-open, so a cell holds the pieces the bake and the run-time component put in it (`DreamCity::StreetPiecesInBounds`)
-- or every piece with `bInBounds` off, in one point data. Preparation copies them before worker execution, as City Lots
does. They are the bake's, not grown again: a street profile dresses the scopes of a road the layout shaped, which the
asset does not keep, so there is nothing for a graph to grow them from but what the bake grew.

**City Surfaces** (`UDreamCitySurfacesSettings`) gives the streets and the ground -- every surface of the asset but the
buildings', which Expand Building gives: carriageways, sidewalks, the ground, markings, decks and tunnels, what the street
profiles made of triangles -- a section per surface in the material the bake drew it in: the triangles whose middles lie
in the bounds the graph runs in, as City Street Pieces counts its pieces, or every one with `bInBounds` off
(`DreamCity::SurfacesInBounds`). On `Surfaces`, what is solid, as one dynamic mesh for Spawn Dynamic Mesh; on `Decals`, the
surfaces whose material is a decal -- the streets' paint -- as another, for **Spawn Decals** (`UDreamCitySpawnDecalsSettings`)
to draw as the bake and the preview draw them ([Roads.md](Roads.md#paint----dreamcityroadpaint)): a dynamic mesh component
on the target actor, the one the graph runs for unless told, that nothing collides with, that casts no shadow and that
neither ray tracing nor distance fields know; the PCG component keeps it, and takes it away when it generates again. Spawn
Dynamic Mesh would draw the paint casting shadows and met by traced rays, and has nothing to say otherwise: with hardware
ray-traced shadows, the paint would draw darker in the sun than the road beside it. A graph drawing `Surfaces` alone draws
no paint; paint on a `Decals` pin that leads nowhere is said on the node and in the log
(`DreamCity.Runtime.Expand.PaintOnADecalsPinThatLeadsNowhereIsSaid`). Its materials are loaded, and asked whether they are
decals, when it prepares. So a graph can draw a whole city from its asset -- City Surfaces, City Lots and Expand Building,
City Street Pieces -- with a Static Mesh Spawner, Spawn Dynamic Mesh and Spawn Decals.

The plugin's content holds the three wired together, `/DreamCity/PCG/PCG_DreamCityBuildings`: a graph parameter `City`
feeding City Lots, Expand Building and City Street Pieces, and a Static Mesh Spawner taking `DC/Mesh`, `DC/Material0` to
`DC/Material3`, and `DC/Tint`, `DC/Grime`, `DC/Rise` and `DC/Light` as the instances' custom data from the last two.
Put it on a PCG component, set its `City`, and make the component partitioned with Generate at Runtime: each cell of
the partition grid grows its own lots as the world partition streams it in, and the spawner's instances go with the
cell. Materials made for meshes placed one by one need Used with Instanced Static Meshes before a game can draw them
on the spawner's instances (the cell bake sets it; here it is the project's to set). `dcc.ps1 graphs` makes the graph
again (`-run=DreamCityGraphs`); what it writes under `Content` is committed.

### Does PCG's time slicing cover it?

Not by itself. PCG's executor gives graphs a budget per frame (`pcg.FrameTime`, 5 ms in a game), but it looks at the
clock only between calls to an element's Execute: a call runs to its end, however long. And an element that may run on
a worker can still be picked to run on the game thread, inside the frame. An Expand Building that grew all its lots in
one call would cost a whole cell's growth in one step: on the library's island, the busiest 128 m cell's 27 lots take
6 ms on one thread.

So the node grows one lot per step and hands control back once `ShouldStop()` says the time is up; PCG's budget then
reaches between lots, and its smallest step is one lot: 0.6 ms for the island's dearest. Pinned by
`DreamCity.Runtime.Expand.TheExpandBuildingNodeGrowsLotsAsTheBakeDid`, which runs it with no time to spare and counts a
step per lot.

## Grown around the player

`UDreamCityRuntimeComponent` grows a baked city cell by cell. Add it to the city actor (its `City` is then the actor's)
or to any actor with `City` set; in a game, a city actor with one draws no preview. In a world being played each cell it
grows is told drawn to the world's interaction once its pieces are placed (`DreamCity::Drawn::TellDrawn`), and gone as it
is dropped: its pieces are used, knocked over and carried as a baked cell's are (`Interaction.md`) -- and the city actor's
far view hides its buildings there (Far away, below).
The asset and streaming sources use world coordinates. Generated components keep those coordinates even when their
owning actor or the runtime component is translated, rotated or scaled; moving the holder does not relocate the city.

Each preparation copies the lots and street data into a private snapshot and takes the revision's shared expansion
(above). Worker tasks keep reading that snapshot while the editor rebakes the shared source asset, including during
PIE. On the next update after its revision changes, the component waits for the old tasks, removes the old cells, and
prepares the new revision.

- The ground is cut into square cells of `CellSize`, the bake's 128 m by default; changed while the city grows, the
  city is prepared and cut again, as for a new revision. A lot belongs to the cell its corners'
  centre lies in, so each lot is grown once, whole, by one cell.
- A cell within `LoadingRange` of a streaming source is wanted: the world partition's streaming sources, the players'
  views in a world without one, or points given by `SetSources`. It is dropped once it is further than `LoadingRange`
  and half a cell, with whatever of it is still queued.
- A wanted cell gets its streets and ground from the asset's surfaces, split as the bake splits them, with what the
  street profiles placed along them (`UDreamCityData::StreetPieces`, baked, never grown again; the ones bent along their
  road are surfaces of the `StreetPiece` kind, drawn with the rest), and its lots queued by identity, each once however
  many sources or updates ask for it.
- Queued lots grow on worker threads (`GrowBuilding`). Each update places at most `LotsPerFrame` (4) of those
  finished, in the order they were queued; and it draws at most one cell's streets. So a cell streaming in is spread over
  frames instead of landing in one, and a few heavy buildings are spread as many light ones are. The pieces go into an
  instanced mesh per mesh and set of materials; the polygons placed in one update into one dynamic mesh, collision
  cooked off the game thread.
- A placed lot's pieces are added to their instanced meshes at most `PiecesPerFrame` (1000) an update, in the order
  the lots were placed; a lot is placed once the pieces still waiting and its own fit in one update's, or alone when
  none wait. Adding a piece makes its body in the physics scene too, and that is what placing costs: a thousand pieces
  a few milliseconds. Before, a lot was placed whole, and the island's dearest update added three lots' pieces in one
  go, 26.6 of its 28.4 ms (`DreamCity.Runtime.Stream.PlacedPiecesAreAddedAFewAnUpdate`).
- The meshes and materials the city names are loaded ahead, asynchronously, when the city is first prepared; nothing is
  drawn or placed until they are in.
### Far away

Beyond what grows, the city is its city actor's far view, as a baked city's is (`Far.md`): every building as the boxes of its
masses, its ground, its lights and its traffic, the whole city at once, from what its asset keeps -- every compile keeps them,
baked into cells or not. Where the city actor has a runtime component, its far view cuts the city as it does, at its
`CellSize`, and hides each building in the cell its lot grows in, with the lights on its lot, once the component tells that
cell drawn; and shows them again the moment it is dropped (`DreamCity.Far.Runtime.*`). A runtime component on another actor
is heard by the city actor of the same city, at the bake's cell size; with no city actor there is no far view. (Before,
the component drew far cells of its own, coarse meshes the editor made; they are gone, and an asset or level that kept them
loads without them.)

What a cell holds is kept as a baked cell keeps it -- per mesh, every piece's identity, lot and transform, in order --
so it can be compared with the bake: `DreamCity.Runtime.Stream.CellsGrowAroundTheirSourcesAsTheBakeGrewThem` grows the
small town and finds every baked piece in it, in its lot's cell, to the bit, and every triangle of the bake's surfaces;
`DreamCity.Runtime.Stream.StreetPiecesAreDrawnWithTheirStreetsAsTheBakePlacedThem` finds every piece the street
profiles placed in the cell of its origin, drawn where the bake put it with the materials its road drew.

### What a cell costs the game thread

`DreamCity.Runtime.Stream.TheIslandsBusiestCellStreamsInAFewLotsAFrame` streams in the island's busiest cell -- 26 lots,
2723 pieces -- at 4 lots and 1000 pieces an update, the city prepared and its meshes loaded first, then drops it, and
prints what the updates cost. On an Intel Core Ultra 7 270K Plus (24 threads), editor build, `-nullrhi`, the test
world's physics scene making and destroying every piece's body:

| | |
| --- | --- |
| The dearest update streaming it in | **3.1 ms**: placing 4 lots and adding their pieces |
| Updates the cell is felt in | 8 |
| All of them together | 15.5 ms |
| The dearest update dropping it | **5.5 ms**: taking 1000 pieces out of their instanced meshes; 3 updates, 14.7 ms in all |
| Growing the 26 lots at once on one thread, for comparison | 3.6 ms |
| The dearest lot | 0.43 ms |

Before pieces were added and taken out a budget an update, a lot was placed whole and a dropped cell destroyed at
once: in the game, the dearest update placed three lots in one go, 28.4 ms, 26.6 of them adding their pieces, and one
dropping a cell took 22.2 ms.

`-nullrhi` leaves the render thread's share out. The numbers move from run to run -- the dearest update by a few
hundredths of a millisecond, the total by up to one -- and are printed every run (`LogDreamCity`), so they can be read
again on other hardware.

## By night

The library's materials read the time of day from one collection of parameters, `/DreamCity/Materials/MPC_DreamCity`:
its `Hour`, the hour of the day, 0 to 24 (noon unless set), and its `Night`, how dark that hour is, 0 by day and 1 at
night, between at dusk and dawn. What gives light at night gives it as it darkens (`Kits.md`, The library's meshes), and a
building's windows are lit as the hour says (`Kits.md`, Lit windows). A city's actor sets both with its
`UDreamCityNightComponent` (`DreamCityNight.h`).

There is one time, the component's `Hour`, and `Night` is always worked out from it: the sun stands 90 degrees up at noon
and 15 an hour lower either side (`DreamCity::Night::ElevationAt`), and it is light with it 4 degrees up, dark from 6
under the horizon, smoothly between (`FromSunElevation`, `FromHour`) -- light from 6:16 to 17:44, dark from 18:24 to
5:36, half dark at 18:04 and 5:56 (`Environment.md`, The time of day). The hour comes from, in turn:

- the level's sun, with `bFollowSun` (on): its directional light that is the atmosphere's sun, else its first, at the
  hour it stands at on that path (`HourFromSun`) -- after noon while it sinks, before while it climbs, and when first seen
  on the side of noon `Hour` is on. It sets the hour when it is first seen and whenever it moves, and all the while where
  no clock is followed, so a sun that stands still does not hold the day back;
- else the world's city clock, with `bFollowClock` (on), where the world has one (`IDreamCityClock`): the agents'
  (`Agents.md`, The city's clock), in a game and in Play In Editor; the hour runs on as the clock does;
- else `Hour` as it is set.

Where the hour is not the clock's, the clock is set to it, so the agents, and what goes by them, go by the hour the
windows are lit by: a city's night and its agents keep one time
(`DreamCity.Night.TheCityGoesByOneHourTheSunsTheClocksOrTheOneSet`). A level whose own day and night sets the collection
turns `bSetMaterials` off, and sets `Hour` and `Night` together as `FromHour` does.

To look at a city by an hour of its night, `DreamCity.Hour` in the console -- or `-ExecCmds` -- holds every city's night at
that hour, 0 to 24, over its sun and its clock, the clock held to it; -1, as before. `DreamCity.NightLight.Shops`,
`.Windows` and `.Lamps` are factors of each city's own light of each (below), 1 unless set: 0 to see the rest without it,
as the street lamps alone (`DreamCity.Night.TheConsoleHoldsTheHourAndScalesEachLight`).

A street profile marks where a street light sheds light with `point("light")` under its lamp, and the bake keeps the
place; the library's `Boulevard` and `Street` mark each lamp's, 8.3 m up at its arm's end. A building's grammar marks a
light over a shop's front the same way, and the bake keeps it on its lot: the library's towers over each shop front onto a
street, its machiya under the eaves over each way in, its medieval houses over each shop; a light open ground marks -- a
square's column -- the bake keeps on no lot, a street light. While it is dark the component
stands a light of its own at each of the `MaxLights` lights nearest the view (256, up to 1024), within `Reach` (500 m),
moved every `Interval` (a quarter of a second) as the view moves (`DreamCity::Night::Nearest`): as many of the shops' as
the city says (`ShopLights`, below), nearest first, of those whose shops are open or held open (`Life.md`), and the
street lights' the rest -- none at a light point put off by its
identity (`SetPointOff`), its lamp knocked over (`Interaction.md`, Knocked over). How near is measured across the
ground, so a view high over the city is as near its lamps as one on its streets
(`DreamCity.Night.Light.AViewHighOverTheStreetReachesItsLampsAsOneOnItDoes`); by default every lamp of a town of a few
hundred, some 300 m across, has a light from anywhere over it, and a city of thousands its nearest 256
(`DreamCity.Night.Light.ByDefaultATownOfAFewHundredLampsIsLitWholeFromOverIt`). Lit so, towns of 90 and 150 lamps cost the
GPU at most about half a millisecond more than 48 lights within 150 m did, without MegaLights. Those before the view come first,
with those no more than 10 m behind it, whose pools still reach before it; those farther behind only while there are
lights to spare. In a game the view is the first player's camera, looking the way it looks; in the editor, where the last
view was drawn from, every way alike (`DreamCity.Night.Light.TheLightsBeforeTheViewAreLitFirst`). They are spot lights,
each shining straight down from its lamp: full within `InnerConeAngle` of straight down (20 degrees), fading to none at
`OuterConeAngle` (45), so the ground under each lamp has a pool of light of its own and the road and sidewalk between
lamps are darker (`DreamCity.Night.Light.EachLightShinesStraightDownInItsCone`). A street light's is `Intensity` (2700
candelas) times `Night`, `Radius` far (26 m), the `ShadowedLights` nearest of them casting shadows (none unless asked:
each costs a shadow of its own); a shop's warmer, `ShopIntensity` (1500 candelas), `ShopRadius` far (10 m), casting none.
What a cone sends out is `DreamCity::Night::SpotFlux` (`Environment.md`, How much light, and whose). The rest of the lamps
are lit by their lenses alone (`DreamCity.Night.Light.TheNearestShopLightsShareTheBudget`). To weigh what the lights cost,
the console's `DreamCity.NightLight.MaxLights` (up to 4096), `.Reach` (cm) and `.Shadowed`, 0 or more, stand over every
city's `MaxLights`, `Reach` and `ShadowedLights`, and -1 gives each its own again; `DreamCity.NightLight.Report` logs, of
each city, how many street lights and shops' fronts it marks, how many lights stand now, how many of them over the shops'
fronts and how many casting shadows, how many of the street lights and of the shops' fronts within reach it leaves dark
-- the street lights' by `MaxLights`, the shops' by the city's `ShopLights` too -- and by what
(`DreamCity.Night.Light.TheConsoleSaysHowManyShineHowFarAndHowManyCastShadows`).

**A light that says how it shines.** A `point("light")` may say how its light shines (`Grammar.md`, Lights): down in a cone
of its own, `Cone`, or all round, `Shine = Round`; as far as `Reach`; `Bright` as bright as the night's street light -- or
shop's light -- times the city's `Lamps` or `Shops`; from a source `Source` round. The bake keeps it with the light
(`FDreamCityPoint::Light`), and the component stands such a light at it: a spot in its own cone, as far and as bright as it
said, or, shining Round, a point light, no spot, lighting all round it -- the ground, the walls and the trees -- out to its
reach; what it did not say as the night says. A light that said nothing shines as above, to the bit, as every light did
before lights could say how they shine; a city baked before then has none that said anything
(`DreamCity.Night.Light.EachLampShinesAsItsPointSaid`). Both kinds share the budget: the `MaxLights` nearest the view, the
shops' as many as `ShopLights`, whichever way each shines, the nearest street lights casting shadows as many as
`ShadowedLights` -- with MegaLights every one. A lamp keeps its light while it is lit, and a light let go of goes to a lamp
of its kind: the component keeps its spots and its lights all round apart, a light never turning from one into the other
(`LampLightAtStreetLight`, `LampLightAtShopLight` the light at a lamp of either kind; `LightAtStreetLight` and
`LightAtShopLight` a spot's alone). With MegaLights a light all round costs about what a spot does, its shadow traced as a
spot's is; without them, a light all round casting a shadow costs more than a spot -- six faces to a spot's one -- which is
why only the nearest cast shadows.

A lamp keeps the light it has for as long as it is among those lit: as the view moves only the lamps coming in and going out
of the lit take or let go of a light, the light let go of the next to come in, and no light moves from one lamp to another
while both are lit (`DreamCity.Night.Light.EachLampKeepsItsLightWhileItIsLit`). MegaLights, which carry what each light lit
from frame to frame, would take a light moving between lamps for one going out and another coming on, a smear.

**With MegaLights** (`bMegaLights`, on by default). Where the renderer can light with them, the component turns the world's
MegaLights on itself, whatever the project says -- a post-process of its own, unbound and below every other -- and lights
up to `MegaLightsMaxLights` (1024, up to 4096) instead of
`MaxLights`, every street lamp's light casting a traced shadow and a shop's none
(`DreamCity.Night.Light.WithMegaLightsEveryStreetLightCastsAShadow`). MegaLights cost the GPU much the same however many
lights there are, and a shadow on top almost nothing: in the plugin's Night city and the A+D blocks, every lamp lit cost
0.33 to 0.47 ms with them and their shadows some 0.04 ms more, where every lamp casting a traced shadow without them cost
several milliseconds. What the lights cost the game thread still grows with them. Whether the renderer can is asked as it
asks itself for a view (`DreamCity::Night::CanUseMegaLights`; `MegaLights::IsEnabled`, `MegaLights.cpp`): MegaLights allowed
(`r.MegaLights.Allowed`) and its shaders made for the platform, and rays to trace -- hardware ray tracing with MegaLights
tracing by it, or the project's distance fields with `r.MegaLights.SoftwareRayTracing.Allow`; where it cannot, the lamps
are lit as they are without, and the report says MegaLights are unavailable. The console's `DreamCity.NightLight.MegaLights`,
0 or 1, stands over every city's `bMegaLights`, and `.MegaLightsSupported`, 0 or 1, over what the renderer says of itself;
the report says whether each city's lamps are lit with them.

**The level's own volumes have their say.** A level's post-process volume that turns MegaLights off where the view is has
its way, and DreamCity follows it: where it would light every lamp with them, the city lights them as without --
`MaxLights`, `ShadowedLights` -- and takes away its own post-process, so a level that turns MegaLights off pays nothing for
lamps lit and shadowed as if they were on. It is asked as the renderer heeds the volumes for a view there, each time the
lights are moved (`DoPostProcessVolume`, `World.cpp`): in the order they are blended, lowest priority first, every enabled
one that sets MegaLights -- unbound, by its blend weight; bound, where the view is within it or its blend radius -- says
over the one before, and the last has its way. The report names the volume, `MegaLights off by the level's <actor>.<volume>`
(`DreamCity.Night.Light.TheLevelsOwnVolumeTurningMegaLightsOffHasItsWay`).

How brightly the city gives light at night is its own: in its `.dct`, `Night = night(Shops = 1, Windows = 1, Lamps = 1,
ShopLights = 8)` -- what it does not say as here -- kept by the bake (`UDreamCityData::NightLight`, `FDreamCityNightLight`,
`DreamCityNightLight.h`). The component gives the materials each factor, as the collection's `ShopGlow`, `WindowGlow` and
`LampGlow`, and its lights as much:

| | Lit by it |
| --- | --- |
| `Shops` | a shop's front -- a window whose light says it is one (`Kits.md`, Lit windows) -- the neon of its sign, its screen and its lightbox, and the lights over the shops' fronts |
| `Windows` | the buildings' other windows, and glass lit at night that is no window's |
| `Lamps` | a street lamp's lens, a column of light, and the lights standing under the street lamps |
| `ShopLights` | how many of the lights near the view are the shops' fronts', 0 to 256 |

Each is a factor, 0 or more, of the light the library gives it (`DreamCity::Night::GlowOf`; a library material says what it
lights as with `NightGroup`, `Kits.md`), so a city that says nothing is lit as the library lights it
(`DreamCity.Night.Light.ACityLightsItsShopsWindowsAndLampsAsItSays`). A negative factor, a count that is no whole number
from 0 to 256, or anything else said in `night(...)` is an error (DCT2006, DCT2004).

A piece laid `Shown = Day` or `Shown = Night` (`Grammar.md`, Terminals) is drawn by day alone or by night alone: a cafe's
tables set out, its chairs stacked. Its instance group is its own (`FDreamCityInstanceGroup::Shown`, data version 40), and
every path that draws one -- the cell bake, a city grown at run time, the preview -- hands its instanced mesh to its world's
`UDreamCityShownSubsystem` (`DreamCity::ApplyShown`), which keeps it out of HLODs, which cannot switch, and shows it while
its time is, hidden and colliding with nothing while it is not. The world's night is the night component's: its `Night`,
how dark its `Hour` is (`Environment.md`, The time of day), or the collection's where `bSetMaterials` is off and the level
sets it -- one time of day for the lamps, the windows and what is set out -- falling once it reaches 0.6 (about 18:07)
and lifting once it is down to 0.4 (about 18:01 at dusk), so a dusk lingering between switches nothing back and forth; a
world with no night component stays day. A baked cell hands over its meshes as it is loaded or streamed
in, and takes them back as it goes; a cell a city grown at run time drops is hidden for good. In PCG each piece says
`DC/Shown`, 0 always, 1 by day, 2 by night, for a spawner to show as the time of day does
(`DreamCity.Life.Night.ByNightWhatIsPackedAwayShowsAndByDayAsItWas`). The points someone uses of such a piece go off and
on with it (`Interaction.md`, A city's).

## Rounds

A game played over rounds in one city -- the same streets, worse each time -- draws what a city shows in some rounds alone
as its round says: a piece laid with `Rounds` (`Grammar.md`, Terminals), and what a lot's variant lays in its own (`City.md`,
Variants). Its instance group is its own (`FDreamCityInstanceGroup::Rounds`, data version 65) and goes to the world's
`UDreamCityShownSubsystem` as a piece shown by day or night does (`DreamCity::ApplyShown`): shown while the round is one of
its own and its time of day is, hidden and colliding with nothing while not; the first round till a game says another.

A game says it with `UDreamCityRoundSubsystem::SetRound` (`DreamCityRounds.h`, DreamCityInteraction), which switches the
pieces, sets the round's look and tells `OnRoundChanged`:

- **What is shown.** Such a group is no part of the navigation the city bakes -- it may be gone -- and the subsystem marks
  where each shown one that collides stands as an obstacle to the runtime navigation (`SetShutMarks`), again whenever what
  is shown changes.
- **The look.** Each round has a look, `FDreamCityRoundLook` -- `Peel`, `Cracks`, `Glitch` and `Damage`, 0 to 1 -- from a
  `UDreamCityRoundSet` the game gives (`SetRoundSet`), else the defaults (`DreamCity::RoundLook::Default`: nothing in the
  first round, more each round after). They are set on `MPC_DreamCity`'s `RoundPeel`, `RoundCracks`, `RoundGlitch` and
  `RoundDamage`, which the library's masters that wear read (`DreamCityRoundWear.h`): a surface's skin peeled in patches
  fixed over the world that spread as `Peel` grows, to what lies under it -- its own colour greyed by `BareDesaturate`
  (0.6) and darkened by `BareDarken` (0.55), or `BareColour` as `BareOverride` says -- dark cracks, and greyed and dimmed
  by `Damage`. They read one tiling noise (`T_DreamCityWearNoise`, a tile 20.48 m across, laid over the axis a surface
  faces most along), and only while the round wears something, so the first round reads none of it. A material's
  `RoundWear`, 1, says how much of it it takes -- 0 for what no round wears, the street surfaces laid as ground among them
  -- and `RoundWearUp`, 0, how much of that what faces up takes. A pack's own master is given the same wear by
  `DreamCity::RoundWear::AddToMaster`. `Glitch` is for screens and the far view.
- **The far view** reads the same round (`GetRound`, `OnRoundChanged`); what it draws of each round is its own (`Far.md`).

(`DreamCity.Rounds.ByRoundWhatIsShownInItShowsAndCollides`, `DreamCity.Rounds.AVariantsLotGrowsItInItsRoundsAndItsOwnInTheRest`)

## The interaction

The world's interaction, `UDreamCityInteractionSubsystem`, is made with every world and asks nothing of a game to work: the
cells drawn tell it their pieces, the city's people use its points, what drives into a piece knocks it over. A game adds a
`UDreamCityInteractionComponent` to a city actor where the city's points held and pieces changed are to be kept over a save;
a `UDreamCityInteractorComponent` to a player, which binds no input and plays nothing -- the game's input calls it, and its
animation plays what it says; and, with rules of its own, gives the interaction `SetPolicy` for who may use what,
`SetDoorRule` a layer of the doors' locks, `SetHomeRule` who lives behind a home's door (`Interaction.md`).

## A board a game writes on

A board is a screen a game puts lines of its own on, between the board's own: a city's grammars mark it
`point(("screen", "board"), Size = (w, h))`, and a game names it by an anchor of its city's (`City.md`, Anchors) -- the board
is the screen so marked nearest the anchor's place, within 80 m, the lower point first where two are as near
(`DreamCity::Boards::FindScreen`). The board's lines come from the world's `UDreamCityBoardsSubsystem`:

- `Configure(Board, Rows, BeatSeconds)`: how many lines it shows (6) and how long each takes to crawl in (1.5 s);
- `SetAmbientEntries(Board, Lines)`: its own lines, shown in turn, again and again;
- `InjectEntry(Board, Text, HoldBeats)`: a game's line, the next to come in after the one crawling in now -- at the same
  pace, in the same place, a line among the board's own -- and once it is wholly in, the board stands still `HoldBeats`
  beats (1) before it crawls on. Lines injected while others wait come in in their order. It answers whether the city has
  that board.

`OnEntryShown` says when a game's line has come wholly in. `GetBoardView` is the board as it stands: its lines, one more than
its rows while one crawls in, and how far it has crawled; `FindBoard` where it is in the world and how big. What draws a
board is anything that says `IDreamCityScreenContent` and has said so to the subsystem (`RegisterContent`): its `DrawBoard`
is called each time the board moves. Dream City draws none itself; its DreamGUI extra (`Extras/DreamCityDreamGUI`) puts a
page of the game's over the board, which draws the lines in its own type. The lines move the same in every run: a beat is a
beat of the world's time, and nothing in them is random
(`DreamCity.Boards.AGamesLineComesInBetweenTheBoardsOwnAtTheirPaceAndHoldsTheBoardABeat`).

A screen marked a board that no game names is a screen like any other.

## The shops' rooms

A shop's room (City.md, Rooms) is furnished only near a player, by the world's interiors (`DreamCityInteriors`): as a world
begins play, each city actor whose city has rooms is given a `UDreamCityInteriorComponent`, and the interiors answer for
the interior layer of the doors' locks (`EDreamCityDoorLayer::Interior`). As it starts the component asks for every mesh
and material of the kits its city's room grammars are written against, and the clear glass, loaded off the game thread, so
the first room shown does not stop the game to load them (`DreamCity.Interior.Runtime.WhatARoomIsDrawnWithIsOnItsWayAsItStarts`).
Every quarter of a second the component finds
where the players see from and wants the rooms of shops open now (`DreamCity::Life::IsOpen`, on the city's clock, as a game
has set them: Life.md, Shops) whose main door is within 30 m of one (`EnterRadius`), at most four, the nearest
(`MaxRooms`), keeping each it has to 45 m (`LeaveRadius`) so a room on the edge does not come and go
(`DreamCity.Interior.Runtime.ARoomComesWithin30mOfItsDoorAndGoesPast45m`). A shut shop's room is not grown however near:
its window shows the city's made-up room behind it as before. A room wanted is grown on a worker thread
(`DreamCity::Rooms::Grow`) and, with it, its shop's building, for the pieces of its shop's front before the room; one grown
room a frame is taken in -- its surfaces drawn, an instanced mesh for each mesh and materials of its pieces
(`UDreamCityRoomDrawing`), each piece a body of its own -- its pieces laid 80 a frame (`PiecesPerFrame`), about half a
millisecond of the game thread, and once laid it is shown, one room a frame:

- its shop's front's glass made clear, four panes a frame (`GlassPerFrame`): each window of its shop's before the room
  drawn again with its glass slots in `MI_ShopGlassClear`, as the room's (`ReskinPiece`, owner `Room.<its identity>`),
  about a tenth of a millisecond a pane, put back as the room goes, as a new
  round begins, and as a room component begins where a save kept it (`DreamCity.Interior.Runtime.AShownRoomHasItsFrontClearALightAndItsSeats`);
- a point light at its lamp nearest its middle, a shop front's light and colour as the night has them (By night), a
  `DayLight` of that (0.15) by day, casting no shadow -- and off while its shop is shut;
- what is sat on and used in it -- chairs, stools, counters, tills, shelves, the staff's place behind its counter --
  among the world's points, a point component a piece (`UDreamCitySpotComponent`), so the crowd and the players may sit
  and use them; each point tagged as its shop's (`DreamCity::Rooms::PointTagOf`), so that `FindSpots` with that tag and
  `staff` finds one shop's staff's place alone;
- its coming told among the agents' events, `DreamCity.Event.Room.Shown`, with `FDreamCityRoomEvent`: its city, room, lot,
  floor, height, doors and what stands in it in someone's way -- each piece's turned outline on the ground, convex, and
  the part of it 2 cm to 2.1 m over its floor (`FDreamCityNavMark`, as the navigation marks what it is: Navigation.md) -- for a navigation mesh to cut; and its going,
  `DreamCity.Event.Room.Gone` (`DreamCity.Interior.Runtime.ARoomsComingAndGoingIsTold`).

While a room wanted is not shown yet, its doors let nobody through (`NotReady`). A shop's doors that fall outside its room
as it is cut -- a corner shop's round the corner, a deep lot's at its back -- open into the empty building behind it, and
let nobody in from outside, open or shut, but the shop's staff at work, whom its shop lets in
(`UDreamCityShopsSubsystem::IsOnShift`), and whoever is there out from inside
(`DreamCity.Interior.Runtime.AShopsDoorsBehindItsRoomLetNobodyIn`). The interiors say nothing of any other door, so the
city's people far off walk into shops as before, and a shop's own doors are its shop's to answer (Life.md, Shops).

A shop that shuts while its room is shown keeps it, dark, till the players are beyond 45 m. One that shuts with a player in
its room -- their pawn within its outline, between its floor and its ceiling -- is held open
(`UDreamCityShopsSubsystem::HoldOpen`): its shutter up and its light on, its room kept and lit however far the viewers look
from, its door locked from outside and open from inside as its shop's layer and the interaction's own have it together; let
go once they leave the room, the shop opens again, the room goes or a new round begins
(`DreamCity.Interior.Runtime.AShutShopsRoomIsNotGrownAndAShownOneGoesDarkTillLeftBehind`,
`DreamCity.Interior.Runtime.AShopShutWithAPlayerInItsRoomIsHeldOpenTillTheyLeave`). A shut shop broken into is grown as
any door broken open is, and shown dark. A door refused as not ready, or broken open, has its room
grown first however far it is (`DreamCity.Interior.Runtime.ARoomsDoorsAreNotReadyWhileItIsMade`). A room no longer wanted
is let go at once, all of it undone and its going told -- but not while someone holds a point of its, whom it waits for;
a new round lets every room go (`DreamCity.Interior.Runtime.ANewRoundLetsEveryRoomGo`). A room no room grammar of its
city's furnishes stays empty, said once. Its furniture stands where it grew: none of it is moved by the interaction yet.

## Measuring it

A partitioned city played from the editor (`UnrealEditor -game`, uncooked) is not what a packaged game plays. Each of its
cells streamed in, the engine makes its level there and then from the map's actors and goes over the whole of it to point
its soft object paths at the cell's package (`UWorldPartitionLevelStreamingDynamic::FinalizeRuntimeLevel`, `FixupIDs`,
`FWorldPartitionLevelHelper::RemapLevelSoftObjectPaths` -- the editor's alone, `WITH_EDITOR`): 100-120 ms of the game thread
for a cell of Xindu, once every ten seconds or so walking its streets. A cooked game loads the cell's package as it was cooked,
and does none of it. Walked from Rin's flat to the clock tower's plaza at 5 m/s, twice, 1080p, quality 2, Xindu as the
editor plays it had 12-15 frames over 50 ms in 200 s; packaged, none over 33 ms, the longest 19 ms. Judge a city's streaming
by a packaged game; the editor's frames over 50 ms as cells come in are its own.

## Not yet

- Far cells are made whole, every cell, and a bake empties them all: one lot changed is every cell made again.
