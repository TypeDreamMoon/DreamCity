# Environment

What a city is to what grows and lies round it -- trees and grass, a PCG ecology, a landscape -- so that the city sits in
its world rather than on it: where it has built, how far a place is from what it built and from its edge, and how high
the ground it draws is. The city does not grow the world round it; it says these things, and the tools that do -- PCG,
a landscape's grass and material, a landscape itself -- read them, needing nothing of DreamCity but its asset.

## What a bake keeps

Every bake keeps the city's environment in its asset, `UDreamCityData::Environment` (`FDreamCityEnvironment`,
`DreamCityEnvironment.h`): a square grid over what the city drew, 200 m beyond it each way, its cells 4 m wide -- wider
where the city is more than 4096 cells across -- a sample at each cell's middle:

| | |
| --- | --- |
| Occupancy | how much of the cell the city has built on, 0 to 1, counted from four samples: its carriageways, sidewalks, crossings and medians, its plazas, its lots -- whether or not their buildings are drawn yet, as a city grown at run time draws them only then -- its walls, the decks and piers of its raised roads, its rail lines, its retaining walls and street pieces. Parks, open ground and water are not built |
| Distance to built | how far the cell's middle is from the nearest cell built on at all, cm: 0 on it |
| Distance to edge | how far it is from the edge of the city's land -- its blocks, which run out to the middles of the roads round them -- cm, negative inside and positive outside |
| Ground | whether the city draws ground there, and how high: the land of its blocks, parks and plazas, the lowest of them, and where it draws no land, the lowest of its streets -- so under a raised road the land under it, over a tunnel the land over it, in an open cutting the road at its bottom |

`SampleEnvironment(Location)` gives it at any point, between the four cells round it; beyond the grid nothing is built,
there is no ground of the city's, and the distances go on growing. `MakeEnvironmentTexture(Range)` makes a texture of
it for a material: red how built a place is, green how far from what is built as a share of `Range` (100 m), blue how far
from the city's edge -- 0.5 on it, less inside and more outside, as a share of twice `Range` -- and alpha whether the city
draws ground; `GetEnvironmentArea` the rectangle it covers, so a material's coordinates are (X, Y) less its corner over
its size. A city baked before there was an environment has none, and `dcc status` says to bake it again.

## What grows round it: City Environment

