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
