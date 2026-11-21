# Fills

What a district lays inside a block its roads closed. Each fill is a pure function in `DreamCityElements`
(`DreamCityFills.h`): the block's outline along its roads' centrelines, an anchor and an axis, parameters and a
seed go in; roads come out, each with its parent edge identity, ending on the outline for the layout to
planarize with the roads around them.

## Identities count from the block's anchor

The anchor is the block's corner node with the smallest identity; the axis is the direction of the smallest
boundary parent edge leaving it -- toward its next junction where a hand bent that road or moved a junction of it
(`FDreamCityParentEdge::bHeld`, `Overrides.md`), not along the first stretch the hand gave it. Fills number what they make from there -- grid lines, lattice points -- so a
block keeps its fill's identities while its boundary keeps its parent edges, however its corners move. Random
values (jitter, merges, drops) are drawn after identities are assigned, from streams seeded by them.

`DreamCity::FillFrameOf(Network, Block, District, DistrictSeed)` makes the frame from a layout's block. A fill's
roads go back into the layout as `FDreamCityRoad`s carrying the identity the fill gave them (`ParentEdge`, and
`ParentRecipe` when recipes are recorded) instead of a source GUID; the network keeps that identity for their
parent edges and cuts them into sub-edges like any other road.

A fill lays its roads only where they may run (`FDreamCityFillFrame::Holes`, `Obstacles`): inside the block and outside
its holes -- the roads round a block lying in it, water or a town wall lying loose in it -- which its roads end on as on
the block's outline; and clear of what the city tells it the block holds: a landmark's ground, the strip under a raised
road too low to pass under, a way for people on foot alone along the block's edge, each grown by how far the fill's
roads keep off it and their own half width and sidewalk. Where those cut the block, a gap left between them and the
block's roads narrower than a road of the fill and the widest of the block's need side by side (`Room`) is kept clear
with them. A generator counts what it lays as before: a grid's piece is its run between the edges of where it may run, a
field's track its run along the cut, the parts after the first that a hole or an obstacle breaks it into numbered after
it.

## Grid -- `FillGrid`

Two families of straight streets at right angles, `Cell` apart, turned `Turn` from the axis. Zoning asks a `Turn`
that is not fixed of each block before the fill runs, `follow()` among it (`City.md`), so the fill itself always gets
an angle. Where the city gives no `Turn`, the grid runs square to the block's main road: of the directions the
stretches of the block's roads run in, the one most of its frontage runs along or square to -- each stretch by its length
and its width, street line to street line, a way on foot by nothing, a road a hand bent or moved a junction of by its
chord from junction to junction, so the bend does not turn the grid off the roads it met square -- when the axis runs
more than 15 degrees off it;
nearer, the axis decides, as it always has. A block on an avenue with a slanting road at its back gets streets that meet
the avenue square, not ones that run off the slant and cut it into triangles.

- Street k of axis U runs along the grid's first direction, k spacings across from the anchor; axis V runs
  across it. A street the outline cuts into pieces, or a merge breaks into runs, gives one road per run:
  `H(Edge, district, "grid", face, axis, k, piece, first stretch)`.
- `Jitter` moves each street sideways by up to that fraction of half its spacing.
- `Merge` is the chance that a stretch between two crossings is left out, joining the blocks either side.
- A street whose middle lies within `MinGap` spacings of the outline is left out: it would run along one of
  the block's own roads or cut a sliver off it. Pieces keep their numbers when one is left out.
- `Alley` is the chance that a cell has a back alley down its middle, 2.6 m wide (`AlleyWidth`), along the cell's
  long sides: midway between streets k and k + 1 of that axis, as they are jittered, cut to the block and broken where
  the streets across it cross, each stretch drawn from street k's stream (`"alley/<piece>/<stretch>"`). An alley is
  not a road: it changes no block and no identity. It is land no lot takes, so the rows of lots facing the two streets
  meet across it back to back, and the layout keeps it (`FDreamCityLayout::Alleys`) to be paved. A stretch shorter
  than two alley widths, or whose middle lies within half `MinGap` spacings of the outline, is left out.

