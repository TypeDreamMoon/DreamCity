# Traffic

What drives a city's streets at run time, from what its asset keeps of them (`Roads.md`, What moves along the streets):
vehicles moved along its lanes a fixed step at a time, through junctions run by lights, round the players. Two modules:
`DreamCityAgents`, what traffic and people share, and `DreamCityTraffic`, the vehicles.

## Using it

Add a **Dream City Traffic** component (`UDreamCityTrafficComponent`) to a city's actor -- its `City` is then the actor's
-- or to any actor with `City` set to a baked city. In a game, or in Play In Editor, the city's lanes fill with traffic
round the players at once, and keep it as they move.

| | |
| --- | --- |
| `Vehicles` | the kinds of vehicle, each a static mesh, its front along +X, and a weight for how often it comes. A kind's size is its mesh's, its wheels on the bottom of its bounds. With none, boxes the size of a car |
| `MaxVehicles`, `Density` | at most this many at once, as many as `Density` asks of the lanes round the players: vehicles to a kilometre of lane (250, 12) |
| `SpawnRadius`, `MinSpawnDistance`, `DespawnRadius`, `ViewDistance` | new vehicles come between `MinSpawnDistance` and `SpawnRadius` of a player where no player sees them, and go beyond `DespawnRadius` of every player where none does; a player sees a vehicle out to `ViewDistance` (300 m, 60 m, 360 m, 400 m) |
| `SpeedLimits` | a road's limit, km/h, by its class's rank: the first for rank 0 and 1, the next for 2, and so on, the last for every rank beyond (30, 30, 40, 50, 60) |
| `Green`, `Yellow`, `AllRed` | how long each road into a junction with lights has green and then yellow, and how long all wait between one road and the next (15 s, 3 s, 2 s) |
| `Seed` | with the city's seed, what the traffic's randomness is drawn from |
| `StepRate` | steps a second (30) |

`SetViewers` keeps the traffic round given points of view instead of the players' -- a camera with no player, a test.
`Restart` throws it away; it is made again, filled at once, on the next tick, as it is when the city is baked again.

## The graphs

`DreamCity::Agents::GraphsOf(City)` makes a city's graphs the first time they are asked for at its revision and shares
them after (`DreamCityAgents.h`).

- **The lane graph** (`FDreamCityLaneGraph`): every lane is a track, then every movement through a junction, from the
  end of one lane to the start of the next, its way across bending as `PathOf` draws it. A lane goes on to its movements,
  a movement to the lane it joins. Each track is measured along; a lane knows where it stops for the junction it reaches,
  the junctions it leaves and reaches, the lanes beside it, and whether it comes in or leaves through the boundary.
- **The walk graph** (`FDreamCityWalkGraph`): the walk nodes, and an edge for each walkway, walked either way, in pieces
  of what is joined.

Both find the nearest lane or walkway to a point -- in three dimensions, so a road raised over another is told from it --
the tracks near a point, and the shortest way from one track or walk node to another; the same every time, ties going to
the smaller index.

## Driving

`FDreamCityVehicleSim` (`DreamCityVehicleSim.h`) is the traffic as numbers: each vehicle a place on a track -- its front,
how far along -- and a speed. It draws nothing, collides with nothing and loads nothing, so it runs the same in a test as
in a game. Each step:

- **The lights.** A junction where three roads or more come in is run by lights, one road in at a time, each in turn
  green, yellow, then red for all while the junction clears; each junction starts its cycle somewhere of its own.
- **Following.** Every vehicle's acceleration is the intelligent driver model's, from where everything was at the step's
  start: what is ahead -- the vehicle in front on its lane, the back of one still coming off it into the junction,
  whoever is first onto the lane its movement joins -- the speed it likes, a share either side of its road's limit, and
  the turn it will take at the lane's end, slowed for in time. It stops at a stop line for a red light, for a yellow one
  it can stop for, and where the lane its movement joins has no room for it; and at the end of a lane that leads nowhere.
  It never closes to less than 30 cm behind what it follows, however a step falls.
- **The way on.** A vehicle coming onto a lane chooses the movement it will take at its end: straight on four times as
  often as a turn, back the way it came only at a dead end, and a lane that leads nowhere hardly ever.
- **Coming and going.** A vehicle driving off the end of a lane through the boundary is gone; so is one beyond
  `DespawnRadius` of every player, or stood still a minute, where none sees it. New ones come, two a step at most, onto
  lanes round the players, where none sees them, never within `MinSpawnDistance`, with room on the lane. When the
  traffic is first made, or made again, the lanes fill at once, seen or not.

The same seed and the same players make the same traffic: everything is done in slot order, from one random stream.

## Drawing

Each kind is drawn with instances of its mesh, one instance a vehicle for as long as it lives; one whose vehicle went is
hidden and kept for the next. A vehicle is drawn between where it was a step ago and where it is, so it moves smoothly
however the frames fall against the steps; it faces from its back to its front, round a bend as it takes it.

## Not yet

- Vehicles near the players as actors that can be hit, and as bodies in the physics scene when hit or driven: the tiers
  are there (`DreamCity::Agents::AssignTiers`), the actors are not.
- Lane changes, parked cars, people walking, rail.
