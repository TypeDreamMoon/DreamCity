# A city's far view

A baked city is drawn in cells, and a partitioned world streams in only those near the players. Out past them, a baked
city's far view draws every building as the few boxes of its masses -- a podium and the tower set back on it, a gatehouse
and its gate, a nave and its belfry -- for the whole city at once, always loaded, and hides those in the cells drawn now on
the GPU. A city grown as the game runs draws its own far cells instead (`Runtime.md`, Far cells).

## The masses a building is built of

Each lot's grammar keeps the masses its building is built of as it expands (`FDreamCityGrammarOutput::Masses`,
`FDreamCityGrammarMass`): a mass `comp(Faces)`, a `mesh` or a `poly` terminal builds of, standing upright, wherever it
stands -- on the ground, on another, lifted. Its bottom is kept in world X and Y, counter-clockwise, with its base, its
height, its taper, and what a roof on its top made of it: flat, or pitched and how high. A mass built of another -- a
tower on a podium's top -- is kept as large as 20 m² (`LeastNestedMass`): what stands on a roof smaller than that is its
gear. None is kept round a bend of a footprint (its frame is in the bend's straightened space; the building's pieces stand
for it), of a street's profile, or of a room's grammar. Floors are no masses: they are cells of a face's `split(Y)`.

## What a bake keeps

A bake keeps each building's masses as boxes (`UDreamCityData::FarMasses`, `FDreamCityFarMass`), in its lots' order: each
mass's bottom as the smallest box round it, of any turn, where that stands out of it no more than 2 m
(`DreamCity::Far::MostOvershoot`); else one round each of its convex pieces, those that make it worst joined until there
are no more than four (`DreamCity::Far::BoxesOf`). A box's X is its longer side, a pitched roof's ridge along it. A mass
lower than 2 m to its ridge -- a hedge, a field's crop, a garden wall -- is drawn as nothing (`LeastHeight`). A
building its grammar kept no mass of -- a landmark of meshes, a lot laid by hand -- is one box round its pieces, turned as
its lot's smallest box is (`DCF1009`, said once for the bake). The cell bake then says each box's cells, of the size it
bakes cells at (`FarMassCellSize`): the first cell its footprint lies in and up to three more along each side
(`DreamCity::Far::SetCells`); a box over more is said (`DCF1011`) and hidden where the first four are drawn.

A city baked before its masses were kept (data version `FarMasses`) is drawn round its buildings' pieces as its actor is
loaded, worked out off the game thread -- no setback, no tower (`DCF1008`). A city kept but never baked into cells is
given its boxes' cells as a bake of 128 m cells would.

## Its ground

A bake keeps the city's ground for its far view too (`UDreamCityData::FarGround`, `FDreamCityFarGround`): sampled over the
city every 8 m (`DreamCity::Far::GroundStep`; more coarsely where that would be more than 2048 squares along a side), at
each corner the height of the topmost ground there and of each square what it is -- a road (carriageways, bus and bike
lanes, crossings, viaducts' decks), a way people walk (sidewalks, plazas, paving, medians), green (parks), water, a
railway's bed, bare earth (`DreamCity::Far::GroundOf`). Markings, buildings, walls, kerbs, lamps, words and what stands in
the street are no ground. A corner nothing covers is as high as the nearest that something does. A city baked before its
ground was kept (data version `FarGround`) draws none far away.

## Drawing it

Each city's actor holds its far view (`UDreamCityFarComponent`, on `ADreamCityActor` beside its night and its leaves),
loaded with it and never streamed. It draws in games and play in the editor; in the editor's viewports only where the
component says (`bDrawInEditor`) or the project does (**Project Settings > Plugins > Dream City Far View > Draw In
Editor**, `UDreamCityFarSettings`) -- off, so that editing is not slowed, and what it draws is never what a click picks.
It is made again as its city changes or is baked again.

- **Two instanced meshes**, a box a metre each way standing on the middle of its bottom and a gable roof as large, made as
  it starts: every box one instance, scaled and turned, every pitched roof one more over its box. Not Nanite, no shadow,
  no collision, no navigation, no ray tracing.
- **Each instance's custom data** (`DreamCity::Far::Data`): its first cell from the grid's first, how many more it lies in
  along X and Y, its building's random, and the storey its bands are drawn at (none on a roof).
- **The cells drawn now**: an R8 texture a texel a cell over every cell a box lies in (no more than 256 along a side, else
  it hides nothing, `DCF1010`). A cell of its city's baked cells (`ADreamCityCellActor`), told drawn
  (`DreamCity::Drawn::OnDrawn`), is set half a second later (`Warmup`), as Nanite streams in what it draws; told gone
  (`OnGone`), at once, as nothing may stand where its pieces stood. A cell two drawers draw is drawn until both are gone.
  Only that texel is sent to the GPU.
- **Its master** (`DreamCity::Far::MasterPath`, made by the kit meshes commandlet, `-FarOnly` for the far view's alone): a
  box whose every cell is drawn folds into its own origin in the vertex shader, as the texture says, so the CPU touches no
  instance; else a muted tint by its building's random, darker in a band at each storey, both faces drawn.
- **Its ground**: a third instanced mesh, a flat patch of 16 by 16 squares a cell that has ground, the size of the cell.
  Its master (`GroundMasterPath`) lifts each vertex to the height the ground's heights (an R32F texture, read between its
  corners) give where it stands, folds a patch whose cell is drawn into its corner, and colours each pixel by what the
  ground's kinds (G8, read as they are) say is there: a road dark, a way people walk pale, green, water, a railway's bed,
  bare earth. Its bounds reach as high and low as the ground goes.
- `DreamCity.Far.Buildings 0` and `DreamCity.Far.Ground 0` hide them, to see what they cost.

## Tests

`DreamCity.Far.*`: a footprint as few boxes holding it and standing out of it little; the cells each lies in; every
listener told of a cell drawn and gone in any world; a city's buildings boxed by its bake, holding their pieces; each
building a box, hidden in the cells drawn after a moment and shown the moment they go, told of its own city's baked cells
alone; drawn in the editor only where asked. `DreamCity.Grammar.Masses.*`: the masses a building is built of, where they
stand and how high, under what roof.
