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
