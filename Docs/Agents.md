# Agents

What a city's traffic (`Traffic.md`), crowd (`Crowd.md`) and trains (`Transit.md`) share in a world: the moments they
decide, which a game -- or a behaviour -- can answer for them; one clock; finding one another; and what happens to them,
told as it happens. All of it is `DreamCityAgents`'s, but for each kind's own decisions, which are its module's.

## Deciding

The traffic and the crowd move by numbers, the same every run for the same seed and players: following, changing lanes,
stopping for lights, keeping their side, stepping round each other. Where they **decide** -- where a vehicle or a person has
a choice to make and the numbers do not make it -- they ask a policy, and do as it says.

| | Asked | The answer | Their own |
| --- | --- | --- | --- |
| A vehicle (`IDreamCityTrafficPolicy`, `DreamCityTrafficPolicy.h`) | which way through the junction at the end of its lane, as it comes onto the lane or is made on it | one of the movements out of it | drawn by weight: by how traffic tends to turn, a way on that leads nowhere taken rarely |
| A person (`IDreamCityCrowdPolicy`, `DreamCityCrowdPolicy.h`) | which way on at the end of a walkway | one of the walkways on, or back the way they came | drawn by `AlongWeight`, `CornerWeight`, `CrossingWeight`; back only at a dead end |
| | whether to step onto the road now, each step as they come up to a crossing | yes, or wait at the kerb | when it is clear: red for the road with `CrossingMargin` to spare, nothing about to come over it |
| | how to take a hit, near the players | stagger, knock down, throw -- or take no notice | by how fast it came at them (`StaggerSpeed`, `KnockDownSpeed`, `ThrowSpeed`); what is on foot only staggers them |
| | whether to run from what comes at them, near the players | yes or no | always |

Each choice comes with who is choosing -- the vehicle or person as it is, its `Number` who it is for as long as it lives --
the options, and what the traffic or the crowd of its own would do: its weights, whether the road is clear, how it grades
the hit. The traffic's and the crowd's own random stream comes with the choices it draws for; a policy that draws from it,
and from nothing else, keeps them the same for the same seed. `FDreamCityTrafficPolicy` and `FDreamCityCrowdPolicy` are their
own, and what they answer with none set.

`SetPolicy` on the traffic or crowd component (or its simulation) sets one from the next decision on and keeps it when
they are made again; none puts their own back. Trains of their own decide nothing: where a train is is its timetable's, but
for what its behaviour tells it -- to stand longer at a station or pass it by, to hold, slow or stop (`Behaviour.md`).

A vehicle or a person with a behaviour (`Behaviour.md`) has it answer first: where its states set a rule for the decision,
the rule's answer is the one taken; where none does, the game's policy's, or their own.

## Places

`FDreamCityPlaces` (`DreamCityPlaces.h`), made with the city's graphs (`GraphsOf`), is where people and vehicles go: each
point of the asset (`Runtime.md`, What the asset keeps) as a place -- but those whose tags `DreamCity::Places::NotPlaces`
lists, a rail along a kerb, a signal head, a lamp -- a street's or one over a shop's front -- a screen and an advert, which are no place to go to
(`DreamCity.Agents.Places.ALampOverAShopOrAStreetIsNoPlaceToGoTo`) --
and every point someone uses of how its pieces are used (`UDreamCityData::Interaction`; Kits.md, How a piece is used) -- a
bench's seats, a ledge's, a shelter's, a machine's -- tagged its kind and its own tags, at the point, its item and which of the
item's points it is kept with it (`FDreamCityPlace::Item`, `Spot`; `DreamCity.Interact.Places.EveryPointSomeoneUsesIsAPlace`); each
with the lot it is on and what that is for, where it is
reached on foot -- the nearest walkway at its level within 40 m that is not a crossing -- and, a lot's, by road -- the
nearest lane within 60 m. Places are found by what their lot is for (`OfUse`), by tag (`WithTag`), by the story their lot is
in (`OfStory`), or by a goal, a use or else a tag (`OfGoal`); `Choose` draws one of the nearest few to someone, the nearer
the likelier, from their own randomness. Along each walkway and lane it knows what the lots there are for and their
district (`UseAlongWalk`, `DistrictAlongLane`).

