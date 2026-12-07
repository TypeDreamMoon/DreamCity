# Roads and junctions

How the paved part of the city is shaped: which near junctions become one, what each junction's face looks
like, and the surface of each road between two junctions. All three are pure functions in
`DreamCityElements`; the layout feeds them, and nothing about them depends on PCG.

Left and right are a driver's in Unreal's world (a road along +X has +Y on its right); counter-clockwise is a
positive signed area in X/Y terms. See [Architecture.md](Architecture.md).

## Merging near junctions -- `PlanJunctionMerges`

Two junctions overlap when the faces they need, plus their crossings, do not fit on the road between them.
The planner merges them where that gives a sane junction and reports the rest; rewriting the graph is the
layout's job.

- Candidates are ranked by the merged junction's number of roads (fewest first), then by overlap (worst
  first), then by identity -- so two branches 14 m apart become one cross before either swallows a crossing
  further on.
- A merge is refused when the result has more than `MaxDegree` roads (5), two roads leaving within
  `MinLegAngle` (12°), or the sites are further apart than `MaxMergeDistance` (35 m). Two roads that each run in
  one straight stretch to one other junction leave together whichever way they leave as they stand: a merge moves
  only a road's ends, so both would run straight between the same two junctions, one on the other, and that merge
  is refused as two roads leaving together (`FDreamCityJunctionSite::LegStraight`;
  `DreamCity.Junctions.Merging.NoMergeLaysTwoStraightRoadsOnEachOther`). The layout's `JunctionRoom` parts such a
  pair as it parts any the planner refuses.
- A merged junction stands at the centroid of its highest-class sites; an arterial's junction is never dragged
  towards a side street. Moved sites re-aim their roads at where they lead.
- After each merge everything is re-shaped and looked at again, until nothing overlaps or nothing more may
  merge. What still overlaps comes back as a conflict with its reason.

`MergeNearJunctions` applies the plan to a network, and the layout does so before shaping its streets
(`bMergeJunctions`). Every node is a site and every road between two nodes a link, except at a node on the city
boundary, where a road meets the edge of the land, at a road's loose end, which asks nothing of the road: a
junction near it is simply cut there, and at a node where a road of another layer joins one nearer the ground
(`Layout.md`, The network), which stays where the join is made. A site ranks by its roads' class, then by how many roads meet there, so a
merged junction stands where the most important roads crossed. Each group becomes one node at its centre,
`H(Node, {every parent edge meeting there})`, and where two groups are of the same roads -- a road crossing another
twice, each crossing merged with a node beside it -- an ordinal follows, in the order of the smallest node each was merged
from; the roads between its members go, and the roads that reached them now end at it, renamed by their new ends. Overlaps that may not be merged are `DCT5207`.

## Shaping a junction -- `ShapeJunction`

