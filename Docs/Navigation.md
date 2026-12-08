# A city's navigation

A city's people find their way over it on the engine's own navigation: a Recast navigation mesh built over the city's
collision, streamed with its cells, so that a game's characters -- MoveTo, EQS, StateTree tasks -- and the city's crowd
walk the same mesh. Dream City says how the mesh is set up and what each part of the city is on it; the engine builds
and searches it.

## The map

`-run=DreamCityCompile ... -NavMesh` (or `dcc.ps1 compile -NavMesh`, `Project.md`) sets a city's map up for its navigation
once the city is baked into it (`DreamCityEditor::Navigation::Furnish`):

- **A navigation mesh partitioned with the world** (`ARecastNavMesh::bIsWorldPartitioned`): its tiles are kept in chunk
  actors the world partition streams, not in the mesh itself.
- **Made again at run time only where its areas change** (`ERuntimeGenerationType::DynamicModifiersOnly`): a game never
  voxelises the city again, it only marks a tile's cached layers anew where a modifier changed. So whatever moves -- what
  is knocked over or carried, a door's leaf -- is never part of the mesh's geometry; where it stands is told by a modifier.
- **Tiles of 8 m, voxels of 20 cm** (`DreamCityEditor::Navigation::TileSize`, `VoxelSize`): sixteen tiles to a cell of
  128 m, so no tile lies across two cells' chunks, and a chunk unloaded never takes a row of tiles its neighbour still
  holds. The agent is the engine's default (radius 34 cm, height 144 cm, a step of 35 cm, a slope of 44°).
- **A search opens up to 65535 nodes** (`SearchNodes`, as many as Detour can tell apart: its nodes' indices are 16 bits,
  the last of them its null, so no more is possible without changing the engine): a search opens every polygon
  whose way from the start and straight distance on to the goal together cost less than the way it finds. A road costs
  ten times a sidewalk (What each part is, below), and a way from somewhere closed in -- the ground inside a cloverleaf,
  its ramps round it -- to across an arterial goes far round, so such a search opens nearly every polygon loaded. With
  the engine's 2048, a third to a half of the ways between sidewalks a couple of hundred metres apart came back partial,
  as if the sidewalks were cut from each other. With 16384, those were reached, but from inside HillPort's cloverleaf one
  way in seven across Harbour Road still came back partial, its search having opened some 24000 polygons; with 65535
  every one was reached. Walking a road cheaper does not help: at five or three times a sidewalk, nearly as many came back
  partial. What it costs:
  - memory: a search's nodes are about 4.4 MB at 65535 (1.1 MB at 16384, 0.14 MB at 2048; Detour's nodes are 56 bytes with
    the engine's large world coordinates). The game thread keeps one such pool for all its searches; a search off it, an
    asynchronous one, allocates its own for as long as it runs.
  - time: a search opens only the nodes it needs, so most cost as they did -- on HillPort 0.2--1.8 ms on average. A search
    for where it cannot reach, though, opens every polygon it can reach, up to the nodes it may, before it gives up and
    gives the partial way: about 0.19 ms a thousand polygons. On Xindu, built in memory a square kilometre of its centre
    at a time, the largest piece of the mesh that joins was some 55000 polygons, such a search 10.6 ms at most; at the
    limit it would be some 12--13 ms. No long way there -- 300 m to 2 km -- was cut short by the nodes. So the crowd, whose
    ways are short and found on the game thread, asks with a budget of its own, 4096 nodes, and keeps what it found no
    way to a few seconds (`Crowd.md`, Navigation); a game's own characters ask with the whole.
- **Bounds over the whole city**: a navigation bounds volume over the city's bounds, 20 m round it, 30 m below its lowest
  ground and 50 m above its highest roof.
- **A chunk a cell**: the world's navigation data in chunks of the bake's cell size (`AWorldSettings::
  NavigationDataChunkGridSize`), the builder loading a square kilometre at a time, not the whole of a large city.

A mesh and bounds already in the map are set so, not placed again. None of it is set by the project's configuration, which
Dream City leaves alone: a map holds its own.

`dcc.ps1 compile -NavMesh` then builds the navigation (Building it, below), into chunk actors saved with the map.

## Building it

Dream City builds a city's navigation a chunk a cell, and only where the city changed (`UDreamCityNavigationBuilder`, a
world partition builder of its own):

    UnrealEditor-Cmd <project> <map> -run=WorldPartitionBuilderCommandlet -Builder=DreamCityNavigationBuilder [-All]