Of their own, the crowd and the traffic send the people and vehicles they make somewhere -- the crowd every one of them, the
traffic a share (`TripShare`) -- to where the city's people's routines have them at the hour (`Life.md`, Routines: to work in
the morning, a cafe at lunch, home at night), by the shortest way (`FDreamCityCrowdSim::SetGoal`, `FDreamCityVehicleSim::SetGoal`, on the walk graph's and
the lane graph's A*). Someone come to a door goes in and is gone; to a seat, a stop or a park, stays a while (`MinStay`,
`MaxStay`) and goes on somewhere else; to a station's way up, goes by train to another station of its line (`Transit.md`).
A vehicle parks in a free spot near (`ParkReach`) where no player is near, else
drives on until none sees it and goes. Those whose behaviour sends them somewhere (`Person.GoTo`, `Vehicle.DriveTo`) or says
which way they go go as it says (`Behaviour.md`). Whose trip it is, and what it was drawn from, is their own: the same seed
makes the same trips.

## Where and when

A crowd's and a traffic's `DensityRules` (`FDreamCityDensityRule`) say how many come where and when, and of what types: along
the lots for some uses, in some districts, from one hour of the city's clock to another, a factor of `Density`, and a factor of
each type's weight (`TypeWeights`, by the index of the component's types; 0 never). Every rule that holds counts, factor by
factor. As the hour changes which hold, each walkway and lane is made busier or quieter (`FDreamCityPlaces::Density`): new
people and vehicles come as many as it says, of the types it says; those about stay until they go. By default a crowd is a
third as busy at night, busier by shops and offices by day, quieter among homes and by works; a traffic a third as busy at
night, busier by offices and works as they open and close.

A crowd's sidewalks are not all alike, rules or none: each takes a share of `Density` by its length, as the city says in its
`.dct` -- `Crowd = crowd(Main = 2, ShopDoors = 0.08, HomeDoors = 0.02, Station = 1.5, Crossing = 0.3, Night = 0.6)`, what it
does not say as here (`FDreamCityCrowdLevels`, `DreamCityCrowdLevels.h`; `UDreamCityData::Crowd`) -- and the rules' factors
over it. A side street of two lanes or fewer, with no doors onto it, far from any station or crossing, takes 1; a street of
four lanes or more `Main` times as much, straight between by its lanes, the lanes the city laid along it; each door into a
shop onto its side of the street, to 100 m, `ShopDoors` more of that, each into a home `HomeDoors` (`City.md`, Ways out);
at a station's way up `Station` more, less farther off, none 150 m away, and at a crossing `Crossing`, none 30 m away
(`DreamCity::CrowdLevels::Base`). A sidewalk with shops on it loses as much of its crowd as `Night` says of its shops shut
at the hour, by the table their fronts are lit by (`Kits.md`, Lit windows): all of it by day, less than half at midnight;
a street of no shops none (`DreamCity::CrowdLevels::AtHour`). So a main street of shops by a station is busiest, a side street
of homes quietest, and a shopping street empties as its shops shut, while `Density` stays how many come to a kilometre of
the city's walkways and a project's rules keep their meaning. The traffic's lanes take no share of their own
(`DreamCity.Crowd.Density.AStreetOfAHigherClassIsBusier`, `MoreShopDoorsMakeAStreetBusier`,
`AtNightAShoppingStreetEmptiesAsItsShopsClose`, `NearAStationItIsBusier`). A crowd level that is negative, a `Night` over 1,
or anything else said in `crowd(...)` is an error (DCT2006, DCT2004).

## The people the city knows

Someone a crowd makes along a home -- a lot whose `Use` is `Home` -- is one of its residents (`GetResident`): as many as its
floors hold, a household to 40 m2 of them, each with looks and a gait of their own drawn from who they are, never two of the
same out at once. A crowd's **cast** (`Characters`, a `UDreamCityCast` asset, `DreamCityCast.h`) are the people of a story:
each with a name, a type of the crowd's `People`, a home -- the story of their lot, a plot's `Story` (`City.md`, Plots) -- and
their day, stops each from an hour to an hour at the lot of a story or the place for a goal nearest them, in it or standing by
it. They are always somewhere, near the players or not: in their home or wherever their day has them, or out walking there,
never taken away however far the players go (`FindCastMember`).

## Over a save

