# Kits

A grammar places kit pieces by slot: `mesh(Kit.Window)` asks its kit for the slot `Window`, its size and how its mesh
sits. A `.dck` file lists those slots. `DreamCity::Dck::Compile(Source, Meshes)` (`DreamCityCompiler`) compiles one
file to its kits, with its diagnostics; `Meshes` answers `Size = auto` and `Pivot = auto` from the meshes' bounds, and
whether a material named is there -- the loaded assets in the editor and the commandlet, a table in tests.

```text
// The Kyoto kit: posts, doors, panels and tiles, sized by hand.
kit "@dreamcity/kits/Kyoto_A"
{
    /// Posts are modelled with their origin at the foot of their centre line.
    Post        { Mesh = "/Game/Kyoto/SM_Post";     Size = (12cm, 280cm, 12cm); Pivot = (6cm, 0, 6cm); }
    NorenDoor   { Mesh = "/Game/Kyoto/SM_Noren";    Size = (182cm, 220cm, 6cm); }
    ShojiPanel  { Mesh = "/Game/Kyoto/SM_Shoji";    Size = auto; Pivot = auto; }
    KoshiWindow { Mesh = "/Game/Kyoto/SM_Koshi";    Size = (91cm, 280cm, 8cm); Forward = -Y; Up = Z; }

    category Window = { KoshiWindow: 3, ShojiPanel };
}
```

A kit is named by its package, the string a grammar's `Kit` names it by; a file may hold several. Statements and
values are written as in `.dct` (`City.md`).

## Slots

A slot is measured in its scope's axes: X along the face, Y up it, Z out of it.

| Property | |
| --- | --- |
| `Mesh` | the static mesh's path; none leaves the slot a box of its size |
| `Size` | `auto`, a length along X, `(x, y)` or `(x, y, z)`; what is not given comes from the mesh's bounds |
| `Pivot` | `auto` or `(x, y, z)`: where the mesh's origin sits, from the box's minimum corner; the bounds say it when not given |
| `Footprint` | a length, a square's side, or `(x, y)`; `0` for none: the ground a piece of the slot takes as the city settles its dressing, along X and Y, centred on the mesh's origin and placed, turned and scaled as the mesh is, where the rule placing it gives no `Footprint` of its own -- a tree its trunk, not its crown, so that trees in a park closer together than their crowns are not left out for standing too near one another (`Grammar.md`, Settling; `DreamCity.Settle.Footprint.ATreeTakesTheGroundItsSlotSaysOnAGridCloserThanItsCrown`); unsaid, the base of its box. A lot is placed as it was whatever it says, its cache kept, as one baked before a slot could say it is (`DreamCity.City.BakeCache.AGrammarAKitOrAMeshChangedMakesTheLotsThatReadItAgain`). The library's `Life` and `Street` kits' `Tree`s take a metre's |
| `Forward`, `Up` | the mesh's axes that run along the face and up it: `X`, `Y`, `Z`, `-X`, `-Y` or `-Z` (default `X` and `Z`); out of the face is Forward x Up |
| `Materials` | one per material slot of the mesh, in order: a material's path, one of the kit's palettes, or `""` to keep the mesh's own; slots after the last keep theirs |
| `Material` | the first of `Materials`, alone |
| `Flat` | a material's path or one of the kit's palettes: what a game draws a surface tiled with the piece in, as one polygon (below) |
| `Flip` | `true` turns the mesh's `Forward` the other way: `Forward = Y; Flip = true;` is `Forward = -Y;`, in whichever order they are written |
| `Scalable` | `true` lets the piece stretch or shrink to fill what a fit leaves over: a grammar symbol sized from the slot is Scalable by default (below) |
| `Tileable`, `Mirrorable` | `true` says the piece tiles a surface, or may be placed mirrored: kept on the slot for tools, which the grammar does not read |
| `Decal` | `true` says the piece is a decal on the ground -- a flat piece in a decal material, oil or a puddle: nothing collides with it and it casts no shadow, and it is tagged `decal` too (below) |
| `Collision` | `Own`, `Merged`, `Apart` or `None`: how the piece collides -- a body of its own, its mesh's simple shapes merged into its lot's body, merged but kept apart from its neighbours', or nothing; unsaid, as where it stands says (How a piece collides, below) |
| `Tags` | a word or a list of them, `Tags = ("window", "glass")`, kept on the slot for tools; what a piece of the slot is when the city settles its dressing, with what its rule's `Tags` add (`Grammar.md`, Settling); `tree` says it is a tree, its leaves falling from it in their season: the bake marks where every piece of the slot's meshes stands -- a point tagged `tree` at its root, its crown's width and height its `Size` -- of the kind another of its tags names, `Deciduous`, `Gold`, `Evergreen` or `Grass` (`Environment.md`, The season it is drawn in), `Deciduous` if none does (`DreamCity.Streets.Trees.TheBakeMarksWhereEachTreeStands`) |

`Size = auto` and `Pivot = auto` read the mesh's bounds turned into the scope's axes, so a mesh modelled lying down
or facing the other way is measured as it will stand. Without a mesh, or with nothing to read meshes from, `auto` is
an error (`DCK8001`); with meshes to read, a mesh that is not there is one too (`DCK8002`).

A piece a grammar tiles a surface with -- a roof tile, a slate, a roof's floor -- can name a `Flat` material, or a
palette drawn once per building as `Materials` are: a city built for a game draws a surface tiled with it
(`mesh(Kit.RoofTile, Fit = Tile)`) as one polygon in that material, at the piece's depth, so the material draws the
tiles into it: no tile is laid, nothing steps round a hip or a verge, and a roof is one polygon instead of hundreds of
pieces. A city built for an offline render lays the pieces themselves and cuts those at the surface's edge out of
their meshes, with the normals, tangents, colours and texture coordinates the mesh is built with (`Grammar.md`,
Terminals; `Project.md`, Offline). A `Flat` that is not there is an error with something to
look it up in (`DCK8003`), and so is a palette the kit does not have (`DCK2003`).

Where meshes can be read, a slot also keeps how its mesh's texture lies across its top -- what of it faces up out of the
face, a plane through its texture coordinates (`FDreamCityKitSlot::TopU`, `TopV`, `TopOrigin`; none where they stray
from one, as islands of an atlas do). What a game draws flat of a piece -- the surface of a `Flat` slot, the cut edge of
a tiling -- is textured so, one piece's texture after the next from where the tiling starts, and a cut part as the piece
it is cut from would be in its cell: a flat roof's floor and its cut edges read as the tiles they stand for.

A **category** is a weighted set of slots, `{ A: 3, B }`, a weight defaulting to 1; a grammar that names it gets one
of its slots, drawn per scope -- a pack among them, so a category of packs is a set of variants of one arrangement, each
place drawing its own.

A **pack** is several pieces placed together as one: a set of cafe tables with its parasol and its menu board, a stall
with its crates, what a moving family leaves on the pavement. It is a slot of the kit, named as one, whose pieces are
other slots -- or meshes by their paths -- each where it stands in it:

```text
pack CafeSet
{
    Tags = "cafe";
    place Table   { At = (0, 0, 0); }
    place Chair   { At = (60cm, 0, 0); Rotation = (0, 180deg, 0); }
    place Chair   { At = (-60cm, 0, 0); Scale = 0.9; }
    place "/Game/Props/SM_Menu" { At = (0, 80cm, 0); Rotation = (0, 90deg, 0); }
}
```

`At` is where the piece's slot's pivot stands, three lengths in the pack's axes -- the scope's it is laid in, as a slot's
box is measured; `Rotation` how it is turned, pitch, yaw and roll, kept as written; `Scale` one factor or three; `Shown`
when it is drawn, `Day` or `Night` alone or `Always`, whatever the rule laying the pack says unless `Always` -- a parasol up
by day and furled by night in one pack, the points of a piece off while it is not drawn (`Interaction.md`, A city's); a
slot as often as it stands there. `Tags` are what each of its pieces is besides what its own slot says. Its box is its pieces'
boxes taken together as they stand -- a mesh by its path measured where meshes can be read, a point elsewhere -- and its
pivot where its own origin is from that box's minimum corner, so a grammar reads `Kit.CafeSet.Size.x` as of any slot. A
grammar lays it with `mesh(Kit.CafeSet, Fit = None)` or `Center`: the pack is placed as a slot of its box would be,
bent onto a road with it, and each piece laid where it stands in it -- a piece each, of its own identity, its own slot's
mesh and materials, tinted and grimed as the rule says -- and the dressing settles it as one piece, every piece tagged as
the pack is (`Grammar.md`, Settling; `DreamCity.Kits.Pack.APackReadsAsWrittenAndPlacesToTheBit`). A pack is laid whole: a
rule that would stretch, tile or deform it lays none (DCG5062). A pack places slots and meshes, not packs (`DCK2006`), a
slot it names that the kit lacks is `DCK2003`, and one that places nothing `DCK2005`. The kit editor lists packs apart
from slots (`FDreamCityDckOutlineKit::Packs`).

`Scalable`, `Tileable`, `Mirrorable`, `Decal` and `Flip` are `true` or `false`, anything else is a wrong kind of value
(`DCK2006`); so is a `Tags` that is not words. `FDreamCityKitSlot` keeps `bScalable`, `bTileable`, `bMirrorable`, `bDecal`
and `Tags`; `Flip` is folded into the slot's `MeshRotation`.

A **decal** (`Decal = true`) is what lies on the ground and is no thing of its own: a stain, a patch of asphalt, a puddle.
Its mesh is a flat piece facing up a little over the ground, drawn in a deferred decal material -- which colours what lies
under it and leaves its bumps -- and so not Nanite, which draws no decal. Its pieces are gathered apart from any other of the
same mesh (`FDreamCityInstanceGroup::bDecal`), and every path that draws them -- the cell bake, a city grown at run time, the
preview -- draws them with nothing colliding with them and no shadow (`DreamCity::ApplyDecal`). The slot carries the tag
`decal` besides, for whatever reads what pieces are by their tags to take them last; a decal a scatter strews is settled at
the stage `Decal` (`Grammar.md`, Settling). A decal takes no grime, being dirt itself, and a grammar lays it on level ground
only: a rule that would lay it up a wall or a roof's slope lays none (DCG5061).

A slot that is `Scalable` makes the symbols sized from it Scalable: in a split, a symbol whose rule says `Size = auto`
or `Size = Kit.<Slot>.Size.x` stretches to fill the face as if its rule said `Scalable`, unless the rule says
`Scalable = false`. The kit editor's fit preview does the same for the slots it fits, so the row it shows is the row a
split makes.

A kit's arguments -- `kit "@a/k"(...) { }` -- mean nothing: a kit is named by its package alone, and no grammar or
tool passes it a value. They are accepted and left out with a warning (`DCK2091`), as an import is (`DCK2090`).

## Seasons

A slot says how it is drawn in a season of the city's (`City.md`, Seasons) in a block named for the season -- `Spring`,
`Summer`, `Autumn` or `Winter` -- with another `Mesh`, other `Materials` (or `Material`), another `Flat`:

```text
Tree { Mesh = "/DreamCity/Kits/Street/SM_Tree"; Size = (400cm, 400cm, 760cm); Up = Y; Material = "/DreamCity/Kits/Materials/MI_Leaves";
       Autumn { Material = "/DreamCity/Kits/Materials/MI_LeavesAutumn"; }
       Winter { Mesh = "/DreamCity/Kits/Street/SM_TreeBare"; } }
```

A city dressed for that season draws the slot so, and in any other season, or none, as the slot itself says
(`DreamCity::Kit::InSeason`): the kit the city keeps in its asset is the one it draws, so a city grown at run time draws what
the bake drew. A season changes only how the piece is drawn, never where it stands or what it is: its `Size`, `Pivot`, `Footprint`, axes,
`Scalable`, `Decal`, `Collision` and `Tags` are the slot's alone (`DCK2008`), so a city dressed for another season lays every piece where it
lay. A season's mesh is drawn in the slot's box as the slot's own is, so it is modelled to the same size. A season said twice
is `DCK2002`. `FDreamCityKitSlot::Seasons` keeps what each says (`FDreamCityKitSeason`), none once the kit is drawn for one.

## Materials and palettes

A kit made of one set of meshes dressed many ways -- the same wall panel white, cream or black, the same window lit
warm or cool -- says so per slot, and a **palette** says which ways:

```text
kit "@game/kits/Tokyo"
{
    palette Panel = { "/Game/Tokyo/MI_Panel_White": 3, "/Game/Tokyo/MI_Panel_Cream", "/Game/Tokyo/MI_Panel_Black" };
    palette Light = { "/Game/Tokyo/MI_Window_LitWarm", "/Game/Tokyo/MI_Window_LitCool" };

    Wall   { Mesh = "/Game/Tokyo/SM_Wall";   Material = Panel; }
    Window { Mesh = "/Game/Tokyo/SM_Window"; Materials = (Panel, Light); }
    Sign   { Mesh = "/Game/Tokyo/SM_Sign";   Materials = ("", "/Game/Tokyo/MI_Sign_Red"); }
}
```

A palette is a weighted set of materials' paths, a weight defaulting to 1. Each building draws once from each palette
its pieces name, from a stream of its own -- `palette/<name>` under the lot's seed -- so every piece of one building
naming `Panel` is the same panel, the buildings of a street differ, and what else the grammar draws never moves it. A
grammar's `mesh(Kit.Wall, Material = ...)` puts a material's path or one of the kit's palettes over the first material
slot. A mesh given by hand keeps its own materials.

A bake groups pieces by mesh and materials: an instanced mesh per mesh and the materials it is drawn with. The Expand
Building node writes each piece's materials as `DC/Material0`, `DC/Material1` and on, for a static mesh spawner's
material overrides by attribute. A material that is not there is an error with something to look it up in
(`DCK8003`); without, it is drawn with the mesh's own.

### A pack's material on a Nanite mesh

The library's meshes are Nanite (The library's meshes below). A material a kit puts on one must be made to be used with
Nanite, or the game says it lacks it -- `missing usage flag Nanite! Default Material will be used in game` in its log, not
in the editor's, which sets the usage in memory -- and draws the whole instanced mesh without Nanite: a mirrored piece then
inside out. A pack's materials are seldom made so, and the pack is not the city's to change. Make the city its own:

