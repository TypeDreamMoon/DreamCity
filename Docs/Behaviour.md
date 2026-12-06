# Behaviour

What a vehicle, a person or a train of the city does beyond how it moves is its **behaviour**: a StateTree each one runs of
its own. The simulations stay as they are (`Traffic.md`, `Crowd.md`, `Transit.md`) -- following, keeping their side, the
timetable, the same every run -- and ask the behaviour where they decide (`Agents.md`). The code is `DreamCityBehaviour.h`
and `DreamCityAgentSchema.h` in `DreamCityAgents`, `DreamCityVehicleBehaviour.h` and `DreamCityTrainBehaviour.h` in
`DreamCityTraffic`, `DreamCityPersonBehaviour.h` in `DreamCityCrowd`.

## Giving them one

A behaviour is a StateTree asset of one of three schemas: **Dream City Vehicle**, **Dream City Person**, **Dream City
Train**. Set it on the component, and over it on each type of agent:

| | Every one | Each type, over that |
| --- | --- | --- |
| Traffic | `Behaviour` | each of `Vehicles`' `Behaviour` |
| Crowd | `Behaviour` | each of `People`'s `Behaviour` |
| Trains | `Behaviour` | `LineBehaviours`, by the line's name |

Each is a StateTree with its parameters: one tree can be a hurried driver on one type and a careful one on another. A type
with none takes the component's; with no behaviour anywhere, agents do what their simulation does, as before. Changing a
behaviour in the editor makes the agents again.

## Written as text

With DreamStateTree in the project, a behaviour can be written as text (`.dtr`) and built into its StateTree asset. Every
schema and node of the city's has the name the text uses (`Schema=Person`; `WayRule`, `DreamCity.Hour`, `Hour` -- a
schema's trees find its own nodes and the shared `DreamCity.` ones without their namespace), and the bool parameters of a
node can be written without their `b`. `DreamCityStateTreeEditor`, built only where DreamStateTree is there, tells the text
the payload of each question (`on Cross` reads `Event.bClear` with no payload type written) and of the city's events.

The plugin's own behaviours are written so, in its `DTree/` folder, built into its content:

| | |
| --- | --- |
| `Behaviours/ST_PersonReactions` | someone taking a hit step by step, as they would of their own, and playing what they do about a stimulus near the players -- cowering, a phone up, looking at it: a person's behaviour to start from |
| `Behaviours/Duties/ST_Delivery`, `ST_Sweeper`, `ST_Freight`, `ST_Emergency`, `ST_Patrol` | the vehicles on duty (Traffic.md, Duties): what a type with that duty and no behaviour of its own runs |
| `Behaviours/Examples/ST_CarefulPedestrian` | someone asked at every crossing, stepping onto a road only with `Spare` seconds to spare |
| `Behaviours/Examples/ST_CatchingUpTrain` | a train asked at every station, passing it by while it is more than `Late` seconds behind its timetable |
| `Behaviours/Examples/ST_Commuter` | someone with a day: in the morning by whatever line stops nearest them (`Board`), in the evening home through their door, between now and then a seat of their own for `Sit` seconds (`Use`), slower by the shops (`LotUse`) |
| `Behaviours/Examples/ST_BenchSitter` | someone who likes a sit: early in the day on a seat under a shelter (`Use` with `Tags`), by day on any seat but a bench someone lies on (`Spot Kind`), reading what they hold (`Held Spot`) |
| `Behaviours/Examples/ST_Unflappable` | someone asked what they do about every stimulus they feel (`React Rule(Ask)`), running only from what panics them and taking no notice of the rest |
| `Behaviours/Examples/ST_Routine` | someone who keeps their routine and makes a little more of it: a worker at lunch slower by the cafes while they are open (`Routine`, `Activity`, `Shop Open`), a nightowl out at night on a seat, anyone hurrying in the rain (`Raining`) |
| `Behaviours/Examples/ST_Driver` | a driver whose temper its parameters set -- `Speed`, `Headway`, `Politeness`, `Patience` before it sounds its horn near the players -- slower and further back by the shops: a hurried one on one type, a careful one on another |

Each of them is also a round trip, kept in the plugin's `Tests/Corpus/`: built and decompiled, it is the text kept for it there
-- what DreamStateTree makes of the city's nodes, so a node renamed or a default changed shows -- and that text builds again
into a tree that decompiles to the same (`DreamCity.Behaviour.Text`, run where DreamStateTree is).