`CaptureState` on the city's agents gives what a world's city agents keep over a save (`FDreamCityAgentsState`), for a game to
keep in a save game of its own: the clock -- its time, how fast it runs, whether it stands or holds the hour -- the round, and,
by each component's path in the world, what each keeps (`IDreamCityAgentsSaved`): a traffic its parked cars, taken or parked; a
crowd where its cast are; trains how late each runs; a city's interaction component the points held of its city and its
pieces as they stand, a point component the points it holds (`Interaction.md`, Over a save); and, by a key of its own, what else of the world
keeps something (`AddSaved`): its shops those a game set open or shut (`Life.md`). And what moves, written as it is: a traffic's vehicles on the roads,
where each is going, the buses and trams and who rides them, the cars knocked loose where they lie; a crowd's people, the cast
and the residents among them; the people on the trains' stairs, platforms and cars. `RestoreState` takes it back: the clock at
once, each traffic, crowd and trains made again for it as it next ticks, and what moved going on from where it was -- where
no behaviours run, every step after a load the step there was after the save. A crowd ticks after the traffic beside it, so that it crosses by where
the traffic's vehicles are that frame, given back by a save or not.

What a save does not keep: behaviours start again from their beginning, and what was an actor near the players is made one
again -- someone knocked down is back on their feet, a car driven as a body back on its lane; a car a player took is the
game's to keep. A save written for other roads, walkways, places or lines -- the city baked again since -- makes what moves
again round the players, as at the start; so does a traffic's save written before its vehicles kept their lamps and
signals, the traffic's vehicles filling the lanes again; one taken before what it gave back is made is the one given.

## What they cost

`stat DreamCity` shows what a world's traffic, crowd and trains cost a frame -- their steps, their actors near the players, their
drawing, their behaviours and trips, and the world's interaction holding and finding the points someone uses -- and how many
vehicles, people, passengers, behaviours and points held there are; under Unreal Insights
each is a CPU scope of the same name (`DreamCityAgentsStats.h`). Recording, the Visual Logger draws the way each near the players
goes (`LogDreamCityAgents`). A traffic works out every vehicle's speed on every core, each from where everything was at the
step's start, the same on any number of them; a crowd every person's speed and side so too, then what they are let do at the
roads -- which their behaviours may answer -- one after another, and with `bStepAhead` it begins its next step as its tick
ends, on other threads while the rest of the frame goes on (`Crowd.md`, Walking). Only the instances that moved are sent to
be drawn.

`CityPerf.Xindu.WhatTheCityAgentsCostAFrame`, apart from the tests, measures it on the project's Xindu round a player walking a
loop of its middle, and writes `Saved/DreamCityPerf/Xindu.md`. On 2026-10-18, the components as they come -- some 160 vehicles
and 250 people -- cost 0.3 ms a frame, 2.5 at worst; busy -- 550 vehicles, 900 people -- 1.1 ms, 3.4 at worst, drawn as instances.

## Active areas

Where a game sweeps (its regions as it closes them in), what is further out can step less: each source -- a sweep, a camera
-- sets the area its agents step every step in, in place of what it set before (`UDreamCityAgentsSubsystem::SetActiveArea(
Source, Center, Radius, OutsideEvery)`, `ClearActiveArea`); an area whose source is gone goes with it. Out of every area set,
people and vehicles each step once every `OutsideEvery` steps (4 by default), by turns by their numbers, never all on the
same step, as far as that many steps take them, and drawn going between over all of them: as far a second as ever (measured
on the test grid, people 99.9%, vehicles 98.6%). A vehicle out of them changes no lane; one driven or walked from outside,
or someone at a point someone uses, steps every step wherever they are. With none set, all every step, the same as ever to
the last draw (`DreamCity::Agents::StepEveryAt`, `StepsOn`, `AlphaOf`).

Out of them, the crowd's people cost less again: none is an actor, however near a player, but one off the walkways till
they are back on them; none takes a stimulus -- a reaction under way goes on to its end; and a behaviour runs as many times
less often again as they walk, far off (`FarThinkRate` over `OutsideEvery`), but when something wakes it. Measured on the
test grid, a behaviour run twice a second ran 12 times in 6 s with no area, 3 times out of one walking once in 4 steps.
And the traffic's vehicles: one come where its trip took it looks for no spot to park in out of them, but drives on until no
one sees it and goes (Traffic.md, `TripShare`); one a behaviour tells to park, parks.

## The city's clock

`UDreamCityAgentsSubsystem` (`DreamCityAgentsSubsystem.h`) is a world's, in a game and in Play In Editor. Its clock is the
one the traffic, the crowd and the trains all move by: the lights turn by it, the trains keep their timetable by it, and a
traffic or crowd made later starts where it is, so its lights are where they would have been.