```text
UnrealEditor-Cmd <project> -run=DreamCityNaniteMaterials -Materials=/Game/Pack/MI_Panel_White,/Game/Pack/M_Glass [-Out=/Game/DreamCity/Nanite] [-DryRun]
```

makes, for each, `<name>_Nanite` in `Out`, an instance of it the same but for its usage, Nanite as well as its parent's --
its own shaders, the pack left as it is (`UDreamCityNaniteMaterialsCommandlet`). The kit names the instance where it named
the material; the cities drawn with the kit are baked again to take it, as for any change of a kit's materials. Only the
slots on the library's meshes need it: a pack's own meshes that are not Nanite take the pack's materials as they are.

## Colours

A palette changes what a building is made of; a **colour** tints its pieces one by one, so a row of the same shutters
or awnings is not one shade. The kit names its colours, as sRGB the way a colour picker writes them:

```text
kit "@game/kits/Tokyo"
{
    color Rust  = "#B7552A";
    color Slate = "#5A6470";
    color Moss  = "#6B7452";
    ...
}
```

A grammar tints with them (`Grammar.md`, Terminals): `mesh(Kit.Shutter, Tint = palette(Rust, Slate, Moss))`. Each
piece draws its colour from a stream of its own identity, so the colours never move a piece or change what else is
drawn. The colour reaches the material as the instance's custom data 0 to 2, linear -- a Per Instance Custom Data 3
Vector node with index 0 and a white default reads it -- on every path that draws pieces: the preview, the cell bake,
a city grown at run time, and the PCG graph's spawner. A piece the bake makes of triangles -- bent along a curve, or cut
where its tiling ends -- is a surface, with no custom data: its tint goes into its corners' colour instead, white given them
first where its mesh has none (`DreamCityBakeSource::Tint`). The plugin's own surfaces (`M_Surface`, `M_RoofTiles`) multiply
their colour by both, the custom data and the vertex colour's RGB, which the kit's own meshes and a grammar's polygons leave
white; a pack's materials show a tint only where they read it. A colour that is not `"#RRGGBB"` is an error (`DCK2006`), and
one declared twice too (`DCK2002`).

### Grime

How worn a piece is (`Grammar.md`, Terminals: `mesh(..., Grime = ...)`, by default as its place is kept) reaches the material
as the instance's custom data 3, from 0, clean, to 1, and how high the piece's origin stands over the ground it stands on, cm,
as 4 -- Per Instance Custom Data nodes with those indices and a default of 0 read them. A group of pieces carries eight floats
of custom data an instance once one of them is a window (Lit windows, below), five once one has grime, its tint white where
it has none; three once one is tinted; else none, as before (`DreamCity::ApplyCustomData`). The plugin's surfaces (`M_Surface`, `M_RoofTiles`) grey a grimy piece's colour by
`GrimeWash` of it and darken it towards `DirtColour`, a dull grey-brown, before it is lit -- so that it shows in the sun and in
the shade alike -- and roughen it: all of it at its foot, up to a fifth of `GrimeHeight` (1.7 m) over its ground, then fading
smoothly out by it --
higher here and lower there over the world -- with dust on what faces up, sills and ledges, in blots over the world; an instance's `Grimy` says how much
of it a surface takes (glass half, a lamp's lens, a light's shaft and a sign's lit letters none). A piece with no grime is
drawn as it always was, to the pixel. A piece the bake makes of triangles -- bent, or cut where its tiling ends -- and a
grammar's polygons carry none: a surface has no custom data, and its corners' colour is the tint's and the night's.

### Lit windows

A building's window is a piece whose kit slot or rule says `window` among its `Tags` (`Window { ...; Tags = "window"; }`,
`mesh(Kit.Glass, Tags = "window")`): what a material lights it by at night reaches it as the instance's custom data 5 to 7
(`FDreamCityGrammarInstance::Light`, `DreamCity::Windows`, `DreamCityGrammarVM.h`), and its rise, 4, whatever its grime:

| Custom data | What |
| --- | --- |
| 4 | how high its origin stands over its building's foot, cm: its floor, to a material that knows how high a storey is |
| 5 | what the part of its building it is in is for: 1 a home -- a home's, or a shop's floors over its front -- 2 a shop's front, 3 an office, 4 anything else or nothing |
| 6 | a random of its building's, 0 to 1: `H(seed, building, "night/building")` -- the same for every window of it, and of every piece of a building a way passes through |
| 7 | a random of its own, 0 to 1: `H(seed, instance, "night/window")` -- a home's its household's, of its building's random (6), its floor and which 8 m of the city's plan it stands in, in 32-bit integers a shader can work out as well (`DreamCity::Windows::HouseholdOf`, `HouseholdRandom`, the formula in `DreamCityGrammarVM.h`; as material code, `DreamCity::Night::HouseholdCode`); a shop's front's its shop's hours once the city keeps them, 1 and up (`DreamCity::Life::HoursCode`; `Life.md`, Windows and signs) |

A window is a shop's front where its building has shops -- its lot is for `Shop`, or says `lot.shops` -- and it stands lower
than 4.5 m over the building's foot (`DreamCity::Windows::ShopFront`); else it is as its lot is for, `Home`, `Shop` -- its
floors over its front homes -- and `Office`. They come from identities alone, so a window is lit alike every time its building
is grown, by the bake, at run time and in the PCG graphs (`DC/Light`, `Runtime.md`); a piece that is no window carries none,
and a group of pieces none of which is a window, nothing more than before
(`DreamCity.Night.Windows.AWindowCarriesWhatItsBuildingIsForAndRandomsOfItsOwn`,
`DreamCity.Night.Windows.TheBakeKeepsEachWindowsLightAndRiseForItsMaterial`). A material of a pack's own -- a room seen
through the glass -- reads them as these indices with a Per Instance Custom Data node, default 0. The library's kits say
`window` of their glass and their shop fronts. A shop's room seen through its front clears the glass of a mesh, its material
slots of glass (`Runtime.md`, The shops' rooms): a window of no mesh, a box of its size, it leaves as it is drawn, and is said
(`DCK2312`, a warning) -- a pane wants a mesh, the library's `SM_WallPanel` stretched to it as much as any.

The library's masters light a window at night as the hour (`Runtime.md`, By night) and what it is for say
(`DreamCity::Night::WindowShare`, `WindowLit`, `DreamCityNight.h`): of the windows of a use, the share its table gives for the
hour -- an hour apart, straight between -- are lit, those whose own random is under it, each a little brighter or dimmer than
the next, times `Night`:

| | Lit |
| --- | --- |
| A home | from dusk: three in ten at five, most at eight and nine (72 % and 70 %), fewer through the night (7 % at four), a third again at seven in the morning -- household by household, as the routine each keeps has it at home (`Life.md`, Windows and signs) |
| A shop's front | while its shop is open, by its hours, every window of it, and a tenth of the shut ones' still; a city baked before its shops kept hours, ten to ten (97 %), few after |
| An office | through the working day (90 %), few after; and whole floors stay lit into the evening -- a fifth to a quarter of them from six to nine, fewer into the small hours -- every window of a floor, by its building's random and the floor, 3.2 m a storey (`StoreyHeight`) |
| Anything else | as a home, fewer |

A home's are lit warm, a shop's nearly white, an office's cool, each building leaning its own way (`WindowColour`). A piece
that is no window is lit as before, as its material's `NightShare` says
(`DreamCity.Night.WindowsAreLitAsTheHourAndWhatTheyAreForSay`).

**A pack's own window.** A material of a pack's own for a window -- a room seen through its glass, an interior drawn by
parallax -- lights it as the library's masters do with the material function `/DreamCity/Materials/MF_DreamCityWindow`.
It takes no inputs: it reads what it needs itself, as the masters do.

| It reads | |
| --- | --- |
| Per Instance Custom Data 4 | the window's rise over its building's foot, cm, its floor to an office's floors lit whole |
| Per Instance Custom Data 5 to 7 | its light: what its part of the building is for, its building's random and its own (above) |
| `MPC_DreamCity` `Hour`, `Night` | the hour it is lit at, and how dark it is (`Runtime.md`, By night) |
| `MPC_DreamCity` `WindowGlow`, `ShopGlow` | how brightly the city has its windows lit, and its shops' fronts |

| It gives | |
| --- | --- |
| `Lit` | how bright the window is lit, 0 by day, where it is not lit at the hour and where it is no window: `Night` times its own light -- 0.75 to 1.25, each window its own -- times the city's factor for a window or a shop's front |
| `Colour` | the colour it is lit in, linear: warm in a home, nearly white in a shop, cool in an office, as its building leans; white for no window |

Its glow is `Colour` times `Lit` times as bright as the pack likes; what it draws by day is its own. The least of it, a window
lit as the masters light theirs:

```text
MF_DreamCityWindow
  Lit    --+
           Multiply -- Multiply (Brightness, a scalar parameter: 2.5, as the library's glass) -- Emissive Color
  Colour --+
```

and a room seen by parallax takes the same glow onto its own picture of the room: Emissive Color = the room's colour times
`Colour` times `Lit` times Brightness, Base Color the room as it is by day. The window's pieces must be a kit slot's or a
rule's tagged `window` (above), so they carry their light; a piece that carries none -- one placed by hand, a mesh of the
level's -- is never lit. The function and the masters are made from the same code (`WindowLitCode`, `WindowColourCode`,
`GlowCode`), so they light a window alike (`DreamCity.Night.TheMastersLightWindowsAsTheLibraryWorksThemOut`).

