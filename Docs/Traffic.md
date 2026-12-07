# Traffic

What drives a city's streets at run time, from what its asset keeps of them (`Roads.md`, What moves along the streets):
vehicles moved along its lanes a fixed step at a time, through junctions run by lights, round the players. Two modules:
`DreamCityAgents`, what traffic and people share, and `DreamCityTraffic`, the vehicles; and a third for wheeled vehicles of
the engine's, `DreamCityTrafficChaos` (below), which needs the Chaos Vehicles plugin. The people on the walkways are
`Crowd.md`'s, and the trains on the rail lines `Transit.md`'s. Which way a vehicle turns at a junction a game can answer
for it, and the traffic runs on the world's city clock and tells what happens to its vehicles (`Agents.md`). A type of
vehicle -- or the traffic -- can have a behaviour, a StateTree each of its vehicles runs: which way it turns, how it
drives, when it stops or leaves (`Behaviour.md`).

## Using it

Add a **Dream City Traffic** component (`UDreamCityTrafficComponent`) to a city's actor -- its `City` is then the actor's
-- or to any actor with `City` set to a baked city. In a game, or in Play In Editor, the city's lanes fill with traffic
round the players at once, and keep it as they move.

| | |
| --- | --- |
| `Vehicles` | the kinds of vehicle, each a static mesh, its front along +X, a weight for how often it comes, the actor it is near the players (below), and its `Role`: a car, or a bus or a tram that runs the city's lines (below). A kind's size is its mesh's, its wheels on the bottom of its bounds. With none, boxes the size of a car |
| `Paints` | the palette vehicles are painted from, unless a kind has its own; a kind's `Paint` says whether it is painted from one or keeps its livery, and its `Look` whether it carries a look at all (Paint and lights) |
| `StopDwell`, `LineCapacity`, `BoardTime` | how long a bus or tram stands at each of its stops; how many ride one at most; how long it stands on for someone getting on after it would have gone (20 s, 40, 2 s) |
| `MaxVehicles`, `Density` | at most this many at once, as many as `Density` asks of the lanes round the players: vehicles to a kilometre of lane (250, 12) |
| `SpawnRadius`, `MinSpawnDistance`, `DespawnRadius`, `ViewDistance` | new vehicles come between `MinSpawnDistance` and `SpawnRadius` of a player where no player sees them, and go beyond `DespawnRadius` of every player where none does; a player sees a vehicle out to `ViewDistance` (300 m, 60 m, 360 m, 400 m) |
| `SpeedLimits` | a road's limit, km/h, by its class's rank: the first for rank 0 and 1, the next for 2, and so on, the last for every rank beyond (30, 30, 40, 50, 60) |
| `Green`, `Yellow`, `AllRed` | how long each road into a junction with lights has green and then yellow, and how long all wait between one road and the next (15 s, 3 s, 2 s) |
| `YieldTime` | merging onto a freeway, how long after it whoever on the freeway would reach the join still has the way (3 s) |
| `YieldPatience` | where no lights stand, how long one waits at its line before those with the way over it let it go (12 s) |
| `bSignalLamps`, `SignalLamp`, `GreenLamp`, `YellowLamp`, `RedLamp`, `SignalLampSpacing` | whether the city's traffic lights' lamps are lit as their lights change, what a lamp lit is drawn with, in what for each colour, and how far apart a head's lamps are (on, the street kit's disc, the plugin's lit materials, 32 cm: below) |
| `Seed` | with the city's seed, what the traffic's randomness is drawn from |
| `StepRate` | steps a second (30); at most four a frame, what is left over dropped: below a quarter as many frames a second (7.5) the traffic loses time, going slower than the world -- as do a crowd at its own `StepRate` and the trains, but not the world's stimuli, which so run out sooner beside them |
| `bActors`, `ActorRadius`, `MaxActors`, `PhysicsRadius`, `MaxBodies` | whether vehicles near the players are actors; within `ActorRadius` of a player at most `MaxActors` are, the nearest, and within `PhysicsRadius` at most `MaxBodies` of those are bodies in the physics scene (on, 120 m, 40, 25 m, 12) |
| `LoseDistance`, `RejoinTime` | a body further off its way than this has lost it; one that lost it takes up its lane again once it has stood still this long (3 m, 3 s) |
| `ParkedShare`, `MaxParkedActors` | the share of the city's parking spots a car stands parked in, and how many parked cars within `ActorRadius` of a player are actors at most, the nearest (0.6, 30) |
| `SpawnsPerStep`, `StuckTime` | new vehicles a step at most; a vehicle stood still this long where no player sees it is taken away (2, 60 s) |
| `TurnSpeed`, `UTurnSpeed` | how fast vehicles take a turn through a junction, and turn back at a dead end (25.2 km/h, 10.8 km/h) |
| `Acceleration`, `ComfortableBraking`, `MaxBraking` | how fast a vehicle speeds up with nothing in its way, how hard it brakes when it means to, and at most (2 m/s², 3 m/s², 9 m/s²) |
| `MinGap`, `Headway`, `SpeedSpread` | the gap kept standing behind the vehicle ahead and the time kept behind it moving; how much faster or slower than the limit drivers like to go (2 m, 1.4 s, 10%) |
| `bChangeLanes`, `LaneChangeTime`, `ChangeCooldown`, `SignalLead`, `ChangeGain`, `Politeness`, `SafeBraking`, `KerbBias`, `NoChangeBeforeEnd` | lane changes, below (on, 3 s, 5 s, 1 s, 0.2 m/s², 0.3, 4 m/s², 0.3 m/s², 30 m) |
| `HitTime`, `SideReach` | how long a vehicle hit by something moving stays a body; a player this near a vehicle's side has it made one (10 s, 3 m) |
| `SteerLookAhead`, `MinSteerLookAhead`, `ThrottleResponse`, `ThrottleBuildUp` | how a body drives itself along its lane: the point it steers for, ahead in time but no nearer than a distance, and how its throttle answers how far off its speed it is and for how long (0.6 s, 4.5 m, 0.003, 0.001) |
| `UnparkSpeed` | what comes up against a parked car faster than this makes it a body (1 m/s) |
| `CrashSpeed`, `CrashTime` | how fast a vehicle near the players comes together with another, or with what does not move, across where they touch, for it to be a crash, and how long after the two crash again (6 m/s, 2 s; Life.md, Reactions) |
| `SlowReach`, `SlowSpeed` | the lanes this near a stimulus that scares go no faster than this till it is over (40 m, 20 km/h; Life.md, Reactions) |

Changed in the details panel -- in Play In Editor too, on the component the game is running -- what only says how the
vehicles there drive, change lanes and come and go, or what is near the players, is taken on at once by the traffic
running; the vehicles, their seed, the step rate, the speed limits, the lights' times and the speeds through junctions
make it again, filled at once, on the next tick.

`SetViewers` keeps the traffic round given points of view instead of the players' -- a camera with no player, a test.
`Restart` throws it away; it is made again, filled at once, on the next tick, as it is when the city is baked again.
`SetOtherObstacles` gives it something else in its lanes to stop behind, until told again -- a Dream City Crowd on the same
actor gives it the people on its crossings, and anyone down in a lane; `GetMovers` lists its vehicles that are actors, and
those it let go of or a player took, with where each stands, its size and how fast it goes -- told the world's agents as their
movers each frame (`Agents.md`, In the way). What the world's agents say stands in the way is in its lanes too: each lane a
blocker lies across, within half a lane of its middle, as long as it lies along it, still -- a lamp knocked over onto the road. Where a rail line on the ground crosses a
road, the Dream City Trains of the same city close it: the traffic stops a metre short of the walls until it opens
(`Transit.md`, Trains).

Of the vehicles it makes, the traffic sends `TripShare` somewhere (0.5): where a passer-by's routine at the hour takes them
(`Life.md`, Routines) -- to work in the morning, home in the evening, the shops between -- from
`MinTripDistance` to `TripDistance` away (100 m, 1.5 km), by the shortest way; come there, a vehicle parks in a free spot within
`ParkReach` (60 m) -- where no player is within `ActorRadius` at once, gone from the road; near a player in a spot by a lane of
its way, as below -- else drives on until no player sees it, and goes (`Agents.md`, Places); out of the active areas it looks
for no spot, but drives on and goes (`Agents.md`, Active areas).

`DensityRules` say how many vehicles come where and when, and of what types (`Agents.md`, Where and when); with
`bLifeDensity` (on) the tide of the city's routines by the hour on top (`DreamCity::Life::TideAt`). Its parking spots are taken
by the hour as the lots beside them are used (`bLifeParking`, on; `Life.md`, Traffic), else `ParkedShare` (0.6) of them.

