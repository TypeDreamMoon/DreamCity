# Life

How a city lives through its day: when its shops are open, and what its people do at each hour. A city says it in its .dct's
`life` block, over the library's (City.md, Life); the bake keeps it in the asset; and as a world runs, one answer for each
shop -- open or shut -- is what its doors, the light over its front and the crowd on its street all take. One module,
`DreamCityLife`, on the agents' and the interaction's (`Agents.md`, `Interaction.md`); what it answers by is the elements'
(`DreamCityLife.h`), so a city's night and its crowd ask it without depending on it.

## The library's day

What a city does not say it takes from the library (`DreamCity::Life::LibraryDefault`), in code:

| Shops | Open |
| --- | --- |
| `Convenience` | the whole day |
| `Cafe`, `Bakery` | 7 to 21 |
| `Noodles`, `Restaurant` | 11 to 14 and 17 to 22 |
| `Bar` | 18 to 2 |
| `Books`, `Florist`, `Grocer`, `Pharmacy`, and anything else (`Retail`) | 10 to 21 |
| `Bank`, `Office` | 9 to 17 |

and seven routines, the shares of those living in the city who keep each, coming to the whole: `Worker` 45%, `Student` 10%,
`Idler` 20%, `Staff` 10% -- who keep their shop's hours, there 45 minutes before it opens and gone 20 minutes after it shuts
-- `Nightowl` 10% and `NightShift` 5%; and `Visitor`, who lives elsewhere, the passers-by. The design's first table came to 95%; the 5% left went
to `Idler`, so the homes' lit windows, by default, will go by these shares too. A city's own (`DreamCity::Life::Over`)
replaces the library's of the same name -- a category's hours, a routine, a use's parking -- and adds the rest; a district's
hours and shares replace the city's there.

## Shops

The bake makes a shop of each lot with shops and a door into them (`UDreamCityData::Shops`, `FDreamCityShop`): kept by its lot
and which of the lot's shops it is (`FDreamCityShopId`), what it sells (City.md, Shops and brands), its own seed,
H(its lot, "life/shop/<which>"), its doors -- the lot's ways out that open into a shop -- and its hours: what it sells keeps
in its district, else in the city, else in the library, else `Retail`'s, and a little late or not as its seed says -- none, a
quarter or half an hour -- so the shops of a street do not all open and shut on the hour together
(`DreamCity.Life.Shops.AShopKeepsItsCategorysHoursAsTheCityAndItsDistrictGiveThem`). Its hours are kept as a code of 24 bits
(`DreamCity::Life::HoursCode`), which a material can read too (`DreamCity::Life::IsOpenCode`): two spans at most, each its
start to the quarter of an hour and its length to the half, past midnight where it runs on; a single span longer than 15 hours
is kept as two. A city baked before shops were (data version 58) has them made up as they are asked of, from its lots with
shops, of `Retail`'s hours, and goes by the library's day; it says so (`LackingSince`).

`DreamCity::Life::IsOpen(World, City, Shop, Hour)` is the one answer: what a game set, else its hours at the hour of the
city's clock. `ShopOf`, `ShopOfDoor` and `FindShop` find a shop by its lot, a way out of its or its identity.

## Windows and signs

A shop's front's windows (`Kits.md`, Lit windows) keep its hours, as the bake makes its shop and as its lot grows again at run
time (`DreamCity::Life::StampHours`; `FDreamCityExpansion::HoursLots`): the library's masters light every window of it while it
is open, and of the shut ones a tenth, by their building's random, a display left lit; and its sign's raised letters (City.md,
Raised signs) the same hours, lit while it is open and half of them all night, by their lot's random
(`DreamCity.Life.Windows.AShopsFrontAndSignsKeepItsHours`, `DreamCity.Life.Windows.TheBakeAndALotGrownAgainGiveAShopsFrontItsHours`).
A sign written flat on its fascia, as triangles, keeps no hours: lit all night as before.