## How a piece collides

A city of a few thousand buildings lays close on a million pieces, and a body of their own each is more than the physics
takes in as the city streams: a cell coming in stalls the game while every piece of it is added. So the pieces of a lot that
stand still -- its walls, windows, balconies, shop fronts -- give their meshes' simple shapes to one body of the lot's, what
the street profiles place that stands still -- trees, posts, railings, drains -- to its stretch of road's, and only what must
stand alone keeps a body of its own (`Runtime.md`, A lot's collision). A slot says which its pieces are:

```text
Wall    { Mesh = "/Game/Kit/SM_Wall";    Collision = Merged; }
Front   { Mesh = "/Game/Kit/SM_Front";   Collision = Apart; }
Statue  { Mesh = "/Game/Kit/SM_Statue";  Collision = Own; }
AirCon  { Mesh = "/Game/Kit/SM_AirCon";  Collision = None; }
```

- `Own`: a body of its own, as every piece once had. For what must collide just as its mesh does, in triangles.
- `Merged`: its mesh's simple shapes -- boxes, spheres, capsules, a convex shape as its box -- moved into its lot's body, or
  its stretch of road's, where they may be made one with its neighbours' -- a wall's panels one box.
- `Apart`: merged as `Merged` is, but its shapes are never made one with another piece's, nor left out within one, nor leave
  another's out: for what is hidden or changed alone -- a shop's front a room opens to the street -- whose collision then goes
  with it, in its lot's body still.
- `None`: nothing collides with it -- what nobody stands on or bumps into, an air conditioner high on a wall, a vent.

A slot that says nothing (`EDreamCityCollision::Unsaid`, `FDreamCityKitSlot::Collision`) collides as where it stands says
(`DreamCity::Collision::ModeOf`), the first of these that holds:

1. a decal: `None`;
2. a piece that moves -- one that reacts, is carried or is a door (How a piece is used, below): `Own`, whatever its slot says;
3. what its slot says;
4. a piece drawn by day or by night alone (`Grammar.md`, Terminals: Shown): `Own`;
5. any other: `Merged` -- a lot's piece into its lot's bodies, what the street profiles place into its stretch of road's (the
   sub-edge it keeps as its lot). A street's piece that is to be knocked flying says how in a `react` block, and so keeps its own.

A piece to be merged that cannot be keeps a body of its own, said once for its mesh as the city is baked: a mesh that collides
as its triangles do, with no simple shapes (`DCK8006`), and one whose convex shape fills too little of its box to stand as one
(`DCK8007`) -- a wall with a door open through it, say, whose box would shut the door. A mesh with no simple shapes that does
not collide as its triangles do either gives nothing to merge, and collides with nothing.

`Collision` is a slot's alone, not a season's (`DCK2008`), and one of the four words, anything else being a wrong kind of
value (`DCK2006`). A pack collides as its pieces do, each as its own slot says, so a pack's `Collision` is left unread
(`DCK2350`); a piece that moves said to be `Merged` or `Apart` keeps a body of its own (`DCK2351`); and a decal said to collide
collides with nothing still (`DCK2352`). The three are warnings. The library's shop fronts -- the tower's ground-floor bay, the
medieval shop, the Kyoto shoji -- are `Apart`.

## How a piece is used

A slot says how the pieces of it are used -- sat on, leant on, lain on, used, knocked over, carried, opened -- in four blocks
of its own, so that wherever a grammar lays the piece the city knows it, and a street of benches has somewhere to sit
(`FDreamCityKitSlot::Interaction`, `FDreamCityKitInteraction`):

```text
Bench { Mesh = "/DreamCity/Kits/Street/SM_Bench"; Size = (70cm, 180cm, 80cm); Pivot = (35cm, 90cm, 0); Up = Y;
        point Seat { At = (38cm, 90cm, 46cm); Facing = X; Every = 60cm; Along = Y; }
        point Lie  { At = (38cm, 90cm, 46cm); Facing = Y; Length = 170cm; Enter = X; Blocks = Seat; }
        react { Knock = Tip; Mass = 45kg; Speed = 25km/h; } }
Bin   { ...;
        point Use { At = (-20cm, 25cm, 0); Facing = X; Touch = (25cm, 25cm, 90cm); Tags = "bin"; Anim = Drop; }
        react { Knock = Fly; Kick = Tip; Mass = 12kg; Speed = 1.5m/s; }
        carry { Hands = 2; } }
Door  { ...; door { Hinge = Start; Swing = Both; } }
```

Places and ways are in the slot's axes -- X along its face, Y up it, Z out of it, from its box's minimum corner, as `Pivot` is;
a direction is `X`, `-X`, `Y`, `-Y`, `Z` or `-Z`, as `Forward` and `Up` are written, or three numbers. They go wherever the
piece goes, stretched, mirrored, turned and bent onto a road with it, by the transform it is drawn with. A piece that says none
of it is only seen. None of it changes where a piece stands or how it is drawn: a city's lots are placed as they were, their
cache kept (`DreamCityBake.cpp`, `KitFingerprint`), and a season cannot say it (`DCK2008`). A pack says none of its own: its
pieces are used as their own slots say (`DCK2308`).

**point Kind { ... }** is where someone uses the piece, and what for: `Seat`, `Lean`, `Lie`, `Use`, `Stand`, or a game's own
word -- a kind is compared without case, so a kit's `Seat` and a grammar's `point("seat")` are one (`DreamCity::Interaction`).
A slot has as many as it is used at.

| | |
| --- | --- |
| `At` | its point of reference: where someone sitting sits, on the seat; the small of a back leaning, where it touches; the middle of someone lying; the feet of someone using it or standing by it. Given always (`DCK2005`); more than a metre outside the slot's box is said (`DCK2301`, a warning) |
| `Facing` | the way someone there faces; for someone lying, the way their head is (`X`) |
| `Enter` | the sides it is come to from and left by, a direction or several, `Enter = (-Y, X, -X)`: by default a seat's and a lean's front, the way someone there faces; a lie's two sides; a use's, a stand's and a game's kind's back, someone there facing what they use (`DreamCity::Interaction::EnterOf`) |
| `Width`, `Length` | how much room it takes across -- a seat 55 cm, a lean and a stand 60, a use 70 -- and how long someone lying lies, 180 cm (`WidthOf`, `LieLength`) |
| `Touch` | where a hand touches it in using it, for a game's hands to reach for |
| `Tags` | words the city's people and a game choose it by: `cafe`, `shade`, `view`, `sheltered`; what a grammar tags the pieces it places with, `mesh(Street.Bench, Tags = "view")`, every point of them has too (`Grammar.md`) |
| `Users` | `All`, `Players` or `People`: who may use it |
| `Blocks` | the kinds of the piece's other points someone here takes too: a bench lain on takes its seats. A kind no other point of it is is `DCK2302` |
| `Event` | a gameplay tag's name that using it tells a game, besides the city's own |
| `Anim` | a word a game chooses an animation by: `Press`, `Insert`, `Drop`, `Pull` |
| `Every`, `Along` | laid again every `Every` along `Along`, one of the slot's axes (`X` where it says none), as many as fit along the piece as it stands -- one stretched longer has more -- half a step in from each end; its own place along that axis left to the row. Closer than it is wide is said (`DCK2303`, a warning); `Along` without `Every`, `DCK2005` |

**react { ... }** is what the piece does when something hits it (`Knock`, a vehicle or anything fast) or kicks or pushes it
(`Kick`, someone on foot): `Fixed`, `Tip`, `Fly`, `Slide`, `Bend` -- drawn with its `Bent` mesh once bent (`DCK2304` without one)
-- or `Break`: drawn with its `Broken` mesh where it stood, what is left of it, and its `Pieces` flung from there --
static meshes, `Pieces = ("/Game/Kit/SM_Rail_A", "/Game/Kit/SM_Rail_B")`, six at most (`DCK2310`), or one path that is a
mesh; one that is a geometry collection's, `Pieces = "/Game/Kit/GC_Shelter"`, is for what breaks a geometry collection to
break it so, none of DreamCity's own. Neither `Broken` nor `Pieces` is `DCK2305`; a `Broken` not there, or no mesh,
`DCK2309`; a `Bent` or a piece not there `DCK8004`, where assets can be read. A door reacts `Fixed` or `Break`, broken
open (`DCK2311` otherwise). `Mass` is how heavy it is, `Speed` how fast what comes at it must be to move it, and
`Restore` when it is put back as it was: `Never`, `Round` -- a load, or the city's round begun again -- or `Unseen(10min)`, once
nobody has seen it so long; by default a piece knocked over, bent or broken is put back once unseen ten minutes, and one moved
or carried off stays as it is until the next round. As the game runs a piece so said is set going by the world's
interaction as it is hit or kicked, and drawn where it comes to rest (`Interaction.md`, Knocked over); its slot's pieces are
drawn apart from the rest, movable and no part of the navigation. One bent onto a curve (`Fit = Deform`) does not move
(`DCG5082`).