A node and the roads leaving it (direction, half widths, sidewalks, corner radius, crossing depth, and how far
the road runs before the next junction's share) go in.

- The face follows the kerbs, never a hull. Where two roads converge, the corner is a fillet of the smaller
  of their radii; where they turn away from each other by more than a straight line, the kerb wraps round
  the node; where they carry straight on, it runs straight. Two roads closer than `AcuteAngle` (30 degrees) are an
  acute approach, a Y: the nose between them is rounded at `NoseRadius` (50 cm) at most, since a fillet's tangents
  run out as 1 / tan(half the angle) and the roads' own radius would push the junction far down both. From there to
  twice the acute angle the radius grows evenly to the roads' own, so no junction leaps down its roads as two of them
  part a degree wider: at 31 degrees two arterials' 9 m fillets would add 30 m to each.
- Each road is cut as far out as both its corners' kerbs need: the fillet's tangent point. A cut that needs
  more road than there is, less the crossing, is clamped and reported.
- Behind each kerb runs the street line, where the lots begin: the roads' kerbs pushed out by their sidewalks,
  meeting at a square corner, as property lines usually do, unless `StreetCornerRadius` rounds it. Where a round
  kerb bulges past that corner -- a narrow sidewalk -- the line follows the kerb's curve a sidewalk's width out.
  Only where the kerbs themselves meet beyond the cuts does it run straight across from one cut to the other.
- Degree two: carrying straight on at the same width needs no face; a width change tapers over `TaperRatio`
  times the change. A dead end needs none.
- **Ramps on a freeway** (`bMerge`). Where two freeway legs (`FDreamCityJunctionLeg::bControlled`) carry straight on and
  every other leg -- one or two, a ramp merging on or leaving, one each side as a diamond's and a cloverleaf's do -- meets
  one of them closer than `AcuteAngle`, the node is no junction: the freeway is cut at the node and runs on with no face,
  and each ramp is cut at its nose, where its kerb nearer the freeway meets the freeway's kerb: (the freeway's half
  width there + the ramp's half width × the cosine of the angle) / its sine, 53 m out for a 5.5 m ramp at 15 degrees to
  a 22 m freeway. Its taper paves what lies outside the freeway's kerb from the nose on past the node, as a lane of its
  own as wide as the ramp, `AuxiliaryLength` (60 m) along the freeway, then easing into its kerb over `AuxiliaryTaper`
  (30 m) -- the lane a ramp merging on speeds up in, or one leaving slows down in (`FDreamCityJunction::Tapers`); where
  the freeway beyond has no room for that, only as far as where the ramp's other kerb meets the freeway's. A freeway
  between two such nodes is shared between their lanes, half each, so a ramp's lane never lies over another's. Nothing is
  said of the acute angle. Where the nose would lie beyond the ramp's room, the node is shaped as any other. A ramp's
  heights run from its far end to the node, and its nose lies far short of the node, so `FitMerges` (run by
  `ShapeStreets`, and again once roads on ground of the city's own have their heights) keeps each ramp level with the
  freeway from its nose out past its gore's nose -- to its first row where its kerb is 3 m clear of the freeway's
  (`GoreNose`), so its surface turns at a row, and at most half its length out -- its grade the freeway's there, and from there eases the rise that brought it level back to its
  own heights by its far end -- by where its far end keeps level with a freeway it merges with, for a ramp between two
  -- its surface, paint and lanes with it. A ramp meeting a freeway is given a row at least every 5 m (`MergeRowStep`)
  for it. And it gives each taper's outline a point beside each of the freeway's rows, every point at the freeway's
  height where it lies (`FDreamCityJunction::TaperHeights`): ramp, taper and freeway meet level whatever the freeway's
  grade, and where its grade changes beside a taper the taper bends with it there, with no crack along the kerb they
  share. The gore between them lies level across.
- **Off the ground** a corner between two roads with no sidewalk is rounded `RaisedCornerRadius` (1 m) at most, its
  class's own where that is less: no kerb is walked round there, and a street's fillet would leave a hole in the decks
  where they part.
- **A raised road coming down to a junction** is cut short of its node, the further the more sharply it meets the others,
  so it is still up there: `FitLandings` (run where `FitMerges` is) brings each raised or sunken road meeting a junction
  to the face's height where it is cut, easing back to its own by its far end -- by where it keeps level with a freeway
  its far end merges with, for a ramp -- surface, paint and lanes with it.
- Out come the face, each road's cut (kerb ends and street-line ends), and for each corner its kerb and its
  street line. The kerb and street line end exactly on the cuts' points.
- Issues: an acute approach, a clamped cut, a road with no direction, a face that crosses itself.

The face takes its X and Y as texture coordinates.

When baked, a junction takes each cut's heights from the adjoining road strips, including sloping approaches and
terrain crossfalls. Corner heights interpolate along their boundaries between cuts; carriageways and sidewalk
corners meet the roads in three dimensions. A junction with no surviving road strip uses its node's height.

## The streets of a network -- `ShapeStreets`

Every node's junction and every road's surface, from the network's widths and sidewalks and what each road class
adds (`FDreamCityStreetClass`: lanes, median, corner radius, crossing depth). A road leaves a node along its first
stretch -- unless it bends before its junction's cut: a drawn road's gentle turns, a road the pipeline bent where it
leaves, one whose node a merge moved. Such a road is aimed instead at where it is a run-out past its cut and its
crossing, the run-out as wide as its half width and sidewalk and no more than half of what is left of the road
between its two ends' asks, and its surface runs straight there from the node and on as it was drawn: the junction
is shaped for the way the road goes, and the road meets the junction where it was cut. Aiming a road changes what its
junction asks, so the aims are taken again until none moves, four rounds at most; a road once aimed stays aimed.
The network keeps the road's points; only its surface runs straight. A roundabout's ring is never aimed: at a node it
runs through with a road coming in, its two legs carry their points and the circle's middle (`FDreamCityJunctionLeg::Ring`),
and the junction is shaped for its curve -- the island's kerb round the circle from the one ring leg's cut to the other's,
each road coming in meeting the ring's outer kerb round a fillet, the outer kerb round the circle from there to the ring's
cut -- the ring cut at the first of its points past what its corners need, square to the circle as its surface lies
there (the mitre of the stretches either side, as a road's surface turns at any bend), so it runs round as drawn. Crossings go where three roads or more meet, and
are baked as a zebra: bars 45 cm wide and 45 cm apart along the road, the run of them centred across the carriageway at
least 25 cm in from its kerbs, each laid on the carriageway as all paint is ([below](#paint----dreamcityroadpaint)): where
a road leans one way and climbs another its quads do not lie flat, and paint drawn flat over them would sink into them.
A road's paint -- its lines and median -- stops a metre short of a junction, and runs on to the end
where the road runs straight on into the next, its cut taking nothing. Where three roads or more meet at a slant the
crossing's ends lean with the cut, and its bars still keep to the carriageway, none out past a kerb. Each road's length is shared between its ends: each first
asks for its cut and its crossing; where both fit, each gets what it asked for, and where they do not, the road is
shared in proportion and the overlap reported. A node where a road only passes a shore or a wall's gate -- two roads
there and nothing else of the streets -- is no end of anything there: a junction whose road to it is shorter than it
asks -- a riverside street's crossing with a road a few metres before that road goes onto its bridge -- takes the rest on
along the road on beyond, as far as what the junction at that road's far end asks of it leaves, or its share where a
junction on the far side carries on onto it too; and is shaped whole. Its road then runs on past the node to a metre past
the junction's cut and crossing, and the road on beyond starts there, the two cut square across alike: the bridge
begins where the junction is done with, and its first metres lie on the bank. Cut short against the node, as it was, the
junction left a road crossing it at a slant lying on its face and on the street beside -- a bridge's first edge, square
across it, reaching back over the bank by half its width over the tangent of the angle it crosses at
(`DreamCity.Streets.AJunctionByAShoreIsShapedWholeAndItsBridgeStartsWhereItIsDone`). `NodeSurface` and `RoadSurface` give what is paved or walked on,
for cutting lots; the face is given as a fan of pieces round the node, so a face that crosses itself still
covers what it should.

**Crossings between junctions.** A road on the ground with traffic and a sidewalk either side, whose class says
`Midblock = 80m`, is crossed every so far between the crossings at its ends (`FDreamCityRoadSurface::MidCrossings`):
spread evenly between them, as few as leave no two -- nor one and an end's -- further apart than it says; one that would
come within 40 m of an end's crossing, among its turn arrows, is left out (never, at 80 m or more). Each is as deep as the
class's `Crossing` and baked as a zebra as theirs are. The paint along
the road -- its lines, the median, the bus and bicycle lanes, each in a piece between each two crossings -- stops a metre
short of each, so none of it lies under the bars; the parking strips run on, and no car parks on a crossing or
within 5 m of it. Each is a walkway from the one sidewalk to the other (`FDreamCityWalkway::bMidblock`), the sidewalks
walked in pieces between them: at no junction, so with no lights -- people go over it into a gap in the traffic, and the
traffic stops for anyone on it ([Crowd.md](Crowd.md)) -- and a road crossed so has no ways over it away from its crossings.
Each opens the sidewalks it comes to (`DreamCity::Connections::CrossingStamps`): an `Opening` stamp over each, from the kerb out
past the street line and half a metre wider each way than the crossing, as a way out stamps one, so that a profile reading
`field.Opening.max` -- the library's `Guarded`, its rail along the kerb -- ends clear of it (City.md, Ways out). The
crossings at a road's ends need none: a street's profile runs between them.

| Code | Severity | |
| --- | --- | --- |
| `DCT5201` | Warning | the junctions at a road's ends overlap: they belong merged, or moved apart. Not said where one end is a node at which the road only passes a wall's gate or a shore -- two roads meet there and nothing else of the streets: the junction at the other end takes what it asks on along the road on beyond (below) |
| `DCT5202` | Warning | a junction's face crosses itself, usually where overlapping junctions were cut short |
| `DCT5203` | Info | two roads meet at an acute angle |
| `DCT5204` | Error | a road leaves a node in no direction |
| `DCT5205` | Error | a road has no length |
| `DCT5206` | Warning | a junction cut a road off its centreline: the road bends inside the junction |
| `DCT5207` | Warning | two junctions overlap but may not be merged: too many roads, two leaving together, or too far apart |
| `DCT5208` | Info | a junction where roads drawn by hand meet slid along its road to part it from the next, as `JunctionSpacing` or `JunctionRoom` told `Hand` does (`Layout.md`) |
| `DCT5209` | Warning | two roads that do not meet lie on each other, on one layer: a road's carriageway or sidewalk on another's carriageway, or on the face of a junction it does not end at -- a road laid too near beside another, a road ending in another's carriageway with no junction there. Said once the streets are shaped, once for each pair, a square metre and more of it (`DreamCity::RoadsOverlapLeast`): how much of a carriageway or a face lies under what should not be on it, and about where (`DreamCity::RoadsLyingOnEachOther`; `DreamCity.Streets.TwoRoadsThatDoNotMeetLyingOnEachOtherAreSaid`). A city's build says where each of the two roads came from, or each road of the junction: drawn in the `.dct` -- its name there and its line (`FDreamCityDefinition::DrawnNames`, `DrawnAt`) -- a small road drawn by hand, a roundabout's ring, laid by a district's fill or a patch's -- which kind, and whether as its infill -- a street a fill laid along a landmark's ground, or made by the layout itself (`DreamCity.City.ARoadLyingOnAnotherIsSaidWhereItCameFrom`). No other code says it: a junction's says what its own roads need of each other, and a seam is a hole or a step, where a sidewalk on a carriageway is a kerb's height |

A project compile says each at the `.dct` statement making the road, or the first road through the junction, it is
about (`Project.md`, Compiling).

### What the library's cities said

`DreamCity.Library.TheCitiesJunctionWarningsOnlyGoDown` holds the library's cities to what they say today: neither the
island nor the medieval town says `DCT5201`, `DCT5206` or `DCT5207`. Before the steps `Conform` and `JunctionRoom` ran by
default (`Layout.md`) the island said 10 `DCT5201` and 9 `DCT5207`, five `DCT5203` besides, and the medieval town one
`DCT5201` and three `DCT5203`. The island's nine `DCT5207` were nine of its ten overlaps said a second time, as the merge
refused. They were junctions the rules keep apart on purpose, and what parts them now is a road a fill laid, left out:

- Six pairs, 12 to 33 m apart, would merge into a junction of six or seven roads, more than `MaxDegree`: two beside the
  crossing of the arterials A and B, four where the patchwork's collectors and the quarters' grids cross each other.
  Merged they would make a star; moved apart, the junctions on an arterial would move a node a road drawn by hand
  reaches, which nothing in the layout does.
- Three pairs stand 35 to 55 m apart, further than `MaxMergeDistance`, yet need a little more than the road between
  them (from 18 cm to 14 m): a collector meeting an arterial at 50 or 60 degrees, or two roads leaving a junction 40
  degrees apart, take 20 to 30 m of each road they meet.
- One of each kind comes from a patchwork border running 12 m inside arterial A for 160 m: the cell of a lattice point
  beyond the arterial reaches into the block only along its edge, and the grid of that strip crosses it with streets
  12 m long. Leaving such a patch out was tried; it moves every quarter of the island, and more junctions crowd
  elsewhere than are spared here.
- On B a harbour street meets the arterial 9 m short of where B ends at the coast; their junction needs 15 m. B is
  drawn by hand, and the street runs on along the shore.
- In the medieval town a lane leaves the West road 13 degrees from it: the Y's kerbs part 37 m out, and the lane is
  36 m long. `Conform` takes such a lane away.

None of it moves a node a road drawn by hand reaches. Overlaps between roads drawn by hand alone -- a road that starts on
the vertex of another, so that the two cross twice a metre apart -- are still said: nothing a fill laid is there to leave
out.

`DreamCity.Library.TheCitiesRoadsLyingOnEachOtherOnlyGoDown` holds them to the roads they lay on each other today
(`DCT5209`): the island one pair, the medieval town, the night town and the wards none. It is a fill's road on another's:

- On the island a street of the business patch's grid ends 9 m off arterial A's middle, in its carriageway, 44 m2.

The island said seven while its patchwork's borders met 8 m off arterial B's middle -- the border that would run on to B
shorter than `MinRoad` and left out, the two left meeting in a bend, its face on B and B on the collectors -- and ran a
border 12 m inside A, a strip the business grid laid streets in. Its patchwork keeps room by its roads now, as every
patchwork does unless told `Room = false`, carrying such a border on to the road (`Fills.md`, Patchwork), and those went,
and so did a collector lying on a junction's face by B's crossing with A. So did the street laid round the business
district's tower running 4 to 5.5 m beside a street of the grid, then only because the patches cut otherwise. A fill's
roads keep off the street laid round a landmark's ground now (`Fills.md`, `MeetObstacles`): a grid's street beside one
whose ground cuts into the block's edge, and a patchwork's border or an organic lane passing one, are laid so no more.

The medieval town said four, all of one kind: its lanes met three at a time a hand's breadth beside the West road and the
East, the third a stub of a metre or two on to the road, and `JunctionSpacing` left the stub out as a side street
crowding the next junction -- the lanes it joined left ending in the road's carriageway. `JunctionSpacing` draws such a
stub in now, its far corner brought on to the road (`Layout.md`), and the town says none. Its organic lanes keep the room
they need beside its roads now as well (`Fills.md`, Organic), no corner of their cells left a few metres off a road; it says
none still, its blocks by its roads cut anew.

## A road's surface -- `BuildRoadSurface`

A road's centreline from its start node to its end node, its profile, and the two junctions' cuts go in.

- Strips -- pairs of points abreast -- for the carriageway (cut to cut), each sidewalk (kerb to street line),
  each crossing, the median, and the parking by each kerb where the class has it (kerb to lanes, between the
  crossings and as far from them as the paint keeps). Their ends are the junctions' cut points, bit for bit, so roads and junctions
  share vertices and a block's street line closes: the roads' street lines and the corners' street lines,
  taken in turn round the block.
- Texture coordinates: U is the distance along the centreline from the start node, V the distance right of
  it, both in centimetres. Neither depends on where the road was cut.
- Paint: a centre line where no median divides the two directions, lane lines within each direction, a line
  between the lanes and the parking, and stop lines across the lanes arriving at each end that asks for one. Traffic keeps right unless the profile says
  otherwise. A line is white and unbroken unless the road's class says (`CentreLine`, `LaneLine`;
  `FDreamCityRoadProfile::CentreLine`, `LaneLine`): its centre line `Yellow`, one line nobody overtakes across, `DoubleYellow`,
  two of those 15 cm apart either side of the middle, or `Dashed`, white dashes 5 m long and 5 m apart; its lines between lanes
  `Dashed`, 6 m of paint and 9 m of gap, unbroken over the last 30 m before the stop line their lanes come to, where nobody
  changes lanes. A broken line is a marking for each dash; a yellow one says so (`FDreamCityRoadMarking::bYellow`) and is baked
  as a surface of its own, `MarkingYellow` (`MI_MarkingYellow`, a deep amber). By each kerb a class may keep, from the kerb
  in, a shoulder, a white line along its inside (`EdgeLine`, how far in from the kerb; `FDreamCityStreetClass::Shoulder`) -- where a narrow street has no sidewalk, the strip people walk
  along -- and a lane for bicycles (`BikeLane`), painted from crossing to crossing as a bus lane is, in `BikeLane`
  (`MI_BikeLane`, a terracotta), a line along its inside (`EDreamCityRoadMarking::Edge`); any parking lies inside them.
  Together with the parking they leave each lane 2 m, each narrower in proportion where the road is too narrow for all of
  them. Nothing drives on either. A class that says `NoParking = Solid` paints a yellow line along each kerb with no parking
  beside it, its middle 20 cm in from the kerb (`EDreamCityRoadMarking::NoParking`, baked in `MarkingYellow`) from crossing
  to crossing, where the rest of the paint runs -- over a shoulder or a bicycle lane there: nobody stops by it at all, and
  the traffic pulls over by it only where it is sent and must (`Traffic.md`, Pulling over);
  `NoParking = Dashed` breaks it into dashes a metre long a metre apart: nobody stays long. A class that says `Diamonds = true` paints each lane coming to a crossing -- at its end, or
  between its junctions -- with a diamond 38 m and 58 m before the crossing's near side, behind the turn arrows: an outline 3 m
  long and 1.5 m across (no wider than 60% of a narrow lane) in the lane's middle, each side a marking of its own
  (`EDreamCityRoadMarking::Diamond`); one that would not lie wholly on a stretch the paint covers is left out. A junction of three
  roads or more that a road of a class saying `JunctionPaving = true` comes into is paved in colour (`FDreamCityJunction::bPaved`):
  its face is baked as `ColourPaving` (`MI_ColourPaving`, a dull oxblood) in place of the carriageway; the crossings on its
  roads are not part of it and stay as they are. A class that says `Humps = true` lays a hump across the carriageway before
  each stop line its road has (`FDreamCityRoadSurface::Humps`): 1 m before the line, between it and the turn arrows, 40 cm
  deep, from kerb to kerb -- either side of a median -- where it lies wholly on a stretch the paint covers. Baked 4 cm high,
  a slope up over its first 30%, flat, and down over its last, in blocks across no wider than 45 cm, yellow (`HumpYellow`,
  `MI_HumpYellow`) and dark (`Hump`, `MI_Hump`, black rubber gone grey) in turn from the left, closed at the kerbs: rubber
  standing on the carriageway, drawn opaque, not paint.
- Tactile paving (`FDreamCityRoadSurface::LeftTactile`, `RightTactile`): on each sidewalk of a road whose class says
  `Tactile = 1.6m`, where the sidewalk is wide enough for a guiding strip that far in from the kerb and 15 cm of paving
  outside it, a guiding strip 30 cm wide that far in, from the middle of the crossing at one end to the middle of the one at
  the other -- the road's whole length where it has none; at each crossing, at its ends and between its junctions, tiles
  warning of it by the kerb, 60 cm deep and as wide as the crossing, and a guiding piece 30 cm wide across from them to the
  strip at the crossing's middle -- the turn a person following the strip takes to the crossing. A row every metre along.
  Baked as `Tactile` (`MI_Tactile`, the tiles' yellow) half a centimetre over the sidewalk, but for what lies over a
  driveway, where the sidewalk drops (City.md, Ways out).
- Lanes (`FDreamCityRoadSurface::Lanes`): each lane's centreline, where the paint divides its direction's carriageway
  less its parking -- narrower parking where the lanes beside it would be left less than 2 m each --
  running the way its traffic does from cut to cut, with its width, its ordinal counted out from the road's middle,
  and how far back from its end it stops (`StopBack`: the crossing and the gap before the stop line; -1 where it does
  not stop). Lanes going backward come first.
- The kerb (`FDreamCityStreets::Kerb`, the city's `Kerb`, 15 cm unless it says): a road's strips lie at the carriageway's
  height, and each sidewalk stands the kerb above it (`KerbOf`) -- a corner's sidewalk too, round a junction's face
  (`CornerKerb`), but where ways for people on foot alone meet -- and so does a block whose roads have sidewalks on its
  side, with its lots, its land, its alleys, plazas and parks (`BlockKerb`). The bake draws a kerb's face, a surface of the
  kind `Kerb` (`MI_Kerb`, a pale concrete grey, unless the city's `surfaces` says), along each edge of a carriageway with a
  sidewalk, round each corner of a junction with one, and, on flat ground, where a raised block meets a road with no
  sidewalk on its side: from 5 cm below the road to a stone's top 15 cm wide standing a centimetre proud of the paving
  behind. On flat ground the land under the roads stays at their height, the block's land cut round them a kerb above; on
  ground of its own the land is fitted to the sidewalks' heights. The walkways along the sidewalks lie on them, and a
  crossing steps down from the kerb's top to the road. `Kerb = 0cm` lays the streets flush, the sidewalks a centimetre
  above the road as they always were. A city on a level actor's ground leaves its lots where the ground puts them.
- A way for people on foot alone (`Foot = true`) has no lanes and no paint, and the bake paves its carriageway as a
  sidewalk; where it climbs more than `MostRamp` (8 in 100) along its length it is paved in steps -- a level tread and a
  riser across it, none rising more than `MostRiser` (17 cm), its sides faced from its treads down to half a metre below
  the slope it climbs and below what lies beside it -- a junction, a road, the land -- and faced where a level tread at either end meets the way falling away across it -- and a junction
  only such ways meet at is paved with them.
- Turn arrows (`DreamCityArrows.h`): where a road brings two lanes or more into a junction of three roads or more and
  they stop there, each lane is painted with an arrow saying which ways it goes on -- straight, left, right or a mix, as
  its movements through the junction do -- 5 m long, its tip 3 m before the stop line, and a second 30 m before
  it where the approach is long enough -- on the lane's paint, a metre past the crossing it starts by: on a piece of road too
  short for that it has none, as a stop word has none (both `DreamCityArrows.cpp`). An arrow is drawn in its own frame, X
  along the lane and Y to its right, and laid along the lane's middle, bending with it and at its height; a narrow lane
  narrows it. A road of one lane each way has none, as most cities paint them. `DreamCity::Arrows::TurnArrows` says where
  they are, and the bake paints them.
- Guide lines (`DreamCityGuides.h`): where a road whose class says `Guides = true` comes into a junction of three roads
  or more, each of its lanes turning across the oncoming -- towards the side the lanes of the road running the other way
  lie on: left where traffic keeps to the right, right where it keeps to the left -- is painted a dashed line along each
  edge of its way through the junction, from the cut it leaves to the start of the lane it turns onto, a metre of paint
  and a metre of gap. Lanes turning side by side share the line between them; two turning onto one lane have none, and a
  road running one way has no oncoming to turn across. `DreamCity::Guides::GuideLines` says where they run, and the bake
  paints them with the arrows.
- Bends are mitred, the mitre limited to `MiterLimit` times the offset. A cut that is not where the centreline
  puts it -- the road bends inside the junction -- is not joined but reported. `ShapeStreets` aims such roads (above),
  so it reports one only where aiming could not settle or the road has no room left for it.

For an elevated road, the lots' `clearance` covers its sidewalks as well as its carriageway, using the centreline's
lowest height above each lot's base as a conservative limit. Only a lot that stands where it is put, a landmark, has
one: the ground under an elevated road is kept open to the lots of a block ([Layout.md](Layout.md#lots)).

## Hatched zones -- `DreamCity::Hatching`

Carriageway no vehicle is to drive through or stand on is hatched in yellow (`FDreamCityHatch`, `DreamCityHatching.h`):

- **What no traffic crosses of a junction** (`Channels`). Where a road of a class saying `Channelize = true` comes into a
  junction of three roads or more -- not where ramps meet a freeway -- its face, less the way each movement through it takes
  (`FDreamCityTraffic::PathOf`), as wide as the lane it leaves and 30 cm more either side (`WayMargin`), and less a band
  1.5 m wide along each kerb (`KerbMargin`): what a turn leaves by a kerb is the kerb's. Each piece left that reaches the
  face's edge, covers 4 m² (`LeastArea`) and is 1 m wide somewhere (`LeastWidth`) is hatched: the ground before a median's
  nose, which the turns across sweep in front of; the wedge a skewed road leaves. What the ways through ring round in the
  middle is not (`DreamCity.Streets.Hatching.WhatNoTrafficCrossesOfAJunctionIsHatched`).
- **A stop's box** (`StopBoxes`). At each stop of a bus or tram line that says `StopBox = 18m` ([Transit.md](Transit.md#buses-and-trams)),
  on the lane where its vehicles stand: from a metre past where a vehicle's front stands (`StopBoxAhead`) back as far as the
  line says, kept 20 cm within the lane's edges (`StopBoxInset`), clear of the lines between lanes, and a metre clear of
  its road's crossings (`CrossingClear`): where one cuts across it, the largest piece left
  (`DreamCity.Streets.Hatching.ALineSaysHowLongTheBoxAtEachOfItsStopsIs`).
- **A box nobody stops in** (`KeepClear`). Where a road of a class saying `KeepClear = Grid` or `KeepClear = Cross` comes
  into a junction of three roads or more -- not where ramps meet a freeway -- the junction keeps the most paint any of its
  roads asks for (`FDreamCityJunction::KeepClear`), and the middle of its face is a box: a rectangle square to its widest
  road, from the face's bounds each side drawn in towards its middle -- at a corner both -- until it lies a metre within
  the face (`KeepClearInset`), clear of its crossings and its kerbs, and a metre clear of what `Channels` hatched there;
  none where a side would be shorter than 3 m (`KeepClearLeast`). Where two avenues cross it covers the square between
  their kerbs, and more where their corners are round (`DreamCity.Streets.Hatching.TheMiddleOfAJunctionIsABoxNobodyStopsIn`).

The bake paints each in `MarkingYellow`, the top coat of the paint ([below](#paint----dreamcityroadpaint)), so a stop's box
lies over the arrows and the bus lane on its lane: a line 15 cm wide just within its edge, and bars 40 cm wide every 1.4 m across it at 45 degrees to
the way traffic passes it -- a junction's, the way through nearest its middle; a stop's box, its lane -- clipped to within
the line; a box nobody stops in, within the same line, a grid of lines 15 cm wide every 1.5 m at 45 degrees to its sides
(`Grid`), or its two diagonals as wide (`Cross`), and lies over the guide lines through the junction. On a junction's face it is made on the face's plane; a stop's box along its lane, at the lane's heights.

## The gore -- `Gores`

Where two roads leave a node side by side, the wedge between their facing edges -- each road's outer edge, its street
line or its kerb where it has no sidewalk, at its rows and between them at most 5 m apart -- from where they part out to
where they are `GoreNose` (3 m) apart is a gore (`FDreamCityGore`): between two raised roads leaving a node less than
`GoreAngle` (30 degrees, as near as a ramp meets a freeway at: a cloverleaf's loop leaves at 25) apart, and on the ground or below it where ramps meet a freeway (`FDreamCityJunction::bMerge`);
not between two streets that part on the ground, whose sliver of block between them is ground. It is walked rib by rib
from each point of the one edge across to the other -- either's, as gives a gore: a ramp's edge starts at its nose, far
out from the node its freeway's starts at -- beginning where the two edges cross or last meet, none where they still
overlap by the node, and ending at a rib of its own where they are 3 m apart, its nose, while they lie within
`GoreRise` (50 cm) of each other in height. Its sides are named as one looks out along it; its nose is faced
(`bFaced`) where the lane of either road nearest it runs out along it, towards the nose -- a ramp parting from its
road -- and not where the two join.

The bake paves it as the carriageways, rib by rib between its sides -- at the decks' height on a deck, over the land on
the ground, a block's that stands a kerb above its roads at that height -- and paints it: a line 15 cm wide just within
each side, and a chevron every 3 m back from its nose while it is 1 m wide there, two bars 45 cm wide at right angles
meeting on its middle, their point towards where it begins, clipped to within the lines
(`DreamCity.Streets.Gores.AGoreIsPavedLinedAndHatchedWithChevrons`).

## Paint -- `DreamCity::RoadPaint`

What is painted on the streets -- lane, centre, edge, stop and guide lines, turn arrows, diamonds, a gore's lines and
chevrons, and the words before a stop line and along a bus lane (`Marking`); crossings (`Crossing`); bus and bicycle lanes
and a flush median (`BusLane`, `BikeLane`, `Median`); yellow lines and hatched zones (`MarkingYellow`) -- is made at the
height of what it is painted on, and laid on it once the bake has made it all, the words with it (`Lay`):

- Each of its triangles is cut where the triangles under it meet -- the carriageway's, and a junction paved in colour's
  (`IsPaintedOn`) -- and each piece placed on the plane of the one under it, `Lift` (1 cm) above: where a road leans one
  way and climbs another its quads do not lie flat, and paint drawn flat over them would float over one half and sink into
  the other. Under it is within `Reach` (50 cm) of the height it was made at: on a raised road, its deck; on the street under
  it, the street. What lies over nothing it is painted on keeps the height it was made at, the lift above
  (`DreamCity.Streets.Paint.PaintIsLaidOnTheTrianglesUnderIt`, `PaintLiesOnTheRoadItIsPaintedOnNotOnePassingOverIt`).
- Coats, bottom first (`CoatOf`): the coloured lanes and a flush median; white paint and crossings; yellow paint and hatched
  zones. Where a coat lies over one under it, the one under is cut away there -- a bus lane's red under its lines and its
  word, a lane's arrows under a stop's box -- so the paint shows in its order whatever order it is drawn in
  (`ACoatIsCutAwayUnderTheCoatOverIt`).
- The plugin draws it with decals: `/DreamCity/Materials/M_Paint`, a deferred decal, and its instances `MI_Marking`,
  `MI_MarkingYellow`, `MI_Crossing`, `MI_BusLane`, `MI_BikeLane` and `MI_Median`. A decal colours what lies under it and
  makes it smoother, but leaves its bumps -- it writes no normal -- and casts no shadow of its own; so paint a centimetre
  over the road shows no shadow beside it, however low the sun. Nor is it there for traced rays: with hardware ray-traced
  shadows, the sun's rays rising from the carriageway under the paint would meet it and shade the carriageway -- the paint
  with it, darker in the sun than the road beside it, a light edge on its sunward side. Baked into cells, a section whose
  material is a decal takes no part in ray tracing, distance fields or shadows
  (`DreamCity.Editor.Cells.DecalsTakeNoPartInTracedRaysDistanceFieldsOrShadows`); the preview and a city grown at run time
  draw a square's decals on a mesh of their own that nothing collides with, that casts no shadow and that neither ray
  tracing nor distance fields know (`DreamCity.Editor.Preview.DecalsAreDrawnApartAsTheBakeDrawsThem`), and a PCG graph's
  City Surfaces gives them apart for Spawn Decals to draw so ([Runtime.md](Runtime.md)). The paint's
  material casting no traced shadow is not enough, nor is `r.RayTracing.ExcludeDecals`: a shadow ray still stops at a decal
  section of a mesh that has solid ones, for a reason not known. It needs a project's DBuffer decals, which are on unless
  `r.DBuffer` turns them off. An instance's `Opacity` says how much of the paint there is, and `Wear` how much of that is
  worn away in patches a few metres across. A city's own material for a kind of paint (`surfaces`, [City.md](City.md)) may
  be a decal or opaque: opaque, it is drawn as it lies, the lift over the carriageway.

## A raised road's structure -- `PlacePiers`, `BakeViaducts`

A road on a layer above the ground is drawn as a deck: its carriageway and sidewalks at its own height, as any road's
are, and under them what holds them up, as surfaces of a kind of their own, `Viaduct` (`DreamCityViaducts.h`). A city
gives the kind a material as it does any other (`surfaces { Viaduct = "/Game/City/MI_Concrete"; }`); the plugin's is
`/DreamCity/Materials/Streets/MI_Viaduct`.

- **The slab**, 1.2 m deep under the whole of the road's surfaces, sidewalks included: its underside, its two edges
  and, where the road ends in the air, that end; and the underside of each junction face a raised layer has.
- **The piers**, each a column and a cap under the deck, evenly along the deck as it is drawn, between the junctions'
  cuts, as many as it takes for none to stand further than the class's `Piers` from the next (30 m unless a class says
  otherwise, 0 for none), the first and the last half a span from the ends. The column is 2 m along the road and a
  sixth of the deck's width across, between 1.5 m and 4 m; the cap, 0.8 m deep under the deck, 3 m long and 60% of
  its width, closes the column's top. A pier stands in the ground drawn under it, half a metre in: the land of the
  block it stands in, else the ground road nearest it, else 0. Where the deck's underside is less than 2.5 m above the
  ground there is no pier: the road lies on the ground there, as a ramp does at its foot.
- **Lights** (`BakePierLights`). Where the city says `PierLights = true`, each column -- of a raised road's piers and of a
  raised rail line's -- carries a panel of light on each of its four faces, as a surface of its own kind, `LightPanel`:
  25 cm in from the face's edges, from 60 cm above the ground to 40 cm below the cap, 2 cm proud; none on a column less
  than 3 m high, nor on a way on foot's. The plugin's `MI_LightPanel` is a screen's (`Kits.md`, `M_Screen`): colours graded
  down it, changing every half minute, dim by day and glowing at night.
- **A way on foot**, a class that says `Foot = true` -- a walkway, a stair, a bridge across a street -- is lighter: its
  slab 60 cm deep, a junction where only such ways meet too, and its piers slender columns 40 cm square up to the slab,
  with no cap (`FootDeckThickness`, `FootColumn`). Such a column keeps off only the line people walk under it, 60 cm either
  side, not the whole sidewalk; where that line runs under its deck's middle -- a walkway over a sidewalk -- it stands
  flush with one of the deck's edges instead, to the sidewalk's side.
- **Over a road.** What a deck passes over is left as it is, the roads and the ground round them. No pier stands on
  the lanes of a road under the deck -- a ground road's carriageway less its median and the faces of its junctions, and
  a raised road on a lower layer whole -- nor on the ways people walk there, its sidewalks, the corners round its
  junctions and its crossings, each as wide as the walkway says (at least 60 cm either side of its line) -- nor within
  half a metre of any of them, so no walkway runs through a column and a pier over a street stands just past its
  sidewalk, on the ground the lots keep open under the deck: the deck is walked every 50 cm for where a
  column may stand, and spans each stretch it may not. A pier stands each side of such a stretch, at its edge; between
  two that lie nearer than half the spacing, one stands in the middle of the clear ground between, where its column
  fits, and none where it does not; along the rest the piers stand evenly, the spacing apart at most. A median wide
  enough for a column is clear ground. A deck nothing passes under keeps its piers where it would anyway, half a span
  in from its ends.
- **The gore.** Where two raised roads leave a node less than 30 degrees apart -- a ramp parting from its freeway, or
  joining it -- the gap between their facing edges is decked over, at the decks' height, out to where it is 3 m wide
  (`GoreNose`) and while the two edges lie within 50 cm of each other in height (`DreamCity::Gores`,
  `DreamCityGores.h`): its paving and paint are the streets' ([above](#the-gore----gores)); under them the slab's underside rib
  by rib from each point of the one edge to the other, the slab's end across the nose with a parapet on it, and no
  parapet along either edge where the gore runs. A ramp parts from its road as one deck, not two with a slit between.
- **No sidewalk.** A raised road whose class gives it none has no sidewalk or kerb surface, and no street profile
  unless its class names one: a crossing is paved only on a raised leg that has a sidewalk, there being no
  pedestrians to cross one without.
- **Its node's face.** Under a raised junction or taper its underside, the slab's depth down, and along each edge of
  its face no road carries on across -- not across a road's end, nor along a freeway's kerb a taper lies against -- a face
  down to the underside, or down to the ground where the roads meeting there stand on fills.
- **Parapets.** Along every edge open to the air, a road's and a node's, a parapet `DeckParapet` (1.1 m) high and
  `DeckParapetThickness` (25 cm) thick, on the slab or on the fill, and none where the edge lies against a face the road
  carries on into.
- **A junction on the ground a raised road comes down to** rises to meet its cut: along each edge of it no road carries on
  across, a wall down to the ground, at the heights the junction is drawn at (`JunctionCuts`, `GradedRingHeights`), with
  a parapet where it stands a metre up. A wall standing on the ground -- a fill's, a cutting's outside, a node's edge --
  reaches `WallFoot` (50 cm) into it, so it meets the land however finely that is drawn.
- **On a fill** (`RaisedRows`). Row by row along it -- its surface's rows, and between them at most every 5 m -- a raised
  road whose middle is less than `ElevatedHeight` (8 m) above the ground's own height there, and that a row either side
  passes over no road or junction of the ground, stands on a solid fill instead of a deck: no slab and no pier there, but a
  wall along each edge from the road down to the ground as it is drawn, an abutment across under the slab where the fill
  meets a deck, and a wall across where it ends in the air. Over a road it stays a deck, however low, so the road runs
  on under it. On ground of the city's own, a fill less than `EmbankmentHeight` (4 m) high is the ground's: the fitted
  ground (`City.md`, Ground) rises to it as an embankment, and its walls are as high as what is left. So a ramp comes down
  from its piers onto a walled fill, then an embankment, to the street it lands on.

Sunken roads and roads on the ground have none of this.

A deck stands on columns (`PlaceDeckColumns`): on a square grid its `Spacing` apart, centred on it, a column's width and
more inside its edge, kept off the lanes and junction faces of the ground roads under it, and left out where the underside
of its slab (`DeckSlab`, 80 cm) is less than `LeastPierHeight` above the ground. `BakeDecks` draws, into the `Viaduct`
surface, the slab's underside and edge, the columns, and a parapet `DeckParapet` (1.1 m) high along the edge, in pieces
between the places a way on foot crosses the edge at the deck's height or ends within 3 m of it; the bake paves the floor
as a plaza.

## A sunken road's structure -- `OpenCuts`, `BakeTunnels`

A road on a layer below the ground is drawn at its own height, and, along it -- at its surface's rows and between them at
most `SunkenRowStep` (5 m) apart, so a long straight road is measured all along and not only at its ends -- as far below the
ground as the ground's height there less its middle's: the ground the city gives, else the land of the block the row lies
in, else the ground road nearest it, as a pier's foot is (`DreamCityViaducts.h`); the lots measure it the same way. Where
it is:

- **Less than 30 cm** (`LeastCutDepth`): it lies on the ground and no wall is built, but the ground is cut along its
  edges all the same, so the ground never lies over it where it leaves a road on the ground; where the ground beside it
  stands above its edge, a face from the edge up to the ground closes the step, as a kerb does, and where its paving stands
  above the ground -- an underground street's landing, level with the sidewalk -- a face from the ground up to it.
- **Open to the sky**, deeper but less than a tunnel's headroom (`TunnelHeadroom`, 5.5 m) and roof (`TunnelRoof`, 1 m): a wall
  `TunnelWall` (50 cm) thick along each edge of its surface, sidewalks included, from the road up to the ground beside it --
  never below the road -- its coping running out to where the ground is cut, its outside coming down to the ground where
  that is lower, and a railing along it where it drops more than a metre to the road. `OpenCuts` gives each run of
  stretches open to the sky, however shallow, as the ring of what it takes: its surface out to the outsides of its walls
  where it has them, and to its own edges where it has none, stepping between the two; the bake draws the ground, the
  plazas and the parks without them, and the lots keep off them (`Layout.md`, Lots). The ground here is the ground as
  drawn: on ground of the city's own, fitted to the streets, so the coping meets it.
- **Covered**, 6.5 m below and more: a tunnel, its walls up to its roof's underside, 5.5 m over the road, closed outside
  and over its roof's top; along the middle of its roof a lamp every `LampSpacing` (6 m), a panel `LampLength` by
  `LampWidth` (1.5 m by 40 cm) hanging just under it, a surface of the `Lamp` kind that gives light of its own. Where a
  stretch is open at one end and covered at the other, a portal stands over the mouth, from the roof up to the ground on
  each side, facing the cutting.

A wall closes the road across where it ends below the ground, and a covered junction is roofed over its face and walled
round its corners, from one road's wall to the next's. What is built is a surface of the `Tunnel` kind,
`/DreamCity/Materials/Streets/MI_Tunnel` unless the city's `surfaces` says. A city
standing on a ground of its own (`Ground = Project`) draws no ground of its own to open, so its cuttings are the ground's to
leave.

## What moves along the streets -- `BuildTraffic`

From the network and its shaped streets the layout builds the city's traffic graph (`FDreamCityTraffic`,
`DreamCityTraffic.h`), and the bake keeps it in the asset (`UDreamCityData::Traffic`, data version 9; which classes are
freeways and their limits, `FDreamCityBakedRoadClass::bControlled` and `Speed`, version 12). It is a graph, not a
simulation: DreamCity's own traffic and crowd drive and walk it ([Traffic.md](Traffic.md), [Crowd.md](Crowd.md)), and a
game may run its own on it instead. Traffic keeps to the side the city's `Drive` says, right unless it says `Left`.

- **Lanes** (`FDreamCityLane`): each road's lanes as its surface gives them (above), with the node each comes from and
  goes to, the lanes beside it on its left and right going the same way, whether it comes in or leaves through the
  city's boundary, and its movements. A lane is named from its sub-edge, its direction and its ordinal, so a city laid
  out again names its lanes as it names its roads, and a lane added at the kerb renames none.
- **Movements** (`FDreamCityMovement`): at each node, the lanes each arriving lane may leave onto, named from the node
  and the two lanes, each a turn -- straight within 30 degrees of on, left, right, or back. Where a road goes on through
  a node of two, or straight across a junction, every lane goes on and every lane leaving is reached. The outermost
  lane turns to the kerb's side, onto the outermost lane of the road it turns onto, and the innermost turns across,
  onto the innermost; where nothing goes straight on, the outer half turns to the kerb's side and the inner half
  across. Lanes turning keep their order, lane by lane from the side they turn to, those past what the road turned onto
  has joining its last. At a dead end every lane turns back, the innermost onto the innermost; a way for people on foot
  alone carries no traffic, so a road that meets only such ways at a node ends there, and its traffic turns back. Where a freeway -- a class
  with `Access = Controlled` -- meets two roads or more, nothing turns across: onto it or off it is only to the kerb's side, however shallow,
  so a ramp leaves from its outermost lane and joins it there, and nothing on it turns back. Where two roads that run one
  way meet at a node of three roads or more, the one only coming in and the other only going out -- ramps either side of
  a road they join and leave at one place, or the two ways of a road splitting, as a trumpet's stem into its ramps --
  nothing turns back from the one into the other, more than a right angle. A bus lane (`BusLane`,
  [City.md](City.md#bus-lanes)) is left out of all this: the lane beside it is the outermost, and no movement but a bus
  lane's leads onto one; a bus lane goes straight on and turns to the kerb's side, onto the bus lane of the road it goes
  on to or that road's outermost lane, and turns back at a dead end so. `PathOf` gives a movement's
  way across the junction: a curve from the end of the one lane to the start of the other, along both.
- **Walkways** (`FDreamCityWalkway`, between `WalkNodes`): along the middle of each sidewalk, round each junction's
  corner from the end of one sidewalk to the next, and over each crossing from kerb to kerb, each as wide as what it
  walks on. Where a node has no corner to go round -- a road carrying straight on, a dead end -- the sidewalks join
  across. A road with no surface of its own between two such nodes -- the few metres between a wall's faces at a gate,
  all taken in by the junctions of the streets along the wall either side -- has no sidewalk to join: the sidewalks join
  across it, on through to the road beyond, once (`DreamCity.Agents.Graph.SidewalksGoOnThroughAGateTheJunctionsBesideItTakeIn`).
  A raised road without sidewalks has none. A way for people on foot alone is walked along its middle, as wide
  as it is -- one the junctions at its ends cover from end to end, a short landing a stair's top takes in, along its
  line all the same -- and where an end of it meets no other road, a landing (a `Corner` walkway) steps across from it onto the
  nearest sidewalk, or the middle of another way on foot, within `LandingReach` (3 m) and `LandingHeight` (1.5 m) above or
  below it -- an underground station's escalator onto the stair beside it (Transit.md) -- parting that sidewalk's
  walkway there: the first part keeps its name, the second is named from it and the way. A bridge between buildings is
  walked across its floor from the door at one end to the door at the other (a `Bridge` walkway, City.md, Skybridges). A deck (`FDreamCityDeck`,
  `DreamCityDecks.h`) is walked round `DeckWalkInset` (2 m) inside its edge, a walkway along each side from corner to
  corner, `H(Lane, deck, "deck", side)`, its sub-edge the deck's identity; a way on foot whose end lies over a deck within
  `LandingHeight` of its floor steps onto the nearest of them, however far in. A station's lift is walked from the
  sidewalk by its door, parted there, up or down its shaft to the end of the way it serves (a `Lift` walkway,
  [Transit.md](Transit.md#stations-lifts)).
- **Parking** (`FDreamCityParkingSpot`): along each road's parking, a spot every 6 m, kept a metre from the strip's
  ends, centred along it: its middle, the way a car parked there faces -- the way the lanes beside it run -- and its
  size. Named from the road, its side and its ordinal.

**Show Traffic** on a city's actor (`bShowTraffic`, editor only) draws the graph over the city: the lanes with an arrow
where each ends, their stop lines, the movements across the junctions, turning back in a warmer colour, the walkways,
the crossings in a darker green, and the parking spots with the way a car parked in each faces.

| Code | Severity | |
| --- | --- | --- |
| `DCT5501` | Warning | roads of a class a fill laid run one way, the way the fill drew them: the class has one lane, `Lanes = 1`; `Lanes = (1, 1)` gives a lane each way. Said once for each class, naming its roads |
| `DCT5502` | Warning | traffic arriving at a node has nowhere to go: every road there runs towards it. Not said of the roads `DCT5501` names |
| `DCT5504` | Warning | a station's lift has no way's end within 1.5 m of its shaft, or no street's sidewalk within 3 m of its door, and is left out |