A home's windows are lit household by household: the windows of a floor of a building in the same 8 m of the city's plan are
one household (`DreamCity::Windows::HouseholdOf`), and the routine it keeps is drawn from its random by the library's shares
(The library's day, above); its windows are lit, every one together, while that routine has it at home with its lights on --
a nightowl's at two, a worker's at eight in the evening, a night shift's not at nine. Each routine's table is weighted so that,
by their shares, as many homes' windows are lit at each hour as the table always lit (`DreamCity::Night::RoutineHomeShare`;
`DreamCity.Life.Windows.AHomesWindowsAreLitByItsHouseholdAsManyAsEver`). The materials go by the library's shares: a city's own
routines move its people, not its windows. One baked before (data version 62) lights its windows one by
one, as before; it says so (`LackingSince`).

What is lit how is worked out on the GPU from the window's light, as the CPU's `DreamCity::Night::WindowLit` has it
(`WindowLitCode`): a far view's own material lights its windows alike by calling `MF_DreamCityWindow`, or the same code.

## Shutters

A piece shown while its lot's shop is shut, or while it is open (`Shown = Closed`, `Open`; Grammar.md, Terminals), keeps its
shop's hours as its light (`DreamCity::Windows::WhileShut`, `WhileOpen`), and a material that keeps them draws it by them: the
library's roller shutter (`Shutter`, the towers' and the machiya's kits, `SM_Shutter`) rolls its slats up into its box over the
three minutes after its shop opens and down over the three before it shuts (`DreamCity::Life::ShownAt`, `RollHours`), drawn so
by the masters' static switch `ShownByShop` (`MI_Shutter`) -- on the GPU, at no cost on the game thread, whatever the hour
does. The library puts one over each shop front of its towers and over each machiya's doorway where the lot has shops; not the
medieval houses', which had none such. A shutter has nothing to collide with: while it is down its shop's door is locked.

A piece shown so on a lot with no shop -- no door into one -- keeps no hours: a shutter stays rolled up, what is out while a
shop is open stays out, and the bake says so (`DCT3013`, a warning; `DreamCity.Life.Shutters.TheBakeGivesEachShuttersShopsHoursAndSaysAShutterOfNoShop`).

Where a game has a shop open or shut against its hours (`SetShopState`), or a room holds it open (`HoldOpen`), its shutters
are drawn so: hidden while it is up against its hours, drawn down in `MI_ShutterDown`, which keeps no hours, while it is shut
in them (`UDreamCityInteractionSubsystem::HidePiece`, `ReskinPiece`, owner `Life.Shutters`), and put back as its hours have
it again -- looked at as the state is set and once a minute of the clock (`DreamCity.Life.Shutters.AShopAGameHasOtherwiseHasItsShuttersDrawnSo`).
What is out while a shop is open cannot be drawn out against its hours, its material its own: it is hidden where the shop is
shut against them, and only that.

## Routines