**carry { ... }** is a piece that may be picked up: in `Hands = 1` or `2`, held at `Grip` (its middle where none is given),
`Mass`, and whether it may be thrown, `Throw` (`true`). As the game runs it is taken up into a hand, put down where it is
set, thrown, or put away into a game's keeping and placed again, and kept so until a new round (`Interaction.md`,
Carrying); what stands on it and reacts falls as it is taken away -- pieces stacked to be carried should react. The
library's life kit's carton and cone are carried. **door { ... }** is a door: one that swings on its `Hinge`, `Start` or
`End` of the slot's X, opening `Out` of its face, `In` or either way, `Both`, as far as `Angle` (95deg); one that slides,
`Kind = Slide`, or a curtain gone through that does not move, `Kind = Pass` -- neither of which has a hinge to say (`DCK2307`);
taking `Time` to open or close (0.8s) and closing of itself after `Close` (6s; 0 for never). Its two ways through are points of
its own, a use either side of it, tagged `door` -- the first in front of its face, outside -- found as any other point is.
Opened (`Interaction.md`, Doors) it swings away from whoever opens it where it swings `Both`, its hinge up through the slot's
start or end at the middle of its depth; a sliding door slides towards its start, as wide as it is. What a door opens into is what its lot's door point says (`City.md`, Ways out). A door is not
carried (`DCK2306`). Each block is said once (`DCK2002`), each of its values once (`DCK2007`).

Times are written in `s` or `min`, masses in `kg`, speeds in `m/s` or `km/h` (`Speed = 25km/h`); a speed's slash is its unit's,
so `4m/lot.width` still divides.

The bake keeps every piece of such a slot where it is drawn (`Runtime.md`, What the asset keeps), and what a grammar marks for
someone to use with it (`Grammar.md`, Points). A point component put in a level by hand, `UDreamCitySpotComponent`, has a
slot's points as its own where its `Kit` and `Slot` name one (`Interaction.md`, Hand-placed). Who holds which of the points
as the game runs -- the players, the city's people, a game's characters -- is the world's interaction's (`Interaction.md`).

## The kit editor

**Window > Tools > Dream City Kits** (`DreamCityEditor`), or `DreamCity.Kits` in the console, opens a tab over the
`.dck` files under the package roots (`Project.md`): the files and their kits on the left; in the middle the chosen
kit's slots as a table -- Name, Mesh, Size, Pivot, Forward, Up, Flip, Scalable, Tileable, Mirrorable, Tags, and Used, how the slot
is used, in a few words, as its point, react, carry and door blocks say (`DreamCity::KitEditor::DescribeUse`) -- then the
file's diagnostics, then the fit preview; on the right a 3D view of the chosen slot or of the fit preview's row. The
text is the only truth: a cell shows its property as the file writes it (a mesh's path without its quotes), an empty
cell a property not written, with what the slot compiles to greyed in it and in the cell's tooltip.

- Committing a cell (Enter, or moving away) edits the file: a name renames the slot (below, Renaming a slot), a value
  sets the property, an emptied cell removes it. A mesh cell takes a package path, an object path or a reference
  copied from the Content Browser; a value in quotes is written as it is.
- Clicking a row's icon chooses the slot, Ctrl or Shift choosing several; clicking into a row's cells chooses it too,
  unless it is among those chosen already. A right click on a chosen row opens what can be done with them: open the
  slot in VS Code, rename it everywhere, set their pivots. The button before a row's bin opens the `.dck` in VS Code
  at the slot's line.
- A static mesh dropped on a row is its Mesh. **Add slot** adds `Slot { }` after the last slot, to be named in its
  row; **Add slots from selected meshes** adds a slot per static mesh selected in the Content Browser, named and
  written as an import writes it; the bin at the end of a row removes the slot.
- **Save selection as pack** writes the static mesh actors selected in the level as a pack of the kit (Packs above,
  `DreamCity::Dck::SetPack`): each by the kit's slot whose mesh it draws, turned back out of the slot's axes, else by its
  mesh's path, about the last one selected -- the editor's pivot -- at the height of their lowest foot. Actors placed from
  a pack save into that pack again, written over where it stands and keeping its tags; others are asked for a name.
  **Place pack** places one of the kit's packs at the editor's pivot, its pieces as static mesh actors -- each where the
  bake draws it, in a folder of the pack's, tagged with the kit and the pack -- to be arranged by hand and saved again. A
  piece of a slot that turns nothing keeps its rotation as it was typed in, and every number is written so that it reads
  back the same, so the actors a pack is placed as stand where the ones it was saved from stood
  (`DreamCity.Editor.Pack.ActorsSavedAsAPackComeBackWhereTheyStood`).
- An edit is written at once, in the encoding the file was read in (UTF-8 with or without a byte-order mark,
  UTF-16), and the file is then read back and compiled again; the tab keeps nothing the file does not say. A
  read-only file is not written. A file that changed on disk since it was read is read again and the edit refused,
  to be made on what is there.
- While the tab is open the roots are watched: a file changed by a text editor or a pull shows as it is now, and a
  file added or removed appears or goes. The tab's own writes read back as what it holds, and change nothing.
- **Undo** and **Redo** over the table (Ctrl+Z, and Ctrl+Y or Ctrl+Shift+Z, in the tab; a cell being typed in undoes its
  own typing first) put back what an edit wrote and write it again, an edit at a time: a cell committed, a slot added or
  removed, the pivots set, a rename -- the kit and every grammar it changed, as one. The tab keeps the last 100 edits
  since it opened (`FDreamCityKitFiles::Undo`). An edit is undone only while every file it wrote is still as it left
  it: one changed since by a text editor or a pull is not written over, and nothing is undone; a new edit forgets what
  was undone.
- A file that does not lex or parse is listed with its diagnostics and is not edited until its text is fixed.
  Double-clicking a diagnostic, or **Open file**, opens the file in VS Code at its line (`DreamCitySourceLinks.h`;
  without VS Code, in whatever opens the file's type).

### The 3D view

The view is a building's front face standing along the world's X: the scope's X runs along +X, its Y up and its Z out
of the face, towards -Y -- the frame the grammar gives a lot's front face, so a mesh with the default axes stands as it
was modelled. Seen from in front, as the camera starts, X runs to the left: `split(X)` starts at the right. The axes
are drawn from the scope's origin and named; orbit, pan and zoom as in any asset viewer, and F frames what is shown.

- **Slot** shows the slot last chosen, at its own size with its box from the scope's origin, as `mesh(Kit.<Slot>,
  Fit = None)` stands it: its mesh turned into the scope's axes by Forward and Up and moved by its pivot, as a bake
  places it (`DreamCity::PlacePiece`), made of the slot's materials (a palette's first); its box, solid; the mesh's own
  bounds where they end up, dashed; and the pivot, a cross through the mesh's origin. Where the slot is used, each of its points --
  laid out as a city made of it lays them (`DreamCity::Interaction::TemplateOf`, `SpotsOf`), a piece whose points all face
  along its X and Y standing on level ground as the street kit's do -- is drawn as its room, flat, an arrow the way someone
  there faces and a dashed line out of each side it is come to from; the caption says how it is used. A slot without a mesh, or whose
  mesh is not there, shows its box alone. An edit to the slot, in the tab or in a text editor, redraws it; the camera
  stays where it is until another slot is chosen.
- **Fit row** shows the fit preview's row with the kit's meshes, each piece in its cell of a face as tall as the fit
  preview's **Face height** (0: the tallest piece's), filling it as its **Mesh fit** says -- Stretch, the default of
  `mesh(...)`, None or Center. Editing the fit string, the width or another of its inputs turns the view to the row and
  redraws it. A row is shown up to its first 512 pieces.

The view places nothing itself: a piece's box is where `DreamCity::Grammar::PlaceInBox` -- the placing the interpreter
does for every `mesh(...)` -- puts it, and its mesh where `DreamCity::PlacePiece` puts it from there, so a piece stands
in the view as it stands in a city. The lines are muted, so the meshes stay what the eye goes to.

### Setting pivots

**Pivot**, over the table, or the right-click menu sets the Pivot of every chosen slot in one edit of the file, each
from the box it compiles to (`DreamCity::Dck::SetPivots`):

| | Pivot | for a mesh modelled with its origin |
| --- | --- | --- |
| From the bounds | `auto` | anywhere: the box is the mesh's bounds |
| Minimum corner | `(0, 0, 0)` | at the corner of its box |
| Bottom centre | `(x/2, 0, z/2)` | at the middle of its foot, as posts and doors are |
| Centre | `(x/2, y/2, z/2)` | at the middle of its box |

A slot that has a Pivot has its value replaced; one that does not gets it added, as Setting and Adding write them
(below). Lengths are written to a ten-thousandth of a centimetre, `0` bare. `auto` of a slot without a mesh, or the
middle of a box with no size, refuses the whole edit. The tab keeps no undo of its own; a batch is one change of the
text, which version control shows, and takes back, as one.

### Renaming a slot

A slot is named in its kit -- the slot, the kit's categories -- and in every grammar and profile built from the kit, at
each `Kit.<Slot>` (`mesh(Kit.Window)`, `Kit.Window.Size.y`). Renaming it, in its Name cell or with **Rename
everywhere...**, renames it in all of them (`DreamCity::Dck::RenameSlotEverywhere`, `DreamCitySlotRename.h`):

- The `.dcg` files under the package roots are read, and in each grammar and profile whose header's `Kit` names the kit
  every `Kit.<Slot>` is found by the grammar parser, compared without case as the compiler compares slots, and the
  slot's name replaced where the parser says it stands. Comments, strings and grammars of other kits are left alone;
  every other character of every file is kept, line endings and encodings with them.
- When a grammar names the slot, a window shows what will change before anything does: the new name, each file with how
  many names change in it, and each place with its line, which opens in VS Code at that line. **Rename** writes it.
  When only the kit names the slot, an edit of its Name cell renames it at once.
- Refused, changing nothing: a name that is not one, or that a slot or category of the kit has, as the kit's own rename
  refuses it; a name a grammar of the kit already uses as `Kit.<Name>`, which would then mean the renamed slot; and a
  grammar file that names the kit and does not parse, whose references cannot be found. Before writing, every file is
  checked to be as it was read and writable; then the `.dck` is written, then the grammars.

### How an edit changes the text

`DreamCityDckPatch.h` (`DreamCityCompiler`) holds the edits the tab makes -- `SetProperty`, `RemoveProperty`,
`AddSlot`, `RemoveSlot`, `RenameSlot` -- and `Outline`, the kits, slots and property texts as written. Each edit takes
a file's text and gives the whole new text, or a reason and the text unchanged. It finds what it changes through the
parser's source spans (a statement, its value, its braces) and rewrites that span alone: comments, `///` doc
comments, blank lines, line endings and order are kept byte for byte.

- **Setting** a property replaces its value's text and nothing else. A value must read as exactly one value, so it
  cannot spill into the statements around it: `1m; Pivot = auto` and `1m // tall` are refused.
- **Adding** a property puts it in the order Mesh, Size, Pivot, Forward, Up: before the first property that comes
  after it, otherwise after the slot's last statement. A slot on one line stays on one line. A slot over several lines
  gets a line of its own, indented as its neighbours: above the comment lines that lead into the property it goes
  before, after the trailing comment of the one it follows.
- **Removing** a statement that stands alone on its lines takes those lines, the `///` doc comment above it and a `//`
  comment after it; a `//` comment above it stays. A statement sharing its line goes with the blanks after it.
- **Adding a slot** writes it after the kit's last slot, as that slot is written: on one line, its brace in the column
  of the others when the kit aligns them; or over several lines, its brace where the last slot has it. A doc comment
  goes above it as `///` lines. In a kit with no slots it goes before the categories.
- **Renaming** a slot renames it and the kit's category entries that name it, keeping its brace in its column; the
  grammars that name it are renamed by `RenameSlotEverywhere` (above), which calls it. **Removing** a slot leaves the
  categories that name it, which then report `DCK2003` until they are edited.
- **Setting pivots** (`SetPivots`) sets each slot's Pivot in turn on the text the last one left, and gives the whole as
  one change; a slot that cannot be set refuses all of them.
- New lines end as the file's first line does; indentation steps as its first indented line does.
- An edit is refused when the file has lexing or parsing errors, when the kit or the slot is not there, when a name
  is not one (`import` and `category` are keywords), when a slot or category of the name is already there, and when
  a property to remove is not written. Names are compared as the compiler compares them, without case.

### The fit preview

Under the diagnostics, a fit string over the chosen kit's slots and categories -- `[Post][Lattice]+[Post]` -- is fitted
into a width with a fit mode, the symbols listed as Scalable taking up what is left and choices drawn from a seed.
`DreamCity::Dck::FitKit` sizes each symbol as `Size = auto` does in a split along the face -- a slot by its size along
X, a category by its first slot's -- and calls `DreamCity::Fit::Solve`, the grammar's own fitter, so the row shown is
the row a split makes. It is drawn to scale, each piece listed with its size, where it starts and its scale, and the
preview says whether the row fills, leaves a gap or is too short. `DreamCity::Dck::PlaceKitRow` then places each piece
in its cell of a face **Face height** tall as `mesh(Kit.<Symbol>, Fit = ...)` would, a category drawing one of its
slots per piece, for the 3D view; a test holds it to what the interpreter places on a face of the same width, piece for
piece.

### Importing a kit

```powershell
UnrealEditor-Cmd <project> -run=DreamCityImportKit -Folder=/Game/Fence/Meshes -Kit=@game/kits/Fence [-Recursive] [-Force] [-Rules=<file.ini>] [-Preset=CitySample]
```

writes the file the kit's package names (here `<project>/DCity/kits/Fence.dck`) with a slot per static mesh in the
folder, and under it with `-Recursive`:

```text
// Imported from /Game/Fence/Meshes: a slot per static mesh, its name guessed from the mesh's, its size and
// pivot read from the mesh's bounds.
kit "@game/kits/Fence"
{
    /// guessed
    Post    { Mesh = "/Game/Fence/Meshes/SM_Post"; Size = auto; Pivot = auto; }
    /// guessed
    Lattice { Mesh = "/Game/Fence/Meshes/SM_Lattice_01"; Size = auto; Pivot = auto; }
}
```

A slot's name is guessed from its mesh's (`DreamCity::Dck::GuessSlotName`): the `SM_` prefix and trailing LOD and
number parts go (`SM_Window_02_LOD1` and `SM_Window01` are `Window`; `SM_Floor_2x2` stays `Floor2x2`), the rest is
PascalCase, a name that would start with a digit starts with `Slot`, and names that meet are told apart in order
(`Window`, `Window2`). Every slot says above it that its name is a guess. The kit is compiled with the meshes' bounds
before it is written; a file already there is replaced only with `-Force`.

**Import rules** guess more of a slot from its mesh's name without its `SM_` prefix -- `-Rules=<file>`, else the project's
`DCity/kits/_import-rules.ini`, else the plugin's own `Library/kits/_import-rules.ini` (`DreamCity::Dck::ParseImportRules`).
Each is a regular expression matched ignoring case: under `[Categories]`, `Windows = Win(dow)?` puts a slot whose mesh's name
matches in the category `Windows` -- the first that matches, in order -- written under the slots as `category Windows =
{ ... };` unless a slot has that name; under `[Tileable]`, a match makes the slot `Tileable`; under `[Tags]`, `inside =
(^|_)In($|_)` tags it; and under `[Pairs]`, `Sides = L, R` makes two meshes whose names differ only in their last part, one
`L` and the other `R`, mirror images, both `Mirrorable` and each tagged `pair:<the other slot>`. Under `[Points]`, `Seat =
Bench|Seat` makes a slot whose mesh's name matches -- by the first such rule -- used at a point of the kind the rule is named
for, where its mesh measures it (`DreamCity::Dck::GuessPoint`, `FDreamCityKitImportShape`): a seat on what faces up at the middle
of the mesh, the highest of its triangles facing up under the line through its middle -- else just over half its height --
facing out of its face, laid every 60 cm along it where it is 110 cm long or more; a lean along its top, every 70 cm where it
is 140 cm long or more; a lie along it; a use or a stand 40 cm out in front of it, facing it. The library's rules make benches,
seats, chairs, stools and sofas seats, rails leant on and machines and letter boxes used. A guessed point is a guess as a
name is: which way the piece faces the import cannot tell. Each guess is said above its
slot (`/// guessed: name; Windows by Win(dow)?; Tileable by Tile`). The modulus four in five of the pieces 50 cm wide or more
are a whole number of wide, within 2% each, is said at the top for a grammar's header (`// header: Modulus = 100cm.`,
`DreamCity::Dck::GuessModulus`); a kit's own arguments mean nothing
(`DreamCity.Grammar.Dck.ImportRulesGuessCategoriesTilesTagsAndPairs`); and the points
guessed are read and compile (`DreamCity.Interact.Import.TheRulesGuessWhereAnImportedPieceIsUsed`).