`dcc.ps1 compile -NavMesh` runs it once the city is baked (`-AllNavigation` passes `-All`), and so does **Build Navigation**
on the city's actor in the editor: it sets the map up as `-NavMesh` does, saves it, builds in a process of its own and
loads the map again.

- **A chunk a cell**: each chunk of the map's grid (`NavigationDataChunkGridSize`, the bake's cell size) that a city's cell
  stands in has a chunk actor (`ANavigationDataChunkActor`), holding the mesh's tiles in the chunk shrunk 1 cm, so that a
  tile on its edge is one chunk's only. A chunk with no tile in it has none.
- **What each is built from**: a bake keeps on each cell it writes a fingerprint of what of it the navigation is built from
  (`ADreamCityCellActor::NavigationFrom`): its surfaces, the pieces that collide and are no part of what moves, each where it
  stands, and its marks. It is told in the cell's actor descriptor, so the builder reads every cell's without loading the
  city. A chunk's own fingerprint (`DreamCityEditor::Navigation::ChunkFingerprints`) is of the cells in it and in the eight
  chunks round it -- whose geometry its tiles reach into -- and is kept in its actor's tags, beside the mesh's settings it
  was built by (`SettingsFingerprint`: those that shape its tiles -- voxels, tiles, agent, regions, polygons, filters, and how
  it is made again at run time -- as the build's navigation system sets them; not how fast it builds, nor what it works out
  from them).
- **Only what changed**: a chunk is built again where its fingerprint or the mesh's settings changed, or it has no actor
  yet; a chunk actor where
  no city's cell stands any more goes. So a road changed builds the chunks of the cells it changed and those round them, and
  nothing else; another agent or tile size builds every chunk. They are built a square kilometre at a time
  (`NavigationDataBuilderLoadingCellSize`), only the chunks to build and what stands within the engine's overlap round them
  loaded.
- **What it does not see**: what is not a city's cell -- a landscape, an actor placed by hand -- changes no fingerprint, nor
  do the navigation's bounds, so that a roof grown taller does not build every chunk again; and the builder builds chunks
  only where a city's cells are. After such a change, `-All` builds every chunk again; for a map
  that is more than its city, the engine's own builder (`-Builder=WorldPartitionNavigationDataBuilder`) builds the whole of it.

A compile without `-NavMesh` into a map whose navigation is built says how many of its chunks the bake left behind
(`DCF1005`). A cell baked before it kept its fingerprint is written once more by its next bake, to keep it.

## What each part is

A bake marks what each cell holds on the navigation mesh (`DreamCity::Navigation::MarksOf`, `DreamCityNavMarks.h`), and
keeps the marks with the cell: a component of each kind of mark (`UDreamCityCellNavComponent`,
`ADreamCityCellActor::Navigation`), an element of the mesh each, so that the mesh sorts no kind among another's and a
tile sees only the marks of the cells it is in. Built in the editor and marked anew at run time, the mesh reads the same
marks. A cell baked before its marks were made has none until it is baked again (DCF1004, said once for the bake). A kind
of mark of a cell of more than `MarksBudget` marks is said (DCF1006, once for the bake): each tile of the cell looks at
every mark of its elements as it is made.

- **Roads** -- carriageways, bus and bike lanes, coloured paving: `UDreamCityNavAreaRoad`, walked at ten times the cost.
- **Crossings**: `UDreamCityNavAreaCrossing`, walked as the sidewalks are, marked over what the roads marked and nothing
  else. Each is marked whole, in the cell its middle is in: its walkway's line from one sidewalk to the other, as wide as
  the walkway is, a mark each straight piece of it -- not its painted bars, between which the road would stay at ten times
  the cost and the crossing be cut into a row of slivers that a search has to open one by one.