The PCG node **City Environment** (`UDreamCityEnvironmentSettings`, `DreamCityEnvironmentPCG.h`) takes points -- what a
graph scatters, trees, grass, rocks -- and gives each the city's environment where it stands, as the attributes
`CityOccupancy`, `CityDistance` (from what is built, cm), `CityEdgeDistance` (from the city's edge, cm, negative inside)
and `CityGroundHeight` (cm, 0 where the city draws none); then, as it is asked:

| | |
| --- | --- |
| `bRemoveOnBuilt`, `BuiltShare` | a point where more than this of the place is built goes (on, half) |
| `Clearance` | a point nearer what is built than this goes (0) |
| `ThinOut` | beyond `Clearance`, over this much more, a point's density rises from nothing to its own, so what grows thins out towards the city; 0 for none |
| `bOnCityGround` | a point where the city draws ground stands on it: in its parks, on its verges |

It runs at run time too, on any thread, the environment taken from the asset as it was when the graph started: a city
baked again while the graph runs does not change under it.

## The weather it is drawn in

A city is drawn in whatever weather its world is in, read by the library's materials from the collection they read the night
from, `/DreamCity/Materials/MPC_DreamCity` (`Runtime.md`, By night): three scalars, each 0 to 1 and 0 -- dry and clear --
unless something sets them (`DreamCity::Weather`, `DreamCityWeather.h`).

| | |
| --- | --- |
| `Wetness` | how wet what lies open to the sky is: all of what faces up, half of a wall, none of what faces down -- darker by `WetDarken` (0.6 at the most) and smoother, and glossy under a film of water, in sheets, where it faces up; the streets' paint and the ground's decals as smooth as the wet carriageway |
| `Snow` | how much snow lies on what faces up: the flattest first -- none steeper than about 52 degrees, so a steep roof sheds it -- in drifts some metres across, coming on slowly enough to see all the way (flat ground patchy from about 0.06, white all over from about 0.65), and sooner at the foot of a piece that carries how high it stands (`Kits.md`, Grime); `SnowColour` and rougher; the paint and the decals gone where it lies over the ground |
| `Puddles` | how far each puddle has spread: from its middle, its deepest part, out towards the edge of the piece laid for it (`Kits.md`, the decal `MI_Puddle`), each as far as a draw of its own, so some fill sooner than others; even full it stops at a ragged line short of that edge and never shows the piece's square |

A surface takes as much of it as its material's `Weathered` says: water none. It is all in the materials, before they are lit:
nothing a bake keeps changes with it, and with all three at 0 every step is a lerp by nothing, so the city is drawn as it was, to
the pixel. A puddle spreads only where the dressing laid one -- the library's streets lay them in a gutter where the road lies
level and the ward is let go (`Library/grammars/Wards.dcg`) -- and none is laid unseen for rain to show.

**Driving it from a weather of your own.** DreamCity sets none of it of its own, needs no weather of its own and depends on no
weather plugin: it only reads the collection. A game's weather -- its own system, or another plugin -- sets the collection's
three scalars, by these names, in its world, each 0 to 1 (a value outside that is held to it), as often as it likes: every frame
as rain sets in and dries off, or once. `UDreamCityWeatherLibrary::SetWeather` does just that, in Blueprint too, and so does the
console's `DreamCity.Weather <Wetness> [Snow] [Puddles]`; setting the collection's parameters directly, as any material parameter
collection's are set (`UKismetMaterialLibrary::SetScalarParameterValue`), is the same
(`DreamCity.Weather.AWorldsWeatherIsSetInTheCollectionFromCodeAndTheConsole`). Each parameter keeps its identity in the
collection however often the library's materials are made again, and is read by that.

**The weather on materials of your own: `MF_DreamCityWeather`.** The weather is worked out in one place, the material function
`/DreamCity/Materials/MF_DreamCityWeather`, which reads the collection's three by their identities
(`DreamCity.Weather.TheWeathersFunctionReadsItByItsIdentitiesForAnyMaterial`). The library's masters -- `M_Surface`,
`M_RoofTiles`, the decals' and the paint's -- take it from there and read none of it themselves, the surfaces keeping their
own `WetDarken`, `SnowColour` and the rest as parameters for their instances to change
(`DreamCity.Weather.TheLibrarysMastersTakeTheWeatherFromItsFunctionAlone`); a material of a pack's own, a landscape's or a
ground's of another pack, is wet, snowy and flooded the same by putting it between what it has and the material's outputs.
Every input has what it is when nothing is given, so a colour is all it needs.

| It takes | When not given | |
| --- | --- | --- |
| `BaseColor` | grey | the colour before the weather |
| `Roughness` | 0.5 | the roughness before the weather |
| `Normal` | (0, 0, 1) | the normal in tangent space, a normal map's: flattened under a film of water and under snow |
| `SurfaceNormal` | the vertex normal | which way the surface faces, in the world: what faces up takes all of it, a wall half the wet, what faces down none, and snow lies only where it is flat enough |
| `Weathered` | 1 | how much of the weather the surface takes, 0 to 1: give it 0 indoors, under a roof, for water |
| `PuddleMask` | 0 | how low the point lies, 0 to 1, for water to stand in: where it is above 1 - `Puddles` water stands, wet through and as smooth as a film, filling in over a tenth of the way -- 1, the first to fill; 0, never. Unless given it is 0 everywhere and water stands only in the city's puddle decals; a weather of your own may give it, a texture of the hollows of a ground or a noise over the world |
| `Rise`, `Rel` | none | how high a piece's origin stands over its ground and the point from that origin, cm, for snow to lie sooner at its foot: the library's masters give a kit piece's (its custom data 4); leave them be |
| `WetDarken`, `WetRoughness`, `FilmRoughness` | 0.6, 0.6, 0.06 | how dark and how rough it is wet through, of its colour and roughness, and how rough a film of water is |
| `SnowColour`, `SnowRoughness`, `SnowFoot` | (0.86, 0.88, 0.92), 0.7, 0.35 | the snow, and how much sooner it lies at a piece's foot |

| It gives | |
| --- | --- |
| `BaseColor`, `Roughness`, `Normal` | the three under the weather, for the material's outputs |
| `Wet`, `Snow`, `Film` | how wet the point is, how much snow lies on it and how much of a film of water, or standing water, each 0 to 1, for a material that does its own with them -- the decals and the paint take these, as they lie on flat ground |
| `Puddles` | how far the city's puddles have spread, 0 to 1, for a puddle's decal |

With all three of the collection's at 0 -- and `PuddleMask` 0 -- what it is given it gives back, to the bit. The least of it:

```text
Texture (colour) -- MF_DreamCityWeather.BaseColor   MF_DreamCityWeather.BaseColor -- Base Color
Texture (rough)  -- MF_DreamCityWeather.Roughness   MF_DreamCityWeather.Roughness -- Roughness
Texture (normal) -- MF_DreamCityWeather.Normal      MF_DreamCityWeather.Normal    -- Normal
```

### Any mesh in the weather

A pack's meshes -- a model of your own, made in Blender, bought, made by a script -- are hooked up to the season and the
weather in one go: in the content browser, right-click a folder, or static or skeletal meshes, and choose **Dream City > Hook
Up Season and Weather**; or run `-run=DreamCityWeathered -PropsFolder=/Game/<folder>` (or `-Props=<mesh>,<mesh>`) on the
project (`DreamCity::Weathering`, `UDreamCityWeatheredCommandlet`). Each slot's material is copied into
`/Game/DreamCity/Weathered` (`-Out`), the original left as it is -- each root material's copy with the weather's function, and
before it the season's for leaves, between what it had for colour, roughness and its normal map and its outputs; each
instance's copy the child of its parent's copy, its parameters as they were -- and the mesh's slots given the copies:

- **Leaves** -- a slot whose name ends with `Leaves`, whatever its case (a kit's `<Kit>_Leaves`), one named in `-LeafSlots`,
  or one whose root is shaded as two-sided foliage -- follow the season as the library's street tree does (`MI_Leaves`, or
  `-Look`): their colour turning, fewer of them through autumn and none in winter; then the weather.
- **Every other slot** is an upright piece: as wet as it faces the sky, a wall half, the underside none; snow on what faces up;
  no fallen leaves. The root's copy has a parameter `Weathered`, 1 unless set: give its instance 0 for a slot no rain reaches,
  a car's inside, the underside of an awning.

Only the project's own meshes are touched, under `/Game`, never the engine's or a plugin's; a slot whose material takes the
weather already -- the library's masters, or a copy made before -- is left as it is, so hooking a mesh up again changes
nothing. `-Copies` leaves the meshes as they are and says each one's slots for a kit's `Materials = (...)`, for a pack bought
whole; `-DryRun` says how each slot would be hooked up and writes nothing. The commandlet still makes a pack's grounds
(`-Ground`, `-Carriageway`), a kit's meshes (`-Meshes`), plants (`-Foliage`) and an autumn crown (`-Leaves`, `-Autumn`) take
the season and the weather as before (`DreamCity.Editor.Weathered.*`). A material drawn by material attributes is not copied.

## The season it is drawn in

A city's plants follow the season its world is in, and fallen leaves gather on its ground, read by the library's materials from
the same collection as the weather, `/DreamCity/Materials/MPC_DreamCity`: two scalars, the middle of summer and none unless
something sets them (`DreamCity::Weather::Season`, `Litter`, `DreamCityWeather.h`). It is all in the materials, before they
are lit and before the weather, which lies over it: nothing a bake keeps changes with it, and a city dressed for a season when
it is baked (`City.md`, Seasons) is dressed so whatever its world's season.

| | |
| --- | --- |
| `Season` | the season, 0 to 4 and round again: 0 the middle of spring, 1 of summer, 2 of autumn, 3 of winter -- as Ultra Dynamic Weather counts them -- each held over the middle half of its season, a quarter either side of its whole number, and turning into the next over the rest; 1 unless set |
| `Litter` | how many fallen leaves lie on the ground, 0 to 1: on what faces up, the flattest first, in patches some metres across, sooner at the foot of a wall, a kerb or what stands on the ground; 0 unless set |
| `Wind` | a vector: the way the wind blows and how fast, m/s, in the world's X and Y, and how gusty, 0 to 1, in Z; what the fallen leaves' particles fall in; none unless set |

A plant takes the season as its material says: in the middle of each season its colour times a tint of that season's, and as
many of its leaves as it keeps then, each turning into the next; a masked plant's leaves -- a pack's tree, its leaves cut out
of cards -- fall clump by clump as fewer are kept, bare in winter, while the library's crowns, opaque, change colour alone. Each
piece of a kind turns at a season of its own -- the world's, the kind's own shift earlier or later, its piece's random times a
spread, its clump's noise times another -- so a street's trees turn one by one and a crown in patches; with the two spreads
together under half a season every tree is the same in the middle of a season. With the season at the middle of summer and no
litter -- the collection as it is unless set -- every step is a lerp by nothing: the city is drawn as it was, to the pixel
(`DreamCity.Season.TheCollectionHoldsTheSeasonSummerAndNoLitterUnlessSet`).

**Driving it.** DreamCity sets none of it of its own. A game sets the collection's two scalars, by these names, in its world;
`UDreamCityWeatherLibrary::SetSeason(World, Season, bLitter)` sets the season, made 0 to 4, and with `bLitter` -- unless said
-- the leaves as the season leaves them (`LitterOfSeason`: none until autumn starts at 1.6, all by its end at 2.6, 0.4 by the
middle of winter at 3, none by spring at 3.6); `SetLitter` sets the leaves alone, for a game that sweeps them; and the console's
`DreamCity.Season <Season> [Litter]` does the same (`DreamCity.Season.AWorldsSeasonIsSetInTheCollectionFromCodeAndTheConsole`).
`UDreamCityWeatherLibrary::SetWind(World, Velocity, Gust)` sets the wind, and `DreamCity.Wind <X> <Y> [Gust]` the same
(`DreamCity.Season.TheWindIsHeldInTheCollectionAndSetFromCodeAndTheConsole`): a weather plugin -- DreamDynamicWorld, Ultra Dynamic
Weather -- copies its wind into it, as it copies its season. What reads the wind in the city -- its falling leaves -- reads it
at one place, `DreamCity::Wind::At(World, Position)`, cm/s: the collection's, the same everywhere, unless a source that knows it
by place is set for the world with `DreamCity::Wind::SetSource` -- a bridge to another plugin's wind field, gusts round
buildings and all -- which answers where it can (`DreamCity.Season.EveryLeafReadsItsWindAtOnePlace`).
A world has one season: the collection is the world's, every city in it alike. **Set it in steps, not every frame**: the leaves
a masked plant keeps change its shadows, and a season that moves every frame has every tree's virtual shadow maps drawn again
every frame -- a hundredth of a season at a time, or once a day, leaves them cached between. With Ultra Dynamic Weather, whose
season counts the same, copy its season into `Season` -- and its material state into `Wetness` and `Snow`, as the weather
says -- when it changes; DreamCity depends on no weather plugin.

**The season on materials of your own: `MF_DreamCitySeason`.** The season is worked out in one place,
`/DreamCity/Materials/MF_DreamCitySeason`, which reads the collection's two by their identities
(`DreamCity.Season.TheSeasonsFunctionReadsItByItsIdentitiesForAnyMaterial`). Put it before the weather's function, between what
a material has and `MF_DreamCityWeather`, so the weather lies over the season: rain darkens the fallen leaves, snow covers them.
The library's surfaces (`M_Surface`, `M_RoofTiles`) take it so, a plant's colour as an instance's static switch `Seasonal` says
and the fallen leaves as `Littered` says, both off unless it says, their tints, leaves and spreads as parameters of the same
names (`DreamCity.Season.TheLibrarysMastersTakeTheSeasonBeforeTheWeather`): the street tree's crown, `MI_Leaves`, follows it,
a hedge, `MI_Hedge`, keeps its leaves, a lawn, `MI_Park` and less `MI_Ground`, goes to straw, and fallen leaves gather on the
ground, the sidewalk's pavers and a plaza's flags -- on the carriageway, `MI_Carriageway`, only along its kerbs, within 60 cm of
one, its traffic sweeping the rest away, and none on a junction's face, coloured paving or not. `MI_LeavesAutumn`, a crown dressed for autumn when the city is baked for it, follows none, being autumn
already.

| It takes | When not given | |
| --- | --- | --- |
| `BaseColor`, `OpacityMask`, `Roughness`, `Normal` | grey, 1, 0.5, (0, 0, 1) | what the material has before the season: a masked plant's opacity, its leaves' shapes |
| `AmbientOcclusion` | 1 | a ground's ambient occlusion, its seams': where fallen leaves lie, their roughness, their normal -- flat -- and no occlusion take the place of the ground's, so no seam shows through them |
| `SurfaceNormal` | the vertex normal | which way the surface faces, in the world: fallen leaves lie on what faces up |
| `Rise`, `Rel` | none | how high a piece's origin stands over its ground and the point from that origin, cm, for leaves to gather sooner at its foot: the library's masters give a kit piece's (its custom data 4) |
| `Foliage` | true | a static bool: whether it is a plant, its colour and leaves following the season |
| `Ground` | false | a static bool: whether fallen leaves gather on it |
| `Seasoned` | 1 | how much of the season the plant takes, 0 to 1 |
| `SpringTint`, `SummerTint`, `AutumnTint`, `WinterTint` | white | its colour times each in the middle of its season, linear |
| `SpringLeaves`, `SummerLeaves`, `AutumnLeaves`, `WinterLeaves` | 1 | how many of its leaves it keeps in the middle of each, 0 to 1 |
| `SeasonShift` | 0 | how much earlier (below 0) or later the kind turns, in seasons |
| `SeasonSpread`, `ClumpSpread`, `ClumpSize` | 0, 0, 40 | how far apart its pieces turn, each by a random of its own, and its clumps of `ClumpSize` cm, in seasons: the two together under half a season |
| `LitterAmount`, `LitterMask`, `LitterFoot` | 1, 1, 0.35 | how many of the fallen leaves gather on it, where -- more under trees, none indoors -- and how much sooner at a piece's foot |
| `LitterTint`, `LitterRoughness` | white, 0.85 | the fallen leaves: leaves 6 to 24 cm long, pointed, turned every way, lying over each other, each of the street kit's browns, `Rust`, `Ochre`, `Umber` and `Sere`, or a fallen crown's ember or gold, times the tint; in patches a metre or two across, thicker and thinner, darker and lighter, near and far alike, so far off they lie as the leaves there would, with no line between |
| `Gutter` | 0 | a road's: the fallen leaves only within this many centimetres of a kerb, the nearer the sooner, where the mesh's second texture coordinates say how far one is (below); a third of `LitterAmount` anywhere where they say nothing of kerbs; 0 for anywhere |

**How far a kerb is.** A baked carriageway's second texture coordinates say how far each of its points is from the kerbs
either side, in centimetres, as `(-1 - the distance from its left edge, -1 - the distance from its right)` (`DreamCity::KerbUV`,
`DreamCityWeather.h`): across a road 0 from its own edge and the road's width from the other, so exact anywhere between them,
and a junction's face far from both (`DreamCity.Streets.Kerb.ACarriagewaySaysHowFarItsKerbsAre`). Both are below 0, so a
mesh's own second coordinates -- a pack's, a lightmap's -- which are 0 or above, say nothing of kerbs, and a material with a
`Gutter` gathers a third of its leaves anywhere on it; so does a city baked before its carriageways said so, until it is baked
again. A pack's road material copied to take the season (`DreamCityWeathered -Carriageway`, [Any mesh in the weather](#any-mesh-in-the-weather)) reads them the same.
What second texture coordinates mean is each surface's own, as its material reads them: a baked cell's mesh has them for every
section once one has them, 0 where a section has none, and an ad's or a sign's face has the cell of its picture or its word in
an atlas there (`Kits.md`); only a material with a `Gutter` reads them as kerbs. A cell that had none before gains a set for
every one of its vertices.

| It gives | |
| --- | --- |
| `BaseColor`, `Roughness`, `Normal` | the three in the season, for the weather's function or the material's outputs |
| `OpacityMask` | a masked plant's opacity, its fallen leaves gone, for the material's output |
| `Leaves`, `Litter` | how many of its leaves a plant keeps at the point and how much of it fallen leaves cover, each 0 to 1, for a material that does its own with them |
| `AmbientOcclusion` | the ambient occlusion in the season, none where fallen leaves lie, for the material's output: what it is given wherever none lie |

The library's kinds of plant, as they follow the season from its own mid greens (`DreamCity::Season::Looks`, `DreamCityWeather.h`, one table for its materials and for what draws the season at run time), a start
for a pack's leaves of another green: `Deciduous`, a street tree's -- fresher in spring (1.40, 1.44, 1.07), rust going to ochre
in autumn (3.33, 1.0, 1.13), a dead brown as it falls (2.13, 1.0, 1.69), 0.85 of its leaves in the middle of autumn and none
in winter, its trees 0.3 of a season apart and its clumps of 60 cm 0.15; `Gold`, the same going a dull gold in autumn (4.48,
2.17, 1.43) and 0.1 of a season before the rest; `Evergreen`, a hedge's, every leaf kept, a little darker and greyer in winter
(0.90, 0.88, 0.92); and `Grass`, a lawn's, straw in autumn (2.0, 1.10, 1.10) and winter (1.80, 1.0, 1.50), in patches of 4 m.

A pack's own leaves -- a masked material -- take it so; a ground of a pack's own takes it with `Ground` true and `Foliage`
false, before the weather's function as above:

```text
Texture (colour)  -- MF_DreamCitySeason.BaseColor     MF_DreamCitySeason.BaseColor   -- MF_DreamCityWeather.BaseColor
Texture (opacity) -- MF_DreamCitySeason.OpacityMask   MF_DreamCitySeason.OpacityMask -- Opacity Mask
                     MF_DreamCitySeason.AutumnTint ... (the kind's tints and leaves, as parameters of its instances)
```

`/DreamCity/Materials/MF_DreamCityNature` is the two in one node for a material that would take both from one: every input of
each, once, the season's colour, roughness and normal going on to the weather; out come the weather's three, the season's
opacity, how much of each -- leaves, litter, wet, snow, a film of water -- lies at the point, and the season's ambient
occlusion. And
`/DreamCity/Materials/MF_DreamCitySeasonWeights` gives the four seasons' weights, together 1, and the season itself, for a
material's own use, as Ultra Dynamic Weather's Sample Seasons.

## Fallen leaves near

The fallen leaves lying still the ground's materials draw, near and far. Near the camera the leaves that move are leaves of their
own: those falling from the trees, and those something stirs up from the ground. Where they gather, and how high the ground is
there, the bake maps for them (`DreamCityGroundLeaves.h`): a map a cell of
its 128 m grid where any gather, a metre a pixel -- each pixel how many of the leaves gather there, 0 to 2, of the topmost of the
streets' surfaces that face up over it, sampled 16 times, and the height of the lowest of them, so a gutter's below a kerb is
the gutter's. A sidewalk, a lawn, a median gathers all of them, a plaza fewer; a road's carriageway and its paint only within a
metre of a kerb, its traffic sweeping the rest away; a crossing, a track, water none; and half again as many lie within a metre
of a lot's edge, at a wall's foot or a yard's. No building, roof, wall or deck is mapped, so none lie on a roof, and under a
raised road only the road's top is (`DreamCity.Streets.Leaves.TheGroundsLeavesAreMappedWhereTheyGather`).

Each map is three bytes a pixel, 48 KB a cell, kept with the city's asset apart from the rest of it
(`UDreamCityData::GroundLeaves`): the city loads without them, and each is read when it is asked for -- a city's leaves read
the few cells round the camera, whatever the city's size. A city baked before them has none, and says so until it is baked
again (`LackingSince`).

The leaves themselves the city's actor draws, as it does its night, with its `UDreamCityLeavesComponent` (`DreamCityLeaves.h`).
It reads the season, the fallen leaves and the weather from the collection, and the wind from `DreamCity::Wind::At` -- the
collection's `Wind` unless another plugin gives the world's wind there (`SetSource`) -- and sets them on what it draws; whatever
sets the season or the weather sets it on the collection alone.

- **Falling.** The trees nearest the camera whose leaves are falling -- none in summer, none of an evergreen, so a summer's
  city draws none -- as many as `MaxTrees` (by the effects' quality 4, 8, 12 or 24, 32 at most) within `Reach` (40 m), those
  before the camera or no more than 10 m behind it first: each has a system of its own, its leaves falling from its crown all
  through its autumn at the tree's own season -- half of `LeafRate` (3 a second) times as many leaves as it still has and how
  much of autumn it is, and half times how fast it thins then, so most as it thins fastest; none in summer or once bare, none
  of an evergreen -- half again for every 5 m/s of wind, 6 to 24 cm each as the ground's material draws its leaves, and in
  its crown's colour then (`FDreamCitySeasonLook::LeafColour` times its tint). Its systems are reused as the
  camera moves, a system moved on letting the leaves it had in the air fall. A tree's season is its kind's and a random of
  its own from its point's identity, not the crown's random its material reads, so its leaves can fall up to half its kind's
  `Spread` of a season before or after its crown thins; the library's crowns hide it.
- **Where a leaf lies.** A falling leaf, from a tree, stirred or whirled, lies on the ground under it where it comes down: as
  it comes down within 30 cm of the ground it knew of -- its tree's root's, where it was stirred -- it looks down a ray of
  the world's collision (Niagara's collision query, synchronous on the CPU, the visibility channel, simple shapes) under
  where it goes, from 30 cm over itself but no higher than 30 cm over that ground -- a kerb's top, not a car's bonnet or a
  bench -- to a metre under it, and the ground is what the ray meets first -- a kerb's top, a sidewalk's, a road's -- or as
  it was if it meets nothing; again each time it drifts 25 cm from where it last looked, or as far as it goes in a tenth of
  a second, faster, and once more as it is about to come down anywhere else, so a leaf blown off a sidewalk lies on the
  road and one blown onto it on the sidewalk. A leaf going up, or lying, looks no more: a vehicle's leaves look two or three
  times each, a gust's skimming the ground seven or so, a dozen at most. In the editor's world, its cells colliding with
  nothing, each lies on the ground it knew of.
- **Stirred.** Every tenth of a second it asks what stirs the leaves within `StirRadius` of the camera (15, 15, 20 or 30 m by
  the effects' quality). A gust sends a front across the camera's ground as the wind's gust rises over 0.45 where it
  blows at 3 m/s or more: a line across the wind going with it at its speed, from 3 m upwind of the ground the camera sees
  -- 5 to 25 m before it, within its field of view and 10 degrees more -- through to that ground's far side, so one looking
  downwind sees it start beside them; it stops as the gust falls under 0.45, and the next rise sends another. Every 2.5 m
  it goes (3 at high effects' quality, 4 lower) it stirs a row of places 2.5 m apart (as many), each moved up to a third
  of that either way, those in the camera's ground and none outside it, each rising up to 0.3 s after the front reaches
  it, its leaves from a strip 1.5 m along the front and half a metre with the wind, the rows' together a sheet; a place
  is not stirred again within 2 s and 3 m, but by its own front. Now and then a whirlwind, where the wind blows 5 m/s or
  more, half a one a minute on the whole and one at a time: at an open place of the camera's ground where leaves gather --
  of eight tries the first where, a metre up, at least six of eight rays 6 m long round it meet nothing: a square, a
  crossing, outside a building's corner -- with leaves of its own, none of the places' budget (120, 80 or 40 by the
  effects' quality, none at the lowest; as the fallen leaves lie and none under snow), taken up from the ground round its
  axis one after another over its first 2.5 s, from up to 80 cm off it, drawn in as they turn; turning them round that axis
  at 4 m/s, a funnel tight at first -- 15 cm off it at the ground, 37 at the top -- and drawn out as it goes to 60 cm at
  the ground and 1.5 m at the top; lifting each to a height of its own, the column growing from half its height to all of
  it, 2 to 4 m; the whole drifting with the wind at a quarter of its speed, 1 to 2 m/s, stopping 1.5 m short of what stands
  in its way a metre up; for 3.5 to 5 s, a second at least after it has gathered the last, then flinging them out to
  fall; two at a system of its own at most;
  in a game's world alone, the editor's cells colliding with nothing and every place seeming open there. A vehicle going
  by at 15 km/h or more stirs behind it in its gutter -- out to either side over the road, half a metre to four and a half, up
  to where the ground steps up onto a kerb, the band where most leaves gather, its outermost; of the two sides where more
  gather, the nearer where as many do; none where no leaves gather along the road -- each vehicle once in half a second; a
  person walking within 10 m, at their feet, once a second. Each stirs up its kind's leaves -- a gust's 30, a vehicle's 20,
  a person's 3, times how hard it stirs -- as many as gather there, as the fallen leaves lie and none under snow,
  `StirLeavesAtOnce` a place at most (none, 12, 20 or 30), at a system of its own: rising from its kind's patch -- a
  vehicle's 80 cm along the way they are flung and a quarter metre across, so a gutter's leaves rise from the gutter; a
  person's at their feet; a gust front's across the wind -- flung the way what
  stirred them went -- a vehicle's after it and a little out to its gutter's side -- and lifted, whirling in the wind,
  falling again, lying 6 to 12 seconds, each leaf its own, on the ground where it lands, then shrinking and sinking into the ground
  in a second, the ground's own leaves drawn there all along; 6 to 24 cm, each drawn as the ground draws its fallen
  leaves, with the same code -- a flat leaf on a quad, its shape, one of its browns as often as the ground picks each,
  tinted as the ground's patches are where it is -- so one come down lies as the ground's own. A falling leaf is drawn so
  too, in its crown's colour.
  At most `StirPlaces` places have leaves in the air at once (none, 4, 8 or 16) -- a place counted for three seconds after
  it is stirred, a whirlwind none of them -- those the camera sees first,
  then the rest, each the nearest first; four times as many systems hold leaves, lying or in the air; a system whose leaves
  are all gone is used again, and none is stirred while all of them hold leaves.
  Where they gather it reads in the ground's maps: of the four cells round the cells' corner nearest the camera and the
  ring round them, read ahead, 16 maps at most held, 768 KB, let go as the camera moves away. They take the city's actor as
  unturned and unscaled.

What stirs the leaves besides the wind comes from the world's stir sources (`DreamCity::Leaves::AddStirSource`): a city's
traffic adds its vehicles' and its crowd its people's as they are registered. Another plugin's add theirs the same way -- a
blast, its own whirlwinds as `EDreamCityStirKind::Whirl` -- and its wind reaches the gusts through `DreamCity::Wind::At`. A
plugin that moves gusts' fronts over the city itself says where one is through `DreamCity::Leaves::SetFrontSource` -- a point
on its line, the way it goes, how fast and whether it goes now (`FDreamCityGustFront`) -- and while it does the leaves sweep
its fronts, row by row from where it first said one was, and send none of their own. The rules' numbers are on the console
(`DreamCity.Leaves.Stir.GustThreshold`, `.GustMinSpeed`, `.FrontStep`, `.FrontSpacing`, `.FrontNear`, `.FrontFar`,
`.FrontOutside`, `.FrontDelay`, `.Whirl` -- 0 for no whirlwinds -- `.WhirlMinSpeed`, `.WhirlPerMinute`, `.WhirlLeaves`,
`.WhirlFor`, `.WhirlHeight`, `.PlaceCooldown`, `.PlaceDistance`, `.VehicleMinSpeed`, `.VehicleCooldown`, `.PersonCooldown`,
`.GustLeaves`, `.VehicleLeaves`, `.PersonLeaves`; -1 as they are), and `DreamCity.Leaves.Report` says how many places were
stirred in the last second, by what, how many of each kind were offered before the rules, how many places have leaves in the
air and how many more leaves lying still, how many leaves those hold, where the gust's front going is, how many
whirlwinds rose in the last minute, how many hold leaves now and how many leaves a whirlwind gathers.

`DreamCity.Leaves.Trees` and `DreamCity.Leaves.Stir`, 0 or more, stand over every city's `MaxTrees` and `StirPlaces`: 0 for
none. What draws them are the plugin's Niagara systems (`/DreamCity/FX/NS_DreamCityFallingLeaves`,
`NS_DreamCityStirredLeaves`, `NS_DreamCityWhirledLeaves`), made from DreamFX's text in the plugin's `DFX` folder: DreamCity
needs the Niagara plugin, not DreamFX. The wind pushes a falling leaf in a module of its own, `DreamCityLeafWind`
(`/DreamCity/FX/Modules`: the wind in cm/s, how gusty, Drag, Strength and Lift), and a leaf's falling and landing are
another's (`DreamCityLeafFall`), the falling leaves', the stirred ones' and the whirled ones', so what else blows in a world
can push the leaves with it alone; a whirlwind's turning is a third's (`DreamCityLeafWhirl`).

## Trodden ground

Round the player the ground keeps where it was trodden on: the grass bent and pressed where someone walked, the fallen leaves
pushed aside, springing back and drifting in again a while after. A map of it (`DreamCityTrails.h`) lies on the ground round
the first local player's view, 512 cells 12.5 cm across, 64 m in all, moving with the view by whole cells, so what is trodden
stays where it is on the ground. Each cell keeps T, the game time it was last trodden on, and Push, which way it was trodden
times how heavily -- a person about 0.5, a wheel 1, less at a footprint's edge. A cell keeps its T as it is while it is no
older than `MaxAge` (120 s): a frame only moves the map and stamps the cells trodden on now, never adding to a time, so an age
is exact however long a game runs (`DreamCity.Trails.Step.AnAgeIsExactAfterTwoMinutesAtSixtyFrames`); an older cell's T is
raised to Now less `MaxAge`, so cells side by side never differ by more and the map blends smoothly between them. What comes
into the map as it moves, a new game and a game loaded -- the game's time gone back -- are never trodden on.

What treads on it says so each frame: the player's pawn while it is on the ground (its walking says so, or the ground within
50 cm of its feet), a piece of its path since the frame before, 0.6 of its capsule's radius either side, the way it goes or,
standing, the way it faces (`DreamCity::Trails::PawnStamp`); and whatever a writer adds (`DreamCity::Trails::AddWriter`) --
at most `MaxStamps` pieces a frame, nearest the player first. A city's crowd writes its people walking within the map, its
actors and its far ones alike, as its simulation has them, each every second frame -- half of them a frame -- a piece behind
it of two frames' walk, so its trail is as unbroken (`.Writers.CrowdEvery`, 2), 20 cm either side, weighing 0.5
(`DreamCity::Trails::WalkerStamp`), at most `MaxPeople` of them over those frames, nearest first; its traffic its vehicles within
the map, stopped or going, at most `MaxVehicles`, each on four wheels a quarter of its length in from each end and 15 cm in
from each side, 15 cm either side, weighing 1 (`WheelStamps`). Neither changes how its people walk or its vehicles drive: each
reads their places and speeds. Anything else that walks or rolls -- a game's horse, a cart -- treads where its actor goes with a
`UDreamCityTrailWriterComponent` (its `Radius` and `Weight`, on the ground unless `bOnGround` is off). The map is flat, so a
piece more than `HeightReach` (3 m) above or below the player's feet -- someone on a bridge over the street, a car on the
road under a deck -- is left out: it would tread on ground the player sees but it is not on. A writer's pieces carry how
fast they go; the map does not keep it.

The map is drawn on the GPU by one compute shader a frame (`DreamCityShaders`, `Shaders/Private/DreamCityTrails.usf`), in
place, into the map the materials read, `/DreamCity/Materials/RT_DreamCityTrails` (RGBA32F, made for unordered access). It is
kept wrapping round: a cell of the ground is always at the same texel, its cell's place modulo the map's size, so moving the
map moves no texel -- only the cells that come into it are made anew, never trodden on -- and a material reads it wrapping
round too, with the map's sampler on wrap; only how much of it is there, `Inside`, is worked out from its centre. Each texel is
a thread: it adds up the pieces of its 16 by 16 tile -- the frame's pieces sorted into tiles on the CPU, each into those its
bounds reach -- at its cell's centre, and a cell they tread on enough gets Now and their Push: the way they go, as heavy as
what the cell had where that was heavier and trodden on within the last second (`DREAMCITY_TRAILS_HOLD`) -- a foot passing over
a cell treads it several frames running, the last by its trailing edge alone, which kept alone would leave it all but untrodden
(`DreamCity.Trails.Step.AFootPassingOverACellLeavesItsWeightNotItsTrailingEdge`). Raising old cells to Now less
`MaxAge` is spread over frames: each raises one row in eight, so a cell is never more than eight frames older than the floor.
The map keeps all it has in RGB -- T, and Push's X and Y -- and its A is never used. The CPU works the same map out the same way
(`DreamCity::Trails::Step`), and drawn on the GPU it is the CPU's, its times to the bit, a piece across the map's seam --
texel `Size - 1` beside texel 0 -- whole (`DreamCity.Trails.Rhi.TheMapDrawnOnTheGpuIsTheOneTheCpuWorksOut`, with a real RHI:
`-RenderOffScreen`). The rules it draws by -- how much a piece covers, when a cell is trodden on, how freshly, how a plant
bends -- are one file, `Shaders/Shared/DreamCityTrailsRules.ush`, which the compute shader, the materials' Custom nodes and
the CPU's twin all include (the materials by `/Plugin/DreamCity/Shared/DreamCityTrailsRules.ush`, mapped as the plugin's
shaders' module loads, at PostConfigInit, before anything is compiled: in a cook too). It is drawn as the frame's first view
family is drawn, by a scene view extension of the game's world, once a frame however many views -- split screen, a scene
capture -- draw it. The map is an asset because a material can name only an asset, so the editor shares it with
play-in-editor: only a game's world draws it, and the editor shows what play last left there. It takes 4 MB, at 512 cells.

A material reads it with `MF_DreamCityTrails` at a point (its own, unless given `WorldPosition`): `Age`, how long ago it was
last trodden on, seconds; `Direction`, which way, on the ground; `Weight`, how heavily; and `Inside`, 0 to 1, how much the map
is there -- 0 beyond it, fading over its edge's tenth. Multiply what the trail does by `Inside`. Where the map is, how far
across and whether it is drawn are the collection's `Trails` (X and Y its centre, Z how far across, cm, W 1 or 0), and the
time its T are of its `TrailsNow`. With the trails off (`DreamCity.Trails 0`) W is 0, `Inside` is 0 everywhere and every
material draws as with no trails at all.

What reads it. The ground's fallen leaves (`MF_DreamCitySeason`'s, where `Ground` is on, and `Trodden`, on unless an
instance says): where something trod they are pushed off the path, their pattern moved `PushDistance` cm (40) the way it was
trodden, and they pile up along its edge by `PileUp` (0.5), drifting back over it in `LeafRecover` s (60). A lawn (`Trampled`,
the master's static switch, on for `MI_Park` and `MI_Ground`) is pressed darker by `TrampleDarken` (0.3) and its normal
flatter, springing back in `TrampleRecover` s (20). Each is how freshly the point was trodden on -- its weight just now,
easing to none over its time (`DreamCity::Trails::Fresh`) -- so where it was not, beyond the map or with the trails off, the
ground is drawn as it was, to the bit (`DreamCity.Trails.Materials.UntroddenTheGroundAndThePlantsAreAsTheyWere`). A plant bends
with `MF_DreamCityTrailBend` on its World Position Offset, after what offsets it already (its wind's, `Offset`): each vertex
turned about its root (its piece's own place unless given `Root`) the way the ground was trodden there, by up to `BendMax`
degrees (60) times the weight, pressed lower by `Flatten` (0.3), springing back over `ReboundTime` s (4: grass; a shrub about
1.5) and swaying past upright by `Overshoot` (0.1) on the way, in `BendSteps` steps for a toon look (0, smoothly); nothing
above `BendHeight` cm (150) bends, so a tree's leaves stay where they are. Every number is a parameter of the material's
instance, the realistic look's unless a project's own look sets others. A pack's plants hooked up by `DreamCityWeathered
-Foliage` take it: their copies' World Position Offset is the bend's, its numbers parameters of the copy's.

What it costs, and how to measure it. Measured in TokyoDay by day at 1920 by 1080, the map 512 cells across: on the GPU its
pass takes about 0.008 ms a frame (a GPU trace, -trace=gpu, median 0.0082 ms, 95th 0.0093; 0.125 ms at 2048 cells), and a
CSV profile's own column for it, `GPU/DreamCityTrails`, says the same, 0.008 to 0.009 ms; turning it on changes the GPU's
frame by less than a measure tells apart. On the game thread it adds about 0.05 ms: gathering what treads, and handing the
frame over. One thing hides it from a measure: DreamCity.Far.Measure pauses the game
while it measures, and a paused game draws no trodden ground -- set `DreamCity.Trails.TickWhenPaused 1` first. Its pass is
named `DreamCityTrails` on the graphics queue, before the scene (in a GPU trace, and in `stat gpu`).

On the console: `DreamCity.Trails` (1), `.Size` (cells across), `.Extent` (m), `.MaxAge` (s), `.MaxStamps` (256),
`.MaxPeople` (128), `.MaxVehicles` (16), `.Writers.Crowd` and `.Writers.Vehicles` (1, or 0 for none), `.Writers.CrowdEvery`
(2, every how many frames a person treads), `.HeightReach` (cm),
`.PlayerWeight` (0.5), `.TickWhenPaused` (0), `.Debug` (1 draws the frame's feet and wheels in the screen's corner), and `DreamCity.Trails.Report`, which says where
the map is and what trod on it this frame, by writer. Without its assets -- the plugin's materials never made, or a game packed
without them -- a game's world says so once (`DCR1001`) and nothing is trodden on. It needs compute shaders (Shader Model 5)
and RGBA32F's typed loads in them: a device without them -- a mobile renderer, an old GPU -- says so once (`DCR1002`), and
nothing is trodden on there, every material drawn as with no trails at all. The shader opts into those loads
(`CFLAG_AllowTypedUAVLoads`), which SM5 on D3D11 does not promise every device, and asks nothing else of SM5: a cook for
Windows compiles it for D3D11 as well as D3D12, where the editor, drawing with D3D12, never does, and its warnings are errors
there. `DreamCity.Trails.Shader.CompilesCleanForEveryPlatformAGameIsPackagedFor` compiles it in the editor for each platform
a game is packaged for whose compiler is installed -- D3D11's and D3D12's SM5 and SM6, Vulkan's -- and fails on any message.

## The landscape under it: Write To Landscape

A city on a landscape draws its own ground over it, and the landscape comes up through it where it is higher, or leaves
a step at the city's edge where it is lower. **Write To Landscape**, on a city actor (Dream City|Landscape), writes the
city into its `Landscape` as `LandscapeWrite` says (`FDreamCityLandscapeWrite`), into an edit layer of the city's own --
`EditLayer`, "DreamCity" -- made where the landscape has none:

- under the city's ground the landscape lies `Sink` under it (20 cm), so it never comes up through it;
- beyond it, over `Blend` (30 m), it eases back to its own height, smoothly, from the height of the city's ground nearest;
- in a cutting a sunken road or line runs in -- open to the sky, out to the outsides of its walls (`UDreamCityData::Cuts`)
  -- it lies `Sink` under the cutting's floor, so a city on ground a level actor gives (`Ground = Project`) has its cuttings
  and the mouths of its tunnels opened in the landscape; just outside their walls it is as it would be without them, and over
  a tunnel it stays: a tunnel's floor, under its roof, is none of the city's ground, nor is a cutting's;
- further off it is as it was;
- and where `PaintLayer` names one of the landscape's layers, that layer is painted as much as the city has built.

The layer holds what the city changes against the landscape's other visible layers, added up as the landscape adds them,
so writing again after the city is baked again writes it afresh, the landscape's own layers stay as they were, and taking
the layer away takes the city out. It can be undone, and what is said goes to the Dream City message log. In C++,
`DreamCityEditor::WriteCityToLandscape`; `DreamCity::LandscapeHeightAt` says the height it gives a point.

## The time of day

A city has one time, the hour of the day, and how dark it is is worked out from it (`Runtime.md`, By night): its night
component's `Hour` -- from the level's sun, the agents' clock or as set, the clock kept to it -- and its `Night`, as
`/DreamCity/Materials/MPC_DreamCity` has them both for materials. From the hour, the sun stands
`90 - 15 * |Hour - 12|` degrees up, and `Night` is `FromSunElevation` of that: 0 with the sun 4 degrees up or more, 1
with it 6 under or more, `t * t * (3 - 2t)` between, `t` being `(4 - elevation) / 10`.

| Hour | The sun | Night |
| --- | --- | --- |
| 6:16 to 17:44 | 4 degrees up or more | 0 |
| 18:00, 6:00 | on the horizon | 0.35 |
| 18:04, 5:56 | a degree under | 0.5 |
| 18:24 to 5:36 | 6 degrees under or more | 1 |

What changes with the night goes by this: windows lit as the hour says, lamps as `Night` does, and what a game or the
agents change at dusk -- a stall packed away as `Night` passes a half, a shop shut at its hour -- read the component's
`Hour` and `Night`, or the collection's, never a clock of their own.

**From a night set by hand.** The night component's `Night` was once set -- in a Blueprint, on a level's city, by a game --
with `bFollowSun` off. It is read only now, how dark the hour is, and what sets the time of day sets `Hour` instead, the
night following it:

| `Night` set to | `Hour` to set, the evening's or the morning's |
| --- | --- |
| 0, day | any hour from 6:16 to 17:44: 12 |
| 0.25 | 17.95 (17:57), or 6.05 (6:03) |
| 0.5, dusk | 18.07 (18:04), or 5.93 (5:56) |
| 0.75 | 18.18 (18:11), or 5.82 (5:49) |
| 1, night | any hour from 18:24 to 5:36: 22 |

What holds the hour where it is set depends on the world. With no city clock -- the editor's, a world with no agents --
`bFollowSun` off is enough, as before. In a game or in Play In Editor the agents' clock runs the hour on, so with
`bFollowSun` off either set the clock (`UDreamCityAgentsSubsystem::SetHourOfDay`, or `HoldHourOfDay` to keep it there;
`Agents.md`, The city's clock) and leave the component following it, or turn `bFollowClock` off as well and set `Hour`, the
clock then set to it. A level that
drives `MPC_DreamCity` itself turns `bSetMaterials` off, as before, and sets `Hour` with `Night` -- the night `FromHour`
gives -- so the windows are lit by the same hour.

**How much light, and whose.** What a city gives at night is measured as the light it sends out, lumens: of each face lit at
night, pi times its glow -- read as a luminance, nits -- times its area, the share of it lit at the hour (a window as the hour
and what it is for say, `Kits.md`, Lit windows; anything else its material's `NightShare`) and the city's factor for what it
is (`Runtime.md`, By night) -- a screen, a shelter's lightbox and an advertisement's picture its `AtNight` as a shop's,
lit, as all of the library's are, at ten; and of each light the night stands, what its cone sends down of its candelas times the
city's factor -- every street lamp's and every light over a shop's front, as if all of them stood. Each shines straight
down, full within `InnerConeAngle` and fading as the engine fades a spot light -- the square of how far it is between the
two cones' cosines -- to none at `OuterConeAngle`, so it sends out 2 pi (1 - cos inner + (cos inner - cos outer) / 3)
times its candelas (`DreamCity::Night::SpotFlux`): a street lamp some 2340 lumens, at 2700 candelas and 20 and 45 degrees,
where one as bright every way would send out 4 pi times its candelas, some 14 times as much. Counted so, at ten at night
and each factor 1, the street lamps give 20% of the island's light and 22% of the night town's shopping street's (`@dreamcity/cities/Night`), and the
shops and their signs more than the windows in both (2.4 against 0.8 million lumens, and 0.50 against 0.19); in the night
town's homes, as in homes anywhere, the street lamps give most of it, 60%
(`DreamCity.Night.Light.AtNightTheShopsAndWindowsOutshineTheStreetLights`). It is a measure of the share of each, not of how
bright any of it looks: the lights stand as bright as lamps are, while the faces' glows are set for the view -- luminances
after the exposure the view's darkness sets, a lit window some 12 lumens where one gives a few hundred. Where light counted
as it is in the world is wanted, it is the faces' glows that change, not the lights: the city's `Windows` some 30 times and
`Shops` some 10 for its fronts and signs (which scales its shops' lights too, so their `ShopIntensity` a tenth), or the
library's `NightGlow`s themselves (`Kits.md`; `DreamCityKitMaterials.cpp`: glass 2.5, pale glass 2, shoji 1.2, neon 12, a
brand's 18), with the view's exposure brought down to match; then the street lamps' share falls to a few percent and the
picture is far brighter, so it is not done.

## With DreamDynamicWorld

Where the project has DreamDynamicWorld, the city's time, season, weather, wind and leaves are its: the
`DreamCityDynamicWorld` module, built only with it there (`DDW_INSTALLED`, by its public interface,
`DreamDynamicWorldInterface`, nothing else of it) and empty without, makes a bridge in each world it runs in
(`UDreamCityDynamicWorldBridge`; Project Settings, Dream City Dynamic World, each part on unless turned off). Nothing of the
city's that reads them knows: it reads the city's own as ever, and the bridge sets them.

- **The time**: while DreamDynamicWorld's clock runs the world and no game gives the city a time source of its own, the
  bridge is the city's (`IDreamCityTimeSource`): the city's hour is DreamDynamicWorld's, a jump of it one for the city (a
  night slept through to the same hour too). What the game asks of the city's hour goes on to DreamDynamicWorld's clock:
  `SetHourOfDay` sets it, `HoldHourOfDay` -- and the game taking the clock (Life.md, Ambience: `Clock = Game`) -- sets it and
  pauses it, `ReleaseHourOfDay` lets it run. A game with DreamDynamicWorld calls the city as without it, or DreamDynamicWorld's
  clock itself; the city follows either.
- **The season**: DreamDynamicWorld's, the same 0 to 4, set as it moves a hundredth (`SetSeason`, its fallen leaves with it).
- **The weather**: how wet, snowy and flooded the city is drawn, DreamDynamicWorld's ground at the view (`Wetness`, `Snow`,
  `Water` as `Puddles`); the rain its people feel, the rain and sleet there (`GetRain`).
- **The wind**: the collection's, DreamDynamicWorld's global wind, m/s; at a place, for the leaves, its gameplay wind
  (`SampleWind`, the world's source of `DreamCity::Wind::At`).
- **The leaves**: DreamDynamicWorld draws those blown round the view, and the city's own fall, stir and whirl none
  (`DreamCity::Leaves::SetDrawnElsewhere`); with `bDynamicWorldDrawsLeaves` off, the city's own, and none of
  DreamDynamicWorld's.

And DreamDynamicWorld is told of the city, each part its setting:

- **Roofs over its roads** (`bShelters`): under each raised road, from a metre below its deck 8 m down, and over each tunnel's
  road, 6 m up, as wide as the road and its walkways, in stretches up to 60 m long: the nearest 32 within 150 m of the view
  (`RegisterShelters`, what DreamDynamicWorld keeps), told again each time the view has moved 20 m or a city was baked again.
  Nothing falls under them; a tunnel's keeps the wind out too.
- **Its shops' rooms** (`bRooms`): the nearest two dozen within 80 m, each a box round it along its longest wall, its doors open
  and its windows' glass shut (`RegisterRooms`): nothing falls in them, their air is still, and the weather is heard in them
  through their doors.
- **Its people and vehicles moving** (`bMovers`): what stirs its leaves (`DreamCity::Leaves::StirsNear`) stirs
  DreamDynamicWorld's wind, a person upright, a vehicle lying the way it goes (`RegisterMoverProvider`).
- **What treads its ground** (`bFootprints`): what its trodden ground is drawn with each frame (`DreamCity::Trails::StampsNear`,
  its people's feet and its vehicles' wheels, a game's writers) packs DreamDynamicWorld's snow and dust and stirs its puddles
  (`PushDisturbances`). A writer asked twice in a frame says the same.
- **Its pieces knocked down** (`bObstacles`): knocked over, broken, bent or kicked, DreamDynamicWorld's wind sees the walls within
  5 m of it again (`MarkObstaclesDirty`).
- **Its lights on the night sky** (`SkyGlow`, 0.6): as dark as it is by how lit its shops, windows and street lamps are, the
  most of the world's cities, by `SkyGlow` (`SetSkyGlow`); by day, or 0, the sky's own glow.
- **Thunder** (`bThunder`): heard at the view (`OnThunder`), it is a stimulus 25 m from the view towards its strike, as strong as
  it is loud (`DreamCity.Stimulus.Thunder`, Life.md, Reactions). DreamDynamicWorld's weather changed (`OnWeatherChanged`), the
  city's is passed again the next frame.

The ambience's parts kept still are kept still with it as far as DreamDynamicWorld's interface lets: seasons off, it tells the
city's `FixedSeason` (`SetSeasonOverride`); leaves off, it draws none (`SuppressLeaves`); the clock, as above. Weather and wind
off, the city's people feel no rain and its leaves and plants no wind, but DreamDynamicWorld's sky still rains and blows: its
interface has nothing yet to keep them still.
