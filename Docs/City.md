# Cities and zoning

`DreamCity::BuildCity(FDreamCityDefinition)` makes a city from what a `.dct` says: the roads drawn by hand, road
classes, named lines and areas, expressions, and districts with their rules. It returns the layout with every lot's
district, height, grammar and reservation. `DreamCity::Dct::Compile` turns `.dct` text into that definition
([below](#the-dct-file)).

## Road classes

`FDreamCityRoadClass`: a carriageway width and a sidewalk on each side, and what the class adds at junctions
(`FDreamCityStreetClass`: lanes, median, corner radius, crossing depth, rank). Every road of a listed class, drawn or
laid by a fill, takes its widths from it.

## Zoning, in two levels

1. The drawn roads and the boundary close the **primary blocks**. Each takes the first district, in declaration
   order, whose `Where` holds for it; a district without one is the `else`.
2. The district's **fill** lays roads in the block: a grid, organic lanes, or a patchwork. A patchwork's patches each
   take the first of the district's `PatchDistricts` whose `Where` holds at the patch, and that district's own fill
   lays the patch's streets.
3. Every block of the finished layout belongs to the district of the primary block, or the patch, it lies in.
4. The district's **reservations** take whole blocks (by share, or by the score an expression gives each block for a
   count); a reserved block is one lot whose grammar is the reservation's name and whose `lot.reserved` is 1 -- where
   the dead ends in it leave its land in several parts, the largest, the others left open. Its **lot rules** cut the
   other blocks. A reservation named `Plaza`, `Square` or `Park` is open public ground, whatever grammar it draws: the
   lots across a street from it have their fronts on that street tagged for it (`Layout.md`, Open ground). Any other
   name -- `Market`, `Temple`, `Castle` -- is built, and no ground.
5. Each lot draws its **grammar** from the district's weighted set and evaluates the district's **height**
   expression, each from a stream of the lot's own (`H(seed, lot seed, "zoning/grammar")`, `".../height"`): changing
   a height expression moves heights, never lots.
6. A block of a district that comes out with no lot -- its streets and junctions paved it over, or it is too small to
   cut -- gives up one side a fill laid, the side of the lowest class and the longest of those, and joins the block
   across it; the layout is made again, three rounds at most. The road keeps its identity up to the stretch it gave
   up, and piece k after it is `H(Edge, road, "merge", k)`. A block a landmark stands in keeps its sides. In the same
   rounds, a dead end a fill laid that its junction would pave over -- the stretch from where other roads meet it to
   where a landmark, a wall, a shore or the boundary stops it, or to its loose end, shorter than the junction's face
   and crossing need of it -- is left out the same way: it is no street, only an overlap (`DCT5201`), and the road it
   met runs on there without a junction.

Differences between lots of one district belong to the grammar, through `lot.*` in its conditions.

What a lot is **for** -- `Home`, `Shop`, `Office`, `Industry`, any word a game reads -- is its `Use`
(`FDreamCityLot::Use`): drawn from the district's `Use`, one word or a weighted set as `Grammar` is, from the lot's own stream
(`".../use"`); a reserved block is for its reservation's name (`Park`, `Market`), a landmark for its own `Use`. A lot nothing
says anything of is for nothing, and nobody goes to it. People and vehicles go to lots by it (`Agents.md`, Places).

## Landmarks

`FDreamCityLandmark`: a building placed by hand, its footprint drawn rather than cut. It takes precedence over the
districts:

- A fill lays no road nearer the footprint than the landmark's `Setback`: its ground grown by that and by the road's
  own half width and sidewalk is an obstacle of the block's ([Fills.md](Fills.md)). Where the fill's streets reach it,
  a street of theirs runs along its edge, all the way round or from the block's road to the block's road, and they end on
  that; a grid's street running alongside it within half a spacing gives way to it. The block that street closes round
  the landmark is its ground.
- The footprint grown by the setback is kept out of every block's buildable land, so no other lot takes it. It is open
  public ground (`Layout.md`, Open ground): the lots round it have their edges along it as fronts, tagged `open` and
  `plaza`, and so do the lots across a street laid along it, so a tower is not ringed by blank backs. A landmark with no
  `Setback` keeps no ground.
- The footprint is a lot of its own, `H(Lot, city, "landmark", Name)`, in the block its centre lies in, with no
  district. It draws its grammar from the landmark's weighted set and evaluates the landmark's height as a district's
  lot does; `lot.landmark` is 1. An edge is a front when a ground road's centreline lies outward of its middle within
  the setback, the road's half width and sidewalk, and two metres more; the polygon starts at the front facing the
  road with the smallest identity, the longest of those. Of fronts as long as each other facing that one road -- a square
  in a ring road round it -- it starts at the one facing where the road of the highest class `Priority` meets that road,
  of those the one with the smallest identity, so the front does not turn with the order the footprint is drawn in.
  `Facing = <road>` says which way the front faces: the edge facing most nearly the nearest point of that road, whether
  or not it fronts it; `Facing = N` (`E`, `S`, `W`) a compass way, N up the world's Y. A road of the name comes first.
- A landmark that says `Yard = Gardens;` has the ground of its footprint its building does not stand on laid out and
  dressed as a district's lot's is, with that yard grammar ([Yards](#yards)): a yard before its building, behind it, beside
  it, the courts it closes round and its ways out, all on its footprint. One that says none leaves that ground as it is.

Roads drawn by hand are the author's: a landmark on one, or within its setback of one, is reported, not moved -- unless it
arches over the streets: `Arch = 8m`, 3 m to 100 m, stands it that high over the roads on the ground under it, their
surfaces out to their street lines, the streets passing under (`DreamCity::CutLandmark`). Its lot is cut there into the
pieces of its building: beside the streets from the ground, and over them from `Arch` over the highest of them to its top,
for nothing, `lot.over` its floor's height over the landmark's base and its underside the roof over the street; a piece
over them lower than 2.5 m is left out. Its block is the one its middle stands in, or, its middle over a street, the one
a corner of it does. A raised way that passes through buildings passes through a landmark too, its lot cut as a block's
lots are ([below](#ways-through-buildings)). The landmark keeps its identity on its largest piece beside them, the rest
H(Lot, landmark, "piece", k); an edge of a piece along the footprint keeps what that edge faces -- a piece over the streets faces there the street it spans, running out under it -- and one between two pieces
is a wall they share, which the piece beside builds; but beside a piece over the streets, the piece beside faces the
street under it there, its front as high as it is, shopfronts along the street passing through.

| Code | | |
| --- | --- | --- |
| `DCT5301` | Warning | a landmark stands on a road drawn by hand, or within its setback of one |
| `DCT5302` | Warning | two landmarks overlap |
| `DCT5303` | Warning | a landmark stands in no block: outside the city, or on a road |
| `DCT5304` | Warning | a road drawn by hand lies wholly outside the boundary, in water it does not bridge or in a wall it has no gate in, and is left out |
| `DCT5305` | Warning | a bridge drawn by hand has an end in no lot with a building, both ends in one lot, its two lots touching where it would cross, or a floor too high for the lower building, and is left out |
| `DCT5306` | Warning | a megastructure that names its `Stairs` lays none of them: each edge, and why it holds none ([Megastructures](#megastructures)) |

## Plots

A building made by hand can be drawn in the level instead of written in the `.dct`: the apartment of a story, a landmark
the rest of the city is made round. An `ADreamCityPlotActor` (Place Actors: Dream City Plot) is a footprint that a city
reads as a landmark ([above](#landmarks)), in the editor and in a commandlet that has loaded the map alike -- the `.dct`
changes nowhere.

| Property | |
| --- | --- |
| `Shape`, `Extent` | a box by default, `Extent` either side of the actor and turned with it; or a closed spline, shaped in the viewport, once `Shape` is switched to one -- it starts as the box was, and switching back forgets it |
| `Setback` | the landmark's: open ground kept round the footprint |
| `Grammar`, `Height` | a stand-in building until the real one is made: a grammar the city imports, grown on the lot to `Height` (`lot.height`). None leaves the lot an empty placeholder; a grammar no import holds is said (`DCT2092`) and leaves it empty too |
| `Use` | what the place is for, `Home` or `Station`: its lot's `Use`, claimed or drawn |
| `Story` | a tag such as `home`, shown in the plot's label and found from game code with `ADreamCityPlotActor::FindByStory`; its lot keeps it too (`FDreamCityLot::Story`), for people sent there |
| `City` | the city the plot is for; none is the city actor in the plot's own level |

Its lot is `H(Lot, city, "landmark", Name)` like any landmark's, the name made from the plot's own identity
(`PlotId`, given when the plot is placed and not copied: a copy is a new plot, as for a spline, and a copy of the map keeps it). Moving, turning,
reshaping or renaming the plot keeps its lot and everything that hangs off it. The landmarks come in the order of the plots'
paths, whatever order the level holds the actors in. A plot on a road drawn by hand, on another plot or outside the city is
reported as a landmark is (`DCT5301`, `DCT5302`, `DCT5303`), by the plot's path and story.

A plot can also stand for a lot the city generated, claimed for a building made by hand instead of grown: it is no landmark then
(`Overrides.md`, Claiming a lot). Or it can reshape such a lot, the city growing it as ever on the outline the plot is drawn as
(`Overrides.md`, Reshaping a lot).

A building made by hand marks its ways out with **Dream City Door** components (`UDreamCityDoorComponent`, Add Component on
the plot or on anything attached to it, as deep as it goes): each where a way out meets the ground, its arrow pointing out of
the building -- a door people walk through, or a garage's that cars come out of (`bGarage`, its arrow amber). A city reads
them with the plot (`FDreamCityLandmark::Doors`; a claimed lot's, `FDreamCityDefinition::ClaimedDoors`, kept with the lot the
claim follows) and takes each as the lot's `point("door")` or `point("drive")`: met to the street it faces and paved to it, as
a grammar's are ([Ways out](#ways-out)), where people come and go. A building made by hand marking none has no way out
(`DreamCity.City.Plots.ADoorMarkedOnABuildingMadeByHandIsItsWayOut`). The marks are the editor's: a game has none of them.

What is attached to the plot -- child actors, static meshes, a Blueprint -- is the hands': the city never touches it, so
moving the plot moves the building it holds and the city is made again round it (`Project.md`, Following the level). In the
editor a plot is drawn as an outline, a light fill, the ground its `Setback` keeps clear and its label with its story; none
of it is in a game.

## Anchors

A place a game finds by name -- the apartment of a story, the top of a clock tower, where a round starts -- is an anchor,
named in the `.dct` and bound to a lot by the lot's identity (`FDreamCityAnchor`, `UDreamCityData::Anchors`). The lot is
found again by its identity each time the city is made, so the anchor stays with it as the city round it changes.

```
anchor RIN_APARTMENT   { At = (-762m, 440m); Tags = (Story, Home); }
anchor RIN_WINDOW      { Lot = RIN_APARTMENT; Offset = (0m, 6m, 15m); Facing = toward(CLOCK_TOWER_TOP); }
anchor CLOCK_TOWER_TOP { Landmark = ClockTower; Offset = (0m, 0m, 96m); }
anchor STREET_START    { Street = InnerRing; Near = (-433m, 250m); Facing = toward(CLOCK_TOWER_TOP); }
```

Each is bound one way:

| Property | Bound to |
| --- | --- |
| `At = (x, y)` | the lot the point falls in; a point on a street, the lot nearest it within 30 m |
| `Landmark = <name>` | a landmark's lot, the anchor at the middle of its footprint; a plot drawn in the level is `Plot-<its PlotId>` |
| `Lot = <anchor>` | the lot another anchor is bound to, where that one stands in it |
| `Street = <road>; Near = (x, y)` | the lot fronting the road where it comes nearest the point, the anchor on that lot's front |
| `Gate = <wall>` | the gatehouse lot of a gate where a road passes through the wall, the anchor where the road crosses its middle; `Near = (x, y)` picks the gate nearest the point, else the wall's first |

| Property | |
| --- | --- |
| `Offset = (x, y, z)` | from where it is bound, in the lot's frame |
| `Facing` | an angle in the lot's frame, or `toward(<anchor>)`: turned each time the city is made to face where that one stands |
| `Tags = (...)` | words a game finds it by besides its name |
| `Tolerance` | how far it may stand from where the bake before put it, 2 m unless it says |

A lot's frame has its origin at the middle of its first edge -- its front, where it fronts a street -- on its ground, X along
that edge, Y into the lot, Z up: a lot cut again a little differently keeps its anchors against its front. An anchor keeps
where it stands in its lot's frame (`InLot`) and where the bake put it in the world (`World`).

A game asks for one by name, `DreamCity::Anchors::Find(Data, Name)`: its lot (`Lot`) and where it stands (`World`).

Made again, a city binds each anchor anew from what the `.dct` says, then holds it to the bake before (`DreamCity::Project::
KeepAnchors`, the compile commandlet and the editor alike):

- its lot still made, it stays on that lot where it stood in it, wherever the point it was bound by falls now;
- its lot gone, it stands on the lot it is bound to now, said (`DCT6101`, a warning) with the lot it left, the one it is on
  and how far it moved;
- farther than its `Tolerance` from where the bake before put it, it is an error (`DCT6102`): a place in a story does not
  drift quietly.

An anchor whose statement changed is bound as it says now, not held. One bound to no lot -- `At` with no lot near, a landmark
the city does not make, a road no lot fronts near `Near`, a wall no road passes through -- is an error (`DCT6103`).

Either error stops the bake, and so does a reserve's or a sightline's of an anchor bound to none (`DCT6104`, `DCT6112`):
nothing is written, the city's asset and its map left as they were (`DreamCity::Project::AnchorsStopTheBake`), the compile
commandlet exiting 1, the editor's compile saying so. To bake them where they stand now -- the move meant -- accept it: the
commandlet's `-AcceptAnchorMoves`, or **Accept Anchor Moves** ticked on the city actor (`bAcceptAnchorMoves`) for the one
compile; each is then a warning (`DreamCity::Project::AcceptAnchorMoves`)
(`DreamCity.Editor.Anchors.ACompileWhoseAnchorMovedTooFarWritesNothingUnlessTheMoveIsAccepted`).

### Story pieces

What a story changes of a place is one of the pieces on its anchor's lot: a kiosk to keep whole, a shop's window to write on,
a gate to open. The bake keeps, for each lot an anchor is bound to, every piece grown on it that is tagged -- by its slot's
`Tags` or by the grammar placing it, `mesh(..., Tags = "story")` -- with its tags in lower case and where it stands
(`FDreamCityStoryPiece`, `UDreamCityData::StoryPieces`), each lot once however many anchors share it.

A game finds them by the anchor and a tag, the nearest where the anchor stands first: `DreamCity::Story::FindPieces(Data,
Anchor, Tag)` or `FindPiece`, and from a blueprint `UDreamCityStoryLibrary::FindStoryPiece`. `ReskinStoryPiece` draws the
nearest as another mesh or in other materials, owned by the story (`DreamCity::Story::Owner`) until it is restored or a
round begins, as `ReskinPiece` does (Interaction.md); `KeepStoryPiece` keeps it as it is over rounds (`SetPieceKept`): a kiosk
broken that stays broken; and `SetGateOpen(Gate, bOpen)` opens every door tagged `gate` on the anchor's lot whatever its
lock, or shuts and locks it, each through the interaction's `SetGateOpen`, its lock the story's, each leaf kept over rounds as
`KeepStoryPiece` keeps one -- else a busy city, changing as many pieces as it keeps in a minute or so, puts it back shut
(`DreamCity.Story.AGatesAnchorIsItsGatehouseAndItsTaggedPiecesAreKept`,
`DreamCity.Story.AStoryOpensAGateWhateverItsLockAndShutsAndLocksIt`).

## Reserves

A lot kept for a level made by hand -- the apartment of a story, a bar, a lab's inside -- is a reserve: the lot an anchor is
bound to, nothing grown on it, and a level instance of the level standing on it (`FDreamCityReserve`,
`UDreamCityData::Reserves`). It is in the `.dct`, not in the overrides, so that a story's places are in the sources and
show in their history.

```
reserve RIN_APARTMENT {
    Anchor = RIN_APARTMENT;                   // whose lot
    Height = 26m;                             // how tall what stands there is
    Level  = "/Game/Ring/Levels/LI_RinApartment";
    Offset = (0m, 0m, 0m);                    // where the level instance stands in the lot's frame
    Facing = 0deg;
    Outline = rect(Size = (30m, 14m), Center = (-10m, 7m));   // optional: the lot drawn anew to this
}
```

- `Outline` draws the lot anew to a rectangle in its frame as the city cut it -- `Size` along the frame's X and into the
  lot, its middle at `Center`, its side nearest the street its first edge -- for a building larger than the lot it is
  bound to (`DreamCity::Project::ShapeReserves`). It keeps its identity; the lots beside it give way as to one reshaped by
  hand (`DreamCity::Lots::GiveWay`, `DCT6006`), and the anchors are bound after, in its frame as drawn. An anchor said
  `At` must lie inside it, or it binds to another lot, said (`DCT6104`). Lay it inside the block: nothing keeps it off a
  street.

- Its lot grows nothing (`lot.staged` is 1) and is `Height` tall to the lots beside it, their shared walls, the far view and
  the sightlines: as tall as the building in the level. It keeps its ground, its roads and its door numbers.
- The bake stands a level instance of `Level` on it, in the lot's frame (`DreamCity::Anchors::LotFrame`) times `Offset` and
  `Facing`, in the city's map -- the compile commandlet and the editor alike. It is tagged for the city and the reserve, and
  found by the tag again, loaded first in a partitioned map: baked again, it is moved where its lot puts it now, and nothing
  else of it is touched, not the level it is an instance of, not what is in that.
- None is ever deleted. One whose reserve the `.dct` no longer says is left where it stands, said (`DCT6106`): delete it by
  hand if it is not wanted. A `Level` that is not there stands nothing on the lot, said (`DCT6105`).
- A reserve whose anchor is bound to no lot, or to a landmark's, is an error (`DCT6104`); two reserves of one anchor's lot are
  too.

## Sightlines

A line of sight a story needs kept clear -- from an apartment's window to a clock tower's crown -- is a sightline: every lot
it crosses is held below it.

```
sightline RIN_WINDOW_TO_TOWER { From = RIN_WINDOW; To = CLOCK_TOWER_TOP; Down = 20m; Width = 6m; Margin = 1m; }
```

The line runs from where `From` stands to `Down` below where `To` stands, `Width` wide. Every lot it crosses but those of its
two ends and the landmarks' is held `Margin` below it where it runs lowest over the lot -- its height cut, `lot.capped` 1 --
each time the city is laid out, before the lots' shared walls are found and their buildings grow. What it held is said, an
info (`DCT6111`): how many lots, and the most any was cut by. One from or to an anchor bound to no lot is an error (`DCT6112`).

## Variants

A lot that shows something else in some of a game's rounds -- a cafe boarded up, then a vacant lot behind a hoarding -- is
named by a variant: the lot an anchor is bound to, the rounds, and a grammar laid in place of its own in them, an overlay
laid over what stands there in them, or both. Every round is grown from one bake; the game's round says which pieces are
drawn (`Runtime.md`, Rounds).

```
variant CAFE_SHUTTERED { Anchor = CAFE; Rounds = R2; Overlay = XinduShuttered; }
variant CAFE_EMPTY     { Anchor = CAFE; Rounds = (R3, RF); Grammar = XinduVacant; }
```

- `Rounds` names rounds of `R1`, `R2`, `R3` and `RF`, the last the final round (`EDreamCityRound`).
- `Grammar` is grown on the lot as its own is, and what it lays is drawn in `Rounds`; what the lot's own grammar lays is
  drawn in the rest, each piece within the rounds its own `Rounds` gives it (`Grammar.md`, Terminals) -- one left with none
  is not laid. `Overlay` is grown on the lot too, and what it lays is drawn over what stands there in `Rounds`.
- Only pieces are taken from them: the lot's footprint, rooms, ways, points and far mass are its own grammar's. Both are
  grown with the lot's grammar's kit, and must be of it, under identities of their own, so that no piece of theirs takes
  the name of one of the lot's (`DreamCity::Grammar::ExpandLot`): a city grown at run time grows them as the bake did.
- A lot has one variant's `Grammar` and one's `Overlay`: a second of either takes its place.
- One whose anchor is bound to no lot, or to one nothing grows on -- a reserve's -- is an error (`DCT6113`); so is one that
  lays a grammar the city has not, or one of another kit than its lot's (`DCT6114`).

## Regions

A region is blocks a game opens to the player together -- a story's first districts, then the next -- and keeps shut until
then. Not a zone: a zone (below) is a patch of rules over lots.

```
region Residential { Where = inside(Homes); Opens = 1; }
region Restricted  { Outline = polygon((400m, 900m), (700m, 900m), (700m, 1200m)); Opens = 3; }
```

- Each block is of the first region whose `Where` -- a block expression, as a district's -- holds at its middle, or whose
  `Outline` its middle lies in; a region takes its blocks by one of the two. A block of none is of no region. Its middle
  is its centroid where that lies in it; where it does not -- a ring of a block between a road round the city and the
  boundary, a block round a hole -- it is a point well inside it (`DreamCity::Regions::MiddleOf`), so `block.x` and the
  rest are of that point too.
- `Opens` is the round it opens in, 1 the first; one that says none opens after all that do. A road between two regions is
  of the one opening first, so that the player walking it in that round sees the shops of the other side -- whose doors stay
  locked -- and the blockades stand only where a way turns off it into the other.
- What the bake keeps (`DreamCity::Regions::Assign`, `DreamCityRegions.h`): each block's `Region`, each lot its block's --
  none for a landmark's -- and `FacesRegions`, the regions of the stretches of road its fronts face; `RoadRegions`, the region
  of each ground road's sub-edge; and `Regions`, each region's round, its blocks and their shapes put together between the
  roads' centrelines. A region that takes no block is said (`DCT6121`, a warning).
- Where a way crosses from a region into one opening later, a **blockade** stops it up (`FDreamCityBlockade`,
  `UDreamCityData::Blockades`; `DreamCity::Regions::Blockades` and `StationBlockades`): its `Inside` the region opening first,
  its `Outside` the other, `Across` the way out of `Inside`, `Width` across the way, and from 1 m under the way to 4 m over
  it. Its identity is `H(Blockade, the way, the two regions, which)`. The ground of no region -- past the city's edge, a
  block of none, not water or a wall -- counts as one region opening with the earliest of the regions beside it, a
  region's block on it or a road of the region running along it with its kerb beyond (not only meeting it at a junction);
  a blockade into a region from it has `Inside` none. The round it opens in is kept (`UDreamCityData::NoneOpens`; none where
  no region with a round is beside it), and a game's rounds open it by that (Navigation.md, Regions).
  - `Road`: at a junction on the ground, across each road of a region opening later than the earliest there, a metre past
    the widest street line of the earliest's roads -- where it meets one aslant, past where its own street lines cross
    theirs -- kerb to kerb and its sidewalks too, short of the street lines at its other end, or at its middle where it is
    stopped up there too; and at a junction on the city's edge, across each road of a region
    opening later than the ground beyond, a metre in from the edge. A river's or a
    lake's bank, the promenade along its shore, is a way as a road is, of the region of the block beside it (its shore's
    `RoadRegions`): where it runs into a later region -- at a street ending at the water, a bridgehead, the city's edge --
    it is stopped up a metre past the street lines of the roads there -- a bridge aslant over it, past where its street
    line meets the water's edge, farther out than the shore -- from the shore to the water's edge. A bridge, a
    road from a shore to a shore beside no block, is of the earliest of the roads and banks at its two ends, so the far
    bank's ways off it are stopped up as off a road.
  - `Fence`: along a road of a region opening earlier than the block beside it, at the street line, in each gap of 50 cm or
    more the fronts of the block's lots facing it leave -- a front only where it stands within 50 cm of the street line, a
    corner lot's cut-off corner back from it a gap -- from where its street line meets those of the block's sides
    either side, the whole of it where none faces it; along any side of a block on a road stopped up at its corner, the
    block opening later than the region let in up to the blockade, from the corner along the street line to the
    blockade, in the gaps the lots' fronts along it leave -- or, a road too short to be stopped up past the corner, its
    blockade at its middle, stopped up at both ends, back from the blockade's end to the corner; where the next side runs on straight along a road
    fenced or stopped up there, its street line nearer the block or farther from it, the step between the two closed --
    and across the whole front of a lot of open ground (a park, a plaza, a square);
    and along the whole of a block's side on the ground of no region opening before it, half a metre past the far street
    line, on the ground beyond whatever stands along the edge; and along the whole of a road of a region opening after the
    ground of no region, its kerb out past the city's edge, half a metre past that kerb, on past either end to where it
    meets the one along the road going on round a bend. A bank stopped up is fenced from its corners as a road is, on the
    shore. Each is straight and at most 20 m long; a longer stretch
    takes several, and round a bend in the road two meet where the lines of its street line either side of it do.
  - `Walkway`: where a way on foot off the ground (a class with `Foot = true`, its `Level` not 0) crosses into a later
    region, looked at every metre; a point over a road is the road's region.
  - `Gate`: a station's, `Way` the station, `Outside` none -- a station shut is the game's to say, by its identity. One to
    each row of its fare gates (Transit.md, Stations' halls), its `Pieces` the flap of each way through the row; a station
    with no gates has one at the foot of each of its ways out instead, across it.
- Each blockade is dressed with the street profile its city names for its kind -- `RoadBlockade = Name`,
  `WalkwayBlockade`, `FenceBlockade`, `GateBlockade` -- none where it names none: a piece of street straight along its way
  through it, 1 m long, as wide as it, X from its right to its left as one goes out of `Inside`, Y from `Inside` out
  (`DreamCity::Regions::BlockadePiece`). The profile reads `road.width`, its width, `road.length`, 1 m, and `road.lanes`, the
  ways through a `Gate`'s row of fare gates, 0 for any other. Every piece it places is one of the blockade's `Pieces` and a
  street piece of the asset's under the blockade's identity, its identity hanging off the blockade's. The library's
  `@dreamcity/grammars/Blockades.dcg`, over `@dreamcity/kits/Blockade` -- boxes in the library's materials until a project
  gives them meshes -- has `RoadBlockade`, barriers across with a gap a person wide in the middle and a board saying the
  way is shut, for a walkway too; `FenceBlockade`, a low rail along it; and `GateBlockade`, a board on a row of fare gates'
  middle cabinet, or barriers across the foot of a way out:

  ```
  import "@dreamcity/grammars/Blockades.dcg";
  ...
      RoadBlockade = RoadBlockade; WalkwayBlockade = RoadBlockade; FenceBlockade = FenceBlockade; GateBlockade = GateBlockade;
  ```

- In a game, a blockade's props -- the street pieces its profile dressed it with, not a station's flaps -- are shown while it
  is closed and hidden while it is open (`UDreamCityBlockadePropsSubsystem`): as the world's region state says and tells, and
  as the world begins. They are withheld from being drawn (`SetPiecesWithheld`), in every cell drawn of them, not changed: no
  state of theirs is kept, saved or counted among the pieces changed, and a new round leaves them so -- a city's open
  blockades may own tens of thousands of props. A piece another has hidden is left to it; a barrier knocked over, then
  withheld as its blockade opens, stands again where it was baked as the blockade closes.
- A blockade's pieces collide with nothing. In a game, the city actor's `Blockades` (`UDreamCityBlockadeComponent`) keeps a
  box at each blockade the world's region state keeps closed (`DreamCity::Regions::IsBlockadeClosed`), made again as the
  regions open and shut: 1 m along its way, as wide as it, from its `MinZ` to its `MaxZ` (`DreamCity::Blockades::BoxOf`);
  none at a row of fare gates, whose gates, locked, stop the way. The boxes block pawns and nothing else -- not a trace for
  what is seen, not the camera -- and are of the object channel the project names `DreamCityBlockade`, or `WorldDynamic`
  where it names none. With the channel, what a pawn's capsule says to it says whether it is stopped: the player's
  blocking it and a game's other characters ignoring it keeps out the player alone. The crowd's people block nothing but
  pawns, so no box stops them: they keep to the walk edges the blockades leave open, or go through where
  `bBlockadesStopCrowd` is off -- through the gap a person wide a road's barriers leave. What is shut on the navigation is
  the navigation's own to mark.

  ```
  ; DefaultEngine.ini
  [/Script/Engine.CollisionProfile]
  +DefaultChannelResponses=(Channel=ECC_GameTraceChannel1,DefaultResponse=Block,bTraceType=False,bStaticObject=False,Name="DreamCityBlockade")
  ```

## Zones

A **zone** (`FDreamCityZone`) is an area laid over a city that says, where it lies, what a district says: which district a
block is, whether it is reserved, whether its lots are built against each other, and a lot's height, setbacks, coverage,
grammar, use and yards. It is how a person marks an area out and gives it rules on the spot, instead of writing a `Where` for it.
A zone is in no `.dct`; the definition holds the zones that belong to the city (`FDreamCityDefinition::Zones`). It is a
ring in the plane (X and Y, heights ignored) and `FDreamCityZoneRules`, each rule only where its box is ticked:

| Rule | Says | Asked of |
| --- | --- | --- |
| `District` | a district of the city; the blocks take its `Fill`, `Lots` and every rule of its own that the zone does not say | a block |
| `Reserve` | `Park`, `Plaza` or `Square`: the block is reserved whole as that, open ground the lots round it face (`Layout.md`, Open ground); `None`: it is not reserved, whatever its district reserves | a block |
| `Party` | `Shared`: its lots are built against each other; `None`: every building stands apart | a block |
| `Height` | a span of lengths, from which each lot draws its `lot.height` | a lot |
| `Setback` | a span for each of `Street`, `Sides` and `Rear`, from which each lot draws its own (`lot.street_setback`, `lot.side_setback`, `lot.rear_setback`) | a lot |
| `Coverage` | a span of percentages, from which each lot draws `lot.coverage` | a lot |
| `Grammar` | a weighted set of grammars, drawn as a district's is; ticked in and empty, the lots are left without a building | a lot |
| `Use` | a weighted set of uses, drawn as a district's `Use` is | a lot |
| `Yard` | a yard grammar, the ground round the lots' buildings dressed with it in place of the district's `Yard` ([Yards](#yards)); ticked in and none, that ground is left as it is | a lot; and a block, for its land no lot holds |

- **Where a zone is heard.** A block is in a zone when the ring takes in its centroid, as `Where` asks a block; a lot,
  when it takes in the lot's centre (the centroid of its footprint). The ring is even-odd: a ring that crosses itself
  leaves the crossed part out. A block is taken whole, so a zone that covers the middle of a block rules all of it.
- **Over the district, rule by rule.** A rule a zone says replaces the district's for the blocks or lots it covers, and one
  it does not say is left to the district. A lot rule is drawn for the lot, from a stream of the lot's own named for the
  rule (`H(seed, lot seed, "zone/height")`, `"zone/street_setback"`, `"zone/side_setback"`, `"zone/rear_setback"`,
  `"zone/coverage"`, `"zone/grammar"`), so changing a zone moves the lots it covers and no others. A block reserved whole
  keeps its reservation's grammar, whatever a zone says of grammar. Landmarks and walls are placed by hand and are not
  zoned.
- **Overlaps.** Each rule is weighed on its own among the zones that cover the place and say it: the higher `Priority` is
  heard; of equal priority the later by path, `Folder/Label` compared as written; of equal path the later by the actor's
  name. So a zone of priority 1 that says only a height does not silence a zone of priority 0 that says a district, and
  the order the zones are listed in changes nothing.
- **District.** It is asked at each level of zoning. A primary block whose centroid is in a zone takes the zone's district
  in place of the one `Where` chose, and so its fill. A patch of a patchwork whose site is in a zone takes it in place of
  the patch's own, unless it is the district the block is already: a zone that names a patchwork district over a block of
  it leaves its patches choosing. And a block of the finished layout is moved out of its primary block's district to the
  zone's, which gives it the zone's `Lots`, reservations and every rule after them but not its fill, laid for the district
  it comes from: a zone smaller than a primary block re-zones the blocks a fill made.
- **Reserve.** It is settled before the districts' reservations, which leave the blocks a zone has reserved, or declared
  not reserved, out of what they count and share; a share is of what is left.

A zone that names a district the city does not have, or has no area, is not heard; nor is one that names a yard grammar as
a lot's `Grammar`, or as its `Yard` anything but a yard grammar the city imports.

### Zone actors

A **Dream City Zone** (`ADreamCityZoneActor`; Place Actors: Dream City Zone) is a zone drawn in the level. Its shape is a
closed spline, edited in the viewport as a Dream City spline is; it is read flat, X and Y of the curve made a polyline
within 10 cm of it, and it stays a loop however the spline is edited. Its details are the rules above, each with the box
that ticks it in, a **Priority**, and a **City**: the Dream City actor it is for, as a plot's is -- none is the city actor
in the zone's own level. A district is typed in its rule, so it can be named before any city has been compiled; under
the rules, **Pick District** lists the districts the `.dct` of the city it is for declared when it was last compiled in
the session, and picking one sets the rule and ticks it in, one edit to undo. The actor is for the editor and the compile
only: it is not cooked.

In the editor a zone draws what it says. Its outline is in a muted colour of its own -- one for each district, drawn from
the letters of the district's name, so it is the same every time, and one for each kind of open ground -- over a light,
translucent fill of the same colour just above its points, and its name and what it says (`Old Town`, `Old, height`) lie on
the ground at the middle of the area, face up. All of it is hidden in game. The fill is kept in the zone's own space, so
moving the zone moves it; reshaping, ruling or renaming draws it again.

A city compiled in a level reads the zones the level holds that are for it, as it reads its splines, and no `.dct` names
them (`FDreamCityLevelZones`; `Project.md`): the editor does, and so does a headless compile of a map that holds them
(`dcc.ps1 compile -Map`, which compiles for the city actor it finds in the map, as for plots). A compile that is not about
one city actor takes every zone. A zone with a district or a grammar the city does not have, or a `Yard` that is no yard
grammar it imports, is a warning, said once against the city's file and naming the zone, and is left out whole; so is one that covers no ground, its points fewer than three or in a
line. Each such warning carries the zone (`FDreamCityDiagnostic::Object`). In the editor, every compile of a city -- the
quiet ones that follow an edit too -- says it on the zone: its name in the viewport reads `left out` and why, in a warm
colour, and its details show the whole message under the rules; the message log of a compile asked for links to it.

## Expressions

Expressions are shared with the grammar (`DreamCityExpr.h`): arithmetic, comparisons, `&& || !`, `?:`, `min max
clamp lerp floor ceil round abs`, and draws (`a .. b` with an optional skew, `a ± b`, a log-normal). Zoning answers the
city's names, measured at the block's or patch's centroid, or the lot's:

| Name | Value |
| --- | --- |
| `block.area`, `block.x`, `block.y` | the block's (or patch's) area, cm2, and centroid, cm |
| `lot.<name>` | the lot's values: area, frontage, depth, corner, ... |
| `noise(Scale, Octaves, Seed)` | the city's noise field there, in [0, 1] |
| `dist(Name)` | cm to the nearest road of that class in plan, raised, sunken or on the ground, or to the named line or area |
| `near(Name, d)` | 1 within d of it: `dist(Name) < d` |
| `touches(Name, d)` | in a region's `Where`, 1 where the block's shape comes within d of it at its nearest -- a block a road crosses, or reaching into a corridor along it; inside a named area counts as reaching it; elsewhere `near(Name, d)` |
| `inside(Name)`, `outside(Name)` | 1 inside the named area, or a named line that closes on itself; and the opposite |
| `east(Name)`, `west(Name)` | 1 on that side of the named line or area (below) |
| `highest` | how high the ground is there, from 0 at the city's lowest street to 1 at its highest: the height of the nearest point of a street on the ground -- where the city gives its ground as an expression (`Ground = Height(...)`), the ground's height there, which the streets are laid on; 0 everywhere on level ground, and in the ground's own expression |
| `center` | how near the city's centre it is, from 0 at the boundary's farthest corner to 1 at its centroid (without a boundary, the middle of its streets) |
| `paint(Layer)` | how much of the city's paint layer lies there, from 0 to 1 (below) |
| `follow(Name)` | in a fill's `Turn` or `Orient` only: the turn, degrees, that brings the fill's axis along the nearest road of that class, or the named line or area, at the block's centre -- the smaller of the two, as a street runs both ways |

The named lines are what the network names: a road drawn by hand (its centreline, every spline of a `splines()`),
water (a river's middle, a lake's shore) and a wall (its middle), so `inside(Walls)` is the town a wall closes round. A
road may not share its name with a class or an area (`DCT2002`), since `dist()` could then mean either; `inside()` and
`outside()` of a line that does not close are an error (`DCT2006`).

East is +X and west -X. A place is east of a line when a line through it parallel to X meets the named line to the
west of it and not to the east, and west of it the other way round; an open line is taken on past its ends, straight
along its first and last segments, so a river running roughly north and south parts the whole city. A place in a
bend that the line comes back round, or inside a closed line or an area, is neither east nor west of it.

A district's `Where` draws, if it draws at all, from a stream of the block's own; so does a fill's `Turn` or `Orient`
asked of each block, `Turn = follow(Arterial) ± 8deg`, from `H(fill seed, block, "fill/turn")` (or `"fill/orient"`).
`highest` and `center` are scores: `Reserve = { Castle: 1(Where = highest), Market: 1(Where = center) }` puts the
castle on the highest block and the market on the most central, and they add like any number, `Where = highest +
center`.

## The .dct file

`DreamCity::Dct::Compile(Source, Splines)` (`DreamCityCompiler`) compiles one file to an `FDreamCityDefinition`, with
its diagnostics and the grammar packages it imports (recorded, not resolved yet). `Splines` answers `spline("...")`
and `splines("...")`: the level's Dream City splines in the editor (`FDreamCityLevelSplines`), a table in tests. A city is returned even when it has
errors, for tools to show; do not build one from a result with errors. The definition keeps where the file says what
a problem found later may be about: the statement drawing each road, water and wall, by source GUID (`DrawnAt`; one
`splines("...")` draws several), each district's block, `Fill`, `Lots` and `Grammar` (a patch's `Lots` and `Grammar`
are its district's when it gives none), each landmark and its `Grammar`, the `Ground`, and each import.

`Tests/City/Island.dct`, the modern island city the demo test builds and draws, is a whole city written this way;
`Library/cities/Island.dct` is the same city with its splines drawn point by point. `Library/cities/Medieval.dct` is
a walled market town: four roads enter it through the gates of its wall, an organic old town inside holds a market, a
castle and a cathedral reserved by place, and fields lie outside. `Library/cities/Wards.dct` is two wards side by side on
one grid, one kept and well off, the other let go, poorer and old: the same streets and buildings, the one's clean and the
other's strewn, stained and grimy (The district's character, below). `Project.md` compiles a city together with the
grammars and kits it names.

```text
import "@dreamcity/grammars/Kyoto.dcg";

city Twin(Seed = 11)
{
    Boundary = polygon((0m, 0m), (400m, 0m), (400m, 300m), (0m, 300m));
    area OldTown = polygon((0m, 150m), (200m, 150m), (200m, 300m), (0m, 300m));

    network {
        Cross = line((-20m, 150m), (420m, 150m), Class = Arterial);
        Spine = line((200m, -20m), (200m, 320m), Class = Arterial);
        class Arterial { Width = 18m; Sidewalk = 4m; Priority = 3; Corner = 9m; }
        class Lane     { Width = 6m;  Sidewalk = 1.5m; Priority = 1; Corner = 3m; }
    }

    district Old {
        Where   = inside(OldTown);
        Fill    = organic(Spacing = 35m, Drop = 15%, Class = Lane);
        Lots    = subdivide(Frontage = 6m .. 10m, MaxDepth = 18m, MinArea = 40m2, Angle = 2deg);
        Height  = 6m .. 10m;
        Grammar = Kyoto;
        Reserve = { Market: 1(Where = block.area) };
    }

    district New {
        Where   = else;
        Fill    = grid(Cell = (70m, 50m), Class = Lane);
        Height  = lerp(12m, 40m, noise(150m));
        Grammar = { NY_Tower: 1, Kyoto: 1 };
        Reserve = { Park: 8% };
    }
}
```

A file holds imports and one `city`. Statements are blocks (`word Name { ... }`), declarations
(`area Name = shape;`), properties (`Name = value;`) and, in a pipeline, operators (`Name(...);`). Keywords are lower
case, names PascalCase, and names are declared before anything is read, so a district may measure from an area or a
class declared after it. Values are written as in grammars (`Grammar.md`): units fold to cm, cm2 and degrees.

| Where | What it takes |
| --- | --- |
| `city Name(Seed = n, Paint = "Folder/Label")` | `field Name = amount(...)` or `kinds(...)` ([below](#fields)); `Boundary = shape`, `Ground = Flat \| Project(Actor = "Folder/Label") \| Height(expression)`, `Drive = Right \| Left`, `Outskirts = length` ([below](#outskirts)), `Kerb = length` ([below](#kerb)), `StopWord = "..."` ([below](#junctions)), `BusWord = "..."` ([below](#bus-lanes)), `SignWords = ("...", ...)` (the words the signs its buildings and its dressing mark are written with: [Grammar.md](Grammar.md#signs)), `DistanceFields = Full \| Half \| Off` (how finely the meshes a bake makes of its cells build their distance fields: [Project.md](Project.md)), `PierLights = true` (a panel of light on each face of every pier holding a raised road or rail line up: [Roads.md](Roads.md#a-raised-roads-structure----placepiers-bakeviaducts)), `ParkTerraces = length` (on ground of its own, each park on a slope cut into level terraces that far apart in height, walls, steps and ramps between them: [below](#terraced-parks)), `PlazaGrammar = Name` and `ParkGrammar = Name` (the grammars each plaza and square, and each park or terrace of one, is dressed with as a lot of its own: [below](#dressing-open-ground)), `RoadBlockade = Name`, `WalkwayBlockade = Name`, `FenceBlockade = Name` and `GateBlockade = Name` (the street profiles each kind of its blockades is dressed with: [below](#regions)), `Settle = Name` (the settle table its dressing is settled by: [below](#settling)), `Night = night(Shops = 1, Windows = 1, Lamps = 1, ShopLights = 8)` (how brightly its shops, windows and street lamps give light at night, and how many of the lights near the view are the shops': [Runtime.md](Runtime.md#by-night)), `Crowd = crowd(Main = 2, ShopDoors = 0.08, HomeDoors = 0.02, Station = 1.5, Crossing = 0.3, Night = 0.6)` (how busy its sidewalks are one to the next: [Agents.md](Agents.md#where-and-when)), `Brands = Name` (the brands table its shops are of: [below](#shops-and-brands)), `Preset = Name` (the preset it takes what it does not say itself from: [below](#presets)), `Season = Spring | Summer | Autumn | Winter` (the season it is dressed for: [below](#seasons)), `DropHidden = true` (the bake leaves out what no one can see: [Project.md](Project.md#auditing-a-city)); `area Name = shape`; one `network`; `district`s; one `surfaces`; `rule`s of play ([below](#rules-of-play)) |
| `surfaces` | a material per kind of street surface -- `Ground`, `Carriageway`, `Sidewalk`, `Crossing`, `Median`, `Marking`, `Water`, `Wall`, `Plaza`, `Park`, `Viaduct`, `Trackbed`, `Rail`, `Tunnel`, `Retaining`, `Lamp`, `Cable`, `Kerb`, `Glazing`, `Lettering`, `BusLane`, `MarkingYellow`, `BikeLane`, `ColourPaving`, `Tactile`, `Hump`, `LightPanel`, `HumpYellow` -- as `"path"` or `material("path", Tile = 4m)`; the plugin's own for the paint are decals ([Roads.md](Roads.md#paint----dreamcityroadpaint)) |
| `network` | roads, `Name = shape(..., Class = C, Level = n, Title = "...")` -- `Title` what its name plates say ([Grammar.md](Grammar.md#name-plates)), none unless it says; water, `Name = water(shape, Width, Bank, Bridges)`; walls, `Name = wall(shape, Width, Height, Gates, Grammar, Towers)`; `interchange Name { ... }` ([below](#interchanges)); `underground Name { ... }` ([below](#underground-streets)); `walkway Name { ... }` ([below](#walkways)); `junction Name { ... }` ([below](#junctions)); `roundabout Name { ... }` ([below](#roundabouts)); `class Name { ... }`; one `pipeline { ... }`, its operators run in order, `Conform` and `JunctionRoom` too unless it names them ([Layout.md](Layout.md#the-pipeline)); one `transit { ... }` |
| `class` | `Width`, `Sidewalk`, `Lanes` (a count, split with the odd one forward, or `(forward, backward)`), `Median`, `Corner`, `Crossing`, `Parking` (a strip of the carriageway by each kerb cars park in, each lane beside it keeping 2 m), `Piers`, `Clearance` (how far past its sidewalks lots keep from a raised road of the class: 3 m), `Through` (`true`, a raised road of the class passes through the buildings along it: [below](#ways-through-buildings)), `Priority`, `Access` (`Controlled`, a freeway: below), `Speed` (its traffic's limit, km/h, over its `Priority`'s), `Control` (`Signals`, `Stop`, `Yield`, `None` or `Auto`: how its traffic comes into a junction, [below](#junctions)), `BusLane` (`true`, the lane by the kerb each way for buses alone: [below](#bus-lanes)), `Guides` (`true`, dashed guide lines through its junctions for the lanes turning across the oncoming: [Roads.md](Roads.md)), `Midblock` (a length: a crossing over its roads every so far between their junctions, 10 m at the least: [Roads.md](Roads.md)), `CentreLine` (`White`, `Yellow`, `DoubleYellow` or `Dashed`: how its centre line is painted, [Roads.md](Roads.md)), `LaneLine` (`Solid` or `Dashed`, broken but for the last 30 m before a stop line: the lines between its lanes, [Roads.md](Roads.md)), `EdgeLine` and `BikeLane` (lengths: a white line that far in from each kerb, a shoulder outside it, and a painted lane for bicycles inside that, [Roads.md](Roads.md)), `Diamonds` (`true`, a diamond in each lane before a crossing it comes to: [Roads.md](Roads.md)), `JunctionPaving` (`true`, the junctions its roads come into paved in colour: [Roads.md](Roads.md)), `Channelize` (`true`, what no traffic crosses of the junctions its roads come into hatched in yellow: [Roads.md](Roads.md#hatched-zones----dreamcityhatching)), `Tactile` (a length: tactile paving on its sidewalks, a guiding strip that far in from the kerb and tiles warning of each crossing: [Roads.md](Roads.md)), `Humps` (`true`, a hump across its carriageway before each stop line: [Roads.md](Roads.md)), `NoParking` (`Solid` or `Dashed`: a yellow line along each kerb of its roads nobody parks by, [Roads.md](Roads.md)), `KeepClear` (`Grid` or `Cross`: a box in the middle of the junctions its roads come into nobody stops in, painted in yellow: [Roads.md](Roads.md#hatched-zones----dreamcityhatching)), `CornerPosts` (`true`, a row of short posts along the kerb round the corners of those junctions, where their corner profile stands them: [Grammar.md](Grammar.md#corner-profiles)), `Directions` (`true`, a sign before each junction its roads come into showing which way leads where: [Grammar.md](Grammar.md#direction-signs)), `Foot` (`true`, a way for people on foot alone: below), `Profile`, `Corners` (the corner profile its junctions' corners are dressed with: below), `Gores` (the gore profile the gores where its roads part are dressed with: below), and a value for each of the city's fields |
| `transit` | rail classes, `class Name { Tracks, Spacing, Gauge, Width, Piers, Platform, PlatformWidth, Speed }`; rail lines, `Name = shape(..., Class = C, Level = n)`; `station Name { Line, At \| Near, Title }`; bus and tram lines, `bus Name { Title, Vehicles, Stop, StopBox, stop Name = (x, y) or stop Name { At, Title } ... }` and `tram Name { ... }` ([Transit.md](Transit.md#buses-and-trams)) |
| `district Name` | `Where`, `Fill`, `Infill`, `Lots`, `Height`, `Setback`, `Coverage`, `Skybridges` ([below](#skybridges)), `Spans` ([below](#ways-through-buildings)), `Grammar`, `Use` (a word, or a weighted set as `Grammar`), `SignWords` (its own words for its signs, in place of the city's), `Shops` (what its shops sell, a word or a weighted set as `Grammar`: [below](#shops-and-brands)), `Title` (what direction signs call it: [Grammar.md](Grammar.md#direction-signs)), `Reserve`, `Party = Shared \| None`, a value for each of the city's fields, and `patch`es |
| `patch Name` | the same but patches, and `Weight`; it starts from its district's `Lots`, `Height`, `Setback`, `Coverage`, `Skybridges`, `Spans`, `Grammar`, `Use` and `Reserve`, each of which it may say again, and from its `Party` |
| `landmark Name` | `Footprint = shape` (closed; the ground is its lowest point), `Grammar`, `Yard` (a yard grammar, or `none`: [Yards](#yards)), `Height` (as a district's), `Setback`, `Arch` (how high it stands over the streets under it: [Landmarks](#landmarks)), `Use` (a word), `Title` (what direction signs call it: [Grammar.md](Grammar.md#direction-signs)), `Facing` (a road or `N`, `E`, `S`, `W`: [Landmarks](#landmarks)) |
| `deck Name` | `Area = shape` (closed; the ground is its lowest point where the city stands on none of its own), `Height` (its floor over the ground; 6 m), `Spacing` (its columns'; 12 m) ([below](#raised-and-sunken-roads)) |
| `megastructure Name` | `Footprint = shape`, `Podium` (its roof's height; 18 m), `Arch` (8 m), `Grammar`, `Towers = towers(Count, Size, Height, Grammar)` or `none`, `Stairs` (a class on foot), `Entrances` (60 m), `Use` ([below](#megastructures)) |
| `skybridge Name` | `From = (x, y)` and `To = (x, y)`, a point in each of the two buildings' lots it joins; `Floor` (2), `FloorHeight` (3.5 m), `Width` (4 m), `Profile` (a street profile its floor is dressed with) ([below](#skybridges)) |

Shapes are `line(points...)`, `polygon(points...)`, `circle(Radius, Center, Segments = 64)`, `rect(Size, Center)`,
`spline("path")` and, for roads, `splines("path")`; a point is `(x, y)` or `(x, y, z)`. The boundary and areas are
closed. A circle's `Segments` is a whole number from 3 through 4096, checked before its points are allocated.
Every road and every fill names its class. A road drawn by hand on the ground layer ends at the boundary:
what lies past it is cut away, and a road that leaves and comes back is several roads, the first piece keeping the
road's source and piece k after it drawn from the 128-bit XXH3 of "<source>/edge/<k>". Raised and sunken roads -- a
bridge out to the mainland -- are left whole.

### Raised and sunken roads

A road's `Level` (a statement's, or a spline's own) is the layer it lies on: 0, the default, the ground; above it, raised
roads; below, sunken ones. Its heights are its points' own, whatever its level: the level says what it may meet, not
where it is. Levels are kept apart. A road never fuses with a road of another level, never crosses one, never forms a
junction with one and is never shaped with one, whether it passes over it, across it or runs along it; and it cuts no
block, since only the ground's roads close blocks. A rail drawn at 12 m over a ring road, point for point, is no
junction with the ring, and no warning of one. A rail line with stations is better drawn as one ([Transit.md](Transit.md)):
it is a network of its own, not a road.

Two levels meet at one place only: where a road comes down (or up) onto a road of a level nearer the ground on its
side -- the ground for any level, a lower raised level for a raised road, a shallower sunken level for a sunken one. An
open road on another level than the ground joins such a road at each of its two ends that lies on it -- within the
fuse tolerance of it, at its end or along it -- and has come to the height of that road there, within a metre. That
road is cut there, at a node of its level that both belong to, and the other road starts or ends at that node, at its
place and its height. So a ramp drawn on level 2 leaves a raised road of level 1 and comes down to the ground, and the
ramps of an interchange that would cross one another are drawn on levels of their own. An end in the air over a road
(more than a metre above it) is no join, nor is one that meets a road of its own level; a closed road never joins. A
junction where a road joins is left where it is, and is not merged into a near one ([Layout.md](Layout.md#the-network)).

**Freeways.** `class Freeway { Width = 22m; Sidewalk = 0m; Lanes = (3, 3); Median = 2m; Priority = 5; Access = Controlled;
Speed = 100; }` is a controlled-access road: no junction it runs through has lights, nobody crosses it on foot -- no
crossing is paved at its junctions, whatever the other roads there have -- and a road that meets it only merges onto it or
leaves it on the kerb's side: a ramp leaving its outermost lane, or joining it there and giving way to its traffic. Nothing
turns across it, and nothing turns back on it. Ramps are a one-way class of their own, `class Ramp { Width = 5m; Sidewalk
= 0m; Lanes = 1; Priority = 3; Speed = 60; }`, drawn the way their traffic runs, on a level above the freeway they leave or
join ([Raised and sunken roads](#raised-and-sunken-roads)). Where a ramp meets a freeway it runs along, the freeway runs
on through and the ramp joins it by a taper from its nose, not by a junction ([Roads.md](Roads.md#shaping-a-junction----shapejunction)).
A freeway is drawn raised or sunken: on the ground it closes blocks as any road does, and the lots of those blocks face
it.

### Junctions

A junction three roads or more come into is run by lights unless something says otherwise (`DreamCity::JunctionRules`,
`DreamCityTraffic.h`). A road class says how its traffic comes into one with `Control`: `Signals`, lights; `Stop`, a stop
sign, stopping at the line before going on when the way is clear; `Yield`, giving way; `None`, on its way; or `Auto`, the
default. A junction a freeway runs through has no lights and no rule: traffic merges. Any other has lights where one of its
roads says `Signals`, or every one says `Auto`; else each road comes in as its class says, and one that says `Auto` is on its
way where its `Priority` is the highest of the junction's roads and gives way where it is not -- so `class Lane { ...;
Control = Stop; }` leaves a junction of lanes stopping all round and one where a lane meets an avenue the avenue's, with
no lights. `junction Name { At = (x, y); Control = Stop; }` in a network runs the junction of three roads or more on the
ground nearest `At`, within 30 m, as it says over its roads' classes -- `Stop`, every road stopping; `Yield`, every road
giving way; `None`, every road on its way; `Signals`, lights; `Auto`, as its roads say -- and one with no such junction
near is said, `DCT5503`, and left out. How the traffic takes it is `Traffic.md`'s; a corner profile reads how each of its
roads comes in (`corner.first_control`, `Grammar.md`); and before the stop line of each lane that stops the bake paints
the city's `StopWord`, `STOP` unless it says (`StopWord = "..."`), drawn out along the lane for the driver coming up to it,
ending 2 m before the line or before the arrows there (`DreamCity::Arrows::AddStopWords`) -- and on the face of each stop
sign a profile stands there (`Grammar.md`, Name plates).

**Ways on foot.** `class Stairs { Width = 3m; Sidewalk = 0m; Foot = true; }` is for people on foot alone: no lanes and no
paint, paved as a sidewalk is and walked along its middle; where it climbs more than 8 in 100 it is paved in steps, none
rising more than 17 cm. Where ways on foot alone meet, the junction is paved as they are, and none of them paves a
crossing. A footbridge is one drawn raised over a street, its stairs coming down at its ends: an end that meets no other
road, within 3 m of a sidewalk and 1.5 m above or below it, steps onto that sidewalk ([Roads.md](Roads.md#what-moves-along-the-streets----buildtraffic)).
On the ground a way on foot closes blocks as any road does -- an alley of steps up a hill between two streets. One whose
class says `Moving = 0.5` is an escalator: it carries people up it at that many metres a second, whichever way it is drawn,
and nobody walks down it; it has no parapet, its profile dressing its sides ([Transit.md](Transit.md#stations-escalators)).

**Decks.** `deck Podium { Area = rect(Size = (60m, 50m), Center = (40m, -50m)); Height = 6m; }` is a raised floor for
people on foot, drawn over whatever lies under it -- a block, a street, a junction: flat, its floor `Height` over the
lowest ground under its corners, `H(Lot, city, "deck", Name)`. No lot takes the ground under it: that is open public ground,
paved, the lots round it facing it (`Layout.md`, Open ground), and a landmark standing partly under its edge takes the
underside of its slab as its `lot.clearance`. A landmark whose footprint lies wholly on it stands on it, at its height: it
keeps no ground below -- the fills lay roads under it as under the deck -- and is not said to stand on a road or in no
block. A deck is walked round 2 m inside its edge, and a way on foot whose end lies over it, within 1.5 m of its height,
steps onto that way however far in: its stairs are ways on foot drawn from a sidewalk up onto it. It is baked as a `Plaza`
floor over a slab 80 cm deep, a parapet 1.1 m high along its edge, left open where a way on foot crosses the edge at its
height or ends within 3 m of it, and a column every `Spacing` each way, kept off the lanes and junction faces under it and
left out where the slab is less than 2.5 m over the ground ([Roads.md](Roads.md#a-raised-roads-structure----placepiers-bakeviaducts)).

### Roundabouts

`roundabout Circus { At = (0m, 0m); Radius = 18m; Class = Avenue; Island = RoundaboutIsland; }` in a network puts a ring
round an island in place of the junction of roads on the ground nearest `At`, within 30 m -- where two drawn roads cross, or
where one ends on another (`DreamCity::LayRoundabouts`, `DreamCityRoundabouts.h`). Every road on the ground that comes into
the circle of `Radius` round it is cut where it does, what lies inside left out: the first piece keeps the road's source,
piece k after it is drawn from the 128-bit XXH3 of "<source>/roundabout/<name>/<k>", and both are the drawn road's as the
editor finds them. The ring is a road along that circle, its middle `Radius` from the junction (10 m at least), a point every
3 m and one where each road meets it, drawn from the XXH3 of "roundabout/<name>": of `Class` -- the most important of the
roads that come in where it names none -- its lanes all one way, as many as the class has both ways, the way that leaves
the island on the side away from the kerb: counter-clockwise seen from above where traffic keeps right, clockwise where it
keeps left. It has no sidewalk on the island's side and no crossing over it, at its junctions or between them: people walk
round it outside and cross the roads coming in, each where it meets the ring (`FDreamCityRoad::bRoundabout`). Its
junctions are shaped for its curve, its kerbs and street line round the circle to them and through them, each road
coming in meeting the outer kerb round a fillet ([Roads.md](Roads.md#the-streets-of-a-network----shapestreets)). Its
junctions have no lights, whatever their roads' classes say: traffic on the ring is on its way, and every road coming in
gives way -- stops first where its class or a `junction` there says `Stop` ([Traffic.md](Traffic.md)). The island is a
landmark, `island <name>`, a circle 10 cm inside the ring's kerb that no other lot takes and no fill lays a road across,
drawn by `Island` -- a grammar an import holds, the library's `RoundaboutIsland` (`grammars/Streets.dcg`) a kerb 15 cm
high round grass and a street tree in its middle -- and left open where it names none; no road of its own is said to
stand on it (`DCT5301`, `FDreamCityLandmark::bIsland`). Roundabouts are laid in the
order they are drawn, before the boundary cuts the roads. One with no junction near `At`, a road running through its
ring that does not come to its middle, a class the city does not have, or a ring too wide for an island 3 m in radius
inside it is said, `DCT5505`, and left out.

### Bus lanes

`class Avenue { ...; Lanes = (3, 3); BusLane = true; }` keeps the lane by the kerb for buses alone each way that has two
lanes or more; a way with one lane has none. No other traffic's movement through a junction leads onto a bus lane: the lane
beside it is the outermost of those cars drive, and turns to the kerb's side across it, onto the outermost lane cars drive
of the road it turns into. A bus lane goes straight on and turns to the kerb's side, onto the bus lane of the road it goes
on to or, where that has none, its outermost lane, and turns back at a dead end so ([Traffic.md](Traffic.md#driving)).
The bake paints it from crossing to crossing in `MI_BusLane`, a worn brick red, and writes the city's `BusWord`, `BUS`
unless it says (`BusWord = "..."`), along it every 60 m as a stop word is written, the first 15 m from its start and the
last 10 m short of its arrows or its stop line (`DreamCity::Arrows::AddBusWords`).

### Interchanges

`interchange Junction9 { Over = Way; Under = Avenue; Type = Diamond; Class = Ramp; }` draws the ramps between two roads of
the network where the one passes over the other (`DreamCity::MakeInterchange`, `DreamCityInterchanges.h`): roads of the
ramp class, one way each, named `Junction9/<which>`, each starting on the road its traffic leaves and ending on the one it
joins, at their heights, climbing or falling evenly between them -- but where, in plan, a ramp crosses either road or
another ramp away from its ends, it passes 5.5 m clear of it, over or under: over a road it runs higher than, or cannot get
under, never below the lower road; of two ramps, the higher by those even lines over, unless only the other can be, the
gap between them as near the middle of their heights there as the roads they pass over and under let them climb to;
climbing no more steeply than 6 %. Every ramp is on a level of its own above both roads, so ramps that cross in plan never
meet, and each joins both roads as a road comes down onto a level nearer the ground
([above](#raised-and-sunken-roads)). Over and Under are the first roads their statements draw; Over is on a level above
Under's, Under on the ground or raised, and where their lines first cross Over runs 5 m above Under at least. The ramps
keep to the kerb's side of the traffic they carry, as the city's `Drive` says.

| Property | |
| --- | --- |
| `Type` | `Diamond`: four ramps, two for each way along Over -- one leaving it `Reach` before the crossing and coming down to Under `Spread` along it on the kerb's side, one going up from there to join Over `Reach` after it; the two of a side meet Under at one junction, which has lights. `Cloverleaf`: eight ramps, each way along each road turning right onto the other by an outer ramp and left by a loop three quarters round, so that no traffic crosses another's way. A loop leaves its road after the crossing along a straight 25 degrees off its way, on past its nose, turns round on a circle of its radius kept 2 m clear of both roads' decks, and joins the other road along a straight 25 degrees off its way -- steeper where 25 degrees would meet a road on the other's deck -- so each of its ends is a taper, not a junction; the stretch of a freeway between two of its tapers is shared between their lanes, half each. `Stack`: eight ramps, each way along each road turning right onto the other by an outer ramp, as a cloverleaf's, and left by a flyover -- leaving its road `Reach` before the crossing on the kerb's side, sweeping over both roads a few tens of metres from the crossing, and joining the other road `Reach` beyond it on the kerb's side of the way it now goes. The flyovers off Over run 5.5 m above the higher of the two roads, those off Under 5.5 m above them, climbing to it at 6 % and down again, so the four that cross pass over one another: no loops, no weaving. `Trumpet`: four ramps where one road, the stem -- whichever of Over and Under ends nearer the crossing, past it -- ends just past the other: on the stem's end's side of the through road, the way whose kerb faces it turns left onto the stem by a loop, leaving after the crossing past the stem's deck and coming into the stem's end, and the stem's traffic turns left onto that way by a ramp leaving its end the other side and running round under the loop, 15 m off it, to join the through road beyond; the stem splits there into the two, 25 degrees either side of it. On the other side, each turns right onto the other by an outer ramp. The loop is of `Radius` at most, less where the stem ends too near the through road for it to keep 2 m clear of the through road's deck (20 m at least) |
| `Class` | the ramps' class: one lane, no sidewalk, as `class Ramp { Width = 5m; Sidewalk = 0m; Lanes = 1; }` |
| `Reach`, `Spread` | a diamond's: how far along Over from the crossing its ramps leave and join it, and along Under where they meet it (220 m, 60 m). A stack's flyovers leave and join their roads `Reach` from the crossing (400 m: room to climb two tiers) |
| `Radius`, `Outer` | a cloverleaf's: its loops' radius, and its outer ramps' (45 m; six and a half times the loops', so the outer ramps pass outside them); a trumpet's loop's radius at most and its outer ramps', likewise. A stack's outer ramps leave and join `Outer` from the crossing (a quarter further than `Reach`, so they pass round the outside of the flyovers; at least as far as leaves them a ramp's width and 2 m off the road where the flyovers leave) |

A ramp that would leave or join beyond a road's end, roads that do not cross, roads on one level, a ramp that cannot pass
clear of what it crosses within its length, a trumpet's stem ending too near the through road for its loop or further past
it than its outer ramps reach, and a class or road the city does not have are each said, and the interchange is left out.

A raised or sunken road climbs as its points are drawn, straight between them, and where its grade changes at a point
between its ends it is built round a vertical curve: a parabola from the grade before to the grade after, 10 m long for each
1% the grade changes by, but no longer than either stretch it joins, a point every 5 m along it. Its ends keep the heights
they are drawn at, so it meets what it was drawn to meet; a way on foot is not rounded, since it climbs in steps.

A raised road leaves the land under it to the ground: the lots of a block it crosses stay off its deck, sidewalks included,
and its class's `Clearance` either side of it, 3 m unless it says, the open ground being for its piers ([Layout.md](Layout.md#lots)). Lots keep the identities
they would have had; one cut apart keeps its larger part and one wholly under the road is gone. A sunken road deep enough
to be covered over -- 6.5 m below the ground, a tunnel's headroom and roof -- takes no land: the block's lots stand over it.
Shallower, it is open to the sky between walls, and takes its surface out to its walls and a metre more as a raised road's
piers do, the ground being the height of the ground road nearest it. A landmark stands where it is put, deck or no deck,
and takes the deck's height over it as its `lot.clearance`. A road a fill lays passes under a raised road, or over a sunken
one, only where the two are 5.7 m apart in height at least -- 4.5 m of headroom under a deck: where a ramp comes down to the
street it lands on, or a road runs into its cutting, the fill keeps 3 m clear of it; and since nobody goes there, a street
reaching it is taken back to where it meets the rest. So too of the landing a raised or sunken road runs on along the
ground where it meets no other road there -- only the boundary, and where raised or sunken roads come down: a freeway
coming down at the city's edge, or between two ramps -- which leads nowhere on the ground and is a dead end in the block
the fills lay in; a road on the ground that streets do meet, one a ramp comes down to on its way somewhere, is no landing
(`DreamCity.City.AFillsRoadsKeepOffAFreewaysLandingInTheirBlock`). So too a way for people on foot alone round a block: no street a
fill lays ends on one, nor crosses its steps. A way on foot alone that runs near the ground off it -- a stair up to a
walkway, or down to an underground street -- is not kept clear of: where a street a fill lays comes within 3 m of it
there, the way is left out, as one the `.dct` draws keeps off a street drawn there. A megastructure's stairs are laid after
the fills, clear of their streets ([Megastructures](#megastructures)). Roads drawn by
hand are the author's.

A raised road is baked standing on piers: a slab under its surfaces and a pier down to the ground at most every `Piers`
of its class (30 m when a class does not say; `Piers = 0m` for none, else 5 m or more), as surfaces of the `Viaduct` kind.
Where it is less than 8 m above the ground and no road of the ground runs under it, it stands on a solid fill between
walls instead, and on ground of the city's own the ground rises to it as an embankment where it is under 4 m: a ramp
lands on a fill, not on piers down to the street. A parapet 1.1 m high stands along every edge of a raised road open to the
air, and along the edges of its junctions and tapers, which have faces down to their slab; two raised roads parting meet
at a nose, their corner rounded a metre at most, and the gore between them is one deck out to where it is 3 m wide.
A gore -- there, and on the ground where ramps meet a freeway -- is paved, lined along its sides and painted with
chevrons pointing back to where it begins ([Roads.md](Roads.md#the-gore----gores)).
No pier stands on the lanes of a road under the deck, which the deck spans with a pier each side, and the road is left
alone; a rail without a
sidewalk -- `class Rail { Width = 16m; Sidewalk = 0m; }` -- bakes none, and no crossing where it meets a junction, and
has no street profile unless its class names one ([Roads.md](Roads.md#a-raised-roads-structure----placepiers-bakeviaducts)).

A sunken road is baked between walls: where it is open to the sky, a wall 50 cm thick along each edge from the road up to
the ground, its coping meeting the ground, and a railing along it where it drops to the road; where it is covered, a
tunnel, its walls up to a roof 5.5 m over the road, lamps along its roof's middle (`Lamp`, `/DreamCity/Materials/Streets/MI_Lamp`,
giving light of its own); a portal over each mouth, from the roof up to the ground; and a wall across where it ends below
the ground -- surfaces of the `Tunnel` kind. The ground is drawn without the land it is open over
([Roads.md](Roads.md#a-sunken-roads-structure----opencuts-baketunnels)).

`surfaces { Carriageway = material("/Game/City/MI_Asphalt", Tile = 5m); Sidewalk = "/Game/City/MI_Paving"; }` draws
those kinds with the city's own materials; the others keep the plugin's, `/DreamCity/Materials/Streets/MI_<Kind>`. A
street surface's texture coordinates are its position over `Tile` (1 m when not given), along the road for its strips,
so a material made for the pack's own floors, one texture repeat per tile, lies as it does on them.

The decals a game lays over the ground -- frost, puddles, tracks -- are DBuffer decals, drawn on what answers them
(`DreamCity::Decals::OfKind`, `DreamCityDecals.h`). What is walked and driven on takes them: `Ground`, `Carriageway`,
`Sidewalk` (the platforms' floors are of it), `Plaza`, `Park`, `ColourPaving`, `Tactile`, the humps, and the kinds of paint.
A face standing up from the ground or hanging over it refuses them, so one laid over the ground does not run down it:
`Kerb` (a kerb's face; its top is the sidewalk's), `Viaduct`, `Retaining`, `Tunnel`. The rest are neither. The plugin's own
are so -- those that refuse them are of `/DreamCity/Materials/M_SurfaceFaces`, the master as `M_Surface` is but answering
none, a retaining wall's stone of `M_RoofTilesFaces` as `M_RoofTiles` is -- and a city's own material for a kind that does the
other is said when the city is compiled: one that should take
them whose master answers no DBuffer decal (its `MaterialDecalResponse` None) or that is not opaque or masked (`DCT8008`),
a face whose master answers them (`DCT8009`); warnings. The streets' paint is itself drawn as mesh decals, which the engine
draws before any decal of a game's in the same pass: a game's frost lies over the lines, whatever its decals' sort order.

Open public ground (`Layout.md`, Open ground) is drawn as surfaces of its own over the ground of its block, a centimetre
above it as back alleys are: `Plaza`, paving, where a landmark's `Setback` keeps ground clear round it and over a block
reserved as `Plaza` or `Square`; `Park`, a lawn, over a block reserved as `Park`. Everything else of a block is `Ground`,
and the banks of a river or a lake are `Sidewalk`. A grammar's own `poly(...)` over a reserved block lies above them.

A class's `Profile = Road_City` names the street profile its roads are dressed with: lamps, trees, bollards and the
like, placed along them by a `profile` block of a `.dcg` the city imports (`Grammar.md`, Street profiles). It changes
nothing of the layout -- the roads are still drawn from the class's widths, lanes and median -- and a profile no import
holds, or a grammar named in its place, is an error where the class names it (`DCT2093`), as is a profile named where a
district, landmark or wall names a grammar.

`DreamCity::DressStreets` (`DreamCityStreetProfiles.h`) lays each class's profile along its roads once the streets are
shaped, and the project build does so for every road whose class names one it holds (`FDreamCityBuiltCity::Streets`):

- A profile runs on each road between its junctions, from the end of the crossing at its start -- or the junction's cut,
  where there is no crossing -- to the start of the crossing at its end: nothing it places stands in a junction's face
  or on a crossing. A road the junctions and crossings take all of is not dressed.
- The road is straightened for it into a section from street line to street line, X across from the street line on a
  driver's right, Y along its centreline from where the piece starts; with `Reverse = true` the piece runs from the
  road's end node instead, and its right is a driver's left. A road narrower than the profile's `MinWidth` is skipped.
- What the profile places is bent back onto the road by its distance along the centreline -- one U for the whole road,
  so pieces neither overlap at a bend nor leave a gap there: the outside of a bend spreads them a little and the inside
  draws them together. A piece stands where its origin falls, upright, turned with the road there, at the height the
  carriageway has there (on the ground, for a city that stands on one); a piece is not itself bent, so a long one -- a
  kerb stretched along a whole curved road -- should be split along Y into short ones, or laid with `Fit = Deform`.
  The section carries the road it is laid along (`FDreamCityRoadSection::Road`: the centreline's points, as the
  carriageway lies, each with its distance along it, and `Right`), and a `Deform` piece's mesh is bent along it
  continuously, at its offset from the centreline and its height above it (`Grammar.md`, Terminals); the piece is
  still placed on its chord, as above, for whatever cannot bend a mesh. A road that runs straight and level is not a
  curve: its `Deform` pieces are stretched ones.
- A piece's identity hangs off the road's sub-edge and its path, H(Instance, H(Scope, sub-edge, path)), and its draws
  come from H(seed, city seed root, sub-edge): what stands along one road keeps its identities, its draws and its place
  when another road changes, as long as its own road and its junctions do not.
- The bake places what the profiles placed as it places the lots' pieces, with their slots' materials and the palettes
  each road drew from, and keeps it apart from them, each piece under its road (`UDreamCityData::StreetPieces`,
  `Project.md`). The city actor's preview, the baked cells and a city grown at run time draw it (`Runtime.md`); hands do
  not change it, and nothing grows it again at run time.

The library's island dresses its arterials as boulevards and its collectors as streets
(`@dreamcity/grammars/Streets.dcg`, `Grammar.md`): `class Arterial { ...; Profile = Boulevard; }`. Their junctions'
corners take the library's corner profile, `Corners = StreetCorner`: kerb stones round each, and a traffic light by each
corner the traffic comes in by where the junction has lights. Its `CornerSignals` stands the traffic lights alone, for a city whose roads have no profile to carry kerb stones on round the corner.

A class's `Corners = Corner_City` names the corner profile the corners of its junctions are dressed with: the signal
posts, signs and bollards that stand where a sidewalk turns from one road to the next (`Grammar.md`, Corner profiles).
Each corner lies between two roads, and takes the profile of the higher-ranked of their classes that names one (of two
as high, the class whose name sorts first); a corner profile no import holds, a grammar or a street profile named in its
place -- or a corner profile named as a class's `Profile` -- is an error where the class names it (`DCT2093`).
`DreamCity::DressCorners` (`DreamCityStreetProfiles.h`) lays them, and the project build adds what they place to the
roads' (`FDreamCityBuiltCity::Streets`, each marked a corner):

- A corner runs along its kerb from where the first road's kerb meets the junction to where the last road's does, the
  junction on its left and its sidewalk on its right, at the heights its sidewalk is drawn at; the section is the
  sidewalk straightened as a street piece's right sidewalk is, X from the street line to the kerb, as wide as the
  narrower of the two roads' sidewalks, Y along the kerb. Where ramps meet a freeway there are no corners.
- A piece's identity hangs off the corner, H(Node, junction, "corner", first road, last road), and its draws come from
  H(seed, city seed root, that identity).
- What it places is baked with what the street profiles placed, each piece under the corner's first road; each point it
  marks goes with the road whose end of the corner it stands nearer (`FDreamCityPoint::Road`) and its junction
  (`FDreamCityPoint::Junction`), so a signal post's lamp shows that road's light at that junction (`Traffic.md`).
- Whether a junction has lights is decided once, by `DreamCity::SignalledJunctions` (`DreamCityTraffic.h`), for its
  corners as for the traffic that stops at them: every junction three roads or more come into, but those a freeway runs
  through.

A class's `Gores = Gore_City` names the gore profile the gores where its roads part from others are dressed with
(`Grammar.md`, Gore profiles): the posts and crash cushions that stand in the wedge between a ramp and its freeway
([Roads.md](Roads.md#the-gore----gores)). Each gore lies between two roads, and takes the profile of the higher-ranked of
their classes that names one, as a corner does; a gore profile no import holds, or a profile of another kind named in
its place, is an error where the class names it (`DCT2093`). `DreamCity::DressGores` lays them, and the project build adds
what they place to the roads' (`FDreamCityBuiltCity::Streets`, each marked a gore, `FDreamCityDressedStreet::GoreNode`),
each piece under the road whose class dressed it. The library's `FreewayGore` (`@dreamcity/grammars/Streets.dcg`), named
as a freeway class's `Gores = FreewayGore`, stands a post on the gore's middle every 3 m or so, and a crash cushion against
a nose the traffic drives at -- where a ramp parts, not where one joins.

`River = water(line(...) | polygon(...) | spline("..."), Width = 36m, Bank = 8m, Bridges = Arterial | { A, B })` is a
river (an open shape, its middle; Width required) or a lake (a closed shape, its shore). Its water grown by Bank on
both sides is a shore, a closed edge of the network that closes blocks as the boundary does, with no surface and no
street frontage: what lies inside it is not a block, and no lot reaches into the water or onto a bank. The lots along it
face the water and its promenade, though: their edges there are `Front`, tagged `open`, `water` and `boundary`
(`Layout.md`, Open ground). Roads drawn by hand of
the classes in Bridges cross it; every other one ends at the bank, cut as at the boundary. A junction a few metres
short of where a bridging road goes onto its bridge -- a street along the river crossing it -- is shaped whole all the
same, its face reaching on past the bank's edge and the bridge starting where it is done (`Roads.md`, The streets of a
network). A street along the river that is to pass under the road rather than cross it is drawn on
the ground, and the road raised over it on a deck of its own from before the street to past the bank, coming down to
the ground at a landing either side (a road's `Level` in the table above; `Roads.md`, A raised road coming down to a junction): on two
levels the two never meet, and the river's bridge is the deck's. The water is drawn a little
below the ground and the banks as a promenade, both inside the boundary (out to the outskirts where the city draws them),
a quay along the water's edge from the bank down a metre into it. A river's identity is its source, as a
road's.

`Walls = wall(polygon(...) | line(...) | spline("..."), Width = 4m, Height = 9m, Gates = Arterial | { A, B } |
where(Arterial), Grammar = TownWall | { A: 3, B: 1 }, Towers = every(40m .. 60m))` is a town wall: its middle, open or closed, grown by half its width either side
and mitred where it turns (`Width` 3 m and `Height` 8 m when not given). Its two faces are closed edges of the network
(`EDreamCityRoadKind::Wall`) that close blocks as a shore does, with no surface and no frontage; what lies between them
is wall, not blocks, and the edges of lots along it carry the tag `wall` (`edge.wall` in a grammar, as `boundary`
marks the city's edge). Every road drawn by hand on the ground layer that crosses it ends at its faces, cut as at a
bank, except roads of the classes in `Gates`, which pass through it at a gate; a fill's roads never cross it. A wall's
identity is its source, as a road's; its outer face keeps it and the faces after it are drawn as a road's pieces are.

Each run of a gate road between the wall's faces is a gate (`FDreamCityLayout::Gates`): gate k of that road through
that wall, counted along the road, `H(Lot, city, "gate", wall source, road's parent edge, k)` (`DreamCity::GateId`).
It records where the road crosses the wall's middle, which way is out of the town (away from what a closed wall
encloses; to a driver's right along an open one), the opening -- the road's width and sidewalks -- and a gatehouse's
footprint: the wall's width deep, the opening and a tower of half again the wall's width either side long, starting at
its outer face.

What of the wall stands inside the boundary, less the openings the gate roads pass through, is baked as a surface of
its own (`EDreamCitySurfaceKind::Wall`): a top at its height and faces down every side of it. A wall with a `Grammar`
is built by it instead, and the bake lays only the ground under it: each segment of its middle less the gatehouses is
a stretch, piece k along segment i a lot `H(Lot, city, "wall", wall source, i, k)` (`DreamCity::WallStretchId`) with
`lot.wall` 1 and `lot.gate` 0, and each gate's footprint is a gatehouse's lot under the gate's identity, with
`lot.gate` 1, `lot.wall` 0 and `lot.opening` its gateway's width. Both stand in no block, draw their grammar from the
wall's weighted set as a landmark does, take `lot.height` from the wall, start at their longest face out of the town
(`Front`; the faces into it are `Back`, the rest `Side`) and a gatehouse's fronts face its road.

`Towers = every(a .. b)` (or `every(d)`) stands towers on it: one at each corner where its middle turns by 30 degrees
or more and at each end of an open wall, and along each run between two of them as many as the run's length takes at a
spacing it draws between a and b, evenly spaced (a closed wall with no corner is one run round it from its first
point). A tower is a square one and a half of the wall's widths across, on its middle, along it or along the corner's
bisector, and a third higher than the wall; none stands where it would reach into a gatehouse, and the spacing is at
least three of the wall's widths (`DCT2006`). Without a grammar the bake stands each up as a piece of wall of its own;
with one, the stretches stop at the towers and each tower is a lot, tower k counted along the wall from its start
`H(Lot, city, "tower", wall source, k)` (`DreamCity::WallTowerId`), with `lot.tower` 1, `lot.wall` and `lot.gate` 0,
and its height. `Gates = where(Arterial)` is `Gates = Arterial`, as the syntax proposal writes it.

A spline is an `ADreamCitySplineActor` in the level, named by its outliner folder and label: `spline("Island/Coast")`
is the actor labelled Coast in the folder Island, and `splines("Island/Arterials")` every one in that folder or below,
ordered by path and then identity; slashes round a path do not count. A curve is read as a polyline within 10 cm of
it, straight segments as their two points, heights kept. A road read from a spline keeps the actor's `SourceId`, so
renaming, moving or reshaping it keeps every block and lot that hangs off it; a copy of the actor is a new road (the id
is not copied, and a copy that arrives with one is given its own when it registers -- of two that share one, the one
made in this session gives way to the one loaded from disk). Pasted, duplicated with Ctrl+D or an Alt drag (which copy
and paste too) or duplicated alone by code, a road comes without the id. A copy of the whole map -- duplicated in the
content browser, or saved under another name -- keeps every road's id, as play-in-editor does, so a city reads the same
blocks and lots from the copy. Two loaded from disk that share an id are an error (`DCT8004`) naming both. A message
names a spline by its outliner folder and label, and so does the name a city gives what it reads from one
(`FDreamCityDefinition::DrawnNames`, `OuterRing (Xindu/Roads/OuterRing)`): never by the map it is in, which a copy of
the map changes. A road drawn in the text has no actor, so its source GUID is the 128-bit XXH3 of its name
(`DreamCity::Dct::InlineGuid`, `Boundary` for the boundary): renaming it is a new identity, as renaming any named
declaration is.

`Name = streets("path", Class = Lane, Infill = false)` in the network reads every spline at the path, or in that folder or
below, as a small road drawn by hand (`FDreamCityDefinition::DrawnStreets`): not a road that closes blocks, but one laid
with the fill of the blocks it lies in -- with their `Infill` where `Infill` is true -- as a kept small road is, the fill's
own laid round it and none along it ([Overrides.md](Overrides.md#small-roads-drawn-by-hand)). It is of the class its spline
gives (its **Road** `Class`) or else `Class`, and as wide as that class, on the ground: a width, lanes, a median or a
level its spline gives are not read (`DCT8007`, a warning). A folder with nothing in it is no error: the streets are still
to be drawn there.

`edits { ... }` in the city says what a hand moved of the roads the city lays, as how they differ from what it lays
(`FDreamCityDefinition::RoadEdits`; [Overrides.md](Overrides.md#roads-moved-in-the-text)), each naming what it moves by its
identity as its string form writes it:

```
edits {
    Near = 8m;  Turn = 20deg;
    junction("DC:node:a01b9c3e7d22f415", Near = (12m, 34m), By = (4m, -1.5m));
    road "DC:edge:5c1e0a7f93b2d4e1"(Near = (12m, 70m), Heading = 90deg) { bend(28m, 3.5m); bend(51.5m, -2m); }
    remove("DC:edge:77d03e5b1a9c0f42", Near = (60m, 120m), Heading = 0deg, Fill = Infill);
    street BackLane = line((40m, 20m), (61m, 26m), Class = Lane);
}
```

`junction` moves a junction `By` in plan; `road` bends a road a fill laid through points, each `bend(Along, Left)` that far
along it from its first point, as its fill laid it, and that far to its left, moving it only between the roads it meets either
side; `remove` takes one out; `street` adds a small
road, laid as one `streets()` reads is (`Infill = true` for the Infill's), as `H(Edge, H(Source, guid), "street")` with the
guid `DreamCity::Dct::InlineGuid("edits/" + its name)`. `Near` is where the junction stood, or the road's middle, and
`Heading` the way the road ran there, when the edit was written; `Fill` which fill laid the road -- `Block`, the block's own,
unless it says `Patch` or `Infill`. The block's `Near` and `Turn` say how near where its own stood, and how nearly the way its
own ran, what an edit follows when the city no longer makes its own must stand (8 m and 20 degrees unless said). Two edits of
one road or junction are said, the first kept (`DCT5213`), and an edits block is one a city has once.

A road read from a spline can say what it is over what its statement and its class give it, on the spline itself
(the actor's **Road** values, `FDreamCityRoadOverrides`), each only where its box is ticked: another `Class` the city
declares -- for everything a class gives, its corners, crossings, rank and profile, and what it passes as at a river
or a wall -- and its own `Width`, `Sidewalk`, `Lanes` (forward and backward), `Median` and `Level`. One road of a
`splines("...")` folder can so be a wide one, a one-way one or a raised one without a statement of its own; a class
the city does not declare is an error at the statement reading the spline (`DCT2003`). They are values, not identity:
changing one compiles the city again, as for any change to the spline (`Project.md`, Following the level), and keeps
every block and lot that hangs off the road. Read as water, a wall, an area or a tensor field, a spline's Road values
are not used.

What hands do with an identity, in the editor, each undoable. A spline duplicated or pasted -- the editor duplicates
by pasting, and copying never takes the id along -- is a new road, and the editor says so once, by the name it gave
the copy. **Give It a New Identity** (the actors' context menu, or Issue New Identity in a spline's details) makes a
road a new one: for two that share one (`DCT8004`). With two splines chosen, **Give A's Identity to B** has B stand
for A from now on -- what a city hung off A hangs off B, and A is a new road: a road drawn again to replace an old one
keeps the old one's blocks and lots (`ADreamCitySplineActor::TakeIdentityFrom`). Either way the cities that read the
splines are compiled again, as for any change to them (`Project.md`, Following the level), and an undo puts the ids
back (`DreamCity.City.LevelEdits.ARoadDrawnAgainTakesTheOldOnesIdentity`).

- **Where** asks a block (or a patch) and is a condition; `else`, or no `Where`, takes everything. A district after an
  `else` is never chosen (a warning), and likewise a patch. So is one whose `Where` holds in none of the city's blocks and
  that no zone names, or a patch none of its patchwork's patches takes -- which the compile cannot tell, and the build
  says, at the district or patch (`DCT2020` both; `DreamCity.City.Project.ADistrictOrPatchNoBlockTakesIsSaidAtIt`).
- **Weight**, a patch's alone, is a share: where the patch's `Where` holds, it takes the patch with that chance, drawn
  from a stream of the patch's own (`H(seed, patch seed, "weight/<name>")`), and otherwise the next patch is asked. A
  patch with a `Weight` and no `Where` is not the `else`: `patch Park { Weight = 6%; }` before the `else` makes about
  one patch in sixteen a park, the same ones every time.
- **Fill** is `grid(Cell = (along, across), Turn, Jitter, Merge, MinGap, Alley, Class)`,
  `organic(Spacing, Jitter, Drop, MinRoad, Class)`, `patchwork(Size, Jitter, MinRoad, Class, Room)` (`Room`, on
  unless `Room = false`, keeps its patches' corners out of the room its roads need beside the block's, `Fills.md`, Patchwork),
  `tensor(Field, Spacing, Class)`, `fields(Size = a .. b, Hedge, Class, Orient)`, `loop(Depth, Span, MinSpan, Radius,
  Class)` (lanes in a U off the block's quietest road, `Fills.md`) or `none`. A grid's `Turn` and a
  fields fill's `Orient` turn it from the block's own axis: a fixed angle, or one asked of each block --
  `Turn = follow(Arterial)`, `Turn = 0deg ± 4deg` -- that may read `follow()`, block.\*, `noise()`, `highest`,
  `center`, `dist()` and draw. Fields given an `Orient` are laid along it and across it; without one each piece is cut
  across the longer side of the smallest box round it. A fields fill's blocks are its
  fields, each one lot with `lot.field` 1 and `lot.hedge` its hedge's width, whatever `Lots` says (a warning if it
  says anything, `DCT2040`). A tensor fill's `Field` is the lines its streets follow (`Fills.md`): a
  road or water the network declares (a river's middle, a lake's shore), an area, `Boundary`, or `spline("path")` and
  `splines("path")`; with none, the block's own roads. A name is read once the whole city is, so what it names may be
  declared after the district.
- **Infill** is a second fill, `grid(...)`, `organic(...)` or `loop(...)`, or `none`: laid again inside each block the
  fill (and its patches' fills) closes, with roads of a class of its own -- ways on foot through big blocks between their
  buildings, with a class `Foot = true`, narrow lanes, or lanes in a U round a row of homes. Its roads are numbered apart from the fill's, the lots face them, and a
  `Reserve` with an `Area` may keep a small block they close as a square (`Fills.md`, Infill).
- **Lots** is `subdivide(Frontage = a .. b ~ skew(k), Wide, MaxDepth, Angle, MinArea, MaxArea, Flag, Inner, MinWidth,
  Notch, MinCorner)`, or `whole`: each block one lot. `Inner` is `Lots`, `Courtyard` or `Merge`; `Flag` is `Allow` (a
  3 m pole), `Deny`, or a pole's width (`Layout.md`). `MinWidth`, `Notch` and `MinCorner` tidy the lots once they are
  cut: a lot narrower than `MinWidth` joins the lot beside it, steps and notches smaller than `Notch` are folded away,
  and a corner sharper than `MinCorner` is trimmed. They are on unless set to 0: `MinWidth` is 4 m, or a quarter of the
  narrowest frontage if that is more, `Notch` is 2 m and `MinCorner` is 30deg.
- **Height** is a length asked of each lot.
- **Setback** is how far a building stands back from its lot's lines: a length, the same all round, or
  `setback(Street = 3m, Sides = 2m .. 4m, Rear = 6m)`, each asked of each lot as `Height` is -- from its street edges,
  from its sides that no neighbour builds against, and from its back. A side shared with a neighbour (`Party = Shared`)
  stays on the line; with `Party = None` both neighbours keep their sides, so two buildings stand twice it apart.
  `setback(...)` sets only what it names: `setback(Street = 3m)` leaves the sides and the back as they were -- none in a
  district, its district's in a patch. A negative length is no setback.
- **Coverage** is the most of its lot a building covers, a share asked of each lot (`Coverage = 50% .. 70%`), held to 0%
  to 100% where it is used: while the
  building would cover more, its back and its open sides come in further, its street line kept.
  Zoning keeps both on the lot (`lot.street_setback`, `lot.side_setback`, `lot.rear_setback`, `lot.coverage`), and the
  grammar starts from the footprint they leave -- in the bake, in a lot grown at run time and in the PCG nodes alike.
  A building is never narrower than 5 m: its footprint holds a circle that wide, setbacks and coverage stopping short of
  less. A lot too small for its setbacks takes half of them, then a quarter, and one too small even for that is built to
  its lines -- or, narrower than 5 m itself, not built on at all, a sliver left by a raised road's clearance or a lot as
  deep as its setbacks being no place for a building; what the building leaves of the lot stays open ground. Nor is any
  part of it narrower than 4 m (`DreamCity.Grammar.LeastPart`, cm; 0 for none): an arm of the lot its setbacks did not take
  -- two of its edges running almost alongside each other, as where the lot is too small for all of them -- is cut away
  before the grammar builds, opened off it (each edge moved in by half that and out again, back to its line), and is the
  lot's open ground; said, `DCG5104` (info), with how much. Not where that would take more than a quarter of the
  footprint -- a part joined by a neck is no arm -- nor a landmark's footprint, drawn by hand, nor a plaza's, a park's or
  a square's ground. A grammar's own `setback()` comes on top.
- **Grammar** is a name or a weighted set, `{ A: 3, B: 1 }`.
- **Yard** is the yard grammar the ground round its buildings is dressed with, by name, or `none` (a patch that keeps none
  of its district's): every yard and way out of its lots, and the courtyards and spare land of its blocks ([Yards](#yards)).
- **Reserve** is a set of shares, `Plaza: 10%`, drawn by lot, and counts, `Market: 1(Where = score)`, the best
  blocks by the score; either may limit the blocks' area, `Temple(Area = 2000m2 .. 11000m2): 12%`. A share is written
  as a percentage and a count as a whole number. A share takes the blocks in the order drawn for it that bring it nearer
  its part of the district's land, passing over one too big for that -- one that would carry it further past than it is
  short -- for a smaller one after it; and a share of more than nothing in a district with a block it may take has one,
  the smallest, though each carries it past (`DreamCity.Reserve.AShareOfSomethingHasABlockThoughTheFirstDrawnCarriesItPast`).

What an expression may read depends on where it stands:

| | block.\*, noise(), dist(), near(), inside(), outside(), east(), west() | lot.\* | draws |
| --- | --- | --- | --- |
| `Where`, a reservation's `Where` | yes | | yes |
| `Height` | yes | yes | yes |
| a fill's `Turn` or `Orient`, which may also read `follow()` | yes | | yes |
| widths, other fill and lot parameters, points | | | |

`highest`, `center` and `paint()` stand with `block.*` and `noise()`: wherever a place is asked about.

**Paint.** `city Town(Seed = 7, Paint = "Town/Zoning")` names a Dream City Paint actor in the level, by outliner folder
and label as splines are: layers of weights a hand painted over the city, each a name and a square grid of cells
(`CellSize`, 5 m by default) starting where the actor stands, so it moves with the actor. `paint(Shops)` reads the
layer Shops where the expression is evaluated -- the four nearest cells blended by how near their centres are, 0 to 1
-- so `Where = paint(Shops) > 0.5` puts a district where it is painted, `Height = lerp(10m, 60m, paint(Tall))` raises
lots under the brush, and `Market: 1(Where = paint(Market))` reserves the block painted most. A layer the paint does not
have yet reads 0, with a warning (`DCT2003`). A layer holds weights for `paint()` to read, or a field's amounts or kinds
painted over what the city gives it ([Fields](#fields)). `paint()` with no `Paint` is an error (`DCT2040`), and so is a `Paint`
with nothing there or no level to read it from (`DCT8006`). What the city read of the paint is part of what it read of
the level, so painting compiles it again as moving a spline does (`Project.md`, Following the level); the Dream City
Paint editor mode paints it (`DreamCity.City.Paint.*`).

`Ground = Height(20m * noise(600m, 3) + 30m * center)` stands the city on ground of its own, as high at each place as the
expression says there: it asks about a place as a district's `Where` does -- `block.x`, `block.y`, `noise()`, `dist()`,
`near()`, `inside()`, `outside()`, `east()`, `west()`, `center`, `paint()` -- from the same noise field, and a range in it
draws from a stream of the place's own, so the same place is always as high (`FDreamCityGroundField`). The city is set on
it as on a level actor (below), without one, its ground roads and nodes at its height; but since the city owns this
ground and fits it to its roads (below), the roads are engineered to it. No road climbs faster than its class allows --
6% for a freeway, 10% for a main road (`Priority` 3 and over), 15% for a street, none for a way on foot, which climbs in
steps: the nodes are held so no road between two is too steep. Each junction's face leans with the main road straight
through it -- the two roads of the highest priority running on from each other within 30 degrees -- at the ground's grade
along it, 8% at most, so the main road carries on at its grade and only the roads crossing it ease in; a dead end and the
bend where one road becomes the next lean along their road the same way; elsewhere a face leans gently with the ground,
3% at most (`FDreamCityJunction::Tilt`, `FDreamCityStreets::FaceHeight`). A road's surface takes one profile instead of
being draped: the ground under its centreline, measured every 5 m and held to its class's grade, eased past where each
junction cuts it to the face's height there -- over 15 m, and up to 40 m the more its grade parts from the face's -- and
held to the grade again once eased; across, it is level from kerb to kerb with its sidewalks, but where it meets a face that
leans across it, it leans with it at its cut and less as it eases away. Its carriageway, sidewalks, crossings, median,
parking, paint and lanes all take their heights from that one profile. The layout keeps it sampled every 5 m (`FDreamCityLayout::Ground`); a raised road's piers stand on it,
and a sunken road is measured below it, open to the sky or a tunnel ([Roads.md](Roads.md)). The ground is then fitted to
the streets (`FDreamCityFittedGround`, `DreamCityTerrain.h`): under every road and junction on the ground as high as its
surface -- over a junction's corner sidewalk as high as the corner is drawn, graded along its outline from where the roads
are cut, not on the face's plane -- easing back to its own height within 10 m of their edges -- so the land meets each street line where the
sidewalk lies and never comes up through a road, and a road climbing a hill runs through cuttings and over embankments of
the ground's own. Each lot is a terrace, level at the height of the fitted ground where its first front meets its street,
or at its middle where it faces none (`DreamCity::TerraceHeight`); what stands on a deck stays on it. The bake draws the
blocks' land round the terraces, the plazas, the parks and the alleys over the fitted ground, a point every 5 m -- the
ground's own cell -- within each and every 2.5 m along its outline, as often as a terrace's wall has a piece, so a hill is
drawn as a hill and the walls measured from the fitted ground meet it piece by piece; where a triangulation of a piece of land would lose any of it, a lot touching its outline, it is
drawn square by square of that grid instead -- a block runs to the middles of its roads, so the surfaces of
the roads round it and of their junctions are cut out of its land and open ground first, and the land never comes up
through them; each terrace level; and, along a terrace's edges, a wall where it
and the land or the terrace beyond part by more than 5 cm -- looked at 30 cm out, in pieces of at most 2.5 m, each split
again where what lies there changes, from another terrace to the land, and where the land there passes the terrace's
height, so each part is walled on its own side -- standing from the lower up to the higher, the higher terrace of two
standing it, reaching half a metre below the lower side, a coping 30 cm wide and 15 cm high along its top on the higher
side where it is more than 30 cm high, stopping short where what lies under its back -- the terrace, another, the land
or a road -- is more than 30 cm below its top, as by a corner where the next wall turns away or at a sharp one. Land left
in a gap between two terraces narrower than the 30 cm a wall looks across lies at the ground's height: each terrace
closes it along its own edge, up or down from its top, where the wall between the two does not stand over it. All of it
is a surface of the `Retaining` kind, `/DreamCity/Materials/Streets/MI_Retaining` unless the city's `surfaces` says. A junction's face leaning across a road can bring a corner's sidewalk over the
carriageway at a sharp corner; a corner's sidewalk is drawn without the face and the surfaces of the roads meeting there.

### Fields

What the pieces along a street are, where they stand -- whether a rail is broken, a verge gravel or grass,
how busy a sidewalk is -- is a field of the city's, which a street or corner profile reads as `field.<Name>` where it
lays each piece (`Grammar.md`, Street profiles), and a building's grammar, or a plaza's or a park's, as its lot has it.
The city declares each:

```text
field Damage   = amount(Default = 0);
field Shoulder = kinds(None = 0, Grass = 1, Gravel = 2, Default = Grass);
```

An amount runs from 0 to 1; kinds are each named and numbered, 0 to 255, and the number is what is painted and kept, so
reordering them changes nothing. A road class and a district give a field a value by its name, an amount or a kind's
name -- `class Lane { Width = 6m; Shoulder = Gravel; }`, `district Old { ...; Damage = 0.3; }` -- and a patch starts from
its district's. Where a profile reads a field, it is, first to last: what a hand painted over it, a layer of the city's
paint of the field's name (an `Amount` layer for an amount, a `Kind` layer for kinds, laid over the roads on its `Level`,
0 the ground's, so a raised road over painted ground reads none of it); what stands there and gives it a value of its
own; what the class of the road being dressed gives it; what the district of the lot nearest gives it, within 20 m; and
its default (`DreamCity::FDreamCityFields`). A painted amount is blended with what the city gives as `paint()` blends its
cells, an unpainted cell standing for the city's own; a painted kind is the cell's, never blended. Painting 0 -- no
damage, no shoulder -- holds that 0 against what the city would give, while rubbing the paint out lets the city's own
show again: the two are not the same. A paint layer of a field's name holding the wrong thing -- weights, or amounts for
kinds -- is not read, with a warning (`DCT8006`). A field cannot take the name of a class's or a district's own value
(`Width`, `Height`, ...), and a value of one the city does not declare, or a kind it does not name, is an error.

A lot reads the fields its grammar reads once, before it grows, at the centre of its footprint -- where a zone asks of a
lot -- on the ground (`FDreamCityFields::SampleLot`): what a hand painted there, over what its own district gives -- a lot
in no district, a plaza or a park or a landmark's, takes the district of the lot nearest as a street does -- else the
default; neither a road's class nor what stands there, which are the streets'. The values are kept on the lot
(`FDreamCityLot::Fields`), with the asset, so the same lot grows the same building in the bake, the Expand Building node and
a city grown at run time; a district's field changed, or paint laid, grows again only the lots whose value it changes
(`DreamCity.Grammar.Fields.ADistrictsFieldChangedGrowsOnlyItsLotsAgain`).

#### The district's character

How kept, how well off, how old and how busy a place is are fields like any other, which a city declares if it wants them.
The library's grammars and profiles read these four by these names, each an amount:

```text
field Upkeep   = amount(Default = 1);    // how well it is kept: 0 let go, 1 kept
field Wealth   = amount(Default = 0.5);  // how well off: 0 poor, 1 rich
field Age      = amount(Default = 0.5);  // how old what stands is: 0 new, 1 old
field Commerce = amount(Default = 0);    // how much trade: 0 none, 1 the busiest
```

A district gives each its value -- `district Docks { ...; Upkeep = 0.2; Wealth = 0.3; Age = 0.8; }` -- a hand paints them
over it, and a zone that names a district gives the district's. The city itself reads one of them: a piece whose rule says
no `Grime` is as grimy as its place is let go, `1 - Upkeep` -- its lot's, or along a road where it is laid (`Grammar.md`,
Terminals) -- so a city that declares `Upkeep` has its let-go districts drawn dirtier at the foot of their walls and on their
ledges, and one that does not is drawn as it was.


### Ways out

A building's grammar says where its ways out are: a door with `point("door")`, a garage's door with `point("drive")`
(`Grammar.md`, Points). Once the buildings have grown, and before the streets are dressed, each is met to the street it
faces (`DreamCity::Connections::Connect`): of the roads on the ground -- for a garage, not a way on foot nor a freeway --
the nearest, its carriageway's edge for a garage and its street line for a door, within 30 m (20 m for a door), no more
than 60 degrees off the way the point faces, reached in a straight line that crosses no other lot, no other road and no
junction's face -- a door by a roundabout's junction never meets the island's kerb past it -- and for a garage not within
3 m of either end of its road's own stretch, by the junction; the nearest first, then the road of
the higher `Priority`. A road's own street line ends where its junction is cut; round the corner, behind the sidewalk the
corner carries on to the next road, runs the junction's (`FDreamCityJunction::StreetLines`), and a door meets that as it
meets a road's: one a few metres from a block's corner, facing the corner's sidewalk, meets the street there, as the nearer
of the corner's two roads -- its `Road` that road, `bRight` its side, `Along` its end there -- and comes to the kerb round the
corner (`DreamCity.Streets.Connections.ADoorBesideACornerMeetsTheCornersStreetLine`). A garage meets no corner. The city never guesses a way out from a mesh: where the grammar marks none, there is none -- and a
building made by hand marks its own with Dream City Doors ([Plots](#plots)).

The library's buildings mark theirs. A medieval house has a doorway in its ground floor onto the street and one in the
middle of its back onto the yard behind -- none against the town wall; a machiya a door under its noren onto the street, a
sliding door in the middle of its back onto the garden behind, and, one wide street front in three that is neither a corner
house's nor faces open ground, a garage behind a lattice door at its end; a tower the doors to its lobby in the middle of the
ground floor of each front, and no garage, its kit having no garage door. A station's hall marks none: people reach
its platforms by its stairs (`Transit.md`).

The bake paves each from the building to the street line, 3 m wide for a garage and 1.5 m for a door, rising or falling
from the building's foot to the sidewalk; across the sidewalk a driveway drops the kerb to the carriageway, the sidewalk
lowered from its street line to a kerb 1 cm over the road the driveway's width, rising again over a 50 cm flare each side,
the kerb's face left out there and following the flares down. So does each crossing where it meets a sidewalk, at a
junction's mouth or between junctions: the kerb dropped across the crossing's width by a short ramp up into the sidewalk,
1.2 m deep or 40% of the way to its street line where it is narrow -- the rest, where people walk along it, at its height
-- a 50 cm flare each side, kept a flare
off where the sidewalk ends at a junction, so that it meets the junction's corner at its height; one drop where a driveway
already lowers it there, and none in a city with no kerb (`DreamCity.Streets.Crossings.ACrossingDropsTheKerbOfEachSidewalkItMeets`).
What a street profile stands on the sidewalk across a
driveway is left out, as on a stop's stretch of it, as the city settles its dressing ([Settling](#settling)); and each way stamps the field `Opening` with 1 over it (a driveway's from
the street line to past the kerb, a path's up to just past the street line, a little wider than each), so a profile that
reads `field.Opening.max` -- in a city that declares `field Opening = amount();` -- ends its rail or hedge clear of it
([Fields](#fields)). A garage's door that meets no street is kept, unconnected, with why, and said (`DCT5801`); a door
that meets none is not said, since most face a yard. The asset keeps every connection (`UDreamCityData::Connections`,
`FDreamCityConnection`): the road it meets and on which side, how far along it, where it leaves the building, crosses the
street line and ends -- where a game's car comes out of a garage and its people out of a door. Cars do not drive into the
garages yet, and a door's path is not a way of the walk graph.

Once they are met, the doors along each street are counted (`DreamCity::Doors::Count`, `DreamCityDoors.h`): each side of each
road on the ground -- every sub-edge's two, whether or not a door meets it -- keeps how many doors meet it, by what each
opens into, and how many garages' driveways, with how long its street line runs (`FDreamCityLayout::StreetDoors`,
`FDreamCityStreetDoors`, sorted by road and side). What a door opens into (`FDreamCityConnection::Door`) is what its point
says first -- tagged `shop`, a shop's, tagged `home`, a home's -- else what its lot is for: a lot whose `Use` is `Shop` opens
into shops, `Home` into homes, any other into neither. A door that meets no street is counted nowhere, and one moved changes
the side it meets and the side it met alone (`DreamCity.Streets.Doors.ADoorTakenAwayChangesOnlyTheSideItMet`). A street's
profile reads them to 100 m of its street line, on the side its scope is on (`Grammar.md`, Street profiles:
`road.doors`, `road.shop_doors`, `road.home_doors`, `road.drives`); the asset keeps them for the crowd and a game
(`UDreamCityData::StreetDoors`, `Runtime.md`). A building's grammar reads none of them: its own doors are what they count.

### Yards

A district that says `Yard = Gardens;` has the ground round its buildings laid out and dressed with the yard grammar
`Gardens` (`Grammar.md`, Yard grammars), once the buildings have grown and their ways out are met to the streets
([Ways out](#ways-out)), before the streets are dressed (`DreamCity::Yards::Lay`, `DreamCityYards.h`). A district that says
none lays nothing out, and is built as it was. Which yard grammar a lot's ground is dressed with is zoning's, as its grammar
is (`FDreamCityLot::Yard`): a zone's `Yard` over the lot's centre, else its district's; a landmark's own `Yard`
([Landmarks](#landmarks)). A zone's says none where its district says one, and one where its district says none
([Zones](#zones)).

Each of its lots is three kinds of ground that meet edge to edge, with nothing over and nothing left out:

- its building's: the bottom of every mass it is built of that stands upright on the lot's ground, within a centimetre of
  its base (`FDreamCityGrammarOutput::Footprints`) -- not what stands out of a wall, a cornice, an awning, nor a mass that
  starts in the air -- on the lot;
- its ways out's: each door's and garage's way, from the building to the street line it meets, as the bake paves it, or,
  for one that meets no street -- a door at the back -- a landing before it as wide as the way and 1.5 m deep (5 m before a
  garage), on its yard or its block's open land (below);
- its yards: the rest, cut round the building. The box of the building's ground, in the lot's frame -- X along its front
  street, Y in from it -- cuts the lot into nine cells: the one before the building, the one behind, one beside it each side,
  four corners and the building's own. Before the building is its **front** yard, behind it its **back** yard, beside it its
  **side** yards, the gaps between it and the lots beside; beside or behind it on another street -- a corner lot's second
  street, a lot through from one street to the next -- is a front yard too. A corner cell is a **corner** of its own where
  both cells beside it are front yards, at the corner of a lot two streets meet at; else it is part of the cell beside it that
  is a front, else a back, else a side yard. What lies within the building's box -- the crook of an L, the land between a
  curved front and its chord -- is part of the yard it opens onto most, and what the building closes round is a
  **courtyard** of the lot's. The ways are taken out of the yards: a door's path parts its front yard in two.

A yard no wider than 10 cm -- the largest circle in it -- is no yard: it is left to the building. A lot reserved whole, a
field, a town wall's stretch, gate or tower, a lot claimed for a building made by hand or let go of, and a piece of a
building a way passes through or that stands over a street have no yards; a lot whose grammar builds nothing on it is all **spare** land, one yard,
and one built on without a mass on its ground is its grammar's, all of it.

The land of a block no lot holds (`FDreamCityLayout::OpenLand`) -- what `Inner = Courtyard` leaves, a scrap no lot took --
is laid out too, where the block says a `Yard` -- a zone's over its centroid, else its district's (`FDreamCityOpenLand::Yard`)
-- less the landings on it: a **courtyard** where it
faces no street, shut in by the lots round it, **spare** land where it does, and a **gap** where it is a gap between lots
too small or too narrow for either (`EDreamCityOpenLandWhy::Gap`; Layout.md, Lots), the buildings either side building
their blind walls along it -- a piece of it most of which lies on one. A yard grammar dresses a gap from `GapYard`, and one
with no `GapYard` leaves it bare; the library's lays gravel in it, and in one 80 cm across and 4 m long an air conditioner
every few metres along one wall (`DreamCity.Library.Medieval.AGapBetweenLotsIsDressedAsAGap`).

Every yard, way and piece of open land knows what lies across each of its edges, its edge parted where that changes, as a
lot's edges do (`FDreamCityYard::Edges`): its category, what is across (`Neighbor`) and tags (`DreamCity::YardEdgeTags`).

| Across | Category | Tags | Neighbor |
| --- | --- | --- | --- |
| a street | `Front` | the lot's edge's: `open` and `plaza`, `park` or `water` across from open public ground | its parent edge |
| open public ground | `Front` | `open` and its kind | none |
| its own building -- or, for open land, the building of a lot round it | `Back` | `building` | the lot |
| a lot beside it: its building, a yard of it, a way of it | `Side` | `lot` and `building`, `yard`, `path` or `drive` | the lot |
| another yard of the same lot | `Side` | `seam` | that yard |
| a way of the same lot | `Side` | `path`, or `drive` | the way |
| the block's courtyard, spare land or gap | `Side` | `courtyard`, `spare` or `gap` | it |
| the city's edge, a town wall | `Side` | `boundary`, `wall` | none |

On a line two lots share, one side builds what stands on it -- a fence, a hedge -- and its edge says `own`: the side whose
neighbour's building stands on the line, or whose neighbour lays out no yards; where both have yards there, the lot of the
smaller identity, as a shared wall's owner is; a lot's yard against a block's open land. A yard grammar that stands a fence
on its lot's line where it does not own it -- `Line when edge.lot && !edge.own -> nil` -- stands one fence, not two.

Each starts at its outer edge, its scope's X along it (`Grammar.md`): the longest run of it along a street or open public
ground; else along its lot's line; a courtyard and a gap at its longest edge; a way at its building, X across the way and Y out from
the door. Its identity is its lot's and its place there, not its shape: `H(Lot, lot, "yard", cell, k)` for a lot's yard, by
the cell it lies in -- 0 before the building, counted round counter-clockwise, 8 the building's own -- and its order there;
`H(Lot, lot, "yard", "whole")` for a lot built on nowhere; `H(Lot, point, "way")` for a way, by the point its building's
grammar marked; `H(Lot, block, "open land", k)` for a block's land, k by its centroid quantised to a metre, position-anchored.
Its seed is `SeedFor(seed root, identity)`. So a door moved moves its way and the yards beside it, and nothing else; a street
nudged by a tenth of a millimetre leaves the yards of the lots it leaves with their identities
(`DreamCity.Yards.Perturbation.YardsKeepTheirIdentitiesNudgedEightWays`).

The layout keeps them (`FDreamCityLayout::Yards`), and the asset (`UDreamCityData::Yards`, data version 36): where each yard
is, of which lot and what kind, for a game, the places people go to and whatever else is laid on them.

Each is then dressed with the yard grammar it was laid out for (`FDreamCityYard::Grammar`) -- a lot's yards and ways with
its lot's, a block's land with its block's -- as ground of its own (`DreamCity::Yards::Dress`, by `DreamCity::DressGround`), once the
open ground is: a lot of its own, its identity, seed, polygon, edges and base the yard's, its `lot.*` its lot's values -- a
block's land has only its area -- and its `yard.*` its own, starting as the symbol of its kind; a kind the grammar has no
symbol for is left bare. What it places stands on the ground of its lot's yards -- all of them, so that a bed by a door's way
stands on the yard beside it -- never on the building, a way out or another lot, and a block's land's on itself: a polygon by
its middle, a piece by where its mesh stands, a place where it is; the rest is left out. A block's land follows the ground
where the city stands on ground of its own; a lot's yards stand level at its base. Each is a piece of the city's dressing
(`FDreamCityBuiltCity::Streets`, its `Source` `Yard`), of its lot -- a block's land of its own -- so what it places is settled
with the rest of the dressing, baked with the streets' pieces under its lot (`UDreamCityData::StreetPieces`) and drawn as
baked by a city grown at run time and in the PCG graphs' street pieces (`Runtime.md`); the places it marks -- a bench's
`seat` -- are its lot's. What a yard grammar says of a yard is said once per place in it, as a lot's grammar is
(`DreamCity.Yards.Dress.WhatAYardPlacesStandsOnItsLotsYardsAndNowhereElse`).

The library's yards (`@dreamcity/grammars/Yards.dcg`, over `@dreamcity/kits/Yard`) pave a front yard and hedge it along the
street, stand a bed either side of a door's way and a letter box by the street, a fence along each lot's line the lot owns, an
air conditioner on the wall and a bin in a gap a metre and a fifth wide or more -- nothing in one under 80 cm -- a drying rack
and a bicycle shed in a back yard with the room, a tree at a corner lot's corner, rows of trees and benches either side of a
play frame in a block's courtyard, and grass on spare land; the library's medieval town dresses its old town's yards and
courtyards with them, and the island the yards and gardens of its homes.

### Seams

Where surfaces drawn apart fail to meet, `DreamCity::FindSeams` (`DreamCitySeams.h`) finds them, looking from above on a
grid inside a ring: a hole, a place nothing is drawn under, and a step, two neighbouring places whose highest floors part
by more than a kerb all at once -- not over a slope -- with no face standing across it from the higher floor's edge, at
least half a metre down or the whole drop. Faces standing one over another there -- a sloping wall drawn as triangles, a
parapet over the wall under it -- stand across it together, each taken as high as it stands where the step crosses it. The
city actor's **Find Seams** (`ADreamCityActor::FindSeams`) lists them in the Dream City message log, gathered by the 20 m
squares they lie in, the squares with the most first, each with how many holes and steps it has, its deepest drop and the
kinds of floor its first step parts, and a **Look** that moves the editor's views there (`DreamCity::GatherSeams`); the
host's plan tool prints them with `-Seams`. The tests of raised merges, tunnels, hillside junctions, terraces and
outskirts ask their cities to have none.

### Underground streets

`underground Mall { Under = Avenue; Class = Concourse; Stairs = Stair; Depth = 7m; Entrances = 80m; }` lays a way for people
on foot under a street the network draws on the ground, and stairs down to it from its sidewalks (`DreamCity::MakeUnderground`,
`DreamCityUnderground.h`). `Class` and `Stairs` name the classes they are drawn as, each `Foot = true`; `Depth`, from 6.5 m --
deep enough to be roofed over -- to 30 m (7 m), is how far the way's floor lies under the street's middle; `Entrances`, 30 m
or more (80 m), how far apart the stairs stand along it; `Along`, `a .. b`, the stretch of the street it keeps to, from `a`
to `b` along it from its first point (all of it unless it says). The way runs under the street's middle along as much of
that as lies inside the boundary, 15 m short of either end. Every `Entrances` along it, starting half that in, a stair, each on the other
side from the last kept, right first as the street runs: from a landing level with the sidewalk, half a metre behind the
street line -- so people step onto it from the sidewalk -- back to the stair's line, its width behind the street line, along it
the landing's width, then down along the street, two of run to one of depth, and on under the sidewalk and the street to
the way's middle. A stair that would leave the boundary or come within 3 m of another street drawn on the ground is left out.
Each is a road of its class, named `Mall/way` and `Mall/stair/k`, on a level of its own below every other the city draws on,
so it meets nothing but its own: the city builds it as it builds any sunken road -- the stairs open to the sky between walls
where they are shallow, in steps, the rest roofed over as a tunnel with its lamps ([Roads.md](Roads.md#a-sunken-roads-structure----opencuts-baketunnels)) --
and lots keep off where it is open. A profile on its class dresses the way as any road's.

### Walkways

`walkway Upper { Over = Avenue; Class = Deck; Stairs = DeckStair; Height = 6m; Entrances = 80m; Crossings = 120m; }` lays a
second street for people on foot a floor up over a street the network draws on the ground with sidewalks: a walkway along
each side, stairs down from them onto the sidewalks, and bridges across between them (`DreamCity::MakeWalkways`,
`DreamCityWalkways.h`). `Class` and `Stairs` name the classes they are drawn as, each `Foot = true`, a walkway as wide as
`Class`, a stair as `Stairs`; the two side by side, and 25 cm by the kerb, must fit on the sidewalk. `Height`, 3 m to 20 m
(6 m), is how high the walkways' floors stand over the sidewalk; `Entrances`, 30 m or more (80 m), how far apart the stairs
stand along each side; `Crossings` (120 m) how far apart the bridges across, `0m` for none; `Along`, `a .. b`, the stretch
of the street they keep to, from `a` to `b` along it from its first point (all of it unless it says). Each walkway runs
against its street line, its middle half its width in, along as much of that as lies inside the boundary, 15 m short of
either end. Every `Entrances` along each side, starting half that in on the right and a whole one on the left, a stair: across
from the walkway's middle to the stair's, 25 cm and half its width from the kerb, along the street a landing its width,
then down along it, two of run to one of height, onto the sidewalk. A stair that would leave the boundary or come within
3 m of another street drawn on the ground is left out. Every `Crossings` along the street, starting half that in, a bridge
straight across from one walkway's middle to the other's, moved on past any stair it would cross. Each is a road of its
class, named `Upper/right`, `Upper/left`, `Upper/right/stair/k` and `Upper/crossing/k`, on a level of its own above every
other the city draws on, so it meets nothing but its own: the city builds it as any raised road, its deck, parapets and
piers -- on the sidewalk -- and its stairs in steps ([Roads.md](Roads.md#a-raised-roads-structure----placepiers-bakeviaducts)),
and people walk up from the sidewalks to it. The buildings along stand against it: lots keep no ground clear beside its
classes, unless a class says its own `Clearance`.

A lot a raised way for people on foot runs along -- out in front of one of its fronts, within 10 m of the front's middle,
passing in front of it within 20 degrees of its way -- is told how high the nearest such way runs there over its base,
`lot.walkway`, the highest of its fronts' (`DreamCity::MarkWalkways`), for its grammar to face it with a shop or a door.
Where such a way's floor lies just out of a front of a lot told so, as high, the building opens onto it there
(`DreamCity::WalkwayFronts`): the way's parapet on that side stands aside, and the strip the lot stands back from its front
across -- its street setback -- is floored at the way's height, paved as the way is, a slab under it and a parapet across an
end the next lot's strip does not carry on from; under it, along the street, the strip is a covered walk.

### Ways through buildings

A raised road of a class that says `Through = true` -- `class Skyway { Width = 12m; Sidewalk = 0m; Clearance = 1m; Through
= true; }` -- or a raised rail line of a class that says so ([Transit.md](Transit.md)) passes through the buildings of the
blocks it crosses, instead of the lots keeping off the ground under it (`DreamCityThrough.h`). Its deck, sidewalks and
platforms and its clearance either side are cut out of every lot they lie in once the block is cut, and the lot stands in
pieces of one building: beside the way, built as the building is, and under it, the piece of the building that stands
under the way and over it. A piece beside it smaller than the district's `MinArea` or thinner than its `MinWidth` joins
the piece under it that it touches. The lot's largest piece beside the way keeps its identity -- the largest under it,
where none is beside -- and the rest are pieces of its building, H(Lot, building, "piece", k), numbered from the frame's
corner by their middles to the metre, those beside first. Every piece draws from the building's seed and takes its
grammar, use, height and setbacks; no piece, nor the building's own lot, covers less than its whole lot. The walls between
the pieces of one building are shared walls, whatever the district says ([Grammar.md](Grammar.md), Shared walls).

A piece under the way (`lot.through`) stands up to half a metre under the underside of the way's deck where it is lowest
over it, with nothing on its roof nor rising over it, and is left out where that is less than 2.5 m. Over the way, from
5.5 m over it where it is highest up to the building's top, if that is 2.5 m or more, stands another piece, H(Lot, piece
under, "over"): its floor's height over the piece under it is `lot.over`, it is for nothing, and it builds none of the
walls it shares, so the pieces beside the way build theirs whole -- what the way passes through is walled with their
faces, windows and all. Its underside is the roof over the way, drawn as a `Tunnel` surface, a lamp under it every 8 m in rows along its longest edge (`Lamp`, lit at night). `FDreamCityLot::Building`
names the lot whose identity the building keeps; on ground of its own, the pieces under and over a way stay where the way
leaves them room.

A street passes under a building too, where a district says its buildings are joined over their streets: `Spans =
spans(Chance = 10%, Floors = 2..4, FloorHeight = 3.5m, Width = 12m, Spacing = 80m);`, each value optional (those are
the defaults), or `none`; a patch takes its district's unless it says (`DreamCity::PlaceSpans`). The pairs are the
skybridges' -- two lots across a street on the ground that cars use from each other, overlapping along it by `Width`
and a metre either side ([below](#skybridges)) -- neither of them a piece of a building a way passes through. Each pair
draws from its own stream, H(Lot, "span", the two lots' identities), whether it is joined, at its `Chance`, and from
which floor, from `Floors` over the higher lot's base, with the rules of the lot whose identity is the lesser; that floor
is raised while it would stand less than 5.5 m over the street, and the pair is left out where it passes the highest of
`Floors` or less than two floors are left under the lower building's top; along each street, one nearer than its
`Spacing` to one kept before it is left out. What joins them is a piece of the lesser lot's building, `Width` along the
street and straight across it at the middle of the overlap, from one building's street line to the other's and on into
each by its `lot.street_setback` and half a metre, from its floor to the lower building's top: it builds none of the
walls it shares with the two, its sides face along the street, `lot.over` is its floor's height over the lesser lot's
base, and its underside is the roof the street passes under. The lots it joins are bridged no more.

### Megastructures

`megastructure Hive { Footprint = rect(Size = (120m, 126m), Center = (0m, 0m)); Podium = 18m; Arch = 8m; Grammar = Shops;
Towers = towers(Count = 3, Size = 24m..32m, Height = 60m..110m, Grammar = Office); Stairs = Stair; Entrances = 50m; }`
is one building across several blocks and the streets between them, made of what the city already builds
(`DreamCityMegastructures.h`):

- Its roof is a deck of its name over the whole footprint, `Podium` (6 m to 80 m) over the ground -- walked, its parapet
  along its edge, its columns down through the podium and onto the sidewalks of the streets under it.
- Its podium is a landmark, `Name/podium`, of its `Grammar` and `Use`, standing under that deck -- not on it -- up to the
  underside of its slab, with nothing on its roof (`lot.through`), and arching `Arch` (8 m) over the streets on the ground
  under it, drawn or laid by a fill -- it keeps no ground from one ([Landmarks](#landmarks)): they run through it, its shopfronts along them, its roof over them lit. `Podium`
  stands 3.3 m over `Arch` at least.
- Its towers, `Name/tower/k`, `Count` of them (2 unless it says), are landmarks standing on the deck: squares as wide as
  each draws from `Size` (24 m to 32 m), turned to the footprint's longest edge, each in turn drawn over it, H(seed,
  city seed, "megastructure/Name"), until it lies 8 m in from the footprint's edge and half its width from every tower
  before it -- left out after 200 draws, which is said. Each draws its height from `Height` as a landmark does, and grows
  its tower's `Grammar` or the podium's.
- Its stairs, `Name/stair/k`, ways on foot of the `Stairs` class on a level of their own above every other, laid once
  every street is -- those the `.dct` draws and those its districts' fills lay alike, a grid's round a megastructure built
  across its blocks: along each edge of the footprint that fronts a street -- one running along it on its outside, within
  20 degrees, the edge within 2 m of its street line -- whose sidewalk holds the stair and 25 cm, every `Entrances` (60 m)
  starting half that in, a stair beside the edge on the sidewalk, from the sidewalk up to the roof, two of run for each of
  height, and on 2 m onto the roof. One that would run off the edge or within 3 m of another street's line is left out.
  People step from the sidewalks onto them and from them onto the deck. One whose `Stairs` lays none is said (`DCT5306`),
  each edge long enough to climb beside with why it holds none: no street on its outside; how far the nearest one's line
  lies off the edge, at what angle, and how wide its sidewalk is against what the stair needs; or that each of its stairs
  would come within 3 m of another street.

So a megastructure is entered from the streets through it and along it, and from its roof, a floor up, where its towers
stand. Landmarks under and on one deck are not said to overlap.

### Skybridges

A district whose buildings are joined across their streets says so: `Skybridges = bridges(Chance = 20%, Floors = 2..6,
FloorHeight = 3.5m, Width = 4m, Spacing = 60m, Profile = BridgeWalk);`, each value optional (those are the defaults, and
no `Profile`), or `none`; a patch takes its district's unless it says. `Profile` names a street profile the bridge's floor is
dressed with, as a road is ([Grammar.md](Grammar.md#street-profiles)). The city finds the pairs (`DreamCity::PlaceSkybridges`, `DreamCitySkybridges.h`): two lots
fronting one street on the ground that cars use, from either side, their fronts facing each other across it, 4 m to 60 m
apart, and overlapping along it by the bridge's width and a metre either side, both in districts that bridge their lots.
Each pair draws from its own stream whether it is bridged, at its `Chance`, and at which floor, from `Floors` -- counted
up from the ground floor, 0, `FloorHeight` each, over the higher lot's base -- with the rules of the lot whose identity is
the lesser; its floor is lowered while either building would not rise a metre over its roof, and the pair is left out
where no floor is left or the bridge would stand less than 5 m over the street. Along each street, a bridge nearer than
its `Spacing` to one kept before it is left out. A bridge runs straight across the street at the middle of the overlap,
from one lot's street line to the other's and on into each by its `lot.street_setback` and half a metre, to meet its
building; its identity is H(Lot, "skybridge", the two lots' identities). Each lot it reaches is told: `lot.bridges` how
many, and `lot.bridge_floor` the lowest one's floor over its base, for its grammar to open a door there.

The bake draws a bridge 4 m wide inside its glass (`Width`) as a walk 3.2 m high: its floor paved as a plaza, a slab 60 cm
deep under it and a roof 30 cm deep over it as a viaduct's, and glass along both sides, seen from the street and from
the walk, a surface of the kind `Glazing` (`MI_Glazing`, the offices' pale glass, every bridge lit inside at night).
A bridge may also be drawn by hand, between any two buildings -- across a street, a courtyard or a gap:
`skybridge Link { From = (40m, -12m); To = (40m, 18m); Floor = 3; }` joins the building whose lot holds `From` to the one
whose lot holds `To`, straight from the one to the other at `Floor` (counted from the ground floor of the higher of the
two, each `FloorHeight` high), from where the line between its ends leaves the first lot to where it reaches the second and
on into each by the setback of the edge it crosses and 50 cm (`DreamCity::PlaceDrawnSkybridges`); one the districts would
have put between the same two buildings gives way to it. One that cannot be built is left out with `DCT5305`.

People walk them: each is a way on foot of its own along the middle of its floor (a `Bridge` walkway,
`DreamCity::WalkSkybridges`), from a door into the building at one end to a door into the building at the other, both
made by the bake at its floor (`DreamCity::SkybridgeDoors`) -- so a grammar need not mark them.

### Kerb

How high the sidewalks stand above the carriageways: `Kerb = 15cm;`, which is what a city that does not say has, from 0
to 30 cm (DCT2006 past that). The blocks whose roads have sidewalks stand as high, their lots, land, alleys, plazas and parks
with them, and the bake draws a kerb's face where the carriageway meets them; what a street or corner profile lays on a
sidewalk stands on it (`Roads.md`, A road's surface; `Grammar.md`, Street profiles). `Kerb = 0cm;` lays the streets
flush.

### Outskirts

A city that is a world of its own, not set into a level that goes on round it, says how far out round its boundary to draw
its ground: `Outskirts = 300m;`. Its land is carried on past its edge that far -- the ground the city gives, fitted to its
streets, where it gives one, else flat -- and its rivers, lakes and sea too, as far as they reach; and a barrier a metre
high stands across each road where it meets the boundary, kerb to kerb with its sidewalks, so nothing drives off the edge
of the world. The ground is sampled out to the outskirts (`FDreamCityLayout::Outskirts`). Without it the city stops at its
boundary.

### Terraced parks

On ground of its own (`Ground = Height(...)`), a city that says `ParkTerraces = 1.5m;` (50 cm at the least) cuts each park
whose ground climbs that much or more across it into level terraces (`DreamCity::Parks::Terraces`, `DreamCityParks.h`):
where the ground passes each multiple of the step -- its contours, the ground sampled every 2 m and drawn straight between
-- each piece level halfway between the two, a piece of less than 8 m² given to the terrace beside it that it borders most,
and a piece round another cut open so none has a hole. Each terrace is drawn as a lot is on ground of its own, as the park
is, its walls standing where the land beyond it is higher or lower, a coping along their tops. Between each two terraces a
step apart, at the middle of the longest run of edge they share, a flight of steps 2.4 m wide goes down from the upper's edge
out across the lower, risers 16 cm at most and treads 32 cm deep; and where that run holds a straight stretch long enough,
a ramp 1.8 m wide runs down along it on the lower's side, from 1.5 m in from the run's end towards the flight, falling 1 in
8. Both are paved as plazas are, their sides as walls. A park that does not climb a step follows the ground as before. A
block reserved whole as a park, a plaza or a square is open ground on ground of its own too, not a lot's terrace.

### Settling

Once the streets, the corners, the gores, the bridges, the stops and the open ground are dressed, the dressing is settled
among itself, as the city's table says (`DreamCity::Settle`, `DreamCitySettle.h`): `Settle = EastAsia;` names a table the
imports hold (Grammar.md, Settle tables); a city that names none is settled by the built-in one. What stands together -- the
pieces and the points of one split's cell, a lamp's post with its light, or of one side of a door a shop holds the ground by
(Grammar.md, Occupying), its cafe's tables with their parasol -- is one piece of it, and every piece of the city is
placed in one order: the earliest stage first, of one stage the highest `Rank` (Grammar.md, Settling), of as high the one
that takes the most ground, of as much the least identity. Each stands where it was laid if nothing keeps that ground clear of it -- a zone of the table, or what is over the
street (Ceilings); a piece reaching no more than a centimetre into a zone's ground only touches it, and stands outside it,
however its edge lies along the zone's (`DreamCity::SettleTouch`, as a walk is judged: Grammar.md, Walks); an anchor stands in a zone that keeps anchors all the same, and is said -- if it stands clear of every piece placed before it as far as their classes keep apart, and if each of its
limits and its caps have room; otherwise it is moved along its row, 10 cm at a time, nearer before farther and ahead before behind,
as far as its `Slide` lets it -- along a street on the street, bent on again where it comes to, and on ground of its own no
farther than its ground -- to the first place it may stand; else, where a terminal of it says what it `Takes` (Grammar.md,
Settling), it stands where it was laid or along its row the nearer first in the place of one piece placed before it: where
that one alone stands too near it, is of a class it takes, stands on what that terminal laid, and with it gone nothing else
keeps it out, that one is left out, said, and no longer counts against its limits or caps
(`DreamCity.Library.Stops.AShelterSlidesClearOfTheLampsOnTheKerbOrTakesTheOneInItsWay`); else it is left out. The cells of one split, laid as the profile
wrote them, keep the rhythm it gave them: they are not kept apart from one another unless one of them moved. A decal keeps
nothing away and is kept from nothing; only a limit holds it. The order is the whole city's and the same whatever the threads,
and what a piece keeps or loses turns only on what was placed near it, so a change somewhere changes the dressing only as far
as what stands near it in turn (`DreamCity.Settle.MovingADoorChangesOnlyWhatIsNearIt`).

Before any piece is placed, the ground each occupant holds (`Grammar.md`, Occupying) is settled: what it held, less every walk
and every way out a `Door` or a `Drive` zone keeps clear, and less what was held before it -- the occupants in the order their
pieces are, the earliest stage first, the larger first, by identity -- so no two hold the same ground; what is left narrower
than a sliver, under a tenth of a square metre, is none. An occupant's pieces stand on its ground, moved along their rows
there as far as they may slide, else left out; they are not kept apart from one another, as one occupant arranges its own;
and a table's `Territory` zone keeps the ground clear of everyone else's (`DreamCity.Life.Occupy.APieceKeepsToItsGroundAndOthersKeepOff`,
`DreamCity.Life.Occupy.EachShopHoldsGroundBesideItsDoorAndNoTwoOverlap`). The report keeps each occupant's ground as it was
settled (`FDreamCitySettleReport::Territories`).

What the buildings laid is no dressing, and a building's grammar and the street's lay what they lay apart, the buildings'
first, neither seeing the other's: a carton by a shop's front sees no bike the street stands there. So once the dressing is
settled, each of the buildings' pieces to carry (`Kits.md`, carry) that stands in a piece of it as it stands now -- their
slots' boxes meeting in plan, farther than `DreamCity::SettleTouch`, and from bottom to top -- or within
`DreamCity::SettleDoorClear` (1.5 m) in plan of a door or an entry point any of the buildings marked, a storey up or down,
is left out of its building, with what its rule said for settling it: one building's rule no more sees every door another
marks, round a bend or next door, than the street's dressing. A piece's base is the face of its slot's box square to
whichever of its scope's axes stands up -- Z in a street's profile, Y on a building's face. The dressing keeps all of it,
and a decal, or a piece that takes no ground, keeps nothing out. What was left out so, of which lot, and the piece of
dressing or the door it stood in the way of, is the report's too (`FDreamCitySettleReport::Carried`), counted in its line
(`DreamCity.Settle.ABuildingsPieceToCarryStandingInTheStreetsDressingIsLeftOut`).

What was left out, and why -- the zone, what is over the street, the piece it stood too near, the limit, the cap, its
occupant's ground, the piece that took its place -- how
many were kept and moved, which anchors stand in a zone and in which, and how many a zone left out, is the build's (`FDreamCityBuiltCity::Settled`, `FDreamCitySettleReport`), said once in the
log and, for a city that names a table, at its `Settle` (`DCT9001`, info). A table no import holds, or a grammar or a profile
named as one, is said there too (`DCT2094`, a warning), and the dressing settled by the built-in table; as is a limit a
grammar or a profile counts against that the table does not declare, which then holds nothing.

The built-in table is the dressing as it always was: no classes and nothing kept apart; the streets' dressing -- not the
stops', not the open ground's -- kept clear of every driveway and of the stretch each stop takes, and everything but the open
ground's clear of what is over the street; each piece measured by its slot's box and each point where it is, whatever
footprint its terminal gave. A piece tagged `decal` is a decal under it too (`DreamCity.Settle.ACityWithoutATableIsAsItWas`).

### Streets and names

A name belongs to a street -- the roads one name runs along, a road drawn by hand or a fill's line across its blocks (Layout.md,
Named streets) -- and the city names its streets once their layout is built (`DreamCity::StreetNames::Name`,
`DreamCityStreetNames.h`; `FDreamCityNamedStreet::Name`, where its name comes from `NameSource`, the table, stem and sequence
number it was named from beside it). A city that names no table names none but those it writes, as it always did
(`DreamCity.NamedStreets.Names.ACityOfNoTableNamesOnlyTheStreetsItTitles`). One that does, `Names = Harbour;`, a names
table its imports hold (Grammar.md, Names tables), names each street of a class the table gives a format for, the same each
time it is built; naming changes nothing of the layout but the names, and none of them is part of an identity
(`DreamCity.NamedStreets.Names.ACityNamesEveryStreetFromItsTableTheSameEachTime`). A district may name its own, `Names =
Market;` among its properties, and a preset too: a street is named from the table of the district it fronts most along -- its
lots' front edges on it, summed by district -- else the city's, else its preset's
(`DreamCity.NamedStreets.Names.ADistrictsTableStandsOverTheCitysAndTheCitysOverItsPresets`).

What the city writes comes first: its `streets` block's names, then the `Title` of a road drawn by hand. No street the table
names takes a name either gave (`DreamCity.NamedStreets.Names.WhatTheCityWritesComesFirst`). The rest are named in the order
of their identities, each with its class's format: the stems of the table tried in an order its own identity draws, H(the
street, "name", k), the first making a name no street before it has. Past every stem, a street takes the first again with a
sequence number -- where its format has `{seq}`, there, else after the name, after a space where it ends in letters of a script
that writes them -- and the city says how many streets of a table were told apart so (`DCT4003`, info). A format that names
the street a street branches off, `{parent}`, or its number along it, `{n}`, is filled once the streets it can branch off
are: the longest named street that one of its ends -- its start, then its end -- meets within a metre, and the number a door
there would have along it, as that street numbers its doors (Addresses, below): `Lane = "{parent} Lane {n}";` names the lanes
either side of Ash Road 105 m along it Ash Road Lane 21 and 22
(`DreamCity.NamedStreets.Names.ALaneIsNamedByTheStreetItBranchesOffAndItsNumberAlongIt`). A street that branches off no
named street, of such a format, has no name.

So a street takes a name only from the streets after it: a street laid, or one gone, leaves every street before it in the
order of their identities named as it was, and those after it named as they were unless one of them wanted the name it takes
or gave up (`DreamCity.NamedStreets.Names.AStreetTakesANameOnlyFromTheStreetsAfterIt`). A city that would keep its names
whatever is laid freezes them: `-run=DreamCityNames -City=@game/cities/Harbour` lists its streets, each with its class, name
and where the name comes from, and with `-Freeze` writes the stem each street named from a table was named by into the city's
`streets` block -- the only thing it writes, made at the city's end where it has none:

```text
streets {
    street "DC:street:0123456789abcdef" { Name = "Harbour Road"; }
    street "DC:street:fedcba9876543210" { Stem = "Yingqiao"; }
}
```

A street given a `Name` is called so, whatever its table; one given a `Stem` is named from its table with that stem, before
every street the block keeps none for, so a street laid later never takes its name
(`DreamCity.NamedStreets.Names.FrozenStreetsKeepTheirNamesWhateverIsLaidBeforeThem`). A street the block already names,
and one named with no stem, freezing leaves as it is; freezing a frozen city writes nothing.

A `Names` that names no table the imports hold, or a grammar, a profile or a table of another kind, is an error at it
(`DCT4000`); a format of the table for a class the city does not declare is said at the city's `Names` and never drawn
(`DCT4005`, a warning). In the `streets` block a street the city has not is said and kept, naming nothing (`DCT4001`, a
warning); a street written twice is an error (`DCT4002`), as is one given both a name and a stem, or neither, and one given a
stem its table does not have or a class whose format takes none (`DCT4004`), which is then named from its table as if it
were given nothing (`DreamCity.NamedStreets.Names.WhatIsWrongOfTheStreetsBlockIsSaid`). The asset keeps its streets with
their names (`UDreamCityData::Streets`, below).

A named street's name is on its plates: each of its parent edges with no title of its own is titled with it once the streets
are named (`DreamCity::StreetNames::TitleParents`), so its name plates, its ways out and `road.titled` say it as they say a
`Title` drawn by hand (Grammar.md, Name plates and Direction signs) -- in the city's own words, as every plate is written,
whatever language the game is played in. An edge titled by hand keeps its title; a street of a class its table skips, or one
of a city that names no table, has no name and so no plate it would not have had
(`DreamCity.NamedStreets.Names.AStreetsNameIsOnItsPlatesAsATitleDrawnByHandIs`).

A bus or tram stop the city gives no title is called by its streets as the names table of the street it stands on says
(`Stops`, Grammar.md, Names tables; `DreamCity::StreetNames::NameStops`): `Cross` by the named street that meets its own at
the junction of its street nearest it, within 150 m -- of two meeting there, the one of the smaller identity -- and `Along`
by its street alone where none does, or where the table has no `Cross`. That is the title its line's timetables write; a
stop the city titles keeps its title, and one on a street with no name, or whose table says nothing of stops, keeps its name,
as it always did (`DreamCity.NamedStreets.Names.AStopTheCityGivesNoTitleIsCalledByItsStreetsAsTheTableSays`). A rail
station the city gives no title (`station Name { ..., Title }`, Transit.md) is called as `Station` says, by the table of the
district it stands in -- the district of the lot under it, else of the lot whose middle is nearest -- else the city's: by the
district's `Title`, else by the named street nearest it (`FDreamCityStation::Title`;
`DreamCity.NamedStreets.Names.ARailStationTheCityGivesNoTitleIsCalledByItsDistrictElseItsStreet`).

### Addresses

Every door of a city has an address, a street and a number, given once its doors meet their streets
(`DreamCity::Addresses::Number`, `DreamCityAddresses.h`; `FDreamCityLayout::Addresses`). A street is numbered as the names
table of the district it fronts most along says in its `Numbers` (Grammar.md, Names tables), else the city's, else 10 m a
pair of numbers with the odd on its left (`FDreamCityNamedStreet::Numbering`). It is numbered from where it starts, its end
nearer the city's origin; a city numbering its streets from elsewhere -- its station, say -- says so among its own
properties, `AddressFrom = (120m, -40m);`, and each street starts at its end nearer that point instead, which changes no
identity and no lot (`DreamCity.Addresses.From.ACityNumbersItsStreetsFromWhereItSays`). Anything but a point of two
lengths, or an `AddressFrom` in a district, is an error (`DCT4007`, `DreamCity.Addresses.From.AnythingButAPointOfTheCitysIsSaid`).

A door s along its street on the odd side is numbered 2 × floor(s / Step) + 1, on the even side + 2, so a lot laid or taken
away leaves the other numbers as they were, with numbers between lots wider than a step that no door has
(`DreamCity.Addresses.Numbers.ADoorIsNumberedByHowFarAlongItsStreetItIsOddOnOneSideEvenOnTheOther`,
`DreamCity.Addresses.Numbers.ADoorTakenAwayLeavesTheOthersTheirNumbers`). Along each side, from where it starts, each lot's
first door there -- its main door, where that is on it -- takes its number. Where a door before it has it, it takes the next
on its side, where no door stands in that step itself; else it shares the last number given on its side: 12, then 12-1 and
12-2. So the numbers never go back along a side, and a door laid or taken away moves no number but in its step and the one
before (`DreamCity.Addresses.Numbers.ADoorInAStepADoorBeforeItHasTakesTheNextNumberNoDoorStandsAtElseSharesTheLast`). Four
doors or more on one side sharing a number are said once for the street, a step too wide for its doors (`DCT4006`, a warning;
`DreamCity.Addresses.Numbers.FourDoorsSharingANumberAreSaid`).

A lot's doors are its doors for people -- a garage's way out is none -- in the order `DreamCity::DoorsOf` lists them: those
meeting a street first, by the identity of the parent edge of the road each meets and along it the way it is drawn, then those
meeting none, from the west; by where they are, not by their points' identities, so a grammar whose rules are put in another
order lists them as before (`DreamCity.Addresses.Doors.ALotsDoorsAreOrderedByTheStreetTheyMeetAndWhereAlongIt`). What its
shops' doors are listed in too. Its main door is the first opening into a shop, else into a home, else the first
(`DreamCity.Addresses.Doors.ALotsMainDoorIsItsFirstShopsElseItsFirstHomesElseItsFirst`). Its other doors on a street take their
own numbers where no door has them or stands at them, else its first's there, shared; on another street -- a corner lot's --
that street's (`DreamCity.Addresses.Numbers.ACornerLotsDoorsAreNumberedOnEachStreetTheyMeet`). A lot with no door meeting a
street is numbered where its front is, an inner lot along the pole it reaches its street by, and one reaching no street shares
the number of the nearest lot that has one
(`DreamCity.Addresses.Numbers.ALotWithNoDoorIsNumberedByItsFrontAndOneReachingNoStreetSharesItsNearest`). A door meeting no
street has no address of its own. A lot's address (`FDreamCityLot::Address`) is its main door's, else its first door's that has
one, else its own. An address's identity is H(Address, its lot, its door's place among the lot's doors, -1 for the lot's own);
an address is a value, part of no identity, and numbering changes nothing of the layout.

The asset keeps its streets, named and numbered (`UDreamCityData::Streets`), and its addresses (`Addresses`), sorted by street,
then number, then sub; a city made before data version 49 keeps none, and says it lacks them
(`DreamCity.Addresses.Data.TheBakeKeepsTheStreetsAndAddressesAndTheyReadBackAsWritten`,
`DreamCity.Addresses.Data.ACityMadeBeforeHasNoneAndSaysItLacksThem`). C++ asks a baked city after them with `DreamCity::Address`:
a lot's street and address (`StreetOf`, `AddressOf`), a street by its name (`FindStreet`), an address by its street, number and
sub (`FindAddress`), the door it is (`DoorOf`, a connection, whose point finds the door's piece), the addresses along a street
between two numbers (`AddressesAlong`), and a street's name and an address written as its street's `Numbers` write them
(`StreetName`, `FormatAddress`): `Format = "{n} {street}";` writes 12 Main Road, `Sub = "{n}-{sub}";` 12-1 Main Road
(`DreamCity.Addresses.Query.EachAddressIsFoundByItsLotItsStreetAndItsNumber`). The names are the city's own words. A
building's grammar may put a plate by a door, which says the door's number as its street's `Numbers` write a plate
(Grammar.md, [Door plates](Grammar.md#door-plates); [The atlas of plates](#the-atlas-of-plates)).

### Shops and brands

A lot on a street has shops on its ground floor where it is for `Shop`, or its district -- or patch, which takes its
district's unless it says -- says what its shops sell: `Shops = { Cafe: 3, Convenience: 2, Florist: 1 };`, or one word
(`DreamCity::Brands`, `DreamCityBrands.h`). Each shop is of a brand of the city's brands table, `Brands = Town;`, a table
its imports hold (Grammar.md, Brands tables): what it sells it draws from its district's `Shops` by weight, H(its seed,
"brand/category"), or from everything the brands sell alike where its district says none; and of the brands that sell it
it takes, in an order of its own, H(its seed, "brand/<name>"), the first that is not the brand of the shop before it along
its side of the street -- the lots of a block along one road, in their order along it -- and has not stood its limit. A brand
that is no chain stands once along a road; a chain as often as its `Limit` lets, a limit of the city's settle table counted
per city, district, block, road or street (Settling, above, and Grammar.md, Settle tables), side by side in their order; a
chain with no limit as often as it likes. A shop no brand is left for has none, and its signs are written with the words, as
any sign is. A change to one shop changes no more than the shop after it, and only where it took the brand that one would
have (`DreamCity.Signs.Brands.NeighboursAlongAStreetNeverShareABrand`, `DreamCity.Signs.Brands.AChainStandsNoMoreTimesThanItsLimit`).

What a shop sells is its brand's category, or, where no brand was left for it, what it drew, the same draw
(`DreamCity::Brands::CategoryOf`; `DreamCity.Signs.Brands.AShopSellsWhatItsBrandSellsOrWhatItDrew`): what its hours and its
room (Rooms, below) go by. A shop is kept by its lot and which of the lot's shops it is (`FDreamCityShopId`, `DreamCityShop.h`)
-- a lot has one, its 0th -- never by an index into a city's lists, which a bake again may number otherwise.

A shop's lot says so to its grammar before its building grows: `lot.shops` 1, `lot.brand` its brand -- 1 for the table's
first, 0 for none -- and `lot.sign_band`, how high over its ground its side of the street's signs stand, 3 to 4.5 m in
10 cm steps, H(the side's identity), the same along the side, for its grammar to mark its signs on
(`DreamCity.Signs.Brands.TheSignsOfAStreetSideShareOneBand`); what it is for is still its `Use`. Its windows lower than
4.5 m are a shop's fronts (Kits.md, Lit windows), and a door of it opens into a shop unless its point says it opens into a
home: what a door's point says first, then whether its lot has shops, then what its lot is for (Ways out, above). Its signs
say its brand's word, in its brand's face and colour (Grammar.md, Signs). The library's machiya mark a signboard over each
way in and its medieval houses one over each shop, along the band; its towers a sign over the middle of each front onto a
street on the fascia its shop fronts' kit pieces have, whatever the band -- its middle 4.35 m over their foot and a
centimetre out of the fascia, which a band would stand it over or under and the fascia would hide -- none higher than 9 m;
the island's business district has shops of the library's town brands (`Brands.dcg`), all in towers.

A sign of no brand is written in the face its district gives, `SignFont`, else the city's, else Droid Sans Fallback: one of
the engine's faces by name, as a brand's `Font`, or a font file of the project's or the plugin's, `SignFont =
"@game/Fonts/SourceHanSerifSC-SemiBold.otf";` ([The atlas of words](#the-atlas-of-words), Words in a font file); and given
the colour its district or city gives, `SignInk = "#3F3A36";`, for a material that paints its letters in their corners' colour
-- the printed words, `MI_SignPrint` (Kits.md) -- as a brand's are given its colour. A district that gives words of its own
and no face takes the city's face, and one that gives a face and no words the city's words. The asset keeps them with the
words (`FDreamCitySignWords::Font`, `Ink`; `DreamCity::SignFontFor`, `SignInkFor`), so a lot grown again writes them so; a
city that says neither writes as it did (`DreamCity.Signs.ADistrictWritesItsSignsInItsOwnFaceAndInk`). A face that is not,
or an ink not `"#RRGGBB"`, is an error (`DCT2006`, at it).

A `Brands` that names no table the imports hold, or a grammar, a profile or a settle table, is said at it (`DCT2096`, a
warning), and the city's shops are of no brand; a table named as a district's, a landmark's or a wall's grammar is an error
(`DCT2096`). What a district's `Shops` names that no brand of the table sells is said at it (`DCT2097`, a warning), and a
chain's `Limit` the city's settle table does not declare at its `Brands` (`DCT2094`, a warning), which then holds nothing.

#### Rooms

Each shop has a room: the front of its ground floor, which its interior is furnished in when someone comes near
(`DreamCity::Rooms`, `DreamCityRooms.h`). The bake cuts it from the floor its building's grammar marks with
`interior("shop")` (Grammar.md, Interiors) -- or, where its grammar marks none, from its building's first footprint, as high
as a shop's front, 4.5 m -- from its main door's face in, as deep as what it sells has it: a cafe, a bakery, a noodle shop or a
bar 8 to 12 m; a convenience store, a grocer or a pharmacy 10 to 15 m; a bookshop or a florist 6 to 10 m; anything else 8 to
12 m, the depth in its range drawn by the room's identity. A lot shallower than that is its room to its back. Its walls stand
the grammar's `Wall` in from that (25 cm unless it says) -- but its front walls, those its shop's windows' glass or doors
stand on, only 2 cm, just behind the facade -- the cut its back wall, with a door in the longest stretch of it for the staff,
opening onto nothing, 60 cm in from the corner the wall's face runs to (`Grammar.md`, Room grammars) where the wall is long
enough, else in its middle; a room its lot was too shallow to cut has that door in its wall deepest behind its front. Its
main door is its lot's (`DreamCity::MainDoor`), which opens into a shop: no such door, no room; and its doors are that one
and every other door of its shop on the walls the cut left, in front of its back wall -- a corner shop's door round the
corner, where the room reaches it.

Each wall is a front, its back -- the cut, or in a room too shallow to cut the wall its staff door is in -- or a side
(`FDreamCityRoom::Walls`), and the room keeps the holes in them its lining leaves
open (`FDreamCityRoom::Holes`): in its front walls each of its shop's windows' glass -- a piece of its shop's front whose kit
slot says `window`, the glass its mesh's glass sections measure (`FDreamCityKitSlot::GlassMin`, `GlassMax`), else the whole
piece -- and each of its doors, 2.4 m high and as wide as its way, its main door's first; in its back wall its staff door,
1 m by 2.1 m. Kit facades are modelled open behind, so a room's lining is what is seen of its walls from inside: 2 cm thick
behind its walls' lines, it meets a front's facade, and its holes the facade's glass and doors
(`DreamCity.Interior.Rooms.ARoomLeavesItsShopsGlassAndDoorsOpen`).

The bake furnishes each room with a room grammar of the city's (`Grammar.md`, Room grammars): the one named as what its shop
sells -- `Cafe`, `Convenience` -- else its `GenericShop`, none where it has neither (`FDreamCityRoom::Grammar`); the
library's are `@dreamcity/grammars/Interiors.dcg`, which the island imports. What a room is furnished with is grown when
someone comes near, not baked: `DreamCity::Rooms::Grow` furnishes it from what the asset keeps, any thread, the same to the
bit as often as it is grown, from the room and its shop's lot alone (`DreamCityFurnishing.h`).

A room is H(Room, its lot, which of its shops), so the same while its lot is, whatever else of the city changes, and is cut
from its lot's building and ways out alone (`DreamCity.Interior.Rooms.ARoomIsItsLotsAndTheBakeKeepsIt`). The asset keeps
its outline inside its walls, its floor's height and its own, its doors as indices into the city's ways out, its staff
door, what its shop sells, its walls and their holes and its room grammar (`UDreamCityData::Rooms`, `FDreamCityRoom`), data
versions 56, 57 and 60 -- kept small, a city keeping thousands: each hole's place along its wall and over its floor in 2 mm
steps as 16-bit numbers (`DreamCity::Rooms::HoleStep`), within a millimetre of where it was cut, which a lining 2 cm behind
the glass does not show; its outline and staff door as floats, within a fiftieth of a millimetre near the world's middle;
some 160 bytes a room besides (`DreamCity.Interior.Library.MarkingRoomsMovesNothingTheLibraryBuilds`). Rooms an asset kept
before 60 are let go of as it is read, and it says it lacks them till baked again. Not its furniture, which grows
near the player (`DreamCity.Interior.Rooms.AShopsRoomIsCutAsDeepAsWhatItSells`,
`DreamCity.Interior.Rooms.AMarkedRoomIsItsFloorInsideItsWalls`). Shops whose grammars mark no room are said once, counting
them, for a project to mark its grammars (`DCT4009`, an info; `DreamCity.Interior.Rooms.AShopWhoseGrammarMarksNoRoomIsGuessedAndSaid`).
The library's towers, machiya and medieval houses mark theirs, so the island's tower shops have rooms of their ground floor
4.1 m high. How a room is furnished, lit and shown near a player as the game runs is Runtime.md's (The shops' rooms).

### Life

A city says how it lives through its day in a `life` block, once, over the library's day (`Life.md`, The library's day):

```
life {
    Hours = { Cafe: 8 .. 20, Noodles: (11 .. 14, 17 .. 22), Bar: 18 .. 2 };
    Parking = { Home: (40%, 85%), Shop: (80%, 25%) };
    routine Worker {
        Share = 45%;
        Jitter = 40min;
        commute(7 .. 9, Office, Station);
        work(9 .. 12);
        lunch(12 .. 13, Cafe, Restaurant, Seats = "cafe");
        work(13 .. 17.5);
        commute(17.5 .. 19.5, Home);
        night(19.5 .. 22, Bar, Share = 15%);
        home(19.5 .. 7);
    }
    routine Staff { Share = 10%; staff(Before = 45min, After = 20min); }
}
```

`Hours` gives the hours each category's shops keep: a span of hours, `7 .. 21`, or two, `(11 .. 14, 17 .. 22)`; one that
shuts after midnight `18 .. 2`; half past is `.5`. `Parking` gives how full the parking beside each use's lots is by day and
by night. A `routine` is a kind of person's day: how many of those living in the city keep it (`Share`), how far each strays
from its hours (`Jitter`, up to two hours), and its stretches -- `home`, `commute`, `work`, `lunch`, `errand`, `leisure`,
`night` and `wander` -- each its hours, where to (uses or categories by name), the seats it sits at (`Seats`), and, where
only some of them do it, their `Share`; or `staff(...)`, a shop's staff, who keep their shop's hours. Each replaces the
library's of the same name. A district takes its own hours, and its own shares of the routines:

```
district Old {
    Hours = { Cafe: 9 .. 18 };
    Routines = { Worker: 30%, Idler: 30% };
}
```

What it cannot say: hours that are none, or more than two spans (`DCT3001`); what the block or a routine does not take
(`DCT3000`); a category's hours, a use's parking or a routine given twice -- the later taken (`DCT3008`, a warning); parking
not of two shares (`DCT3010`); a jitter over two hours (`DCT3007`, a warning, brought within); no such activity, or a stretch
with no hours first (`DCT3005`); a day with hours nothing covers or two whole stretches at once (`DCT3004`, a warning); the
routines' shares, with the library's, not the whole (`DCT3003`, a warning, each taken as its part); a staff routine with
stretches of its own, which go unused (`DCT3011`, a warning); a district sharing a routine neither the city nor the library
has (`DCT3009`); and, as it is built, hours the city gives a category none of its brands sells (`DCT3002`, a warning)
(`DreamCity.Life.Shops.ALifeBlockWrittenWrongIsSaidSo`). The bake keeps the city's life over the library's
(`UDreamCityData::Life`) and each shop's hours (`UDreamCityData::Shops`), data version 58.

### Adverts

A city shows advertisements -- a poster in a shelter's lightbox, on a wall or a column, a billboard -- where its grammars and
profiles mark a face for one, and its pictures are those of the adverts tables it names: `Adverts = TownAds;`, or several,
`Adverts = (TownAds, TownAds2);`, tables its imports hold (Grammar.md, Adverts tables), each the pictures of one atlas, each
picture a brand's of its brands table. The city keeps them in the order it names them, those of its own `Brands` alone -- an
ad's words are its brand's -- with the asset, so a city grown at run time shows what the bake showed
(`FDreamCityExpansion::Adverts`). The plugin's `Tools/Ads` makes a table's pictures with an image model and packs them into an
atlas with the table that names them, and `UnrealEditor-Cmd <project> -run=DreamCityAdAtlas -Png=<file> -Package=/Game/Ads/T_<name>
-Columns=8 -Rows=4 -Pad=16` brings the atlas into a project with the materials its pictures are drawn in beside it
(`Tools/Ads/README.md`).

Each face marked `point("ad", Size = (w, h))` (Grammar.md, Ads) shows one picture (`DreamCity::Adverts`,
`DreamCityAdverts.h`). Of the ads of its tables of a brand of its brands table whose picture's shape is near its own -- the
log of the ratio of their proportions no more than 0.35 where the face is the wider, so that the words at the picture's top or
bottom stay on it, and 0.5 where it is the narrower, the picture's middle shown; so a poster's 2:3 face shows no 2:1 billboard, a
square face no poster, and a shelter's lightbox, 1.16 m by 1.98 m, and its end, 0.82 m by 1.98 m, a poster -- and of the brand its `Ad` wants -- its lot's brand for `Shop`, any where the lot is of none -- it
shows the one H(its identity, "ad") draws, kept off the brand of an earlier face of the same building or piece of street within
10 m while another is left, so the four faces of a shelter or the two posters of a wall are of four and two brands; and of the
ad's versions H(its identity, "ad/version")'s. All of it from identities: a face moved or another taken away changes no other
face's picture (`DreamCity.Adverts.AnAdIsChosenFromIdentityItsShapeAndItsBrand`).

The picture is drawn as two triangles half a centimetre in front of the face, as big as it, upright, facing its way, in the
material beside its table's atlas for how the face is lit -- `MI_<atlas, less its T_>_Paper`, `_Back` or `_Front` beside
`T_<atlas>` -- showing as much of the middle of the picture as the face's proportions hold: the shelter's end lightbox, 0.82 m
by 1.98 m, the middle 62% of a poster's width. Each corner carries its place on the picture as its first texture coordinates;
the cell of the version shown and the cell of the next as its second, which a face that turns turns to; and how many cells
across a version takes, and a random of the face's own, as its third. Its brand's word is drawn over it where its ad's `Words`
say, in its brand's face -- what the face has no glyph for in Droid Sans Fallback -- and its ad's `Ink`: from the city's
atlas of words by the picture's own material (below, [The atlas of words](#the-atlas-of-words)), or, where the atlas has no
cell for it, written a centimetre in front as triangles, in `MI_AdWordsLit` where the face is lit from behind, so its light
words shine with the picture, else in `MI_AdWords` (`DreamCity.Adverts.AFaceShowsThePicturesMiddleAndItsBrandsWords`). A
building's pictures are its own, as its signs are -- the
bake's, the Expand Building node's and a city grown at run time's alike (`FDreamCityBuilding::Adverts`) -- and a street's and
open ground's are the bake's; each face keeps the picture it shows, of the city's tables the table, of its ads the ad and of its
versions the one (`FDreamCityPoint::AdTable`, `Ad`, `AdVersion`), and its `Size`, for a game to know what is shown where --
whose brand, `DreamCity::Adverts::BrandOf`, so that a live page over a face that is a screen too shows the same --
(`DreamCity.Adverts.AGrownBuildingShowsTheAdsTheBakeShowed`). Data version 41.

A face that says the one shape it shows, `point("ad", Shape = (3, 1))`, takes pictures of that shape alone -- within a
hundredth, `DreamCity::Adverts::ShapeExact` -- and none cut to it: a 3:1 roof board shows no 2:1 picture and a 2:1 board, told
so, no 3:1 one, which the tolerances above would take, its middle two thirds shown
(`DreamCity.Adverts.AFaceOfAShapeTakesOnlyPicturesOfIt`).

An ad of texts (Grammar.md, Adverts tables) writes them in place of its brand's word: each in its box over the picture, as much
of it as the face shows, its lines -- or its brand's word -- at one size, the largest at which every line runs within the box
and all of them, a line `Leading` ems from the next, stand within its depth: a headline of two lines at one size. Along a line
the lines run from the top, upright the columns from the right, each standing as `Align` says along the way it runs. Each
line is a quad of its cell of the city's atlas of words, a centimetre in front of the face, in `MI_SignPrint` -- on a face lit
from behind, `MI_SignPrintLit` -- painted in the text's ink or its ad's: as big as its em is to the em it is drawn at in its
cell. Its rule is a solid quad, a cell of no size, along the side it says, `RuleGap` ems off its lines, `RuleWeight` ems thick,
as long as `RuleLength` of the picture or its longest line, standing as the lines do, in `RuleInk` or the text's. A line of an
engine face the atlas has not is written as triangles; a file face's is not written. Printed words take no part in distance
fields or traced rays, and baked into a cell cast no shadow on the picture they lie half a centimetre over (`DreamCity::Words::CastsNoShadow`;
`DreamCity.Adverts.AnAdsTextsAreLaidInTheirBoxes`, `DreamCity.Adverts.AnAdsRuleStandsBelowItsWords`).

An `Adverts` that names a table no import holds, or a grammar, a profile, a settle table or a brands table, is said at it
(`DCT2101`, a warning), and none of its pictures is shown; a table named as a district's, a landmark's or a wall's grammar is
an error (`DCT2101`). A table of another brands table than the city's `Brands`, or a city with none, and an ad of a brand its
brands table has not, are said at it (`DCT2102`, a warning), and are not shown
(`DreamCity.Adverts.ACityNamesItsTablesAndTheirBrandsMustBeItsOwn`). The faces that show no picture -- of no shape or brand an ad
of the city's has, or in a city showing no table -- are said once, with how many, at its `Adverts` (`DCT2103`, a warning).

#### The atlas of words

Every word a city's signs and ads write is drawn once, into one atlas of its own (`DreamCity::Words`, `DreamCityWords.h`): each
word -- in the face it is written in, along a line or upright as its sign writes it ([Grammar.md](Grammar.md#signs)) -- in a
cell of its own, 512 by 128 texels along a line; upright, 128 wide and 64 a character high in steps of 128, from 512 to 1024
-- Kettle & Moss down a blade 58 texels a letter -- its glyphs as `DreamCity::Lettering::ShapeSign` writes them in the cell,
their middle the cell's own, as the distance of each texel from their edges. They are drawn from their outlines
(`ShapeSignOutline`), in the same places at the same size as the triangles a sign is written with, but their curves cut within a
thousandth of the em, sixteen pieces at most, where the triangles' are cut within a fortieth, three at most: pieces cost an
atlas nothing on screen, so an o is round where its triangles are a polygon
(`DreamCity.Grammar.Signs.ASignsOutlineStandsWhereItsTrianglesDoItsCurvesCutFiner`). The outline is filled four times finer,
where it winds round a point, the distance taken exactly inside and out, and each texel the mean of its finer ones, 0.5 at an
edge and running eight texels either side: within four tenths of a texel of the outline's edges
(`DreamCity.Words.AnAtlasDrawsEachWordsDistanceFromItsOutlineWhereItsTrianglesDrawIt`). Each cell keeps the share of its texels
its outline fills, its ink (`FDreamCityWordCell::Ink`), and how big its triangles stand, which a face's are measured by. The atlas is 2048 by 1024, 32 words along a
line, an upright one of up to eight characters in the room of one along a line; 2048 by 2048 where that holds too few. The words
are laid out when the city is built (`FDreamCityBuiltCity::Words`), along a line first, then upright, each sorted; those even
2048 by 2048 has no room for are said once, by name, at its `Brands` (`DCT2104`, a warning), and written as triangles still
(`DreamCity.Words.ACityWithMoreWordsThanItsAtlasHoldsSaysWhichAndWritesThemAsTriangles`); so is an upright word of more than
sixteen characters, which no cell holds, whatever room there is, said with why
(`DreamCity.Words.AnUprightWordTooLongForACellIsWrittenAsTrianglesAndSaid`). The library's cities write few: the
island 17, the Night city 15, the medieval town and the wards none (`DreamCity.Library.Words.EachCitysWordsHaveRoomInItsAtlas`).

A word along a line is written as the engine writes text: when the city is built, on the game thread, each of its signs' and
ads' words along a line is shaped once by the engine's font cache, with HarfBuzz (`DreamCity::Lettering::ShapeWithEngine`;
`FDreamCityShapedLine`) -- kerned where its face has a table of kerning, as the engine's Slate kerns, so AVATAR in Roboto Bold
draws its A and V, A and T closer, and Roboto Light, which has none, as before; a ligature's characters one glyph, the fi of
fifty -- and its signs, quads and triangles alike, and its atlas's cells are written by where each glyph stands
(`DreamCity.Grammar.Signs.ALineTheEngineShapesIsKernedItsLigaturesOneGlyphAndElseAsItsGlyphsAdvance`,
`DreamCity.Words.AnAtlasDrawsAWordAlongALineAsTheEngineShapedIt`). A line is shaped an em to the pixel, so what the engine
gives back, in whole pixels, is the face's own units: a word whose pairs kern not stands to the bit where its glyphs' own
advances put it. Its characters run by run, each run of one face, shaped in that face alone: the word's own, or, for the
characters it lacks -- by its own table of characters, not the engine's, which writes them in a face of its own and says
nothing -- Droid Sans Fallback's, at the word's em; so a brand's word of Latin and Chinese keeps its Latin in the brand's face,
and only a word its face has none of is written in Droid Sans Fallback whole (`DreamCity::Lettering::FaceFor`). A character
neither face has is a space half an em wide, said, as before; an upright word is written a character a line as it was. The
asset keeps the lines (`FDreamCityExpansion::Shaped`), so a lot grown again, at run time or by the Expand Building node, writes
what the bake wrote and shapes nothing of its own -- the engine's font cache is the editor's -- and the atlas's fingerprint
and each lot's take them in (`DreamCity.Signs.Brands.ABrandsWordIsWrittenAsTheEngineShapesItBakedAndGrownAgain`). Data
version 43. `DreamCity.ShapeWords` false writes every word by its glyphs' own advances, as a city baked before.

A sign whose word has a cell is one quad, its cell as big as the sign writes the word, cut to the sign's face: each corner's
first texture coordinates where it falls in the cell, 0 to 1 across it and down it (in centimetres, a hundred to the cell);
its second and third the cell's top-left corner and its size, as fractions of the atlas; and a brand's colour, as its glyphs'
were, else white, all four corners' alpha one random of the sign's own, H(its identity), as a polygon's, where its material
reads which of its kind are lit (`NightShare`). A blade's two faces are each written to their own reader's right. An ad's
picture keeps its word in its own corners: where each falls in its word's cell as its fourth texture
coordinates -- beyond 0 and 1 where the picture runs past the cell, -1 where it has no word drawn so -- the cell as its fifth
and sixth, and its ad's `Ink` as its colour; every face of a city with an atlas carries them, so that its table's surfaces keep
one layout. The quad draws the word where its triangles would have drawn it
(`DreamCity.Words.AQuadDrawsItsWordWhereItsTrianglesDrawIt`).

One function reads a word of an atlas, `/DreamCity/Materials/MF_DreamCityWords` (`Kits.md`, The library's meshes): the
distance read inside the word's cell, half a texel of the mip it is read at in from the cell's edges, so no neighbour's texel
is reached -- the cells lie on a grid of 128 and each mip is a plain mean of the one above, so no texel of one is mixed with a
neighbour's -- its glyphs inside 0.5 of it, their edge a pixel wide: sharp near, soft far. Read from far, at a coarser mip
than the atlas's own -- by the finer of the pixel's two sides, so a face seen edge on is not made a smear -- the glyphs' edge
moves out by `WordsBolden` of a texel of that mip, less one of the atlas's own, four of its own at most
(`DreamCity::Words::Bolden`, 0.5 unless an instance says): each mip is a plain mean of the one above, and
a stroke narrower than a texel there would fall under 0.5 and be lost -- Kettle & Moss down a blade in its light face broke
into dots at 15 m and was gone at 30 m; bolder, it reads at 15 m and 30 m as its triangles do, and is a line of dots at
60 m, where they are next to nothing. With no atlas of its own -- a
material's default, `T_NoWords`, a few texels -- or no cell, a sign's letters are drawn whole, as triangles are, and an ad's
picture no word. The neon a sign's letters are drawn in is of `M_DreamCityWords`, the master's own code masked by it and
clipped at its 0.5 (`DreamCity.Editor.KitMeshes.TheLettersMasterMasksASignsQuadByItsWordsGlyphs`); the ads' master inks its
picture with it, as much of the ad's `Ink` as the word covers. A sign's word goes into the atlas only where its material reads
words -- `WordsAtlas`, a child of the letters' master -- so a project's own material, which would draw the quad whole, writes
it as triangles still. The atlas is kept as BC4. A quad gives light where its glyphs are: a city's light at night measured by
the share of its cell it shows and its ink as its triangles' area was (`DreamCity::Words::InkArea`; the island's signs'
letters 856 lm as quads, 857 as glyphs, `DreamCity.Night.Light.AtNightTheShopsAndWindowsOutshineTheStreetLights`). Baked into
cells, a masked surface takes no part in what distance fields or traced rays light, which would take its whole quad -- a slab
shading the wall behind it; and so do words written as triangles -- a sign's or an ad's, a surface of their own
(`FDreamCitySurfaceMesh::bLetters`), and a street's lettering -- which half a centimetre before a wall, in a cell's coarse
distance field, shade it as much (`DreamCity.Editor.Cells.WordsTakeNoPartInDistanceFieldsOrTracedRays`).
`DreamCity.WordAtlas` false, or the compile commandlet's `-NoWordAtlas`, lays out no atlas, every word written as triangles, to
set the two side by side.

The editor's bake keeps the atlas beside the city's asset, `<asset>_Words` (`UDreamCityData::WordAtlas`), one channel, and
draws it again only when what it is drawn from has changed -- its words, their faces' files, the cells' sides and how it is
drawn (`DreamCity::Words::Fingerprint`, `UDreamCityData::WordAtlasFingerprint`;
`DreamCity.Words.ACitysAtlasIsKeptBesideItAndDrawnAgainOnlyWhenItsWordsChange`). The materials its words are drawn in are
shared, its tables' and the kits', and cannot read one city's atlas: beside the atlas the bake keeps the city's own child of
each one that does -- a sign's whose word has a cell, and every picture of a city with an atlas -- `<asset>_Words_<material>`,
setting only its `WordsAtlas`, and the quads and pictures are drawn in those
(`FDreamCityExpansion::WordMaterials`, `DreamCity::Words::MaterialsOf`;
`DreamCity.Words.ACitysOwnMaterialsForItsWordsAreNamedBesideIt`). Baked again with other words, the editor takes away those it
no longer uses -- and the atlas, where it keeps none -- unless something else, loaded or on disk, refers to them, and then
after a later bake (`DreamCityEditor::DropUnusedWords`;
`DreamCity.Editor.Words.ACityBakedAgainWithOtherWordsKeepsBesideItOnlyWhatItUses`). None of these are the plugin's: they go
with the project's content, as the city's asset does. The asset keeps the atlas's words
(`FDreamCityExpansion::Words`), so a lot grown again writes the quads the bake wrote. A lot whose signs or ads write words is
baked again when the atlas changes. An asset baked before there were atlases keeps the triangles it was baked with, and grows
them; and one whose `WordAtlas` is none or does not load grows its words as triangles too, in the materials they were given
-- at run time and in a level's PCG alike (`UDreamCityData::GetExpansionToGrow`;
`DreamCity.Words.ACityWhoseAtlasIsGoneGrowsItsWordsAsTriangles`). Data version 42.

**Words in a font file.** A brand's `Font`, a district's `SignFont` or an ad's text's may name a font file of the project's or
the plugin's in place of one of the engine's faces, `"@game/Fonts/SourceHanSansSC-Medium.otf"` -- under the project --
or `"@dreamcity/..."` -- under the plugin (`DreamCity::Lettering::IsFileFace`). What a city keeps of it is the path as it is
written, never where it lies on a machine (`FontFileOf`): a word's cell, a shaped line and the atlas's fingerprint name it so
(`DreamCity.Signs.Brands.AFaceMayBeAFileOfTheProjects`). Its words are written as an engine face's are, but for four things:
- It stands alone: a character it has no glyph for is not written in Droid Sans Fallback, and the bake says each word with
  one, and the characters, an error (`DCT2106`; `DreamCity.Signs.Brands.AFileFaceLackingACharacterIsAnError`).
- Its words are written from their cells alone: as big on a face as the em a sign writes them at there is to the em they are
  drawn at in their cells (`DreamCity::Lettering::SignEm`, `DreamCity::Words::ScaleOnFace`), the cell keeping how far a word
  along a line runs (`FDreamCityWordCell::Advance`). No glyph of the font is read once the city is baked: not to place a sign,
  not to grow a lot at run time, not for words the atlas has not -- which are not written, never as triangles -- so a game needs
  no font file, and a project ships none (`DreamCity.Words.AFileFacesWordIsPlacedFromItsCellAlone`,
  `DreamCity.Words.AGrownLotWritesFileFacesWithNoFontToRead`). A word of it the atlas has no room for, or an upright one of
  more than sixteen characters, is an error (`DCT2106`), and the atlas grows to 2048 by 4096 before that is said
  (`DreamCity.Words.AFileFacesWordsGrowTheAtlasTo4096`): a city of some eighty words of Chinese, its brands', its ads' texts
  and its old town's signs, takes about two thirds of that, 5.6 MB as BC4 with its mips.
- A word along a line takes a cell as wide as it runs -- an em 64 texels and its margins, in steps of 128, from 512 to 1024 --
  so thirteen Chinese characters are drawn 66 texels an em, not 36; a word of Latin, half an em a letter, keeps 512
  (`DreamCity.Words.ALongLineOfAFileFaceTakesAWiderCell`).
- A word mostly of Chinese, Japanese or Korean characters -- strokes close together, which an edge moved out from far closes
  up -- whose em in its cell is under 72 texels is drawn less bold, `WordsBolden` times the share its em is of 72 counted from
  24, in quarters, a quarter at least (`DreamCity::Words::BoldenOf`): its quads drawn in the city's own child of their material
  that says so, `<asset>_Words_<material>_B<boldness in thousandths>` (`FDreamCityWordMaterial::Bolden`;
  `DreamCity.Words.ADenseWordIsDrawnLessBold`).
A city of no file face writes as it did, to the bit. Data version 47.

#### The atlas of plates

A city's door plates (Grammar.md, [Door plates](Grammar.md#door-plates)) are as many words as it has doors, each its own:
they would crowd its signs' words out of its atlas of words. Every character they write along a line is drawn once instead,
into an atlas of its own (`DreamCity::Words::LayPlates`, `DreamCityWords.h`; `FDreamCityBuiltCity::Plates`): each in the
engine's default face, in a cell of 128 by 128 texels, as `ShapeSign` writes it alone there -- the middle of its advance and
of the face's ascent and descent the cell's -- drawn from its outline as a word's cell is; a space has no cell, only its
advance. They are sorted, the digits first, eight cells a row of an atlas 1024 wide, as high as holds them in steps of two,
1024 at most: 64 characters, where a city's plates write some fifteen. A plate's characters are laid side by side by their
own advances at the em a sign writes the whole line at, each a quad of its cell (`DreamCity::Words::PlateQuads`), every
corner of a plate its one light. The characters 64 has no room for are said once, at the city's `Names` (`DCT4008`, a
warning), and the plates with them written as triangles
(`DreamCity.Addresses.Plates.AnAtlasOfPlatesHoldsSixtyFourCharactersAndSaysTheRest`). Plates are drawn in the city's own
child of their material, `<asset>_Plates_<material>`, reading the atlas, `<asset>_Plates`, both kept beside its asset as its
words' are -- drawn again only where what it is drawn from changed, taken away once the city uses them no longer
(`UDreamCityData::PlateAtlas`, `FDreamCityExpansion::PlateGlyphs`, `PlateMaterials`). A lot grown at run time writes its
plates from the same characters as the bake, to the bit; where the atlas is gone, or the city was baked into no package of
its own, as triangles
(`DreamCity.Addresses.Plates.ACitysAtlasOfPlatesIsKeptBesideItAndItsPlatesGrowAsTheBakeWroteThem`). A city of no plates
writes as it did, to the bit; none is drawn where `DreamCity.WordAtlas` is false. Data version 54.

#### Raised signs

A sign whose rule says how far its letters stand out (`Raised`, Grammar.md, [Raised letters](Grammar.md#raised-letters))
raises them where its lot does: a lot that advertises at Showcase ([Adverts](#adverts)), else where its district says
`RaisedSigns = true;`, else where the city does -- a district's `RaisedSigns = false;` keeping its lots' letters flat in a city
that raises them, but for those at Showcase (`DreamCity::RaisesSigns`; `FDreamCitySignWords::bRaised`). Anywhere else its
letters lie flat, and a city none of whose lots raise any writes as it did, to the bit
(`DreamCity.Signs.Raised.ASignSaysHowFarItsLettersStandOutAndACityOrDistrictWhereTheyDo`).

A raised word is a mesh of its own (`DreamCity::Raised`, `DreamCityRaised.h`): its glyphs filled as the atlas fills them,
outer rings round and holes the other way, each ring stepped in by its `Bevel` vertex for vertex where its strokes hold it
-- a glyph whose strokes are too thin for it, its rings crossing or a hole coming out of its outline, left square at the
edge (`DreamCity.Signs.Raised.AWordsBevelStepsInVertexForVertexWhereItsStrokesHoldIt`) -- its front within the bevel, the bevel a quarter round over to the face in its steps, its sides back to the face; open at
the back, which stands on the sign. Its normals are smooth across an edge of less than 40 degrees and its vertices welded
(`DreamCity.Signs.Raised.AWordIsExtrudedClosedButOnTheFaceItsFrontBevelledOver`). One mesh a word in its face, upright or
along a line, and its look -- the bevel in ems, its depth for the bevel and its steps -- however big each sign writes it:
each sign stands it on its face where its flat words would lie, scaled to the em the sign writes at, `Raised` out of it,
facing the way the point faces. Its meshes are kept beside the city's asset as `<asset>_Raised_<fingerprint>`, of no
Nanite, collision or distance field: each made once, again only where what it is made from changed, taken away once the city
uses it no longer (`FDreamCityExpansion::RaisedWords`; `DreamCity.Signs.Raised.ACitysRaisedWordsAreMadeOnceBesideItAndAgainOnlyWhenTheyChange`).
The bake, the Expand Building node and a lot grown at run time stand them alike, among the building's pieces
(`DreamCity.Signs.Raised.ARaisedSignStandsItsWordsMeshOnItsFaceNearAsTheBakeAndAGrownLotDo`).

Its letters are drawn in `MI_RaisedNeon`, of a master of its own (`M_DreamCityRaised`), painted and lit at night in its
instance's tint -- its brand's colour, else its district's `SignInk`, else white -- casting no light of their own and
colliding with nothing. They are drawn within 40 m of the camera alone (`DreamCity::RaisedNear`), their pieces gathered apart
from those drawn at any distance (`FDreamCityInstanceGroup::CullDistance`); the sign's quad, as a flat sign's, in the city's
child of its material that draws only farther off, `<asset>_Words_<material>_Near`. Over the last 5 m (`RaisedFade`) the one
hands over to the other pixel by pixel: the camera's distance from each pixel, the same to both, dithered the two ways, so each
pixel is kept by the letters or by the quad, and the sign neither thins nor doubles as the camera crosses it
(`DreamCity.Signs.Raised.RaisedLettersFadeOutNearTheirCullDistanceAndTheirQuadsIn`). The island's business district
advertises at Showcase and its towers raise their fascia's signs: 16 words on 67 signs, within 40 m of any one some 21
thousand vertices of 8 meshes at most. Data version 55.

#### Localization

A city's words a localization translates are listed for one to take up, in the list DreamLoc reads (its design, Extraction
lists; `DreamCity::Loc`, `DreamCityLoc.h`): each brand's `Word`, its key `brand.<table>.<brand>`, and each of an ad's texts
that writes lines of its own, `<table>.<the ad's Id, else its brand>.<text>`, its lines one string apart at each `\n`, with its
brand, its picture's shape, its box and whether it is upright (`DreamCity.Loc.ACitysBrandsAndAdTextsAreWrittenForDreamLoc`). Of a
names table ([Streets and names](#streets-and-names)), the parts its streets are named of, never a name whole: each stem,
`names.<table>.stem.<stem>`, of the kind `street-stem`, with the classes the table names; each class's format,
`names.<table>.format.<class>`, its doors' address and a number shared, `names.<table>.number` and `.sub`, of the kind
`street-format`; how it calls stops and stations, `names.<table>.stop.cross`, `.stop.along` and `.stop.station`, of the kind
`place-format` -- each with what it fills, so a translator writes `{stem} Street` as the language would
(`DreamCity.Loc.ANamesTablesStemsAndFormatsAreWrittenForDreamLoc`). A city laid otherwise, its streets named again, needs nothing
translated anew: a thousand streets named from thirty stems and three formats are thirty-three strings. A city's own words are
in its .dct's list, written when it is baked into a package of its own (its streets are known once it is laid out): each street
it names itself -- its `streets` block's `Name`, a road drawn by hand's `Title` -- `street.<the street's identity>`, of the kind
`street`, with its class, its anchor edge and whether it is drawn by hand; each district's, landmark's, line's, stop's and
station's `Title`, `district.<name>`, `landmark.<name>`, `line.<line>`, `stop.<line>.<stop>`, `station.<name>`, of the kind
`place`. A street's key is its identity, which moves when its anchor does: a street whose key the list written before has not,
one of whose edges a street gone since was known by there, is said renamed from that one's key (`renamedFrom`), so its
translations follow it (`DreamCity.Loc.ACitysOwnWordsAreWrittenForDreamLocByKeysThatStand`). At run time a street's name is
written in the game's language by those keys (`DreamCity::Address::StreetName`): one the city writes, its own words by
`street.<its identity>` in its file's namespace; one a table names, the table's format for its class filled with the table's
stem, the street it branches off and its number, each by its key in the table's namespace -- the asset keeps each street's
parts for that (`FDreamCityNamedStreet::TextSpace`, `Format`, `StemText`, `Branch`, `BranchNumber`; data version 53) -- and an
address its table's number format filled with it (`FormatAddress`). Untranslated, they are the city's own words; a city made
before writes its names as they are (`DreamCity.Addresses.Text.AStreetsNameAndAnAddressAreWrittenInTheGamesLanguage`). The
plates on its streets are not: what is drawn into a mesh is written in the city's own words, whatever the game's language. A
.dcg's list is `Intermediate/DLoc/extract/DreamCity/<its path>.json` of the project, its namespace `DCity/<its base name>` --
of the plugin's own `Library`, the plugin's, and saying `"root": "Plugin.DreamCity"` -- written when a city that imports it is
baked into a package of its own, and only where it says something else; `-run=DreamCityLocExtract` writes the lists of every
.dcg of the project's `DCity` and the plugin's `Library` at once. The keys stand: a text has a name, and two ads of a brand with
texts and no `Id` are an error (`DCG5072`). The words a city is baked with are its sources' own: only taken up.

How much a city advertises, and where, is the library's grammars' and profiles' to say, by a field of the city's
([Fields](#fields)): `field Advertising = kinds(None = 0, Strict = 1, General = 2, Showcase = 3, Default = General);`, a class's or
a district's own value over its default -- `district Old { ...; Advertising = Strict; }` -- and a hand's paint over those. A lot
has it as `lot.advertising` (Grammar.md, Expressions), written by zoning where the city declares the field and 0 where it does
not, so a building's grammar reads it with nothing said of a field the city has not; a street profile has it as
`road.advertising` (Grammar.md, Street profiles), as silently. Of the library's, at None nothing advertises; at Strict the shops' signs alone; at General a
tower with no shops has two posters on its ground floor's front, `L00_Posters` in place of its first shop front, where the
front is three modules wide (`NY_Tower.dcg`), a shop street's sidewalks a column of four posters lit at night near each end
(`Street`), and a bus shelter's lightboxes pictures (`BusStop`, Grammar.md, Street profiles); at Showcase a corner tower 20 m high or more, its roof near its box's shape, a
48-sheet's billboard on its roof over its front, lit at night (`DreamCity.Library.Adverts.TowersStreetsAndSheltersAdvertiseAsTheirCityLetsThem`). The four presets
declare it, Tokyo's and New York's General, Beijing's and Shanghai's Strict; the
library's island advertises at General, its business district at Showcase.

### Presets

A preset is a way of dressing a city -- Tokyo's, New York's -- that a city takes in one line, `Preset = Tokyo;`, and says
again whatever it would have otherwise. It is written beside the grammars, profiles and settle tables of a `.dcg` and is
imported as they are, but its name is its own: a preset is only ever named by a city's `Preset = X`, so a grammar, a profile or
a table may be called as one is -- a city's `grammar Tokyo` and the library's `preset Tokyo` are two things, whichever is imported
first (`DreamCity.Preset.AGrammarMayBeNamedAsAPresetIs`). A preset of the city's own -- in a file it imports from anywhere but
the library, `@dreamcity` -- hides the library's of its name, whichever is imported first: the city's `Preset = Tokyo` takes its
own, written after the library's, and a note says so where its own is written, naming the library's it hides (`DCT2105`, info;
`DreamCity.Preset.ACitysOwnPresetHidesTheLibrarysOfItsName`). Otherwise two presets of one name are one too many: in one file it
is an error (`DCG2002`), from two of the city's own imports, or two of the library's, too (`DCT2002`). Its statements are a
city's, of what the city says of itself:

```text
preset Tokyo
{
    Drive  = Left;
    Settle = EastAsia;
    field Upkeep = amount(Default = 0.95);
    class Arterial  { Profile = Boulevard; Corners = StreetCorner; }
    kit "@dreamcity/kits/Street" { palette Paint = { "/DreamCity/Kits/Materials/MI_Paint" }; }
}
```

-- its properties (`Settle`, `Drive`, `Kerb`, `PlazaGrammar`, ...), its fields, its classes' properties, its `surfaces`, and the
palettes and colours of the kits it draws with. Anything else in one is an error (`DCG2004`). A project compile writes it into
the city's text where the city says none of it (`DreamCity::Dct::WithPreset`) and compiles that: each property the city does
not give and each field it does not declare before its closing brace, its `surfaces` where it has none, and into each of the
city's classes, and its `surfaces`, each property of the preset's of that name the city's does not give. A class the city does
not have takes nothing from it -- a road class is the city's to make. What the city says itself always stands. So a city that
takes a preset is the city that writes by hand what it takes, to the bit (`DreamCity.Preset.ACityThatTakesAPresetIsTheCityThatWritesItByHand`);
and what is wrong with what the preset wrote is said at the preset's own lines. A kit's palettes and colours the preset gives
are drawn instead of the kit's own of those names for this city alone, the kit the city keeps drawn so. A preset no import holds
is said, and the city takes none (`DCT2098`, a warning), as is a kit, a palette or a colour it gives that the city does not draw
with.

The library's street profiles (`@dreamcity/grammars/Streets.dcg`) hold four: `Tokyo`, `NewYork`, `Beijing` and `Shanghai`
(`Grammar.md`, Street profiles).

### Rules of play

A game asks things of a city that no district says: that a square stay open, that a street keep cover along it, that nothing
stand higher than a crouching player where a fight is laid out. A rule of play says one such thing, where it says, by name:

```text
area Arena = rect(Size = (80m, 60m), Center = (0m, 0m));
rule Clear  { Area = Arena; Open = true; }
rule Shelter { Along = Main; Cover = "cover"; Every = 15m; Lay = Bench; Sides = Both; Offset = 60cm; }
rule Low    { Area = Arena; Lower = 1.2m; Of = ("bench", "bin"); }
```

| Does | Where | What it does, and when |
| --- | --- | --- |
| `Open = true` | `Area`, an area the city declares or a shape | each lot whose footprint lies wholly in it grows nothing: no grammar, no use, no height. It is laid out so before anything grows, so no door opens from it, no way out runs to the street, and what is dressed and settled round it, and the people who walk by, take it for open ground -- a building grown and then taken away would leave its way out kept clear for nothing |
| `Cover = "<tag>"` | `Along`, a road the network draws by that name | along each side (`Sides`: `Both`, `Right` or `Left`) of each piece of the road a profile dressed, the stretches `Every` long from where the road starts; in each whose middle lies on the piece and that holds no piece tagged so -- by its slot or its rule -- the slot `Lay` of the kit the road's profile draws with is laid in the middle, `Offset` (60 cm) onto the sidewalk from the kerb, facing the road. It is laid as the dressing is gathered, before it is settled, as an anchor: the rest gives way to it, and it moves no farther than a third of its stretch to find room |
| `Lower = <length>` | `Area`; `Of`, the tags of what it lowers -- none for every piece | once the dressing is settled, each piece of it in the area whose top stands higher than that over its ground -- its origin's rise and its slot's height -- is taken away, with what was said of it for settling |

Each rule acts on what it says alone, in the order written: a stretch's cover, a lot kept open, a piece lowered turn on what
lies there and nothing else, so a change at one end of the city changes nothing at the other
(`DreamCity.Play.ACoverRuleLaysCoverWhereAStretchHasNoneTheSameEveryTime`). What it laid is a piece of dressing of its own
(`EDreamCityDressingSource::Rule`), each piece's identity H(the road, "rule/<name>/<side>/<stretch>"). What a hand changes comes
after every rule: a lot a hand gave a grammar, claimed, let go of or reshaped is the hand's, and `Open` leaves it as the hand
changed it (`DreamCity.Play.AnOpenRuleKeepsItsLotsFromGrowingButLeavesAHandsLot`); a hand's piece overrides apply at the bake,
to what the rules left. What each did is said at the rule (`DCT9002`, info, and `FDreamCityBuiltCity::Played`); a rule that
does not say one thing to do, or where -- no `Area`, a road the network does not draw, no `Every` or `Lay` -- is `DCT2099`.

### Seasons

`Season = Autumn;` dresses the city for a season: `Spring`, `Summer`, `Autumn` or `Winter`. Its grammars and profiles read it
as `season.<Season>` -- `season.Autumn` 1 in autumn and 0 in any other season (`Grammar.md`, Expressions) -- so a street can
strew more leaves in autumn, `Density = ... * (1 + 2 * season.Autumn)`, or pile snow along its kerbs in winter, `Pile when
season.Winter > 0 -> ...`; and each kit's slot is drawn as it says for the season, another mesh or other materials, never
placed elsewhere (`Kits.md`, Seasons). The season is a field of the city's, the same everywhere (`DreamCity::Seasons::FieldOf`):
a lot keeps it with its fields, so a city grown at run time reads what the bake read, and dressing the city for another season
grows again only the lots whose grammar reads it or whose kit is drawn for it. What reads no season and is drawn for none is
the same piece in the same place whatever the season; a city that names none is dressed as it always was, its grammars reading
0 for every season, unsaid (`DreamCity.Season.AnotherSeasonChangesOnlyWhatReadsItOrIsDrawnForIt`).

The weather is not the season's: how wet the city is, how much snow lies on it, how far its puddles have spread, its world
says at run time, and its materials draw (`Environment.md`, The weather it is drawn in).

A season can be drawn at run time too, with no bake: the colour of its plants, their leaves falling, and the fallen leaves on the
ground follow the season its world's collection says, in its materials (`Environment.md`, The season it is drawn in). The two
share the work: what a season places -- snow heaped along a kerb, more leaves strewn in autumn, what a grammar reads
`season.<Season>` for -- and a mesh a slot draws for it are baked, the same whatever the world's season; what only colours what is
there is the materials'. A city drawn in its world's season names none, or names the season whose pieces it wants placed, and a
kit's slot draws another mesh for a season only where a plant cannot follow it in its material -- a crown whose leaves are one
material with its boughs. A crown dressed for autumn in its kit (`MI_LeavesAutumn`) follows no season of its world's, being
autumn already.

### Dressing open ground

`PlazaGrammar = Gardens;` and `ParkGrammar = Grove;` name grammars the open ground is dressed with: each plaza and square
-- a block reserved as one, the ground a landmark's setback keeps clear -- with the first, each park with the second, and
each terrace of a terraced park as a park of its own. Open ground runs to the middles of the roads round its block, as the
block does, and is paved so, the roads drawn over it; what is dressed of it is what lies inside its block's street lines
(`FDreamCityLayout::BlockLand`: the block less what its streets, its dead ends and their junctions pave and walk on, as its lots
are cut, and less the footprint of each landmark standing in it), so nothing its grammar lays stands on a sidewalk, a
carriageway or a junction (`DreamCity.City.Parks.WhatOpenGroundsGrammarLaysAtItsEdgesStandsInsideTheStreetLines`), or in a
landmark: paved under a landmark's footprint as round it, it is dressed round it alone
(`DreamCity.City.Parks.WhatOpenGroundsGrammarLaysWhereALandmarkStandsIsLeftOut`). Each piece of that is expanded as a
lot of its own, in no block's lots (its `Use` `Plaza` or `Park`, its edges all sides, `lot.inner` 1, its identity and its seed
its own -- a piece after the largest `H(Lot, the ground's identity, "piece", k)`; a sliver under a square metre is none), at
the height it is drawn at, without the points the cut leaves a hair apart or straight on between their neighbours, for a
grammar takes no edge shorter than a hundredth of a millimetre (`DreamCity.City.Parks.APieceOfOpenGroundTheCutLeavesPointsAHairApartIsDressed`),
each ring starting on the side it started on, so what the grammar lays by its first edge does not turn;
where it follows ground of its own, each piece it places, each polygon and each place it marks stands on the ground where it
lies; what it puts off its ground -- outside its outline, or in a hole in it where a landmark stands -- is left out. It reads
the city's fields as a building's lot does, once, at its middle, the district of the lot nearest giving it theirs (Fields
above), so a square in a let-go district is strewn with more litter and its benches are grimier. What it places is gathered with what the street profiles place; the places it marks -- a `seat` -- are the city's
(`DreamCity.City.Parks.OpenGroundIsDressedWithTheCitysGrammars`). A grammar no import holds is said (`DCT2092`, a warning).
What the grammar says as it dresses it -- a warning, an error -- is said with the city's other diagnostics, as hard as the
grammar said it, at its `PlazaGrammar` or `ParkGrammar`, the grammar's own place before the message where it has one; each
problem once, naming every piece of ground it was met on
(`DreamCity.City.Parks.WhatOpenGroundsGrammarSaysIsSaidAtTheCitysNamingOfIt`).

The open ground is dressed as the city is built, after its streets (`DreamCity::DressOpenGround`, `DreamCityGroundDressing.h`):
each piece of it is a piece of the city's dressing (`FDreamCityBuiltCity::Streets`, an `FDreamCityDressedStreet` whose `Source`
is `Plaza` or `Park` and whose `Lot` is its own), its pieces, polygons and places already standing on its ground, which the
bake lays as it is, each under its lot. `DreamCity::DressGround` dresses any piece of ground so -- a lot of its own, on ground of
one ring or several taken together, with holes (`FDreamCityDressingGround`), what it places off all of them left out, a polygon
judged by a point surely inside it -- the point of it farthest from its edges seen from above, to a centimetre, so that a lawn
over a yard bent round a way's landing or round a corner stands on its ground (`DreamCity.City.Parks.AConcavePolygonIsKeptOnItsGroundByAPointInsideIt`);
one with no area seen from above, by the mean of its points -- and a piece by where its mesh stands -- for whatever else is
dressed as a lot that is no building
(`DreamCity.City.Parks.GroundOfSeveralRingsKeepsWhatStandsOnAnyAndInNoHole`). Every piece of the dressing says what it dresses
(`EDreamCityDressingSource`: a street, a corner, a gore, a bridge, a stop, a plaza, a park or a yard -- what is strewn over
any of them, litter or a decal, is its own, told apart by its stage); one a
profile laid keeps the street it was laid along and where each piece and point stood on it before it was bent on
(`FDreamCityDressedStreet::Piece`, `InstanceAlong`, `InstanceAcross`, `PointAlong`, `PointAcross`:
`DreamCity.Streets.Profile.WhatAProfilePlacedKeepsWhereItStoodBeforeItWasBent`).

`Ground = Project(Actor = "Island/Terrain")` stands the city on a level actor, named as splines are: once laid out,
the ground layer's nodes and roads are set at the ground's height (traced straight down onto the actor's collision,
the highest hit), and every lot stands at the lowest ground under its corners; lot bases and clearance are set before
district and landmark `Height` expressions run. Nothing reshapes the actor, so a road's surface is draped on it: its
carriageway, sidewalks, crossings, median, parking, paint and lanes cut every 5 m and each point set at the ground's height
under it. Either way the traffic is laid again from the roads as they then lie -- lanes, walkways and parking on the
ground, not at the heights the roads were drawn at. The bake
leaves the blocks' land to the ground itself. Raised and sunken roads keep their own heights; a sunken road's cuttings and
the approaches to its tunnels lie under the actor until **Write To Landscape** opens them in a landscape's edit layer of the
city's own (`Environment.md`). It compiles only in the level that holds the actor (`DCT8005` otherwise).

In expressions, `palette()` is a grammar's, a mesh's `Tint` (`Grammar.md`), and is an error in a city (`DCT2006`);
`highest()` and `center()` are written without brackets, and `every()` and `where()` belong to a wall.

| Code | | Code | |
| --- | --- | --- | --- |
| DCT1001 | unknown character | DCT2007 | property or argument given twice |
| DCT1002 | string not closed | DCT2010 | dimensions do not match |
| DCT1003 | comment not closed | DCT2020 | district or patch never chosen: after an `else`, said when compiled, or taken by no block or patch, said when built (warning) |
| DCT1004 | malformed number or unknown unit | DCT2040 | not allowed where it stands, or not a fixed value; left out where it is (warning) |
| DCT1005 | unknown escape | DCT2060 | bad shape: too few points, open where closed |
| DCT1010 | expected a token | DCT2090 | import not resolved (warning) |
| DCT1011 | unexpected token | DCT2091 | not supported yet: left out (warning) |
| DCT2001 | no city, or more than one | DCT2092 | a grammar no import holds (warning; project compile) |
| | | DCT2093 | a profile no import holds, or a grammar and a profile named one for the other (project compile) |
| | | DCT2094 | a settle table no import holds, a grammar or a profile named as one or one named as a grammar, or a limit it does not declare -- a grammar's or a brand's (warning; project compile) |
| | | DCT2095 | a district's or a landmark's `Yard` names no yard grammar, or lots are to be built with a yard grammar (project compile) |
| | | DCT2096 | a brands table no import holds, a grammar, a profile or a settle table named as one (warning), or one named as a grammar (project compile) |
| | | DCT2097 | a district's `Shops` names what no brand of the city's table sells (warning; project compile) |
| | | DCT2098 | a preset no import holds, or a grammar named as one; a preset's kit the city draws nothing with, or a palette or colour of it the kit does not have (warning; project compile) |
| | | DCT2100 | a grammar lots are built with reads `near.*` or `vista`, which a building reads as nothing near, being built before the city knows its ways out (warning, project compile) |
| | | DCT2101 | an adverts table no import holds, a grammar, a profile, a settle table or a brands table named as one (warning), or one named as a grammar (project compile) |
| | | DCT2102 | an adverts table of another brands table than the city's `Brands`, or an ad of no brand of it (warning; project compile) |
| | | DCT2103 | faces marked `point("ad")` that show no picture, said once with how many (warning; project build) |
| | | DCT2104 | words of the city's signs and ads its atlas of words has no room for, written as triangles, said once naming them (warning; project build) |
| | | DCT2105 | a preset of the city's own, imported from anywhere but the library, hides the library's of its name: `Preset` takes the city's own (info; project compile) |
| | | DCT2106 | words of the city's signs and ads in a font file that cannot be written: a character the face lacks, no room in the atlas, an upright word too long for a cell; said once naming each (error; project build) |
| | | DCT4008 | characters of the city's door plates its atlas of plates has no room for, the plates with them written as triangles, said once at its `Names` naming them (warning; project build) |
| | | DCT4009 | shops whose buildings' grammars mark no room with `interior()`, each room cut from its building's footprint, said once counting them (info; project build) |
| DCT2002 | name declared twice | DCT8001 | no spline at the path, or nothing to read splines from |
| DCT2003 | unknown name, class or area | DCT8002 / 8003 | a package in no root / no such file (project compile) |
| DCT2004 | unknown property, declaration or argument | DCT8004 | two splines share one identity |
| | | DCT8005 | no ground to stand on (project compile) |
| | | DCT8006 | no paint where the city names it, or no level to read it from |
| | | DCT8007 | a small road drawn by hand whose spline gives it a width, lanes, a median or a level: as wide as its class, on the ground (warning) |
| | | DCT8008 | a kind of street surface that takes decals, drawn with a material that answers none or is not opaque or masked (warning) |
| | | DCT8009 | a face that refuses decals, drawn with a material whose master answers them (warning) |
| | | DCT6001 / 6002 | an overridden lot / piece the city no longer makes (warning; `Overrides.md`) |
| | | DCT6003 | a lot claimed for a building made by hand that the city no longer makes (warning; `Overrides.md`) |
| | | DCT6004 | a station moved by hand that the city no longer has (warning; `Transit.md`) |
| | | DCT6005 | an override whose lot or piece is gone follows one like it where it stood (info; `Overrides.md`) |
| | | DCT6101 | an anchor's lot the city no longer makes: it stands on the lot it is bound to now (warning; Anchors) |
| | | DCT6102 | an anchor farther than its `Tolerance` from where the bake before put it: nothing baked unless accepted (Anchors) |
| | | DCT6103 | an anchor bound to no lot: nothing baked unless accepted (Anchors) |
| | | DCT6104 | a reserve whose anchor is bound to no lot, or to a landmark's (Reserves) |
| | | DCT6105 | a reserve's level that is not there: no level instance stands on its lot (warning; the bake; Reserves) |
| | | DCT6106 | a level instance of a reserve the `.dct` no longer says, left where it stands (warning; the bake; Reserves) |
| | | DCT6111 | the lots a sightline held below it, and the most it cut (info; Sightlines) |
| | | DCT6112 | a sightline from or to an anchor bound to no lot (Sightlines) |
| | | DCT6121 | a region that takes no block (warning; Regions) |
| | | DCT5210 | an edit whose road or junction the city no longer makes, and that follows none, kept (warning; build; `Overrides.md`) |
| | | DCT5211 | an edit whose road or junction is gone follows the one that stands where it stood (info; build; `Overrides.md`) |
| | | DCT5212 | an edit left out: it would make a road cross another, leave its block, cross itself, or run less than a metre to its next junction, or it moves a junction only roads drawn by hand meet at (warning; build; `Overrides.md`) |
| | | DCT5213 | a road or a junction the edits name twice: the first edit of it is kept (warning) |
| | | DCT5214 | the city's overrides keep small roads as an older DreamCity kept them, their blocks frozen: let them go, and move the roads with edits (warning; build; `Overrides.md`) |
| DCT2005 | missing name or argument | | |
| DCT2006 | wrong kind of value | | |
| | | DCT7001 | a zone names a district the city lacks: left out (warning; project compile) |
| | | DCT7002 | a zone names a grammar no import holds, or a yard grammar to build its lots with: left out (warning; project compile) |
| | | DCT7003 | a zone covers no ground -- fewer than three points, or points in a line: left out (warning; project compile) |
| | | DCT7004 | a zone's `Yard` names no yard grammar an import holds: left out (warning; project compile) |
| | | DCT9001 | what settling the dressing by the city's table kept, moved and left out, and why (info; at `Settle`) |
| | | DCT2099 | a rule of play that does not say one thing to do, or where: no `Area`, no road drawn by its `Along`, no `Every` or `Lay` |
| | | DCT9002 | what a rule of play did: the lots it kept open, the cover it found and laid and kept, what it lowered away (info; at the rule) |

Each is said at the line and column it is about. A project compile says `DCT8002` and `DCT8003` at the `import`, or
at the grammar's `Kit`; `DCT2092` and `DCT2093` where a district, a landmark or a wall first names the grammar;
`DCT8005` at `Ground`; and what the layout finds -- `DCT5304` and the landmarks' codes above, `Layout.md`'s, `Roads.md`'s
and `Transit.md`'s -- at the statement making what it is about: a road at the line drawing it, a street a fill laid at its
district's `Fill`, a block or a lot at its district's `Lots` (`Project.md`, Compiling). `DCT2094` and `DCT9001` are said at the
city's `Settle`. The codes `DCT9001`-`DCT9999` are kept for what settling the city's dressing says ([Settling](#settling)):
`DCT9001`, the summary of what it kept, moved and left out, and why.