Where the city's people go is their routines' (The library's day, above; City.md, Life). A resident -- one of a lot of
homes' households -- keeps the routine drawn by who they are, by their district's shares, the same each time they come out;
a passer-by, the routine of those out at the hour, visitors among them (`DreamCity::Life::PasserByOf`) -- nightowls and
visitors at two in the morning, workers at eight. Each one's hours shift from the next by up to their routine's `Jitter`, and
of a stretch for a share of them, the same ones do it each day (`DreamCity::Life::ActivityAt`). What it has them do now sends
them where it goes:

- **home**: a resident to their own door, a passer-by to a home drawn for them, theirs from then on (what lets them in where
  the crowd asks home doors, `bAskHomeDoors`);
- **to work**, to a **lunch**, an **errand**, a **night** out, **leisure**: to lots of a use, places of a tag, seats of a tag,
  or the shops of a category -- only those open and not shutting within a quarter of an hour, none sent to a door that will be
  shut (`DreamCity.Life.Routines.PeopleGoToOpenShopsAndAShopsStaffGoesInAtItsDoor`);
- **wandering**: nowhere in particular.

In the morning, half of the residents coming out on their way to work come out at their own door. A shop's staff (`staff(...)`)
work at a shop of the city's drawn for them, from `BeforeOpen` before it opens to `AfterClose` after it shuts: then they go to
it -- by a door into its room where it has one, never by one of its behind the room (City.md, Rooms) -- its door lets them in from outside while it is shut (`UDreamCityShopsSubsystem::IsOnShift`), and they find their way as a
keyholder does, through locked doors (`DreamCity::Navigation::FilterFor`); before and after, home. Behind the counter of a shop's
room drawn near the players (City.md, Rooms), at each point tagged `staff` and its shop's (`DreamCity::Rooms::PointTagOf`),
someone of its staff stands while they are at work, as though there all along, and goes home as their shift is over; the room
let go, they are gone with it (`GetStaffAtCounters`;
`DreamCity.Life.Routines.AShopsStaffStandsBehindItsCounterWhileItsRoomIsDrawn`). As many people are out at
each hour as their routines have out, to the day's mean -- few at night, most as they go to work and come home
(`DreamCity::Life::TideAt`; the crowd's `bLifeDensity`). Each one's day is kept over a save with the crowd's.

A behaviour asks of it with `Routine`, `Activity` and `Shop Open`, and with `Follow Routine` has someone go where it sends them
whatever else it would have them do (Behaviour.md, What they can use; `ST_Routine` an example).
`DreamCity.Life.Debug 1` shows each person near a player with their routine and what it has them do over their head.

## Traffic

The traffic follows the same days (Traffic.md): a vehicle sent somewhere goes where a passer-by's routine at the hour takes
them -- to an office in the morning, home in the evening, the shops between -- and how many are about follows the same tide
(`bLifeDensity`). Its parking spots are taken by the hour as the lots beside them are used (`DreamCity::Life::ParkedShare`,
the life block's `Parking`): a street of homes full at night (85 %) and emptier by day (40 %), one of shops and offices the
other way about -- dealt again every ten minutes of the clock, each spot by the random it was first dealt by, only where no
player is near (`bLifeParking`; `DreamCity.Life.Traffic.AStreetOfHomesIsParkedFullAtNightAndEmptierByDay`).

## Reactions

The city's people react to what happens about them by one thing, a stimulus (`DreamCityStimuli.h`): a gunshot, a crash,
something knocked over, somewhere and for a while, as strong as it is at its middle and less out to as far as it reaches.
A game reports its own with `UDreamCityAgentsSubsystem::ReportStimulus(Tag, Location)` -- a gunshot of its fight; the events of
the agents that are stimuli, the world's agents report of themselves as they are told (Agents.md, Stimuli). One of a kind
within 10 m and 3 s of another is the same, kept up: ten shots of one gunfight are one incident, not ten. A world holds 32
at most, the weakest making way; none is kept over a save -- each is over within a minute.

| Stimulus | felt within | strength | lasts | spreads |
| --- | --- | --- | --- | --- |
| `Gunshot` | 80 m | 1 | 5 s | three hops |
| `Explosion` | 150 m | 1 | 10 s | three hops |
| `Crash` (`Vehicle.Crashed`) | 40 m | 0.6 | 60 s | a hop |
| `PersonHit` (`Person.Hit.Thrown`, `.KnockDown` at three quarters) | 25 m | 0.6 | 30 s | a hop |
| `PieceHit` (`Piece.Knocked`, `.Broken`, `.Bent`) | 20 m | 0.4 | 10 s | |
| `Kick` (`Piece.Kicked`) | 8 m | 0.2 | 3 s | |
| `DoorForced` (`Door.Opened`, forced) | 12 m | 0.35 | 5 s | |
| `SeatLost` (`Spot.Lost`) | 1.5 m | 0.5 | 2 s | |
| `Honk` (`Vehicle.Honk`), `Siren` | 12 m, 60 m, ahead within 45 degrees | 0.25, 0.15 | 1 s, 2 s | |
| `Thunder` -- heard at the view, with DreamDynamicWorld (Environment.md) | 120 m | 0.35 as loud as it is | 3 s | |
| `Panic` -- someone running from one | 8 m | 0.6 of what they felt | 3 s | |
| `Gathering` -- three looking on at one | 20 m | 0.2 | 5 s, kept up | |

Each step the crowd works out who feels each stimulus, the nearest first, as many as 64 a step and the rest the next, by
cells of 8 m round it -- nothing at all while there are none. How strongly someone feels it says how they take it: 0.6 and
more, they panic; 0.3, it scares them; 0.1, they notice it. Who they are says the rest: a quarter of the city's people timid,
a quarter curious, by who they are, the same each time.

| | |
| --- | --- |
| panic | six in ten run -- away from it, at more than twice their pace: back the way they came first where they were walking towards it, then by the ways leading away, till 40 to 80 m off; a quarter cower first, two to six seconds, at a gunshot or a blast, and run; the rest, far enough off, stop to call it in |
| scared | the timid run; the curious go to look on -- half as many of those on their way to work or school; the rest keep out of its way, turning back and going away from it; of them all, one in seven calls it in |
| noticing | they look a moment; half the curious go to look on |

Someone sat gets up first. Looking on, they make for the walkway by a point 6 to 15 m off it on their side -- only what they
make for: the walkway's lie, others and those making way may leave them standing a few metres nearer or further -- and stand
there 20 s to a minute, no longer than it lasts -- twelve at most of an incident, the nearest -- and, three of them there, the curious about it are
drawn; standing, they are in the way, for vehicles to stop short of and people to step round (Agents.md, In the way). Calling
it in, they stand 15 to 30 m off it ten to thirty seconds, going off that far first if they are nearer. Someone running or
cowering spreads what they ran from a moment after, 8 m about them, as strong as six tenths of what they felt -- three hops
of a gunshot's at most, a crash's one -- and those it reaches run from where it was, not from them. Each someone takes an
incident once; reacting, and for a while after -- 20 s of a panic, 10 of a scare, 5 of a notice -- only to a stronger one.
What they do is the crowd's, far off as near, by the orders it already gives -- standing, turning back, its pace -- laid
over what their behaviour orders (`GetReaction`, `GetReactionTier`, `GetReactionIncident`, `NumReactingTo`); near the players
it is told, `DreamCity.Event.Person.Reacted` with what they do (`FDreamCityStimulusEvent`). Kept over a save with the crowd.

They are drawn as they react. Far off, an instance's pose (Crowd.md, Drawing) is 4 running -- a baked walk's running cycle,
by how far they have run, where it has one (`DreamCityBakeWalk -Run=`), else its walk faster -- 5 cowering, 6 with a phone up,
calling it in or, half of those looking on, filming it; a mesh with no frame for one is made to look so, a cowerer down low.
Near the players their kind's `Poses` of the kinds `run`, `cower` and `phone` play, those looking on or calling it in turned
to it; with none, they walk and stand as they do.

What they do is asked before it is done: of their behaviour, where its `React Rule` has it -- as the crowd decides, no harder
than it says (`AtMost`), no notice at all (`Ignore`), or asked, `DreamCity.Decide.Person.React` with what the crowd would have
them do, `Answer React` saying what they do instead (`FDreamCityReactQuestion`) -- else of the game's policy,
`IDreamCityCrowdPolicy::ChooseReaction`. A behaviour plays it near the players with `Cower`, `Phone` (`Call`, `Film`) and
`Look At`, and reads it with `Reaction` (Behaviour.md); the plugin's `ST_PersonReactions` does, and its `ST_Unflappable` takes
no notice of anything that does not panic it.

`DreamCity.Life.Debug 1` shows a letter over the head of each near a player for what they do about one -- `L`ook, `A`void,
`R`un, `C`ower, `G`awk, `P`hone it in, `H`urry -- and each stimulus a ring as far as it is felt: a pale grey only noticed at
its middle, a dark amber scaring, a dark red panicking.

The traffic keeps slow about a scare: every lane within 40 m of a stimulus that scares or panics those about it no faster
than 20 km/h till it is over, braked down to coming up to it (`SlowReach`, `SlowSpeed`). Its vehicles near the players crash:
coming together with another, or with what does not move, as fast as 6 m/s across where they touch, told once for the two of
them in two seconds (`CrashSpeed`, `CrashTime`; `DreamCity.Event.Vehicle.Crashed`).

(`DreamCity.Life.Reactions.*`)

## Rain

The city's people take the rain as the world's agents say it falls: from when it comes to 0.15 until it is down below 0.05
again, so that rain on the edge is not on and off (`UDreamCityAgentsSubsystem::IsRaining`) -- as a game's time source says
(`IDreamCityTimeSource::GetRain`), else as the game sets it (`SetRain`). Snow is no rain of theirs. This rain is only how the
people take it: DreamCity draws none falling and wets no street of its own. The rain and the sky are the game's to draw, and
the streets' wetness and puddles its weather's to set (Environment.md, The weather it is drawn in: `Wetness`, `Puddles`,
`SetWeather`, the console's `DreamCity.Weather`).

| | |
| --- | --- |
| out | of those out at leisure or walking about, half as hard as it rains kept in (`RainStayIn` 0.5): fewer on the streets, those on their way anywhere out as they would be (`GetLifeDensityNow`) |
| umbrellas | six in ten have one, by who they are (`UmbrellaShare`), open walking and standing -- far off an instance of it held up with each, their pose 8 more (Crowd.md, Drawing); near, in their hand at `UmbrellaSocket` (`hand_r`), `UmbrellaPose` played over their walk where they can. The library's by default, a type's own first (`Umbrella`; a population's `Umbrella`, `UmbrellaSocket`, `UmbrellaPose`) |
| the rest | quicker, `RainPace` (1.3) of their pace |
| sitting out | as it starts, those sat or stood at a point out in it -- one under no shelter (`sheltered`) nor a shop's -- get up, and their day sends them somewhere dry; so do those on their way to one, and those looking on go. Waiting for a bus or tram, they stand under its shelter where there is room, else by it. While it rains no trip is to a point out in it: with nowhere dry to go, they go home |

(`DreamCity.Life.Reactions.InTheRain...`)

## Ambience

What of the city's own ambience a game keeps: one `FDreamCityAmbience` a world (`DreamCityAmbience.h`, the elements'), the
project's to start with (Project Settings, Dream City Ambience: `Default`, `GameClockHour`), the game's to set at any time
(`UDreamCityAmbienceSubsystem::SetAmbience`, Blueprint too; `OnChanged` after the city's parts took it). Each part turned off
is the city's own part standing: the city neither reads nor writes it, nor makes the game's sky anything. As v3 unless said.

| | |
| --- | --- |
| `Clock` | `City`, the city's own, as before; `Game`, the game's: held at `GameClockHour` (9:17 unless said) -- from the start without a jump where the project says so, else with one where that is a quarter of an hour or more off -- and moved only by the game: `SetHourOfDay`, `ReleaseHourOfDay` to let it run (at `SetTimeScale`'s pace; the agents move on whatever the hour does), a time source. The night follows it, not the level's sun, and sets nothing back on it (`IsClockDriven`, `IsGameClock`) |
| `bDayNight` | off, day at every hour: the collection's `Night` 0, no light of the city's own lit near the view, nothing packed away for the night (`UDreamCityShownSubsystem`), no MegaLights post-process of the city's. `Hour` is still the clock's: the routines and the far traffic go by it |
| `bSeasons` | off, the collection's `Season` stands at `FixedSeason` (summer, 1) and `Litter` at 0: `SetSeason`, `SetLitter` and the console's `DreamCity.Season` are kept, said once, and given as it is on again |
| `bWeather` | off, no rain for the city's people (`GetRain` 0) and dry and clear (`Wetness`, `Snow`, `Puddles` 0): `SetRain`, `SetWeather` kept the same way |
| `bWind` | off, still air everywhere (`DreamCity::Wind::At`), whatever the world's source or the collection says; the collection's `Wind` 0, so the trees stand still: `SetWind` kept the same way |
| `bLeaves` | off, none falling, stirred or whirled, those out put away at once (`UDreamCityLeavesComponent`), no trees nor places looked at |
| `bTrails` | off, nothing stamped and the collection's `Trails` W 0, as the console's `DreamCity.Trails 0`: on only where both are |
| `bShopsAlwaysOpen` | every shop open at every hour (`DreamCity::Life::IsOpen`), but one a game set shut (`SetShopState`): its doors, the light over its front, its staff and the crowd going to it as open. Its signs and fronts lit and its shutters up are its material's (Windows and signs; Shutters): a material made with the collection's `ShopsAlwaysOpen` (`WindowLitCode(true)`, `ShownCode(true)`) draws it so; where the collection has no such parameter, the shops' shutters are hidden over their material instead (`UDreamCityShopsSubsystem`) |

The city brings no sky of its own: no atmosphere, sky light, sun, fog nor clouds, and with no night no post-process either
(`DreamCity.Life.Ambience...`).

With DreamDynamicWorld the same ambience is set the same way, and goes on to it as far as its interface lets: the clock taken
holds its clock, seasons and leaves kept still keep its still (Environment.md, With DreamDynamicWorld).

## Profiles

How a game has the city's people behave, and where it has none of them: `UDreamCityDirectionSubsystem`, a world's
(`DreamCityDirection.h`, the agents'), and the same from anywhere by a world context (`UDreamCityLifeLibrary`, Blueprint
too). Nothing of it is kept over a save: a game sets it again as it loads. With none of it set, every crowd and the traffic
are as v3, to the step (`DreamCity.Life.Profiles.TheProfileAsItIsReactsAsWithNone`).

One `FDreamCityCrowdProfile` a world (`SetCrowdProfile`), but a crowd given its own (`UDreamCityCrowdComponent::SetProfile`,
`ClearProfile`); each crowd takes a change at its next tick.

| | |
| --- | --- |
| `bReactToStimuli` | off, no stimulus moves them: none looks, runs, gathers nor calls, and those reacting walk on at once. The stimuli stand in the world as ever (`GetStimuli`, events, a game's own listeners); what came while it was off is never taken after, on again -- only what comes after |
| `IgnoredStimuli` | of the stimuli, those not taken whatever `bReactToStimuli`, by their tags (`DreamCityProfileTakes`) |
| `bTrafficReacts` | off, no vehicle slows for a stimulus (Reactions): the world's profile only, the traffic being the world's |
| `PlayerContact` | `AsV3`, as before: a player knocking into them staggers, fells or throws them, and they dodge what comes at them. `StepAround`: a player's character (an `ACharacter` a player controls) is no mover to them -- no stagger, no dodge, no `PersonHit*` nor `PersonDodged` -- but someone they see coming from as far as anyone coming at them (`LookAhead`), whom they go round to their own side of the way at their own pace; with no room to go by, a step's halt. And the player's character moves through their actors near, ignoring them (`APawn::MoveIgnoreActorAdd`): they are pawns still to everyone else -- other characters, a door looking for anyone in its way |
| `bSyncedGait` | everyone at `SyncedPace` (135 cm/s), but orders that hurry or slow them (rain, running from something), and their legs together: far off, every instance as far into the walk (custom float 0, Crowd.md, Drawing); near, the walk played at the one distance, not by their own (`IDreamCityCrowdPerson::SetCrowdGait`; `ADreamCityPerson::GetGaitDistance`, `GetGaitPhase` for an animation blueprint of a game's) |
| `GlitchEvery` | over 0, now and then someone seen stands still for `GlitchFrames` frames at 30 a second (3 to 6) and is then where they are: as often, about once in so many seconds, however many are seen -- one of those seen, never more than few at once. Only as drawn: far, the instance held (custom float 5); near, its animation paused and custom primitive data 30 at 1 (`SetCrowdGlitch`). Where a game has it change across the world, `GlitchEveryAt` says it of a place (seconds; none, the profile's) |
| `JaywalkShare` | 0 or over, the share of people who cross away from the crossings, over the crowd's own; under 0, the crowd's |

What any part of a game has them not take for a while, however many at once: `PushReactionsOff(Source)`, `PopReactionsOff`
-- off, for the people and the traffic, until every source has popped it as often as it pushed it (`AreReactionsOff`). As
with `bReactToStimuli` off, what came meanwhile is never taken after.

Where none comes: `SetNoCrowdArea(Source, FDreamCityNoCrowdArea)` -- within `Radius` of `Center`, by `Id`, as many as a source
wants; `ClearNoCrowdArea(Source, Id)`, none for every one of the source's. No one spawns on a walk edge near it -- nor staff,
nor anyone sent for something there. With `bKeepOut` none walks in either: its walk edges are shut to the crowd (Crowd.md,
Ways shut, the direction's own source), each where it comes nearest the middle, so those on one leave it away from the
middle, never through it. Those sitting or stood at a point stay till they are done. With `bClearNow` those in it fade, as
below, in half a second.

Fading from sight: `FadeOut(Source, FDreamCityFadeOut)`, a source's one, set again to move it (a sweep closing in), and
`StopFadeOut`. Those of the city's people in it -- a sphere, a box turned by `Yaw`, or beyond a circle (`OutsideCircle`) -- whiten
for `WhitenTime` and fade for `FadeTime`, walking on, and are then gone: no event, no reaction, nothing told of it, what they
held let go of. A game's own cast and those it keeps are never faded. None spawns in it while it stands, and with
`bVehiclesToo` its vehicles are gone too after as long, none spawning in it either -- not drawn fading: there is no vehicle
material for it. The crowd's materials draw it (Crowd.md, Drawing): far, custom floats 3 (whiten) and 4 (fade); near, custom
primitive data 28 and 29 (`DreamCity::Crowd::WhitenData`, `FadeData`; `IDreamCityCrowdPerson::SetCrowdFade`). A material
that reads none of them draws everyone whole till they are gone.

(`DreamCity.Life.Profiles...`)

## As a world runs

`UDreamCityShopsSubsystem` (`DreamCityShopsSubsystem.h`) is a world's, in a game and in Play In Editor.

| | |
| --- | --- |
| `SetShopState` | a shop open or shut whatever its hours -- a story's -- or as its hours say again (`Auto`); its doors told at once |
| `GetShopState` | what a game set it to, `Auto` for nothing |
| `HoldOpen` | a shop held open by a room a player is still in after it shut: its light stays on, its shutter up, though it is shut and its door locked from outside |
| `IsOpenNow` | whether it is open now, on the city's clock |

Its doors (`Interaction.md`, Doors): it is the shops' layer of the door rules, under a game's and the interiors' -- a
shop's door open from outside while the shop is open, locked while it is shut, nothing said from inside, where the
interaction's own rule lets anyone out. As the hour runs on, once a minute of it, the doors of the shops that opened or shut
since are told (`OnDoorAccessChanged`), each city's of that look at once; when the time jumps (`Agents.md`, The city's clock)
or a save is taken back, every door once (`DreamCity.Life.Shops.TheDoorsTheLightsAndTheCrowdTakeOneAnswer`).

The light over a shop's front (`Runtime.md`, By night) stands only while its shop is open or held open; a front of a lot with
no shop stands as it did (`DreamCity.Life.Shops.AShopShutGivesItsFrontsLightToTheStreet`). And a sidewalk's crowd thins as the
shops onto its side of the street shut, by as many of them as are shut at the hour (`DreamCity::CrowdLevels::AtHour`,
`Crowd.md`), worked out off the game thread every ten minutes of the clock.

What a game set is kept over a save with the agents (`Agents.md`, Over a save), `Life.Shops` (`FDreamCityShopsSaved`); what was
held open is not, a room's to say again. A shop a save names that the city no longer has is never asked of.

| Code | |
| --- | --- |
| `DCL1001` | a game's time source replaced by another (`Agents.md`, The city's clock) |
| `DCL1002` | a game's time source said an hour that is none, 0 up to 24 |
| `DCL1004` | a shop set or held of a city that has no such shop |
| `DCL1010` | a crowd or traffic still dealing again after a jump, 300 steps on |
| `DCL1015` | a crowd's umbrella that does not load (Rain) |