**City Sample's building meshes**, `SM_BLDG_<City>_L<Level>_<Variant>_<Part>_<Index>_N<LOD>` under its `Content/Building`,
come in with `-Preset=CitySample` as a kit per city and variant, the package `-Kit` gives as a prefix: `-Kit=@game/kits/CitySample`
writes `CitySample_NY_A`, `CitySample_SF_B` and so on. A slot per mesh of the finest detail, `N1` -- the others are left out --
named `L<Level>_<Part>_<Index>`, tagged `city:<City>` and `level:<Level>`, in a category per part (`Walls`, `CornerExs`); a
`CornerEx` or `CornerIn` is `Mirrorable`. Each kit says City Sample's content is for Unreal Engine projects only
(`DreamCity::Dck::WriteCitySampleKits`, `DreamCity.Grammar.Dck.CitySampleMeshesComeInAsAKitPerCityAndVariant`).

### Importing City Sample's shape grammars

City Sample grows its buildings and dresses its streets with UE's PCG shape grammars. A shape grammar definition (an
`SGD_` asset) stacks slots up a building's walls, one per level, or lays them side by side across a road, and names for
each the rules (`RULE_` assets) that split it along the face or the road: a fit string, in the spelling DreamCity's
fitter reads, and the modules its symbols stand for, each a length that places a mesh or is left empty.

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 import-sgd -Sgd /CitySamplePCG/PCG/DataAssets/Buildings/CHA/SGD_CHA_A -Kit @game/kits/CHA_A -Grammar @game/grammars/CHA_A
```

runs `-run=DreamCityImportSgd` and writes the files the two packages name, here `<project>/DCity/kits/CHA_A.dck`
and `<project>/DCity/grammars/CHA_A.dcg`, the grammar named as its file. A definition whose main grammar is
`L00, L01*, L20` -- a foundation, a wall level that repeats and a parapet -- is written as:

```text
grammar Example(Kit = "@game/kits/Example", MinFrontage = 500cm)
{
    Lot  -> extrude(150.5cm + max(0, round((lot.height - 150.5cm) / 300cm)) * 300cm) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Roof -> poly()

    Wall -> split(Y) "[L00][L01]*[L20]"

    L00(Size = 0.5cm) -> split(X) "[L00_FC][L00_FS]+[L00_LC]"
    L01(Size = 300cm) -> split(X) "[L01_FC][L01_WS1][L01_W1]+[L01_LC]"
    L20(Size = 150cm) -> split(X) "[L20_P]+"

    L01_W1 (Size = auto)           -> mesh(Kit.L01_Wall_01)
    L01_WS1(Size = auto, Scalable) -> mesh(Kit.L01_Wall_01)
    L01_FC (Size = 0.1cm)          -> nil
    ...
}
```

- **The levels.** The definition's main grammar stacks them up each wall (`split(Y)`), and each level is split along
  the face as its rule's string says, its symbols prefixed with the level's so one symbol on two levels stays two.
  A level's height is its slot's size, `Scalable` as the slot says. A rule that does not override the profile
  grammar takes the definition's rule grammar; a slot with two rules grows both over itself (`L01 -> L01_R1
  L01_R2`); a definition that does not use its grammar stacks every slot once. The building is as tall as the levels
  that always stand and as many of those that repeat as come nearest the lot's height, so the levels fill its walls.
  `Minimum Size` is the header's `MinFrontage`, the description the grammar's `///`.
- **The fit strings** are kept as written, symbols prefixed, when the fitter reads them as UE's parser does;
  otherwise they are written again (`DreamCity::Sgd::TranslateFitString`): a bare symbol at the top or one repeated
  as a group (`L06*` is `[L06]*`), every weight of a choice given, and what UE's parser drops -- an empty group, a
  repetition of 0, a word after an item with no comma before it -- left out and said.
- **The modules.** One with a mesh is a mesh terminal, `Size = auto`, `Scalable` as it says and `Mirror = true` on a
  mirrored slot; one without is a gap of its size, `nil`.
- **The kit** has a slot per mesh the levels' modules place, modules alike in mesh, length, height and pivot sharing
  one, each saying above it which modules use it. A slot is named after its level and its mesh
  (`DreamCity::Sgd::GuessSlotName`: a mesh `SM_BLDG_<city>_L01_A_Wall_01_N1` on L01 is `L01_Wall_01`, the prefix,
  city, level, variant and LOD gone) and told apart by its module's symbol, then by number. `Size` is the module's
  length along the face and the level's height, `Pivot` where the module puts the mesh's origin -- on the face, at
  the level's foot, as far along as the module's pivot offset says -- and `Forward` the module's forward axis (City
  Sample's run along Y). These come from the modules, so a kit is written for meshes the project does not have; only
  a module that measures its mesh (`GuessSize`, `GuessPivotOffset`) needs it there.

Both files are compiled before either is written, the kit with the meshes and the grammar against the kit; a mesh
that is not in the project is reported, and a city built with the kit reports it too (`DCK8002`) until it is
brought in. A file already there is replaced only with `-Force`. A horizontal definition -- a road's cross-section,
City Sample's `Roads/` -- is a street profile ([below](#importing-city-samples-streets)).

What a building grammar has no place for is listed at the top of the grammar and printed by the import: a slot's
offset, a corner slot, a slot the main grammar does not stack, a rule's position on its slot, up vector, random
ranges, offset, scale and spline meshes, and a definition that runs its spline reversed (a face's modules run as
`split(X)` runs them, from the right as seen from outside). Two things show in the buildings:

