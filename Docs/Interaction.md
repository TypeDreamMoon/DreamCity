# Interaction

Who uses the points of a world's cities as it runs -- the seats, the rails leant on, the benches lain on, the things used --
and of what is put in a level by hand: one table of who holds each, for the players, a story's people, a game's characters
and the crowds alike, so that nobody sits where someone else does. What a city keeps of its points -- the kits' `point`
blocks and the grammars' `point(...)` (`Kits.md`, How a piece is used) -- is its asset's; this is what is done with them. One
module, `DreamCityInteraction`, on the agents' (`DreamCityAgents`, `Agents.md`); the crowd depends on it, never the other way.

## One table

The world's interaction (`UDreamCityInteractionSubsystem`) holds every point anyone holds and none more. A point is known as
it runs by where it comes from, which of its item's points it is, and of which item (`FDreamCitySpotRef`): a city's points
come in as they are first asked after, at the city's revision -- baked again, what was held of it is lost and its points come
in afresh -- and a point component's as it registers.

Someone holds a point by **reserving** it on their way -- for as long as the walk there takes, half again and ten seconds
more, a minute at most, on the city's clock for its people and on the world's for the players and a game's characters -- and
renewing it as they go; then **using** it, once there, until they **let it go**. One at a time: taking another, what else they
held is let go. Who someone is (`FDreamCitySpotUser`) says who comes first:

| | known by | kept over a save |
| --- | --- | --- |
| a player | their index among the local players | yes |
| someone of a story (a crowd's cast) | their name | yes |
| a game's character | the id the game gives it, else its actor | with an id |
| someone of a crowd | their crowd and their number in it | no: a crowd is made again as a save is taken back, and takes its points again |

One before another takes a point the other only reserved; a point in use is nobody else's, whoever they are. A point that
takes others of its piece with it -- a bench lain on, its seats (`Blocks`) -- is taken only where none of those is someone
else's, and holds them while it is held; a seat sat on, its bench is lain on by nobody. A piece put off -- for a game's
reasons, or knocked over -- puts out whoever is at its points, each reason counted apart: on again only
once every reason is gone. Each change counts on (`FDreamCityOccupancy::GetChange`), and what changed since one is there to be
sent on (`ChangedSince`): what a game playing over a network would send.

**Finding.** `FindSpots` gives the points a query asks for -- within a radius of a place, of kinds, with every one of some
tags, for players or not (`FDreamCitySpotQuery`) -- of every city and point component of the world, nearest first, for whom
they may be: by default, those the point's `Users` let them use and they may take now -- their own among them; with
`bTaken`, those someone else holds too; never one off. `IDreamCityInteractionPolicy::CanUse` (`SetPolicy`) is a game's say
over who may use what: a seat kept for someone, a shop's chair after hours.

**Told.** Among the agents' events (`Agents.md`), each with an `FDreamCitySpotEvent` -- the point, its kind, whom, why, the
piece or the component:

| | |
| --- | --- |
| `DreamCity.Event.Spot.Taken` | someone sat down, leant, lay or stood at a point: in use |
| `DreamCity.Event.Spot.Freed` | someone let go of a point (`Why` Released), or their reservation ran out (Expired) |
| `DreamCity.Event.Spot.Bumped` | someone's reservation taken by someone before them: told of the one put off |
| `DreamCity.Event.Spot.Lost` | a point gone from under whoever held it: its piece put off, its city baked again, its component gone |

To code, `OnSpotLost` tells whoever no longer holds a point but for letting it go themselves.

**Seen.** `DreamCity.Interact.Debug 1` draws the points near the view, one held coloured by how: reserved a dark amber, in use
-- or taken with another of its piece -- a grey blue, off a dark red; `DreamCity.Interact.Report` says besides how many of the
world's points are held and how.

## A city's

`UDreamCityInteractionComponent` -- add it to a city's actor, as its crowd and traffic are, or to any actor with `City` set --
brings the city's points in as it starts, and keeps over a save with the city's agents (`FDreamCityAgentsState`) what the
players, a story's people and a game's characters with an id hold of them: by the identities of the pieces and which of their
points, in use or reserved for so long yet. Taken back, what a crowd's people hold gives way -- what they held is not kept,
and those of them sat on a point get up and go on (`Crowd.md`, At a point someone uses); what a city baked again no
longer has is said and let go (`DCI1003`). Without it, the city's points are held all the same -- its people sit on its
benches -- only nothing of them is kept.

## Hand-placed: point components

`UDreamCitySpotComponent`, on any actor, gives what is put in a level by hand points of its own: `Points`, each written as a
kit's point block writes it (`FDreamCitySpotPoint`), in the component's axes; and a kit's slot's, `Kit` and `Slot` -- a Street
`Bench` put down by hand, the component where the bench's mesh has its origin, is sat on as the city's are, to the millimetre.
The slot is read from its kit as the editor last read it, else found among the world's cities (`DCI1004` where neither has
it). Its points come in as it registers, in a few cells of their own, go where it goes, and go as it does -- whoever held one
told it is lost; `SetEnabled(Reason, false)` puts them off for a game's reason. Selected in a level, its points are drawn as
the kit editor draws a slot's. A crowd's people go to its points as to their city's, those within 10 m of their walkways
(`Crowd.md`, At a point someone uses).