## Patchwork -- `FillPatchwork`

Districts within the district: the Voronoi cells of a hexagonal lattice `Spacing` apart, each point jittered by
up to `Jitter` of half the spacing, cut to the block.

- A patch is `H(District, district, "patch", face, i, j)` from its lattice position, with a seed of its own.
- A road runs along every border two patches share: `H(Edge, district, "patchwork", face, smaller patch,
  larger patch, piece)`. Borders shorter than `MinRoad` spacings are left out.
- `Room` keeps the room a road of the fill needs beside the block's own -- its widest road's half width and
  sidewalk and the fill's class's (`Frame.Room`) -- clear of the patches' corners. It is on unless a city says
  `Room = false` (`DreamCity.City.Dct.APatchworkKeepsRoomByItsRoadsUnlessItSaysNot`); off, every border is laid as drawn,
  to the bit as it was before a patchwork could keep room (`DreamCity.Fills.APatchworkThatKeepsNoRoomIsDrawnAsItWas`).
  Without it, where a corner of three patches falls within that room of a road the patchwork lies along, the border that
  would run on to the road is shorter than `MinRoad`, and left out, or meets it in a bend, the other two's face lying on
  the road -- roads lying on each other (`DCT5209`, Roads.md) -- or a border runs along the road inside that room, and a
  patch's grid lays streets in the strip between. With it, a border ending at such a corner is carried on, the way it
  runs, to the block's road, each meeting it apart -- two that meet it near each other are a junction for junction
  merging to make one -- and one wholly within that room is left out; `MinRoad` counts a border as carried on. Any other
  border is laid as it is drawn, to the bit: one that crosses the room keeps where it meets the road. So a block none of
  whose patches' corners lies within that room of its roads is filled as it was either way
  (`DreamCity.Fills.APatchworkCarriesABorderOnToTheRoadPastACornerTooNearIt`), and a city that wants its layout as it
  was before says `Room = false`.
- Which patch a later block belongs to is the patch whose site is nearest it.

## Organic -- `FillOrganic`

Lanes along the borders of a heavily jittered lattice's cells, as in an old town: they meet three at a time at
odd angles. Each border is `H(Edge, district, "organic", face, i, j, i', j', piece)` from its two cells'
lattice positions, earlier row first. `Drop` is the chance a border carries no lane, joining plots into larger
blocks. Short lanes are kept: junction merging turns their two ends into one crossing. Identities are promised only while
the parameters and the block stay as they are: another spacing or jitter draws other lanes, and what hands changed on the
lots follows the lots that stand where theirs stood (`Overrides.md`).

Its lanes keep the room a lane needs beside the block's roads (`Frame.Room`), whoever laid them -- drawn by hand, a
patchwork's border -- as a patchwork's borders do (Patchwork, above), and more strictly, the cells jittered so hard and the
draw dropping lanes. No lane runs to a corner of three cells within that room: a lane to one is carried on to the road the
way it runs, meeting it as far from the block's corner as the room where that lies nearer -- a few metres beside it, two
junctions would lie on each other. A lane that would meet the road within 30 degrees of it would run beside it, and is left
out; so is one wholly within the room, and a chord from road to road across a corner of the block that runs no metre
outside it. A lane
that comes to no such corner, nor runs so near the road, is laid as drawn, to the bit
(`DreamCity.Fills.OrganicLanesKeepTheRoomTheyNeedBesideTheBlocksRoads`,
`DreamCity.City.AnOldTownsLanesKeepTheRoomTheyNeedBesideItsAvenues`). The rule has no parameter.

## Fields -- `FillFields`

Farmland: irregular fields with a track between every two. The block is cut, and its pieces cut again, until every
piece is no longer than the size it drew; each field is then a block the tracks close, and a lot of its own.