```
StateTree(Name="Behaviours/ST_PersonReactions", Root="Plugin.DreamCity", Schema=Person)
{
    Tags = { DreamCity.Event.Person.Hit; DreamCity.Event.Person; }

    State Root {
        do HitRule(AsGraded, ReactOfTheirOwn = false)
        -> Staggering on Stagger
        -> Falling on KnockDown
        -> Limping on Thrown
        -> Reacting on Reacted

        State Walking { do Wait(Forever = true) }
        State Staggering {
            on Stagger
            if Tier(Near)
            do Stagger
            -> Walking
        }
        ...
    }
}
```

## How they run

Every agent of a type with a behaviour runs one from when it comes to when it goes; a vehicle or a person running between
far off and near the players keeps it. Behaviours run in the simulation's fixed steps: near the players -- an actor -- every
step; far off `FarThinkRate` times a second (1), each at a step of its own; and any agent sent an event at the step after.
A behaviour's time is its simulation's, so it stands with the city's clock and runs faster with it. What a behaviour draws
at random comes from the agent's own randomness -- its seed is its traffic's, crowd's or trains' and its Number -- as does
StateTree's own (a child state chosen at random, a random delay on a transition): the same seed and players make the same
city.

Every behaviour has the same context:

| | |
| --- | --- |
| `Agent` | the agent as it is now (`FDreamCityAgent`): `Kind`, `Number` (who it is for as long as it lives), `Type` (its type's index; a train's line), `Location`, `Forward`, `Speed` (cm/s), `Tier` (`Far`, `Near` -- an actor -- or `Body` -- in the physics scene, or reacting to a hit), `Standing` (s) |
| `City` | the baked city |
| `Clock` | the world's city agents (`UDreamCityAgentsSubsystem`): the clock, the round; none outside a game |
| `Actor` | the agent's actor near the players; none far off. Of the schema's `ActorClass` |

## Rules: deciding without running

Where an agent decides (`Agents.md`), its simulation does not run its behaviour to ask it. A behaviour's states **set
rules** -- turn towards home, never cross -- that hold while the state is active, and the simulation reads the rule that
holds where it decides: a task setting a rule sets it as its state is entered and takes it away as it is exited; of one
type of rule the one set last holds, so a state's rule holds over one above it. With none set, the agent decides as the
game's policy says, or as its simulation of its own would. Rules cost nothing where they are read: thousands of people far
off follow their behaviours' rules at every junction.

A rule can also say how an agent moves while it holds: drive at half speed, stand where you are.

## Asking: a question answered at once

A rule set to `Ask` has the agent's behaviour asked instead: sent the question as an event, `DreamCity.Decide.*`, its payload
what to choose from, it runs at once -- no time passing for it -- and the state the event takes it to gives the answer. With
no answer, the agent decides as it would with no rule.

| Event | Payload | Answered by |
| --- | --- | --- |
| `DreamCity.Decide.Vehicle.Turn` | `FDreamCityTurnQuestion`: `Lane`, `Movements`, `Turns`, `Weights` | `Vehicle.AnswerTurn` |
| `DreamCity.Decide.Person.Way` | `FDreamCityWayQuestion`: `Edge`, `Node`, `Ways`, `Kinds`, `Weights` | `Person.AnswerWay` |
| `DreamCity.Decide.Person.Cross` | `FDreamCityCrossQuestion`: `Crossing`, `bClear`, `bLights`, `Light`, `LightLeft`, `Takes`, `bTrafficClear`, `bJaywalk` (away from the crossings: no lights, `bTrafficClear` for the gap they want) | `Person.AnswerCross` |
| `DreamCity.Decide.Person.TakeHit` | `FDreamCityTakeHitQuestion`: `By`, `Speed`, `Graded` | `Person.AnswerHit` |
| `DreamCity.Decide.Person.Dodge` | `FDreamCityDodgeQuestion`: `From`, `When`, `Away`, `Speed` | `Person.AnswerDodge` |
| `DreamCity.Decide.Person.React` | `FDreamCityReactQuestion`: `Stimulus`, `Incident`, `Origin`, `Tier`, `Felt`, `Distance`, `Reaction` | `Person.AnswerReact` |
| `DreamCity.Decide.Train.Stop` | `FDreamCityStopQuestion`: `Station`, `Dwell`, `Delay` | `Train.AnswerStop` |

A behaviour answers with a state that needs the event to be entered, its tasks answers that are done as they start, and a
transition from a state above it to it on the event; done, it goes back. Within the one run StateTree takes it there, has
it answer, and back to a state it was in, whose rules are set again:

```
Root                         Turn Rule (Ask);   on DreamCity.Decide.Vehicle.Turn -> Answer
├── Drive                    Wait (for ever)
└── Answer                   needs DreamCity.Decide.Vehicle.Turn;   Answer Turn (Left);   done -> Drive
```

