# A city's far view

A baked city is drawn in cells, and a partitioned world streams in only those near the players. Out past them, a baked
city's far view draws every building as the few boxes of its masses -- a podium and the tower set back on it, a gatehouse
and its gate, a nave and its belfry -- for the whole city at once, always loaded, and hides those in the cells drawn now on
the GPU. A city grown as the game runs has the same far view, hidden in the cells it grows (Grown at run time, below).

## The masses a building is built of

Each lot's grammar keeps the masses its building is built of as it expands (`FDreamCityGrammarOutput::Masses`,
`FDreamCityGrammarMass`): a mass `comp(Faces)`, a `mesh` or a `poly` terminal builds of, standing upright, wherever it
stands -- on the ground, on another, lifted. Its bottom is kept in world X and Y, counter-clockwise, with its base, its
height, its taper, and what a roof on its top made of it: flat, or pitched and how high. A mass built of another -- a
tower on a podium's top -- is kept as large as 20 m² (`LeastNestedMass`): what stands on a roof smaller than that is its
gear. One mass two rules build of -- `Lot -> extrude(...) Mass Signs`, its storeys and its signs each `comp(Faces)` --
is kept once: a mass standing where one the building keeps already stands, as high, as tapered and on the same bottom, is
that one, and a roof either lays on its top tops it. None is kept round a bend of a footprint (its frame is in the bend's straightened space; the building's pieces stand
for it), of a street's profile, or of a room's grammar. Floors are no masses: they are cells of a face's `split(Y)`.

## What a bake keeps

A bake keeps each building's masses as boxes (`UDreamCityData::FarMasses`, `FDreamCityFarMass`), in its lots' order: each
mass's bottom as the smallest box round it, of any turn, where that stands out of it no more than 2 m
(`DreamCity::Far::MostOvershoot`); else one round each of its convex pieces, those that make it worst joined until there
are no more than four (`DreamCity::Far::BoxesOf`), and a piece narrower than a metre -- a sliver along a crooked lot's edge
-- joined to the one it makes least worse (`LeastWidth`). A box's X is its longer side, a pitched roof's ridge along it, the
roof as steep as the mass's over its narrower side and no higher: a narrow wing's lower than the whole's, none on a box
narrower than a metre. A mass
lower than 2 m to its ridge -- a hedge, a field's crop, a garden wall -- is drawn as nothing (`LeastHeight`). A
building its grammar kept no mass of -- a landmark of meshes, a lot laid by hand -- is one box round its pieces, turned as
its lot's smallest box is (`DCF1009`, said once for the bake); a landmark's box is kept, but its far view draws its
pieces instead (Landmarks and raised lines). The cell bake then says each box's cells, of the size it
bakes cells at (`FarMassCellSize`): the first cell its footprint lies in and up to three more along each side
(`DreamCity::Far::SetCells`); a box over more is said (`DCF1011`) and hidden where the first four are drawn.

A city baked before its masses were kept (data version `FarMasses`) is drawn round its buildings' pieces as its actor is
loaded, worked out off the game thread -- no setback, no tower (`DCF1008`). A city kept but never baked into cells is
given its boxes' cells as a bake of 128 m cells would.

## Its facades

A bake works out each box's facade from its building's windows -- the pieces their kit slots or rules tag `window`, as they
are lit at night (`Kits.md`, Lit windows) -- and keeps it on the box (`FDreamCityFarFacade`,
`DreamCity::Far::SetFacades`). Each window of a lot is taken to the face of the lot's boxes its middle is nearest, within
3 m in or out (`WindowReach`). Of those on a box:

- **Its rows**: its windows by their bottoms, each row its windows' height, how far apart they are along a face (as most of
  them are) and where each face's bays start.
