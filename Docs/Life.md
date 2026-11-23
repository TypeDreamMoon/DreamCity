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
it, its door lets them in from outside while it is shut (`UDreamCityShopsSubsystem::IsOnShift`), and they find their way as a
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