- A piece is named by the cuts that made it: the block is `""`, and each cut adds `/0` for the part behind it and `/1`
  for the part beyond, `.k` after it where the cut leaves several parts on one side, counted along the cut.
- Each piece draws its size, between `Size`'s two ends, and where across its length the cut falls, between 35% and
  65%, from a stream seeded by `H(Edge, district, "fields", face, path)` alone: neither the city's seed nor any other
  piece moves a cut. A piece whose smallest bounding rectangle (among those with a side along one of its edges) is
  longer than its size is cut across that longer side.
- Each run of the cut inside the piece is a track, `H(Edge, district, "fields", face, path, run)`; a run shorter than
  0.15 of the smallest size is left out, joining the two fields either side of it.
- As for organic lanes, identities are promised only while the parameters and the block stay as they are (what hands
  changed on the lots follows them by place, `Overrides.md`): a new size range draws other cuts, and a block dragged far
  enough to make a piece longer or shorter than its size cuts it, or not, anew. Short of that, the cuts move with the
  block and keep their names.

Zoning makes each block of a fields district one lot, `lot.field` 1 and `lot.hedge` the hedge's width, for a grammar
to plant crops and hedges.

## Tensor -- `FillTensor`

Streets that follow a field: curved where the roads round the block curve, straight where they run straight.

- The field is a cross at every point, two directions at right angles, from the lines it is given: the lines `Field`
  names -- a road or water of the network, an area, the boundary or splines -- or, with none named, the block's own outline.
  Where the lines allow it, the cross's angle is followed along them without its 90-degree jumps and interpolated as a
  number, each segment weighing in by its length over its squared distance: one open line, or an outline whose cross
  comes back to where it started, as round any block with square corners. A block between two concentric arcs and two
  roads out from their centre then gets streets along the rings and out from the centre, within a few degrees
  everywhere. Otherwise -- several lines, or a round block, whose cross turns all the way round -- the crosses are
  blended as vectors (cos 4a, sin 4a), each segment by its length over the fourth power of its distance, so the nearest
  lines rule; a round block gets rings and spokes that meet in its middle.
- Seeds lie on a lattice `Spacing` apart, counted from the anchor along the axis (i) and across it (j); a seed within
  `MinGap` spacings of the outline is not used. In order of i, then j, each seed starts a street along the field's
  direction nearest the axis (family 0) and one along the direction nearest across it (family 1), traced both ways by
  fourth-order Runge-Kutta in steps of an eighth of the spacing -- unless a street running that way, within 45 degrees,
  already passes within 0.65 spacings of the seed.
- A street ends where it leaves the block, on its outline; where it comes within 0.45 spacings of another street
  running its way, or of the block's edge running alongside; or where it comes back round to its seed, where it closes
  on itself, a ring. An end inside the block is cut back to the last street it crosses, so nothing is left hanging, and a
  street shorter than `MinRoad` spacings is left out; cutting and leaving out go on until nothing changes.
- Street n started on k is `H(Edge, district, "tensor", face, family, k, n)`: k is its seed's place across it, j for
  family 0 and i for family 1, and n counts the streets started on that k before it. The design's k, the order of the
  seed points by their projection on the axis and then across it, is kept as the lattice place, so a street keeps its
  number when a seed elsewhere is used or not; a street left out keeps its number too.
- Nothing is drawn at random: the same block, field and settings give the same streets to the bit, whatever the seed
  or the class. As for organic lanes, identities are only promised while the fill's parameters and the block stay as
  they are: a new spacing, or a field moved enough to start a street from another seed, numbers streets anew, and what
  hands changed on the lots follows by place.

## Loop -- `FillLoop`

Lanes in a U, the way homes off a quiet street are reached: each lane leaves one of the block's quietest roads, runs
along it a depth in, and comes back to it, a row of homes between the two -- a single lane round a row of houses, its
mouth on the street.