- **Its runs of storeys** (`FDreamCityFarStoreys`, `UDreamCityData::FarStoreys`): rows going on alike -- as far apart as the
  first two are, their windows as high, all shops' fronts or none, their bays as wide and starting where the run's first
  row's do -- are one run, bottom to top, no more than 64 a box (`MostRuns`). A tower's floors of their own each a run, its
  storeys repeated one. A run's storey is as far apart as its rows are -- of one row, as far as the next row is -- from a
  little under its windows; its bays as wide as its rows' are, each face's first where its windows are, none on a face none
  of its windows are on. Bays of windows of two kinds, or of some of them none, are drawn as all of them together.
- **Its cards**: where a run's windows' glass is in its cells, a G8 card 32 by 32 -- the triangles of each window's mesh
  drawn in glass (its slot or its material named glass or glazing, blending as glass does, or lit at night), or, of a mesh
  with none, its bounds -- those alike kept once in the city's (`UDreamCityData::FarCards`, no more than 4096 -- past that,
  a run is given the card most like its own). A window's rows and bays are its glass's too, so a wall panel with a window in
  it is as wide as its window, not its panel.
- **What lights it**: what its storeys are for as most of its windows say, its shops' hours as their fronts keep them, its
  building's random as its windows have it, where in a cell a window's origin is, and how high the box stands over its
  lot's ground.

The far master finds the run a point of a face is in -- halving the box's runs, as the runs' texture says -- and draws
its cell as its card says: glass where a window is, by day darker than the wall. At night each
cell's window is lit by the same code a window is lit by near (`DreamCity::Night::WindowLitCode`), of the light the window
there would have (`DreamCity::Far::WindowAt`): what that part of its building is for -- a shop's front below `ShopFront` --
its building's random, and its own -- its shop's hours, or its household's, worked out from its building's random, its floor
and the 8 m square its origin stands in as a home's window near is (`DreamCity::Windows::HouseholdOf`), or else the cell's.
So a shop is lit and shut far away as near, and a household's windows light together in both. It reads the hour, the night
and the glows from the library's collection (`MPC_DreamCity`), and lights a window as brightly as `FarWindowGlow` says. Its
static switch `Facades` off draws its boxes in bands alone, unlit.

A city baked before its facades were kept (data version `FarFacades`) draws its boxes in bands.

## Its lights

Out past the cells drawn now, a city's lights are points of light (`DreamCity::Far::LightsOf`), worked out as its actor is
loaded from what its bake kept -- nothing more, so a city baked before draws them too:

- **Its street lights**: each point a light no lot holds, as bright and as large as it said; in the night's street lights'
  colour (`UDreamCityNightComponent::LightColour`).
- **Its shops' lights**: each point a light a lot holds, in the night's shops' colour, as much dimmer as its shops' lights
  are; lit while its shop is open, rolling up and down as its shutters do (`DreamCity::Life::ShownCode`) -- a shop that
  keeps no hours all night.
- **Its signs**: the raised letters of one shop within 1.5 m of one another (`SignReach`), one light at their middle, as
  large as they reach, in their tint, lit as they are near (`DreamCity::Night::WindowLitCode`); and each sign of flat
  letters -- the glyphs of a surface of letters, no street name's plate -- one light, in its words' material's night
  colour, lit all night, as it is near.