Children of the answering state can choose between answers by conditions on the payload (`Event.Clear`, say). A person
coming up to a road is asked every step until they are let over, so a crossing rule that asks runs the behaviour often.

## What they can use

What every behaviour can use, besides StateTree's own nodes (but the engine's Random condition, and a Delay with a random
deviation: they draw from randomness of their own, and do not compile in a behaviour of the city's):

| Node | | |
| --- | --- | --- |
| Hour | condition | between `From` and `To` on the city's clock, past midnight where `To` is the smaller |
| Hour Held | condition | the city's clock holds the hour |
| Round | condition | the round is from `Min` to `Max` |
| Chance | condition | true `P` of the times asked, drawn from the agent's randomness |
| Tier | condition | the agent is from `Min` to `Max` near the players |
| Player Within | condition | a player is within `Distance` |
| Player Sees | condition | a player may see the agent, within `Distance` |
| Standing For | condition | the agent has stood still `Seconds` or longer |
| Type | condition | the agent is one of `Types` |
| District | condition | the lots along the way the agent is on -- a person's walkway, a vehicle's lane, the nearest within 30 m -- are in `District`, by its name in the .dct (`DreamCity::Agents::WhereIs`) |
| Lot Use | condition | the lots along the way the agent is on are for `Use` -- `Shop`, `Home`, whatever the zoning says |
| Raining | condition | it rains as hard as `Least` or harder, as a game's time source says (`Agents.md`, The city's clock); never with none |
| Routine | condition | a person: they keep `Routine`, by its name in the city's life (`Life.md`, Routines) |
| Activity | condition | a person: their routine has them at `Activity` now -- `Home`, `Commute`, `Work`, `Lunch`, `Errand`, `Leisure`, `Night`, `Wander` |
| Shop Open | condition | a person: the city's shops of `Category` are open now, by its hours for them |
| Clock | evaluator | `Time`, `Hour`, `Round`, `bHourHeld`, `TimeScale` |
| Self | evaluator | `Number`, `Type`, `Location`, `Forward`, `Speed`, `Tier`, `Standing` |
| Nearest Player | evaluator | `Pawn`, `Distance`, `Direction`, `bSees` |
| Last Event | evaluator | the last of the city's events the agent was sent: `Tag`, `Other`, `Speed`, `Time`, `Location` |
| Wait | task | `Duration`, give or take `Deviation` drawn from the agent's randomness, or for ever. Far off it ends no sooner than the run after |
| Tell | task | tells the city `Tag`, with `Payload`, where the agent is and its actor: once the behaviour is done running |

A vehicle's:

