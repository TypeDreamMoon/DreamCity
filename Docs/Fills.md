# Fills

What a district lays inside a block its roads closed. Each fill is a pure function in `DreamCityElements`
(`DreamCityFills.h`): the block's outline along its roads' centrelines, an anchor and an axis, parameters and a
seed go in; roads come out, each with its parent edge identity, ending on the outline for the layout to
planarize with the roads around them.

## Identities count from the block's anchor

The anchor is the block's corner node with the smallest identity; the axis is the direction of the smallest
boundary parent edge leaving it. Fills number what they make from there -- grid lines, lattice points -- so a
block keeps its fill's identities while its boundary keeps its parent edges, however its corners move. Random
values (jitter, merges, drops) are drawn after identities are assigned, from streams seeded by them.

`DreamCity::FillFrameOf(Network, Block, District, DistrictSeed)` makes the frame from a layout's block. A fill's
roads go back into the layout as `FDreamCityRoad`s carrying the identity the fill gave them (`ParentEdge`, and
`ParentRecipe` when recipes are recorded) instead of a source GUID; the network keeps that identity for their
parent edges and cuts them into sub-edges like any other road.

## Grid -- `FillGrid`

Two families of straight streets at right angles, `Cell` apart, turned `Turn` from the axis.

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
- Which patch a later block belongs to is the patch whose site is nearest it.

## Organic -- `FillOrganic`

Lanes along the borders of a heavily jittered lattice's cells, as in an old town: they meet three at a time at
odd angles. Each border is `H(Edge, district, "organic", face, i, j, i', j', piece)` from its two cells'
lattice positions, earlier row first. `Drop` is the chance a border carries no lane, joining plots into larger
blocks. Short lanes are kept: junction merging turns their two ends into one crossing.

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
  they are: a new spacing, or a field moved enough to start a street from another seed, numbers streets anew.