- The block's outline is taken as straight runs: a corner turns more than 15 degrees, and a run bending more than 1.5 m
  off its chord is parted there too. Run k is counted from the corner at or after the one nearest the anchor.
- The runs are tried quietest first -- the road along each reaching least out from its middle, half its width and its
  sidewalk (`FDreamCityFillFrame::Streets`) -- then longest, then by k. A run along the city's boundary, water, a wall or
  a way for people on foot alone has no lane leave it.
- Along a run a lane keeps the room a road of the fill needs beside the block's from each end and 2 m more -- or, where
  more, what the junction at that corner asks of the road and what one where a lane meets it would, as the streets shape
  junctions (`DreamCity::JunctionNeed`; `FDreamCityFillStreet::StartKeep`, `EndKeep`), so a leg is never merged into the
  corner and its lane dragged across it (`DreamCity.Fills.Loop.ALanesLegsKeepFromACornerWhatItsJunctionAndTheirsAsk`),
  and a straight between the two besides: past each one's crossing the gap its stop line stands back from it, where the
  paint begins (`FDreamCityRoadSurfaceInput::MarkingGap`, 1 m), so the road between them is never all junction and the
  two never overlap on it (DCT5201; `DreamCity.Fills.Loop.ALanesLegsLeaveAStraightToEachJunctionOnTheirRoad`). A corner
  whose junction will be merged with one beside it once the city is laid (junctions nearer each other than they ask of the
  road between, `DreamCity::MergeNearJunctions`) asks what the merged junction will, from where it will stand and farther in
  along the road for as far as that is from the corner -- its roads dragged to it, an aslant one turned and asking the more --
  measured on the network the fill is laid on with its near junctions merged; else the merged junction reaches past a leg,
  too many roads for one junction, and the two are left overlapping (DCT5207;
  `DreamCity.Fills.Loop.ALanesLegsKeepWhatACornerAsksOnceItsJunctionsAreMerged`). A junction
  on the road between a run's corners -- a T whose third road leaves on the road's far side, as where a grid's line is
  merged away -- is kept from the same way, each way along the road: a leg that would stand nearer it is drawn back to the
  edge of what it keeps, toward the lane's other leg, and a lane left shorter than `MinSpan` is not laid; else the leg is
  merged into it and the road there dragged askew
  (`DreamCity.Fills.Loop.ALanesLegsKeepOffAJunctionAlongTheirRoadAsOffACorner`). A run longer than `Span` takes several,
  `Depth` apart; one shorter than `MinSpan` takes none. Each lane's stretch along the road is `Depth` in from its middle, its legs turning into it on `Radius`; its legs end on the road, where they cross it.
- A lane is laid where all of it lies in the block, clear of its holes and obstacles, as far from its edge as a road of
  the fill needs wherever it is deeper in than that -- and no nearer any other edge than its own road where it is not,
  so a leg by a sharp corner does not run along the road beside -- and clear of every lane laid before it. Else it is
  laid shallower, down to half the depth or the room a road needs, and else not at all: a deep block takes a lane off
  its far road too, a shallow one a shallower lane, a small one none.
- Lane i along run k is `H(Edge, district, "loop", face, k, i)`. Nothing is random.

```
class Lane { Width = 5m; Sidewalk = 1.5m; }
district Homes {
    Fill    = grid(Cell = (80m, 55m), Class = Local);
    Infill  = loop(Depth = 30m, Span = 90m, Class = Lane);
}
```

## Infill -- a fill inside the fill's blocks