| | |
| --- | --- |
| `GetTime` | seconds since the round began |
| `SetTimeScale` | how fast it runs against the world: everything of the agents runs faster or slower with it |
| `SetPaused` | it stands, and the agents keep where they are; what is in the physics scene is the physics scene's |
| `GetHourOfDay`, `SetHourOfDay` | the hour it is, running from where it is set at a day every `DayLength` |
| `HoldHourOfDay`, `ReleaseHourOfDay` | the hour stands -- the agents run on, the day does not -- and runs on again |
| `ResetRound`, `GetRound` | the clock back at 0 and the hour at the start, every traffic, crowd and trains of the world made afresh as they tick next -- vehicles taken, parked cars knocked away, people down, all as at the start; and the world's interaction every piece back as it was baked, every point let go (`Interaction.md`, Put back) |

How it starts is the project's: **Project Settings → Plugins → Dream City Agents** (`UDreamCityAgentsSettings`): the hour
a round begins at, how long a day lasts on the clock, whether the hour is held and at what, how fast the clock runs.

It is the world's city clock (`IDreamCityClock`, `DreamCityNight.h`), the one a city's night goes by too (`Runtime.md`, By
night): where a level's sun says the hour -- when it is first seen and whenever it moves -- or a city's night is set to an
hour of its own, the clock is set to it, and between, the night goes by the clock; so the windows are lit, and the agents
move, by one hour.

A game with a time of its own -- a day and weather system -- gives it as the city's: `SetTimeSource` takes an object that
implements `IDreamCityTimeSource` (`DreamCityTimeSource.h`; Blueprint too), asked each frame for the hour, the day, whether it
runs and how hard it rains, and for a count it moves on whenever its time jumps -- slept through, skipped, loaded. While it
is set the clock follows it: `SetHourOfDay`, `HoldHourOfDay` and a level's sun no longer set the hour, and the night goes by
the source, not the sun (`IDreamCityClock::IsClockDriven`). An hour that is none, not 0 up to 24, is said and not taken
(`DCL1002`); a source set over another is said (`DCL1001`). `GetRain` passes on its rain -- else the rain a game sets
(`SetRain`), -1 where neither says -- and `IsRaining` whether it rains as the city's people take it, from 0.15 till below
0.05 again (Life.md, Rain).

The time jumps where the source says so, or where the hour is set a quarter of an hour or more from where it ran
(`GetTimeJump`: its count, how many hours, and whether to deal again). A traffic and a crowd then deal again what no player
sees -- who is out and where, which cars are parked -- for the new hour, a few a step, never taking from before a player's
eyes, when the jump was `CatchUpHours` or more (**Dream City Agents**, half an hour), or the source asked for it; and
`RedealCity(bEvenSeen)` asks for it whatever the jump, even before a player's eyes where `bEvenSeen`
(`DreamCity.Life.Time.TheCityClockFollowsAGamesTimeSource`, `DreamCity.Life.Time.AJumpDealsAgainWhatNoPlayerSees`).

## Finding one another

Every traffic, crowd and trains component is the subsystem's while it is registered (`FindAgents`). A crowd crosses by
the traffic it is given, else the one on the same actor, else the first in the world driving the same city
(`UDreamCityCrowdComponent::GetTraffic`). `GetViewers` gathers the players' points of view once a frame for all of them.

## In the way

What moves fast among the agents and what stands in their way is gathered by the world's agents from whoever says it.
`SetMovers(Source, Movers)` gives Source's movers in place of what it said before -- a traffic says its vehicles near the
players each frame -- and `GetMovers` all of them, every source's, the players' pawns besides (`FDreamCityMover`: its actor,
its middle on the ground facing the way it faces, half its size, how fast it goes): what the world's interaction makes a
city's pieces ready by before something hits them (`Interaction.md`, Knocked over). `SetBlockers(Source, Blockers)` gives what
stands in the way where it should not -- the world's interaction, its pieces knocked over or moved -- as boxes
(`FDreamCityBlocker`: its middle and the way it is turned, half its size), and `GetBlockers` all of them, with a count of
their changes (`GetBlockersRevision`): a traffic keeps short of one that lies across its lanes, a crowd's people keep round one
on their walkways. Both take where it lies on the ground as `DreamCity::Agents::FootprintOf` says, however it is turned: the
box's shadow straight down, along the axis that runs furthest across the ground -- a lamp knocked over lies along what was
its height. A source gone, what it said goes with it. What a navigation is made again by, the world's interaction tells as
well: `OnAreaChanged` the box a piece stood in and the box it stands in now, as it is moved, knocked over or broken;
`OnDoorAccessChanged` the doors opened, shut or locked; and `ForEachObstacle` what of a city stands in the way within a box
now (`Interaction.md`).