- **Its tall buildings' aviation lights**, as real ones are laid (Japan's Civil Aeronautics Act, article 51; ICAO Annex 14,
  chapter 6): of each lot whose highest box's top stands 60 m over its foot (`AviationHeight`), round that top -- its
  corners, and along an edge longer than 45 m as many more as leave none further apart (`AviationSpacing`); of one 150 m
  high (`AviationLevelsFrom`), levels under its top too, no more than 52 m apart (`AviationLevel`), at the corners of the
  widest box standing at each. A tall one within 200 m of one lit already as high or higher is left dark, shielded by it
  (`DreamCity.Far.AviationShield`, m, else the project's `AviationShield`; 0 lights every one): a cluster of tall ones
  lit at its tallest. Red, blinking a second apart from a phase of its own. They are drawn near too -- nothing near stands
  for them -- never hidden.

Each is a quad turned to face the view in the vertex shader, as large as its light and no smaller than one and a half
pixels nor larger than six on screen (`LeastPixels`, `MostPixels`), round and fading to its edge, unlit, added over what is
behind it (`DreamCity::Far::LightsMasterPath`): one more instanced mesh, folded into its middle where its cell is drawn, as
the boxes are. By the collection's hour, night and glows.

## Its traffic

Out past the vehicles about the players, a city's lanes (`UDreamCityData::Traffic`) are bands of moving lamps at night,
worked out as its actor is loaded from what its bake kept -- a city baked before draws them too:

- **Its bands**: each lane cut in pieces no longer than 10 m along it (`DreamCity::Far::BandsOf`, `BandStep`), 70 cm over it,
  as its traffic runs; each knowing how far along its lane it starts and how far ahead its lane's stop line is.
- **Its cars**: its lane's slots of 25 m (`SlotLength`) move on at 11 m a second (`CarSpeed`); each holds a 4.5 m car or
  none, by its lane's random and its number, as many a kilometre as its world's vehicles keep (their `Density`) at the tide
  of the city's routines (`DreamCity::Life::TideAt`, the city's, as the vehicles take it: `TideTableOf`, a quarter of an
  hour apart, read at the collection's hour). In the 30 m before a stop line (`QueueReach`) they are closer and slower.
- **Their lamps**: a headlight where the view is ahead of its cars, a tail lamp where it is behind, braking where they queue
  -- as bright as the vehicles' (`DreamCity::Traffic::FLampIntensities`) -- by night alone, by the collection's night and
  its lamps' glow.
- **Where**: faded in from where its world's vehicles are about the players to where they are no more (the traffic's
  `SpawnRadius` to `DespawnRadius`, 300 m to 360 m unless it says), whatever cells are drawn; nearer, and by day, folded onto
  its start in the vertex shader.

Each band is turned across to face the view, a metre and a half wide or a pixel and a half on screen, unlit, added over what
is behind it (`DreamCity::Far::TrafficMasterPath`): one more instanced mesh.

## Its ground

