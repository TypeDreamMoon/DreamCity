# The building grammar

A `.dcg` grammar grows a building on a lot. The front end (`DreamCityCompiler`, `DreamCity::Dcg::Compile`) turns
source text into a compiled grammar; the interpreter (`DreamCityGrammar`, `DreamCity::Grammar::Expand`) expands one
lot with one compiled grammar and one kit into mesh instances, polygons and roof lines. Expansion is a pure function
of those three inputs: no shared state, any thread, the same output to the bit. A `.dcg` file also holds street
profiles, which dress roads with the same rules and the same interpreter ([below](#street-profiles)).

## The compiled grammar

`FDreamCityGrammarIR` is plain USTRUCT data (UPROPERTYs throughout), meant to be held by the grammar asset and
serialized by tagged properties; nothing in it is a pointer. It holds:

- `Symbols`: each with its `Size` (an expression, or `bSizeAuto` with the kit slot it measures), `bScalable`, whether
  a rule gave `Scalable` at all (`bScalableGiven`), and its rules in declaration order. Size belongs to the symbol,
  not a rule: a split fits a symbol before it knows which rule will apply.
- `Rules`: a condition, operators (`FDreamCityGrammarOp`: a kind, argument expressions, flags), and one tail --
  successors (one or more, all from the same scope), a weighted pick, `comp`, `split` (with its fit string already
  parsed), a terminal (`mesh`/`poly`), `nil`, or nothing.
- `Expressions`: every expression of the grammar as nodes in one array, referring to each other by index.
- `Consts`, the header's `Kit`, `Modulus`, `Palette`, `MinFrontage`, and `Start` (the `Lot` symbol); a profile's
  `bProfile`, `Align`, `MinWidth` and `bReverse`, its `Start` the `Section` symbol.

Units are folded at compile time: lengths in cm, areas in cm2, angles in degrees, `10%` is 0.1. Kit references stay
names until expansion, so one compiled grammar works with any kit that has its slots; pass a kit to `Compile` to have
them checked as well.

## Expressions

Numbers with units, `true`/`false`, `+ - * /`, comparisons, `&& || !`, `c ? a : b`, ranges `a .. b` (a uniform draw)
with an optional shape `~ skew(k)` (u^k), `a ± b` for the range `a - b .. a + b`, and the functions `rand min max clamp lerp floor ceil round abs lognormal`.
Dimensions are checked: a length plus an angle is an error, a length times a length is an area. A bare `0` goes with
any dimension. Readable values:

| | |
| --- | --- |
| `lot.<name>` | the lot's `Values` -- in a street profile, on a door's ground, those of the lot the door leads out of (Occupying below); `area`, `frontage`, `depth`, `corner`, `inner` are measured from the footprint when not given. Zoning adds `height`, `reserved`, `landmark`, a district's `street_setback`, `side_setback`, `rear_setback` and `coverage`, a field's `field` and `hedge`, a town wall's lots' `wall`, `gate` and `opening`, a skybridge's lots' `bridges` and `bridge_floor`, the lots a walkway runs along `walkway`, a flag lot -- an inner lot that reaches a street through a pole -- `flag` (from the layout), a shop's lot `shops`, `brand` and `sign_band` (`City.md`, Shops and brands), a lot where the city's field `Advertising` lets its building advertise `advertising`, the field as the lot has it, read whether or not the city declares the field (`City.md`, Adverts), and the pieces of a building a way passes through `through` and `over` (`City.md`); what the rules of a piece under a way (`through` without `over`) place on its roof or over it is left out, the way running there. A value the city writes only on the lots it is so of -- `over`, `walkway`, `bridges`, `bridge_floor`, `through`, `claimed`, `reserved`, `landmark`, `field`, `hedge`, `wall`, `gate`, `opening`, `tower`, `flag`, `shops`, `brand`, `sign_band`, `advertising` -- is 0 on every other; any other value a lot does not have is 0 too, with a warning (DCG5051). The setbacks and coverage are applied before the first rule: `Lot`'s scope is the footprint they leave, while `lot.area`, `frontage` and `depth` stay the lot's |
| `scope.size.x/y/z`, `scope.index`, `scope.count`, `scope.first`, `scope.last`, `scope.level`, `scope.elevation`, `scope.inradius`, `scope.bend_in` | the current scope; `level` is the index of the last vertical split; `elevation` how high the bottom of its box stands over the lot's base -- over the road in a street profile -- so that a face of a wall that starts in the air, above a lower neighbour where the two share the wall, can be told from one that starts on the ground; `inradius` how far its polygon reaches in from its edges at most, the radius of the largest circle it holds, so that a rule can ask whether `offset(-4m)` leaves anything -- a thin or bent footprint may have a large box and no room; `bend_in` how far, in all, the outline under a scope on a face round a bend (below) turns in at the inside corners its length reaches past, degrees -- 0 on a straight face, or round a bend that only turns out -- what pieces standing out in front of it close up by there, by about 2 x their depth x tan(half of it), so that a row of tables can be spaced to keep its gaps (`DreamCity.Grammar.Comp.AScopeReadsHowFarItsBendTurnsIn`) |
| `edge.<Category>`, `edge.<tag>` | the footprint edge under the scope (or, in `setback` and `roof` arguments, the edge being worked on); the layout tags an edge `boundary` along the city's edge or a shore, `wall` along a town wall, `gap` along a gap between lots, where a building builds a blind wall of its own -- the library's put no door or window there, and a downpipe at each end (`Layout.md`, Lots) -- and `open` with `plaza`, `park` or `water` an edge that faces open public ground, which is `Front` (`Layout.md`, Open ground) |
| `edge.start_turn`, `edge.end_turn` | how far the outline turns where the side face the scope is of -- or the edge `comp(Edges)` gave -- begins and where it ends, degrees: 90 at a square outside corner, -90 at an inside one, 0 for a scope of no side face or edge; so a corner piece tells the two apart (`DreamCity.Grammar.Comp.AFaceReadsHowItsOutlineTurnsWhereItBeginsAndEnds`) |
| `Kit.<Slot>.Size.x/y/z` | a kit slot's size |
| `dist.Front`, `dist.Side`, `dist.Back`, `dist.Party`, `dist.<tag>` | how far, cm, in plan, the middle of the scope's box is from the nearest edge of the lot's footprint of that category, or with that tag (`edge.<tag>` above): 10 km where the lot has none. A scatter's places read it where each lies, so what it strews can thin out away from the street (Scattering, below) |
| `field.<Name>` | the city's field (`City.md`, Fields) as the lot has it: read once, at the centre of its footprint, before it grows -- what a hand painted there over what its district gives it, else the field's default -- and kept on the lot (`FDreamCityLot::Fields`), so a city grown at run time reads what the bake read; `field.<Name>.max` and `.min` are the same. A profile reads it where it lays a piece instead ([below](#street-profiles)) |
| `season.<Season>` | the season the city is dressed for (`City.md`, Seasons): `season.Autumn` 1 in autumn and 0 in any other season -- `Spring`, `Summer`, `Autumn` and `Winter` -- read as a field of the city's the same everywhere, kept on the lot as its fields are; 0, unsaid, in a city dressed for none |

A `const` may use numbers, kit sizes and earlier consts only. Draws come from the stream of the scope they are
evaluated in, left to right.

## Switches and groups

A symbol's rules are tried in the order they are written, the first whose condition holds -- `when`, or none -- applying.
Two ways of writing them the compiled grammar holds as the rules they stand for:

**switch.** `Mass -> switch (lot.area) { case < 200m2: Small  case < 800m2: Medium  else: Large }` is the rules
`Mass when lot.area < 200m2 -> Small`, `Mass when lot.area < 800m2 -> Medium` and `Mass -> Large`, in that order, and grows
what they grow to the bit. A case compares the subject by `<`, `<=`, `>`, `>=`, `==` or `!=` -- by `==` where it says
none; without a subject, `switch { case lot.height > 30m: High  case lot.frontage > 20m: Wide }`, each case is a condition
of its own. A case's rule takes the rule's own condition and attributes, and its operators before the switch, then the
case's body, operators and a tail: `Mass when lot.tower > 0 -> extrude(3m) switch (...) { ... }`. `else` is the last case,
the rule with the rule's own condition; without one, a scope no case holds for goes on to the symbol's next rule. The
subject is read again for each case, so it cannot draw (DCG2040): a weighted choice, `{ A: 1, B: 2 }`, draws once. Nothing
follows a switch, and a case's body is not one.

**Groups.** `L00 { Cell -> ... }` writes the rules in its braces as its own symbols', qualified by its name: a rule of
`L00.Cell`. A rule reads a name -- a successor, an entry of `comp` or of a weighted choice, a symbol of a fit string -- in its
own symbol's group first (the rule of `L00` reads `Cell` as `L00.Cell` where the group `L00` holds one), then in each group
it is written in, inner first, then at the grammar's top; a successor or a fit string may name one in full, `L01.Pane`. So
each floor of a building can have a `Cell` of its own instead of prefixing its symbols by hand, and a group holds groups
of its own. A const belongs to the grammar, not to a group. The compiled grammar's symbols are named in full.

```text
grammar Floors
{
    Lot -> extrude(8m) split(Z) "[L00][L01][Cap]"
    L00(Size = 3m) -> split(X) "[Cell]*"
    L00 {
        Cell(Size = 2m, Scalable) -> mesh(Kit.Shop)
    }
    L01(Size = 4m, Scalable) -> split(X) "[Cell]*"
    L01 {
        Cell(Size = 3m, Scalable) -> Pane
        Pane(Size = 1m, Scalable) -> mesh(Kit.Window)
    }
    Cap(Size = 1m) -> split(X) "[Cell][L01.Pane]"
    Cell(Size = 1m, Scalable) -> mesh(Kit.Parapet)
}
```

## Scopes and operators

A scope is a frame -- an origin and three unit axes, a proper rotation -- and geometry in its local coordinates,
shifted so its bounding box starts at the origin; `scope.size` is that box. Every planar scope has its normal on
local Z:

- a **footprint**: the lot's polygon, X along its front anchor edge (`Polygon[0]` to `Polygon[1]`), Z up;
- a **mass**: a footprint extruded along Z, its top optionally scaled about its centroid by `taper`;
- a **face**: a planar polygon; a side face has X along its footprint edge, Y up the wall and Z out of it. The
  engine's frame is left-handed, so `split(X)` runs right to left as seen from outside -- the first cell of
  `"[A][B]*[C]"` is at the right -- and `split(Y)` climbs;
- a **roof**: the faces the roof operator made.

| Operator | Applies to | Does |
| --- | --- | --- |
| `setback(Street, Sides, Rear)` | footprint, mass | moves each edge in by the distance for its category (Front: Street, Back: Rear, the rest: Sides), evaluated per edge; a negative distance moves it out. On a concave footprint a needle narrower than its two setbacks goes, an edge moved in across a neck narrower than its distance cuts it there and the larger part is kept, and two edges at different distances that run on almost straight step rather than meet far off -- and a convex one moved out, whose corners would otherwise reach far off, steps too |
| `offset(D)` | footprint, face, mass | moves every edge out by D (in when negative). Before and after it, as before and after a setback, a spike -- an edge that runs straight back along the one before, enclosing nothing -- is taken out, the edge that runs on keeping its category |
| `fillet(Radius)` | footprint, untapered mass | rounds each convex corner to an arc of Radius -- less where the arc would take more than half of either edge -- in steps of 10 degrees at most, the arc's first half its incoming edge's and its second half its outgoing edge's, so `comp(Faces)` runs each face on round its half of the corner: a curved facade, bent as a face round a bend is (below), and with a radius as large as the lot a round end. A concave corner, and one that hardly turns, is left as it is (`DreamCity.Grammar.Fillet.RoundedCornersBendAFaceRoundEachHalf`) |
| `extrude(H)` | footprint, face | becomes a mass of height H along Z |
| `translate(x, y, z)` | any | moves the scope along its own axes |
| `size(x, y, z)` | not a roof | sets the box; a length is absolute, a plain number a factor; geometry scales with it |
| `taper(Top)` | mass | the top shrinks by the factor about the centroid |
| `rotate(Axis, Angle)` | any | turns the scope about its own axis through its centre |
| `roof(Type, Pitch, Overhang, Gable)` | level footprint, top face, mass (its top) | see Roofs |
| `comp(Faces, Bend, Wrap) { ... }` | mass, roof | see below; a roof's ridges and hips too |
| `comp(Edges) { ... }` | footprint, mass | each edge -- of a mass, round its top -- a line in its edge's category: see below |
| `split(Axis, Override, Fit) "..."` | footprint and face along X/Y, mass along X/Y/Z | fits the string along the axis; each piece is a cell of the scope |
| `mesh(Kit.Slot \| "path", Fit, Mirror, Material, Tint, Place, Offset, Tags, Footprint, Stage, Slide, Limit, Scale, Grime, Rank, Takes, Shown, Rounds)` | any | places a kit piece in the scope's box (each face of a roof); a pack's pieces together, the pack placed as a slot of its box (`Kits.md`, Packs) |
| `poly(Material)` | any | emits the scope's polygon (each face of a mass or roof) |
| `point(Tags, Place, Offset, Facing, Size, Word, Material, Footprint, Stage, Slide, Limit, Rank, Ad, Lit, Takes, Shine, Cone, Reach, Bright, Source, Shape, Enter, Every, Width, Length, Touch, Users, Event, Anim)` | any | marks a place people go to: a door, a stop (Points below); or one someone uses, a seat, a lean, a lie, a use or a stand (Points someone uses, below); or a sign's face, `point("sign", Size = ...)`, where the city's words are written (Signs below); or an advertisement's, `point("ad", Size = ...)`, where a picture of the city's is shown (Ads below); or a light, `point("light")`, shining at night as it says (Lights below) |
| `walk(Min)` | any | marks the scope's box a way people walk along its Y, kept clear `Min` wide; nothing is drawn (Walks below) |
| `interior(Kind, Height, Wall)` | level footprint, level face (a mass's bottom), mass (its base) | keeps the scope's polygon as the floor of a room of `Kind` -- a shop's -- for the city to cut and furnish; nothing is drawn (Interiors below) |
| `keep(Door, Aisle)` | any, in a room grammar | keeps the ground before the room's doors and an aisle from its main door to its middle clear of what is laid under the scope (Room grammars below) |
| `lining(Window, Door, Staff) Symbol` | a wall's face, in a room grammar | the wall less its holes, as upright pieces of `Symbol`'s set back to meet its facade; each hole growing the symbol its kind names (Room grammars below) |

Polygon operations keep, on every edge, the footprint edge it came from, so a face keeps its category through
setbacks and splits. Edges a split cuts count as Side.

**comp(Faces)** gives one side face per footprint edge in its edge's category, then Top and Bottom. Ordinals count
counter-clockwise from the polygon's first edge within each category. A category not named builds nothing.

A street's curve comes to a lot as many short edges, and a face per edge would give each a few modules of its own,
broken at every corner. So neighbouring edges of an upright, untapered mass are one face round the bend when they are
of one category other than Party, face the same road or neighbour with the same tags, and turn by no more than `Bend`
where they meet (20 degrees unless `comp(Faces, Bend = 30deg)` says; `Bend = 0deg` gives every edge its own face).
The face is the bend straightened, as long as its edges together, so a split fits its modules to the whole curve; the
run's ordinal is counted where it starts, the run holding the polygon's first edge first. What the face holds is
placed straight, then bent back onto the edges: a kit piece on the chord between where the edges are at the two ends
of its box, turned along it, and a polygon cut where the edges meet, each part on its own edge, its texture running on
across the cut. At a convex joint the edges stand out of a chord -- a 5 m module on a 25 m curve, 12 cm at its middle --
and the polygons, and the pieces laid with `Fit = Deform` (bent along the edges instead of laid on a chord, Terminals
below), follow the edges exactly. A piece whose fit fills its box (`Stretch`, `Tile`, and `Deform` whether or not it ends
up bent) is the wall, and stays on its chord: stretched modules make the polyline of their chords, one surface, meeting at
the ends of their boxes. A piece at its own size (`None` or `Center`, with or without `Place` and `Offset`) is decor in
front of a wall, and would sink into a bent one, or into a polygon, there; it is moved out of the building, along the
face's outward axis, by as much as the edges stand out of its chord over what it fills of its box -- the most under a
window centred in a bay that spans a joint, and only as much as where it is for a piece narrower than its box. The edges
lie outside every chord, so that clears a wall of chords too. Nothing moves on the inside of a turn, where the edges lie
behind the chord, nor along a stretch that runs straight, and a scope that is not bent is what it was to the bit. A point
goes onto the bend where it stands, whatever its scope's box (Points, below). A mass under such a face (one extruded from
it) is bent with it, and its own comp gives a face per edge.

Wall modules usually stand out of the face they are laid on, and two that meet at a convex corner then leave a notch
there as deep as they stand out. `comp(Faces, Wrap = 20cm)` carries every side face on past its end by that much where
it turns a convex corner onto another side face that is built -- not a shared wall, not a category left out -- so its
last module closes the corner. Concave corners and faces of a leaning or tapered mass are left as they are; the face
is longer by Wrap, and its split fits its modules to that.

Shared walls (Party edges): with a `Party` entry, the owning lot builds the common height range, `PartyBottom` to `PartyTop`
walls (Party edges): with a `Party` entry, the owning lot builds the common height range, `PartyBottom` to `PartyTop`
above its base; the other lot builds nothing in that interval. Exposed parts below and above it are each building's
own Side faces, or one full Side face when the buildings' height ranges do not overlap. A Party edge always takes a
Side ordinal, so a neighbour's height never renumbers other side faces. The upper face keeps `side.n`; an additional
lower face uses `side.n.below`, with the same category ordinal, to keep its instances distinct. Without a `Party` entry the shared edge is
built as Side by both lots, with a warning. On a roof, `Top` is each facet and `Side` each gable end or step, and `Ridge`,
`Hip` and `Valley` each ridge, hip and valley: a line, X along it and Y up across it, with no extent but its length.
A mesh stands on a line, the line running through the middle of its depth; `Fit = Tile` repeats it along the line, as
ridge tiles are laid. A line cannot be split.

**comp(Edges)** gives each edge of a footprint -- on the ground -- or of a mass round its top -- scaled by its taper -- as a
line in its edge's category, `Front`, `Side`, `Back` or `Party`: X along it counter-clockwise, Y up across it (up the wall
on a mass), Z out of the building as a side face's, no extent but its length. A kerb along a lot's edges, a cornice round a
building's top: `Base -> comp(Edges) { Front: Kerb  Side: Kerb  Back: Kerb }`, `Lot -> Base Building`. Ordinals count
counter-clockwise from the polygon's first edge within each category; an edge a split cut is Side; a shared edge is Party,
and built only where the comp names Party -- not as Side by both lots, as a face is. Each edge is a line of its own, round a
bend too, and nothing is carried past a corner: `comp(Edges)` takes neither `Bend` nor `Wrap`. A mesh stands on it as on a
roof's line, the line through the middle of its depth (`DreamCity.Grammar.Comp.EdgesAreLinesAlongAFootprintAndRoundAMassTop`).

**Terminals.** `mesh` scales the slot to the box (`Stretch`, the default; a face's depth keeps the piece's own),
places it at its own size (`None`) or centred (`Center`), divides the box into `round(length / piece)` equal cells
along X and Y (`Tile`), or stretches it and bends its mesh along the curve of a bent scope (`Deform`, below). On a polygon that is not its own box -- a roof facet over a lot that is not a rectangle, a
hipped end -- a cell wholly inside is a piece, and a cell its edge crosses is cut to the polygon and drawn flat at the
piece's depth, in the piece's first material (the rule's or the slot's, else the mesh's own): the tiling ends where
the polygon does instead of stepping round it. A slot that names a `Flat` material (`Kits.md`) is drawn as the surface
it tiles, one polygon in that material over the whole scope, and lays no piece. Expanded for an offline render
(`FDreamCityExpandOptions::bOffline`) a tiling lays its pieces, a `Flat` slot's too, and a cell its polygon's edge
crosses is the whole piece with a `Clip` -- the part of its cell inside the polygon -- that the bake cuts its mesh to.
A piece at its own size (`None`, `Center`) in a scope whose polygon is not its own box stands only where the polygon
holds it: where the polygon's edge would cross the piece within the box, the piece is left out. Plant set out in rows
across a roof's box does not stand on the edge of a roof that is not a rectangle; what reaches past the box itself is
the rule's to say. A polygon's texture runs along its scope's X and Y from its origin, cm; a flat or cut part of a piece whose slot knows
its top's texture (`Kits.md`) is textured as the piece would be there. The
slot's pivot is honoured; `Mirror` flips the piece along X within the same box. `Place = p` stands the piece at its own
width across the scope, `p` of the way along what the scope leaves it -- 0 at its start, 0.5 centred, 1 flush with its
end; out of that range it is clamped, with DCG5060 -- the fit still deciding Y and Z; it does not go with `Tile`.
`Offset = (x, y, z)` moves the placed piece, or each tile, along the scope's axes. Where a piece goes in its box is
`DreamCity::Grammar::PlaceInBox`, in the scope's axes; the interpreter places every piece through it, and the kit
editor's 3D view does too (`Kits.md`). A kit category draws one of its slots by weight. `Material` is a material's path
or one of the kit's palettes, and goes over the piece's first material slot; the others are as the kit's slot says
(`Kits.md`, Materials and palettes). `Tint` tints the pieces with the kit's colours: one, `Tint = Rust`; any of several,
`Tint = palette(Rust, Slate, Moss)`; or by weight, `Tint = { Rust: 3, Slate }`. Each piece draws one from
`H(H(lot seed, instance), "tint")`, its own stream, so the same piece is always the same colour and adding or changing
colours moves nothing (`Kits.md`, Colours). A colour the kit does not have is an error when the kit is known
(`DCG2070`) and leaves the piece untinted when it is not.

`mesh` takes its piece first, the rest by name:

| | |
| --- | --- |
| `Ref` | `Kit.<Slot>`; `Kit.<Category>`, one of its slots drawn by weight; or an asset's path, placed unscaled |
| `Fit` | `Stretch`, the default, `None`, `Center`, `Tile` or `Deform` (above; Deforming, below) |
| `Mirror` | true flips the piece along X within its box |
| `Material` | a material's path or one of the kit's palettes, over the piece's first material slot |
| `Tint` | the kit's colours the piece draws one of: `Rust`, `palette(Rust, Slate)` or `{ Rust: 3, Slate }` |
| `Place` | from 0 to 1, where across the scope the piece stands at its own width; not with `Tile` |
| `Offset` | `(x, y, z)`, how far the placed piece, or each tile, moves along the scope's axes |
| `Tags`, `Footprint`, `Stage`, `Slide`, `Limit`, `Rank`, `Takes` | how what it lays is settled among the rest of the city's dressing (Settling, below) |
| `Scale` | a factor over 0 the placed piece is made bigger by along every axis, about its own origin, after `Place` and `Offset` -- a tree by its trunk's foot, a leaf by its middle; any other is 1, with DCG5060 |
| `Shown` | `Day`, `Night`, `Closed`, `Open` or `Always`, the last unless it says: when the piece is drawn -- by day alone, what is set out, a cafe's tables; by night alone, what is packed away, its chairs stacked -- each switched as the city's night falls and lifts (`Runtime.md`, By night), its points off while it is not drawn (`Interaction.md`, A city's); or while its lot's shop is shut, a shutter, or while it is open, by its shop's hours, in a material that keeps them (`Life.md`, Shutters); a pack's piece that says its own `Shown` keeps it (`Kits.md`, Packs) |
| `Rounds` | `R1`, `R2`, `R3` or `RF`, or some of them, as in `(R1, R2)`; every round unless it says: the rounds of a game the piece is drawn in, switched as the game says its round, colliding only then and no part of the navigation the city bakes (`Runtime.md`, Rounds); a lot's variant keeps it within its rounds (`City.md`, Variants) |
| `Grime` | from 0 to 1, how worn the piece is drawn (`Kits.md`, Grime), out of that range clamped with DCG5060; with none it is as grimy as its place is let go, `1 - field.Upkeep`, where the city declares the field `Upkeep` (`City.md`, The district's character) -- its lot's, or along a road where the middle of the scope's box lies -- and clean where it does not, so a city that says nothing of its upkeep is drawn as it was |

With its grime each piece keeps how high its origin stands over its ground, which the grime is laid from: its lot's base
for a building's, the carriageway or the sidewalk under it for a profile's. A decal (`Kits.md`, `Decal = true`) takes no
grime, and lies on level ground only: in a scope that is not level -- a wall's face, a roof's slope -- none is laid, with
DCG5061, said once where the rule is.

**Scattering.** `scatter(Spacing, Density, Margin) Symbol` strews a level or an upright scope -- a footprint, a face, a strip
a split cut -- with places, each a scope of its own that `Symbol` grows: leaves along a gutter, litter by a bin, stains on a
lane. The places are an ordered dither (`DreamCity::Scatter`, `DreamCityScatter.h`): one pattern of about 1024 points on a
square that wraps, none nearer another than its spacing and the square filled with them, ranked as they spread -- each next
the point farthest from those ranked before it -- scaled so that no two are nearer than `Spacing`, and laid tile after tile
over the scope's plane: a level scope's from the world's origin along its X and Y (a profile's from where its road starts,
`road.u` along Y), an upright one's from its own origin along its own axes. A place is kept where it lies inside the scope's
outline, `Margin` (0 unless it says) or more in from it, and where its rank -- each tile's turned by a shift of its own,
drawn for the scope -- is under the `Density` there (1 unless it says), evaluated in the place's own scope. So no two things
one scatter strews are nearer than `Spacing`; more density keeps every place less kept and adds more; and as the pattern
lies where it lies whatever is strewn over, a scope changed at one end changes the places near that end alone. `Spacing` is
meant to be a constant: drawn or read where the scope is, the pattern is scaled anew with it; one that is not a length over 0
strews nothing, with DCG5060. A scope whose box would try more than 65 536 places strews none, with DCG5023.

Each place is a square scope `Spacing` across, centred on it in the scope's plane, its axes the scope's: `Symbol`'s rules
run in it, `rotate(Z, 0deg .. 360deg)` turning it and a weighted pick choosing what lies there, `field.*` and `dist.*` read
where it is. Its path is `.../Symbol[tx.ty.k]` -- `tx` and `ty` its tile, `k` its point of the pattern -- so its identity and
its stream are its own and no other place's: strewing more or less, or over more or less, changes nothing at a place that
is kept either way. What `Density` draws is drawn in a scope thrown away, and does not move what the place's rules draw.
`scope.index` and `scope.count` count the places kept, in the order of their paths. A scatter is for one kind of thing:
things of different sizes are strewn each by a scatter of their own, and what one strews is not kept clear of what another
does -- the city settles that (Settling, below). `scatter` applies to footprints and faces; a mass, a roof or a line is
DCG5002.

```text
    // Leaves, paper and butts in the gutter by the kerb, thicker by it and where the street is let go.
    Gutter(Size = 40cm) -> scatter(Spacing = 20cm, Density = (1 - field.Upkeep) * lerp(1, 0.3, dist.kerb / 40cm)) Dropped
    Dropped -> { Leaf: 6, Paper: 1, Butt: 1 }
    Leaf  -> rotate(Z, 0deg .. 360deg) mesh(Kit.Leaf, Fit = Center, Scale = 0.45 .. 1.0, Tint = { Umber: 3, Rust: 2, Ochre: 2, Sere })
    Paper -> rotate(Z, 0deg .. 360deg) mesh(Kit.Paper, Fit = Center, Scale = 0.4 .. 1.2, Tint = { Chalk: 2, Bone: 1 })
    Butt  -> rotate(Z, 0deg .. 360deg) mesh(Kit.Butt, Fit = Center, Scale = 1 .. 2.5)
```

**Occupying.** `occupy(Of, Reach) Symbol` holds ground for an occupant, and `Symbol` grows on it: what a shop sets out before
its door, what a household hangs out in its yard, a stall's stretch of pavement. Each occupant holds ground of its own, no
other's: what is laid on it is its occupant's, and the city settles it there (Settling, below; `City.md`, Settling).
`occupy()`, `Of = Scope`, holds the scope's own ground -- a lot, a yard, a square's piece, a cell a profile's split cut --
the scope holding it, `Symbol[held]`. In a street profile, a band of its section along the road holds ground by the ways out
along it, on its side of the road: `Of = Door` by each door into anything, `Shop` by each shop's, `Home` by each home's
(`FDreamCityConnection::Door`). A door whose path crosses the street line along the band holds the band either side of its
own way, each to the next way out that way -- halfway to a door, to a driveway's edge, never over a way's own ground -- and
`Reach` (6 m unless it says) at most: two scopes, `Symbol[<door>.0]` before it along the road and `Symbol[<door>.1]` after
it, `scope.index` 0 and 1, what is shorter than 10 cm none. Their identities and their streams hang off the door's place in
the band, so the same door sets out the same, however the rest of the street changes. The ground each holds is the output's
(`FDreamCityGrammarOutput::Territories`, its outline bent onto the road with the rest), and every piece and point laid on it
says whose it is (`FDreamCityGrammarSettle::Territory`)
(`DreamCity.Life.Occupy.AScopeHoldsItsOwnGroundAndAShopEitherSideOfItsDoor`). A grammar holds no doors' ground
(`DCG5063`), and a scope that is not level -- a face, a roof -- holds none (`DCG5064`).

On a door's ground, and in what grows on it, `lot.*` is the lot the door leads out of, as that lot's own grammar reads it --
what zoning set, and its area, frontage, depth, corner and inner measured -- so what a shop sets out can follow the shop:
`SetOut when lot.height > 12m -> ...` sets out a grander front before a taller building, each door by its own. Only what
nothing reaches but through a door's ground may read it -- what `occupy(Of = Door, Shop or Home)` holds the ground for and
what that leads to; a rule whose symbol is reached anywhere else along the road, where there is no lot, or only through a
scope's own ground, is told so (`DCG2040`). A door that leads out of no lot reads 0, and says so
(`DreamCity.Life.Occupy.ADoorsGroundReadsTheLotItsDoorLeadsOutOf`).

```text
    // A cafe's ground before each shop's door, as deep as the sidewalk spares beyond its furniture and a walk half its
    // width -- 2.44 m at the least -- then the walk, then the furniture by the kerb.
    RightWalk(Size = road.sidewalk) -> split(X) "[RightCafe][RightPath][RightKerb]"
    RightCafe(Size = max(0, road.sidewalk - 1m - max(0.5 * road.sidewalk, 2.44m))) -> occupy(Of = Shop) Cafe
    RightPath(Size = 1m, Scalable) -> walk(Min = 1.5m)
    RightKerb(Size = 1m) -> nil
```

**Points.** `point("door")`, or `point(("seat", "shade"))`, marks a place on the ground of each box of its scope -- at the
foot of a side face, in the middle of a level one (a footprint, a top, a road's section) -- `Place` of the way across it
(the middle where none is given), moved by `Offset` along the scope's axes. It faces out of a side face, along a level
scope's Y, or the way `Facing = (x, y, z)` says in the scope's axes; it stands upright, its way made level -- but a sign's or
an ad's face that `Facing` leans up or down out of its scope's level, along a level scope's Z or an upright one's Y, keeps the
lean, its X the way it looks and its Z the world's up as it lies on the face (`FDreamCityGrammarPoint::bLeans`), bent onto a
road leaning still, and what is written or shown there lies on the face: a board on the pavement leaning back, a sign high
up looking down at the street; one that looks all but straight up or down stands level as before, and so does a face that
looks level however its scope is bent or settled
(`DreamCity.Grammar.Signs.ASignsOrAnAdsFaceThatLeansKeepsItsLeanAndItsWordsLieOnIt`). In a bent scope
it goes onto the bend where it stands, not where its scope's box does: one as wide as its `Size` -- a sign's, an ad's or a
screen's face, a plate -- on the chord between where the edges are at its two ends, moved out of the building by as much as
they stand out of that chord between them, and one of no width -- a door, a light -- onto the edge under it. So a sign over
the middle of a long front round a bend lies on the fascia under it, not on the chord of the whole front, turned from it
and moved out of it (`DreamCity.Grammar.Deform.APointRoundABendStandsWhereItIsOnTheFront`). On the inside of a turn a wall
laid on its chord stands in front of the edges by as much as the chord does, a few centimetres over a module's width, and
a point of no width there as far behind it. Its tags are words; `door`, `drive`, `entry`, `seat` and `stop` -- and
with a door, `shop` or `home`, what it opens into whatever its lot is for (`City.md`, Ways out) -- the
city reads itself (`FDreamCityPoint`, `DreamCityData.h`) -- a `door` and a garage's `drive` met to the street they face
(`City.md`, Ways out) -- a profile's `signal`, `wire`, `light`, `name`, `word`, `title`, `timetable` and `barrier` too, a `sign`, a building's or its dressing's, a building's `light` over a shop's front, a corner's `directions`, and anything's `screen`, a screen's face as big as its `Size`, kept with it for a game to draw a live picture over (`Runtime.md`, What the asset keeps)
(Corner profiles, Overhead wires, Name plates, Signs, Direction signs, below; `Runtime.md`, By night), any other is a game's. A point is a terminal: a door with its mesh is two
successors, `Door -> Leaf Way`, `Leaf -> mesh(Kit.Door)`, `Way -> point("door")`. What it marks comes out in
`FDreamCityGrammarOutput::Points`, its identity H(Instance, scope) of the path `.../point[n]`, and the bake keeps it
(`Project.md`); nothing is drawn.

**Points someone uses.** A point whose tags name a seat, a lean, a lie, a use or a stand -- `point("seat")`,
`point(("seat", "shade"))` -- is a point someone uses (Kits.md, How a piece is used), and says how as a kit's point does:
`Enter`, the sides it is come to from along the scope's axes, a direction or a tuple of them, `Enter = ((0, -1, 0), (1, 0, 0))`;
`Width` and `Length`; `Touch`, where a hand touches what is used, from the point along the scope's axes; `Users`, `All`,
`Players` or `People`; `Event`, a gameplay tag's name; `Anim`, a word; and `Every`, laid again every so far along the scope's X,
as many as fit in each box, half a step in from each end, `Place` left to the row -- a planter's edge or a wall's top sat on
along its length:

```text
PlanterEdge -> point(("seat", "shade"), Every = 60cm, Offset = (0, 0, 45cm), Facing = (0, -1, 0), Enter = (0, -1, 0))
```

Its first tag that is a kind is its kind, the others its tags. None of them is said of any other point (`DCG2006`), and a box
shorter than `Every` lays none, which is said (`DCG5080`, a warning). One of a row is the row's, its identity of the path
`.../point[n]/k`; a point alone is as it always was. The bake keeps such points with how the city's pieces are used
(`UDreamCityData::Interaction`), not among the places: a bench of a kit that says its seats needs no point beside it, and the
library's have none.

**Lights.** `point("light")` marks where a light stands at night (`Runtime.md`, By night): a street profile's lamp's, under
its lens, or a square's column's -- on no lot, a street light -- or a building's over a shop's front, on its lot. Saying
nothing more, it shines as the night's street lights or shops' lights do: a spot straight down in the night's cone, as far and
as bright as the night says. It may say how it shines instead (`FDreamCityLampLight`): `Shine = Down`, a spot straight down,
as unsaid, or `Round`, a light all round -- a column of light's, which lights the ground round it and the walls and the trees
too, up to its reach, where a spot down lights the ground alone; `Cone = (inner, outer)`, a spot's half angles, full within
the inner and none past the outer, the outer 80deg at most -- the engine's -- and the inner within it, Down's alone;
`Reach`, how far its light reaches; `Bright`, how bright it is of the night's street light's or shop's light's `Intensity`,
times the city's `Lamps` or `Shops` as every light is; and `Source`, how far round its source is, so a light low over the
ground is not too bright at its foot. What it does not say is the night's: `Shine = Round, Reach = 14m` is as bright as a street
light from no source. A light near a mesh stands beside it, not in it: the lights cast shadows, and one within what stands
round it -- a column's within its cap -- lights a ring round a dark middle, if anything; the library's `MarketSquare` stands
each column's light 40 cm off its axis, at 3.3 m, shining all round out to 16 m, 0.7 as bright as a street light, from a
source 25 cm round (`DreamCity.Library.Life.ASquaresColumnsShineAllRoundFromBesideThem`). Any of them on a point no light,
`Cone` on one shining `Round`, a cone of one angle, and a plain value out of what a light can be -- an outer angle over
80deg or none, an inner over the outer, a `Reach` of nothing, a `Bright` or a `Source` under nothing -- are errors
(`DCG2006`); a value drawn or read out of it is made what it can be as the light is marked, and said
(`DreamCity.Night.Light.APointSaysHowItsLightShines`).

**Settling.** What the street profiles and the grammars of open ground lay is the city's dressing, gathered in one list
(City.md, Dressing open ground), and a terminal says how what it lays is to be settled among the rest of it: `Tags = "tree"`
or `Tags = ("bin", "recycling")`, what a mesh's piece is besides what its kit slot's `Tags` say, its points someone uses
tagged so too (`Interaction.md`, A city's) -- a point is what its own tags say, but a sign's or an ad's face, which is of no class and so of no stage of its own: it is settled as what it is marked
on, a post or a board or a column, and a sign on a post that slides makes it no anchor; `Footprint = (x, y)`, the ground it takes along its scope's X and Y, centred on where it stands -- one length for a
square, `0` for none; a piece that gives none takes what its slot's `Footprint` says, or its slot's box where that says none
(`Kits.md`, Slots; `DreamCity.Settle.Footprint.ATerminalsFootprintTakesThePlaceOfItsSlots`), a point none; `Stage = Anchor | Fixture | Filler |
Clutter | Decal`, when it is placed -- posts, lamps, signals, stops and hydrants first, then fixtures, then trees, benches and
bins, then clutter, and last what lies on the ground; `Slide = 2m`, how far along its row it may move to make room -- the
row is the axis of the split whose cell it stands in, along the road in a street profile's `split(Y)`, or its scope's X in
none; `Limit = Kiosk`, a limit it counts against, or `Limit = (Story, Moving)`, several, each of which must have room for it
to stand and each of which it counts against once it does; `Rank = vista`, of any measure, how early of its stage it is
placed, the higher first -- the most conspicuous of a district's tales taking its limit before the rest -- 0 where it says
none, so that what says none is placed as it always was
(`DreamCity.Settle.APieceCountsAgainstEveryLimitItNamesAndOfAStageTheHigherRankGoesFirst`); and `Takes = "lamp"` or
`Takes = ("lamp", "tree")`, the classes of what was placed before it whose place the piece it stands in takes where it finds
no room along its row: one piece of them, and only where that one alone stands in its way, on what this terminal laid
(City.md, Settling) -- a shelter's way on board, which a lamp stands on where they stand too close for it to slide clear
(BusStop, below). None of it moves or draws anything: the output keeps what each terminal
said in a table, `FDreamCityGrammarOutput::Settles` -- an `FDreamCityGrammarSettle` for each piece or point whose terminal
said any of it, by the identity of what it laid, with the way its footprint lies and the way its row runs, turned with the
road where a profile's is bent onto one -- and a terminal that says none of it keeps nothing
(`DreamCity.Grammar.Settle.WhatATerminalSaysForSettlingIsKeptWithWhatItLays`). What a scatter strews belongs to the piece of
the dressing whose profile or grammar strewed it -- a street's, a corner's, a square's -- as the rest of what that lays does,
a street's keeping where it stood along its street; and it is settled whether its terminal says so or not: a piece of it
whose terminal gives no `Stage` is `Clutter`, a decal's `Decal`, with its terminal's `Tags`.

**Brands tables.** A `brands` block beside the grammars, profiles and settle tables of a file is a table of the brands a
city's shops are of (City.md, Shops and brands), which a city names with `Brands = Town;`, sharing their names and imported
alike. Each `brand Name { ... }` says what it sells, `Category`, a word a district's `Shops` chooses it by; what its signs
say, `Word`, in any script -- its name unless it says; its colour, `Colour = "#RRGGBB"`, sRGB, the letters painted in it by
day and lit in it at night, best muted, their light bright enough of itself; the face its signs are written in, `Font` --
`Sans`, `Bold`, `Condensed`, `Light`, `Black` and `Italic` the engine's Roboto, `Mono` its Droid Sans Mono and `CJK` its
Droid Sans Fallback, which writes Chinese and Japanese and what another face has no glyph for -- or a font file of the
project's or the plugin's, written as a path, `Font = "@game/Fonts/SourceHanSansSC-Medium.otf"` (City.md, Words in a font
file); and whether
it is a chain, `Chain = true`, with the limit of the city's settle table it counts against, `Limit = CafeChain` -- one that
is no chain stands once along a road. The library's are `Brands.dcg`'s `Town`, every name made up:

```text
brands Town
{
    brand Brindlo    { Category = Cafe; Colour = "#8C6A4F"; Font = Condensed; Chain = true; Limit = CafeChain; }
    brand KettleMoss { Word = "Kettle & Moss"; Category = Cafe; Colour = "#6F8A74"; Font = Light; }
}
```

A property a brand has not (`DCG2004`), anything in the table but a brand (`DCG2004`), a colour not `"#RRGGBB"`, a face
there is not -- a path starting with neither `@game/` nor `@dreamcity/`, of no .ttf, .otf or .ttc, to no file, or to one that
holds no font -- or a `Chain` neither true nor false (`DCG2006`), a brand that sells nothing or a table with no name (`DCG2005`)
and a brand given twice (`DCG2007`) are errors (`DreamCity.Signs.Brands.ATableIsReadAndItsMistakesSaid`).

**Names tables.** A `names` block beside them is a table of the names a city's streets are given (City.md, Streets and
names), which a city or a district names with `Names = Harbour;`, sharing their names and imported alike. Its `Stems` are the
words names are made of, in any script, each once; `Formats` says how a street of each class of road is named, a string for
each class: `{stem}` a stem, `{parent}` the name of the street it branches off and `{n}` its number along that one, `{seq}`
where a sequence number goes once the stems run out. A street of a class it gives no format for, or one `Skip` lists, has no
name. `Numbers` says how the doors along a street are numbered (City.md, Addresses): `Format`, a door's address, of
`{street}` and `{n}`; `Sub`, a second door's of one number, of `{n}` and `{sub}`; `Odd`, the side the odd numbers are on,
looking along the street from where it starts, `Left` or `Right`; `Step`, how far along it one pair of numbers runs; and
`Plate`, what the plate by a door says ([Door plates](#door-plates)), of `{n}`, its number -- a number shared as `Sub` writes
it -- `{street}{n}`, `{n}-{sub}`, `Left`, 10 m and `{n}` unless it says. `Stops` says how a bus or tram stop the city gives no title is
called (City.md, Streets and names): `Cross`, by the street it stands on and one crossing it near it, of `{street}` and
`{cross}`; `Along`, along its street alone, of `{street}`; a table with neither leaves such stops their names. `Station` says
how a rail station the city gives no title is called, of `{district}`, the title of the district it stands in -- else the
name `{street}` is -- and `{street}`, the named street nearest it. The library's
is `Names.dcg`'s `Example`, which no city of the library takes:

```text
names Harbour
{
    Stems = { "Qingshi", "Yingqiao", "Liuhe" };
    Skip = { Ramp };
    Formats { Arterial = "{stem} Avenue"; Local = "{stem} Street"; Lane = "{parent} Lane {n}"; }
    Numbers { Format = "{n} {street}"; Odd = Right; Step = 20m; }
    Stops { Cross = "{street} & {cross}"; Along = "{street}"; Station = "{district} Station"; }
}
```

A table of no stems is an error (`DCG5090`), as is a format holding a placeholder it does not fill there, or one left open
(`DCG5091`), and an `Odd` of neither side or a `Step` of no length (`DCG5093`); a stem given twice is drawn once, and said
(`DCG5092`, a warning). A stem or a format that is no string is an error (`DCG2006`), as is anything else in the table
(`DCG2004`) (`DreamCity.Grammar.Names.ATableIsReadAsItIsWritten`, `DreamCity.Grammar.Names.WhatIsWrongOfATableIsSaid`).

**Adverts tables.** An `adverts` block beside them is a table of the pictures a city shows on the faces its grammars and
profiles mark `point("ad")` (City.md, Adverts), which a city names with `Adverts = TownAds;` -- or several, `Adverts =
(TownAds, TownAds2);` -- sharing their names and imported alike. Its pictures are cells of one atlas, `Atlas`, a texture's
path, `Grid` cells across and down, each picture `Pad` texels in from its cell's edges, the picture's own edge stretched out
to them; and each is a brand's of the brands table `Brands`. Each `ad Brand { ... }` is one picture of its brand, in
`Cells` -- a version in each, counted along the rows from the top left, 0 first -- each version `Span` cells across and down
(1 by 1 unless it says), a picture `Shape` wide to high -- (2, 3) a poster, (2, 1) a billboard -- however its cells hold it,
its cells' own proportions in a square atlas where it says none; its words written over it in `Words`, x, y, width and height as fractions of
it from its top left, in `Ink`, `"#RRGGBB"`. The versions of one ad are alike in shape, words and ink, so a face may turn from
one to the next while its words stand; a brand may have several ads -- a poster and a billboard. The tool that makes the
pictures and packs them writes the table (`Tools/Ads`):

```text
adverts TownAds
{
    Brands = Town;
    Atlas  = "/DreamCity/Ads/T_Ads_Town";
    Grid   = (8, 4);
    Pad    = 8;
    ad Brindlo { Cells = (0, 1); Shape = (2, 3); Words = (0.08, 0.05, 0.84, 0.2); Ink = "#5A4433"; }
    ad Brindlo { Cells = (24); Span = (4, 1); Shape = (2, 1); Words = (0.05, 0.22, 0.42, 0.56); Ink = "#5A4433"; }
}
```

A property the table or an ad has not, or anything in it but an ad (`DCG2004`); a path, a grid, a padding, a cell, a span, a
shape, words or ink that is not as said -- a cell past the grid, a span that does not start on a multiple of itself or runs
past the grid, words outside the picture (`DCG2006`); a table with no name, brands, atlas or grid, or an ad in no cell
(`DCG2005`); a property given twice (`DCG2007`); and a cell two ads take (`DCG2002`) are errors
(`DreamCity.Adverts.ATableIsReadAndItsMistakesSaid`). The library's, `@dreamcity/grammars/Adverts.dcg`'s `TownAds`, is the
pictures of its `Town` brands, every one made up, in one 2048 texel sample atlas beside the materials they are drawn in,
`/DreamCity/Ads`: twelve brands' posters, two versions each, and two chains' billboards; its island shows them.

An ad may write texts over its picture in place of its brand's word in `Words`: each `text Name { ... }` a block of words
standing in its `Box`, x, y, width and height as fractions of the picture from its top left; saying `Say` -- a string, its
lines apart at each `\n`; strings, a line each; or `Brand`, its brand's word -- in its `Font`, as a brand's is written, else its
brand's; in its `Ink`, else its ad's; standing `Align` along the way its lines run -- `Left`, `Centre` or `Right`, or `Start`
and `End` either way -- `Centre` unless it says; `Upright = true`, a line a column, the columns from the right; a line
`Leading` ems from the next, 1.3 unless it says; and a thin rule along one side of it where it says `Rule` -- `Below` or
`Above` a text along a line, `Before` (right of) or `After` its upright columns -- in `RuleInk`, else its ink, `RuleLength` of
the picture long, else as long as its longest line, `RuleWeight` ems thick and `RuleGap` ems off its lines, 0.04 and 0.45 unless
it says (City.md, Adverts). An ad's `Id` is what a localization knows its texts by, its brand unless it says (City.md,
Localization):

```text
    ad Civic
    {
        Cells = (0, 1); Shape = (2, 3); Ink = "#5D5369";
        text Head { Box = (0.10, 0.07, 0.80, 0.19); Say = "幸福不必发生。\n幸福可以分配。"; Rule = Below; RuleInk = "#C19EC9"; RuleLength = 0.27; }
        text Name { Box = (0.25, 0.93, 0.50, 0.05); Say = Brand; Font = "@game/Fonts/SourceHanSansSC-Medium.otf"; Ink = "#453D51"; }
    }
```

A property a text has not (`DCG2004`); a box outside the picture, a line with nothing in it, a face there is not, an upright
text standing `Left` or `Right`, a rule on a side its lines do not run by, or an ad of both `Words` and texts (`DCG2006`); a
text of no box or nothing said (`DCG2005`); two texts of an ad of one name (`DCG2007`); and two ads of a table with texts whose
keys are one -- of one brand, neither given an `Id` (`DCG5072`) -- are errors (`DreamCity.Adverts.ATextTableIsReadAndItsMistakesSaid`).

**Settle tables.** A `settle` block beside the grammars and profiles of a file is a table the city's dressing is settled by
(City.md, Settling), which a city names with `Settle = NYC;`; grammars, profiles and tables share one set of names, and are
imported alike -- presets (City.md, Presets) have names of their own. Its statements are written as a `.dct`'s are:

```text
settle NYC
{
    Default  = 1.52m;          // how far apart two of its classes keep where neither says, edge to edge
    Headroom = 2.1m;           // what of a piece hangs this much higher than its lowest part takes no ground

    class "hydrant" { Clear = 3.05m; Stage = Anchor; }
    class "tree"    { Stage = Filler; Keep = { "lamp": 7.62m, "hydrant": 1.52m }; }
    class "decal"   { Stage = Decal; }

    zone Door     { Margin = 0.3m; }
    zone Drive    { Margin = 1.52m; Anchors = Clear; }
    zone Crossing { Margin = 1.52m; Allow = ("signal"); }
    zone Corner   { Reach = 3.05m; Allow = ("lamp", "signal", "sign"); }
    zone Sight    { Reach = 9.1m; Height = 1m; Allow = ("lamp", "signal", "sign"); }
    zone Stop     { Allow = ("shelter", "bench", "bin"); }
    zone Painted  { Field = Opening; Above = 0.5; Anchors = Clear; }

    limit Kiosk  { Count = 1; Per = District; }
    cap Uprights { Of = ("lamp", "signal", "sign"); Count = 4; Within = 30m; }
}
```

A `class` is a tag: what is tagged so keeps `Clear` from any other class of the table -- `Default` where it gives none --
or what its `Keep` gives for the classes it names, two classes keeping the farther either gives; a class of no table keeps
from nothing, but stands on no other piece's ground. Its `Stage` is when a piece of it is placed, where the piece's terminal
says not (Settling, above): of a piece of several classes, the earliest. A `zone` keeps ground of a kind the city knows clear
of all but what it `Allow`s: `Door`, from where each way out on foot meets the street line across the sidewalk as far as the
far side of the way people walk there (Walks, below) -- the frontage and the walk, not what stands by the kerb -- or to the
kerb where no walk is marked, `Margin` wider either side (`DreamCity.Settle.ADoorsWayIsKeptClearOnlyAcrossTheWalk`);
`Drive`, each driveway from the street line to the carriageway, `Margin` wider either side; `Crossing`, each crossing carried on across both sidewalks, `Margin` more along the road
either way; `Corner`, each corner's sidewalk and `Reach` of it back along each road -- not for what a corner profile lays
there; `Sight`, the triangle from where each corner's street lines meet to its kerb `Reach` back along each road, of what
stands higher than `Height`; `Stop`, the stretch of sidewalk each stop takes, `Margin` longer either way -- not for what the
stop's profile lays there; `Painted`, wherever the city's field `Field` reads more than `Above`; and `Territory`, the ground
each occupant holds (Occupying, above) as it is settled, for all but that occupant's own pieces. An anchor -- a lamp, a
signal, a stop's sign -- stands in a zone all the same, and the report says so (`FDreamCitySettleReport::InZone`, counted in
`DCT9001`), where the zone says `Anchors = Keep` or nothing, as the built-in table's zones say nothing; what is over the street
leaves it out as it does anything else (`DreamCity.Settle.AnAnchorStandsInAZoneAndIsSaid`). A zone that says
`Anchors = Clear` keeps anchors out as it does all else: one is moved along its row out of it as far as its `Slide` lets
it, else left out, and `DCT9001` counts the anchors a zone left out apart
(`DreamCity.Settle.AZoneThatClearsAnchorsMovesThemOutOrLeavesThemOut`). A `limit` lets at most
`Count` pieces that name it with `Limit` stand in each `City`, `District`, `Block`, `Road` -- a road as drawn -- or `Street`,
one piece of road from junction to junction (`Per`); a `cap` at most `Count` pieces of the classes it names `Of` in any
`Within` of one side of a street, a corner a side of its own. A table's errors are said as a grammar's: an unknown property
or block (`DCG2004`), a wrong value (`DCG2006`), one given twice (`DCG2007`), a value that is no fixed one (`DCG2040`)
(`DreamCity.Grammar.Settle.ATableIsReadAsItIsWritten`).

**Walks.** `walk(Min = 1.5m)` marks its scope's box as a way along it people walk, to be kept clear `Min` wide at the
least -- 1.2 m where it says not; nothing is drawn. Once the city's dressing is settled, each walk is looked at across every
50 cm of it: where a piece of the dressing stands in it, that is said (`DCG5070`, a warning), and where what is left clear
across it is narrower than `Min`, that too (`DCG5071`) -- each once for the walk() however many walks it marked, counting
the places and saying where the first is (`DreamCity.Settle.AWalkTooNarrowIsSaid`). A piece that reaches no more than a
centimetre into a walk, across it or along it, only touches it and takes none of it -- a tree's pit flush with the way, a
walk stopping where a bench begins (`DreamCity::SettleTouch`; `DreamCity.Settle.WhatOnlyTouchesAZoneOrAWalkTakesNoneOfIt`).
A city settled by no table checks no walks.

**Interiors.** `interior("shop", Height = 4.1m, Wall = 25cm)` keeps the polygon of a level scope -- a footprint, a mass's
bottom, which `comp(Faces)` hands on as `Bottom`, or a mass, its base -- as the floor of a room: a shop's, which the city
cuts the shop's front room from (`City.md`, Rooms). `Kind` is a word, what the room is a room of; `Height` how high it is,
from 2 m to 10 m, 4.5 m where it says not; `Wall` how far in from the polygon its walls stand, up to 1 m, 25 cm where it
says not -- each a length, a constant or one read of the lot, `Height = Storey`. Nothing is drawn, and nothing it marks
moves or names anything else: a `Bottom` entry is a branch of its own, the pieces of the other faces where they were, under
the names they had. A building keeps one room of a kind, its first; a second is said and left (`DCG5099`, a warning); one on
a scope that is not level -- a side face, an edge -- is said and not kept (`DCG5097`); a kind that is no word, or a `Height`
or `Wall` written out of its range, is an error (`DCG5098`), and one read out of it is clamped and said
(`DreamCity.Interior.Grammar.AnInteriorKeepsALevelScopesPolygonAsAFloor`, `DreamCity.Interior.Grammar.WhatIsWrongWithAnInteriorIsSaid`).
The library's towers, machiya and medieval houses mark their ground floor so where their lot has shops, a storey high, and
build every piece as they did (`DreamCity.Interior.Library.MarkingRoomsMovesNothingTheLibraryBuilds`):

```text
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: RoofFlat  Bottom: Room }
    Room when lot.shops > 0 -> interior("shop", Height = 4.1m)
    Room -> nil
```

**Deforming.** `Fit = Deform` fills the box exactly as `Stretch` does, and where its scope is bent it bends the piece's
mesh itself along the curve there, instead of laying the whole piece on a chord. The curve is the edges of a face round
a bend of its footprint (`comp(Faces)` above) or the centreline of the road a street profile dresses (Street profiles
below); in any other scope the piece is a stretched one, to the bit. The scope is straightened, so the piece is placed
in it as ever, and the straightened space is then measured along the curve -- how far along it, how far to its right,
how high -- and a point of it goes where the curve is at its distance along, plus its offset to the curve's right there
and its height. So what stands out of a face keeps standing out of it, and a piece 30 cm deep is 30 cm off the curve
all the way round. The right is mitred at each joint, the one vector that keeps the offset square to both stretches,
and interpolated between joints: a mesh across a joint is one surface at every offset, the outside of a bend a little
longer than the middle and the inside a little shorter, and the next piece starts exactly where this one ends. A
triangle that reaches across a joint is cut there; the curve's end stretches carry on past its ends.

The interpreter does not touch a mesh. It lays the piece as `Stretch` does, on its chord, so whatever cannot bend a mesh
draws what it always drew, and keeps what bending needs in a table of the output (`FDreamCityGrammarOutput::Deforms`, an
`FDreamCityGrammarDeform` for each piece that is bent): `Curve` (`FDreamCityDeformCurve`), the joints of the stretches the
piece's box reaches -- all of them for a piece of an asset path, whose size is not known -- and `Straight`, the piece
placed in the space the curve measures. The instance names its entry by `Deform`; almost no piece is bent, and every other
instance holds `INDEX_NONE`, a number in room it had already. Where the curve is straight and level at a centimetre to
the centimetre where the piece stands, there is no entry and the piece is a stretched one. Bent or not, it is the wall and
stays on its chord, unmoved (`comp(Faces)` above): the bake bends its mesh along the edges and nothing else reads where
it lies. A bake draws a piece that
carries a curve as the triangles of its mesh, bent (`Project.md`, Baking), with what the mesh was built with at each
vertex: its normals and tangents turned with the frame of the curve there, so that a wall's glass and normal maps lie as
they do on the piece laid straight, and its vertex colours and texture coordinates kept; what a tint would do to an
instance it does through its corners' colour, since a surface has no custom data: the tint multiplies it, and the kit's
materials multiply their colour by it (`Kits.md`, Colours). The bake keeps those triangles by the piece's identity, so that a lot
grown again at run time, in a cooked game too, draws the piece bent as the bake did (`Runtime.md`). A mesh with no source
to read, a box standing in for a mesh, and the Expand Building node draw it on its chord.

## The fitter

`DreamCity::Fit::Solve` is the only fitting implementation; tools call it directly. Strings use UE's shape-grammar
spelling: `[A]` once, `[A]3` three times, `[A]*` as often as it fits, `[A]+` at least once, `[A, B]` a sequence,
`<A, B>` the first that fits, `{A: 2, B: 1}` a weighted choice; groups nest, any group takes a repetition, and the
top level is a row of groups.

1. **Expansion.** Left to right; each element is given the length left minus the minimum of everything after it
   (required parts at their size, the smallest option of a choice or priority, nothing for `*`). A repetition adds
   occurrences while the next one fits. A priority takes the first option whose minimum fits; a choice draws by
   weight among the options that fit. Required parts are placed even when they do not fit; if nothing fits a
   required priority, its smallest option goes in; a required choice draws among all its options.
2. **Too short.** If the required pieces exceed the length, nothing is placed (`TooShort`, DCG5021).
3. **Remainder.** Scalable pieces share what is left in proportion to their nominal sizes. Without any, the row is
   placed by `Fit` -- `Center`, `Start` or `End` -- and the gap reported (`Gap`, DCG5020). Without a `Fit`, a split
   whose axis points up (within 45 degrees of world up) runs from the bottom, so storeys stand on the ground; any
   other split is centred.
4. **Pitch** (`Fit = Pitch`) fills greedily, choices drawing among all options, up to the first occurrence that
   overflows. Keeping it and compressing (`s = L / S`) and dropping it and stretching (`s = L / S_prev`) are compared
   by `|log s|`; the smaller wins, a tie or an otherwise empty row keeps it. Every piece is scaled by `s`;
   Scalable is ignored.
5. **Tile** (`DreamCity::Fit::Tile`): `n = max(1, round(L / piece))`, spacing `L / n`.

No hysteresis: the result is a function of the inputs alone. Sizes come from the symbol (`Size = expr`, evaluated in
the scope being split), `Size = auto` (the slot's size along the split axis), or the split's `Override`.

A symbol is Scalable when a rule says `Scalable`, or when it is sized from a kit slot the kit marks `Scalable` -- by
`Size = auto`, or by `Size = Kit.<Slot>.Size.x` alone -- and no rule says `Scalable = false`. The slot is the kit's
at expansion, so a kit of other slots changes what stretches without changing the grammar. A split's `Override`
sizes a symbol by hand and leaves it as its rules say.

## Roofs

Over a convex footprint, `Z(p) = EaveZ + min_k tan(pitch_k) * d_k(p)`, `d_k` the distance inside edge k's line. Each
pitched edge owns the facet where its plane is lowest; ties between facets are the ridges (level) and hips (sloping),
emitted as roof lines. A gable edge (pitch 90 degrees) never attains the minimum: its neighbours' slopes run up to it
and the wall under them is a gable end, whose outline is the lower envelope of the slopes along the edge. `Pitch` is
evaluated per edge; `Gable = { ... }` lists the categories that are gables (Side also covers Party edges); `Type =
Gable` is `Gable = { Side }`, `Type = Hip` none, `Type = Flat` a pitch of 0. `Overhang` moves each eave out and the
formula carries on below it. A level edge flattens the whole roof.
A line that rises less than 1 in 50 is a ridge too: the eaves either side of it are seldom quite parallel.

The formula holds over convex footprints only -- over a concave one a far edge's plane would undercut a near one's -- so
a concave footprint is roofed by its weighted straight skeleton: each pitched edge's eave moves in by `1 / tan(pitch)`
for every unit the roof rises, each gable stands where it is, and each facet is what its eave sweeps before it meets
another; where two meet over a convex corner it is a hip, over a reflex corner a valley, level a ridge. An L, a T or a
U is hipped and valleyed as it would be built, each wing's ridge as high as its own width makes it; a notch is roofed
round, never over, unless it is narrower than the overhangs either side of it, which then close over it. Where the roof
comes to stand at two heights side by side -- two edges in a line at different pitches or overhangs, or a slope come
into line with a gable beside it -- a step stands between them, a `Side` face as a gable end is. A sliver of footprint
narrower than 10 cm, where its outline turns back on itself, is no part of the roof: its overhang would reach far off.
Over a convex footprint the skeleton's roof is the formula's. Should the skeleton fail, the roof is flat with DCG5030.

Where every edge is a gable -- a lot all of side edges under `Type = Gable` -- the edges that run along the longest,
within 45 degrees of it, slope after all, and the roof runs the footprint's length with gables at its ends; only a roof
whose every edge stands at 90 degrees or more is flat, with DCG5031.

## Identity and randomness

A scope's path is the chain of symbols that made it, each with a selector: `comp` gives `[category.ordinal]`, `split`
the piece's index `[i]`, a weighted pick nothing (the chosen symbol is the segment), a terminal `mesh[n]` or `poly[n]`.
For example `Lot/Mass/Facade[front.0]/Koshi[1]/Lattice[2]/mesh[0]`.

- scope id = H(Scope, building, path), building = the lot's identity;
- instance id = H(Instance, terminal scope id);
- scope seed = H(seed, building seed, path); `rand`, ranges, weighted picks, choices in fit strings and kit
  categories draw from it.

A shared wall's face starts a new root: its scopes hang off the party identity, path `.../<Symbol>[party]`, and
draw from H(seed, H(seed, city root, party), path), so the same wall is built, with the same identities and choices,
whichever lot owns it. The lot's edge carries that seed (`FDreamCityLotEdge::PartySeed`), so expansion depends on
the lot alone.

Changing a rule moves only identities below it; changing the city's seed changes draws, and so paths below a
weighted pick, but no identity above one.

## The ground a building stands on

What a lot's building covers of it is the bottom of every mass something is built of -- a `comp(Faces)` on it, or a `mesh`
or `poly` terminal in it -- that stands upright on the lot's ground, its bottom within a centimetre of the lot's base: a
mass extruded from the footprint, or from a cell a split of it made, set back or not. What stands out of a wall (a face's
mass, its Z out of the building), a mass translated up off the ground -- a cornice, a floor over a passage -- or built
only as a line or a roof covers nothing. The output keeps each bottom in the world, in the order they were built
(`FDreamCityGrammarOutput::Footprints`); the yards are what the lot has left (`City.md`, Yards). A grammar that places
pieces on its footprint without a mass covers nothing of it.

Every mass something is built of, wherever it stands -- on the ground, on another, lifted -- is kept too, whole: its
bottom, base, height and taper, and the roof over it (`FDreamCityGrammarOutput::Masses`), what a city's far view draws its
building as (`Far.md`). Two rules that each `comp` one mass -- its storeys, and its signs on its faces -- keep it once.

## Yard grammars

A grammar whose header says `Yard = true` dresses the ground round buildings instead of building on lots: each yard, way
out and piece of a block's open land a district, a zone or a landmark lays out (`City.md`, Yards). It has no `Lot`: each piece of ground starts
as the symbol of its kind, and a kind it has no symbol for is left bare.

| Symbol | Starts |
| --- | --- |
| `FrontYard` | the yard between a building and a street it faces |
| `SideYard` | a gap between a building and the line of the lot beside it |
| `BackYard` | the yard behind a building |
| `CornerYard` | the corner of a lot two streets meet at |
| `Courtyard` | land the lots of a block shut in, or a court a building closes round |
| `Spare` | a block's land along a street no lot took, or a lot nothing is built on |
| `Door`, `Drive` | the ground a door's or a garage's way out takes, from the building to its street or a landing before it |
| `GapYard` | a gap between lots too small or too narrow for a lot or a yard, the buildings' blind walls either side, X along its longest edge |

```text
// The yards of a street of houses: grass before them, a hedge along the street, a fence along each lot's line where
// the lot builds on it, and the gaps narrower than 80 cm left as they are.
grammar Gardens(Kit = "@dreamcity/kits/Yard", Yard = true)
{
    FrontYard -> Lawn Lines
    BackYard  -> Lawn Lines
    SideYard when yard.depth < 80cm -> nil
    SideYard  -> Lines
    Lawn      -> poly(Material = "/Game/M_Grass")
    Lines     -> comp(Edges) { Front: Hedge  Side: Line }
    Line when edge.lot && edge.own -> Fence
    Line      -> nil
    Hedge     -> mesh(Kit.Hedge, Fit = Tile, Offset = (0, 0, -30cm))
    Fence     -> mesh(Kit.Fence, Fit = Tile, Offset = (0, 0, -5cm))
}
```

Its scope is a footprint, the piece of ground's polygon, X along its outer edge -- along its street, else along its lot's
line; a way's along its building, X across the way and Y out from the door -- and every operator and terminal works as on a
lot. No district's setbacks or coverage shape it: they place a building on its lot, and a yard is what they leave. Its edges
are the yard's (`City.md`, Yards): `Front` along a street or open public ground, `Back` along a building, `Side` the rest,
with the tags that say what is across -- `edge.lot`, `edge.building`, `edge.yard`, `edge.seam`, `edge.path`, `edge.drive`,
`edge.courtyard`, `edge.spare`, `edge.gap`, `edge.own`, and a lot's `edge.boundary`, `edge.wall`, `edge.open`. It reads `lot.*` of the
lot the yard is of -- its height, its setbacks, what it is for -- and `yard.*` of the yard:

| | |
| --- | --- |
| `yard.area` | its area, cm2 |
| `yard.depth` | how far it reaches in from its outer edge: a front yard's from the street to the building, a side yard's how wide its gap is, a way's how far it runs out from its door |
| `yard.length` | how long it runs along its outer edge; a way's, how wide it is |
| `yard.doors` | how many ways out open onto it |
| `yard.street` | 1 where it faces a street or open public ground, else 0 |
| `yard.connected` | a way's: 1 where it meets a street, else 0 |

A block's open land is no lot's: of `lot.*` it has its `area`, and every other reads 0 with DCG5051. `yard.*` is a yard
grammar's alone (DCG2040), and so is reading the ground round a building: a yard grammar takes no `MinFrontage` (DCG2006),
and one with none of the symbols above is an error (DCG2050). A district names one as its `Yard`, never as the grammar its
lots are built with (`DCT2095`). Its scopes hang off the yard, scope id = H(Scope, yard, path), scope seed = H(seed, yard's
seed, path).

## Room grammars

A grammar whose header says `Room = true` furnishes a shop's room instead of building on a lot (`City.md`, Rooms): its
walls lined, its floor and its ceiling, its lamps, what stands in it. It has no `Lot`: the room starts as `Room`, a level
footprint of its floor inside its walls, X along the wall its main door is in and Y into the room, standing at the floor;
one with no `Room` is an error (DCG5101). Its edges are its walls -- `Front` one its shop's glass or doors stand on, `Back`
the cut behind it, `Side` the rest -- each a face of its own round any bend, and `comp(Faces)` of the room's mass gives each
wall, its floor (`Bottom`) and its ceiling (`Top`) looking into the room: a wall's face X along it, Y up it and Z out of it
into the room, so what is laid against a wall stands in the room from its back on the wall. Its first `Front` face is its
main door's wall's.

```text
// A room lined round its glass and doors, its staff door in its back wall's hole, its floor tiled, shelves along its sides,
// and nothing laid before its doors or in an aisle from its main door to its middle.
grammar Shop(Kit = "@dreamcity/kits/Interior", Room = true)
{
    Room     -> keep(Aisle = 1.2m) Shell
    Shell    -> extrude(room.height) comp(Faces) { Front: Lined  Back: Back  Side: Side  Bottom: Floor }
    Lined    -> lining() Panel
    Back     -> lining(Staff = Door) Panel
    Side     -> Lined Shelves
    Shelves  -> split(X) "[End][Shelf]*[End]"
    End(Size = 1m, Scalable) -> nil
    Shelf(Size = Kit.Shelf.Size.x) -> mesh(Kit.Shelf, Fit = None)
    Panel    -> mesh(Kit.WallPanel, Fit = Stretch)
    Door     -> mesh(Kit.StaffDoor, Fit = Stretch)
    Floor    -> mesh(Kit.Floor, Fit = Tile)
}
```

It reads `lot.*` of its shop's lot and `room.*` of the room; `room.*` is a room grammar's alone (DCG5100):

| | |
| --- | --- |
| `room.height` | how high it is, cm |
| `room.width` | how long its front is, its front walls together |
| `room.depth` | how deep it runs from its main door's wall as it starts, along Y |
| `room.door_x` | how far its main door's middle stands along its wall, on that wall's face: its X on the first `Front` face |
| `room.door_width` | how wide its main door's hole is |
| `room.doors` | how many doors of its shop open into it |
| `room.back` | how long its longest back wall is; 0 where it has none, a shop glazed all round |

**lining(Window, Door, Staff) Symbol** lines a wall of the room round the holes in it -- its shop's windows' glass and doors,
its staff door -- that the bake measured (`City.md`, Rooms): the face less its holes as upright strips side by side, cut where
a hole begins or ends along the wall and each strip cut round the holes in it, strips of the same cuts one, each piece a
scope of `Symbol`'s, set back 2 cm behind the wall's line, as far as a front wall stands in from its facade, so a lining 2 cm
thick meets the facade's back and no gap shows beside the glass. Each hole grows the symbol its kind names, as far back --
`Staff = Door` a staff door's leaf in its hole -- and a hole whose kind names none is left open. A face that is no wall of
the room -- its floor, its ceiling -- or a wall with no holes is lined whole, `DreamCity.Interior.Grammar.ALiningCoversItsWallButItsHolesAndEachHoleGrowsWhatItNames`.

**keep(Door, Aisle)** keeps ground of the room clear of what is laid under the scope: before each door of it -- its shop's,
and its staff door -- `Door` deep (1.4 m where it says not) and the door's hole and 30 cm to either side of it wide; and an
aisle `Aisle` wide (90 cm) from its main door to its floor's middle, as it is walked -- straight in as deep as the middle,
then across to it; besides what a keep above it keeps. A piece whose box
reaches more than a centimetre into that ground, past the room's walls or into a piece laid under a keep before it is not
laid -- moved nowhere, the rest keeping their identities -- unless it lies wholly below 2 cm over the floor, as a rug does, or
wholly above 2.1 m, as a lamp does; what the lining lays and its holes grow is the wall's and is laid. So nothing a keep lays
overlaps, and what is laid first stands: what a rule lays against the walls before what it lays on the floor keeps the
floor's off it. How many were kept off the room says (`FDreamCityGrammarOutput::KeptOff`). Either a
plain length of nothing to 5 m, or it is an error (DCG5103), and one read out of that is made what it can be
(`DreamCity.Interior.Grammar.KeepKeepsTheGroundBeforeItsDoorsAndItsAisleClear`). `lining` and `keep` are a room grammar's
alone (DCG5102), a room grammar is no yard grammar and takes no `MinFrontage` (DCG2006), and one given a lot -- or a grammar
of lots given a room -- grows nothing, said (DCG5001; `DreamCity.Interior.Grammar.WhatIsWrongWithARoomGrammarIsSaid`).

Its scopes hang off the room, scope id = H(Scope, room, path), scope seed = H(its seed, path), its seed H(room, "room"): a room is
furnished the same, to the bit, whatever else of the city there is or changes, and wherever its outline starts
(`DreamCity::Rooms::Furnish`, `DreamCityFurnishing.h`;
`DreamCity.Interior.Grammar.ARoomGrammarStartsFromItsRoomItsFacesLookingIntoIt`).

The library's room grammars (`@dreamcity/grammars/Interiors.dcg`, over `@dreamcity/kits/Interior`) are a `Cafe` -- its
counter along its back wall from 1.5 m in from the start of the face, clear of its staff door towards the end, or in a shop
glazed all round beside its main door; a bar with stools along the main door's wall's glass, tables for four in a band along
each side, its middle open -- a `Convenience` store -- its register against its main door's wall beside the door, fridges
along its back, shelves along its sides, rows of shelving square to its front with 1.2 m aisles -- and a `GenericShop` -- its
register along its back wall, or beside its main door, shelves along its sides, racks and display tables in a band along
each side. Each lines its walls and tiles its floor and its ceiling, drawn as a surface each, hangs a lamp every 3.6 m or so
marked `point("light")` 65 cm under the ceiling, hangs its staff door, and keeps its doors and a 1.2 m aisle clear; its floor
is laid out set in from every wall, and what a wall or a ceiling is too short for is left out. Every room of the island is furnished by one, nothing of it overlapping, past its walls or before its doors, its till
reached from its main door by someone 90 cm across on a 10 cm grid
(`DreamCity.Interior.Library.EveryRoomOfTheIslandIsFurnishedClearOfItsDoorsAndOfItself`).

## Street profiles

A `profile` block dresses roads as a grammar builds on lots: the same rules, operators, fitter and terminals, compiled
into the same `FDreamCityGrammarIR` (with `bProfile`) and run by the same interpreter. A road class names one with
`Profile = Name` (`City.md`), and the city imports the `.dcg` that holds it as it imports its grammars; grammars and
profiles share one set of names. A bridge between buildings may name one too, for its floor: its section is the walk inside
its glass, all of it sidewalk with no kerb -- `road.width` its width, `road.sidewalk` 0 -- X across from its right side as one
walks from its first building to its second, Y along it (`DreamCity::DressSkybridges`).

```text
// The library's collectors (@dreamcity/grammars/Streets.dcg), but for their benches. X runs from the street line on a
// driver's right to the one on the left, so each sidewalk is written from its own side, its lamps mirrored on the left.
profile Street(Kit = "@dreamcity/kits/Street", Align = Center, MinWidth = 14m)
{
    Section -> split(X) "[RightWalk][Road][LeftWalk]"
    Road(Size = road.width, Scalable) -> nil
    RightWalk(Size = road.sidewalk) -> split(X) "[Path][RightVerge][Kerb]"
    LeftWalk(Size = road.sidewalk)  -> split(X) "[Kerb][LeftVerge][Path]"
    Path(Size = 1m, Scalable) -> nil

    // A lamp every 10 m or so, its box flush with the kerb's side and moved 1.4 m out, so its arm leans over the road.
    RightVerge(Size = 90cm) when road.length > 12m -> split(Y) "[Gap, RightLamp]*[Gap]"
    RightVerge -> nil
    LeftVerge(Size = 90cm) when road.length > 12m -> split(Y) "[Gap, LeftLamp]*[Gap]"
    LeftVerge -> nil
    Gap(Size = 10m, Scalable) -> nil
    RightLamp(Size = auto) -> mesh(Kit.Lamp, Fit = None, Place = 1, Offset = (1.4m, 0, 0))
    LeftLamp(Size = auto)  -> mesh(Kit.Lamp, Fit = None, Place = 0, Offset = (-1.4m, 0, 0), Mirror = true)

    // Kerb stones 2 m long or so, short enough to follow a bend.
    Kerb(Size = 30cm) -> split(Y) "[Stone]*"
    Stone(Size = 2m, Scalable) -> mesh(Kit.Kerb)
}
```

The header takes `Kit`; `Align`, `Center`, `Left` or `Right`, the `Fit` of a `split(X)` that gives none -- where a row
of strips that does not fill the road stands across it, `Right` from the street line on a driver's right, where X
starts, `Left` against the other; `MinWidth`, below which a road is skipped; and `Reverse`, which runs the profile from
the road's end node towards its start. Every piece of road starts as `Section`, and its expressions read the road where
a grammar's read the lot:

| | |
| --- | --- |
| `road.width` | the carriageway, kerb to kerb, cm |
| `road.sidewalk` | kerb to street line on each side, cm |
| `road.lanes`, `road.forward`, `road.backward` | lanes in all, towards the road's end node and towards its start |
| `road.median` | the raised strip between the two directions, cm; 0 for a painted line |
| `road.length` | the piece of road dressed, along its centreline, cm |
| `road.layer` | 0 on the ground, above it for raised roads, below for sunken ones |
| `road.titled` | 1 where the road has a `Title` to write on its name plates (`City.md`), else 0 |
| `road.parking` | the strip of the carriageway by each kerb that cars park in, cm, as the road's class says (`City.md`, `Parking`); 0 where nobody parks, at a stop and on a bridge's floor |
| `road.grade` | how steeply the piece of road climbs from its start to its end, the way the profile runs along it, per cent; below 0 where it falls |
| `road.u` | how far along the road the piece starts, cm, from where the carriageway starts the way the profile runs: what a scatter over the piece is laid from, so pieces of one road strewn alike line up; 0 at a stop and on a bridge's floor |
| `road.doors`, `road.shop_doors`, `road.home_doors`, `road.drives` | how many doors open onto the side of the road the scope is on -- the right where the middle of its box lies before the middle of the carriageway, else the left -- to 100 m of its street line; of them those into shops and into homes; and how many garages' driveways (`City.md`, Ways out). A piece of road gives each of its sides apart -- `doors.right` and `doors.left` among its values -- and a value given so is read on the scope's side; 0 at a stop and on a bridge's floor |
| `road.advertising` | how far the city lets the street advertise where the middle of the scope's box lies: its field `Advertising` there, as `field.Advertising` reads it -- 1 Strict, 2 General, 3 Showcase -- and 0, with nothing said, where the city declares no such field (`City.md`, Adverts) |
| `dist.kerb`, `dist.line` | how far across the section the middle of the scope's box is from the nearer kerb -- an edge of the carriageway, or the kerb a corner or a stop runs along, at its X end -- and from the nearer street line, cm; `dist.kerb` reads 10 km on a piece with no kerb, a bridge's floor |

A profile reads the city's fields (`City.md`, Fields) where it lays a piece: `field.Shoulder` at the middle of the scope's
box, carried from the straightened section onto the road, and `field.Damage.max` and `field.Damage.min` the most and the
least of it along the box's Y, looked at every 10 cm and at both ends -- so a rail does not run on across an opening
narrower than itself whose middle it missed. A corner profile reads them too. A field the city does not declare reads 0,
with a warning (DCG5052), in a profile and a grammar alike. A building's grammar reads a field as its lot has it, once for
the whole lot ([Expressions](#expressions)): what a lot is grown from is its own, and the openings the streets read are not
its. A const reads none (DCG2040).

```text
    Post(Size = 40cm) when field.Damage > 0.5 -> mesh(Kit.BrokenPost, Fit = Center, Place = 0.5)
    Post when field.Shoulder == 2 -> mesh(Kit.Lamp, Fit = Center, Place = 0.5)
    Post -> nil
```

**Near.** A street, corner or gore profile reads `near.door`, `near.drive`, `near.crossing`, `near.stop`, `near.junction`
and `near.station` -- how far in plan the middle of its scope's box, laid on the road, lies from the nearest way out on foot
across its sidewalk, driveway, crossing, stretch of sidewalk a stop takes, junction's face, or lift's door and station: 0 on
a crossing, a stop or a junction; 200 m where there is none so near, and everywhere where the city made none. All of it is
what the city made before its streets were dressed, never the dressing itself, so a profile's choice turns on nothing it or
another lays: `RightBench(Size = Kit.Bench.Size.y) when near.stop < 8m || near.crossing < 6m -> ...` stands a bench by the
stops and the crossings alone (`DreamCity.Settle.NearReadsHowFarTheCityMadeThingsAre`). A grammar of open ground -- a
square's, a park's (City.md, Dressing open ground) -- and a yard grammar read it too, from where the middle of the scope's
box stands in plan, on the ground's layer: a cart at a square's edge by a stop, pots by a yard's door. A building's grammar
reads 200 m, for its building is built before the city knows its ways out, and a city whose district, landmark or wall
builds lots with a grammar that reads it says so (`DCT2100`, a warning) -- not of the grammar it names as its PlazaGrammar
or ParkGrammar, which dresses open ground. Each is read from the layout as it stands when the
streets are dressed (`FDreamCityNodes`, built once for the city), on the layer of the road the profile dresses:

| | measured to | read from |
| --- | --- | --- |
| `near.door` | each way out of a building on foot, from where its path crosses the street line across the sidewalk to the nearest edge of its road's carriageway, or of the kerb round the corner of a junction at its end where it meets the street at a corner | `FDreamCityLayout::Connections` of kind `Foot` that are connected, the kerb end by `DreamCity::Connections::Kerb` |
| `near.drive` | each driveway, from the street line to the carriageway's edge | `Connections` of kind `Vehicle`: `StreetLine` to `To` |
| `near.crossing` | each crossing's paint, at a junction or between two; 0 on it | `FDreamCityLayout::Streets.Roads`: each road's `StartCrossing`, `EndCrossing` and `MidCrossings` |
| `near.stop` | the stretch of sidewalk each bus or tram stop takes, street line to kerb; 0 on it | each stop of `Traffic.Lines`, by `DreamCity::StopPiece` and `DreamCity::StopGround` |
| `near.junction` | each junction's paved face; 0 on it | `Streets.Junctions`, each one's `Polygon`, on its node's layer |
| `near.station` | each lift's door at the street, and each station's middle on its line, on any layer | `FDreamCityLayout::Lifts` (`Street`), and `Transit.Stations` at their `Along` on `Transit.Lines`' `Points` |

**Vista.** Where `near.*` is read, `vista` reads how conspicuous the middle of the scope's box is: how long a straight run
of street looks at it, cm, 0 where none does -- where a tale is told, a kiosk stands out, a square's corner is dressed
(`DreamCity.Life.Vista.TheEndOfAStreetIsSeenAndItsSidesAreNot`). The ends of the views are found once for the city
(`FDreamCityNodes`): where a road ends at a junction or a dead end, its straight run back from there -- as far as its way
turns no more than 10 degrees, 300 m at most -- looks on along that way, and the first outline of a lot it meets within 60 m,
a building's, a square's, a park's, is the end of that view, weighted by the run: the frontage across a T, beyond a bend, at
a dead end's foot, a square at a street's end. A road that goes on through its junction as straight ends no view there.
Each corner of a junction, where its two street lines meet, is an end too, seen across the junction, weighted half the
longest run that comes to it. A place reads the most any end gives it: the end's weight within 8 m of it
(`DreamCity::VistaNear`), fading to nothing at 16 m. A grammar of open ground or of yards reads it where its scope stands
(`DreamCity.Life.Vista.AGrammarOfGroundReadsNearAndVistaWhereItStands`); a building's reads 0.

`lot.*` cannot be read in a profile but on a door's ground (Occupying above), `edge.*` not at all, nor `road.*` in a grammar
(DCG2040). A profile places kit pieces and
nothing else: `roof` and `poly` are a grammar's (DCG2081), since the road's own surfaces are drawn from its class. A
piece keeps its own shape: it is bent onto a curved road by where its origin stands, turned with the road there, so
what runs along the road -- a hedge, a guard rail -- is split along Y into short pieces, or says `Fit = Deform` and has its
mesh bent along the road's centreline, at its height and offset from it (Deforming above). The library holds four profiles over `@dreamcity/kits/Street`, `Boulevard`,
`BoulevardMidpoint`, `Street` and `Guarded` (`@dreamcity/grammars/Streets.dcg`), two settle tables, `EastAsia` and `NYC`
(Settle tables above), and four presets that take them, `Tokyo`, `NewYork`, `Beijing` and `Shanghai` (City.md, Presets). A `Boulevard`'s lamps and trees stand in turn on one line along each verge, as Beijing and Shanghai
plant them, its footpath walked at least 1.5 m wide; a `BoulevardMidpoint`'s trees midway between lamps far enough apart for
`NYC`'s 25 ft between a tree and a lamp. A `Street` stands a bench within 8 m of a stop or 6 m of a crossing and nowhere else,
and a bin by each crossing (`near.*` above; `DreamCity.Library.Settle.BinsAndBenchesGatherByStopsAndCrossings`). Where its
city lets it advertise -- `road.advertising` General or more (`City.md`, Adverts) -- on a side with five shops' doors or more
to 100 m (`road.shop_doors`) and a sidewalk 4 m wide, a `Street` stands a lane of poster columns between the footpath and the
verge, one 12 m from each end of the road, free to move 3 m along it, each face of each marked `point("ad", Lit = Front)` and
going with it as the city is settled -- of `class "column"`, 1.5 m clear and 3 m from a lamp, and `limit AdColumn`, one on a
street, in both of the library's tables; and a `BusStop`'s shelter marks each face of its advertisements
`point(("ad", "screen"), Lit = Back)`, a picture of the city's on its lightbox and a screen a game may draw over, where it
marks a screen alone elsewhere (`DreamCity.Library.Adverts.TowersStreetsAndSheltersAdvertiseAsTheirCityLetsThem`). `Guarded` reads the fields `Opening`, `Crowd` and `Litter`, which a
city that names it declares (`City.md`, Fields): a rail along each kerb, a span every metre or so between posts, a span or a
post any of whose length an opening reaches left out, so the rail ends at a post either side of a driveway or a door's path
(`City.md`, Ways out) or of what a hand opened, a metre from it at most; a litter bin every 12 m where `Crowd` is more than
the place's own draw, and litter every 4 m where `Litter` is; a lamp or a bin in an opening is the city's table's to keep
out (`zone Painted` with `Anchors = Clear`, as both of the library's do; they clear anchors out of a driveway too). Each place's draw is its own, from its scope's stream, so a busier street stands more
bins and moves none (`DreamCity.Library.Guarded.MoreCrowdAddsBinsAndMovesNoneAndTheRailStopsAtItsOpenings`).

`@dreamcity/grammars/Wards.dcg` dresses a ward as it is lived in, by the fields `Upkeep`, `Wealth` and `Age` (`City.md`, The
district's character): `Lived`, a collector's profile, lays a gutter along each kerb -- its silt, a gully at either end and
every 30 m, a puddle where the road lies level, and leaves, paper and butts strewn thicker by the kerb and where the street is
let go -- oil on each half of the carriageway, thicker before the end its traffic stops at, patches of fresher asphalt where
the road is old, manholes every 35 m along the whole road and covers in the paving on its 50 cm courses, all measured from
where the road starts (`road.u`); `Walkup` builds walk-ups on the tower kit, a finer front the better off the ward, its shop
fronts and corner piers only on its fronts -- a side, a metre from its neighbour, is window bays from the ground up, for
no one could see into the slit between two walls' piers, and its back, on the lot's rear line, a plain wall
(`DreamCity.Library.Wards.AWalkUpsShopFrontsAreOnItsFrontsAndItsFrontsAsTheyWere`); and
`WornSquare` dresses a square with trees and benches and strews it as it is kept. A ward kept to 1 is clean; a ward let go is
littered and grimy (`DreamCity.Library.Wards.AWardLetGoIsStrewnAndGrimyAndAKeptOneLiesClean`).

`@dreamcity/grammars/Life.dcg`, over `@dreamcity/kits/Life`, dresses what people set out and what tells what happened
(Occupying above). `CafeStreet`, a street of shops' profile, holds the ground before the shops either side of each shop's door
where a side has five shops' doors or more to 100 m (`road.shop_doors`), as deep as the sidewalk spares beyond its strip and
a walk half its width, 2.44 m at the least, and sets out on each side a cafe's tables, stacked by night, under a parasol by
day, where they have room, else pots or crates, each side its own draw; along its strip, lamps and trees, and in place of a
tree within 15 m of a stop or 10 m of a crossing a stall, its stretch of the strip its own, covered by night. `Washing`, a yard
grammar, hangs washing on a drying rack in a back yard 2 m deep or a side yard 1.2 m wide, the yard its household's ground,
the washing taken in by night. `MarketSquare`, for a city's `PlazaGrammar`, stands a cart, covered by night, on each pitch along
a square's edge within 30 m of a stop or 15 m of a crossing, and a column of light, a tree, a bench or nothing on the rest,
and a column of light every 12 m or so over the rest of the square, lit at night; and where the square
is conspicuous, `vista` more than 20 m, a tale on ground of its own -- a family moving out, an accident, a memorial, works,
each a pack (Kits.md, Packs) -- ranked by how conspicuous its place is. Both of the library's settle tables class what is set
out, keep each occupant's ground clear of all but the uprights (`zone Territory`), and tell two tales in a district at most,
each once (`limit Story`, and a limit of one for each tale): the shops of a town set out on their own ground, its carts stand
where people come by, its yards hang washing, and its square tells the two most conspicuous of the tales it could
(`DreamCity.Library.Life.ShopsSetOutAndASquareTellsTwoTalesAtMostNoneTwice`).

`DreamCity::Grammar::ExpandProfile(Section, Profile, Kit)` expands one piece of road as `Expand` does a lot, a pure
function of its inputs. The section (`FDreamCityRoadSection`) is the piece straightened: a rectangle footprint, X
across the road from the street line on a driver's right to the one on the left -- so the sidewalks and the
carriageway are all reached by `split(X)`, the first cell at the right -- Y along it from where the piece starts, and Z
up. What the profile places comes out in that frame; whoever lays it along the road bends it back on (`City.md`). The
section also holds the road it is laid along (`Road`, a curve through the centreline's points with each one's distance
along it, and `Right`, from the centreline out to where X starts), which a piece laid with `Fit = Deform` is bent
along; a section without one leaves `Deform` as `Stretch`. A
section narrower than `MinWidth` is skipped with DCG5001, said at `Section`. Its scopes hang off the road where a
building's hang off its lot: scope id = H(Scope, sub-edge, path), its paths starting `Section/...`, instance id =
H(Instance, scope), scope seed = H(seed, piece's seed, path); each palette is drawn once per piece.

What a profile lays on a sidewalk stands on it. Where the city's kerb (`Kerb`, `City.md`) raises the sidewalks above the
carriageway, a piece or a point laid in a box whose middle lies off the carriageway is lifted by it
(`FDreamCityRoadSection::Kerb`, between `RoadFrom` and `RoadTo` across the section the carriageway) -- a traffic light and
the lens marked 3.6 m out from it over the road alike, both laid in the same box -- while what is laid on the carriageway,
a drain in the gutter or a manhole, stays on the road. A corner's section is sidewalk all across. The kerb itself is the
bake's (`Roads.md`), so a profile keeps a strip clear by it rather than laying stones there.

What a profile lays under something over the street keeps clear of it: under a building over the street or over a way
through it (`lot.over`, `City.md`), a raised road's or rail line's deck, a raised junction, a station's platform, a deck for
people on foot, a bridge between buildings, or a tunnel's roof (`DreamCityCeilings.h`). A piece whose box rises from below
one to within 50 cm of it is left out, and so is a point marked as high over the street there; and with either goes
everything laid in the same cell of a split -- a pole, the lamp on its arm and the light and the wires marked on it go
together, as a cell `Pole(Size = 60cm) -> Post Arm Glow Wire` lays them. What stands on the raised road's own deck is
not under it, and stays. It is left out as the city settles its dressing, by any table (`City.md`, Settling).

### Overhead wires

A street or corner profile hangs overhead wires by marking where each hangs: `point(("wire", "power"), Offset = (0, 0,
7m))` on a pole's top, `wire` and the line's name -- the point's other tags -- so that a pole can carry several lines.
The bake keeps no place there; it hangs a wire from each such point to the next of its line along the piece, of the
points that stand as far across it to within a metre -- a line on each sidewalk -- and, where two pieces meet at a
junction, from an end of a line on one to the nearest end of the same line on the other, each end once: round each corner
from one road's last pole to the next road's first. No span is longer than 40 m, none passes through something over the
street or within 50 cm under it, and each sags at its middle by 2.5% of it (`DreamCity::HangWires`,
`DreamCityStreetProfiles.h`). It is drawn as a thin tube, a surface of the kind `Cable`, in
the city's material for it or the plugin's near-black `MI_Cable`.

```text
// A utility pole every 15 m or so on the right sidewalk, two lines on it, the power above the telephone.
    RightVerge(Size = 60cm) -> split(Y) "[Gap, Pole]*[Gap]"
    Gap(Size = 15m, Scalable) -> nil
    Pole(Size = 30cm) -> Post Power Phone
    Post -> mesh(Kit.Pole, Fit = None, Place = 0.5)
    Power -> point(("wire", "power"), Offset = (0, 0, 8.5m))
    Phone -> point(("wire", "phone"), Offset = (0, 0, 6.5m))
```

### Corner profiles

A profile whose header says `Corner = true` dresses the corners of junctions instead of roads: the sidewalk round each
corner, from where one road's kerb meets the junction to where the next road's does. A road class names it with
`Corners = Name` (`City.md`). Its piece is the corner's sidewalk straightened as a street profile's right sidewalk is: X
from the street line, 0, to the kerb, `corner.sidewalk`; Y along the kerb, the junction on its left; Z up. Before its start
-- a negative Y -- it runs back along the first road's kerb, and past its end on along the last road's, as far as each road
goes, so what it stands back along a road stands by that road's kerb, not off the end of the corner's curve
(`DreamCity.Streets.Corners.PastItsEndsACornerRunsOnAlongEachRoadsKerb`). Its
expressions read the corner, and neither `road.*` nor `lot.*` (DCG2040), nor can a street profile read `corner.*`; it
takes `Kit`, `Align` and `MinWidth` as a street profile does, and cannot be reversed.

```text
// The library's (@dreamcity/grammars/Streets.dcg), but for its bollards: a traffic light by each end of a
// corner the traffic comes in by, where the junction has lights, the middle lens of its head marked.
profile StreetCorner(Kit = "@dreamcity/kits/Street", Corner = true, MinWidth = 1.3m)
{
    Section -> split(X) "[Path][Verge][Edge]"
    Path(Size = 40cm, Scalable) -> nil
    Edge(Size = 30cm) -> nil
    Verge(Size = 60cm) -> split(Y) "[Start][Middle][End]"
    Middle(Size = 1m, Scalable) -> nil
    Start(Size = 40cm) when corner.signals > 0 && corner.first_in > 0 -> StartSignal StartLight
    Start -> nil
    End(Size = 40cm) when corner.signals > 0 && corner.last_in > 0 -> EndSignal EndLight
    End -> nil
    StartSignal -> mesh(Kit.SignalStart, Fit = None, Place = 0)
    StartLight -> point("signal", Place = 0, Offset = (3.6m, -12cm, 5.4m), Facing = (0, -1, 0))
    EndSignal -> mesh(Kit.SignalEnd, Fit = None, Place = 0)
    EndLight -> point("signal", Place = 0, Offset = (3.6m, 12cm, 5.4m), Facing = (0, 1, 0))
}
```

| | |
| --- | --- |
| `corner.length` | along the kerb, from the first road's cut to the last's, cm |
| `corner.sidewalk` | kerb to street line: the narrower of the two roads' sidewalks, cm |
| `corner.legs` | how many roads meet at the junction |
| `corner.number` | which of the junction's corners it is, counted round it from 0 to `corner.legs` - 1 the way its roads come round (counter-clockwise, by the way each leaves): every other corner is 0, 2, ..., two diagonally across a crossroads |
| `corner.signals` | 1 where the junction has traffic lights, else 0 |
| `corner.angle` | how wide the corner opens between its roads: 90 at a square corner, more than 180 outside a bend, 360 round a dead end |
| `corner.first_rank`, `corner.last_rank` | the two roads' classes' `Priority` |
| `corner.first_in`, `corner.last_in` | the lanes on the corner's side of each road that come into the junction: where traffic arrives by the corner -- by its start where traffic keeps right, by its end where it keeps left |
| `corner.first_titled`, `corner.last_titled` | 1 where each road has a `Title` to write on its name plates, else 0 |
| `corner.first_control`, `corner.last_control` | how each road comes into the junction (`City.md`, Junctions): 0 on its way, 1 giving way, 2 stopping first, 3 by lights |
| `corner.posts` | 1 where a row of short posts is to stand along the kerb round the corner -- the class of either of its roads says `CornerPosts`, the junction has three roads or more and the corner opens less than 150 degrees -- not the straight kerb across from a road that ends on another -- else 0: the library's `StreetCorner` and `CornerSignals` stand the street kit's `HazardPost` along the kerb 1.2 m or so apart and as far from either end (`StreetCorner` with no bollard in the middle then, its lamp alone) |
| `corner.first_length`, `corner.last_length` | how long each road runs from this junction's crossing to the next junction's, cm: what its `road.length` reads |
| `corner.first_directions`, `corner.last_directions` | 1 where the traffic each road brings in by the corner is to be shown which way leads where -- its class says `Directions`, it comes in by the corner and the junction has three roads or more -- else 0 ([Direction signs](#direction-signs)) |

Its scopes hang off the corner, scope id = H(Scope, corner, path), scope seed = H(seed, corner's seed, path). A point it
marks is kept with the road whose end of the corner it stands nearer and the junction (`City.md`): `point("signal")` is
where a traffic light shows that road's light -- the middle lamp of its head, facing the traffic it is for
(`Traffic.md`, The lamps). The street kit's `SignalStart` and `SignalEnd` are traffic lights whose middle lens stands
where the profile above marks it.

### Gore profiles

A profile whose header says `Gore = true` dresses the gores where roads part instead -- where a ramp parts from its
freeway or joins it, or a raised road forks (`Roads.md`, The gore). A road class names it with `Gores = Name` (`City.md`).
Its piece is the gore straightened along its middle: Y from where its sides part, 0, out to its nose, `gore.length` --
less the parapet across the nose of one on a deck; X across it from its right side, 0, to its left, `gore.width`, as one
looks out along it; Z up. The section is as wide as the nose, and where the gore is narrower what is laid in it is laid
across it in proportion -- a piece laid at `Place = 0.5` stands on its middle wherever along it, one at X = 0 on its right
side -- its origin's place, not the piece itself. It is paved as its roads are, with no kerb: nothing stands a kerb up.
Its expressions read the gore and the city's fields, and neither `road.*`, `corner.*` nor `lot.*` (DCG2040), nor can a
street or corner profile read `gore.*`; it takes `Kit`, `Align` and `MinWidth` as a street profile does, and cannot be
reversed, nor be a corner profile too.

```text
// The library's (@dreamcity/grammars/Streets.dcg): a post on its middle every 3 m or so from where it is 60 cm wide, and
// where traffic drives at its nose a crash cushion against the nose instead of the last of them -- alone, where the gore
// is too short for posts before it.
profile FreewayGore(Kit = "@dreamcity/kits/Street", Gore = true)
{
    Section -> split(Y) "[Narrow][Rest]"
    Narrow(Size = gore.length * (60cm / max(gore.width, 60cm))) -> nil
    Rest(Size = 1m, Scalable) when gore.faced > 0 -> split(Y) "<[Posts, Nose], [Lead, Nose]>"
    Rest -> Posts
    Posts(Size = 1m, Scalable) -> split(Y) "[Gap, Post]*[Gap]"
    Gap(Size = 3m, Scalable) -> nil
    Lead(Size = 1cm, Scalable) -> nil
    Post(Size = Kit.Delineator.Size.y) -> mesh(Kit.Delineator, Fit = None, Place = 0.5)
    Nose(Size = Kit.Cushion.Size.y) -> mesh(Kit.Cushion, Fit = None, Place = 0.5)
}
```

| | |
| --- | --- |
| `gore.length` | along its middle from where its sides part to its nose, less the parapet across the nose of one on a deck, cm |
| `gore.width` | across its nose, cm: 3 m |
| `gore.angle` | how wide it opens between its sides, degrees |
| `gore.faced` | 1 where traffic beside it runs out along it towards its nose -- a road parting from another -- so that the nose faces it; 0 where the two join |
| `gore.layer` | 0 on the ground, above it on a deck, below it for sunken roads |

Its scopes hang off the gore, scope id = H(Scope, gore, path), scope seed = H(seed, gore's seed, path), the gore's identity
H(Node, node, "gore", first road, last road) (`DreamCity::GorePieces`, `DreamCityStreetProfiles.h`).

### Name plates

A street or corner profile stands a road's name plates by marking each face of a plate with `point("name", Facing = ...)`:
the bake writes the title of the road the point is kept with -- a corner's by the road whose end it stands nearer, a
street's by its own -- on the face, standing upright and facing the way the point faces, in the font's em
`DreamCity::Lettering::NameHeight` (14 cm) high, centred on the point 4 mm in front of it, and drawn smaller where it
would run wider than `NameWidth` (80 cm); a road with no `Title` (`City.md`) gets nothing written, and the point is kept
as no place (`DreamCityLettering.h`). The words are the filled outlines of the font's glyphs -- the engine's
DroidSansFallback, which holds Chinese, Japanese and Korean as well as Latin -- each curve drawn as straight pieces; a
character it has no glyph for is left as a space, which the bake says. They are a surface of the kind `Lettering`, in
the city's material for it or the plugin's off-white `MI_Lettering`. `road.titled` and `corner.first_titled` /
`corner.last_titled` say where there is something to write, for a profile to stand plates only there. The street kit's
`NamePlate` has its faces where the library's corner profiles mark them:

```text
    FirstName(Size = 1m) when corner.first_titled > 0 -> NamePlate NameFront NameBack
    FirstName -> nil
    NamePlate -> mesh(Kit.NamePlate, Fit = None, Place = 0.5)
    NameFront -> point("name", Offset = (1cm, 0, 2.64m), Facing = (1, 0, 0))
    NameBack  -> point("name", Offset = (-1cm, 0, 2.64m), Facing = (-1, 0, 0))
```

The library's street profiles stand their lamps along each verge -- `Boulevard`'s in turn with its trees, `Street`'s and
`Guarded`'s every 10 m or more -- and on a stretch between junctions too short for that row, 6 m long or more, one in the
middle of each verge. Its corner profile `StreetCorner` stands one on each corner of a junction of wide roads -- rounded
more than 8 m -- and at a smaller one's on every other corner 4 m round or more (`corner.number` 0 or 2), two diagonally
across a crossroads: the lamps round a junction about as far apart as along a street, 2.5 to 3.5 times as high as they
are. Each stands by its corner's middle -- a long corner's beside its bollard -- clear of the crossings at its ends, its arm
over the junction. A junction is lit first and its stretches after, as cities set their lamps out, and no stretch is left
dark however close its junctions come. Each lamp marks where its light falls with `point("light")` (`Runtime.md`, By night)
(`DreamCity.Library.Lamps.NoStretchOrJunctionOfTheLibrarysStreetsIsLeftDark`).

The library's street profile stands benches, and its bus stop a shelter, whose seats are the street kit's: the bench's three
along it, facing the road, and lain on whole, the shelter's four along its bench (`Kits.md`, Points) -- somewhere for someone
to sit, as a behaviour's `Use(seat)` takes one (`Behaviour.md`).
The shelter stands by the kerb, open to the road 1.07 m back from it, and the stop marks the walk behind it with its own
`walk(Min = 1.5m)`; the boulevards mark theirs whole, but by a stop -- one as near as the stretch is long -- in paces of a
metre or so and none where `near.stop` is 0, so where a stop stands the walk is the stop's. The street's lamps stand where
they were laid, a stop's stretch or not, and a stop takes none of them away but the one in front of its shelter's opening
where the shelter has no room else. The shelter is free to slide 4 m along the kerb either way -- as far as the stop's 12 m
leave it -- its seat and screens with it, to where they leave it room and leave its way on board clear: from its open side
to half a metre past the kerb, as long as it, marked `point("boarding")` with that footprint, which a lamp's post on the
kerb's edge stands on (`DreamCity.Library.Stops.AShelterStandsBetweenTheStreetsLampsUnderEitherTable`,
`DreamCity.Library.Stops.TheNightTownsSheltersWaysOnBoardAreClear`). Where the lamps stand too close for any of those 4 m
to leave that way clear, it stands where one lamp alone stands on it, the nearest such place, and takes that lamp's place
(`Takes = "lamp"`), which is left out and said: a post where people step on board is worse than a lamp the fewer, and the
shelter's lightboxes light the stop. Nothing else gives way to it
(`DreamCity.Library.Stops.AShelterSlidesClearOfTheLampsOnTheKerbOrTakesTheOneInItsWay`). The sign, placed after the lamps
(`Rank = -1`), slides up to 1.5 m clear of them too, and takes none. The shelter marks each face of its advertisements with `point("screen", Size = ...)`, as big
as the face, 1.25 m up its middle: the two faces of the lightbox along its back, facing the road and the walk, and the two
of the one across
its last end, facing in and out along the street -- the lit lightbox the kit draws, where a game may draw a live picture
over it (`Runtime.md`, What the asset keeps; the bridge to DreamGUI, `Extras/DreamCityDreamGUI`).

Any `point("screen")` is read the same way, whatever draws over it: its place is the middle of the face; `Facing` -- once
baked, `FDreamCityPoint::Forward` -- is the way the face looks, out of it towards whoever sees it, the face upright and
square to it; `Size` is the face's width, level across it, then its height, cm. Its right, as one standing before it sees
it, is `Forward` x up -- a face looking along +Y has its right along +X -- and its top is up. A picture laid over it lies
just before it, a centimetre out along `Forward`, as big as `Size`.

A guard rail along a kerb is marked with `point("barrier")` at the middle of each piece of it, 2 m or so long: nobody crosses
the road through it away from its crossings -- no way over is laid within 1.2 m of one (`Traffic.md`, the walk graph) --
and it is no place to go to. Where the rail stops, at an opening, people may.

A bus or tram stop's sign is marked the same way with `point("title")`: the bake writes the title of the stop's line
(`Transit.md`, Buses and trams) on it as it writes the stop word below, and keeps no point. A stop is dressed with its line's
profile (`Stop`) on its stretch of sidewalk, from the street line to the kerb (`DreamCity::StopPiece`); `road.forward` is 1
where its vehicles' fronts stand at the section's end and 0 where they stand at its start, and `road.titled` is 1. The
library's `BusStop`:

```text
    Kerbside(Size = 70cm) when road.forward > 0 -> split(Y) "[Space][Pole][Ahead]"
    Kerbside -> split(Y) "[Ahead][Pole][Space]"
    Pole(Size = 60cm) -> BusSign SignFront SignBack TimetableFront TimetableBack
    BusSign -> mesh(Kit.BusSign, Fit = None, Place = 0.5, Slide = 1.5m, Rank = -1)
    SignFront -> point("title", Offset = (0, 1cm, 2.45m), Facing = (0, 1, 0))
    SignBack  -> point("title", Offset = (0, -1cm, 2.45m), Facing = (0, -1, 0))
    TimetableFront -> point("timetable", Size = (36cm, 79cm), Offset = (0, 3.5cm, 1.375m), Facing = (0, 1, 0))
    TimetableBack  -> point("timetable", Size = (36cm, 79cm), Offset = (0, -3.5cm, 1.375m), Facing = (0, -1, 0))
```

Its timetable is marked with `point("timetable", Size = (w, h))`: on a face that size the bake writes the line's title across
the top and under it each of its stops a line, in the order the line runs them, from the left -- each by its `Title`, else
its name -- the one the sign stands at marked with a dot before it, as big as the face holds them all
(`DreamCity::Lettering::ShapeTimetable`), and keeps no point.

A stop sign's face is marked the same way with `point("word")`: the bake writes the city's `StopWord` (`City.md`,
Junctions) there, `SignHeight` (26 cm) high at most and no wider than `SignWidth` (44 cm), and keeps no point. The street
kit's `StopStart` and `StopEnd` are blank, their faces where the library's corner profiles mark them:

```text
    Start when corner.first_control == 2 && corner.first_in > 0 -> StopStart StopStartWord
    StopStart -> mesh(Kit.StopStart, Fit = None, Place = 0.5)
    StopStartWord -> point("word", Offset = (0, -20.1cm, 2.25m), Facing = (0, -1, 0))
```

## Signs

A building's grammar marks the face of a sign with `point("sign", Size = (w, h))`: the city's words are written there
(`DreamCity::LetterSigns`, `DreamCityBuildings.h`), as big as a face `w` wide and `h` high holds less 8% at each edge, its
middle at the point, standing upright and facing the way the point faces, half a centimetre in front of it -- along one
line, or, on a face half again as high as it is wide, a character a line down from the top, as an upright sign is
written (`DreamCity::Lettering::ShapeSign`): each character in its face's form for upright text where the face has one --
its OpenType `vert` or `vrt2` substitution, the long vowel mark running down the line, a comma at the top right of its
square -- where that form is of the character's own box, moved or turned a quarter (the engine's DroidSansFallback names
other glyphs in its table, a ring for the long vowel mark, and is not believed); else, if it runs along a line (a long
vowel mark, a dash, a tilde, a bracket), turned a quarter clockwise, else as it stands; its triangles and the outline an
atlas of words draws it from alike
(`DreamCity.Grammar.Signs.AnUprightSignWritesEachCharacterInItsUprightForm`); along a line, as the engine shapes the line,
kerned (City.md, The atlas of words). A sign says its `Size`; one that does not is an error. The words are the city's
`SignWords`, or its district's where it gives its own (`City.md`); a city with none writes nothing. Which word is
`H(the building's seed, "sign/<Word>")` of them, so the signs of a building that give one `Word` -- 0 unless they say --
say one word: a shop's name on its fascia and down its upright sign alike, and `Word = scope.level` a name for each floor
of a building let floor by floor. `Material` is what its words are drawn in, a material's path or one of the kit's
palettes, drawn once for the building as a mesh's is; the plugin's white neon, `MI_NeonWhite`, unless it says. A shop's lot
of a brand (`City.md`, Shops and brands) writes its brand's `Word` on every one of its signs instead, in its brand's face --
what the face has no glyph for in Droid Sans Fallback, at its em, the whole word where it has none of it -- and colour, in
`MI_NeonBrand` unless the sign says its own
`Material` (`DreamCity.Signs.Brands.ABrandsSignIsWrittenInItsColourAndFont`). A sign of no brand is written in the face its
district or city gives, `SignFont`, and given the colour it gives, `SignInk`, for a material that paints its letters so --
`Material = "Print"` where a kit names `MI_SignPrint` so (City.md, Shops and brands); a board's chalked words in
`MI_SignChalk`, light whatever they are inked (Kits.md). A sign is no place to go to: the bake
keeps no point there.

The city's dressing marks signs the same way -- a street's, a corner's or a stop's profile, and the grammar a yard, a square
or a park is dressed with (City.md, Yards, Dressing open ground) -- and each is written as a sign of a lot
(`DreamCity::DressingSignLot`, `DreamCity::LetterDressingSigns`): one a profile marks on the ground a shop's door holds
(Occupying, above), as a sign of the door's lot, its brand's word in its face and colour or its words as its building's
own signs say them -- a board set out beside a cafe's door says the cafe's name; one open ground's grammar marks, as a sign
of the lot the ground is dressed as -- a yard's, its lot's; a square's, of no district, in the words of the district of the
lot nearest; and any other -- a post by the kerb -- as a sign of no lot, of no brand, in the words, face and colour of the
district of the lot nearest where it stands, within 20 m as a field reckons it (City.md, Fields), else the city's, which of
them drawn from the street's or the ground's own seed, `H(seed, "sign/<Word>")`, so the faces of one post that give one
`Word` say one word. The bake writes them into the dressing's surfaces with the rest of it, its atlas of words laying them as
it lays a building's, and keeps no point there either
(`DreamCity.Signs.Dressing.AStreetsAndAYardsSignsAreWrittenAsTheirLotsOrTheirDistrictsAndAreNoPlace`); a city grown at run
time draws them as baked, as it does its streets.

The words are part of the building wherever it is made -- the bake, the Expand Building node, a city grown at run time
(`FDreamCityBuilding::Letters`) -- since the asset keeps the words and the brands (`FDreamCityExpansion::SignWords`, `Brands`), and are drawn into the
building's surfaces, in their material, after its polygons. A sign stands out from its wall on a piece of the kit; its words
are marked on each face that is read -- here a blade sign standing out from a bay 50 cm wide:

```text
    Blade     -> BladeBox BladeLeft BladeRight
    BladeBox  -> translate(0, 4m, 0) size(50cm, 2.4m, 1.2m) mesh(Kit.BladeSign)
    BladeLeft  -> point("sign", Size = (1m, 2.2m), Offset = (-26cm, 5.2m, 60cm), Facing = (-1, 0, 0), Material = "Neon")
    BladeRight -> point("sign", Size = (1m, 2.2m), Offset = (26cm, 5.2m, 60cm), Facing = (1, 0, 0), Material = "Neon")
```

A sign's words are read from across a street, and there are many of them: each curve of their glyphs is drawn with fewer
pieces than a name plate's -- within a fortieth of the em of it, three at most (`DreamCity::Lettering::Shape`, Coarse). Each
word is drawn once into its city's atlas of words, and a sign is a quad of its cell, as big as the word is written on it
(`City.md`, The atlas of words); only a word the atlas has no room for is written as triangles.

### Raised letters

A sign says how far its letters stand out of its face with `Raised`, a length from 0.5 to 30 cm, and how far in their front
edge is rounded over with `Bevel`: a length, or a length and in how many steps from 1 to 4, `Bevel = (1cm, 3)`; a quarter
of `Raised` in 2 steps unless it says. Where its lot raises its signs -- where it advertises at Showcase, or its district
or city says (City.md, Raised signs) -- its word is a mesh of its glyphs standing on the sign's face where its flat words
would lie: its front `Raised` out of the face, its edge rounded over by `Bevel`, its sides back to the face, painted in its brand's colour
or its district's ink; drawn within 40 m of the camera and its quad, as a flat sign's, beyond, the one handing over to the
other (`DreamCity.Signs.Raised.ASignSaysHowFarItsLettersStandOutAndACityOrDistrictWhereTheyDo`,
`DreamCity.Signs.Raised.ARaisedSignStandsItsWordsMeshOnItsFaceNearAsTheBakeAndAGrownLotDo`). Anywhere else its letters lie
flat on it, as any sign's. `Raised` or `Bevel` on any point but a sign, or a `Bevel` with no `Raised`, is an error
(`DCG5094`), as is a `Raised` other than a length from 0.5 to 30 cm, or a `Bevel` other than a length with 1 to 4 steps
(`DCG5095`), or a `Bevel` wider than the letters stand out (`DCG5096`). A fascia whose letters stand 4 cm out, their edge
rounded over a centimetre in 3 steps:

```text
    FasciaSign when lot.shops > 0 -> point("sign", Size = (6m, 60cm), Offset = (0, lot.sign_band + 30cm, 23cm), Raised = 4cm, Bevel = (1cm, 3))
```

The library's towers raise their fascia's sign so, 4 cm.

### Door plates

A building's grammar marks a door's number plate with `point("number", Size = (w, h))`, near the door's own `point("door")`:
the number of the building's door nearest it, within 3 m, is written there as a sign of no brand is -- as big as the face
holds, half a centimetre in front of it, facing the way the point faces, in `MI_NeonWhite` or its `Material` and the colour
its district gives signs, `SignInk` -- but always in the engine's default face, whatever face the district's signs are in. It
says the number as its street's names table writes a plate (`Numbers { Plate = "No. {n}"; }`, above): the number alone
unless the table says, a number shared as `Sub` writes it, 12-1 (`DreamCity.Addresses.ADoorsPlateSaysItsNumberAsItsStreetsTableWritesAPlate`).
A plate near no door with an address says nothing; one of no `Size` is an error (`DCG2005`). A plate is no place to
go to: the bake keeps no point there. The library's medieval houses have one beside the door at eye height, the towers one
beside the lobby door, the Kyoto houses one on the post beside the noren:

```text
    Door(Size = Kit.Door.Size.x) -> DoorLeaf Way DoorPlate
    Way                          -> point("door")
    DoorPlate                    -> point("number", Size = (36cm, 18cm), Offset = (78cm, 175cm, 12cm))
```

A city has as many plates as doors, each its own words, which no atlas of words holds. So they are written from an atlas of
their characters instead (City.md, The atlas of plates): along a line, each character of the plate but a space a quad of its
cell, side by side as the pen moves along it, at the em a sign writes the whole line at
(`DreamCity.Addresses.Plates.APlateIsWrittenACharacterAtATimeFromItsCitysAtlasOfPlates`). A plate with a character the atlas
has no room for, an upright plate -- on a face half again as high as it is wide -- and every plate of a city with no atlas of
plates are written as triangles.

### Direction signs

Traffic coming into a junction of three roads or more by a road whose class says `Directions = true` (`City.md`) is shown
which way leads where. `corner.first_directions` and `corner.last_directions` are 1 where the traffic each of a corner's two
roads brings in by it is to be shown, and a corner profile stands a sign for it -- the library's 12 m back along that road,
where it runs more than 13 m (`corner.first_length`, `corner.last_length`) -- and marks its face with
`point("directions", Size = (w, h))`; the bake draws there, for the traffic coming in by the road the point stands nearer the
end of, its ways out (`DreamCity::Directions::WaysOut`, `DreamCityDirections.h`): of the junction's other roads with a lane
leaving it, the one nearest straight on within 35 degrees, and on either side the one nearest square to the way in. Each
says, a line each, its road's `Title` -- not straight on where it is the road coming in -- and where it leads, followed from
the junction for 800 m as straight as the roads let it: the `Title` of the first landmark whose lot comes within 60 m of
it, else of the first district other than the one coming in -- the district of most of the lots beside the road it comes by
-- with a lot facing the way and beside it, within 60 m; first by how far along the way, past the junction's own corners,
20 m on, whose lots face every way out of it (`City.md`); where every way leads to one place, none says it. The face is
drawn as a diagram
in the city's lettering (`DreamCity::Directions::ShapeSign`): an arrow up from the bottom of the middle to a junction a
little under the middle, on up to a head where there is a way straight on and out to a head on either side where there is a
way that way, what each way says above its head straight on and beside its head each side. Like the name plates, the signs
are the bake's: a city grown at run time draws its streets as baked.

The library's `StreetCorner` stands one 12 m back along the road coming in, before its crossing and stop line: a post by
the kerb, an arm over the lanes and a plate in a guide sign's blue hanging from it, 4.4 m by 2.4 m with its bottom 4.7 m up,
facing the traffic (the street kit's `DirectionPost`, `DirectionArm`, `DirectionPlate`). The pieces are placed from the start of the
40 cm the corner's start gives them, and the point, on a level scope, from its middle, 20 cm on:

```text
    StartWays when corner.first_directions > 0 -> WaysStartPost WaysStartArm WaysStartPlate WaysStartFace
    StartWays -> nil
    WaysStartPost  -> mesh(Kit.DirectionPost, Fit = None, Place = 0, Offset = (10cm, -12m, 0))
    WaysStartArm   -> mesh(Kit.DirectionArm, Fit = None, Place = 0, Offset = (10cm, -11.99m, 7.1m))
    WaysStartPlate -> mesh(Kit.DirectionPlate, Fit = None, Place = 0, Offset = (1.4m, -12.12m, 4.7m))
    WaysStartFace  -> point("directions", Size = (4.2m, 2.2m), Place = 0, Offset = (3.6m, -12.33m, 5.9m), Facing = (0, -1, 0))
```

### Ads

A grammar or a profile marks the face of an advertisement with `point("ad", Size = (w, h))` -- a shelter's lightbox, a poster
on a wall or a column, a billboard -- its middle at the point, facing its way, `w` wide and `h` high; one that says no `Size`
is an error. What it shows, `Ad`: `Any` picture of the city's adverts tables (City.md, Adverts), unless it says; `Shop`,
one of its lot's brand (`lot.brand`); or a brand's own, by its name, `Ad = Brindlo`. How it is lit, `Lit`: `None`, a printed
picture, unless it says; `Back`, a lightbox's, lit from behind; or `Front`, a billboard's, lit by its lamps. The one shape of
picture it shows, `Shape = (3, 1)`, width to height, where it says one: pictures of that shape alone, uncut (City.md, Adverts).
A point that is no ad saying any of them, or one saying anything else -- a shape of nothing -- is an error (`DCG2006`). An ad's
face is no place to go to; a point may be a screen's face as well, `point(("ad", "screen"), ...)`, for a game to draw a live
picture over (Runtime.md) (`DreamCity.Adverts.AnAdsFaceSaysWhatItShowsAndIsNoPlace`, `DreamCity.Adverts.AFaceOfAShapeTakesOnlyPicturesOfIt`).

```text
    Poster -> point("ad", Size = (101.6cm, 152.4cm), Offset = (0, 1.4m, 2cm), Ad = Shop)
    Board  -> point("ad", Size = (6.1m, 3.05m), Offset = (0, 3m, 30cm), Lit = Front)
    Wide   -> point("ad", Size = (9.15m, 3.05m), Offset = (0, 3m, 30cm), Shape = (3, 1), Lit = Front)
```

## Diagnostics

Each has a code, a severity, a message, and the line and column of the source it concerns (expansion reports the
rule, operator or tail that met the problem, once per position with a `Count`).

| Code | | Code | |
| --- | --- | --- | --- |
| DCG1001 | unknown character | DCG2030 | a split symbol has no size |
| DCG1002 | string not closed | DCG2031 | `Size = auto` on a symbol that is not a mesh terminal |
| DCG1003 | comment not closed | DCG2032 | a symbol's size given twice |
| DCG1004 | malformed number or unknown unit | DCG2033 | Override for a symbol not in the string (warning) |
| DCG1005 | unknown escape | DCG2040 | not constant where it must be, or not read where it stands |
| DCG1010 | expected a token | DCG2050 | no `Lot` rule (`Section` in a profile, no kind of ground's in a yard grammar) |
| DCG1011 | unexpected token | DCG2060 | bad `comp` (unknown or repeated category, `Bend` or `Wrap` on `comp(Edges)`) |
| DCG1012 | something after the end of a rule | DCG2070 | unknown kit slot or colour (with a kit given) |
| DCG1020 | fit string does not parse | DCG2080 | reserved (`geoscript`) |
| DCG2001 | unknown symbol | DCG2090 | import not resolved (warning) |
| DCG2002 | name defined twice or differing only in case | DCG5001 | lot unusable, or narrower than MinFrontage; road narrower than MinWidth |
| DCG2003 | unknown name or member | DCG5002 | operator does not apply to this scope |
| DCG2004 | unknown argument | DCG5010 | setback or offset leaves nothing |
| DCG2005 | missing argument | DCG5011 | a shared edge is set back (warning) |
| DCG2006 | wrong kind of argument | DCG5012 | shared edge built twice, no Party entry (warning) |
| DCG2007 | argument given twice | DCG5020 / 5021 | split leaves a gap / is too short (warning) |
| DCG2010 | dimensions do not match | DCG5022 / 5023 | no positive size / repetition cap, or a scatter trying too many places |
| DCG2020 | rule can never apply (warning) | DCG5030 / 5031 | roof flat: no skeleton / every edge upright (warning) |
| DCG2021 | symbol not PascalCase (warning) | DCG5040 / 5041 | depth guard / scope or piece budget: nothing is built |
| DCG2081 | `roof` or `poly` in a profile | DCG5050 / 5051 / 5060 | missing kit slot / lot value / bad value |
| | | DCG5052 / 5061 | field the city does not declare / decal on a scope that is not level (warnings) |
| | | DCG5062 | a pack laid with a Fit that would stretch, tile or deform it: none of it is laid |
| | | DCG5063 / 5064 | `occupy` by doors outside a street profile / on a scope that is not level: nothing is held |
| | | DCG5070 / 5071 | once the dressing is settled, a piece stands in a walk / a walk is narrower than its `Min` (warning) |
| | | DCG5072 | two ads of an adverts table with texts known to a localization by one key: of one brand, neither given an `Id` (error) |
| | | DCG5080 | a point laid `Every` so far along a box shorter than that: none is laid there (warning) |
| | | DCG5082 | a piece of a slot that moves bent onto a curve (`Fit = Deform`): drawn as triangles, it does not move and is no item of the interaction (warning; `Interaction.md`) |
| | | DCG5094 / 5095 / 5096 | `Raised` or `Bevel` on a point but a sign, or a `Bevel` with no `Raised` / either out of its range / a `Bevel` wider than `Raised` |
| | | DCG5097 / 5098 / 5099 | `interior()` on a scope that is not level, no room kept (warning) / its kind no word, or a `Height` or `Wall` out of its range (error written, warning read) / a second room of a kind on one building, the first kept (warning) |
| | | DCG5100 / 5101 | `room.*` in a grammar that furnishes no room / a room grammar with no `Room` (errors) |
| | | DCG5102 / 5103 | `lining` or `keep` in a grammar that furnishes no room / `keep`'s `Door` or `Aisle` not a length of nothing to 5 m (errors) |
| | | DCG5104 | parts of a building's footprint narrower than `DreamCity.Grammar.LeastPart` (4 m) cut away before it grows: an arm of its lot (info; `City.md`, Setback) |

Some warnings are a grammar falling back as it was written to on a lot it does not fit, not a fault: a split
that leaves a gap or has no room (DCG5020 / 5021) on a face narrower than its string, a lot set back to nothing
(DCG5010). The library's cities show one -- a medieval lot too small for its setback -- and it is built as meant; each
warning names its first place and counts the rest. A layout's warnings about roads and junctions are
another matter (`Roads.md`).