What is held of one put in a level is kept over a save by its path; of one a game makes as it runs, by the `Key` the game gives
it -- none, and it is not kept (`DCI1005`); one another has already, not either (`DCI1006`). The city's agents keep what a save
had for agents not in the world as it is taken back, and give it to them as they come: a game makes its things again after a
load, and they find what was theirs.

## A player's: the interactor

`UDreamCityInteractorComponent`, on the player's pawn, tells what they are before: the point within `Reach` in front of them
(`HalfAngle` either way) they may use, come to from their side, the nearest, as `OnFocusChanged` -- its kind, where to be at
it, where to step onto it from on their ground facing it, its height, its `Anim`, tags and event (`FDreamCitySpotFocus`).
`Interact` reserves it for the player, before any of the city's people, and gives where to step and where to be; `Occupy`
takes it into use once they are at it; `Release` lets it go; put off it or it lost, `OnLost` says so. It binds no input, nor
moves the character, nor plays anything: how they get there, what they play and that they stop moving is the game's. Its
animations follow the city's convention: a loop's root at the point's reference -- sitting, the seat; leaning, the small of
the back where it touches; lying, the body's middle, the head the way the point faces -- facing +X; the point's `Anim` word and
its height to choose and fit them by.

The test host's placeholder player does so (`Tools/TestHost`, `DreamCityTestPlayer.h`): E, possessed, takes what is before it
-- stepping to where it is come to from and 0.3 s onto it, by poses of the mannequins made by code -- and E gets up again.

## A crowd's people

The crowd holds the points its people go to in the same table (`Crowd.md`, At a point someone uses): `Person.Use` and the
crowd's own trips reserve a seat as they set out, use it as they come, sit on it off the walkway, and let it go as they leave;
someone waiting at a stop sits under its shelter. Far off they are drawn sat at the point, near the players by their type's
poses, and the seat is theirs throughout, being held by who they are, not by what draws them.

## Diagnostics

| | | |
| --- | --- | --- |
| `DCI1003` | warning | a save taken back held a point of a piece, or a component's, there no longer -- the city baked again since -- or taken: let go, each said |
| `DCI1004` | warning | a point component names a kit's slot that no kit read in the editor, nor any city of the world, has, or one with no points |
| `DCI1005` | warning | a point component a game made as it ran has no key: what is held of it is not kept |
| `DCI1006` | warning | a point component has a key another has already: what is held of it is not kept |
| `DCI1007` | display | a crowd's people of a type have no pose for a kind of point near the players: they stand by it, holding it |

## Not yet

- Knocking over, kicking, carrying and opening doors -- the pieces' `react`, `carry` and `door` -- and the state table they
  change; a point's `Event` told as it is used.
- A piece bent onto a curve (`Fit = Deform`) is drawn as triangles, not an instance, and is no item of the table.