- **Closed**, the engine's null area -- no way at all:
  - railways' tracks, their trackbeds -- and the rails on them. Rails with no bed under them, a tram line's in the road
    or a railway's flush across an avenue, close nothing: they are walked as the road or the crossing they lie in, or a
    tram line round a ring road -- Xindu's Toden round its Inner Ring -- would cut the city in two, inside and out;
  - each lot with merged bodies in the cell (`Runtime.md`, A lot's collision), the part of it in the cell from 2.5 m over
    its base (`GroundFloor`) to 3 m over its bodies' top (`ClosedOverTop`): its roofs and terraces, and its building's
    floors over the ground floor, which nothing goes up to. Its ground floor stays, for the rooms a shop may open there.
    What goes over the lot -- a deck, a concourse, a bridge, a platform, any surface people walk or drive on -- keeps open
    what is closed from 1 m under it (`UnderWay`) to 2.5 m over it (`OverWay`).
- **Lifts**: each lift of the city's walkways, a link from one end to the other in the cell its middle is in, of
  `UDreamCityNavAreaLift` -- as far as it goes, and the walk graph's wait to get in. Stairs and escalators are geometry, and
  joined as it is. A lift whose end is on no floor of the mesh built, as its link finds it, links nothing, and the build
  says so (`DCF1007`).

Each mark is a convex piece of what it marks (`DreamCity::Navigation::ConvexPieces`): neighbouring triangles that share an
edge are merged, the longest edges first, while what they make stays convex and rises no more than a metre across itself
(`MostRise`), so that no mark of a road reaches the floor of ways over or under it. A road's mark reaches a metre over
and under its surface (`Reach`).

The areas are DreamCityAgents', given to the marks as the module starts (`DreamCity::Navigation::SetAreas`); without it a
road, a crossing and a lift mark nothing.

## Doors

A door's doorway is marked by what its door lets through now, as the interaction says (`IsDoorLocked`, `DoorOpenOf`):

| The door | Its doorway |
|---|---|
| open | nothing |
| shut, opens to whoever comes (`Open`) | `UDreamCityNavAreaDoor`: walked as the ground, and a moment to open it |
| shut and locked (`Locked`) | `UDreamCityNavAreaDoorLocked` |
| not ready yet (`NotReady`) | the engine's null area: no way at all |

A way is found through them by one of two filters, picked by `DreamCity::Navigation::FilterFor(bKeyholder)`:

- **`UDreamCityNavFilterPublic`**, the public's: through no locked door.
- **`UDreamCityNavFilterKeyholder`**, for whoever has the keys -- a shop's staff, someone let into a lot locked round them:
  through a locked door as through one that opens.

Asked with no filter at all, a locked door costs `UDreamCityNavAreaDoorLocked::LockedCost` a centimetre: it is gone through
only where there is no other way. The public's filter is not made the mesh's default: the engine's navigation data has no
setting for the filter it searches by unasked -- its default is made as the game runs from each area's own costs -- and
changing it from code would change every search of the world, a game's own included. An AI controller lent one of a city's people takes its filter by the same rule (its
`DefaultNavigationFilterClass`, or a MoveTo's filter).

## What moves

As the game runs, `UDreamCityNavigationSubsystem` (DreamCityInteraction; game and play-in-editor worlds) marks what moves
over the mesh as it was built, for each cell drawn an element of the navigation an area (`UDreamCityRuntimeNavComponent`:
nothing, a door's, a locked door's -- the engine orders an element's modifiers by its first one's area alone), on an actor
of its own made and destroyed with the cell, as the interaction hears of it (`OnCellDrawn`, `OnCellGone`). An element is
told the navigation again only where its own marks changed, and is no part of it while it marks nothing:

- **The pieces in the way**, where they stand now (`UDreamCityInteractionSubsystem::ForEachObstacle`): of each, what of its
  mesh takes the ground under `ObstacleHeadroom`, 2.1 m over its foot as a settle table's Headroom is, where it stands
  (`GroundOf`, `DreamCity::Agents::FootprintBelow`, `Agents.md`): a lamp's post and not the road under its arm, all of a lamp
  knocked over, nothing of a sign or an awning hung higher; its box as high where its mesh cannot be read
  (`DreamCity.Navigation.Runtime.ALampMarksItsPostStandingAndAllOfItKnockedOver`) -- each down `ObstacleDown` to reach the
  ground and `ObstacleGrow` wider round, with the engine's null area; each in every cell whose
  bounds its middle stands in -- where two cells' bounds overlap, the same nothing twice, which marks no more. Found again
  in the cells round where the interaction says a piece moved (`OnAreaChanged`).
- **The doorways** of the swinging and sliding doors the cell draws (Doors, above): from before the door to behind it
  (`DoorWay`), as wide as it opens, from `DoorwayBelow` under the feet to `DoorwayAbove` over them. A curtain or anything
  else gone through as it stands (`EDreamCityDoorOpening::Pass`) is the mesh's geometry, and no doorway. Asked again as the
  interaction says a door changed (`OnDoorAccessChanged`), at most `DoorsPerFrame` doors a frame: those it names first, a
  whole city's after, so that a few told by name never wait behind thousands told at once.

The mesh is made again only in the tiles whose marks changed. An element of more than `MarksBudget` marks -- each tile it
reaches looks at every one -- is said, once for its cell (`DCF1006`).

## What reaches what

A city's mesh grows larger than the nodes a search may open -- Xindu's centre is one piece of 95756 polygons -- so a search
between two places no way joins opens every node it may before it gives up: 18 ms of the game thread, 23 at worst, there.
`UDreamCityReachSubsystem` (DreamCityInteraction; game and play-in-editor worlds) knows which piece of each of the world's
Recast meshes each polygon is of (`FDreamCityNavReach`): each tile's polygons flooded through the links within it, the
tiles' pieces joined through the links between them -- a lift's among them, a door's where it is on the mesh -- whatever is
on the mesh walked, its areas' costs and a filter's exclusions aside. So two polygons of different pieces join by no way at
all; of the same piece, maybe -- a filter may still keep a search off what joins them, the road or a locked door.

- **The engine's searches** -- a game's character's, a test's, the crowd's -- are failed at once where they must reach their
  end (`FPathFindingQuery::bAllowPartialPaths` false) and their two ends lie on pieces no way joins: no node opened. A
  search that may end partway is made as ever -- it wants the nearest place it can come to, and the engine's own moves ask
  for one by default -- and so is every search the subsystem knows nothing of. It is set on each Recast mesh of the world
  as it finds it, any map's as it is, a mesh of the engine's own class searching as the engine's does: nothing saved, no
  class of a mesh's to choose, a map baked before it reached the same as one baked after. A game's own class of mesh that
  searches its own way is left as it is. Each world's subsystem sets the meshes of its own world's navigation alone and,
  as it goes, puts back those alone, where they still search through it: a world played in the editor and the game's, or
  two played at once, each their own; the editor's world has none, its meshes searching as the engine's do. What it sets
  them to is a function of the module's, there as long as it is -- a packaged game's as an editor's, the module a runtime
  one (`DreamCityHost.Navigation.Reach.EachWorldSetsItsOwnMeshesAndLeavesTheOthersAsTheyAre`).
- **The crowd** asks before it searches (`UDreamCityCrowdComponent::FindWay`): of no way, nothing searched, and the two ends
  kept with the ways it found none of a moment ago.
- **What it says** it never says wrongly. Until it has worked out the mesh as it is it says nothing, and a search is made as
  ever: the navigation building (`IsNavigationBuildInProgress`) or just done building, a level streamed in or out with its
  chunks of the mesh, a tile found made again -- each tile's salt is kept with what was flooded of it, and a polygon of a
  tile made since is of no piece it knows. As the mesh changes it floods the tiles made again (and those that link into
  them, whose links were made again with them) `TilesPerFrame` (256) a frame, looking over `SweepPerFrame` (4096) tiles a
  frame for a change no one told of, and joins the whole again once none is left. Told of a change it does not know the
  place of -- the navigation done building, a level streamed -- it looks at every tile again, `CatchUpPerFrame` (65536) a
  frame, saying nothing until it has, rather than look at them all in one frame.
- **What it costs**: a polygon's piece a `uint16` (Xindu's centre, 147188 polygons, 300 KB); flooding a tile
  microseconds, spread over frames; asking, two lookups. Over a thousand pairs of places in Xindu's centre, against the
  engine's searches that must reach their end: 341 ways found, each said maybe; 659 none, each said no, its search saved;
  and no way found of a pair it said no of. How many searches it has failed at once: `NumFailedAtOnce`.

Tested over a mesh of a test's own -- pieces apart and joined by a lift, a tile made again, one streamed in that joins two
never said to part them before it is worked out (`DreamCity.Navigation.Reach.*`) -- and over one the engine builds in the
test host: two platforms apart, a search that must reach its end failed at once and one that may end partway made as ever,
a bridge laid between them never said apart while the mesh is made again (`DreamCityHost.Navigation.Reach.*`).

## Regions

A city's blocks are each of a region (City.md, Regions), and a game opens the regions to the player round by round:
`UDreamCityZonesSubsystem::SetOpenZones(Regions)` opens those, by the names the city's .dct gives them, and shuts every other;
`OpenAllZones` opens every one again. Every region is open until a game says which are, and a block of no region always.
A city's ground of no region -- past its edge, its blocks of none -- opens in a round of its own, with the earliest of the
regions beside it (`UDreamCityData::NoneOpens`, City.md, Regions): open once the rounds have come to it, any region opening in
it or after open (`IsNoneOpen`, `DreamCity::Regions::IsNoneOpen`), and always where the city keeps no round for it -- none
beside it, or baked before it was kept. What stands between it and a region -- a blockade from it, none a station's gates,
whose none is the paid side -- is closed while it is shut, and `IsOpenAt` a place on it false.
It is the world's region state (`DreamCity::Regions`, `IDreamCityRegionState`): what is kept shut by the regions -- the doors
of a region shut (Interaction.md), its blockades -- asks it, and is told as it changes (`DreamCity::Regions::OnChanged`), its
version (`GetRegionsVersion`) moved on first; told nothing where the same regions are said open again.

**Its blockades.** A city's blockades (`UDreamCityData::Blockades`, City.md, Regions) each stand where a way crosses from one
region into another. One is closed unless both its regions are open -- on the way into a region shut, and between two shut,
lest a way round goes through them -- as `IsBlockadeClosed(Id)` says, which a blockade's props, a station's gates and the
crowd ask (`DreamCity::Regions::IsBlockadeClosed`; `GetClosedBlockades` lists them). Each closed is marked on the world's
navigation (below), marked anew as the regions change and as the world begins (`Remark` for a city come later); and its city's
crowd shuts the walk edges across its line where they cross it (Crowd.md, Ways shut), unless the project lets the city's people
through what stops the player (`UDreamCityRegionSettings::bBlockadesStopCrowd`, on by default). A station's blockades -- its gates, or
with none the foot of each of its ways out -- stand between its region and none: closed with its region, and shut by the
game by its name (`SetStationShut(Station, bShut)`) or any blockade by its identity (`SetBlockadeShut`), whatever the regions.

**How far is open.** `GetOpenOutline` is the ground open: the outlines of the regions open, each as its city keeps it, two
regions next to each other apart. `FarthestOpenFrom(Point)` is how far the farthest of it lies from a place, level: where a
round's sweep closes in from. `IsOpenAt(Point, Anchor)` is whether a place is in a block of a region open and, where what
reaches what is worked out, reaches the anchor named (`CLOCK_TOWER` unless said) as the public walks.

**Leaks.** `DreamCity::Navigation::FindLeaks(Mesh, City, IsOpen)` finds where a mesh lets a way out of the regions open into one
shut, nothing stopping it: from all the ground open, out over the mesh by no blockade and no locked door, to where each way
first comes onto ground shut -- the gap -- and the way the public would walk there (`FDreamCityNavLeak`), one to each gap. Ground
is a lot's region's; on a road, between its street lines, the road's (`UDreamCityData::RoadRegions`), open where any road of a
region open is -- but a road running out past the city's edge, a side of no block of a region, and a road's way in from the
ground of no region up to past its blockade there, round its end, are no one's, as is a road's way in at any junction it is
stopped up at by a blockade standing -- its region before open, beyond shut -- up to past the nearest such (`UDreamCityData::Blockades`); near a road open -- where a blockade
across a road turning off it may yet stand ahead -- no one's; else its block's. Ground of no region, off the city's blocks, is gone over: a way round the end of a road, over ground a map goes on
with past the city, is a leak. A city's regions with no leak have every way out stopped by a blockade or a locked door
(`DreamCityHost.Navigation.Leaks.*`, `DreamCityHost.Navigation.Regions.*`).

## Blockades

A way between regions shut for a while -- a blockade -- is marked over the mesh as the game runs
(`UDreamCityNavigationSubsystem::SetShutMarks(Source, Marks)`, each source its own, in place of what it marked before): a
blockade's mark across its way (`DreamCity::Navigation::BlockadeMark`), as wide as the way, `BlockadeDepth` (1 m) deep, from
under its ground to over a head; each by the drawn cell its middle stands in, an element of its own, and by every cell that
draws it again; one no drawn cell stands over -- a city that draws no pieces there -- by the world's own element. So are
other openings shut with no door to lock them, as locked doorways (`UDreamCityNavAreaDoorLocked`).

- **Its area**, `UDreamCityNavAreaBlockade`, costs what is unwalkable: a search asked as the mesh does by default -- the
  public's (`UDreamCityNavFilterPublic`), a keyholder's, a game's enemy's -- goes over it by no way. It is not the engine's
  null area: its polygons are kept, so a filter that lets someone through goes over it as over the ground
  (`UDreamCityNavFilterThroughBlockades`, or a game's own filter that gives the area a cost).
- **What reaches what** cuts the mesh at it: a blockade's polygons are joined to none, so the two sides of a blockade shut
  are pieces apart, and a search between them that must reach its end fails at once. A search asked with a filter that
  goes over a blockade is made as ever, whatever the pieces say.

Tested over a mesh the engine builds in the test host: two platforms a bridge joins, the bridge shut across its middle --
no way by default, failed at once; a way over it let through; joined again once it is taken away
(`DreamCityHost.Navigation.Blockade.*`) -- and over a city's drawn cells: each mark by the cell its middle stands in,
marked again as the cell is drawn again, each source's taken away alone
(`DreamCity.Navigation.Runtime.WhatIsShutIsMarkedByTheCellItsMiddleStandsInEachSourceItsOwn`).
