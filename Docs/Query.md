# Asking a city

What a game asks of its cities as it runs -- its debug panel, its story, its tools -- is answered by
`UDreamCityQuerySubsystem`, a subsystem of every world, the editor's too, and by `UDreamCityQueryLibrary` for Blueprints.
It reads a city's baked data alone (`UDreamCityData`), so it answers of a place whatever of the city is drawn there, and
of a city whose cells are not loaded at all.

## Where a place is

`WhereIs(Location)` says where in the world's cities a place is (`FDreamCityPlaceInfo`):

- **Its city**, the first of the world's city actors, in their order, whose blocks or lots take it in; none out of every one.
- **Its block**: the block it is in -- its area between the centrelines of the roads round it, so the nearer half of a road
  goes with it -- by its identity (`FDreamCityBlock::Id`).
- **Its lot**: the lot it stands in, by its identity; none on a road, a pavement, a yard of no lot. Of lots over one
  another -- a piece of a building on a deck over a street's -- the highest whose ground is no more than a metre over the
  place.
- **Its district**: the lot's, by the name the city's .dct gives it (`UDreamCityData::DistrictNames`, kept by the bake).
  A district of no name of its own -- a patch's, an infill's -- is told by its identity; a city baked before the names were
  kept tells none by name.
- **Its address**: the lot's, its street and number (City.md, Addresses), where it has one.
- **Its region**: its block's (City.md, Regions), none in a city of no regions.
- **The anchor nearest it** (City.md, Anchors) and how far off it stands.

## Anchors

A city's anchors -- the places its .dct names for a game to find -- are asked after by name, `FindAnchor(Id)`, the first of
the world's cities to have it; or by tag, `AnchorsTagged(Tag)`. `UDreamCityQueryLibrary::AnchorTransform` gives a Blueprint
where one stands and which way it faces; `AnchorsTagged` every one with a tag.

Each city's lots and blocks are indexed by a grid of 32 m squares the first time a place in it is asked of
(`FDreamCityWhereIndex`), and again once the city is baked again: a few megabytes for a city of twenty thousand lots.

## Going somewhere

- **`DreamCity.Debug.GoTo <X> <Y> [Z]`**, in metres -- `-762 440`, `(-762, 440)` -- takes the player there: onto the first
  ground straight down from high over the place; where there is none, onto the navigation mesh nearest the ground the city
  gives the place; where neither is loaded yet, held still over the place -- the world partition streams round the player
  -- until it is, at most 30 s, then left where it was held, with a warning. A Z given is where it stands, nothing looked
  for. `UDreamCityQueryLibrary::TeleportTo` does the same.
- **`DreamCity.Debug.GoTo <Anchor>`** takes it to a named anchor: stood where the anchor is, at its height, facing as it
  does (`UDreamCityQueryLibrary::TeleportToAnchor`).
- **`DreamCity.Debug.WhereAmI`** says where the player stands, on the screen and in the log: its place in metres, then
  WhereIs's answer, a line each. `UDreamCityQueryLibrary::WhereAmI` answers it to a Blueprint.

## How far on foot

`WalkDistance(From, To)` says how far one place is from another on foot, in cm, over the walk graph of the city `From` is
in (`FDreamCityWalkField`, `DreamCityWays.h`): its sidewalks, its crossings, its ways over and under the streets and
across open ground -- the whole city's, whatever of it is loaded. Each way is walked either way, as someone running takes
an escalator against it as they take the stairs beside it, a lift at its height. A place off every way -- a door, an
anchor on a lot -- is reached from the nearest point of a way, up to 60 m off, the gap added. No way a blockade the
world's regions keep closed crosses is walked (`UDreamCityZonesSubsystem`); `bHonourBlockades = false` walks them all.
Under 0 where it cannot be walked. `AnchorWalkDistance(From, To)` does the same between two anchors by name.

The walk graph lays no way over a road away from its crossings, so a player cutting across one is shorter than it says;
`NavPathLength(From, To)` gives the way over the navigation mesh, by its default filter, where that is loaded and built,
to set the two side by side.

A game's tools ask it of the rounds a game opens without a world: `DreamCity::Ways::RegionsOpenBy(City, Round)` the
regions open by a round, `IsClosedWith` whether a blockade is shut with only those open, and `ShutBy` the walk edges the
closed ones cross, for a `FDreamCityWalkField` of its own.

## Stations

`Stations()` gives every station of the world's cities (`FDreamCityStationInfo`, Transit.md): its name and what it is
called, its line, its middle on the line and the way the line runs there, the region it opens with -- where its first way
out lands -- the lots of its halls, its ways out to the street (`Exits`: a stair, an escalator or a lift, where it lands on
the street and leaves the platform, the way someone coming out faces) and its fare gates (`Gates`).
`NearestStation(From)` gives the one whose way out -- else a gate -- is nearest on foot, through no blockade closed now:
how far, and which way out.

## Marked points

`PointsTagged(Tag, Center, Radius, bOpenOnly)` gives the points the world's cities mark with a tag within a radius of a
place, anywhere where the radius is under 0, of the regions open now only where asked (`FDreamCityMarkedPoint`): where
each stands and faces, the size of the face it marks, its region, its lot or its road. A game plays its broadcasts from
the public speakers, `point("speaker")`, and its pictures over the screens, `point("screen")`, and ads, `point("ad")`.

## Sweep points

What a game brings on as a sweep closes in on a place -- its enemies -- comes on from the streets: `SweepPoints(Center,
Inner, Outer, Filter)` gives the places along them between `Inner` and `Outer` of the centre on the ground, the ring
before the sweep, and a game picks among them what its player cannot see. They are made of the city once
(`DreamCity::Ways::SweepPointsOf`) and kept until it is baked again:

- Along each side of each block, about every 20 m, one in the middle of the block's sidewalk and one in the middle of its
  half of the carriageway; along a way of the ground with no sidewalk, one down its middle. None nearer a junction than
  the roads meeting there reach, none on a road over or under the ground's.
- Each with the way its street runs there -- none faces anywhere: a game turns what it brings on to its sweep's centre,
  or along the street -- its block, its region (its road's, where the road is of one, else its block's), whether it is on
  a main road (of a class ranked 3 or more), how far it is clear either side -- to its strip's edges, the lamps, trees,
  signals, rails, seats and stop signs the city marks -- and whether there is room for something large: 2 m clear either
  side and nothing of the ways over the street lower than 3 m over it.

`FDreamCitySweepFilter` keeps to the regions open now (`bOpenOnly`, the default), to those with room for something large,
to main roads, and away from the places a story is staged (`Stages`, `StageRadius`).