**Parking where a player sees it.** Each spot is by the lane beside it going its way. A vehicle parking in one near a player
(`ParkVehicle`, or come where it was going) signals to the kerb, pulls over beside the spot and slides into it over `SlideTime`
(3 s), a parked car in its own paint from then on; one leaving a spot near a player (`LeaveSpot`, or its spot dealt away by
the hour) waits until the lane beside it has room -- none alongside, whoever comes behind able to stop short of it -- then
slides out beside its lane over as long, signalling away from the kerb, the lane's traffic stopping behind it as it does,
and is on the road again, pulled over, going back into its lane once whoever comes behind has room. Where no player is near, cars come and go from the spots at once.
Hit while it slides, a car is let go of as any parked car is.

**Buses and trams.** The city's lines (`Transit.md`, Buses and trams) are run by the types whose `Role` is `Bus` or `Tram`,
each line taking those of its role in turn, whatever their weight; a line with none of its role runs boxes, 11 m long for a
bus and 16 m for a tram. When the traffic is made, each line's vehicles (its `Vehicles`) are there at once, spread evenly
round it from its first stop, each on its way to the next stop along the way the line was laid out (`SetWay`): through the
junctions as the way goes, moving over to the lane beside where it says -- waiting short of the lane's end for room rather
than go on without, and asking as much of the car it pulls in ahead of as that car can brake -- and never otherwise; a tram
never moves over at all. Each stops with its front where its stop is, as at a stop line (`bStopAtGoal`), stands there
`StopDwell`, and goes on to the next, the last's to the first. They are never taken away however far from the players or
however long they stand (`bStay`) -- the traffic's own orders (`FDreamCityTrafficOrders`, `SetTrafficOrders`), which a
behaviour telling a vehicle how to drive (`SetOrders`, Behaviour.md's Drive) leaves as they are; one that is gone -- knocked out of the traffic -- comes again at the stop it last stood at,
where no player sees it. They run no behaviour and go on no trip; `GetLineVehicles` lists them, by line, with the stop each
last stood at, how long it still stands there and who rides it. Someone of a crowd waiting at a stop gets on what stands
there with room (`Board`), to another stop of its line drawn for them, and is handed back to their crowd there as the vehicle
comes to it (`IDreamCityRiders::TakeBack`); `NumCarried` counts those let off.

## The graphs

`DreamCity::Agents::GraphsOf(City)` makes a city's graphs the first time they are asked for at its revision and shares
them after (`DreamCityAgents.h`).

- **The lane graph** (`FDreamCityLaneGraph`): every lane is a track, then every movement through a junction, from the
  end of one lane to the start of the next, its way across bending as `PathOf` draws it. A lane goes on to its movements,
  a movement to the lane it joins. Each track is measured along; a lane knows where it stops for the junction it reaches,
  the junctions it leaves and reaches, the lanes beside it, and whether it comes in or leaves through the boundary.
- **The walk graph** (`FDreamCityWalkGraph`): the walk nodes, and an edge for each walkway, walked either way, in pieces
  of what is joined. After them, the ways across its open ground: across each lot of a park, a plaza or a square, a way
  from each corner of the sidewalks round it -- the walk node nearest a corner of its outline, within 10 m -- straight to
  a walk node of its own in its middle, as far from its edges as it can be: edges of kind `Open`, 3 m wide, walked,
  routed and found as walkways are. Then the ways over the roads away from their crossings (`GetJaywalks`): along each road with
  lanes and a sidewalk either side, one every 10 m or so, no nearer either end of its sidewalks than 12 m, from the middle
  of the one sidewalk straight over to the other's, down off the kerb and up again, none within 1.2 m of a barrier a
  street profile marks (`point("barrier")`, a guard rail's: `Grammar.md`) -- each an edge of kind `Jaywalk` with
  no walk nodes and no walkway, stepped onto from the middle of a sidewalk and off onto the other, on no route and nearest
  to nothing. Made as the graph is, from what the city keeps: a city baked before has them too.
- **The crossings** (`FDreamCityCrossings`): for each crossing, the junction it is at, the road it crosses -- whose light
  its people wait for where there are lights -- and every track that goes over it, with where along the track and over the
  crossing they meet, and how many of them are lanes. A road's own lanes stop short of its crossings. The ways over the
  roads away from them too, at no junction, over their roads' lanes.

Both find the nearest lane or walkway to a point -- in three dimensions, so a road raised over another is told from it --
the tracks near a point, and the shortest way from one track or walk node to another; the same every time, ties going to
the smaller index.

## Driving

`FDreamCityVehicleSim` (`DreamCityVehicleSim.h`) is the traffic as numbers: each vehicle a place on a track -- its front,
how far along -- and a speed. It draws nothing, collides with nothing and loads nothing, so it runs the same in a test as
in a game. Each step:

- **The lights.** A junction where three roads or more come in is run by lights, one road in at a time, each in turn
  green, yellow, then red for all while the junction clears; each junction starts its cycle somewhere of its own. A
  junction a freeway runs through (`Access = Controlled`, `City.md`) has none, nor one its roads' classes or the `.dct`
  say otherwise of (`Control`, `City.md`, Junctions) -- the rule `DreamCity::JunctionRules` keeps, which the bake reads too
  for the corners it dresses. A roundabout's junctions have none: traffic on its ring is on its way and every road coming
  in gives way (`City.md`, Roundabouts). `LightOf` tells what a road's light shows and for how many seconds more.
- **Junctions without lights.** Where no lights run a junction its rule says how each road comes in -- on its way, giving
  way, or stopping first -- and the first vehicle of a lane holds at its stop line, or where none is drawn the lane's end:
  coming by a stop sign until it has stood there `StopTime` (1 s); for whoever is on a way through the junction that
  crosses its own, or ends on the lane its own ends on -- on where it crosses, within 2.5 m of it, or coming on to it; not
  one past it, nor one that has stood 3 s short of it, held in the junction by a jam --; for whoever comes up to such a way with the way over its own --
  a road on its way over one giving way or stopping, however either turns; of two on their way, the one not turning across
  the other's -- and would be there before it or within `YieldTime` (3 s) after; and, of those with no more way than its
  own, for one that came to wait at its line first -- however it has crept on since -- or is there sooner, or was made
  first. A vehicle from a stop sign that has still to stop comes after; one that has stood at its line 8 s, its turn come,
  goes nowhere for something else -- no room on its way out, a jam past it -- and is waited for no more. Who waits for whom is so an order -- the road,
  then the turn, then who came first -- and nobody waits round in a circle. One that has waited at its line
  `YieldPatience` (12 s) is let go: whoever has the way over it and can still stop comfortably stops at its own line for
  it, and it goes past one with the way standing so -- unless its way out has no room for it: let go, it would go nowhere,
  and the junction would be held for it as long. A stream of traffic never keeps one turning across it, or one on a
  side street, waiting for ever.
- **Following.** Every vehicle's acceleration is the intelligent driver model's, from where everything was at the step's
  start: what is ahead -- the vehicle in front on its lane, the back of one still coming off it into the junction,
  whoever is first onto the lane its movement joins -- the speed it likes, a share either side of its road's limit, and
  the turn it will take at the lane's end, slowed for in time. It stops at a stop line for a red light, for a yellow one
  it can stop for, and where the lane its movement joins has no room for it; and at the end of a lane that leads nowhere.
  Merging onto a freeway it gives way: it waits at the end of its lane for whoever on the freeway would reach where it
  joins before it, or within `YieldTime` (3 s) after -- on the movement carrying the freeway on, or still coming along the
  lane before it -- and goes once nobody would. A freeway's lanes are driven at its class's `Speed`, where it gives one.
  It never closes to less than 30 cm behind what it follows, however a step falls.
- **Crossings kept clear.** No vehicle stops on a crossing, so that people may cross. The traffic is given the crossings'
  places on its tracks (`SetKeepClear`; the Dream City Traffic gives it the city's, `FDreamCityCrossings::KeepClear`,
  whether a crowd walks them or not), each as wide as its crossing and half a metre beyond either edge. A vehicle whose way
  ahead stands, or will -- slower than 5 m/s, where what is ahead of it will have stopped braking from its speed -- too near
  past one for it to get over waits a metre short of it; and it goes into a
  junction only with room for it beyond the one where its way out begins, unless nobody is on the way out. Room is its
  length and `MinGap`, or the whole way out where that is shorter -- a long van onto a short lane between two junctions
  near each other goes on along it when it is empty.
- **The way on.** A vehicle coming onto a lane chooses the movement it will take at its end: straight on four times as
  often as a turn, back the way it came only at a dead end, and a lane that leads nowhere hardly ever.
- **Bus lanes.** A lane for buses alone (`BusLane`, `City.md`) is driven by a bus alone: no car moves over into one, comes
  onto one, or is made on one, and no movement from a lane cars drive leads onto one; a lot's way onto its road is the
  nearest lane cars drive, beside the bus lane (`FindNearest(..., bForCars)`). A kind of vehicle that is a bus
  (`FDreamCityVehicleKind::bBus`) drives them, and is never made by the traffic itself.
- **Moving over.** On a road with lanes beside each other going the same way, a vehicle moves over where it would speed
  up more in the next lane -- past something slow or standing in its own -- counting a share of what it costs the vehicle
  it pulls in ahead of, which need never brake hard for it; and leans to the lane by the kerb, going back to it once
  there is nothing to pass. Only into room, never within 30 m of a lane's end, and not again for five seconds. It signals
  first, `SignalLead`, and moves over then only where it still has room and still means to, else gives up; one whose way
  moves over -- a line's bus, one sent along a way (`SetWay`) -- signals as soon as its way says and moves over at the first
  room. It eases across over three seconds, signalling all the way, heading over as it goes, and is still half in the lane
  it left for the first half of it, so that nothing behind there closes up on it.
- **Coming and going.** A vehicle driving off the end of a lane through the boundary is gone; so is one beyond
  `DespawnRadius` of every player, or stood still a minute, where none sees it -- one on its way to pull over as any;
  not one standing pulled over, or pulling back out after: it stands as long as it was told. New ones come, two a step at most, onto
  lanes round the players, where none sees them, never within `MinSpawnDistance`, with room on the lane. When the
  traffic is first made, or made again, the lanes fill at once, seen or not.

- **Pulling over.** A vehicle told to (`FDreamCityVehicleOrders::PullOver`: a lane, how far along it, how far over, how long)
  drives up to its place as to a stop line, easing over towards the kerb over its last 30 m -- not while one stands pulled over
  ahead of it in its lane short of its place: it keeps out in its lane, goes by that one as it can, and eases in past it --, signalling to the kerb, and stands
  there `Dwell` seconds; then it signals away from the kerb, waits for room behind it -- whoever comes there need brake no
  harder than is safe; one standing or creeping close behind it, waiting on it, it goes ahead of -- and eases back into its lane. It changes lanes of its own choosing no more until it is back -- but one
  more than 50 m short of its place along its way, that comes up behind one standing or creeping there -- with as much road
  left on its lane, or its place on a lane its way goes on to past the junction -- goes round it in the lane beside, as any
  vehicle moves over, and back into its own once it is past it and that lane has room; or, where no more than 50 m of its own
  lane is left once it is over and its place is past the junction, on through the junction from the lane beside onto its
  place's lane or one beside it there, and over to its place (`FDreamCityVehicle::bPassing`; not written, as a vehicle that passed
  nothing yet would go on as one). It goes
  as far over as its lane leaves room: half the lane's width less half its own, and 40 cm into the gutter -- beside a row of
  parking, no nearer the cars parked in it than 15 cm, so that a body in the physics scene never touches them. One told to keep
  over (`Side`, cm towards the kerb) keeps there as it drives. One coming up behind a vehicle so far over that there is 30 cm
  between them passes it beside it at 15 km/h at most; else it follows it, or moves over. Where it may pull over the traffic
  says (`FDreamCityVehicleSim::FindStoppingPlace`): on a lane, not in its last 10 m before its stop line, not within 3 m of a
  crossing, not in the box of a line's stop -- its `StopBox`, or a bus's length back from where its front stands -- and not
  along a kerb its road's class gives an unbroken yellow line (`NoParking` Solid, `Roads.md`; baked into the city's data from
  version 66, a city baked before has none and says so). A broken line is only no parking: a stop there is not parking. One sent
  somewhere (Duties) that finds no such place near it -- a short stretch of road between a crossing and a junction has none --
  stands where it must -- by an unbroken yellow line as anywhere --: off the crossings and short of the line, without the room the others leave before them, its back 60
  cm clear of what is behind it -- as far short of its place as it may stand. Driving up to its place it goes by the same
  distances: it stops there, not short of the crossing past it, nor first for the line it is to stand short of, red light or
  not.