- **Corners.** City Sample begins and ends each row with a gap of 0.1 cm, `FC` and `LC`, and places its corner modules
  apart from the rows, at the footprint's corners: `C_E` at an outside corner, `C_I` at an inside one, halves and
  variants at other angles. The import places the outside corner where a level begins: a level whose rule has a `C_E`
  module with a mesh, or else a `C_CE`, writes its `FC` as that piece, unscaled, starting at the face's start, its
  origin where the module puts it (`FC(Size = 0.1cm) -> mesh(Kit.L01_CornerEx_01, Fit = None, Place = 0)`), mirrored
  when the slot is. A footprint's corner is where one face begins, so each gets the piece once and `LC` stays a gap.
  Where the face begins at an inside corner, a level whose rule has a `C_I` module with a mesh, or else a `C_CI`,
  places that piece instead, as a rule of its own before the outside one (`FC(Size = 0.1cm) when edge.start_turn < 0deg
  -> mesh(Kit.L01_CornerIn_01, ...)`). The halves and variants at other angles are in the kit and nothing places them: a
  corner turning by another angle takes the outside or the inside piece, as it turns.
- **Narrow faces.** A level whose string needs more than its face has places nothing there (`DCG5021`), and some of
  City Sample's strings need faces over 30 m wide. The grammar says, above the levels, which level needs the widest
  face and how wide, and so does the import; give such a grammar lots that wide and deep.

City Sample's content is never part of DreamCity. A project imports from it with City Sample's
`Plugins/Experimental/CitySamplePCG` copied into its `Plugins` and enabled -- the definitions and rules alone need
only PCG and PCG Primitives of its dependencies; the definitions' and rules' folder, `Content/PCG/DataAssets`, is all the
import reads -- and City Sample's `Content/Building` copied into its own for the meshes most rules name, its `Road`,
`Prop` and `Megascans` for the streets'. The definitions' and rules' classes are Blueprints of the engine's PCG Primitives plugin
(`/PCGPrimitives/Grammar/BP/BP_ShapeGrammarDefinition`), read by their fields' names (`DreamCity::Sgd::Read`); a
project that cannot enable the engine's plugin without rebuilding engine modules can carry a plugin of the same name
with its `Content/Grammar` alone. The test `DreamCity.Grammar.Sgd.ReadsAndImportsACitySampleBuilding` reads and
imports SGD_CHA_A where the plugin is, and says it skipped where it is not.

