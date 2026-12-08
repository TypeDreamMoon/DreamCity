# Transit

A city's rail lines and their stations: a network of their own beside the roads, raised over the streets on piers, laid on
the ground between walls or run in tunnels under them, and the trains that run on them at run time. A line has no junction with a road -- a road on the ground crosses one at a level crossing -- cuts no block and has no
lanes; what it changes of the city is
the ground under it, which it keeps open as a raised road does. Its buses and trams run along the roads, from stop to stop
([Buses and trams](#buses-and-trams)).

## Writing it

The rail lines are drawn in the network's one `transit` block: their classes, the lines and the stations on them.

```text
network {
    Across = line((-310m, 0m), (310m, 0m), Class = Avenue);
    class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); }

    transit {
        class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Piers = 30m; Platform = 90m; PlatformWidth = 3.5m; Speed = 70; }
        Loop = circle(Radius = 150m, Center = (0m, 0m, 12m), Class = Metro, Level = 1);
        Spur = line((-280m, -150m, 10m), (280m, -150m, 10m), Class = Metro, Level = 1);
        station North { Line = Loop; At = 25%; }
        station East  { Line = Loop; Near = (160m, 10m); }
        station West  { Line = Spur; At = 50m; }
    }
}
```

A rail **class** says what its lines are built as, every value optional:

| | |
| --- | --- |
| `Tracks` | 1 or 2 (2) |
| `Spacing` | between the two tracks' middles (4 m); more than the gauge and a rail's width either side |
| `Gauge` | between a track's rails (143.5 cm) |
| `Width` | the deck's (9 m); at least its tracks' beds |
| `Piers` | how far apart a raised line's piers stand at most, 5 m or more, or `0m` for none (30 m) |
| `Platform`, `PlatformWidth` | a station's platforms, how long and how wide (90 m, 3.5 m) |
| `Speed` | how fast its trains go at most, km/h (70) |
| `Through` | `true`: a raised line of the class passes through the buildings along it, as a road can (`City.md`, Ways through buildings) |
| `Stairs` | the class of its stations' stairs, a way on foot the network declares (`Foot = true`); none unless it says ([Stations' stairs](#stations-stairs)) |
| `Escalator` | raised, the class of the escalator beside each of its stations' stairs: a way on foot that moves (`Foot = true; Moving = 0.5;`), and `Stairs` named too; none unless it says ([Stations' escalators](#stations-escalators)) |
| `Hall` | raised, the grammar its stations' halls are drawn by, on the ground under their platforms; none unless it says ([Stations' halls](#stations-halls)) |
| `Lift` | `true`: a lift by each of its stations' stairs, and `Stairs` named too ([Stations' lifts](#stations-lifts)) |

A **line** is `Name = shape(..., Class = C, Level = n)`, as a road is: `line`, `polygon`, `circle` or `spline("...")`,
its heights its points' own, the middle of its deck's top -- or of an underground line's floor. A closed shape, or a line
drawn back to its start, is a loop. `splines("...")` is not a line. A line is raised (`Level = 1` or more), on the ground
(`Level = 0`) or underground (`Level = -1` or less). An underground line is drawn deep enough to be
roofed over, 6.5 m below the ground and more; drawn rising to the ground, it comes up through a portal. A line's name is
measured from as a road's is -- `dist(Loop)`, `near(Loop, 200m)`, `follow(Loop)` -- and is one of the network's names, so
a road, a class or an area of the same name is an error (`DCT2002`).

A **station** is `station Name { Line = L; At = ...; }` or `{ Line = L; Near = (x, y); }`, one of the two: `At` a share of
its line from its start (`25%`) or a distance along it (`50m`), `Near` the point of the line nearest a point. `Title` is what it
is called (`FDreamCityStation::Title`), as `Title = "East Gate";`; one with none is called as the city's names table says
(City.md, Streets and names), else by its name.

## Laid out

`DreamCity::BuildTransit` (`DreamCityTransit.h`) lays the lines and stations a definition draws, and the layout keeps them
(`FDreamCityLayout::Transit`), apart from the roads.

- A line's identity is H(Rail, city, source): its spline's `SourceId`, or the XXH3 of its name for one drawn in the text,
  as a road's. A station's is H(Station, city, name), so renaming a line or redrawing it keeps its stations.
- A line takes its class's values. Of two tracks, track 0's middle is half the spacing to the right of the line's way, track
  1's to the left; a single track runs down the middle. Trains running the way a line is drawn keep to the side the city
  drives on: the right-hand track, or the left-hand one where it says `Drive = Left` (`ForwardTrack`).
- A station stands with its middle where it says on its line, round and round a loop. `Near` is the nearest point of the
  line on the ground; one asked for more than 50 m from its line is said (`DCT5703`). On an open line, its platforms stay on
  the line: it stands at least half a platform from either end (`DCT5701`), at the middle of a line shorter than one
  (`DCT5704`). Two stations whose platforms meet are said (`DCT5702`) and stand where they are asked.
- A line on the ground keeps its ground between walls (`DreamCity::Transit::CorridorHalfWidth`): its deck's half width, its
  platforms' and a wall's either side of its middle. The lots keep off it and a metre more; a fill's streets cross it but
  none runs along it, and a road on the ground that crosses it does so at a level crossing (`FDreamCityLevelCrossing`,
  `DreamCity::Transit::LevelCrossings`): where the road's middle meets the line's, from one of its street lines to the other
  along the line -- as far as the angle between them makes that, no further than an eighth of a turn would.
  No street a fill lays crosses a station's platforms on the ground; a road drawn across them is said (`DCT5705`).
- Nothing is grown under a raised line: the lots of a block it crosses keep off its deck and both platforms' width along
  all of it, and 3 m either side for the piers, as under a raised road (`City.md`, Raised and sunken roads) -- as far
  as its stations' stairs, the escalators and the lifts' bridges beside them come down through where they need more, 30 cm
  either side of them (`FDreamCityRail::Margin`, `DreamCity::Transit::MarginOf`) -- unless
  its class says `Through`: then it passes through the buildings, 3 m off their walls, a station's platforms inside them. Over an
  underground line the lots stand as they would where it is roofed over; where it comes up -- less than a tunnel's headroom
  and roof, 6.5 m, below the ground -- they keep off it out to a ground line's walls (`DreamCity::Transit::OpenStretches`).
  No street a fill lays crosses its cutting, too shallow for a bridge over its trains; where it has come up onto the
  ground, the fill's streets cross it at level crossings, as a ground line's. A landmark stands
  where it is put and takes the deck's height over it as its `lot.clearance`.

| Code | | |
| --- | --- | --- |
| `DCT5701` | Warning | a station's platforms would run off its open line's end: it stands half a platform in |
| `DCT5702` | Warning | two stations on a line stand closer than a platform's length |
| `DCT5703` | Warning | a station is asked for more than 50 m from its line |
| `DCT5704` | Warning | a line is shorter than a platform of its class: its stations stand at its middle |
| `DCT5705` | Warning | a road crosses a station's platforms on the ground: move the station or the road |
| `DCT5706` | Warning | a bus or tram stop stands by the other kerb of its road than it is drawn by, more than 6 m along its road from where it is drawn, or drawn on no road, beyond its road's sidewalk from there: no round of its line runs by its kerb, or its road runs one way by the other; its road between two junctions is too short for a vehicle to stand where it is drawn; or it is drawn by or in a junction, or off the roads. Said with how far from where it is drawn its vehicle's front stands, by which kerb of which road, and where to draw it to stand there |

## Baked

The bake keeps the transit in the asset (`UDreamCityData::Transit`, data version 10) and draws each raised line standing
on piers (`BakeRails`, `DreamCityViaducts.h`):

- its deck, a slab whose top is the line, with its edges and its underside, closed at an open line's ends -- `Viaduct`,
  as a raised road's slab;
- each track's bed, 3 m wide and 25 cm high (`Trackbed`), and its two rails at its gauge, their tops 40 cm above the
  deck (`Rail`);
- each station's two platforms, one either side of the deck, from 1.6 m out of the outer tracks' middles for
  `PlatformWidth`, `Platform` long and 1.1 m above the deck (`Sidewalk`, their sides `Viaduct`);
- a pier down to the ground at most every `Piers` along it, kept off the lanes of a ground road under it where it can, as
  a raised road's (`PlaceRailPiers`).

A line on the ground has no deck and no piers: its tracks' beds lie on the ground and its rails on them, and either side a
wall 1.2 m high and 20 cm thick outside its platforms' reach, closed at each end (`Viaduct`); across a road, at a level
crossing, the beds and the walls stop and the rails lie flush in the road. A station's platforms stand on the ground.

An underground line has no deck and no piers: its tracks lie on the floor of a tunnel (`Tunnel`, as a sunken road's), the
floor at the line, a wall along either side half its `Width` out and a roof over it a sunken road's headroom up, 5.5 m,
closed at an open line's ends, and a lamp along the middle of its roof every 6 m (`Lamp`). Round each station's platforms
the tunnel widens into a hall out to their outer edges, a wall across where the hall meets the tunnel; the platforms are
drawn as a raised line's.

Where an underground line comes up, its tunnel ends in a portal over the mouth, from the roof up to the ground, as a sunken
road's does; on from it a cutting: its floor, a wall along either side 50 cm thick up to the ground beside it, its coping out
to where the ground is cut, and a railing along it where it drops more than a metre to the line, the ground drawn without it
(`OpenCuts`). Where it has reached the ground, a ground line's walls; closed at an open line's end only below the ground.

`surfaces { Trackbed = "..."; Rail = "..."; }` gives them the city's own materials; the plugin's are
`/DreamCity/Materials/Streets/MI_Trackbed` and `MI_Rail`.

## Moving a station by hand

Select the city in the editor, and each of its stations is a handle over its middle; with **Show Traffic** on, the lines'
tracks and the stations' platforms are drawn over it too, the stations named. Pick a handle with a click and drag it with
the move tool. It stays on its line, where the drag comes nearest; let go, and the station is moved by hand: its share of
its line, by its identity, kept in the city's overrides (`FDreamCityStationOverride`, `Overrides.md`), in one transaction,
and the city is made again once. One undo puts it back.

The share is of the line as it is drawn now: redraw the line, and the station stands as far along it as before. A station
moved by hand stands there whatever its `At` or `Near` says -- put there before the city is laid out, so that what is laid
with it, its stairs, goes with it -- its platforms still held on an open line's ends; one the city
no longer has is said (`DCT6004`) and kept. Clearing the override gives the station back to its text.

## Trains

Add a **Dream City Trains** component (`UDreamCityTrainsComponent`, `DreamCityTraffic`) to a city's actor, or to any actor
with `City` set. In a game, every line has its trains at once.

They run by a timetable (`FDreamCityTrainLine`, `DreamCityTrains.h`): where each is is a function of the time alone, the
same in a test as in a game and for the same seed every time. On a loop they go round, a way on each track (one way on a
single-track loop); on an open line they go to its end and back, back on the other track, a single track having one train.
They stand at every station -- the train's middle at the station's -- and at the ends of an open line for `Dwell`, and
between go at their class's speed, speeding up and slowing down by `Acceleration` and `Braking`. A line has as many as
its round and `Headway` ask, evenly spaced, starting where the seed puts them.

| | |
| --- | --- |
| `CarMesh` | a car, its front along +X, its wheels on the bottom of its bounds, its length its bounds'; with none, a box the size of a railcar |
| `Cars`, `CarGap` | how many cars a train has, and the gap between two (4, 1 m) |
| `Headway`, `Dwell` | about how long between one train and the next, and how long one stands at a station (240 s, 25 s) |
| `Acceleration`, `Braking` | cm/s² (100, 100) |
| `Seed` | with the city's seed, where in their rounds the trains start |
| `bActors`, `ActorRadius`, `MaxActors` | whether cars near the players are actors; within `ActorRadius` of a player, at most `MaxActors`, the nearest (on, 150 m, 40) |

Far off a car is an instance of its mesh. Near a player it is an actor (`ADreamCityTrainCar`) that collides: moved along its
track, it pushes what it meets and is not pushed. `SetTime` puts the trains where the timetable has them at a moment;
`SetViewers` keeps the cars near given points of view instead of the players'.

A line's trains -- or every train -- can have a behaviour, a StateTree each runs, hearing it come to stations and leave
them, holding it at one, passing one by, slowing it or stopping it where it is (`Behaviour.md`). A train so told goes by its
timetable later -- or, passing a station by, earlier -- and keeps its distance from a later train ahead of it; told nothing,
it is on its timetable to the instant. `GetDelay` says how late a train is.

At a level crossing the trains close the road: from `CrossingWarning` (20 s) before a train reaches it at its line's speed
-- 30 m short of it at the least -- until its tail is 3 m past (`DreamCity::Transit::CrossingClosed`, `IsCrossingClosed`). A
gate stands on each side of the road, at the kerb a metre and a half outside the walls, its red boom up or, while the
crossing is closed, down across the lanes coming up to it, and over it two red lamps facing them that flash by turns
while it is closed. The traffic of the same city (`Traffic.md`) holds the road's
lanes a metre short of the walls while it is closed; what is past that line when it closes goes on over.

### Standing still

With `bStatic` set the trains stand still: only those `StandAt` names (`FDreamCityTrainStand`), each at the station of the
city of its `Station` name -- of the line named `Line`, or the first line with a station so named -- on its `Track` (0 to the
right of the line as it is drawn, 1 to the left; a single track's is 0), its middle at the station's as the timetable stops
it, facing the way trains go on that track. One the city has no station for is warned of (`DCL1018`, in the log and as it is
edited) and passed by. Standing, none of them moves, their behaviours do not run, no level crossing closes and nobody boards
(`Board` says no); their cars near the players are actors that collide as ever. The clock runs on: `SetStatic(false)` (or
`true`) makes the trains again as they are next ticked, set going on their timetable where it has them at the clock's time.
It is a setting, not kept over a save: a save made while they stand keeps nobody on them.

## Stations' stairs

A line whose class names `Stairs = StationStair` -- `class StationStair { Width = 2.4m; Sidewalk = 0m; Foot = true; }` in the
network -- has a stair from each platform of each station down to a sidewalk (`DreamCity::StationStairs`,
`DreamCityStationStairs.h`):

- On a raised line it leaves the platform 30 cm in from its outer edge, a little way in from its end, crosses out 30 cm beyond
  it, and runs along the line, level as far as it must -- 60 m from the platform's end at most -- then down, 2 m for each
  metre it climbs, onto the middle of a sidewalk: the first one each way along the line with room behind it for the flight,
  within 120 m of the platforms -- of a street crossing the line, or of one running under it -- or under the platforms,
  on the far side of a street crossing under them, come down to from beyond it. Out of the ground the line
  keeps open it passes only over streets, and below 2.5 m never over a carriageway; where it has no such way beside the
  platform it is moved out a metre at a time, ten at most.
- On a line on the ground it runs on from the platform's end along the platform's middle, between the line's walls, to the
  sidewalk of the street crossing it there, at the level crossing.
- Under the ground it is an entrance: from a landing half a metre behind the street line of a street within 120 m of the
  station, back to its own line its width behind the street line, down along the street 2 m for each metre to the
  platform's level, then on under the ground, level, through the hall's wall onto the platform -- the wall open there. It
  opens to the sky only where no street lies, keeps to its own side of the line, clear of the line's tunnel and of the
  other entrances, and is drawn as any sunken way on foot is: open between walls where it is shallow, in steps, then a
  tunnel with its lamps; the lots keep off where it is open.
- A side with nowhere to come down to has none, nor does a line that passes through buildings.

The stairs are laid with the city's roads after its streets are settled, a layer above everything else -- an entrance a layer
below it -- so they are drawn
as any raised way on foot is -- deck, parapets, piers, steps -- and meet nothing but the sidewalks they come down to and the
platforms; a station moved by hand takes its stairs with it. Each platform a stair reaches is walked along as a deck is
(`FDreamCityLayout::Platforms`), half a metre either side of its middle, and the stair steps onto it.

## Stations' escalators

A raised line whose class names `Escalator = StationEscalator` as well as its `Stairs` -- `class StationEscalator { Width =
1.2m; Sidewalk = 0m; Foot = true; Piers = 12m; Moving = 0.5; Profile = Escalator; }` -- has an escalator beside each of its
stations' stairs, outside it, 30 cm off (`DreamCity::EscalatorGap`, `FDreamCityStationStair::bEscalator`). The stair and
the escalator are looked for room for as one flight as wide as both and the gap between; the escalator leaves the platform
beside the stair's way off it, behind it by half of each and the gap, out past the stair's line to its own, level along
it to the top of the stair's flight, and down beside the stair onto the same sidewalk. The two never meet.

An underground line's entrance is looked for room for the same way, as one flight as wide as its stair, its escalator and the
gap: the stair on the street's side of it, as it would be alone, the escalator behind it. The escalator has its own landing
beside the stair's and runs down beside the stair's flight to the platforms' level; the stair runs on past its foot, level,
as far as the flight is wide and a metre more, before it turns for the platforms, so that its way on leaves clear of the
escalator's foot. Here too the two never meet -- a junction between them would need more of either than the gap leaves: an
end of the escalator steps onto the stair beside it as any way on foot that ends in nothing steps onto the walk beside it
([Roads.md](Roads.md)), so people coming up from the platforms walk from the stair's way on onto the escalator, ride it
up and step across onto the stair's landing, and walk the stair down. It is laid below everything else, as the stair is. A line on the ground has none: its stairs run on from its platforms' ends,
level with the street.

`Moving` is how fast a class's ways carry people up them, m/s, whichever way they are drawn; a class that moves says
`Foot = true` too (`DCT2006`). An escalator is built as any raised way on foot is -- deck, piers, steps -- but for its
sides: no parapet stands along it, its profile dresses them -- the library's `Escalator` (`grammars/Streets.dcg`) a glass
balustrade either side, the street kit's `Balustrade`.
Baked, it is walked as one walkway of kind `Escalator` (`FDreamCityWalkway::Moving`, cm/s, signed: its Start to its End
when above 0): a way is looked for along it only the way it moves, at `FDreamCityWalkGraph::EscalatorCost` of its length,
so people going up ride it and people going down walk the stair. Someone on it stands, carried at its speed on their side
of it: `FDreamCityCrowdSim::IsRiding`, and `WalkingSpeedOf` is 0 for their feet.

## Stations' lifts

A line whose class says `Lift = true` as well as naming its `Stairs` has a lift by each of its stations' stairs
(`FDreamCityStationStair::bLift`, `FDreamCityLift`, `FDreamCityLayout::Lifts`). A raised station's is outermost: a bridge as
wide as the stair, 30 cm outside the escalator -- or the stair -- (`DreamCity::LiftGap`), leaves the platform behind the
escalator's way off it and runs level along the line to a glass shaft 2.2 m square (`LiftSize`) standing on the sidewalk
where the flight comes down; the stair, the escalator and the bridge are looked for room for as one flight as wide as all
three and the gaps between, the shaft's footprint on a sidewalk too. An underground entrance's is a glass kiosk on the
sidewalk by the stair's landing, against the street line, before the flight, its door facing the kerb; from the bottom of
its shaft a passage runs along the street under the sidewalk to abreast of the stair's foot, then across to it -- never
alongside a flight, which it would be fused onto -- kept clear of the line's tunnel; an entrance whose sidewalk has no room
for the kiosk has none. A line on the ground has none: its stairs are level with the street.

Baked (`DreamCity::BakeLifts`), a raised station's shaft is glass from the street to 3 m over the bridge (`LiftHeadroom`),
a post at each corner and a roof; an underground one's kiosk is glass 3 m high, roofed, its shaft walled down through the
ground to over the passage's ceiling. The glass is a surface of the kind `LiftGlass` (`MI_LiftGlass`): the street kit's
`Pane`, pale by day and dark at night, nothing lit behind it as a bridge's glazing is. Each lift is one walkway of kind `Lift`, from the sidewalk by its door -- the street's,
parted there, never a way on foot's -- in at the door, up or down the middle of the shaft, and out at its way's end:
walked either way, at `EscalatorCost` of its length and `LiftWait` (15 m) more, so people take it where it saves a long way
round, not before the stair or the escalator beside it. Someone in it stands, carried at `LiftSpeed` (1.5 m/s). A lift is
nobody's nearest way (`FindNearest`, `EdgesNear`): it is stepped into at its door. One with no way's end at its shaft, or
no sidewalk by its door, is said and left out (`DCT5504`).

## Stations' halls

A raised line whose class names `Hall = StationHall` -- a grammar an import holds, the library's in
`grammars/Stations.dcg` -- has a hall on the ground under each of its stations (`DreamCity::StationHalls`,
`DreamCityStationHalls.h`): the station's length, out to its platforms' outer edges either side, less the roads drawn on the
ground there, their sidewalks and 1 m more (`HallStreetGap`); each piece of 40 m² or more is a landmark under the line,
named `hall <line> <station> <k>` along it, drawn by the class's grammar. It stands up to the underside of the line's deck
less 50 cm (`HallUnderDeck`): its `lot.height`. A station over an avenue has a hall either side of it. The library's
`StationHall`, of the transit kit (`kits/Transit.dck`), fronts it round with a tower's ground floor fronts, the concourse's
windows over them where it is tall enough, an aluminium fascia and a flat roof; and behind each front facing a street, 4 m in,
a row of fare gates across the middle of it -- four ways through between five cabinets, each way's flap sliding shut a
moment after someone goes through (`Interaction.md`), each way a `point("gate")` 60 cm wide. A front too narrow for the row
and 2 m more, or a hall less than 7 m deep, has none.

What a station keeps for the game and the city's people (`FDreamCityStation`): `HallLots`, the lots of its halls that stand,
in their order along the line (`DreamCity::StationHallLots`); `Exits`, a way out for each of its stairs, escalators and lifts
(`FDreamCityStationExit`, `DreamCity::StationExits`) -- its `Kind`, the `Side` of the line whose platform it leaves, `Top`
where it leaves the platform, `Ground` where it lands on the street, a lift's door there, and `Facing` the way off it onto
the street; and `Gates`, its fare gates (`FDreamCityStationGate`, `DreamCity::StationGates`), the points tagged `gate` on its
hall lots when baked -- where each way through stands on the floor, the way through it, out of the hall, and how wide it is,
the point's `Size`, 60 cm (`GateWidth`) where it gives none (`DreamCity.Transit.Stations.*`).

## People going by train

Every station has a way up from the street on each side of its line (`FDreamCityPlaces::StationAccess`): where its stairs come
up to the platform, the way along it nearest its middle (`bOnPlatform`); else the walkway on the ground nearest the foot of
its platform, within 40 m in plan. Each is found by the use `Station` and the tag `station` as any place is (`Agents.md`,
Places), and the crowd walks to one on a platform up its stairs. Someone of the crowd come to one, sent there by the hour (`Trips`, `Station`), is handed to the trains
(`Board`): up the stairs (`ClimbTime`, 20 s) to the platform of the track whose trains go to the station drawn for them the
shorter way -- round a loop, or towards it on an open line -- where they wait; onto the first train that stands there on that
track; off at their station, and down to the street on that train's side, back to their crowd (`IDreamCityRiders`), going on
somewhere else. Nobody comes in `MaxWait` (15 min): they go back down where they are. Those on platforms and in cars within
`RiderRadius` (200 m) of a player are drawn as their crowd draws them, standing along the platform facing the track, or in
their car (`GetPassengers`, `NumPassengers`). Where the stairs are built, one who has walked up to the platform waits there --
for the trains beside it round a loop or on a single track; on an open line, one whose trains go the other way crosses to the
other platform out of sight -- and one who gets off is handed back on the platform at once, to walk down. Without stairs the
climb is out of sight, and nobody is drawn on it.

## Buses and trams

A bus or tram line runs along the roads, from stop to stop and on from its last stop to its first, in the same `transit`
block:

```text
transit {
    bus Loop {
        Title = "01";
        Vehicles = 3;
        Stop = BusStop;
        stop Westside = (12m, 100m);
        stop Southside = (100m, 12m);
        stop Eastside { At = (188m, 100m); Title = "East Gate"; }
    }
    tram Toden { stop Minowa = (40m, 0m); stop Waseda = (900m, 0m); }
}
```

`Title` is what its stops and vehicles show (its name unless it says), `Vehicles` how many run it (2), `Stop` the street
profile each of its stops is dressed with (none unless it says), `StopBox` how long a box is hatched in yellow on the lane
where its vehicles stand at each stop, 5 m at the least (none unless it says: [Roads.md](Roads.md#hatched-zones----dreamcityhatching)),
and each `stop Name = (x, y)` a stop, in the order they are
run, two or more -- or `stop Name { At = (x, y); Title = "..."; }`, what the timetables at the line's stops call it, its
name unless it says (`FDreamCityLineStop::Title`; [Grammar.md](Grammar.md), the library's `BusStop`). The order says which way round a line goes: round a loop with its stops drawn by its outer kerb, where
traffic keeps right, that is clockwise -- the lanes by that kerb run so -- and listed the other way round its vehicles take
the shortest way they can to each next stop, through side streets if they must. A line's name is one of the transit's: two lines of a name are an error.

**Laid out** (`DreamCity::Lines::PlanLines`, `DreamCityLines.h`), after the traffic: each stop stands by the lane by the kerb
-- a bus lane, where its road has one -- of the road it is drawn on, by the kerb of the side it is drawn on. It is drawn on
a road where it lies on its carriageway or a sidewalk -- within its half width and a sidewalk of its middle -- beside a
lane of it by the kerb, not before that lane's start nor past its end; on two, on the one on the ground, else the one whose
middle is nearer. It stands by that road whatever its line's round, so a line whose stops are drawn on an avenue's
sidewalks keeps to the avenue and turns into no side street for a stop, however much shorter its round would be, and a stop
drawn on a side street's sidewalk stands by the side street
(`DreamCity.Traffic.Lines.AStopDrawnOnARoadStandsByItAndByTheKerbItIsDrawnBy`, `DreamCity.Traffic.Lines.AStopKeepsToItsLinesRoad`).
It stands by the kerb of the side it is drawn on wherever a round of its line runs so, the round the longer for it if it
must be -- a line listed the other way round from its kerbs' lanes goes round again for each stop
(`DreamCity.Traffic.Lines.AStopKeepsTheKerbItIsDrawnByThoughTheRoundBeLonger`) -- and by the other only where none does, or
where its road's traffic runs one way, by the other kerb, said
(`DreamCity.Traffic.Lines.AStopStandsByTheOtherKerbOnlyWhereItsOwnHasNoLaneAndSaysSo`). A stop drawn on no road -- in a
junction, past a lane's end, off the roads -- stands by one of the roads near it, within 30 m, on the ground where one is
near: of the nearest six, each road each way, the one that makes the whole round shortest, each metre its vehicle's front
stands from where it is drawn counting three
(`DreamCity.Traffic.Lines.AStopDrawnOnNoRoadStandsWhereItsVehiclesFrontIsNearest`). A vehicle stands there with its front
abreast of where it is drawn, no nearer its lane's start than 25 m nor its end -- its stop line, where it has one -- than
20 m; on a lane too short for both, with its back 3 m past the lane's start, clear of the crossing there, as far as its
stop line lets it. One standing by the other kerb than it is drawn by, or more than half its stretch (6 m) along its road
from where it is drawn, or drawn on no road and standing beyond its road's sidewalk from there, is said, `DCT5706`: how far
its vehicle's front stands from where it is drawn, in a straight line, and where; by which kerb -- north, east, south or
west -- of which road, named as `DCT5209` names a road (Roads.md); why -- drawn on no road, drawn by a kerb no round runs by
or no lane, its road between two junctions shorter than the 45 m those want, or it drawn within 25 m of its lane's start,
within 20 m of its end, or past it in the junction there -- and where to draw it: on the sidewalk of the road and the side
it stands by, about where its front stands, or on a longer stretch. Drawn there, it stands there and nothing is said
(`DreamCity.Traffic.Lines.AStopStandingFarFromWhereItIsDrawnIsSaid`). People wait for it
on the sidewalk beside its doors, 1.2 m in from the kerb or halfway across a narrower sidewalk. The way from each stop to the
next is the shortest along the lanes and through the junctions: a bus moves over to the lane beside its own where it must --
to turn across, from the innermost lane -- on a lane 40 m long or more, each move counting as 15 m further, and only going on:
moved over and back again it is no nearer the lane's start than where it moved over, so from a stop to one behind it on the
same lane it goes on round, never back along the lane
(`DreamCity.Traffic.Lines.FromItsLastStopALineGoesRoundTheBlockNeverBackAlongTheLane`); a tram never
moves over, and keeps to the lanes its rails are laid along. Each line's stops (`FDreamCityLineStop`: its lane, how far
along it, where people wait) and the way from each to the next (`FDreamCityLineLeg`: the tracks taken, numbered as the lane
graph numbers them) are baked with the traffic (`FDreamCityTraffic::Lines`). A stop near no road is said, `DCT5510`, and
left out; a line with fewer than two stops left, or no way from one of them to the next, is said, `DCT5511`, and left out.

**Run.** The traffic runs each line with the vehicles of its role, there from the start, spread round it, standing at each
stop in turn and going on to the next ([Traffic.md](Traffic.md#using-it), Buses and trams). Someone of the crowd sent to a
stop (the tag `stop`, as in `Trips`) waits there, standing, up to `LineWait` (15 min) for a bus or tram of a line that stops
there; gets on the first that stands there with room aboard, to another stop of its line drawn for them; and is back on the
sidewalk there as it comes to it, going on somewhere else. Nobody comes in time: they go on on foot.

**A tram's rails.** Along every lane and every way through a junction a tram line's way takes, once however many lines take
it, the bake lays its rails in the road: one 71.75 cm either side of the lane's middle, a gauge of 1.435 m, each a strip 7 cm
wide 2.5 cm over the carriageway as it lies, across a slope as well as along it, in the plugin's rail (`MI_Rail`,
`DreamCity::Lines::AddTramRails`). A bus line lays none.

**Its stops.** Each stop is a place people go to, tagged `stop`, where they wait, facing the road; its identity the stop's,
`H(Station, city, "stop", line, name)`. Where its line names a profile, `Stop = BusStop`, each of its stops is dressed with it
on the stretch of sidewalk it takes: from the street line to the kerb, 12 m long, ending abreast of where a vehicle's front
stands (`DreamCity::StopPiece`, `DreamCityStreetProfiles.h`); and of what the road's own profile stands there, a city's
table leaves out what its `Stop` zone keeps off, an anchor kept all the same -- the library's tables keep the street's lamps
where they were laid, and a tree, a bench and a bin -- and the built-in table keeps nothing: a lamp, a tree, a bench and what
stands with each are left out as the city settles its dressing (`City.md`, Settling). A stop takes no lamp away but the one in front of its
shelter's opening, and that one only where the shelter has no room else: the shelter slides along the kerb, 4 m either way,
to where no lamp stands on its way on board -- from its open side to half a metre past the kerb -- and where the lamps stand
too close for that, stands where one alone does, the nearest such place, and that one is left out, said (`Grammar.md`, the
library's bus stop; `DreamCity.Library.Stops.AShelterSlidesClearOfTheLampsOnTheKerbOrTakesTheOneInItsWay`). A name a city's imports hold no
street profile of is an error. The library's `BusStop` stands a sign on its pole by the kerb a little behind where a
vehicle's front stands, the line's title written on both faces of its plate, and on a sidewalk 4 m wide or more a shelter
by the kerb, in the zone the street's furniture stands in, as New York sites one: open to the road 1.07 m back from the
kerb, its back to the walk, which runs behind it 1.5 m clear at the least -- the stop's own walk, the boulevards' giving way
to it where a stop stands (`Grammar.md`, Walks, Name plates; `Kits.md`). A sidewalk narrower than 4 m has the sign alone.

## Not yet

- A line keeps its level as drawn: a line on the ground does not go down into a tunnel, nor up onto a deck. The crowd does
  not wait at a closed crossing.
- Where a class names no stairs, the way up is a place on the walkway, and climbing it takes a while.
