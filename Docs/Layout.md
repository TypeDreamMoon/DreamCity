# The layout

Roads in, identified blocks and lots out. `DreamCity::BuildLayout(FDreamCityLayoutInput)` (DreamCityElements,
`DreamCityLayout.h`) runs three stages, each callable on its own:

| Stage | Call | Gives |
| --- | --- | --- |
| Road network | `DreamCity::BuildRoadNetwork`, then `DreamCity::RefineNetwork` | parent edges, nodes, sub-edges |
| Blocks | `DreamCity::FindBlocks` | the bounded faces of the ground layer |
| Lots | `DreamCity::SubdivideBlocks`, then `WriteClearances` | `FDreamCityLot`s |

Everything is plain USTRUCT data, every array sorted by identity, and the whole layout is the same to the bit for
the same input (`DreamCity.Layout.Determinism.*`). `DreamCity::WriteIdentitySidecar` writes `<city>.dcid.json`:
every identity with its recipe, kind, position-anchored mark and parent.

## Input

`FDreamCityRoad`: a source GUID, a polyline in centimetres with heights, closed or open, a class, a width, a
sidewalk width, a layer (0 the ground, positive elevated, negative underground) and a kind (`Road`; `Boundary` for
the city boundary, `Water` for a shore and `Wall` for a face of a town wall, which have no surface and give no street
frontage; a shore is faced all the same, [below](#open-ground)). The lot rules are a
`FDreamCityLotRules` until `.dct` is parsed.

## The network

Each layer is fused on its own by PCGEx's Path : To Clusters (run through `FDreamCityPCGRunner`), flat: on one
layer every crossing is a junction whatever the heights, and roads on different layers never meet. The result is
read back from `PCGEx/VData` and `PCGEx/EData`, and each fused edge's parent edge is found geometrically: the
authored segment both its ends lie on, within the fuse tolerance. Where several fit equally (roads drawn over one
another), a road drawn by hand takes the stretch from one a fill laid -- a grid laid along a path never swallows it --
else the smallest parent edge, and `DCT5101` reports it. A road drawn by hand keeps its whole
length, though: where roads a fill laid start a hair apart on it and meet each other within the fuse tolerance of it,
its own way between them is fused onto their short pieces, which fit them better; a piece shorter than twice the fuse
tolerance that runs along it rather than across, where nothing of it runs, is its. Heights come back from the authored
points: a sub-edge's points carry its own road's heights, a node the height of its smallest incident road on the
node's own layer.

Roads on different layers never fuse, cross or form a junction, whether one passes over the other, across it or along
it, and none of them cuts a block or shapes a street of another layer. They meet in one way only: an open road on
another layer than the ground **joins** a layer nearer the ground on its side -- the ground for any layer, a lower
raised layer for a raised one, a shallower sunken one for a sunken one -- at each of its two ends that lies within the
fuse tolerance of a road of that layer -- at its end, at a node, or along it -- and has come to within
`FDreamCityNetworkSettings::JoinHeight` (1 m) of that road's height there; of several such roads the one on the layer
nearest the ground, so that two ramps coming down to a street at one place both join the street, then the nearest, then
the smaller identity. The layers are fused the ground first, then each the further from it, so the layer joined is fused
before the road that joins it. Where a road joins away from any vertex of the road it joins, that road is given one
there, on its own line, so that the join is a node: a node of the layer joined, of the roads that run through it and
the roads that joined, named as any node of those roads is (`node(smaller, larger, k)` for two parent edges,
`node({edges})` for more). The sub-edge of the road that joined ends at that node, taking its position and its height,
and the road it joined is cut there. An end that meets no road of a layer nearer the ground, or one it has not come to,
or a road of its own layer, is a loose end of its own layer; a closed road never joins. A ramp on layer 2 so comes down
onto a raised road of layer 1 as a road of layer 1 comes down onto the ground; two roads of one layer meet only as that
layer fuses them. Where a road joined, a junction is not merged into another near it (`Roads.md`), the layout leaving it
where the join was made.

A vertex is a node where the network branches or ends, where one parent edge hands over to another, or where a
road starts or stops. Bends are geometry. A closed road meeting nothing gets one node where it comes closest to
its first point. Nodes keep their incident sub-edges counter-clockwise (`FDreamCityNode::Links`), with class,
width and sidewalk on every sub-edge, for junction shaping.

## The pipeline

`DreamCity::RefineNetwork(Network, Pipeline, Streets)` (`DreamCityPipeline.h`) runs the operators of a `.dct`'s
`network { pipeline { ... } }`, in the order written, on the network once its roads are fused: after
`BuildRoadNetwork`, before near junctions are merged and blocks are found (`FDreamCityLayoutInput::Pipeline`).
`BuildCity` runs it on the network its patchwork's blocks are found in as well, so patches fill the blocks it leaves.

A fill's roads come to it already clear of what its block holds, ending on roads ([Fills.md](Fills.md)): nothing is cut
after them. The junctions a hand moved (`edits { ... }`, `Overrides.md`, Roads moved in the text) are moved before the pipeline
runs, once the roads are fused (`FDreamCityLayoutInput::Edits`), and a road a hand bent comes bent; both are held
(`FDreamCityParentEdge::bHeld`), and every operator below takes a road held as it takes one drawn by hand, though it keeps
its fill's identity. Where the junctions are measured to be merged or parted, a road held leaves each of its junctions toward
its next, as it runs for its block (`Fills.md`): a bend changes no other road's junction with it, and the roads that met there
meet there still
(`DreamCity.Layout.RoadEdits.ARoadBentLeavesTheRoadsAtItsJunctionAsTheyMetAndOneMovedThereTakesThemAll`).

A city runs two steps it need not name: `Conform` before the steps it wrote and `JunctionRoom` after them
(`DreamCity::WithDefaultSteps`). A city that names either runs it where it wrote it, with its values;
`Conform(MinAngle = 0deg, Clearance = 0m)` and `JunctionRoom(Slack = 100000m)` do nothing. `BuildCity` adds them to the
pipeline its layout runs but not to the one that finds the blocks a patchwork is filled in: those blocks are found before the
steps that decide which of a fill's roads stay, so that a change to one road does not number every street of a patch anew.

The operators refine what fills laid. A road drawn by hand and the boundary are never removed, moved or reshaped, and a
node one of them reaches stays where it is; where an operator could only do its work by changing one, it says so --
unless it is told `Hand = true`, which `Realign`, `JunctionSpacing` and `JunctionRoom` may be: then it tidies roads drawn
by hand too, as each says below, and says each change it makes to one (`DCT5405`, `DCT5208`). Nothing drawn by hand is
ever left out, and the boundary never moves. An operator removes sub-edges and moves points, and nothing else. Every sub-edge and node that stays keeps its identity
wherever it moved: moved geometry is a value. A removed sub-edge is gone, with any node left with no road and any parent
edge left with no sub-edge, and their records leave the layout's identities. A node that roads leave keeps its identity,
and its `Parents` become those of the sub-edges still reaching it. A parent edge keeps the polyline it was laid with --
a sub-edge's `StartParam` and `EndParam` still say where along it the sub-edge lies -- while the sub-edge's points are
where the road now runs. Where an operator chooses which of two laid roads goes, the lower class goes first, then the
narrower carriageway -- so a way on foot gives way to a street of its rank, however long it runs -- then the shorter, then
the larger identity (`DreamCity.Layout.Pipeline.OfTwoRoadsOfOneRankTheNarrowerGivesWayBeforeTheShorter`).

| Operator | |
| --- | --- |
| `Fuse(Tolerance, MinAngle)` | `Tolerance`: road ends this near fuse, when the roads are fused, before any operator runs. `MinAngle` runs where `Fuse` stands: at every node, of two neighbouring roads leaving closer together than the angle, one a fill laid goes, until none are that close |
| `RemoveLeaves(MinLength, Recursive)` | each dead end a fill laid, walked back from its loose end through nodes where only it runs on, goes when it is shorter than `MinLength`, or whatever its length without one; `Recursive` goes round again until no dead end short enough is left |
| `Spanning(Keep)` | only a minimum spanning tree of the roads fills laid stays, grown by length from what is kept whole: roads drawn by hand, the boundary and the classes `Keep` names (one, or several in braces, `{ A, B }`). Every laid road that would close a loop goes, the longest first; a road on another layer than the ground joins nothing for it, so no laid road closes a loop through one |
| `Thin(Method = Gabriel)` | a road a fill laid goes when a node of its layer lies inside the circle its two ends are a diameter of, as PCGEx's Refine : Gabriel does; nodes on the circle, as at the corners of a square grid, do not count |
| `Straighten(MaxTurn = 10deg, Damping = 0.5)` | a node only laid roads reach, where one road or two run through turning less than `MaxTurn`, moves towards where they would be straight: onto the line between its neighbours along the one road, or where the lines of the two cross. `Damping` holds back that share of the move; no node moves more than a quarter of its shortest road |
| `Smooth(Iterations = 1, Strength = 0.5)` | each run of laid road between nodes where anything else meets is smoothed: every pass moves each point but the run's ends towards the middle of its neighbours by `Strength`, the nodes it passes through with it |
| `JunctionSpacing(Min, Hand = false)` | junctions -- three roads or more -- nearer each other along a road than `Min` are parted: of the side streets at either end, every road there but the one between them and the one carrying it straight on, one a fill laid goes, until no two are that near -- but one shorter than `Min` to a corner where only the fill's own roads meet is drawn in, the corner brought on to the road, or, where that would make a junction of more than `MaxDegree` roads, left out with the corner drawn back out of the road's room (below). Told `Hand`, where none is a fill's, one junction slides along the road carrying it straight on until they are `Min` apart: the lesser -- of the lower class of roads crossing it, then of the larger identity -- else the other, where the road on beyond keeps `Min` to a junction at its far end, or a metre to a bend or a dead end; every other road there moves with it for the first 20 m and curves back onto where it ran by 40 m (45% of it at most), so it meets the junction as it did. A slide that would make a road cross another is not made |
| `Realign(MinAngle = 30deg, Reach = 30m, Hand = false)` | at every node, of two neighbouring roads leaving less than `MinAngle` apart, one a fill laid is bent over its first `Reach` (45% of it at most) to leave at `MinAngle` from the other, or halfway to its neighbour on the far side if that is nearer: straight along its new way for a third of `Reach`, then curving back onto where it ran. Its nodes stay; each end of a road is bent once. Told `Hand`, of two roads drawn by hand the lower class, then the narrower, then the shorter, is bent so too, and `Fuse`'s `MinAngle` before it leaves two drawn too close to it rather than say so |
| `Conform(MinAngle = 40deg, MaxTurn = 10deg, Reach = 30m, Clearance = 8m, Stub = 8m)` | at every node, of two neighbouring roads leaving less than `MinAngle` apart -- each measured towards where it runs `Reach` along, where a street runs once its junction has had its room -- one a fill laid is bent to run straight for `Reach` at `MinAngle` from the other and then curve back onto where it ran, a bend of `Reach` over 0.6 in all that takes 45% of the road at most, when that takes a turn of `MaxTurn` at most, the far side has the room and the bend crosses nothing; otherwise it is left out, and with it every dead end a fill laid that leaves, however long. A road a fill laid that runs nearly parallel -- within `MinAngle` less `MaxTurn` -- to a road drawn by hand for 20 m or more, nearer than their two surfaces and `Clearance` more, goes as well -- though not where it comes near only that road's end, at a node the two meet at, as they leave it: how two roads leave a node is the first half's to settle, and two leaving it nearly opposite run alongside nothing (`DreamCity.Layout.Pipeline.ConformKeepsARoadLeavingTheEndOfAHandDrawnRoadNearlyOppositeIt`) -- and so does a dead end a fill laid that runs so along another road a fill laid for 20 m or more, their surfaces meeting -- where two fills' streets come together and neither crosses nor joins the other; `Clearance = 0m` leaves such roads. A dead end a fill laid shorter than `Stub`, a stub left past a crossing, goes too; `Stub = 0m` leaves them. Two roads drawn by hand are left as they are drawn |
| `JunctionRoom(Slack = 10cm, Hand = false)` | junctions that need more of the road between them than it has, by more than `Slack`, and may not be merged (`Roads.md`) are parted: the road between them goes if a fill laid it, else the road a fill laid at one of them that asks most of it -- the lowest class, the one meeting the road between them at the sharpest angle, the shorter, the larger identity -- with every dead end a fill laid that leaves; again until no pair is left. So too two roads ending on the town's edge, where no junction is shaped nor merged, nearer than they take of it: each its half width and sidewalk over the sine of the angle it meets the edge at, where it leans toward the other, else its half width and sidewalk (`DreamCity.Layout.Pipeline.TwoRoadsEndingOnTheTownsEdgeArePartedWhereNearerThanTheyTakeOfIt`). Roads drawn by hand are never named. Told `Hand`, a pair that leaving out no road parts -- once the junctions are merged, aimed and shaped -- is parted by sliding one of them along the road through it, as `JunctionSpacing` slides, as far as they overlap and `Slack`, where the road on beyond keeps what its own junctions ask of it; a junction once a round, the streets shaped again after |


`Straighten`, `Smooth` and `Realign` never make a road cross another: a node, a run or a bend whose move would is left
where it was (a bend is tried at half its turn first), and said. Merging near junctions gathers roads that met apart,
so when it merges any, `MinAngle`, `Realign` and `Conform` run once more on what it made. It merges across a road too:
where the streets of the blocks either side of an arterial end on it a few metres apart, the two T junctions become one
crossing, the streets aligned, at their middle (a merged junction stands at the centroid of its highest-class sites,
`Roads.md`) -- so each street's end moves half the way to the other's, and where a district's street ends there turns on
whether and where the district across the road has one. A change to one side's streets moves the other's at such a
crossing: the blocks with a corner there, and, the street there now running another way, those at the junction at its
other end where that is shaped otherwise for it -- and only those (`DreamCity.City.ALandmarkStandsOnItsOwnGround`). Where the
design says little, these are the readings chosen, each the one that changes least:

- `MinAngle` leaves a road out rather than merging the two: merging would make one road of two identities.
- `MinLength` is the length below which a dead end goes, as the design's example `RemoveLeaves(MinLength = 40m)` keeps
  longer cul-de-sacs; a dead end is measured from its loose end to where it meets more than one road.
- `Spanning` keeps what is kept whole joined first, so the tree a grid becomes hangs off the roads round the block, as
  cul-de-sacs.
- `Straighten` moves nodes, never the points between them; a sub-edge's points follow its ends in proportion to how far
  along it they lie.
- `JunctionSpacing` leaves a side street out rather than moving or merging the junctions: a moved junction drags every
  road there with it, and a merged one is a new junction. Only told `Hand`, and only where no side street is a fill's, does it
  move one. Junction merging (`Roads.md`) still merges what overlaps. But a side street a fill laid shorter than `Min`
  whose far end is only where the fill's own roads meet -- nothing drawn by hand there, none running back to the junction
  it leaves -- is drawn in rather than left out: its far end brought to its near one, the roads there with it, so that
  none of them is left ending where it began, a hand's breadth beside the road the junctions crowd, in its carriageway
  (`DCT5209`). Where that would make a junction of more roads than a merge may (`MaxDegree`, 5), it is left out, and the
  corner it leaves, where it lies within the room two roads need side by side of the road it met -- each one's half width
  and sidewalk -- is drawn back square from that road out of it: what ends or meets there does so clear of its
  carriageway (`DreamCity.Layout.Pipeline.JunctionSpacingDrawsInAShortSideStreetToTheFillsOwnCorner`).
- `Conform` bends a road only as far as its junction reaches. A junction is shaped for the way a road goes where its cut ends
  (`Roads.md`), so a bend that curved back before that would leave the angle where it was; a road too short to spare the
  bend goes instead, as does one the bend would put across another. Where a grid is laid in a sector between two rings and two
  radials, the streets that meet a radial at 30 degrees and those that run along an arc near their ends are what it takes away.
  Of two a fill laid that leave a node too close, one that runs on through the node -- the road the other meets there, a
  patch's border its streets end on -- stays, however short its stretch to the next junction: the other, which ends there,
  is bent or left out, and the border is never cut where a street meets it
  (`DreamCity.Layout.Pipeline.ConformBendsTheRoadEndingAtAJunctionNotThePieceOfTheRoadItMeets`).
- `JunctionRoom` leaves merging the first remedy: a pair the planner would merge is not parted. What is parted is what merging
  refuses -- too many roads, two roads leaving together, too far apart -- and the planner's view is only the first of two:
  once the junctions are merged, aimed and shaped, the streets that still overlap name the roads to go in the same way, and
  the merging and shaping are done again, three rounds at most. What a junction asks of a road, `DreamCity::JunctionAsks`
  of one made and `DreamCity::JunctionNeed` of one not yet made -- a road of a class meeting another at an angle -- is the
  measure both use: two junctions a metre farther apart than both ask are left as they are, a metre nearer are parted
  (`DreamCity.Layout.Pipeline.TwoJunctionsArePartedWhereNearerThanTheirNeedsAndNoFarther`).

## Blocks

The faces of the ground layer's graph, from PCGEx's cluster-free planar face enumerator, the outsides left out
(blocks wind one way, outsides the other; see `PCGEx.md`). A sub-edge with the block on both sides -- a dead end,
a road lying loose inside -- is a spike, not boundary. A component lying loose inside a face is merged into the
innermost that holds it: its outline becomes a hole whose roads are boundary. Faces outside every `Boundary` road are
not blocks, and neither is a face that is mostly water or wall, its holes left out: the land inside a shore, or
between a wall's outer faces (wound counter-clockwise) and the inner faces they hold (clockwise).

## Identities as implemented

Every recipe hashes fields only and leaves `FDreamCityIdBuilder`'s parent slot empty, as the pinned parent-edge
recipe does; the sidecar's `parent` is the thing an identity belongs to, recorded beside the recipe.

| Thing | Recipe | Notes |
| --- | --- | --- |
| Source | `source(guid)` | |
| Parent edge | `edge(source)` | |
| Node, road end | `node(edge, "start" \| "end")` | also a closed road's lone node |
| Node, two parent edges | `node(smaller, larger, k)` | k counts that pair's crossings along the smaller |
| Node, three or more | `node({edges})` | k appended when two junctions share the set, counted along the smallest |
| Node, road crossing itself | `node(edge, edge, k)` | |
| Sub-edge | `edge(parent edge, smaller node, larger node)` | k appended when one parent edge has two sub-edges between the same nodes (a closed road met twice), counted along it |
| Block | `face({boundary parent edges})` | spikes left out, holes' roads in; where blocks share a set, each one's corners go in too -- where its boundary turns from one parent edge to another, each as the set of its own parent edges meeting there and how many nodes where they all meet come before it along the smallest of them -- which no move of a road that keeps which roads meet changes, nor a road from beyond ending at a corner, nor a change at another block of the set; only where two share the corners as well is k appended, by centroid quantised to 1 m: position-anchored, `DCT5105` |
| Landmark lot | `lot("landmark", name)` | a plot drawn in the level (`City.md`, Plots) is named `Plot-<its PlotId>`, so that moving or reshaping it keeps its lot |
| Lot | `lot(face, frontage edge, k)` | frontage edge = the smallest street the lot faces; k counts along it in its direction |
| Inner lot | `lot(face, "inner", k)` | k by centroid quantised to 1 m: position-anchored |
| Part of a block taken whole | `lot(face, "whole", frontage edge, k)`, or `lot(face, "whole", "inner", k)` facing no street | a block reserved for one grammar, or a field: never the identity of a lot the block cut into lots would have, so that what was said of one -- a claim, an override -- does not fall on the park or the field made of it |
| Shared wall | `party(smaller lot, larger lot, k)` | k counts the pair's walls along the smaller lot from its `Polygon[0]` |
| Yard | `lot(lot, "yard", cell, k)`, `lot(lot, "yard", "whole")` | laid once the buildings have grown (`City.md`, Yards): the cell round its building, k along it |
| Way out's ground | `lot(point, "way")` | the point its building's grammar marked; k appended for a second piece |
| Block's open land | `lot(face, "open land", k)` | k by centroid quantised to 1 m: position-anchored |
| Street | `street(anchor)` | the parent edge the street is known by: its road drawn by hand, else the smallest of its fill's parent edges ([Named streets](#named-streets)) |

Identities shared by two things are an error, `DCT5103`, with both recipes: a road copied with its source GUID is
the usual cause. Lot seeds are `SeedFor(SeedRoot(city, seed), lot)`; nothing else in the layout reads the seed.

### A nudged input

The same input gives the same layout to the bit; a nudged one should give the same identities. `DreamCity.*.Perturbation.*`
lays a layout out again with every point drawn by hand moved by the last bit of each coordinate, and again by a tenth of a
millimetre, each its own way, and compares:

- The network and the blocks keep every identity, and the lots kept draw the same grammars.
- Moved by its last bits, a layout is the same lot for lot: no lot comes, goes, moves or gains a corner.
- Moved by a tenth of a millimetre, a real move, few lots come or go: a frontage a hair longer or shorter leaves room for a
  lot more or less, and a scrap can tip over a threshold. One way of moving is one draw of which thresholds tip, so it is
  tried eight ways and held on average: the test town (`MixedInput`) loses or gains some 2 of its 170 lots, the library's
  island some 6 of its 320, its nodes within half a centimetre -- their ceilings 2% and 3%, so that worse shows.

The last bits never reach a decision because nothing that decides reads them:

- Every boolean -- union, difference, intersection, offset, the buffer that gives a road its surface -- works on one grid
  for the whole world, some 2.4e-7 cm fine, and what it gives back is rounded to a millionth of a centimetre, corners
  closer than a micron one corner. A point moved by its last bits snaps where it did. (Each boolean on a grid of its own,
  scaled to what it was given, moved every corner it made whenever any input moved at all, by its own last bits; a slit
  left where two surfaces touch, or not, then parted a frontage in two and drew every lot after it again.)
- A junction's rounded corners have their points at bearings fixed for every arc, a quarter turn in equal steps, not
  counted out from where the arc begins: an arc a hair longer gains or loses a point at its end and keeps the rest.
- While a block is cut, a lot is judged -- the streets it faces, where along them, which of its edges hold a pole -- by its
  outline, its ring less corners closer than a centimetre or that hardly turn: an edge a few millimetres long that a boolean
  leaves or not as a point moves by a hair does not change what a lot faces, nor its name.
- Once the lots are cut they are one mesh with the land among them (Lots, below): scraps are taken largest first, then by
  where they lie, and where the mesh makes two corners one, or takes out one that hardly turns, which goes by where they
  stand -- never by the order a boolean listed them.
- A ring of land along one street all the way round -- round a road lying loose in its block -- is opened across from the
  street's start, where the line through it crosses the ring, not at whichever of the corners round that start a boolean
  listed first.

A city is laid out from its points to a micron (`DreamCity::BuildCity`): every point its roads, waters, walls, areas,
lines, landmarks, decks and rails are drawn with is rounded to a ten-thousandth of a centimetre first. A river's shore is
its line buffered once, out to its bank, so its rounded end is the same however its points fall -- the water's outline
offset again by the bank turned each step of the round into a corner of its own, which moved the shore's straight side,
and the junctions of the roads crossing it, by centimetres.

### Named streets

A name belongs to a street, not to a road: `FDreamCityLayout::NamedStreets`, made from the network once everything else is
laid out and read by nothing in the layout but the doors' addresses (`DreamCity::NamedStreets::Chain`,
`DreamCityNamedStreets.h`; City.md, Addresses).

- A road drawn by hand is a street of its own, however many districts it crosses, and so is a closed road a fill laid.
- The roads the fills laid run on into one another where they meet end to end at a junction: the two of one class, each the
  straightest way on for the other, turning no more than 30 degrees; of two ways on as straight, the one of the smaller parent
  edge. A grid's line across its blocks is one street, across the road between them too; a fill's road going on from the end
  of one drawn by hand is a street of its own.
- A street starts at whichever of its ends is nearer the city's origin -- or the point its city numbers its streets from,
  `AddressFrom` -- a closed one at its anchor's start, and lists its parent edges in order from there, with the way it runs
  along each. Which end it starts at changes no identity; its doors are numbered from there.

A street's identity is its anchor's: `street(the parent edge)` of its road drawn by hand, else of the smallest of its parent
edges. Moving a road or reshaping it, adding a dead end or another street, keeps every street
(`DreamCity.NamedStreets.MovingADrawnRoadOrAddingADeadEndKeepsEveryStreetsIdentity`); a road cutting a block in two lays its
fill again, and the streets laid there may be new. Nudged by its last bits or a tenth of a millimetre, a layout keeps every
street and its parent edges (`DreamCity.Layout.Perturbation.*`, `DreamCity.City.Perturbation.*`). Chaining changes nothing of
what it reads: the lots, roads, nodes and blocks of the library's cities and the test town are what they were
(`DreamCity.NamedStreets.ChainingChangesNoIdentityOfTheLayout`, which a change meaning to move them updates in the same
commit, saying why).

The layout names no street. A project's build names them once it is laid out, from what the city writes and its names
tables (City.md, Streets and names); a road drawn by hand with a `Title` is named so, whether or not the city names a table.
Names are values: nudged, the island keeps every street's name too (`DreamCity.City.Perturbation.*`, its streets named from
a table of the test's own). So are its doors' addresses, made once its doors meet their streets (City.md, Addresses): nudged
by its last bits it keeps every one, and by a tenth of a millimetre all but the few beside a lot come or gone.

## Lots

The buildable land of a block is the block less every road surface reaching into it. With shaped streets (the
default, see [Roads.md](Roads.md)) those are the streets' own -- carriageways, sidewalks, junction faces and the
sidewalks round their corners -- so lots end on the street lines and meet at their square corners; without, each
road's surface is half its width plus its sidewalk, round at ends and joins. A junction where a dead end in the
block meets a street is left to the dead end: the street's corridor stands in for it while the lots are cut, and
the dead end carves its surface and its junction's out of them afterwards, so the lots keep their identities. Its
edges along a street are frontage, grouped into runs by parent edge and
cut where they turn more than 40 degrees. Runs are claimed in order of their parent edges' identities, so a corner
goes to the smaller street, the one the corner lot is named after. Each run is walked in its parent edge's
direction over the stretches still unclaimed, cutting lots:

| `FDreamCityLotRules` | Meaning |
| --- | --- |
| `FrontageMin`, `FrontageMax`, `FrontageSkew` | a lot's frontage: Min + (Max - Min) * u^Skew |
| `Wide`, `WideFactor` | the chance a lot is wide, and how much wider |
| `MaxDepth` | how deep a lot reaches; deeper land becomes inner lots (0: no limit) |
| `Angle` | each cut leans off the street's normal by up to this, degrees |
| `MinArea` | smaller pieces are not lots: they join the lot beside them, or stay open ground |
| `MaxArea` | larger lots are halved, and their halves again (0: no limit) |
| `Inner` | land no frontage reaches: `Lots` (inner lots), `Courtyard` (open ground) or `Merge` (the lots around it grow into it) |
| `Flag` | the width of the pole an inner lot may reach a street through (0: none) |
| `MinWidth` | a lot no wider than this -- the largest circle in it -- joins the lot beside it, or stays open ground (0: none) |
| `Notch` | steps and notches smaller than this in a footprint are folded away (0: none) |
| `MinCorner` | a corner sharper than this has its tip cut off, degrees (0: none) |
| `bPartyWalls` | lots build against each other: edges between them are shared walls |
| `District` | copied onto every lot |
| `bWhole` | the block is not cut: each part of its buildable land is one lot, as for a block reserved whole |

Every block may have rules of its own: `SubdivideBlocks` and `BuildLayout` take one set per block, which zoning
chooses by district.

Each lot draws its frontage, wide roll and cut angle, in that order, from a stream seeded by its own identity
alone, so neither the city seed nor any other lot moves it. A stretch runs only as far as the land behind it is
`MinWidth` deep: where the land grows thinner on to an end of it -- a street opposite coming within `MinWidth` of the
frontage, as a loop lane's turn can, or a tip of the land sharper than `MinCorner` -- that end is drawn in to where the land
is still that deep, and the lot there ends square on it; within a corner of the land `MinCorner` or wider the land is thin
by the corner alone, and the corner lot takes it. A lot run on into such land ends in a tail no building fills, and its
depth, taken in the middle of its frontage, is taken where the street opposite is near
(`DreamCity.Lots.ALotRunsAlongItsStreetOnlyWhereTheLandBehindItIsDeepEnoughToBuildOn`). A stretch with no land that deep
behind it anywhere is cut as it is. A stretch's last lot takes what is left when less
than half a minimum frontage would remain. A cut between two lots that would land, short of its depth, on land a lot
already took -- or on the buildable land's edge -- within `Notch` of a corner of it that turns by 5 degrees or more, is
turned onto that corner, by 15 degrees at most and where it reaches that corner before anything else of that land: the two
cuts meet at one point, and leave no short wall between two corners where three lots meet, which tidying could never fold
(`DreamCity.Lots.Quality.NoMoreShortStepsAreLeftBetweenLotsThanToday`). The next lot starts along the turned cut; no lot's
frontage or draw changes. It is not turned where that would make a corner either side of it there sharper than `MinCorner`
(or than the cut as drawn makes), make this lot or the next one thinner while it is within a metre of `MinWidth`, or take a
lot away or make one, of the two: lots are counted along their street, and one more or less would name every lot after it
otherwise. A cut that would land sharper than `MinCorner` -- leaving a tip that tidying cuts off across and leaves open
between the lots -- turns, by the same rules, to land at `MinCorner`, or onto such a corner where the corners it makes there
are no sharper than `MinCorner`, whichever turns it less; one it cannot turn so far is left to tidying. Where another street lies across less than two lots deep and the
land between is unclaimed, a lot takes half of it, so lots on opposite streets meet back to back; land backing
onto the boundary or open ground is taken whole. What no frontage reaches, less its arms narrower than `MinWidth`
-- such as the strip a building drawn by hand leaves between its front and the street -- which stay open ground,
is, where at least `MinArea`, inner lots; or, with `Inner = Courtyard`, stays open ground; or, with `Inner = Merge`, is taken by the lots around it
once every frontage is cut, each growing deeper along its own cell -- to the middle of the block where a street
lies opposite -- what is still left joining a lot as a scrap would (below).

A lot larger than `MaxArea` is cut in two across the longer side of its smallest bounding rectangle, through its
middle, and each half again, at most four times over, while both halves keep `MinArea`. A half that faces no street
is an inner lot. Identities follow as for any lot: halves along a street take the ordinals along it, the others
inner identities.

With `Flag`, an inner lot facing no street takes a pole that wide from a frontage lot beside it: along one end of that
lot's street edge, from the street until it opens onto the inner lot, the shortest such pole of all the lots around
it, as long as what is left of the frontage lot stays whole and at least `MinArea`. The inner lot keeps its identity,
faces the street through its pole (its `frontage` is the pole's width) and has `flag` set.

Dead ends and loose roads in a block do not re-cut it: they are carved
out of the lots they cross, which keep their identities (a lot carved away entirely is gone). So is the ground under a
raised road: a road on a layer above the ground that reaches into the block keeps its deck, sidewalks included, and its
class's clearance either side of it (3 m unless the class says) open, for its piers (`Roads.md`, A raised road's structure). The lots are cut as if it were not there
and what it keeps open is carved out of them afterwards, a lot cut apart keeping its larger part; a sunken road keeps
nothing open. A raised road or rail line whose class passes through buildings keeps nothing open either: the lots it lies
in are cut, at that ground, into the pieces of their buildings beside it and under it (`City.md`, Ways through buildings),
each piece under it frozen against tidying. What is left of the
block once the shaped streets and the lots are taken -- a stretch too short for a lot, a piece a dead end cut off, a
corner -- joins the lot it shares the most boundary with when that lot stays at least 85% of its convex hull; the lot
keeps its identity. One with a lot across every edge that no lot takes so is shared among them: each lot round it, the
one sharing the most first, takes its own column of it -- cut off along the two edges of the lot that leave its boundary
with the scrap, carried on across it -- where the lot's shape is no worse for it (as for a hairline, below); a piece left
between two lots that meet at a corner of it without a boundary between them is cut across that corner's bisector, each
part to a lot beside it. A strip left between the backs of two rows of lots goes so to the lots behind which it lies
(`DreamCity.Lots.AStripLeftBetweenTwoRowsOfLotsGoesToTheLotsBehindWhichItLies`). What no lot takes stays open ground.

Once the lots are cut and carved, they and the land among them no lot holds are one mesh (`FDreamCityLotMesh`): every
corner once, every boundary once, corners closer than a centimetre one corner, and a corner that near another's edge on it
-- lots grown each its own way into the land behind them can meet a hair apart. From then on nothing is done to one lot
alone: what joins a scrap or a sliver to a lot, straightens a boundary or trims a tip changes the mesh, so whatever lies on
either side changes with it, and the lots meet edge to edge, to the last bit, with no slit between them. A ring that the
mesh makes come by a corner twice -- two of its corners a centimetre apart made one -- keeps its larger loop; another, under a
quarter of a square metre with a lot across every edge, is a hairline, no land anyone cut, and it joins a lot beside it, the
one it shares the most boundary with first, however little, whose shape is no worse for it: as near its convex hull as a
scrap's lot keeps, or as it was; no corner sharper than `MinCorner`, or than its own sharpest; no notch or step it did not have,
edge by edge (`DreamCity.Lots.Quality.AHairlineOfLandBetweenLotsGoesToALotBesideIt`). A lot's neighbour
across an edge is the region of the mesh across it. The land no lot holds once they are finished is kept as the mesh has
it (`FDreamCityLayout::OpenLand`, each block's from its westmost corner): a ring each, and across each of its edges what a
lot's edge there would face -- a lot, a street, open public ground, or nothing. Land too small or too narrow for a lot or a
yard is a gap between lots (`FDreamCityOpenLand::Why`, `EDreamCityOpenLandWhy::Gap`): with lots all round it, under 20 m² or
2 m across somewhere; or under 2 m across with two lots or more along six tenths of its edges at least, open at an end -- the
gap between two houses onto their street. Each lot's edge along a gap is tagged `gap` (`DreamCity::LotEdgeTags::Gap`), so
its building builds a blind wall of its own there (`edge.gap`; Grammar.md), and the yards dress the gap as one (`City.md`,
Yards) (`DreamCity.Lots.AGapLeftBetweenLotsIsMarkedOnTheLandAndOnTheLotsBesideIt`). Marking them moves no lot and changes no
identity. It changes nothing of the lots; the yards are laid on it, with the yard grammar zoning chose for its block
(`FDreamCityOpenLand::Yard`; `City.md`, Yards), and the asset does not keep it. Nor does it keep each block inside its street lines (`FDreamCityLayout::BlockLand`): the block's land less
what its streets and dead ends, and their junctions, pave and walk on as they are shaped -- what the mesh was built from, before
anything was kept out of it -- less the footprints of the landmarks standing in it, where the open public ground in the
block is dressed (`City.md`, Dressing open ground).

A block's lots are then tidied, so that none is a shape no one would build on. A lot no wider than `MinWidth` -- the diameter of the largest circle that fits in it, so a strip is thin however
long it is, and a lot with a thin tail is as wide as its body -- joins a lot beside it, the thinnest first: of the lots
it is wide enough with, joined, one on its own street if there is one, then the one it shares the longest boundary
with. With none to join it stays open ground, as a scrap does.

What the boundaries between lots do is then straightened where it is too small to mean anything: a run of up to eight
corners that a straight edge between its ends stays within `Notch` of -- a step, a jag, a hook where a cut meets a
street -- or that bays or bulges no wider than `Notch` (and no more than six notches square) is replaced by that edge,
the same for both lots, so they still meet along it. One gains the land the other gives up, and a lot just wide enough
does not give up land that would make it thin: one less wide than `MinWidth` and the run's depth gives land up only to fold
away a notch of its own -- a wall shorter than `Notch` that turns at both ends by 5 degrees or more, into the lot at one --
and only where what the fold leaves it is still `MinWidth` wide, so a bulge at its wide end, or beside its narrowest, is
folded; a square corner, a notch only of the lot beside it, it keeps
(`DreamCity.Lots.Tidy.ALotGivesUpABulgeWhenWhatIsLeftIsWideEnough`). A run that is straight to a centimetre is left alone. A boundary ends
at every corner where a third lot, a street or open ground meets it, and those corners never move; nor does an edge
along a street, a shore or a boundary, nor one along open public ground or land kept clear, nor a flag lot or any
boundary it has. An edge of a lot against open ground only gives land up, never takes it. Last, a
corner sharper than `MinCorner` has its tip cut off across, about 2 m wide, and the land goes to open ground -- save a
spike too short for that, cut off whole to the corners beside its tip, that runs in between other lots, a lot across every
edge of it and a street reached at its point alone: that is the land between them, and it joins the lot sharing the most of
it, half a metre at least, where that lot keeps a shape a building fits -- no less of its convex hull than a scrap's lot
keeps, no corner sharper than `MinCorner`, no notch it did not have -- so two neighbours share the wall between them rather
than each build one beside a sliver no one holds
(`DreamCity.Lots.Tidy.ATipCutOffBetweenTwoLotsGoesToTheOneSharingTheMostOfIt`); where a tip was cut, the boundaries are
straightened once more, for the cut meets the edges either side a reach along them, and what
it leaves of one another lot shares can be a wall too short to mean anything that turns at once where the boundary runs on
(`DreamCityLotTidy::Tidy`; `DreamCity.Lots.Tidy.TheStepACutAcrossATipLeavesIsFoldedAway`). The tidying
never moves two lots apart or over each other, and a block of plain rectangular lots has nothing for it to do.

Identities are not touched. A lot a sliver joins keeps its identity, and so does a lot whose boundaries are
straightened or whose tip is trimmed; the sliver's own identity goes, its ordinal is not used again, and the lots after
it keep theirs, so a street's ordinals have a gap. A sliver that becomes wide enough again, because a road moved,
comes back as the lot it was. The defaults are on: `MinWidth` is 4 m, or a quarter of the narrowest frontage where a
district's `subdivide` gives one and that is more, `Notch` is 2 m and `MinCorner` is 30 degrees. A block reserved
whole is not tidied.

`DreamCity.Lots.Quality.*` holds the test town and the library's island and medieval town to what their cuts are like
today -- how many lots are thinner than 4 m, have a notch or a step, or a corner under 30 degrees, and how much of their
blocks lots cover -- as the worst they may be: a change to how blocks are cut that makes worse lots shows, and one that
makes better lowers the bar.

Every lot is wound counter-clockwise from the start of its front anchor edge; edges are `Front` (a street, its
parent edge as neighbour; or open public ground, [below](#open-ground)), `Party` or `Side` / `Back` towards another lot
(the neighbour), or `Side` / `Back` with nothing across (tagged `boundary` along the city boundary, `wall` along a town
wall). Values: `area`, `frontage` (along the frontage edge),
`depth` (from the anchor edge's line), `corner` (two or more streets), and `clearance` under an elevated road: the
height of its centreline above the lot's base, where lowest -- written for a lot a deck lies over, which no lot the block
is cut into does, since the ground under a deck is kept open, but a landmark, standing where it is put, may. `ResolvePartyTops` sets each shared wall's vertical
overlap after heights and ground elevations are written: from the higher lot base to the lower roof, with
`PartyBottom` and `PartyTop` measured above each lot's own base. Buildings whose height ranges do not overlap share
no wall. Both sides carry the wall's seed, `SeedFor(SeedRoot, party)`, independently of its owner.

### Open ground

A lot faces open public ground as it faces a street. Its edges along the ground are `Front`, so a grammar puts its
shopfronts and windows there; they name no road (`Neighbor` is invalid, there is none) and carry the tags `open` and the
kind of ground -- `plaza`, `park` or `water` -- which a grammar reads as `edge.open`, `edge.plaza`, `edge.park` and
`edge.water`: a grammar that wants a blank wall to a plaza says so by testing it. These grounds are open:

| Ground | Kind | Where it comes from |
| --- | --- | --- |
| The ground a landmark keeps clear by its `Setback` (`City.md`) | `plaza` | `FDreamCityLotRules::OpenGround`, a ring of land no lot takes; the lots round it face it |
| A river's or a lake's shore, its bank a promenade | `water` | the shore is a parent edge of kind `Water`; the edge is tagged `boundary` as well, as it was |
| A block reserved as a plaza, a square or a park (`City.md`) | `plaza`, `park` | the block's lots are across a street from it, so their fronts on that street keep the street as their neighbour and gain the tags (`FDreamCityLotRules::OpenAcross`, by the street's sub-edge) |

Nothing else is open. The city boundary and a town wall have nothing to face, back alleys stay the lots' backs, the
courtyard a block leaves with `Inner = Courtyard` is the block's own and shut in by its lots, and a shared wall between
two lots stays a shared wall. A landmark's own lot is not changed: its fronts are the roads within its setback.

Which lots exist, and their identities, do not depend on whether the ground is open; only categories, tags, the front
anchor and `frontage` do. A lot that faces no street starts at the longest run of edges that face open ground, as another
lot starts at its longest run along its street, and its `frontage` is the length of those edges -- it is a lot with no
frontage edge, so it has no front to be named after. A lot with a street keeps starting at its street and its `frontage`
along it: the ground it also faces is a front, not frontage.

Every boolean snaps to one grid for the whole world (see `DreamCityGeometry::Difference`), so lots cut from one another
share their corners and edges exactly. A lot's ring keeps every corner the booleans made, but a hair -- out from a corner and
back less than a centimetre beside itself, which covers no land; what makes corners one or takes out those that hardly
turn is done once the lots are cut, on the mesh of them all.

## Diagnostics

Each names the identities it is about; a project compile says it at the `.dct` statement making the first of them
that the file makes (`Project.md`, Compiling).

| Code | Severity | |
| --- | --- | --- |
| `DCT5101` | Warning | roads overlap; one drawn by hand keeps the stretch from one a fill laid, else the smaller parent edge |
| `DCT5102` | Error | a fused edge lies on no authored segment and was left out |
| `DCT5103` | Error | two things share an identity |
| `DCT5104` | Error | a road with too few points was left out |
| `DCT5105` | Info | blocks share their parent edges and their corners, and are told apart by position |
| `DCT5401` | Warning | roads drawn by hand leave a node closer together than `Fuse`'s `MinAngle`, and are left as drawn |
| `DCT5402` | Warning | junctions are nearer each other than `JunctionSpacing`'s `Min`, and no side street a fill laid is there to leave out -- nor, told `Hand`, room to slide either |
| `DCT5403` | Warning | `Straighten`, `Smooth` or `Realign` left a node, a run or a road where it was: moving it would have made a road cross another |
| `DCT5404` | Warning | roads drawn by hand leave a node closer together than `Realign`'s `MinAngle`, and are left as drawn |
| `DCT5405` | Info | `Realign`, told `Hand`, bent a road drawn by hand |
| `DCT5901` | Error | Path : To Clusters did not finish or gave back something unreadable |