- **Making way.** A vehicle with the way (`bPriority`, an emergency vehicle with its siren on) is made way for by those on its
  way ahead of it, as far as 120 m -- any but another with the way; one on duty standing pulled over, its siren off, is gone
  by as any --: one in its lane moves over to the lane by the kerb where there is one, and slows to 30
  km/h; one beside its way slows; one in a lane with none to move over to pulls aside and slows, stopping once the one with the
  way comes on behind it in the same lane within 30 m, and the one with the way goes by on the far side, as far over the
  centre as its lane goes whatever is parked along the kerb -- where the lane is too narrow for that, it goes on ahead of it
  at 30 km/h rather than stand where it cannot be passed; one standing at its call, which cannot go on, it goes by further
  over into the other lane, up to 1.2 m more, while nothing comes the other way there (or beside it already). They keep to it until it
  has gone by, or stood ten seconds; stood longer, it still goes by over the centre those it can, once it may. Through a
  junction it goes on onto the lane past one standing pulled over at the back of it, and by it there -- its side eased
  nowhere on a movement: held short of the crossing past the junction, it would wait in the junction till that one went. At a junction it comes to within six seconds, the first coming up to any way across its
  own stops, green or not, on a road with the way over the others as on any; it waits only for what is in the junction across
  it or about to be -- on where its way is crossed or within 2.5 m of it, or coming on to it; not one past it, nor one standing
  short of it, held in a jammed junction; and not for room on the way out, where those make way for it -- and goes through a
  red light at 15 km/h.
  Where no lights stand, the first come is first through as ever, but not one stopped for it: one ahead of it on its own way
  waits for nobody stopped for it, and goes, so that the one with the way can follow it.
  Lanes and lights apart, it drives as any other; pulling over near where it was sent, it keeps off the kerb while one made
  way by stands beside it. Whether it can go by one ahead goes by the side it is really to be on: up to 30 m from its place
  the far side, and from there the side it was told to stand at, as far as the lane has room -- or where it is, while one
  beside it or just ahead, nearer the kerb than it, keeps it from going over to the kerb. Where that leaves less than 30 cm
  between them, the one ahead neither pulls aside nor stops, but goes on slowly ahead of it. Going over to the kerb as far as
  it can, it cannot go by one pulled aside there, however wide the lane, unless so kept from it. That goes for those ahead in
  the lanes further along its way as well, not only those in its own; one with a lane by the kerb to move over to still does.
  Two things it does not do: it goes round no one waiting at a junction ahead of it -- it waits behind -- ; and it does not
  free vehicles waiting for each other at a junction, itself among them, other than the one ahead of it (above).

The same seed and the same players make the same traffic: everything is done in slot order, from one random stream.
Written (`FDreamCityVehicleSim::Serialize`) -- every vehicle in its slot, the stream where it is -- and read back into traffic
made for the same lanes and kinds, it goes on as it would have (`Agents.md`, Over a save).

## Near the players

What a vehicle is follows from how near the players it is, as in open-world games; the same vehicle goes from one to the
other and back as it and they move (`DreamCity::Agents::AssignTiers`: rising within a distance, falling only beyond a
further one, the nearest first within each budget).

- **Far off**, an instance of its kind's mesh, as below.
- **Within `ActorRadius`**, an actor: the kind's `Actor`, or a Dream City Vehicle (`ADreamCityVehicle`) wearing its mesh.
  The traffic moves it along its lane each frame, its body kinematic: it pushes what it meets and is not pushed.
