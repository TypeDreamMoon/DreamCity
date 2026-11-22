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