| Node | | |
| --- | --- | --- |
| Turn Rule | rule | which way at junctions: `Weighted` (as the traffic would, by `StraightWeight`, `LeftWeight`, `RightWeight`, `UTurnWeight` times its chances), `Straight`, `Left`, `Right` (where it can), `Toward` (the way whose lane on ends nearest `Target`), `Ask`; with what the traffic knows of its roads, `Sweep` (onto the lane its sweepers went along longest ago: round every way on before any again), `Within` (only onto lanes along `District` -- none, its type's `Zone` -- or with both ends within `Margin` of it and a way on from them that keeps so, back towards it where none is), `MinRank` (never onto a road whose rank is lower than `Rank` where there is another way); `bAvoidDeadEnds` |
| Drive | rule | `SpeedFactor`, `HeadwayFactor` -- shares of what it would --, `Politeness` (below 0, the traffic's), `ChangeLanes`; `MaxSpeed` (km/h, 0 for the road's), `Side` (cm over to the kerb in its lane), `bKerbLane` (over to the lane by the kerb, and kept to it) |
| Siren | rule | it has the way, its extra lamps on, `DreamCity.Event.Vehicle.Siren` told and the siren heard; off while it stands pulled over (Traffic.md, Duties) |
| Hazards | rule | its hazard lights on |
| Beacon | rule | its extra lamps on |
| Stop At | rule and task | it pulls over and stands, `Dwell` s give or take `Deviation`, as near as it may stop to the way into one of the nearest few places for `Goal` (`bOpenShops`: of a shop open now or within the hour), the lot whose story is `Story`, or where it was sent (`bCall`, as long as it was sent for); `Side`, `bHazards` (on as it stands), `Reach` (sent there, with no room within it as the others leave it, it stands where it must on its lane, off the crossings and short of the line; where its lane has none at all, on another kerb lane going the same way within twice it), `Tag` (told as it stands and goes). Done once back in its lane; failed where there is nowhere to stop |
| On Call | condition | it was sent somewhere (`Dispatch`) and is not done there yet |
| Swept | condition | it has swept `Least` lanes or more (`Sweep`) |
| Hold | rule | stops where it is and stays stopped |
| Leave | rule | goes the first step no player sees it |
| Honk | task | tells `DreamCity.Event.Vehicle.Honk`, for a sound. Near the players |
| Drive To | rule and task | it drives to one of the nearest few places for `Goal`, or the lot whose story is `Story`, by the shortest way; `bPark`, it parks near there where no player is near. Done as it comes |
| Answer Turn | answer | a movement by `Index`, or below 0 the first that turns as `Turn` |
| Road | evaluator | `Track`, `bInJunction`, `RoadRank`, `Light` (the light for its way at the junction ahead), `ToStopLine` |
| Light | condition | the light ahead shows `Light` |
| Road Rank | condition | its road's class's rank is from `Min` to `Max` |
| Speed Above | condition | faster than `Speed` |

A person's:

| Node | | |
| --- | --- | --- |
| Way Rule | rule | which way on at the end of a walkway: `Weighted` (by `AlongWeight`, `CornerWeight`, `CrossingWeight`), `Toward` (`Target`), `StayOnBlock` (never over a road; back where there is no other way), `AvoidCrossings`, `Ask` |
| Cross Rule | rule | when they step onto a road, at a crossing or away from one: `Clear` (with `Margin` to spare at lights; below 0, the crowd's), `Always`, `Never`, `Ask` |
| Jaywalk Rule | rule | how they cross roads away from the crossings: how likely they are to, from each stretch of sidewalk they come onto (`Share`), the gap in the traffic they want (`Gap`), the most lanes they cross so (`MaxLanes`); below 0, the crowd's |
| Hit Rule | rule | how they take a hit: `AsGraded`, `AtMostStagger`, `AtMostKnockDown`, `Ignore`, `Ask`; `SpeedScale`; `bReactOfTheirOwn` |
| Dodge Rule | rule | whether they run from what comes at them: `Always`, `Never`, `Ask`; `FromSpeed`, `Clearance` |
| React Rule | rule | what they do about a stimulus they feel (Life.md, Reactions): `AsDecided`, `AtMost` (felt no harder than `Most`), `Ignore`, `Ask`. Far off as near |
| Pace | rule | how fast they walk, `Factor` of their pace; `bRun` |
| Stand | rule | they stand where they are |
| Follow Routine | rule | they go where their routine has them now (Life.md, Routines), whatever else of their behaviour would send them somewhere: a `Go To` or `Use` of theirs set aside while it is on |
| Turn Back | task | back the way they came, at once: on a crossing too |
| Flee | rule and task | they run, going on by the ways away from `From` (`FromActor`'s place, where set), until `Distance` from it; tells `DreamCity.Event.Person.Fled` |
| Stagger, Fall, Limp, Get Up | task | a step of how they react to a hit, for `Duration` (their own, at 0), pushed by `Push` or by what last hit them. Near the players |
| Play Animation | task | they stand and play `Animation`, looping or not, for `Duration`. Near the players |
| Cower, Phone, Look At | task | they stand reacting to a stimulus for `Duration` -- as long as the state is, at 0: cowering, a phone up (`Call`, or `Film` turned to it), looking at it -- their kind's `Poses` of `cower` and `phone` played. Near the players |
| Go To | rule and task | they go to one of the nearest few places for `Goal` -- a lot's use or a place's tag -- or the way into the lot whose story is `Story`, by the shortest way, and stand there; `bEnter`, they go in and are gone -- through its door, near the players opened for real, or kept out by its lock and staying there (`Crowd.md`, At a point someone uses). Done as they come; `Place` the place chosen |
| Use | rule and task | they take a place for themselves -- of those for `Goal` with every one of `Tags`, a seat, a stop, a lot's use, the nearest within `MaxDistance` they may have -- go to it and are there; one that is a point someone uses is held for them in the world's interaction until the state is left or they go, nobody else's, and they sit, lean or lie on it (`Crowd.md`, At a point someone uses); any other place is everyone's. `bThere` once they have come; it fails where none is free, and where they are put off one |
| Spot Kind | condition | they hold a point someone uses of `Kind` -- any where none -- on their way to it, or, `bThere`, at it |
| Held Spot | evaluator | `bHolds`, `Kind`, `Location`, `bInUse`, `bThere`, `Tags` of the point they hold |
| Board | rule and task | they go by `Line` -- a rail line's or a bus or tram line's name; none for whatever stops nearest them -- from the nearest way up to one of its stations or the nearest of its stops, to `To`, a station or stop of it by name, or one drawn for them: they walk there, and as they come are handed to the trains or to what stands at the stop, leaving the crowd; at the other end they are back, going on. It fails where no such line has a station or stop they can walk to |
| Answer Way, Answer Cross, Answer Hit, Answer Dodge, Answer React | answer | |
| Walkway | evaluator | `Edge`, `Kind`, `Place`, `ToEnd` |
| Walk Place | condition | they are `Waiting` at a kerb, `OnCrossing`, `OnSidewalk`, `Jaywalking` over a road away from its crossings, or `Off` the walkways |
| Hit Grade | condition | the last hit they took was taken as `Grade` |
| Reaction | condition | they react to a stimulus as `Reaction`; `None`, to none |

Someone whose hit rule has them not react of their own is held where they stand when hit, for their behaviour to have them
react step by step: on `DreamCity.Event.Person.Hit.*`, a state of Fall, then Get Up, say. Held and told nothing for a
second, they go on of their own. Someone of the game's own (`IDreamCityCrowdPerson`) takes the steps where it implements
`React`, and plays an animation standing where it implements `SetCrowdAnimation`.

A train's:

| Node | | |
| --- | --- | --- |
| Stop Rule | rule | what it does at a station it comes to: `Stop` (standing `ExtraDwell` longer than its timetable says), `Skip` (not standing), `Ask` |
| Hold | rule | it stands at the station it stands at, or at the next it comes to |
| Slow Order | rule | between stations it goes `Factor` of its timetable's speed |
| Halt | rule | it comes to a stand where it is, and stands |
| Answer Stop | answer | `ExtraDwell`, `bSkip` |
| At Station | condition | it stands at `Station`, or any below 0 |
| Delay Above | condition | it is more than `Seconds` behind its timetable |
| Train Place | evaluator | `Line`, `Train`, `Station`, `Speed`, `Along`, `Delay` |

Told so, a train goes by its timetable from where it is, later: held 2 min at a station, it comes to every station after 2 min
later than the timetable says. Passing a station by, it gets ahead of it. A train later than the one ahead of it on its way
keeps its distance: it slows as it comes within the distance it would brake in and stands 30 m behind it, so a train held
holds up those behind it. A train told nothing is on its timetable to the instant, as with no behaviour. A train's
behaviour hears `DreamCity.Event.Train.Arrived` and `.Departed`.

## Events

Someone sent somewhere (`Go To`, `Drive To`) is on their way there from the next step, and `DreamCity.Event.Person.Arrived` or
`.Vehicle.Arrived` is told as they come. A behaviour that sends its agent nowhere and leaves the way to it -- no Way Rule or
Turn Rule but `Weighted` -- leaves it to the crowd's and the traffic's own trips.

A behaviour hears what happens to its agent near the players: an event of the city's (`Agents.md`) whose `Actor` or `Other`
is its actor -- a vehicle hit, a person hit or dodging --, a train's coming to and leaving stations; and any event a game
sends it: `SendToAgent` (one agent, as `FindAgent` finds it by its actor) and `SendToAll` (every agent of a city's, of some
kinds) on the city's agents subsystem -- a story's, say, under a root of the game's own. What a behaviour tells (`Tell`,
`Honk`, `Flee`) is told once it is done running, to whoever listens to the city's agents; not back to the agents of the
same traffic, crowd or trains.

## Seeing them

The gameplay debugger's **DreamCity** category shows the agent looked at -- a vehicle or a person near the players, a train's
first car: who it is, where it is going and the way there, drawn over the streets, whose resident or which of the cast it
is; and its behaviour, where it has one: its states, the rules they set, the last question it was asked and whether it
answered, the last event it heard (`IDreamCityBehaviourHost::DescribeAgent`).

## Checked as they compile

A behaviour of the city's compiled in the editor is checked for what StateTree lets through and it may not do, by the
schema's place in the editor (`UDreamCityAgentEditorSchema`, `DreamCityEditor`); the messages name the state and the node:

| Code | |
| --- | --- |
| `DCT0001` | a node of another kind of agent's, or the engine's Random condition. An error |
| `DCT0002` | a Delay with a random deviation: use Wait. An error |
| `DCT0003` | a task that does not finish as it starts, in a state that answers a question or under one. An error |
| `DCT0004` | a task that needs the agent's actor -- `Honk`, the reaction steps, `Play Animation` -- in a state without a Tier condition of Near or up on it or above it. A warning: far off, it fails |