- **Within `PhysicsRadius`**, **hit by something moving** -- a body, a pawn -- for ten seconds after, or **with a player at
  its side**, a body of its own in the physics scene -- only over ground there is (static or moving, 1.5 m above to 2.5 m
  below its place): where the cell under it has not come in yet it stays on its lane as above until it has, rather than
  drop through and be let go as off its way. The traffic still says where it should be and how fast, and drives
  it there: pure pursuit of its way a look-ahead off, a speed controller on throttle and brake (`DreamCityDriving.h`). Its
  way lies as far across its lane as the traffic draws it -- over towards the kerb, making way, moving over from another
  lane -- so the body goes over too (`FDreamCityVehicleSim::WayAhead`; a point of a lane's middle is no longer what it
  gives). Pulling in to its place, or aside for one with the way, its lane's edge is a kerb's face to a body, not a gutter: it goes over no further than
  10 cm short of the edge, and towards the kerb no steeper than 8 degrees for how fast it goes (as at 1 m/s at least while it moves; standing, no further over), else its front corner meets
  the kerb, cannot be steered off it and, pressed there, is let go of. The one with the way going by a body pulled aside on
  the far side takes the room it does not give over the centre line instead -- as far again as the body is kept from its
  gutter, 90 cm over the line at most -- so the room beside is as it was. Not while something comes the other way there,
  heading against it ahead of it as near as 30 m and as far again as both go in 4 s, beside the centre where it would go:
  then it goes no further over than its gutter, as a vehicle does, and where the room beside is too little for that the one
  ahead goes on, slowly, and is followed till the other is by (`FDreamCityVehicleSim::IsOncomingBeside`). Beside it already,
  it keeps the room it took; the one coming the other way is not told to make way for it. The body tells the traffic where it got to, and the vehicles behind keep their distance from it. It moves over to
  another lane as any vehicle does -- of its own choosing, because its way says, to make way -- once its body is within 60
  cm across of where the traffic draws it, and the traffic eases it over no faster than the body follows: while the body is
  more than 80 cm behind across, the lane change waits for it. Pulling over, it
  stands once its body is within 30 cm of the side it goes for, or has stood still 3 s there, as a body standing still goes
  over no further; one pulling into a parking spot slides in from where its body is. Going by one ahead, it goes by where
  the bodies are, of either that has one: 30 cm between them to begin, any room at all once beside it; else it keeps behind
  it, its throttle off as it comes up close, and never pushes it along. Told to stop for one with the way, it keeps going
  aside, slowly -- unless it would stop on a crossing so, where it goes on aside instead -- until its body is within 15 cm of the side it goes for -- half the room to go by it, the other half the one
  with the way's, and no more than half the room there is beyond the 30 cm -- or has stood still 3 s, and stops then: a
  body goes over only as it drives on. Nor does it stop before the body of the one with the way behind it, going by on the
  far side, is as near the side it goes for: stopped first, that one would stand behind it where it is. Where the bodies would leave less than 5 cm over the 30 cm, it does not pull aside
  but goes on slowly ahead of it, as where there is no room at all.
  Into a bend tighter than its wheels turn at its speed it slows first, braking at 3 m/s² to the speed it can turn it at
  (no less than 1.5 m/s for one tighter than they turn at all), and stays that slow until all of it is round
  (`DreamCity::Traffic::BendSpeed`). How far they turn at a speed the vehicle says (`GetTrafficSteerAngleAt`): a Chaos
  vehicle by its `SteeringCurve`, which takes most cars' steering back well below its full lock.
- **Off its way** -- its rear axle further than `LoseDistance` from where the traffic draws it (a long car's front swings
  wide of a tight corner as it should), turned more than 60 degrees from it, or on
  its side -- a body is let go of: the traffic drives it no more and the vehicles in its lane stop behind it. Once it has
  stood still `RejoinTime` upright in a lane, facing along it, with room, it takes the lane up again; where no player sees
  it, beyond `ActorRadius`, it is put away.