A district's `Infill` is a second fill, a grid, an old town's lanes or lanes in a U, laid in each block its own fill (and
its patches' fills) closed: the small roads of a big city's blocks -- ways on foot through them between the buildings, with a class
`Foot = true`, or narrow lanes -- of a class of their own. The city's roads, the fills' and the patches' are planarized
and refined first, as the layout will be, and every block they close whose district (or patch) has an `Infill` is laid
again by it, keeping clear of what a fill keeps clear of. What it lays is numbered as the fill numbers its own, from the
block's anchor, but from the district's or the patch's identity with `"infill"` after it -- `H(District, district,
"infill")` -- so it never takes a number a fill gave, and from a stream seeded likewise. A road it lays is a road like any
other: it closes blocks, the lots face it, a `Reserve` with an `Area` may keep one of the small blocks it closes as a
square (`City.md`). Kept streets record it as pass 2.

```
class Passage { Width = 3m; Sidewalk = 0m; Foot = true; }
district Downtown {
    Fill    = grid(Cell = (140m, 110m), Class = Avenue);
    Infill  = grid(Cell = (45m, 400m), Merge = 30%, Class = Passage);
    Reserve = { Square(Area = 300m2 .. 1500m2): 10% };
}
```

## The roads a fill meets

A fill knows the block's roads only as the centrelines round it: not the width of what it meets, nor the junctions already
on it. Where its streets cross the outline at whatever angle the grid's turn gives them, run along a curved road the
outline bends away from, or stop where a short border was dropped, it and the layout put them right.

A grid leaves out a stretch between two crossings that runs along one of the block's own roads within the room the two need
side by side (`FDreamCityFillFrame::Room`) -- its middle there, running within 30 degrees of the way the road runs -- where it
would lie on that road: a street only its middle keeps clear of by its `MinGap` no longer keeps the stretch that runs on beside
the road, and a stretch crossing the room to the road is laid as ever
(`DreamCity.Fills.AGridLeavesOutAStreetRunningAlongTheBlocksRoadWithinTheRoomItNeeds`). Its middle need not be there: a
grid turned a few degrees off the block's roads -- its turn, or the block's axis, a little off the road -- runs the street
through its anchor out of a corner of the block along a road, and others in to a road at that slant, each lying beside the
road for the room over the sine of the slant, on the road and on the junction at its corner, though clear of it in the
middle. A stretch a metre or more of which, as it lies each half metre, runs beside the road nearest it -- nearer than that
road's reach and the fill's own (`FDreamCityFillStreet::Reach`, `FDreamCityFillFrame::Reach`), within 30 degrees of it -- is
left out as well; the boundary, water, walls and ways on foot are no roads to it
(`DreamCity.Fills.AGridLeavesOutAStreetRunningIntoTheRoomAlongTheBlocksRoadThoughItsMiddleIsClear`). Laid, such a street
met the next road a metre from the corner's junction, and the layout parted the two by taking out the piece of the block's
road between them, and with it what of that road was then a dead end. The street then ends where another crosses it, as one a merge leaves
out does.

A grid leaves out a stretch between two crossings that runs alongside an obstacle, or crosses a street beside one, nearer
than half its spacing: the street along the obstacle is the street nearest it, and the land between them takes lots --
an obstacle in the block or one cutting into its edge, which leaves it one ring as a block with nothing in it is
(`DreamCity.Fills.Obstacles.AGridKeepsOffAGroundCuttingIntoItsBlocksEdgeAsOffOneInIt`). A
raised road high enough to pass under (5.7 m and more over the ground) is no obstacle: the grid's streets cross under it,
but one that would run along it -- within 45 degrees of it, square to a stretch of its middle -- nearer than half its
spacing past the ground its class keeps open under it (its deck, sidewalks and `Clearance` either side, and the street's
own half width and sidewalk) is left out the same way: no street runs under a freeway's edge, nor in the slip of land
beside it the lots then keep off (`FDreamCityFillFrame::Overheads`). And a
street of a grid ends only where another runs on, or at the edge: one that would end at a crossing the street across left
out on both sides is left out back to the crossing before.

`DreamCity::JoinFillEnds(Frame, Result, Reach = 8 m)` runs on each fill's roads before they are laid out. An end that touches
neither the outline nor another road of the fill, and lies within `Reach` of one of them, moves to the nearest point of it,
unless the piece it adds would cross another road. A patchwork or an organic fill drops borders shorter than `MinRoad`, and
the border that ran into them is left ending where they began, a few metres short of the outline: it ends on it now. Ends
on the block's roads nearer each other than `Room` -- two streets crossing just beyond the outline -- meet at one place on
it, half way between, the nearest two first, so they make one junction there and not two whose surfaces run into each
other; not two that would come to it side by side, within 30 degrees of each other, nor a road no longer than the room;
and ends that meet already, within a centimetre, are one junction, none of them taken off it to meet another. A road keeps
its identity, its other end and its points between; ends that touch, as every grid's do, stay where they are. Joined again,
a fill's roads stay as they were joined, so a block that takes its roads again -- kept, or drawn by hand -- joins them as its
fill did; a street along an obstacle, which `MeetObstacles` lays after, is neither joined nor joined to.

`DreamCity::MeetObstacles(Frame, Result)` runs after it, so that no road a fill lays ends on nothing. Each stretch of an
obstacle's edge with a frontage -- a landmark's ground -- that the fill's roads reach gets a street along all of it, from
the block's road to the block's road, or all the way round: of the class of the first road reaching it by identity,
`H(Edge, district, "frontage", face, obstacle, first road)`. The block it closes round the landmark is its ground, open for
the lots across the street to face. Beside such a stretch the fill's other roads keep off that street as two of its roads
keep apart -- twice their own half width and sidewalk (`FDreamCityFillFrame::Reach`) -- unless they cross to it: a run of
a road that near it, not ending the road on it or on one of the block's roads, is taken out, the whole road where all of it
lies so, and an end that leaves there is carried on to the stretch the way the road runs, or straight to the stretch's
nearest point where that way misses it -- a patchwork's border passing a ground's corner ends at the corner. A part after
the first that a taken run leaves is a road of its own, `H(Edge, district, "beside", road, k)`. A road that comes nowhere so
near is left as the fill laid it, to the bit, and so is one that crosses that room to the stretch; a stretch no road
reaches has no street, and nothing is kept off it (`DreamCity.Fills.Obstacles.ARoadRunningBesideTheStreetRoundAGroundIsTakenOutThere`,
`DreamCity.City.AFillsRoadsKeepOffTheStreetRoundALandmarksGround`). A road reaching an obstacle with none -- a ramp's strip, a way on foot -- is taken back
to the nearest road that crosses it or ends on it, or left out where none does; and a road that ended on one taken back or
left out is in turn.

The steps `Conform` and `JunctionRoom` run on the network the roads fuse into, unless a city names them (`Layout.md`, the
pipeline). What they ask of a fill's roads, each only of a road a fill laid, never of one drawn by hand:

- **Alongside.** No road runs nearly parallel to a road drawn by hand -- within 30 degrees of it -- for 20 m or more
  nearer than their surfaces and 8 m more: the lots between would be slivers. Where a grid is laid along the middle ray of a
  sector between two arcs, its streets across the ray are tangents to the arcs, and near their ends they run along the arc;
  the pieces that do go.
- **Angles.** A road meets another at 40 degrees or more. One that leaves between 30 and 40 degrees is bent to run straight
  for 30 m at 40 and curve back onto where it ran, if it is long enough to spare the bend; one that would have to turn further,
  or has not the room, goes. In a sector 60 degrees wide the grid's streets along the middle ray meet each radial at 30 degrees, and
  it is those at the radials that go: the grid's other streets still reach the radial at 60.
- **Room.** Junctions get the road they ask for: where two junctions that cannot be merged need more of the road between them
  than it has, a road a fill laid at one of them goes -- the road between them if a fill laid it.
- **Ends.** A dead end shorter than 8 m, a stub past a crossing, goes.

None of it renumbers what stays: every road keeps its identity, and what goes is gone with its records. The blocks a patchwork's
patches are filled in are found before these steps run, so that a change to one road does not number every street of a patch
anew.