What of a mesh takes the ground under a height, as it stands, is `DreamCity::Agents::FootprintBelow(Mesh, Where, Height)`:
boxes in the world, square to its axes, no higher than Height over the mesh's lowest point -- of the simple shapes it collides
with (a kit's boxes storey by storey, an imported mesh's UCX boxes or convex hulls) each that reaches down under it, and of a
mesh with none one box round its vertices under it, where they can be read, else round its bounds. What a mesh is made of is
read once and kept; where it stands is taken each time, so a lamp standing takes the ground of its post and not of its arm
over the road, and knocked over all of its length (`DreamCity.Agents.FootprintBelow.WhatAMeshHasUnderAHeightAsItStands`).
The navigation marks a piece by it (`Navigation.md`, What moves), as high as a person.

## What happens

What happens to the agents is told as an event (`FDreamCityAgentEvent`): a gameplay tag under `DreamCity.Event`, the
time on the city's clock, where, to whom and by whom, how fast, which line, train and station, and a payload for anything
more. `OnEvent` (Blueprint) and `OnAgentEvent` (code) hear every one as it happens; `GetRecentEvents` holds the last 64.

| Tag | |
| --- | --- |
| `DreamCity.Event.Vehicle.Hit` | a vehicle near the players hit by something moving, first in a while: `Actor` the vehicle, `Other` what hit it, `Speed` how fast that came |
| `DreamCity.Event.Vehicle.Taken` | a vehicle taken by a player |
| `DreamCity.Event.Vehicle.Unparked` | a parked car knocked out of its spot |
| `DreamCity.Event.Person.Hit.Stagger`, `.KnockDown`, `.Thrown` | someone hit, as they took it: `Actor` the person, `Other` what hit them, `Speed` how fast it came at them |
| `DreamCity.Event.Person.Dodged` | someone running out of the way of what comes at them |
| `DreamCity.Event.Train.Arrived`, `.Departed` | a train standing at a station, and leaving it: `Line`, `Train`, `Station`; `Location` its front car |
| `DreamCity.Event.Round.Reset` | a new round |
| `DreamCity.Event.Vehicle.Honk` | a vehicle near the players sounding its horn, as its behaviour says |
| `DreamCity.Event.Person.Fled` | someone running from something, as their behaviour says: `Location` what from |
| `DreamCity.Event.Vehicle.Crashed` | a vehicle near the players come together hard with another or with what does not move: `Actor` the vehicle, `Other` what, `Speed` how fast across where they touch |
| `DreamCity.Event.Person.Reacted` | someone near the players reacting to a stimulus: `Actor` the person, `Location` the incident's, `Payload` what they do (`FDreamCityStimulusEvent`) |

The world's interaction tells its own among them -- a point used and lost, `DreamCity.Event.Spot.*`; a piece knocked,
taken, moved or broken, `.Piece.*`; a door opened, shut or keeping someone out, `.Door.*` (`Interaction.md`).

Matching a parent tag hears everything below it: `DreamCity.Event.Person.Hit` every hit, `DreamCity.Event` everything.
The questions agents' behaviours are asked, `DreamCity.Decide.*`, are sent to the behaviour alone, and never told.

`SendToAgent` and `SendToAll` send an event to agents' behaviours, `FindAgent` finds the agent an actor is
(`Behaviour.md`).

## Stimuli

What the city's people react to (Life.md, Reactions) the world's agents hold: `ReportStimulus(Tag, Location, Instigator,
Direction, StrengthScale)` reports one of a kind under `DreamCity.Stimulus`, as far, as strong and for as long as its kind
says, taken in by the next step that asks -- in the order reported, so the same reports between the same steps are the same
stimuli -- and `GetStimuli` gives them, those over let go. An event told (`Tell`) that the table names is reported as the
stimulus it is: by its tag's name and every one below it, as much of the stimulus's strength as the row says, and, where
it names one, only where a bool of the event's payload of that name is true -- a door's `bForced`. The project's settings
(Dream City Agents, Reactions) give kinds of their own over the library's, by tag, and rows of their own over the library's,
by event; a game adds its own stimulus under `DreamCity.Stimulus` and a kind for it. A new round, or a save taken back, and
there are none.