The traffic keeps off only what it is told of: its own vehicles, those it let go of, what it is given to stop behind
(`SetOtherObstacles`, and what the world's agents say stands in the way, above) and the trains' crossings. A pole, a wall or
anything else of the level's that only collides it knows nothing of, and drives a vehicle on its way as if it were not
there: a body in the physics scene runs into it, as a body would, and, knocked off its way or turned from it so, is let go
of as above. One that runs up against it and stands -- told to go at 1 m/s or more, its throttle half open or more, and
going slower than 10 cm/s for 2 s -- is let go of then, before it turns on it, and stands where it is: not taken up again, nor driven on into it.
So is one that only crawls, scraping along it or against another body: so driven, slower than 30 cm/s and than a quarter of
what it is told, for 5 s -- over a kerb it is over in less.

A body goes back to being moved along its lane, or to an instance, only on its way and facing along it, and never to an
instance where a player sees it: nothing jumps in front of a player. Actors are kept when put away, hidden and colliding
with nothing, and used again.

What each is, how a body is told to drive, and when one let go of takes its lane again are worked out on the traffic's own
steps, from where everything stood at the step; each frame only puts the actors between two steps. So what the vehicles
near a player do is the same at any frame rate no lower than the step rate, for the same players at each step -- up to what
the physics scene does with the bodies (`Architecture.md`, Traffic and people are simulated by DreamCity).

**The physics scene must keep up.** A game's project steps its physics scene in parts -- its Physics settings,
`[/Script/Engine.PhysicsSettings]` in `DefaultEngine.ini`:

```ini
bSubstepping=True
MaxSubstepDeltaTime=0.016667
MaxSubsteps=6
```

-- or at a fixed rate (Tick Physics Async). Stepped whole, as the engine does by default, a frame's physics is at most
`MaxPhysicsDeltaTime`, 1/30 s, however long the frame: below 30 frames a second the bodies near the players fall behind
the rest of the traffic, which goes on by the frames' time -- at 20 frames a second they go two thirds as fast, at 10 a
third. In parts of 1/60 s, six to a frame, the physics scene keeps up down to 10 frames a second. The test hosts are made
so (`Tools/TestHost`).

**Outside the physics step.** The traffic ticks before the physics step (`TG_PrePhysics`): what it does to its vehicles
-- made actors and bodies, put away, mended, let go of -- is done before the step starts, and the throttle, brake and
steering it gives its bodies drive that frame's step. What a game's own code does to them is to be outside the step too.
`TakeVehicle`, `Restart` and a vehicle's own `SetTrafficMode` may each make a Chaos vehicle's physics again, and the
engine's Chaos vehicle code, driving each vehicle on the physics thread while the step runs, reads the vehicle's own
objects as it goes: made again meanwhile, they are gone under it, and the game crashes in the vehicle code now and then,
as the two happen to meet. Call them from a tick in `TG_PrePhysics` or `TG_PostPhysics`, from a timer, or from a hit's
event, which is told once the step is done -- not from a component's tick left where a component ticks unless told,
`TG_DuringPhysics`, beside the step. With Tick Physics Async none of this holds: the step runs on beside the frame, past
`TG_EndPhysics`, so no tick group is outside it, and a Chaos vehicle tells of being made again only in the groups below.

**Parked cars.** Where a road's class has `Parking` (`Roads.md`), cars stand in its spots: which spots, and what car,
the seed says, the same every run -- a kind longer than a spot parks in none. Far off they are instances of their
kinds' meshes, out to `SpawnRadius` of a player; near, the nearest are actors standing in their spots, kinematic,
pushing what they meet and not pushed. Anything moving -- a body, a pawn -- that touches one makes it a body, its brakes
on and let go of, and its spot stands empty from then on; so does taking one. `IsParked` tells whether a car stands in a
spot, `GetParkedActor` its actor, `NumParked` and `NumParkedActors` how many there are round the players.

**A player's car.** `FindVehicleNear` gives the traffic's vehicle nearest a point, parked or not; `TakeVehicle` takes it
out of the traffic for a player -- a body from then on, driven by whatever drives it, never put away, and stopped behind
in a lane -- and `ReleaseVehicle` gives it back, to be taken up again or put away as any body let go of. The players'
pawns are stopped behind in a lane too, as are the bodies it let go of -- each in a lane it reaches into, not one standing
in the row of parking beside it or on the pavement; and not a pawn that collides with nothing (hidden, a spectator's),
which the traffic goes through as if it were not there.

**Vehicles of a game's own.** A kind's `Actor` is any actor that is an `IDreamCityTrafficVehicle`
(`DreamCityTrafficVehicle.h`): it is told what it is -- put away, moved along, a body -- and, as a body, its throttle,
brake and steering; it gives the body its hits are told by, where it stands in the traffic's frame, and its wheelbase;
and it is told when a player takes it and gives it back (`SetTaken`), to be driven as the player drives it meanwhile.
Its steering, -1 to 1, right more than 0, is an angle: the part of `GetTrafficMaxSteerAngle` its front wheels are to be
turned by, the mean of them where they turn by different angles. The driver works out that angle from the way and the
wheelbase, so a vehicle whose physics makes something else of what it is given is to take that back. One whose wheels turn
less the faster it goes says how far at a speed (`GetTrafficSteerAngleAt`, its full lock unless overridden), and is slowed
for a bend to where it can turn it.
`ADreamCityVehicle` is one that needs nothing but a mesh: a box gliding on the road, driven by forces -- sped up and braked
along it, held across it by its grip, turned as its wheels' angle and its speed say -- so that hit hard it slides and
spins. A player drives it by `SetInputs`. As a body it is driven each step of the physics scene, on whichever thread that
runs, by its inputs as the frame before left them (`UDreamCityDrivingSubsystem`): with physics stepped at a fixed rate --
Tick Physics Async, or substepping, in the project's physics settings -- it drives the same however fast the frames come. Its `Mass`, `Acceleration`, `Braking`, `Grip`, `WheelBase`, `MaxSteerAngle`,
`SteerResponse`, `RollingResistance` and `MaxTurnChange` say how it handles.

**Wheeled vehicles.** `ADreamCityChaosVehicle` (`DreamCityTrafficChaos`) is a Chaos wheeled vehicle pawn that is one:
make a Blueprint of it for each car -- its skeletal mesh and physics asset, its wheels' bones and classes, its engine and
its torque curve, as for any Chaos vehicle -- and give it to a kind as its `Actor`. The traffic drives it by throttle,
brake and steering with no controller; a player possesses it as any vehicle pawn. `Exterior` is a second skeletal mesh
following the first's pose, for cars, like City Sample's, that drive a bare skeleton and dress it; `RoadOffset` is where
the actor stands from the car's middle on the road, for a mesh whose origin is elsewhere; `WheelBase` is between its axles.

- Its wheels are drawn as Chaos has them -- turned as they have turned, the front ones steered, each moved on its
  suspension -- by `UDreamCityChaosWheels`, its mesh's animation unless its Blueprint gives it an animation Blueprint of its
  own (one with the engine's Wheel Controller node does the same).
- Its front wheels are turned by the angle its driver asks for. A Chaos vehicle by itself turns them by less, and not in
  proportion: it squares its steering input (`SteeringInputRate`), takes a share of it by speed (`SteeringCurve`), and
  turns one of them by `AngleRatio` of the other. `SetDriveInputs` takes all three back, as the car is set, so that the
  mean of the two is `Steering` times `GetTrafficMaxSteerAngle` (35 degrees unless overridden), whatever each wheel's own
  `MaxSteerAngle`, or as far as they turn at its speed where that is less. Its input still rises and falls no faster than
  `SteeringInputRate` lets it, so the wheels come to the angle over a few frames. A game that gives a Chaos vehicle
  `SetDriveInputs` itself finds that the same `Steering` turns it further than before; what a player gives its movement
  component is as it was.
  - Worked out for an input that is linear or squared, for `SingleAngle` and `AngleRatio`, and for a car steered by two
    wheels alone, one on each side, ahead of all the others. Any other car -- its input by a curve of its own, `Ackermann`,
    steered at its back or by more than two wheels -- and one with an `AngleRatio`, a steering wheel's `MaxSteerAngle` or
    `GetTrafficMaxSteerAngle` of 0 or less, or a `SteeringCurve` with no key, none after 0 or nothing more than 0, is given
    `Steering` as it is, and logs a warning saying why, once. So is one whose share by speed is 0 or less, or whose speed is
    no number, while it is so. `Steering` that is no number is given as 0, and said so once.
  - How it is set is read as its physics is made, and again each time it is made again. Set it before then, or have its
    physics made again after (`RecreatePhysicsState`); `SetWheelMaxSteerAngle` and `SetAffectedBySteering`, which change
    the physics' own wheels and not the component's, are not seen.
- Driven by the traffic, its brake is only a brake: a Chaos vehicle's brake held at a standstill backs it, as its
  `bReverseAsBrake` has it, and the traffic stops a car, and holds one it lets go of, by braking. Taken by a player
  (`TakeVehicle`) it is as its Blueprint has it again, and given back the traffic's.
- A car made of panels -- City Sample's, its doors, hood, bumpers and trunk each a body held to its frame -- is given that
  physics asset as its `Panels`. It is driven as one body of all the panels' shapes on its root bone, made from them where
  each was made (a convex shape as its bounds' box); hit so hard its speed changes by `CrashSpeed` (6 m/s), it is wrecked
  as the next frame begins: the panels each a body as the asset holds them, those whose shapes come within `LooseReach`
  of the hit -- a hood hinged at the windscreen is near a hit at the front -- let go of where it changed by `LooseSpeed`, and the traffic drives it no more nor takes it up again (`IsWrecked`). Put away, it is
  whole again. Without `Panels`, the physics asset wants one body, or a few welded, over the wheels: many bodies
  simulated apart are no body to drive.
- Set up by hand in C++ rather than in a Blueprint -- wheels or engine given after the actor is spawned -- the vehicle was
  set up as its mesh registered, before them; a vehicle set up with no engine turns its engine off for good. Call
  `EnableMechanicalSim(true)` and `RecreatePhysicsState()` on its movement once it is as it should be.
- Told what to be, wrecked, mended or destroyed while the physics step may be running -- its world ticking its
  `TG_StartPhysics` or `TG_DuringPhysics` group, or its `TG_EndPhysics` one before the step is done -- it does as it is
  asked and logs an error saying so: what may crash in the engine's vehicle code now and then is told at once (Outside
  the physics step, above).
- What its wheels stand on is forgotten whenever a body leaves the physics scene. The engine's suspension keeps the body
  each wheel last stood on, and finds it again only while the vehicle simulates and is awake: one put away, moved along
  its lane or asleep keeps it, and a body taken from under it -- the ground a level streams out as the camera goes far --
  is read back once it is in the scene again, which crashes the physics thread. Each body unregistered, every one of these
  vehicles in that world is told it stands on nothing until it finds its ground again.

The tier of a vehicle, and so whether it is an actor, depends on the players. What is far off -- the lanes, the lights,
the vehicles as numbers -- is the same every run for the same seed and players; what is near them is decided on the same
steps, and is the same at any frame rate up to what the physics scene does with its bodies (Near the players, above).

## Blockades closed

A blockade between regions closed (City.md, Regions: `DreamCity::Regions::IsBlockadeClosed`) shuts the lanes its line crosses
(`FDreamCityLaneGraph::TracksAcross`), as the traffic sees each time the regions change, with `bTrafficReachOnly` (the
default): vehicles come only on the lanes the players can drive to without crossing one, and on those it cuts off beyond
only where none could drive anyway; one left there out of sight is taken away (`FDreamCityVehicleSim::SetShut`, `MayBeOn`).
A vehicle comes on no shut lane; one on it already drives on.

## Roads closed

What is closed to the traffic the vehicles find their way round: with `bRouteRoundBlockades` (the default), the lanes a
closed blockade crosses, as the regions change; and the roads a game closes, by who closes them,
`SetClosedRoads(Source, SubEdges)` -- each road by its sub-edge (`FDreamCityLane::SubEdge`), its lanes both ways and the
movements onto them; every source's together, until each says again, an empty list clearing its; kept as the traffic is
made again.

- No way is found into what is closed (`FDreamCityLaneGraph::FindRoute`, its `Closed`), but off the track it starts on.
- A track whose every way on is closed is closed with them, back as far as that holds: nothing leads a vehicle into a
  corner it can only drive out of through what is closed.
- As what is closed changes, each vehicle whose way left goes into it finds another; one that can get there no more goes
  nowhere in particular -- its goal cleared, as when a goal is given that cannot be reached, for whoever sent it to send
  it again. One going nowhere in particular turns at the junction ahead onto none closed where it has another way, chosen
  again where it was to; where every way is closed it goes on as ever.
- A vehicle on a closed track already drives off it as ever; no new vehicle comes on one.
- What is chosen by whether a vehicle can drive there -- a spot to park, a place to pull over, where one made out of sight
  to drive somewhere comes on -- is chosen by the ways open.

The crowd's people keep to the walk edges what is shut leaves open as before (Crowd.md, Where people come): their routes
are found again as the ways shut change.

## Drawing

Each kind is drawn with instances of its mesh, one instance a vehicle for as long as it lives; one whose vehicle went is
hidden and kept for the next. A vehicle is drawn between where it was a step ago and where it is, so it moves smoothly
however the frames fall against the steps; it faces from its back to its front, round a bend as it takes it.

## Paint and lights

Every vehicle of the traffic carries its look (`DreamCityVehicleLook.h`): seven floats, an instance's custom data 0 to 6,
and custom primitive data 0 to 6 of every primitive component of an actor -- its body, its panels, its exterior alike, so
a panel knocked loose keeps its paint.

But a kind whose `Look` is `None` carries not a float of it: its materials keep a way of their own with what they read of
their instances -- a vehicle made for another city, whose material takes its custom data 0 for a random or a lamp. Its
instances have no custom data, its actors' components none written, `GetVehicleLook` and `GetParkedLook` give it none, and
its `Paint` and `Paints` are nothing to it; it drives and parks as any other. `DreamCity` carries the look. `Auto`, the
default, goes by the kind's mesh: it carries the look where any of the mesh's materials draws with the vehicle function
(`MF_DreamCityVehicle`), as the functions each material depends on say -- kept in a packaged game too -- and none where
none does, so a vehicle made for another city carries none without being told. The boxes the traffic draws where it has
no kinds carry the look.

| Float | What it is |
| --- | --- |
| 0, 1, 2 | the paint, linear red, green and blue |
| 3 | its metallic |
| 4 | its roughness |
| 5 | a random of the vehicle's own, 0 to 1, for its materials to vary it by -- how dirty, how worn -- if they would |
| 6 | flags, a whole number kept as a float: which lights are on, and whether it is painted |

The flags' bits: 0, the front position lights; 1, the rear ones; 2, the headlights; 3, the brake lights; 4 and 5, the left
and right turn signals; 6, the reversing lamps; 7, an extra lamp, a taxi's sign; 8, painted -- its paint is floats 0 to 4.
Not painted, a vehicle keeps its livery, its materials' own colour.

**Paint.** A vehicle is painted from a palette, each paint a colour, a weight for how often it comes among the others, a
metallic and a roughness: the traffic's `Paints` -- unless set, ten quiet colours in about the shares a street has them --
or a kind's own `Paints` over them, a van in white and silver alone. A kind's `Paint` says whether it is painted: `Auto`, a
car from the palette and a bus or tram in its livery; `Palette`; or `Livery`, a taxi's. Which paint, and its random, come
from the vehicle's identity -- the traffic's seed and its Number, a parked car's spot -- so the same vehicle has the same
look drawn by any instance and as an actor, and the same city and seed paint their traffic the same; a car parked in a spot
has its spot's however often it is streamed in, and one that takes up a lane again keeps the paint it had.

**Lights.** A vehicle on the roads has its position lights on, front and rear, and its headlights on at night -- once the
city's night switches what is set out by night (`UDreamCityShownSubsystem`, a Night of 0.6, off again at 0.4), all of the
traffic's at once; a parked car has none on. The traffic lights the rest as each vehicle drives (`FDreamCityVehicle::Lamps`,
worked out at the end of every step):
- its brake lights as it slows by more than 0.8 m/s², and while it goes slower than 0.3 m/s; off again once it slows by
  less than 0.3 m/s² and goes faster, and has had them on 0.4 s, so that a touch of the brakes still shows;
- its turn signal for the way it turns at the junction ahead, where the lane it is on has another way on -- and always as it
  turns back: from 35 m before the stop line, or the lane's end where there is none, or 3 s at the speed it goes where that
  is further; through the junction; and 3 m into the lane after. Turning back is a left turn where traffic keeps to the
  right, a right one where it keeps to the left;
- its signal for the lane beside it moves over to, over the way it turns ahead: before it moves over and until it is across
  (Moving over, above);
- both turn signals, its hazard lights, while the traffic has let go of its body: knocked off its way, a parked car knocked
  loose, put back by a save, or given back by a player -- until it takes up a lane again.

The reversing and extra lamps have their bits for a game's own vehicles to set; the traffic lights neither. Only a vehicle
whose lamps changed is written again -- its instance's look sent with the others that changed, its actor given its look
again -- and each vehicle's turn signals blink in a phase of their own, from its `Random`. The gameplay debugger's DreamCity
category says which lamps the vehicle it looks at has on, and `stat DreamCity` counts the looks written for their lamps.

**The vehicle function.** `MF_DreamCityVehicle` (`/DreamCity/Materials`, made with the kits) reads a vehicle's look for its
materials: each float an instance's custom data, and where the vehicle is no instance the custom primitive data of the same
index, so the same material draws a vehicle far off and near. It takes `BodyColour`, `BodyMetallic` and `BodyRoughness`, a
livery's; `LampColour`, a clear lens's colour unlit; `ExtraColour`, the colour the vehicle's extra lamps shine, its own --
a beacon's blue, white unless given; how brightly each kind of lamp shines while it is on --
`HeadlightIntensity`, `PositionIntensity`, `TailIntensity`, `BrakeIntensity`, `IndicatorIntensity`, `ReversingIntensity` and
`ExtraIntensity` (60, 4, 6, 30, 30, 25, 15) -- and `VertexColour`, the mesh's unless given. It gives `Paint`, `Metallic` and
`Roughness` -- the look's where the vehicle is painted, else the livery's -- `Random`, and for a lamp `LampEmissive`, its
light's colour times how brightly it shines, and `LampBaseColor`, its lens unlit:

| Lamp | Lit | Lens |
| --- | --- | --- |
| headlight | white, `HeadlightIntensity` with the headlights on; `PositionIntensity` with the front position lights alone | clear |
| front position lamp | white, with the front position lights; a face of it turned to the vehicle's side -- its normal's Y in the vehicle's own frame 0.7 or more either way, within 45° of facing straight out -- a side marker, amber | clear; a side marker's amber |
| tail lamp | red, `TailIntensity` with the rear position lights; `BrakeIntensity` braking | red |
| turn signal, left or right | amber, on for the first half of every 0.7 s while its signal is on, `Random` of the way into it | amber |
| reversing lamp | white, reversing | clear |
| extra lamp | `ExtraColour`, with the extra lamp on: every extra lamp of a vehicle in its one colour | clear, times `ExtraColour` |
| a lamp's housing | never | dark |

A lamp's face is told turned to the side by its normal turned into the vehicle's own frame at the vertex -- near by, its
component's, the body moving as one with it; far off, each instance's own -- and carried to the pixel: a position lamp
wrapped round a corner is amber on its side, as such a lamp is.
`DreamCity::Traffic::LampGlow` and `LampLens` give the same in code. Its masters: `M_DreamCityVehiclePaint`,
the paint under the weather -- wet, darker and smoother as it faces the sky, snow on the roof and bonnet (Environment.md, The
weather it is drawn in) -- and a clear coat (`ClearCoat`, `ClearCoatRoughness`), its own colour `BodyColour`, `BodyMetallic`
and `BodyRoughness` for a vehicle's own instance to set; with its static switch `Livery` on, its livery's picture,
`LiveryTexture`, is laid over the paint by `Paint`'s first texture coordinates, as much of it as its alpha says -- over its own
colour or the palette's, whichever it is painted in -- and is wet and under snow with it, its metallic and roughness the
paint's; off, as it is unless an instance says, nothing is read. `M_DreamCityVehicleLamps`, every lamp of a vehicle in one material, its
`LampColour`, `ExtraColour` and intensities parameters of the same names, its lenses under the weather as the paint is and their light as
it is; and the glass, near and far. `M_DreamCityVehicleGlass`, a vehicle's windows near by, is a thin pane, thin
translucent and lit forward at its surface: reflecting as glass does, `GlassRoughness` 0.05; the light through it
`GlassTint`, dark and a little grey-green, about a quarter of it, each vehicle's a twentieth more or less by its `Random`.
`GlassOpacity` is how much of it a coat of its black base colour covers -- grime, frost -- none unless an instance says: a
thin translucent material's opacity is that coat, and 1 would make the pane a black one. Wet, it is three times as rough
and lets 0.85 of that through; snow lies on what faces up, a sunroof or a rear window's top, a coat nothing shows through.
`M_DreamCityVehicleGlassFar`, its
windows far off, is opaque, `GlassTint` darkened as the near pane looks with a car's dark inside behind it, `GlassRoughness`
0.08, under the weather as the near one: far off no one sees into a car, and hundreds of far vehicles drawn translucent would
each be sorted and drawn over. All four are drawn by a skeletal mesh, by instances and by Nanite, and each reads the vehicle
function, so a kind drawn in any of them carries the look (`Auto`). A vehicle's other slots take any material that reads
nothing of an instance's custom data or a component's custom primitive data, where a vehicle carries its look -- not the
library's kit materials (`M_Surface`'s instances), which read a kit piece's grime and a window's light there: on a vehicle
its glass would glow as a lit window by night, speckled with grime.

**Making a vehicle.** A vehicle is made as one skeletal mesh, `SK_Veh_<Name>`, in FBX:

- Made in Blender (5.2) of real size, in a scene whose unit is a centimetre (Unit Scale 0.01, Length Centimeters): made in
  one of metres, a skeletal mesh comes into Unreal with its root bone scaled 100. Its front along +X, its left along +Y,
  +Z up -- in Unreal its front along +X and its left along -Y; its origin on the ground, midway between its axles and
  across its width, its wheels' lowest points at Z 0; every transform applied before it is exported. 40,000 to 80,000
  triangles.
- Its armature object named `Armature`, which the import leaves out, and its bones, named exactly and each placed, never
  turned or scaled, each lying along +Y with no roll: `root`, at the origin; `body`, on it, what is not a part of its own;
  `wheel_fl`, `wheel_fr`, `wheel_rl` and `wheel_rr`, front left to rear right, each at its wheel's middle, turning about
  Y; and its parts on `body`, each at its hinge -- `door_fl`, `door_fr`, `door_rl` and `door_rr` at their front edges (a
  car of two doors the front ones alone; a van's sliding door made one of them, hinged at its front edge too), `door_bl`
  and `door_br`, a van's two doors at its back, at their outer edges, `hood` at its back edge, `trunk` at its front edge,
  `bumper_f` and `bumper_r`. Each door opens 70 degrees away from the vehicle about Z, a side door's back edge outward, a
  back door's inner edge back; any bone named `door_*` is a door so, and any `bumper_*` a bumper, though one the standard
  does not name is said. Each vertex is weighted to one bone, 1, and a part's never shared with the body: wrecked, it comes
  off whole, a shell closed on every side, and the body under it closed too.
- Its material slots, named exactly, each there only if it is needed: `Paint`, the painted body and its panels, unwrapped
  in its first texture coordinates without overlaps, a livery's picture laid on them so, its material's colour the body's
  own; `Trim`, the trim, black plastic, grilles and mirrors' shells; `Glass`,
  the windows, a single face each, facing out -- each face drawn lets about a quarter of the light through; `Lamps`, every
  lamp's lens; `Interior`, what is seen inside, single-sided: the dark face inside the windows is drawn with it, to hide
  the far side's outside seen through them, and the tool leaves it as it is; `Wheels`, the tyres and wheels, on the wheels'
  bones; `Plate`, a flat plate front and back, its first texture coordinates filling 0 to 1.
- Its lamps told apart by the red of their vertex colour alone, each of the `Lamps` slot's faces whole in one, a lamp's own
  vertices not shared with the next's: 16 a housing, lit by nothing; 48 a front position lamp, and a lorry's side markers
  along its sides, told by their faces turned to its side; 80 a headlight; 112 a tail
  lamp, left and right, which is its brake light too; 144 a left turn signal and 176 a right one, front and back; 208 a
  reversing lamp; 240 an extra lamp. Green and blue 0. Every other slot's corners are read by nothing, and may stay
  white. Each value is the middle of a band of 32, so a red that comes in a little off is still its lamp
  (`DreamCity::Traffic::LampBandOf`).
- In Blender, one colour attribute, `Lamps`, of the Face Corner domain and the Byte Color type
  (`mesh.color_attributes.new(name="Lamps", type='BYTE_COLOR', domain='CORNER')`), active and the one rendered; written by
  its `color_srgb`, (red / 255, 0, 0, 1) -- its `color` is linear and stored made sRGB, 80 coming out about 155.
- Exported with `bpy.ops.export_scene.fbx(..., object_types={'ARMATURE', 'MESH'}, add_leaf_bones=False, bake_anim=False,
  apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL', axis_forward='-Z', axis_up='Y', primary_bone_axis='Y',
  secondary_bone_axis='X', colors_type='SRGB', prioritize_active_color=True)`: no node scaled, its bones as they stand; SRGB
  writes the colours' bytes as they are stored, where LINEAR would turn them again, 80 coming out about 20.
- In Unreal, imported as the project imports an FBX, its vertex colours replacing the mesh's.

`Tools/Blender/DreamCityTestCar.py` makes a test car so, run headless
(`blender -b --factory-startup --python DreamCityTestCar.py -- <folder>`), and reads it back; the car it made is
`Tests/Vehicles/SK_Veh_TestCar.fbx`, which `DreamCity.Editor.Vehicles.*` imports to find every lamp's band as it was
written, its bones where they were put -- no `Armature` among them, none scaled or turned, in real centimetres, front +X and
left -Y -- and its slots. `Tests/Vehicles/SK_Veh_BadCar.fbx` is one made wrongly on purpose (`name=SK_Veh_BadCar
misname=wheel_fl:Wheel_FL share=bumper_f`), its front left wheel's bone misnamed and one of its front bumper's vertices
half on the body, for what the vehicle tool says of a car not made so (below). `Tests/Vehicles/SK_Veh_TestVan.fbx` is a
test van made the same way (`van=1`): a tall box, a door each side of its cab, its sliding door `door_rr`, its two doors at
its back `door_bl` and `door_br`, its tail lamps strips up its back corners beside them.

## From a vehicle's mesh

What the traffic needs of a vehicle made so, the `DreamCityVehicle` commandlet makes from its skeletal mesh, and so does
**Make DreamCity Vehicle** on a skeletal mesh's menu in the content browser (`DreamCity::Vehicles`,
`DreamCityVehicleImport.h`):

```text
UnrealEditor-Cmd <project> -run=DreamCityVehicle (-Fbx=<file> -Folder=/Game/<folder> | -Mesh=/Game/<folder>/SK_Veh_<Name>)
    [-Check] [-Mass=<kg>] [-FarTriangles=4000] [-Drive=Rear|Front|All] [-Nanite] [-Role=Car|Bus|Tram]
    [-Class=Compact|Car|Van|Truck|Bus] [-Livery[=<texture>]] [-ExtraColour=<R>,<G>,<B>]
```

`-Fbx` imports the file into `-Folder` as the project imports an FBX, but for the physics asset an import makes: the tool
makes its own. It reads the mesh and checks it is made as Making a vehicle says -- what it cannot work without is an error,
and it makes nothing; the rest are warnings (Codes, below) -- gives its `Paint` and `Lamps` slots instances of the traffic's
masters of their own, its `Glass` slot the near glass, unless it has it or an instance of it, its other slots keeping their
own, and makes beside it:

| | |
| --- | --- |
| `MI_Veh_<Name>_Paint` | its `Paint` slot's, near and far: `M_DreamCityVehiclePaint`, its `BodyColour` the colour the vehicle's own material has as its FBX brought it -- the slot's, unless the tool gave it, else the one the import left beside the mesh named `Paint`; its `DiffuseColor`, as Interchange brings an FBX's, else its `BaseColor` -- and where it has none, the master's grey, said (DCV1059); its metallic and roughness the master's, 0 and 0.4. With `-Livery=<texture>`, `Livery` on and the texture its `LiveryTexture`; a texture there is not is said, and nothing is done |
| `MI_Veh_<Name>_Lamps` | its `Lamps` slot's, near and far: `M_DreamCityVehicleLamps`, its `ExtraColour` what `-ExtraColour` says -- sRGB, each 0 to 255, made linear -- or white; a colour not so written is said, and nothing is done |
| `PA_Veh_<Name>` | the mesh's physics asset, and the vehicle's `Panels` where it has parts. A body for `body` of two boxes -- from its wheels' middles up to its windows' foot, the lowest of its `Glass` on `body`, and from there up; one where it has no glass -- and a box a part, over its vertices; no body for a wheel, which the vehicle's movement turns. Each part is held to the body at its hinge, where its bone is, moving with it: a door turning away from the vehicle about Z as far as 70° -- a side door outward, a back door back -- the hood and the trunk lid upward about Y as far as 60° and 80°, a bumper not at all. None of its bodies collides with another. The body has 85% of its mass, the parts the rest by their boxes' volumes |
| `CVW_Veh_<Name>_Front`, `_Rear` | a wheel class an axle (`_Axle<n>` past two), its radius and width measured from its wheels' vertices of the `Wheels` slot: the front axle's steering as far as 35°, the others' braked by hand, those `-Drive` says driven; each wheel's spring, its preload and its brakes as a car's wheel's for the load it carries -- a 12000 kg lorry's on six wheels five times and a third as stiff and strong -- so that a heavy vehicle stands as high on its wheels as a car and stops as soon |
| `BP_Veh_<Name>` | an `ADreamCityChaosVehicle` on the mesh: its wheels by their bones; `WheelBase` from its front axle to the middle of the others; its mass low, at its wheels' middles, halfway along that; an engine as strong for its mass as one of 500 Nm for 1500 kg, at most 6000 rpm |
| `SM_Veh_<Name>` | the mesh as it was made, its slots by name and in their order -- its `Glass` the far glass, `M_DreamCityVehicleGlassFar` -- its texture coordinates and colours as they are, cut to `-FarTriangles` -- but its lamps, every triangle of which is kept, so that none is lost far off; an edge between two slots, an open edge and a seam each collapsed only along itself. With `-Nanite`, every triangle kept and drawn by Nanite, its fallback `-FarTriangles` |

Its mass, unless given, is its kind's, with `-Class` -- a truck's and a bus's 12000 kg, any other's 1500 kg -- or else its
size's: a vehicle longer than 9 m a bus's, any other a car's; so is its role, unless `-Role`: a `Bus` runs the city's bus
lines, every other kind is a car, and a lorry longer than 9 m said to be a `Truck` is no bus. Last, it says its kind as a
traffic's `Vehicles` takes it, a line to paste into the array: its `Mesh`
the far mesh, its `Actor` the Blueprint, its `Role` where it is not a car's, `Paint=Livery` with `-Livery`, with a texture
or none -- no `Look`: drawn in the traffic's masters, the far mesh reads the look, and `Auto` gives it. It changes no level and no traffic. Run again,
it makes the same assets over. `-Check` checks alone, and writes nothing.

Its size is checked for what a mistaken unit or scale does, not for what kind of vehicle it is, which is the design's to
say: a road vehicle is 250 to 1300 cm long, 120 to 260 wide and 100 to 420 high, and one out of that is most likely made in
other units -- the warning says which would make it one, and its size so (made in metres, 100 times as large; in inches,
2.54 times); whatever its kind, its wheels are 20 to 70 cm in radius and its axles span 0.45 to 0.80 of its length. With
`-Class`, its size is checked against its kind's as well, and only told where it is out of it:

| Class | Long | Wide | High |
| --- | --- | --- | --- |
| `Compact` | 250–420 | 140–180 | 130–190 |
| `Car` | 400–520 | 165–200 | 130–200 |
| `Van` | 420–650 | 170–210 | 180–290 |
| `Truck` | 500–1200 | 190–255 | 220–400 |
| `Bus` | 900–1300 | 230–260 | 280–420 |

`DreamCity.Editor.Vehicles.*` makes the test car so: its physics asset as the test car's script shapes it, each part held at
its hinge; its wheels as large as the script makes them and its Blueprint on them; its glass the near glass and its far
mesh's the far glass, its other slots its own; its paint its own instance, near and far, in the colour its FBX brought --
Blender's own grey, the script giving its colours in the viewport alone -- the same made again, a picture laid over it and
its kind in its livery where told, and a slot with no colour to read said and grey; its lamps their own instance, its extra
lamps white unless given a colour, and in it once given, a colour read only as R,G,B of 0 to 255; its far mesh whole and cut to fewer triangles than it has, its slots and
every lamp kept; the Blueprint driven along a way by the traffic's driver and wrecked
into a wall, coming apart; every body and joint of its physics asset as recorded. The test van so: its doors at its back
opening back from it, backed into a wall, a door at its back loose and its front held. And the car made wrongly, told what
is wrong, nothing made of it; and the size checks, on shapes made for them: a car made in metres told so, a 3 m kei car and
a 9.1 m truck told nothing, each told against a kind it is not.

### Codes

| Code | | Code | |
| --- | --- | --- | --- |
| DCV1001 | a bone it needs missing: `root` first, `body`, wheels of two axles at least, a left and a right on each | DCV1050 | its wheels not at Z 0, or its origin not between its wheels and halfway along its wheelbase -- a lorry's two axles at the back as one (warning) |
| DCV1002 | a bone turned or scaled | DCV1051 | a material slot the standard does not name (warning) |
| DCV1003 | its front not along +X, or its left not along -Y, by its wheels | DCV1052 | a lamp's red off its band's middle, or its green or blue not 0 (warning) |
| DCV1004 | a vertex on more than one bone, or not wholly on one | DCV1053 | not of a road vehicle's size, most likely made in other units (warning) |
| DCV1005 | the file not one skeletal mesh | DCV1054 | a part sharing a place with the body (warning) |
| DCV1006 | a wheel with no vertices to measure it by | DCV1055 | a bone the standard does not name (warning) |
| | | DCV1056 | the far mesh more triangles than asked: its lamps alone more, or no further cut (warning) |
| | | DCV1057 | a wheel not of a road vehicle's radius, 20 to 70 cm (warning) |
| | | DCV1058 | its axles' span not 0.45 to 0.80 of its length (warning) |
| | | DCV1059 | no colour of its own to read for its `Paint` slot, drawn in the master's grey (warning) |
| | | DCV1090 | not of the size of the kind `-Class` says (told only) |

## The lamps

A traffic light is a kit piece a corner profile stands by a corner, its head over the lanes coming in by it; the profile
marks the front of its head's middle lens with `point("signal")`, facing the traffic it is for, and the bake keeps the
point with its junction and the road whose end of the corner it stands nearer (`City.md`, Corner profiles;
`Grammar.md`). The library's street kit has two, `SignalStart` and `SignalEnd`, and its corner profile `StreetCorner`
stands one by each corner the traffic comes in by at a junction with lights, which the island's arterials and collectors
use.

When the traffic is made it finds every such point whose junction it runs by lights and whose road comes into it there
(`DreamCity::Signals::HeadsOf`, `DreamCitySignalLamps.h`) and draws, for each, the lamp its road's light shows -- green,
yellow or red, as `LightOf` says -- just in front of the lens, and nothing over the others, which stay dark: three
instanced meshes, one a colour, an instance a head, the one not shown hidden. Only a head whose light changed is drawn
again. The lamps are in a row across the head, red nearest the road's middle -- on the left of a driver facing it where
traffic keeps right, on the right where it keeps left -- `SignalLampSpacing` apart; a point tagged `upright` too has them
one above another, red at the top. `DreamCity::Signals::LampOf` says where each goes. The plugin's lamps are the street
kit's 24 cm disc in `MI_SignalGreen`, `MI_SignalYellow` and `MI_SignalRed`, lit brightly enough to read in daylight; a
game's own traffic lights mark their lenses the same way and name their own lamp and materials.

## Duties

A type of vehicle can be out for something (`FDreamCityVehicleType::Duty`): a delivery van, a street sweeper, a lorry, an
emergency vehicle, a patrol. With no behaviour of its own a type on duty runs the library's for its duty
(`Behaviours/Duties/`, Behaviour.md), which a project may take as they are or start its own from:

| Duty | What the library's behaviour does |
| --- | --- |
| `Delivery` | to the door of a shop open now or within the hour, one of the nearest few, where it pulls over and stands 90 to 240 s, its hazard lights on, `DreamCity.Event.Vehicle.Delivering` told as it stands and as it goes (the payload's `Lot`, the shop's); on to the next. At night only to a shop open all night. Within the crowd's `FetchReach` of a player someone comes out of the shop's door to it, stands by it `FetchStand` seconds (8) and goes back in |
| `Sweeper` | from 4 to 7 and 22 to 24 it keeps to the lane by the kerb, 40 cm over to it, at 10 km/h, its lamps on, turning onto the lane swept longest ago (`Sweep`), `DreamCity.Event.Vehicle.Swept` told for each lane; with 60 lanes swept, or its hours over, back to the works and gone |
| `Freight` | now and then to a works, where it stands to unload, its hazard lights on; by day it keeps to the main roads (`MinRank`, 2) |
| `Emergency` | only ever sent: it drives there with its siren on (the way made for it), pulls over nearest where it was sent and stands as long as it was sent for, its siren off and its lamps on, and goes |
| `Patrol` | round its type's `Zone` -- a district, by name -- and out of it only along lanes that lead back in (`Within`, 200 m), at 0.6 of its speed; now and then it stands at a place tagged `gate`; its lamps on at night and while it stands. As many as its type's `Stay` are kept, made in its zone where no player sees them, however far the players are |

How often each comes follows the hour (`bDutyDensity`, over `DensityRules`): deliveries twice as often from 6 to 11 and a
third as often at night, sweepers hardly ever but early and late, lorries half again as often at night. Neither emergency
vehicles nor patrols come of the traffic's own choosing; nor do vehicles on duty go on the traffic's trips.

- **Sending one.** `Dispatch(Duty, To, Dwell)` makes a vehicle of a type with that duty where no player sees it, as far off
  as vehicles come and with a way there, and sends it there to stand `Dwell` seconds (`Stop At` with `bCall`). Of its own the
  traffic sends an emergency vehicle by within `EmergencyReach` of a player about once in `EmergencyEvery` on the city's
  clock; and, with `bDispatchOnCrash`, one to a crash near the players or to someone thrown, between `MinDispatchDelay` and
  `MaxDispatchDelay` after it. All of it from the traffic's seed: the same every run.
- **A siren.** An emergency vehicle's siren is on (the `Siren` rule) while it drives: it has the way (Making way, above), its
  extra lamps are on, `DreamCity.Event.Vehicle.Siren` is told as the siren goes on and off, for a sound, and the people near
  the players hear `DreamCity.Stimulus.Siren` about it every 1.5 s (Life.md, Reactions). Pulled over and standing, its siren
  is off. Where it comes to a crossing within 8 s (`FDreamCityVehicleSim::PriorityComing`), the people waiting keep off it.
- **Lamps.** A vehicle told so shows its hazard lights (`Hazards`: both turn signals, whatever it signals for; or only as it
  stands pulled over, `Stop At`'s `bHazards`) and its extra lamps (`Beacon`: the colour its mesh gives them -- a light bar's
  amber, a patrol's blue).
- One standing pulled over is not stuck: it stands as long as it was told, wherever the players are.
- One pulling over is not there yet. It is pulling over (`EDreamCityPullStage::Pulling`) from when its place is on its way --
  anywhere on the lane it is in, or up to 200 m on along its way -- though it drives on as any other until its last 30 m,
  where it eases over and signals; it is standing (`Standing`) only once its front is within 60 cm of its place and it all
  but still. `DreamCity.Life.Debug 1`'s P is over it from the first of these till it is back in its lane. So those counted
  pulling over are most of them still on their way there.
- A save keeps how each vehicle drives and stands, but not where one was sent: a vehicle sent somewhere and saved goes, the
  first step no player sees it, as it is read again.

`DreamCity.Life.Debug 1` shows a P over each vehicle pulling over and the letter of each one's duty (D, S, F, E, and B for a
patrol's beat), and a dark red line along the way ahead of each with the way as far as the others make way.

## Not yet

- Riders are not drawn aboard a bus or tram.
- A vehicle's reversing lamps are not lit: the traffic never reverses.
