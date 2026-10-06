# Cities and zoning

`DreamCity::BuildCity(FDreamCityDefinition)` makes a city from what a `.dct` says: the roads drawn by hand, road
classes, named lines and areas, expressions, and districts with their rules. It returns the layout with every lot's
district, height, grammar and reservation.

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
   count); a reserved block is one lot whose grammar is the reservation's name and whose `lot.reserved` is 1. Its
   **lot rules** cut the other blocks.
5. Each lot draws its **grammar** from the district's weighted set and evaluates the district's **height**
   expression, each from a stream of the lot's own (`H(seed, lot seed, "zoning/grammar")`, `".../height"`): changing
   a height expression moves heights, never lots.

Differences between lots of one district belong to the grammar, through `lot.*` in its conditions.

## Expressions

Expressions are shared with the grammar (`DreamCityExpr.h`): arithmetic, comparisons, `&& || !`, `?:`, `min max
clamp lerp floor ceil round abs`, and draws (`a .. b` with an optional skew, a log-normal). Zoning answers the city's
names, measured at the block's or patch's centroid, or the lot's:

| Name | Value |
| --- | --- |
| `block.area`, `block.x`, `block.y` | the block's (or patch's) area, cm2, and centroid, cm |
| `lot.<name>` | the lot's values: area, frontage, depth, corner, ... |
| `noise(Scale, Octaves, Seed)` | the city's noise field there, in [0, 1] |
| `dist(Name)` | cm to the nearest road of that class, or to the named line or area |
| `inside(Name)` | 1 inside the named area |

A district's `Where` draws, if it draws at all, from a stream of the block's own.