A bake keeps the city's ground for its far view too (`UDreamCityData::FarGround`, `FDreamCityFarGround`): sampled over the
city every 8 m (`DreamCity::Far::GroundStep`; more coarsely where that would be more than 2048 squares along a side), at
each corner the height of the topmost ground there and of each square what it is -- a road (carriageways, bus and bike
lanes, crossings, viaducts' decks), a way people walk (sidewalks, plazas, paving, medians), green (parks), water, a
railway's bed, bare earth (`DreamCity::Far::GroundOf`). Markings, buildings, walls, kerbs, lamps, words and what stands in
the street are no ground. A corner nothing covers is as high as the nearest that something does. A city baked before its
ground was kept (data version `FarGround`) draws none far away.

## Landmarks and raised lines

What is seen from all over a city and is more than a box is drawn far away as it is (`DreamCity::Far::ResidentOf`,
`DreamCityFarResident.h`), worked out off the game thread as the far view is built:

- **Its landmarks**: the lots of its buildings standing 40 m or more to their tops (`DreamCity::Far::LandmarkHeight`), those
  its anchors of kind Landmark are bound to and its stations' halls (`DreamCity::Far::LandmarkLotsOf`). They have no boxes;
  their own pieces are drawn instead -- their meshes and materials, tints, grime and lights as near, Nanite choosing their
  detail -- a group's in each cell as the cells split them; and their own faces, a grammar's `poly(...)`, which have no
  pieces -- the triangles of the city's building surfaces within a box of a landmark's lot or 6 m past it, its eaves
  (`LandmarkSlack`) -- a mesh a cell with the raised lines'. A tower framed in polygons is drawn whole, not as its clock faces
  alone.
- **Its raised lines**: the triangles of their decks, the piers under them, their beds and rails, and the platforms on them
  (`DreamCity::Far::FRaisedLines`: within reach of a line's middle -- its deck's or its platforms' outer edge and a metre --
  a viaduct's, a bed's or a rail's no higher than its trains, a pavement's no lower than its deck's underside), a mesh a
  cell, drawn with their materials. A street's pavement crossing under a line is not of it.

Each is hidden once its cell has been drawn a moment and shown again the moment it is gone, as the boxes are; none casts a
shadow or collides. They are drawn while its buildings are (`DreamCity.Far.Buildings`), at every quality but none, and
counted with them (`stat DreamCityFar`, `CostOf(Buildings)`: their pieces and cells as instances, their instances and
triangles as memory -- the meshes themselves are the near city's). `DreamCity.Far.Landmarks` 0 draws its landmarks as boxes
and its raised lines not at all, taken as a far view is built; set after, it hides both at once, nothing built again: to
measure what they cost (`DreamCity.Far.Measure`, `compare resident : DreamCity.Far.Landmarks 0 | DreamCity.Far.Landmarks 1`).
A static train standing at a platform is the trains' component's own, on the city's actor, drawn wherever it is.

## Sightlines

What can be seen from where across a baked city, as its far view stands (`FDreamCitySightField`, `DreamCitySight.h`): its
buildings as the boxes of their masses, a pitched roof as high as halfway up it, and its far ground, 50 cm of slack over it
(`GroundSlack`); the lots of what is looked at, and of the place looked from, left out. A survey
(`DreamCity::Sight::Survey`, `DreamCitySightSurvey.h`) looks for a landmark's crown -- its top and 20 m down it -- and the
whole of it, and another's crown, from its windows (each anchor named, from inside its own block), round its foot (45 m out,
36 places, at eye height), down the middle of the main roads (ranked 3 or more) and along every walk edge every 25 m, over
the regions open, and along each raised line at either track's window every 25 m. Of each place: whether the crown is seen,
how much of the landmark, what box is in the way, whether the other's crown is seen too near enough in its direction to be
taken for it (20 degrees), on the streets how far it is on foot to the nearest place the crown is seen from, and at a
train's window how far on along its track, the way its trains run (`DreamCity::Sight::AheadAlong`), with the longest stretch
of any track not seeing it (`LongestUnseen`, `FDreamCitySightReport::LongestDark`). `DreamCity::Sight::Svg` draws it from
above.

Its lines (`FDreamCitySightReport::Lines`) keep Ring's, which ask how soon the landmark is *found*, not how much of the city
sees it:

- each window must see it, and round its foot all must;
- of the places down the main streets, 85% no more than 100 m on foot from where it is seen;
- of the trains' windows, 90% seeing it within 30 s on (`TrainSpeed`, 90 km/h), and none going more than 60 s without;
- of all the places on the streets, 95% no more than 200 m on foot from where it is seen.

A street between blocks five and ten storeys high sees a strip of sky, and only what stands in it: the share of its places
seeing a landmark is fixed by the streets' widths and the blocks' heights more than by the landmark's. Lines once asked that
share (70% of the main streets, 80% of the trains' windows, every place on the streets within 100 m) and a city as dense as
Ring's met them by no height of its tower; what a player does -- walks to a crossing, a square, the end of a street, looks up
-- is what the lines now measure. The shares are still told beside them.

## Rounds

A game played over one city baked once in rounds (Runtime.md, Rounds; `UDreamCityRoundSubsystem`) has its far view show what
stands in the round now:

- **Its buildings' boxes.** A grammar's masses are a lot's in every round -- a variant changes its pieces, not its masses. A
  building boxed round its pieces (a landmark of meshes, a lot laid by hand; `DreamCity::Far::MassesRoundPieces`), some of
  which stand in some rounds alone (`FDreamCityInstanceGroup::Rounds`), is boxed for each set of rounds it stands the same in,
  each box saying its rounds (`FDreamCityFarMass::Rounds`, none for every round): a tower raised in the third round alone is a
  box of its own in it and the building beneath it another in the others.
- **Its landmarks' pieces**, those of the round (`DreamCity::Far::ResidentOf`).
- **When the round changes** (`UDreamCityShownSubsystem::GetRound`, which the round subsystem sets), it is made again as for a
  bake, the cells drawn kept as they are (`UDreamCityFarComponent::GetBuiltRound`).
- **Its skin**, worn as the near city's is, by the city's collection (`MPC_DreamCity`'s `RoundPeel` and `RoundDamage`,
  `DreamCityRoundLook.h`): peeled to `BareColour` in patches 8 m across fixed over the world, more of them as the peel grows,
  greyed and dimmed by the damage, its lit windows dimmed too. A crack is too thin to see from far, a glitch too quick: the far
  master reads neither. Nothing in the first round, where all is 0.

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
  along X and Y, its building's random, the storey its bands are drawn at (none on a roof), half its size along its X and Y,
  its height and how far it is turned -- what a pixel shader cannot read of its instance's transform, its local space its
  primitive's -- and its facade: its first run of storeys (-1, none) and how many, how far in its windows are, its rise and
  what lights them.
- **Its facades**: the city's runs of storeys in an RGBA32F texture, three texels a run, 256 along a row; their cards in one
  G8 atlas, 64 along a row.
- **The cells drawn now**: an R8 texture a texel a cell over every cell a box lies in (no more than 256 along a side, else
  it hides nothing, `DCF1010`). A cell of its city's baked cells (`ADreamCityCellActor`), told drawn
  (`DreamCity::Drawn::OnDrawn`), is set half a second later (`Warmup`), as Nanite streams in what it draws; told gone
  (`OnGone`), at once, as nothing may stand where its pieces stood. A cell two drawers draw is drawn until both are gone.
  Only that texel is sent to the GPU. As it begins -- built after the cells round the players were drawn as the map loaded,
  or built again -- it hears of every cell drawn already (`DreamCity::Drawn::ForEachDrawnNow`, what was told drawn and not
  gone since), or a game's first place keeps its boxes over the buildings there.
- **Its master** (`DreamCity::Far::MasterPath`, made by the kit meshes commandlet, `-FarOnly` for the far view's alone): a
  box whose every cell is drawn folds into its own origin in the vertex shader, as the texture says, so the CPU touches no
  instance; else a muted tint by its building's random, its facade's cells over it -- or, of a box with none, darker in a band
  at each storey -- both faces drawn.
- **Its ground**: a third instanced mesh, a flat patch of 16 by 16 squares a cell that has ground, the size of the cell.
  Its master (`GroundMasterPath`) lifts each vertex to the height the ground's heights (an R32F texture, read between its
  corners) give where it stands, folds a patch whose cell is drawn into its corner, and colours each pixel by what the
  ground's kinds (G8, read as they are) say is there: a road dark, a way people walk pale, green, water, a railway's bed,
  bare earth. Its bounds reach as high and low as the ground goes.
- `DreamCity.Far.Buildings 0`, `DreamCity.Far.Ground 0`, `DreamCity.Far.Lights 0` and `DreamCity.Far.Traffic 0` hide them, to
  see what they cost.
- It ticks while the game is paused too, so that settings changed in a pause menu are taken at once.
- It is made again as its city is baked again keeping what it was told of the cells drawn, so that a cell drawn before it
  is made again -- a baked cell, which tells of itself once, or a cell grown again at run time first -- stays hidden; for
  another city, or cells of another size, it forgets them.
- It says once how long it took the game thread to build (`DreamCity far view of ... built in ... ms`,
  `UDreamCityFarComponent::GetBuildMs`). Its city's actor is always loaded, so in a game it is built once, as the map loads,
  and changing its quality builds nothing: on the island, HillPort and the medieval town, 33 to 42 ms the first time --
  about 30 of them its four masters loaded for the first time -- and about 13 ms again in the same run (HillPort: its
  20,000 bands 6 ms, its boxes and ground 2 each). Once a cells' texture took 19 ms to make, which is not yet understood.
  It is built again only as the city is baked again in the editor, cut in other cells, or given a runtime component.
- Its masters and its light instance are loaded by their paths alone, which no map refers to: every city with lots names
  them among its `RuntimeAssets` (`DreamCity::RuntimeAssets`), so that the cook takes them with it and a packaged game
  has them.

## Grown at run time

A city grown at run time (`UDreamCityRuntimeComponent`, `Runtime.md`) has the same far view, from the same asset: every
compile keeps its masses, facades and ground, baked into cells or not. Where its city actor has a runtime component:

- its cells are the component's (`CellSize`), and each building is hidden in the one cell its lot grows in whole
  (`UDreamCityRuntimeComponent::CellOfLot`, `DreamCity::Far::SetLotCells`) -- not the cells its boxes lie over, as a baked
  cell's pieces are split -- and the lights on a lot (a shop's, a raised sign's) with it;
- the cells it hears of are those the component tells drawn once their lots are placed, and dropped at once: so a cell
  growing still shows its buildings far, its pieces coming in inside its boxes, and none is ever hidden that is not grown;
- the component's cell size changed, or the component come or gone, it is made again for the new cells.

A runtime component on another actor growing the same city is heard by the city actor's far view at the bake's cell size;
with no city actor there is no far view.

## Its settings

**Its quality**, `DreamCity.Far.Quality` (a scalability setting):

| | Draws | Budget: in its city / from outside it | Memory |
|---|---|---|---|
| 0 none | nothing; none of it is built while it is none, and once built it is hidden | 0 | what it built |
| 1 light | its boxes in bands, lit at night by the share of their windows; its ground; its street and aviation lights | 1 ms / 2.5 ms | 30 MB |
| 2 full | all of it: facades, every light, traffic | 1.5 ms / 3.5 ms | 100 MB |
| 3 graded | as full, the same in every way: its far blocks merged into coarser shells are not made yet | 1.5 ms / 3.5 ms | 100 MB |

- **Whose**: the game's (`DreamCity.Far.Quality` 0 to 3); where it says -1, its default, the project's (**Project Settings >
  Plugins > Dream City Far View > Default Quality**, `UDreamCityFarSettings`); where that says -1, its default, the engine's
  view distance quality (`sg.ViewDistanceQuality` 0 and 1 light, 2 full, 3 graded). No higher than its city's own far view
  allows (`UDreamCityFarComponent::MaxQuality`, 3 unless it says): a small town might say 1 whatever the game does.
- **Changed at any time**, the game paused or not, nothing built again: each layer shown or hidden, its boxes' material
  changed, its lights' kinds masked (`DreamCity::Far::LightKindsAt`, the lights' master's `FarLightKinds`).
- **The light boxes** are drawn by `MI_DreamCityFarLite` (`DreamCity::Far::LiteInstancePath`, its master with `Facades` off,
  made by the kit meshes commandlet). By night each face is cut in bays of 3.5 m (`LiteBay`), a window in the middle of each
  bay of each storey, where its bands darken; each lit as the near windows of its box's use are at that hour
  (`DreamCity::Far::LiteWindowLight`, `DreamCity::Night::WindowLit`) -- a shop's front low on a building with shops by its
  hours -- its own random standing for its household: as many of them lit as near, not the same ones.

**Its near range**, `DreamCity.Far.NearRange`, m: how far about each player the cities' cells are drawn in full. Where it
says -1, its default, the project's (**Near Range**, 0). Over 0, `UDreamCityFarNearSubsystem` gives each local player's view
a streaming source, a sphere as wide, so that world partition loads every cell within it as well as all it loads of itself
(in a packaged game too); the far view hides its buildings in those cells as in any drawn. It costs memory -- about 3 GB at
1 km on a city of Xindu's size -- and loading as the player moves, which already stutters high up: 0 unless a game chooses.

**Its aviation lights' shield**, `DreamCity.Far.AviationShield`, m: how near a tall building leaves its aviation lights dark
to one lit already as high or higher. Where it says -1, its default, the project's (**Aviation Shield**, 200 m); 0 lights
every building 60 m high. Taken as a city's far view is built. Xindu's 1067 buildings 60 m high: 4268 lights at their
corners alone; as real ones are laid, 4689 unshielded, 506 within 100 m, 211 within 200 m, 118 within 300 m.
A world with no partition loads nothing more for it, and says so once (`DCF1012`).

**Riding a line.** The city does not run its trains; where the game does, it tells `UDreamCityRideStreaming` (a world's)
every frame where each is: `SetRide(Ride, City, Line, Along, Speed, Direction)` -- a name of the game's, the city actor,
the line by its name, cm along it, cm/s, 1 the way it is drawn or -1 the other -- and `EndRide` when it is over. For each
ride world partition is given a streaming source at points along the line from the train to as far as it runs in
`DreamCity.Far.RideLead` seconds (8, `DreamCity::Far::RideLead`): round a loop coming round, on an open line to its end, a
sphere of `DreamCity.Far.RideRange` m (256) at each and the points no further apart than that
(`DreamCity::Far::RideAheadOf`), so at 90 km/h the cells the windows will see 200 m on are loaded and drawn before they are
seen, and its buildings' boxes hidden there as in any drawn. The points behind it go as it passes; a ride not told of for a
second is dropped. A world with no partition loads nothing more for it, and says so once (`DCF1013`). It costs what the
cells it loads cost: a band along the line about 0.5 km wide and 200 m long, more than the player's own.

## What it costs

- **`stat DreamCityFar`**: each layer's instances; the cells drawn and those its boxes are hidden in; the memory it holds, KB
  (its instances, meshes and textures, `UDreamCityFarComponent::CostOf`); the drawn cells' texels written; its tick's time.
- **The gameplay debugger's DreamCityFar category** (off until shown): each city's quality, what is wanted and the most it
  allows, its budget there; each layer's instances and memory; its memory and its game thread's time, red over their
  budgets (`DreamCity::Far::BudgetOf`); the players' near range; and the last comparisons measured.
- **A layer's GPU time** is no stat of its own: its instances are drawn in the engine's passes with everything else. It is
  measured, as below.

## How it is measured

`DreamCity.Far.Measure <plan> [report.json] [quit]`, in a game (not in a shipping build), quitting after where it says. A
plan, a line each (`#` to its end a remark):

```
place far -100000 -60000 15000 -7 31 50   # name, x y z cm, pitch yaw, field of view
hour 19                                   # each place at each hour (DreamCity.Hour); none, as the clock is
compare traffic : DreamCity.Far.Traffic 0 | DreamCity.Far.Traffic 1   # A's commands | B's, each parted by ','
rounds 8                                  # also frames 120, discard 30, selfrounds 4, settle 90
```

At each place and hour:

1. **Loaded**: world partition's streaming done, nothing loading, no shader compiling, no pipeline state being made, no
   texture wanting more -- held for a second, 90 s at most (`settle`), else spoilt.
2. **Held still**: the game paused -- the vehicles, the people, the sky and the clock stop, each frame the same picture.
3. **Warmed**: every state shown once for 2 s, its shaders made before it is measured.
4. **Steady**: the middle of 30 frames as the 30 before it, within 0.1 ms; 20 s at most, else spoilt.
5. **Its floor**: B against itself, `selfrounds` turns -- how much the same state moves.
6. **Each comparison**: A and B by turns -- A B, B A, ... (`DreamCity::Far::Measure::Schedule`), `rounds` turns -- so that a
   slow drift falls on both alike; after each change `discard` frames thrown away, then `frames` kept.

Its verdict (`VerdictOf`): each segment's **least** time (its quickest tenth of frames, `LeastShare` -- a frame the GPU is held
up in, by another program or its clock coming down, is only ever slower) and its **middle**; B's cost the middle of the
turns' differences, their spread the middle half of them. Trusted where the spread is under 0.2 ms and the cost more than twice
the floor; in the noise, under twice the floor, where the spread is small but the cost is not. Spoilt where it never loaded or
settled or a shader was still compiling, or where the cells drawn changed while it measured.

Its report holds each comparison's verdicts and every frame. The run takes a CSV profile too, each segment marked in it
(`DCFM <place>|<hour>|<compare>|<state>` ... `DCFM end`), with the GPU's passes' times: **where the game is held by its CPU
-- a light scene -- the frame's GPU time takes in the GPU's waiting too**, and the sum of its passes (but `Unaccounted`) is the
GPU's own work; its far view's lie in the base pass (its boxes and ground), translucency (its lights and traffic) and the
lighting and upscaling after.

Before measuring, nothing else on the GPU and no other editor running; after, the same, or it is measured again.

## Tests

`DreamCity.Far.Resident.*`: a city's landmarks -- tall, named by an anchor, its stations' halls -- their pieces by the cell
they stand in; its raised lines' decks, piers and platforms by the cell they lie in and nothing of the streets under them; the
far ground under a raised line its land; the far view drawing a landmark by its pieces and no box, a raised deck as it is,
each hidden in the cells drawn and not while its buildings are not, boxes again where it is switched off.
`DreamCity.Query.Sight.*`: a sight field stopped by boxes as turned and roofed and by the ground, not by the lot looked
from; a survey seeing more of a taller landmark, saying what is in the way and when two might be confused; how far on a
rider finds it, the longest stretch not seeing it, and the lines judging how soon it is found.
`DreamCity.Far.Rounds.*`: a building of pieces some of which stand in some rounds alone a box for each set of rounds it stands
the same in; a landmark's pieces those of the round; the far view drawing what stands in the round now, made again as it
changes.
`DreamCity.Far.Ride.*`: the points ahead of a train from where it is as far as it runs in the lead, evenly, round a
loop coming round, on an open line to its end, either way along it; a world's rides a source a point, dropped when ended or
no longer told of.
`DreamCity.Far.Runtime.*`: a grown city's buildings hidden in the cells grown, each in its lot's, at its grower's size and
cut again at another; shown at once as a cell is dropped; no building hidden whose lot is not grown as it grows, is dropped
and is grown again for a rebake; the cells drawn kept as it is made again; another actor's grower heard, of its city alone.
`DreamCity.Far.Settings.*`: the quality the game's, else the project's, else the engine's, under its city's most; the near
range a sphere round each player, nothing more where there is no partition. `DreamCity.Far.Quality.*`: each quality drawing its
own, built once whatever it is changed to; the light boxes lit by as many of their windows as near; the light instance and the
lights' masks; what each layer holds. `DreamCity.Far.Measure.*`: turns by turns, middles and spreads, its verdicts, a plan read
and its budgets.
`DreamCity.Far.Traffic.*`: a lane's bands along it, its stop line ahead; as many cars a kilometre as the vehicles keep
at the tide, moving on, closer before a stop line; the tide of its day the vehicles' own; the far view drawing a band each,
faded in where its world's traffic says; the master lighting its cars as the vehicles' lamps.
`DreamCity.Far.Lights.*`: each street and shop light a far light and each sign one, flat or raised, no plate's, a tall
building's corners its aviation lights; aviation lights round a long top no more than 45 m apart, a very tall one's levels
under its top, a lower one within the shield of a lit one dark; a shop's lit by its hours, a sign as its letters, an aviation light blinking; the far
view drawing them, each in its cell but aviation lights; the master lighting them by the code near lights are lit by.
`DreamCity.Far.*`: a footprint as few boxes holding it and standing out of it little, a crooked lot's no slivers and its
roofs no steeper than its mass's; the cells each lies in; every
listener told of a cell drawn and gone in any world; a city's buildings boxed by its bake, holding their pieces; each
building a box, hidden in the cells drawn after a moment and shown the moment they go, told of its own city's baked cells
alone; drawn in the editor only where asked. `DreamCity.Far.Facades.*`: a box's runs of storeys, bays and cards from its
windows; cards alike kept once; each window of a baked town lit far away as near -- its use and building always, its shop's hours
always, its household nearly always, hour by hour; the master drawing them by the code as it is and the collection's own
parameters; the far view drawing its city's cards. `DreamCity.Grammar.Masses.*`: the masses a building is built of, where they
stand and how high, under what roof; one two rules comp, once.