### Importing City Sample's streets

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 import-sgd -Sgd /CitySamplePCG/PCG/DataAssets/Roads/Sidewalk_A/SGD_Sidewalk_A -Kit @game/kits/Sidewalk_A -Grammar @game/grammars/Sidewalk_A
```

writes a horizontal definition as a kit and a street profile ([Grammar.md](Grammar.md), Street profiles), the profile
named as its file (`DreamCity::Sgd::Write`). It dresses each sidewalk where one of the definition's slots holds a curb --
a rule of it named for one, as City Sample's are -- and the carriageway otherwise; `-Part=Sidewalk` or `-Part=Road` says
which instead.

- **A sidewalk's** slots run from the street line to the kerb: as the definition lists them where it runs its spline
  reversed, as City Sample's sidewalks do, the other way round where not. Those past the last slot that holds a curb lie
  on the carriageway -- `SGD_Sidewalk_A`'s parked cars and their marks -- and are left out: DreamCity lays its own
  parking (`City.md`, Road classes) and parks its own cars. The right sidewalk (`RightWalk`) is split across into the
  slots in that order, the left one (`LeftWalk`) in the other, its pieces mirrored; a slot that is `Scalable` takes up
  what the sidewalk's width leaves over, the widest where none is. Heights are over the sidewalk's top -- its highest
  slot's -- so `Sidewalk_A`'s curb stands 4 cm below it. The carriageway is left to the road's own surfaces.
- **A carriageway's** slots are split across the road (`Road`) as the main grammar says -- `Road_City`'s "C,Sep,C", a lane
  either side of its separator -- its heights over its lowest slot's, and the sidewalks are left bare. A definition's
  shortest width is the profile's `MinWidth`.
- **Along the road** each slot is split by each of its rules, module symbols prefixed with the slot's and the side's --
  `Right_Sidewalk_R2_A` -- any character a `.dcg` cannot write a `_` (City Sample's paving modules are `1-5A`). A module
  of a scalable length is a strip: it fills its cell, across its slot and along its length, bent along the road
  (`Fit = Deform`) -- paving, a curb. Any other with a mesh is a piece at its own size (`Fit = None`), standing the
  rule's position of the way across its slot -- `Place = 0.8421` for `Sidewalk_A`'s lamps -- `1 - ` that where its side
  or its slot is mirrored, and its rule's offset over its slot's height (`Offset`); a module without one is a gap.
- **The kit** has a slot per mesh, in a road's section's axes -- X across, Y along, Z up -- its `Up` the module's axis
  along the road and its `Forward` the one across, the mesh standing on Z. `Size` is the piece's own, from its mesh's
  bounds scaled as its rule says, a strip's its slot's width and its module's length, and `Pivot` where the module puts
  the mesh's origin. A slot is named as a building's are (`GuessSlotName`), or after the mesh's folder where that leaves
  a single lower-case word, as a scanned asset's does (`uh4ocfafa_LOD0` in `Fire_Hydrant_02/` is `Fire_Hydrant_02`). A
  piece whose mesh is not in the project stands in at its slot's width and its module's length: import again once the
  meshes are brought in, for the pieces' own sizes and their places across their slots.

What a profile has no place for is listed at its top and printed by the import: a rule's up vector, random ranges and
spline meshes, and a corner slot -- `SGD_Sidewalk_Corners` -- laid along the road as any other, since a road's corners
are a corner profile's (Grammar.md, Corner profiles). The test `DreamCity.Grammar.Sgd.ReadsAndImportsCitySamplesStreets`
reads and imports `SGD_Sidewalk_A` and `SGD_Road_City` where the plugin is.

## The library's meshes

The library's kits, `@dreamcity/kits/Tower`, `@dreamcity/kits/Kyoto_A`, `@dreamcity/kits/Medieval`,
`@dreamcity/kits/Street`, `@dreamcity/kits/Interior` and `@dreamcity/kits/Transit` -- a station hall's fare gates, placeholders until
the art is made --, name meshes in the plugin's own content,
`/DreamCity/Kits/<kit>/SM_<slot>` (`Kyoto` for `Kyoto_A`). They are original and modelled in code (`DreamCityEditor`, `Private/KitMeshes`), and made again, with their
materials, by

```powershell
pwsh -NoProfile -File Tools\dcc.ps1 kitmeshes
```

which runs `-run=DreamCityKitMeshes` headlessly and replaces what is there; what it writes under `Content` is committed.
Its material functions -- the weather's, the season's, a window's, the words' -- are made again with the identities their
inputs and outputs had, as a material calling one finds them by: a pack's own material that calls one, or a copy made of one,
stays connected however often the library's are made again
(`DreamCity.Editor.KitMeshes.AFunctionMadeAgainKeepsWhatCalledItConnected`).

- A piece is written in its slot's axes -- X along the face, Y up, Z out, from the box's minimum corner -- and stored
  turned back into the mesh's own axes through the slot's `Forward` and `Up`, its origin at the slot's pivot. It fills
  exactly the box its slot gives, so the sizes written in the `.dck` and the meshes' bounds agree; the test
  `DreamCity.Library.KitsCompileAgainstTheirMeshes` holds them to it. Facade pieces keep the default axes, the mesh
  standing on Z and facing -Y; the roof deck, the roof tiles and slates, what stands on a roof -- the tower's stair
  and lift housing, air handler and water tank -- and what stands on the ground -- the market cross, a field's grain
  and trees, and the street kit's pieces -- are modelled lying down, with `Up = Y`, so their Z is out of the roof or
  up. The tower's parapet is modelled with its back, since `NY_Tower` lays its roof inside the parapet, below the
  coping, and stands the housing, the air handlers and, on most towers, the tank on it.
- The interior kit furnishes a shop's room (`Grammar.md`, Room grammars): a cafe's counter, a register, shelves, a fridge, a
  bar along the front's glass and its stools, against a wall, with the default axes -- X along the wall, Y up it, Z out of it
  into the room, the piece's back on the wall and its pivot the middle of its foot there -- and shelving stocked both sides,
  tables for two and for four, a chair, a rail of clothes and a display table free on the floor, lying down with `Up = Y`; the
  room's wall panels and front lining, closed boxes a metre square and 2 cm thick stretched to each piece a lining lays, its
  staff door stretched to its hole, its floor's and its ceiling's tiles and a lamp hanging 70 cm from the ceiling; and the
  packs `Set2` and `Set4`, a table with its chairs. Placeholders, low and muted, in the library's materials alone; its counter,
  register, shelves, fridge and shelving say where they are used from (`Use`) and its counter and register where their
  staff stand (`Stand`, tagged `staff`), its chairs and stools where they are sat on (`Seat`).
- The street kit -- a lamp post, a street tree, a bollard, a bench, a kerb stone, a vending machine, a traffic light, a
  street name plate and a stain on the ground -- is modelled as a street
  profile's section has its axes, X across the road, Y along it. Each slot's pivot is where the profile bends the piece
  onto the road: a post's or a trunk's foot, so on a curved road the piece turns about itself. The tree is drawn for the
  city's season (Seasons above): in autumn its crown in `MI_LeavesAutumn`, a dull brownish rust going to ochre, of a kind with the fallen leaves, and in winter
  `SM_TreeBare`, its grate, trunk and bare boughs in the same box; and `SnowPile` is snow shovelled into a heap along a kerb,
  40 cm across, 1.2 m down Y and 25 cm high, in `MI_Snow`. The kerb stone is the
  piece to lay with `Fit = Deform` along a whole road, its mesh bent along the centreline (`Grammar.md`, Terminals): a
  mesh is cut at every joint of the road, so one with few triangles follows a curve as well as one with many. The lamp's arm reaches
  along +X, 1.6 m from its post, and the bench faces +X: on the right sidewalk, whose X runs towards the carriageway,
  they face the road as they are, and on the left one mirrored. Their paint is the palette `Paint`, charcoal or dark
  green, drawn once per road. The vending machine stands with its back on the street line, X = 0, and its front to the
  road; its cabinet, its first material slot, is the ceramic a kit recolours. Driven into, the bench breaks in two across
  its middle (`react`, `Break`): `SM_Bench_Half1` and `SM_Bench_Half2`, each its frame and its slats to the break, flung,
  nothing of it left standing.
- The street kit's traffic lights, `SignalStart` and `SignalEnd`, stand at a corner's start and end as a corner profile
  has its axes (X from the street line to the kerb, Y along it): a post, an arm reaching 4 m along +X over the
  carriageway, and a head of three dark lenses across its end, facing -Y and +Y -- back at the traffic coming in by
  the corner's start, and by its end. The traffic draws the lamp lit over a lens (`Traffic.md`, The lamps), the kit's
  `SM_SignalLamp`, a 24 cm disc facing +X about its middle, in `MI_SignalGreen`, `MI_SignalYellow` or `MI_SignalRed`.
- Its `NamePlate` is a slender post with a plate on its top, 90 cm along Y, 24 cm high and 2 cm thick about the post's
  axis, a dark blue-grey enamel (`MI_SignPlate`): its faces lie 1 cm either side of the axis, their middles 2.64 m up,
  where a profile marks them with `point("name")` for the bake to write the road's title on (`Grammar.md`, Name plates).
  Its `Stain` is a decal (`Decal = true`), a flat square a metre across laid a centimetre up, in the palette `Grime` -- oil,
  nearly black and a little glossy, or a dull brown-grey grime -- drawn by the decal master `/DreamCity/Materials/M_Decal`:
  solid at the middle, fading to nothing at the edge, which a coarser noise over the world makes ragged, so that two stains
  stretched alike are not one shape. Stretched to any size, a piece stays a stain. `Patch`, `Puddle` and `Gutter` are the
  same square in the master's other instances: a patch of fresher asphalt, square and nearly sharp-edged (`MI_Patch`); a
  puddle, dark and mirror-smooth, its edge soft (`MI_Puddle`), which alone of them spreads in the rain, towards the square's
  edge as the weather's `Puddles` says but never to it, its own ragged edge kept (`Environment.md`, The weather it is drawn in); and a gutter's grime, solid along X = 0 and fading out across
  X, to lay along a gutter with `Fit = Deform` (`MI_Gutter`). What lies in the ground: `Manhole`, a cover 68 cm across in its
  frame, 80 cm, 2 cm proud; `Drain`, a gully's grate 45 cm across and 75 cm along, its bars along Y over the dark under it;
  and `Cover`, a cover in a sidewalk 60 cm across and 80 cm along, framed and filled with stone as the paving round it is --
  laid on the sidewalk's pavers' courses (40 by 20 cm, from where the road starts) it reads as part of them. And what is
  dropped, for a grammar to scatter: `Leaf`, 12 cm, two halves of card meeting along a raised midrib, which the kit's colours
  `Rust`, `Ochre`, `Umber` and `Sere` tint the dull browns and ochres of fallen leaves; `Paper`, a sheet folded once, which
  `Chalk` and `Bone` tint grey-white and beige; `Butt`, a cigarette's end 3.2 cm long with its amber filter -- each of
  `MI_Litter`, a matte off-white card. A grammar scatters them at sizes of their own with `Scale` (`Wards.dcg`: a leaf 5 cm to
  12 cm, paper 8 cm to 25 cm, a butt 3 cm to 8 cm).
- Its traffic signs stand as its traffic lights do, `Start` facing back along -Y for traffic coming along +Y by a corner's
  start and `End` along +Y by its end: `StopStart` and `StopEnd`, a red octagon 60 cm across its flats, blank -- the library's
  corner profiles mark its face with `point("word")` and the bake writes the city's `StopWord` on it in the name plates'
  lettering (`Grammar.md`, Name plates); `YieldStart` and `YieldEnd`, a triangle point down 60 cm along
  each side, red round a white middle; each on a post, its face 3 mm behind the front of its box -- a blank one's at it (`MI_SignRed`,
  `MI_SignWhite`).
- Its direction sign, each modelled from its corner at the origin: `DirectionPost`, 20 cm square and 7.3 m high, capped;
  `DirectionArm`, 6 m along X over the carriageway,
  18 cm square; and `DirectionPlate`, 4.4 m along X, 12 cm thick and 2.4 m high, its face along -Y a guide sign's blue
  (`MI_GuideBlue`) framed in white --
  where a corner profile marks its face with `point("directions")` the bake draws which way leads where (`Grammar.md`,
  Direction signs).
- Its bus and tram stops' pieces: `BusSign`, a pole on a foot with a round plate 50 cm across on its top in the name plates'
  enamel, its faces 1 cm either side of the pole's axis along Y and their middles 2.45 m up -- where the library's stop
  profile marks them with `point("title")` and the bake writes the line's title -- and below it a timetable's case, its
  two faces 36 cm wide and 79 cm high in `Timetable` (a deep navy behind glass, every one softly lit at night), 3.5 cm
  either side of the axis and their middles 1.375 m up, where the profile marks them with `point("timetable")` and the
  bake writes the line's stops; and `BusShelter`, four posts under a roof 1.5 m deep and 4 m long, its back on the street
  line, X = 0, glazed in `Pane` along the first two-thirds of its back and part of the way out at its first end, a bench along the
  back facing the road, and two lit advertisements in aluminium frames, `Lightbox` on both faces: along the last third of
  its back, facing the road and the street line, and across its last end, facing out along the street and in. Driven into,
  its glass breaks out of it: `SM_BusShelter_Broken`, the shelter as it was but its glass, stands where it stood, and its
  four panes -- `SM_BusShelter_Glass1` to `3` its back's, `4` its end's -- are flung.
- Its poster column, `AdColumn`, for a shop street: a dark plinth, a square shaft 1.12 m across and a cap, 3 m high, its
  pivot at its foot's middle, and on each of its four faces an aluminium frame 2 cm proud of it, 1.08 m wide and 1.65 m high
  from 60 cm up, where a 4-sheet poster (1.016 m by 1.524 m) shows: a profile marks each face `point("ad")`, 58 cm out from
  the middle and 1.425 m up (City.md, Adverts).
- Its round column of light, `AdCylinder`, for a shop street or a plaza: a dark plinth and cap 1.6 m across, 4 m high, and
  between them a shaft 1.4 m across wrapped all round in a screen from 35 cm to 3.45 m, `LedWrap`, a satin ring at either
  end of it. `MI_LedWrap` is of the screens' master (`M_Screen`), its colours full, 1.2 by day and 5 at night, each picture
  held six seconds.
- Its hologram: `HoloBase`, the projector on the ground, a dark drum 1.2 m across and 31 cm high with its lens on top, and
  `Hologram`, the light over it, to stand on the same spot: a beam widening from the lens to 1.8 m across at 1.5 m up, a
  halo round its top 2.4 m across, and two panes crossed over it, as wide, up to 4 m. It is nothing but light,
  `MI_Hologram`, of its own master, `M_DreamCityHologram`: unlit, both sides, added over what is behind it, its edge seen
  side on brightest, fine lines climbing it and a brighter band sweeping up it, a flicker now and then, 0.8 by day and 3 at
  night; so its mesh is not Nanite, which draws nothing translucent, and nothing collides with it.
- Its news kiosk for a square, `Kiosk`, 2.4 m wide, 1.6 m deep and 2.6 m high, its counter on its front: a dark body to 1 m
  with a lit poster across it, a wooden counter, glass sides, a roof with its sign lit along its edge and a name board on
  it; and `KioskWrecked`, as big, its front stove in, its glass out, its roof fallen askew onto a snapped post and its sign
  on the ground -- for a round's pieces to show one or the other (`Grammar.md`, Terminals: `Rounds`). Driven into, the
  kiosk breaks (`react { Knock = Break; }`): `Kiosk_Broken`, its body stove in and its back left, where it stood, and
  `Kiosk_Piece1` to `Kiosk_Piece6` flung -- its roof, its two glass sides, its counter, its sign and its name board.
- A leaf of a wide sliding gate, `GateLeaf`, 6 m wide, 4 m high and 20 cm thick, modelled as a wall's piece is: a dark
  steel frame, a rail along its middle and bars every 30 cm; slid open towards its start, shut only when told, nothing
  driving through it -- two to a gateway, the right one mirrored, for a gate a story opens (`City.md`, Story pieces).
- The tower's advertisements: `L00_Posters`, a ground floor's module where there is no shop, as wide and high as its shop
  front `L00_Foundation_02` and with its piers, plinth and sign band, a wall where the glass would be and two posters'
  frames on it side by side, 1.12 m wide and 1.65 m high from 80 cm up, each a 4-sheet's, marked `point("ad")` 63 cm
  either side of the middle, 1.625 m up and 27 cm out; and `AdBillboard`, standing on the roof (`Up = Y`), a 48-sheet's
  board 6.4 m wide and 3.2 m high from 3 m up on two steel legs, its face to -Y 1.1 m back from its front, a walkway along
  its foot and two lamps out in front on arms, their `Lens` lit at night, marked `point("ad", Size = (6.1m, 3.05m))` 4.6 m
  up.
- Its guard rail along a kerb, in two pieces so a profile can stop it at a post: `Rail`, a span 1 m along Y -- a sill on the
  ground, a rail along its top 90 cm up and upright bars between, meant to be laid with `Fit = Deform` round a bend -- and
  `RailPost`, a post 10 cm square with a pale cap -- a span driven into breaks, `SM_Rail_Broken`, its sill and the stubs
  of its bars, left, and its top rail flung in three with the bars under each, `SM_Rail_Piece1` to `3`; a litter bin, `Bin`, a drum 50 cm across on a short foot; and `Litter`,
  sheets of paper, a few cans on their sides and a crushed carton scattered over a metre square, none more than 6 cm high.
- What stands in a gore (`Grammar.md`, Gore profiles): `Cushion`, a crash cushion 80 cm wide and 4.5 m long along Y,
  its face to the traffic at Y = 0 -- a dark panel with amber stripes leaning out from its middle -- and its back against
  the nose at Y = 4.5 m, six amber bays between dark diaphragms on two steel skids; and `Delineator`, a white post 80 cm
  high on a dark foot with two amber bands near its top (`MI_Hazard`, a muted amber).
- A short post that keeps vehicles off a corner's sidewalk, `HazardPost`, 16 cm across and 80 cm high: dark, a foot a little
  wider, and amber (`MI_Hazard`) and dark bands in turn over its upper part (`Grammar.md`, Corner profiles, `corner.posts`).
- A column of light for a walk or a square, `LightColumn`: a dark plinth 30 cm square and 50 cm high, a shaft 16 cm square
  up to 3.2 m in `LightStrip` -- a milky white by day, every one lit a cool white at night -- and a dark cap, 3.4 m high.
- The life kit, `@dreamcity/kits/Life`, models nothing of its own: its furniture -- `Lamp`, `Tree`, `Bench`, `Bin`,
  `LightColumn` -- names
  the street kit's meshes, and what people set out and what tales are told with are boxes of their sizes in the library's
  materials -- wood, canvas, green paint, hazard amber -- for a project's kit of its own with these slots to give meshes, as a
  street profile's section has its axes: a cafe's tables and chairs,
  `CafeSet`, and `CafeSetStacked`, the same stacked against the wall by night; its `Parasol`; a cart, `CartStall`, and
  `CartCovered`, covered by night; `CrateStack`; `PotGroup`; a `LaundryRack` and the washing on it, `LaundryCloth`; and what
  the tales are told with -- cartons, a sofa, a mattress, cones, barriers, flowers, candles, a photograph, sand and a works
  sign -- arranged as the packs `Moving`, `Accident`, `Memorial` and `Works` (Packs above), each tagged `story`.
- Corners are modelled for a face's first end, X = 0 at the building's corner, and the grammar mirrors them at its
  last. The meshes are Nanite: a mirrored instance has a negative scale, and Nanite turns its faces back out per
  instance where an instanced mesh without it draws them inside out. What a body meets of each is boxes, storey by storey:
  for each 2 m of it up from its foot a box round what it has there, two storeys alike across one box -- so a wall is one
  box from its foot to its top, and a signal or a lamp a box round its post below the box round its arm, a tree one round
  its trunk below one round its crown. Below 2 m, where a car is, none is wider than the piece stands. Any static mesh may
  be given the same (`DreamCity::KitMeshes::CollideAsSolids`, `DreamCityKitSolids.h`): the test host's importer gives them
  to a kit modelled elsewhere wherever its file brings no collision of its own (`Tools/TestHost`).
- The decal master, `/DreamCity/Materials/M_Decal`, is a deferred decal as the paint's is: it colours what lies under a flat
  piece and changes its roughness, writes no normal and casts no shadow; its shape across the piece is round, square
  (`Square`) or a strip fading only across X (`Streak`), solid inside and fading over `Softness` to its edge, made ragged
  by `Ragged` of a noise over the world, its colour mottled by `Grain`; `Opacity` is how much of it there is. It is marked
  for instanced meshes, which draw the decals the kits lay as pieces (`Decal = true` above), never Nanite ones.
- One opaque master material, `/DreamCity/Materials/M_Surface`, takes a base colour, roughness, metallic and specular,
  and varies brightness per instance, over the world and as a fine grain, and darkens a piece by its grime (Grime above). It,
  `M_RoofTiles`, the decal master and the paint's draw the weather `MPC_DreamCity` holds -- wet, snow, puddles spreading --
  as much as an instance's `Weathered` says, water's none, taking it from the one function that works it out,
  `MF_DreamCityWeather`, which a pack's own material may call too (`Environment.md`, The weather it is drawn in); and it and
  `M_RoofTiles` the season before the weather, from `MF_DreamCitySeason` -- a plant's colour where an instance's static switch
  `Seasonal` says, the fallen leaves where `Littered` says, off unless it says: the street tree's `Leaves`, `Hedge`, the
  streets' lawns, ground and paving (`Environment.md`, The season it is drawn in). It is marked for instanced and Nanite meshes,
  since a game cannot add a usage to a material it loads. Its instances are `/DreamCity/Kits/Materials/MI_<surface>`
  for the kits -- Wall, Stone, Trim, Glass, Metal, Roof, Wood, Plaster, Shoji, Noren, RoofTile, Shadow (the dark
  behind an opening), Ashlar, ClayTile, Slate, Hedge, Crop, Paint, PaintGreen (a palette's other paint, no piece is
  modelled in it), Leaves, LeavesAutumn (a street tree's crown in autumn), Lens, Litter (a matte card for a kit's colours to tint), Snow (a heap of it by a kerb), and a modern city's Ceramic (nearly white,
  for a kit's colours to tint), PaleGlass, Aluminium, Pane (a pane of glass with nothing lit behind it -- a shelter's
  sides, an escalator's balustrade -- PaleGlass by day, dark at night) and Showcase (a window lit from inside all night, a
  vending machine's -- PaleGlass by day) -- and `/DreamCity/Materials/Streets/MI_<kind>` for each
  kind of street surface, a town wall's and a viaduct's among them, but the paint, whose are instances of a decal master,
  `/DreamCity/Materials/M_Paint` ([Roads.md](Roads.md#paint----dreamcityroadpaint)). Texture
  coordinates are positions projected along a face's main axis, in metres.
- Both masters give light of their own as `Emissive` says -- a traffic light's lamps, a tunnel's -- and at night as
  `/DreamCity/Materials/MPC_DreamCity` says, its `Night` from 0 by day to 1 (`Runtime.md`, By night): `NightColour`
  times `NightGlow` -- times the city's factor of what it lights as, `NightGroup`: 0 a window (the collection's
  `WindowGlow`, or `ShopGlow` for a shop's front), 1 a street lamp (`LampGlow`), 2 a shop's sign (`ShopGlow`) -- in
  `NightShare` of the pieces drawn in it -- tinted by its corners' colour as much as `NightTint` says, 0 unless it says -- each a little brighter or dimmer than the next where not
  all are lit, chosen at random: an instanced piece by its instance, a grammar's polygon by a random of its own the bake
  gives its corners, from its identity, in their colour's alpha -- white otherwise; a building's window as the hour and what it
  is for say instead, in a colour of its own (Lit windows, above). A street lamp's `Lens` lights at night, every one; two windows in five
  of `Glass`, warm, nearly half the offices' `PaleGlass`, a cooler white, and half the rooms behind `Shoji`; a vending
  machine's `Showcase` every one, in the offices' white; a `Pane` never, nor a lift's glass, of its look (`MI_LiftGlass`),
  a shelter lit by its advertisements alone (`DreamCity.Night.GlassWithNothingLitBehindItGivesNoLight`). Five
  materials for signs, `MI_NeonRed`, `MI_NeonAmber`, `MI_NeonTeal`, `MI_NeonPink` and `MI_NeonWhite` under
  `/DreamCity/Kits/Materials`, are a painted acrylic of their colour by day and lit neon of it by night, for a kit to
  name for a sign's letters; `MI_NeonWhite` is what a sign's words are drawn in unless its rule says (`Grammar.md`, Signs).
  A sixth, `MI_NeonBrand`, is a brand's letters: that white neon, a little brighter, painted and lit in the colour its corners
  carry (`NightTint` 1), its brand's (`City.md`, Shops and brands). Two more are words printed, not lit: `MI_SignPrint`, a
  sign's letters or an ad's texts painted in the ink their corners carry -- a brand's colour, a district's `SignInk`, a text's
  ink -- with no light of their own, for a white lightbox's dark letters; and `MI_SignPrintLit`, the same on a lightbox, lit
  with its picture as much as its ink is light. A third, `MI_SignChalk`, is chalk on a board: printed so, dry and dull, in a
  chalk's off-white whatever ink its corners carry -- of the master's `Ink`, how much of their corners' colour its words are
  painted in, 1 for the rest, it has 0. Their words cast no shadow, baked into a cell, on what they are printed half a
  centimetre over (`DreamCity::Words::CastsNoShadow`). The nine are of `/DreamCity/Materials/M_DreamCityWords`,
  the master made by the same code, its letters masked where a city's atlas of words says its word's glyphs are not
  (`MF_DreamCityWords`; `City.md`, The atlas of words) and whole where it has none
  (`DreamCity.Editor.KitMeshes.PrintedWordsAreOfTheWordsMasterAndCastNoShadow`).
- A third master, `/DreamCity/Materials/M_Screen`, is a screen on a wall: dark glossy glass showing a picture of its own that
  changes every `Hold` seconds (8) -- two colours of a muted wheel graded down it, `Saturation` of their full colour, a band
  sweeping across and the fine grid of its pixels, faded in and out -- each piece at a time of its own, from its instance's
  random; lit `Day` by day (2) and `AtNight` at night (6) -- times the city's shops' factor, the collection's `ShopGlow` -- as
  the collection's `Night` says. Positions in the world say where on
  the screen, so a box piece of any size shows it. Kits name its instance, `/DreamCity/Kits/Materials/MI_Screen`.
- A fourth master, `/DreamCity/Materials/M_DreamCityAd`, is an advertisement's picture (City.md, Adverts): of its `Atlas`,
  `Columns` by `Rows` cells `Pad` texels in from their edges in an atlas `Texels` square, the cell its corners carry as their
  second texture coordinates -- the face's place on the picture their first -- turned every `Hold` seconds to the next
  version's cell, cut, rolled down as a scrolling lightbox's or faded (`Mode`) over `Turn`, each face at a time of its own
  (its third coordinates' second); read with the face's own gradients, shortened so no lower mip reaches past the padding;
  drawn towards its grey by `Saturation` and `Tint`ed; its colour `Paper` of its picture over a screen's dark glass, its light
  its picture `Day` by day and `AtNight` times the city's shops' factor at night, switched off from `OffFrom` to `OffTo`.
  Its instances `MI_AdPaper` (a printed poster, no light of its own), `MI_AdBack` (a lightbox's: 0.8 by day, 4 at night, out
  from one to six) and `MI_AdFront` (a billboard's lamps: 1.5 at night, out from one to six), under
  `/DreamCity/Kits/Materials`, are what each atlas's own are made of; an ad's words are `MI_AdWords`, printed in the ink their
  corners carry, and `MI_AdWordsLit`, lit with a lightbox's picture as much as their ink is light. A shelter's lightboxes,
  their `Lightbox` slot, are `MI_Lightbox`: the ads' master showing no picture of its own, its panel alone, a warm white lit
  0.6 by day and 2.5 at night; a city shows its pictures in front of it, where the stop's profile marks the faces
  `point("ad")`.
- A second master, `/DreamCity/Materials/M_RoofTiles`, is the first with a roof's tiles drawn into it from its texture
  coordinates -- along the eaves and up the slope, a metre to a unit: courses that fall from their lower edge to the
  next and are lapped by it, tiles waved or flat with joints between them, every other course staggered, each tile a
  little brighter or darker than the next -- as normals and as shade over the colour. Its instances are the library's
  `Flat` materials, each drawn as its kit's piece is modelled: `MI_KawaraRoof` (Kyoto's tiles), `MI_ClayRoof` and
  `MI_SlateRoof` (the medieval town's), under `/DreamCity/Kits/Materials`.

## Codes

| Code | | Code | |
| --- | --- | --- | --- |
| DCK1001 | unknown character | DCK2005 | missing name or argument |
| DCK1002 | string not closed | DCK2006 | wrong kind of value |
| DCK1003 | comment not closed | DCK2007 | property given twice |
| DCK1004 | malformed number or unknown unit | DCK2010 | dimensions do not match |
| DCK1005 | unknown escape | DCK2040 | not allowed where it stands |
| DCK1010 | expected a token | DCK2090 | import not resolved (warning) |
| DCK1011 | unexpected token | DCK2091 | a kit's argument: left out (warning) |
| DCK2001 | no kit | DCK8001 | `auto` with no bounds to read |
| DCK2002 | slot, pack, category, palette or colour declared twice | DCK8002 | no mesh at the path |
| DCK2003 | unknown name, slot or palette | DCK8003 | no material at the path |
| DCK2004 | unknown property or statement | DCK2008 | a slot's season saying what places the piece, not only how it is drawn |
| DCK2301 | a point more than a metre outside its slot's box (warning) | DCK2305 | a piece that breaks with neither Broken nor Pieces |
| DCK2302 | Blocks naming a kind no other point of the piece is | DCK2306 | a door that is carried |
| DCK2303 | points laid closer than they are wide (warning) | DCK2307 | a door that does not swing saying how it swings |
| DCK2304 | a piece that bends with no Bent mesh | DCK2308 | a pack saying how it is used |
| DCK8004 | no Bent mesh or Pieces at the path | DCK2350 | a pack saying how it collides (warning) |
| DCK2351 | a piece that moves said to be merged (warning) | DCK2352 | a decal said to collide (warning) |
| DCK2309 | a Broken mesh not there, or no mesh | DCK2310 | more than six pieces to break into |
| DCK2311 | a door that reacts otherwise than Fixed or Break | DCK2312 | a window of no mesh, a box, which a shop's room does not clear (warning) |
| DCK8006 | a piece to be merged whose mesh has no simple shapes: its own body (info) | DCK8007 | a piece to be merged whose convex shape fills too little of its box: its own body (info) |
