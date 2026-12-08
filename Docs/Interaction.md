# Interaction

Who uses the points of a world's cities as it runs -- the seats, the rails leant on, the benches lain on, the things used --
and of what is put in a level by hand: one table of who holds each, for the players, a story's people, a game's characters
and the crowds alike, so that nobody sits where someone else does. And how a city's pieces stand where they differ from how
they were baked -- knocked over, moved, bent, hidden, drawn with another mesh -- kept as long as they should be. What a city keeps of its points -- the kits' `point`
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
| `DreamCity.Event.Spot.Used` | a point of the kind use taken into use, after Taken: with its tags, its lot and its shop's brand (Used, below) |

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

**Tagged where placed, and drawn by day.** A piece's points have the tags its slot's points say and, besides, those the
grammar placing it gave it: `mesh(Kit.Bench, Tags = "view")`, a bench looking out over a square; `Tags = "shade"`, a cafe's
chairs under its parasol. They are found by them as by their own (`FindSpots`, `Query.Tags`), each way one slot's pieces were
tagged a kind of piece of its own (`FDreamCityInteractionTemplate::Tags`); a point component naming the slot takes it as its
slot says. A piece drawn by day alone or by night alone (`Shown`) has its points off while it is not drawn: a cafe's chairs set
out by day are nobody's at night -- whoever sat on one put out as night falls (`UDreamCityShownSubsystem`), told
(`DreamCity.Event.Spot.Lost`) -- and free again as day comes. The library's: a cafe's table, four chairs about it, `cafe`, and
`shade` under its parasol before a shop (`Life.dcg`); a square's benches, `view` (`MarketSquare`, `WornSquare`); a yard's
bench beside its tree, `shade`; a stop's shelter's seats, `sheltered`.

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

Of the pieces that may be carried (Carrying, below), the nearest within `Reach` in front of the player, where it stands now --
moved, or where it was baked -- is in focus too (`GetPieceFocus`, `OnPieceFocusChanged`, `FDreamCityPieceFocus`: its city,
piece, item, how many hands it takes and where it stands). `PickUp` takes it into the hold: the hand `SetHoldAt` names, a
component and its socket -- a hand's bone -- else a point of the interactor's own, `HoldAt` from the player's feet, in front of
them. `PutDown` sets what they carry on the ground `PutDownAhead` before their feet, turned as they face; `ThrowCarried`
throws it ahead and a little up, `ThrowSpeed` fast and as fast as they go. Carrying something in both hands, nothing else is
used (`Interact` is false). `OnPickedUp` and `OnPutDown` say each; `OnCarryLost` that what they carried was taken from them
otherwise. Gone -- its pawn destroyed, the component taken off -- it puts what they carry down where it is.

The test host's placeholder player does so (`Tools/TestHost`, `DreamCityTestPlayer.h`): E, possessed, takes what is before it
-- stepping to where it is come to from and 0.3 s onto it, by poses of the mannequins made by code -- and E gets up again; a
piece that may be carried before it, nearer than any point, E picks up and E puts down again; T throws it.

## A crowd's people

The crowd holds the points its people go to in the same table (`Crowd.md`, At a point someone uses): `Person.Use` and the
crowd's own trips reserve a seat as they set out, use it as they come, sit on it off the walkway, and let it go as they leave;
someone waiting at a stop sits under its shelter. Far off they are drawn sat at the point, near the players by their type's
poses, and the seat is theirs throughout, being held by who they are, not by what draws them.

## Used

As someone takes a point of the kind use into use -- a machine, a cash point, a bin, a door's way through -- the world's
interaction tells `DreamCity.Event.Spot.Used` after `Spot.Taken`, its `FDreamCitySpotEvent` saying besides the point's own
tags, the tag its `Event` names, the lot its piece stands on, what that lot is for and its shop's brand; and tells it again
under the tag its `Event` names, for a game to hear its own. An `Event` that names no registered tag is said once
(`DCI1012`). What using it does is the game's.

A game keeps flags of its own of any piece with how it stands -- a switch on or off, a machine sold out -- by
`SetPieceFlags(City, Piece, Flags, Mask)` and `GetPieceFlags`: kept over a save, and put back as a new round begins where
nothing else of the piece says when. They mean nothing to the city.

## Doors

A door (`Kits.md`, door) opens for someone by `OpenDoor(City, Item, User, Side, bForce, By)` as its block says: swung on its
hinge away from whoever opens it -- out of its face, or into it -- or out or in alone as it says it swings; slid towards its
start, as wide as it is; a curtain gone through, not moved. Its side is the side of its face (`Outside`) or the other
(`Inside`): a door's first way through is in front of its face (`DoorSideOf`). Opened `By` someone, it is the side they stand
on, whichever way through they meant -- a player before a door reaching through to the way behind it is before it still, and
kept out as the street is -- and as `Side` says where they stand in its doorway or nobody is given. `DoorWay(City, Item, Out,
Depth)` gives its way through where it stands (`FDreamCityDoorWay`): its ways before it and behind it, the way in, where someone
going in is out of sight `Depth` past its middle (120 cm) and someone coming out comes from, and how wide it opens. While it moves, its instance apart from its
cell is moved a step a frame, eight at most at once -- the rest put where they go at once (`DCI1014`) -- and it stops while
anyone (a pawn, someone of a crowd near the players) stands where it would be but `By`, trying again half a second later. It
stands open as how its piece stands: open as its cell is drawn again and over a save, shut of itself its `Close` seconds after,
or by `CloseDoor`; in nobody's way meanwhile, its ways through staying in its doorway. `DoorOpenOf` says how far it stands open
(towards 1 out of its face or slid, towards -1 into it), `DoorTransformAt` where it is drawn so. `DreamCity.Event.Door.Opened`
is told as it begins to open, `.Closed` as it is shut, with an `FDreamCityDoorEvent`: its piece and item, the point of the way
out it opens, the way out (`UDreamCityData::Connections`), its lot, what it opens into, who and from which side, whether
forced.

What it lets through (`IsDoorLocked(City, Item, User, Side, OutSaidBy)`, `EDreamCityDoorAccess`: `Open`, `Locked`,
`NotReady`) is asked of each layer in turn (`EDreamCityDoorLayer`), the first that says anything having its way:

1. what a game set for that door alone, `SetDoorAccess(City, Item, Access, Owner)` -- kept with how it stands, put back with
   its owner (`RestoreOwned`) or as a new round begins;
2. the region its lot is of, shut (Regions shut, below): locked;
3. the interiors' rule, and 4. the shops' rule, each an `IDreamCityDoorRule` registered with `SetDoorRule`: given the door, who
   would go through, from which side and the hour of the city's clock (`FDreamCityDoorQuery`), it says, or says nothing;
5. the interaction's own: a shop's door open from outside from ten to ten (`ShopOpens`, `ShopCloses`), a home's to those who
   live there -- as a city's life says first, where it registers who lives where (`SetHomeRule`, `IDreamCityHomeRule`), else
   as their crowd says (`IDreamCityResidents`) -- and, where neither says, to a game's characters and a story's people but
   not the players; any other open; every door from inside.

Kept shut, `Door.Refused` is told, with why and which layer said so. `bForce` opens a door whatever its lock says, this once.
As what a door lets through may change, or it comes open or shut, `OnDoorAccessChanged` tells its items -- none, every door of
the city -- for the navigation to mark its doorways again; a rule whose answers change tells it by `DoorRulesChanged`, of
every door or of the doors of some ways out, and finds the door of a way out by `DoorItemOf`. All of it on the game thread. A player's interactor opens the door before them
(Interact), or shuts it; a crowd's people near the players open a door for real as they go in through it (`Crowd.md`).

## Regions shut

A city's lots are each of a region (`FDreamCityLot::Region`, the region of its block; City.md, Regions), and a game opens them
round by round: what keeps a world's regions -- a game's zones -- says which are open now (`IDreamCityRegionState`, set for the
world by `DreamCity::Regions::SetState`, and telling `DreamCity::Regions::OnChanged` as they open or shut; `DreamCityRegionState.h`).
With none set every region is open. While a lot's region is shut:

- **Its doors are locked** (`EDreamCityDoorLayer::Region`, after a game's word for the door and before the interiors' rule):
  to the player, to a game's characters and a story's people, and to the navigation, asking for nobody in particular -- so its
  doorways are marked locked on it -- and to the city's crowd too unless the project lets the crowd by
  (`UDreamCityRegionSettings::bBlockadesStopCrowd`, Project Settings, Dream City Regions; on by default). A door that swings or
  slides is shut by itself.
- **Its ways out that nothing closes are stopped up**, where the lot faces a road of a region open
  (`FDreamCityLot::FacesRegions`): a door point of it whose door is walked through (`Kind = Pass`, a curtain) or that has no
  door at all -- an open shop front into its room -- is closed by a box of its width, 2.5 m high, standing in its doorway, that
  stops pawns and nothing else: no ray, no piece flung. `DreamCity::Interaction::ForEachBlockedOpening` gives them
  (`FDreamCityBlockedOpening`: where on its threshold, which way out, how wide and high) for the navigation to mark them shut,
  told by `DreamCity::Interaction::OnBlockedOpeningsChanged` once their boxes are made.

A door that is one of a blockade's pieces (`FDreamCityBlockade::Pieces`) -- a station hall's fare gates, the flaps of its Gate
blockade -- is locked the same way, by the same layer, while the region state keeps that blockade closed
(`IDreamCityRegionState::IsBlockadeClosed`, `DreamCity::Regions::IsBlockadeClosed`), whatever its lot's region: no box stands in
its way, the flap shut is the way stopped. A game's word for the door is over it still. The gates' pieces are named
`DreamCity::Interaction::StationGates::Cabinet` and `Flap` (`FareGateCabinet`, `FareGateFlap`) until the kit they are in is
settled (`DreamCity.Interact.Doors.AStationsGatesAreLockedWhileItsGateBlockadeIsClosed`).

As the regions open or shut, or a blockade closes or opens, every door is asked of again (`OnDoorAccessChanged`) and the openings stopped up made again; a city
drawn after has its own looked at as its first cell is. All of it on the game thread
(`DreamCity.Interact.Doors.AShutRegionsDoorsAreLockedAndItsWaysOutStoppedUp`).

## Pieces changed

How a city's pieces stand where they differ from how they were baked is kept in the world's interaction by their
identities, a table a city (`FDreamCityPieceStates`), at most 4096 of them that may be put back besides those held to (an
owner's, kept over rounds, carried: `IsHeldTo`, however many), each change numbered: there still but drawn with
another mesh, moved, hidden, carried by someone or put away (`FDreamCityPieceState`). A piece so changed has its original instance scaled to nothing where
its cell is drawn -- nothing drawn, nothing to hit -- and again as its cell is drawn again or first drawn, a baked cell, a cell
grown as the game runs and a preview's square alike (`DreamCity::Drawn`, told by each as it draws a cell and as it goes); what
it was baked as, its mesh, materials and custom data are learnt from it as it is first found drawn. Moved or changed, it is
drawn by an instanced mesh of the interaction's own, the original's custom data and all -- its colour, its grime, its window
light -- and a hit there tells which piece it is, as a hit on a city's own instance does (`ResolveHit`).

Any piece -- not only one that is used -- is hidden, or drawn with another mesh in its place, by whoever owns the change, and
put back by itself or with all its owner changed (`HidePiece`, `ReskinPiece`, `RestorePiece`, `RestoreOwned`, an owner a
name, kept over a save): a shop's room hiding its window, say. Pieces a rule keeps out of sight rather than a change -- a
blockade's props while it is open -- are withheld instead (`SetPiecesWithheld`, `IsPieceWithheld`): drawn as nothing and
colliding with nothing in every cell drawn of them, now or later, as one hidden is, but no state of theirs is kept, saved or
counted, a new round or a load leaves them so, and the cells drawn now are gone through once for each batch. A state of a
piece's own goes on over it -- one hidden by its owner stays hidden as it is shown again; one changed by nobody who holds to
it (knocked over, moved) is put back as baked as it is withheld; one let go of while withheld stays out of sight until it is
shown. A piece the city draws no instance of -- drawn as the triangles
of a bend or a cut -- is none to change (`DCI1011`). Each change is told as the box the piece stood in and the box it stands in
now, either empty where it stood or stands nowhere (`OnAreaChanged`): what the navigation is made again round -- but for a
door's, whose opening and lock are told as its access (`OnDoorAccessChanged`). What of the pieces that move stands in the
way within a box now -- those that react or may be carried, no door: where they were baked, as baked or bent there, and
those moved where they are now; none carried, going, put away, hidden or withheld -- is listed by `ForEachObstacle`, each piece once
with the box it stands in: what the navigation's obstacles are made of round what `OnAreaChanged` says. Who keeps something
of each cell drawn -- the navigation does (`Navigation.md`, What moves) -- hears of it as the interaction takes it in, with
the box its pieces are drawn in, and as it goes (`OnCellDrawn`, `OnCellGone`).

A piece whose collision is merged into its lot's body (`Runtime.md`, A lot's collision) has the shapes that are its alone put
off as it is hidden, changed or moved, and on again as it is put back -- said as whether its original is shown changes, and
again as its cell is drawn again (`DreamCity::Drawn::SetPieceCollision`). A wall panel in a box made of several cannot be put
off alone and is there still to hit: a piece hidden that must not be says `Collision = Own` in its slot. A hit on a lot's body
is resolved to the piece where it hit, which never moves (`ResolveHit`).

The pieces that move -- that react, are carried or are doors -- are drawn apart from the rest, in instanced meshes of their
own: movable, no part of the navigation, and told what hits them. Nothing of the asset changes; a cell baked before they were
drawn apart keeps them with the rest until it is baked again, hidden and moved all the same, but in the navigation still.

## Knocked over

A piece hit hard enough -- `Knock`, by a vehicle or anything fast; `Kick`, by someone on foot, as its react's `Kick` says, its
`Knock` where it says none -- goes as its `react` says (`Kits.md`): too slow for its `Speed`, `Fixed`, or saying nothing, it does
not move; `Bend`, it is drawn with its `Bent` mesh where it stands, its points off; `Tip`, `Fly` and `Slide`, it is given a body
of its own and set going. Its body (`ADreamCityPieceActor`) is hidden, of its mesh's collision and its react's `Mass`, drawing
it by one instance of an instanced mesh with the original's custom data, so that nothing of how it looks changes as it is
taken up; at most 64 have one at once (`DCI1010` where all are taken). `Fly` sets it free; `Tip` holds it at its foot on the
side it falls away from until it leans past 60 degrees; `Slide` keeps it upright. Its points are put off as it goes, and
whoever was at them lose them (`Spot.Lost`) -- a crowd's people get up. At rest two seconds with nothing fast near, it is drawn
where it lies: fallen, its points off, where it leans past 30 degrees; upright, its points where it is, turned as it was.

Ahead of whatever moves fast -- a player a second's way, a vehicle half a second's, as wide as it is and a little more; what
the world's agents gather as moving (`UDreamCityAgentsSubsystem::GetMovers`) -- the pieces that react are made ready, four
times a second: a body, still and in the way as the piece was, set going only when what comes hits it fast enough, and put
back as it was once nothing comes for a second. A piece hit unawares, drawn with the city's or moved, goes all the same: the
meshes of the pieces that move are told what hits them, how fast what hit them came worked out from the hit -- as it goes
after it, less what the hit gave it: how it came, not how it bounced, whatever the frame's length, standing or made ready
(`DreamCity.Interact.Moving.ALampHitAsHardKnocksOverAtAnyFrameLength`). A cell's meshes are kept told of their hits as their
bodies are made on another thread -- a cell streamed in -- and as a piece of theirs is taken up or put back: the engine, letting
one instance's body go, would leave the rest of the mesh told of none. None of a city's pieces set going -- knocked over,
kicked, flung as one broke, thrown from a hand -- knocks over another: no piece falls on the next and down the street they go.
What hit it weighed counts, where it is a body (`Knock`'s `Mass` otherwise): of how fast it came, the piece feels as much as a
thing so much heavier or lighter gives one of its own as the two bounce apart -- all of it at most -- and is set going as fast
as the two would go on together. A thing far lighter knocks over nothing heavy however fast it comes; a car sets a lamp going a
little slower than it came. Set going by one of the city's movers -- a car of its traffic, a player -- as fast as it says it
goes; by another thing, no faster than that goes after the hit or, where that is slower, than knocks the piece over: the
impulse a hit says has in it what the physics adds to push the two apart, and would fling a lamp twenty metres.

Each is told among the agents' events (`DreamCity.Event.Piece.Knocked`, `.Kicked`, `.Bent`), with what did it, how fast and
how it went (`FDreamCityPieceEvent`). A lamp knocked over, moved, bent or hidden has its own lights -- its item's links that
are lights -- put off at its city's night, and glows no more; on again as it is put back (`UDreamCityNightComponent::
SetPointOff`). A piece moved stands in the way where it lies, the box of its mesh, told the world's agents
(`SetBlockers`): a traffic keeps short of one on a lane, a crowd keeps round one on a walkway (`Agents.md`, In the way).

## Broken

A piece whose react says `Break` (`Kits.md`), hit fast enough, breaks: drawn with its `Broken` mesh where it stood -- what is
left of it, drawn apart as a piece bent is -- or put away where it gives none; its points off, whoever was at them put out
(`Spot.Lost`), its lights out. Its `Pieces`, static meshes modelled about its origin -- together they are it as it stood -- are
each given a body of their own where it stood and flung the way it was hit, spread as its identity says, the same each time;
from the same 64 bodies the pieces knocked over have, those there are none for not flung (`DCI1017`). Come to rest, each is
drawn where it lies, nobody's piece: in nobody's way, no part of the navigation, kept by no save. Broken once it breaks no
more; put back -- unseen ten minutes by default, as its `Restore` says, a new round, a save taken back -- it is whole again and
what flew from it is gone. A save keeps what is left of it, not what flew. Told `DreamCity.Event.Piece.Broken`, with how many
of its pieces were flung (`FDreamCityPieceEvent::Flung`). A piece that breaks into a geometry collection, which nothing of
DreamCity's breaks, is put away whole, said once of each (`DCI1018`).

A door whose react says `Break` is broken open, hit fast enough: swung open the way it was hit -- into its face from its
street, out of it from behind, or as it may swing -- or slid, and left so whatever its lock says until it is put back, its
points off; told opened and forced (`DreamCity.Event.Door.Opened`, `bForced`, who broke it where they are a player). Its lock
still says what it said: a crowd and the navigation, who ask its lock, go through it no more than before (`DCI1019` where what
is behind it is not ready). Given pieces to break into, its leaf is flung and its doorway left open. Put back, it is shut,
told (`Door.Closed`). A curtain is gone through, and breaks open no more than it shuts.

## Carrying

A piece its kit says may be carried (`carry`, `Kits.md`) -- where it was baked or moved, not going, carried, put away or hidden
-- is taken up into someone's hand (`Carry(City, Piece, User, Hand, Socket)`): it is given a body of its own, as one knocked
over is, that goes with the hand, its grip -- its carry's `Grip`, the middle of its box where it says none -- at the socket,
turned to the hand as it is now. Carried, it is still, in nobody's way and pushing nothing -- no pawn, body or vehicle blocked
by it -- but there to be looked at; its original hidden, it stands nowhere on the ground (`OnAreaChanged`, its box to none),
and its points are off, whoever was at them losing them (`Spot.Lost`). What stood on it -- its foot on its top -- and reacts
is let go to fall, kept where it comes to rest. A body carried is never put back as one made ready and wanted no more, nor
knocked or kicked out of the hand.

What is carried is put down where it is set (`Drop(City, Piece, Where)`) -- on the ground, as the game finds it -- drawn there
at once, moved, its points with it; or thrown (`Throw(City, Piece, Velocity)`), where its carry says it may be, let go to fly
and drawn where it comes to rest as a piece knocked over is. A piece carried, or one standing where it is, is put away
(`Stow`) into a game's keeping: drawn nowhere, its points off, until it is placed again anywhere (`Place(City, Piece,
Where)`); the game keeps which piece of which city it has. Whoever carried a piece gone -- the hand or its actor destroyed,
or let go of -- it is put down where it is (`DCI1016`): upright, turned as it faced, its foot on what is below it
(`DownWhereItIs`; `DownAt` the same at any place). Each is kept until a new round, as a piece moved is.

What is carried, put away or placed is told among the agents' events: `DreamCity.Event.Piece.Taken` as it is taken up or put
away (`FDreamCityPieceEvent::bStowed`), with who carries it (`Holder`); `DreamCity.Event.Piece.Moved` as it is put down, comes
to rest thrown, or is placed. `IsCarried` and `CarriedBy` say who carries what; `FindCarriable` the pieces that may be carried
on the ground near a place, nearest first, those moved where they are now. A piece carried taken from whoever carries it
otherwise -- put back, a new round, a save taken back, or its holder gone -- is told by `OnCarryLost`. What may not be carried,
put down, thrown, put away or placed as asked is said (`DCI1015`), and nothing is done.

## Put back

A piece changed is put back as its state's `Restore` says: knocked, bent or broken, by default once nobody has seen it for ten
minutes -- its react's `Restore = Unseen(...)` its own time, `Never` and `Round` as they say -- looked at every second: no
player sees where it is or where it was, and all are 60 m off or more. An owner's change is put back by its owner alone. As a
new round begins every piece is put back, its owner's too; and, more than 4096 changed that may be put back, the one changed
longest ago and seen by nobody lately (`DCI1009`, with how many there are and how many are held to) -- none held to: no
owner's, none kept over rounds, none carried, nor counted among them, so that a story's gates and a room's hidden pieces by
the thousand leave the rest their room. One kept over rounds is left as it is by all of these (A story's pieces).
A piece carried, put away, put down, thrown, or fallen as what it stood on was taken,
is kept until a new round. Put back, a piece's points are on again as its state no longer puts them off; and taken back from a
save, off again as the state the save kept says.

## Over a save

A city's interaction component keeps, with what is held of its points, how its pieces stand, by their identities -- one going
as the save is taken, where it is then; one carried, put down where it is, nobody carrying it as the save is taken back; one
put away, put away. Taken back, they stand as they did; what the city draws no instance of now -- baked
again since -- is said and let go, each and how many (`DCI1008`), and the rest are put back. `SaveState` and `LoadState` write
it to and read it from a game's own archive, meshes and materials by their names, bound to no save game; `ChangesSince` gives
the changes after a numbered one and what was put back since -- what a game sends on to others.

## Snapshots

A game takes how the pieces of some of a city's blocks stand into memory, `CaptureBlocks(City, Blocks)` -- as a stretch of
its story begins, say -- and puts them back so, `RestoreBlocks(City, Snapshot)`, as it falls apart: each block of the
snapshot as it was taken, all in that frame, its pieces that stand otherwise and the snapshot had not put back; every other
block left as it is. Or it puts some blocks back as baked, `ResetBlocks(City, Blocks)`. Each piece is of the block it was
baked in, by where it was baked: a bench on a road's sidewalk of the block on that side of the road, and one knocked into
the next block of its own still. Blocks given none, every block's and what stands on none; `NumChangedIn` counts a block's
changed. Where pieces changed is told once as all are set, each place one box (`OnAreaChanged`, `IsTellingAreas` true as it
is), then `OnAreasTold` once, and what stands in the way once: the navigation gathers the cells the places meet and makes
each again once, not once for each piece or place there.

Where setting many pieces in a frame would show, a game spreads it over frames, `SetBlockSpread` (`FDreamCityBlockSpread`,
off as made): what is set is worked out in the frame asked and its pieces set at most so many a frame (`PiecesPerFrame`), or
for so long a frame (`MillisecondsPerFrame`, at least one piece), the first share in that frame; where pieces changed and what
stands in the way still told once, as the last is set, and `OnBlocksSet` said then. Spread, `RestoreBlocks` gives back what
it worked out -- `PutBack` and `ResetBlocks`'s count what is to be put back, not what was. `IsSettingBlocks` says whether
blocks are being set yet, `FinishBlocks` sets the rest at once, and `GetBlockSpreadStats` how the last were set: over how many
frames, the longest frame's share and how long the telling took. Taking blocks, taking back or resetting others, taking back
the whole city or some pieces, or a save of the crowd's, finishes those being set first; turned off, so does the switch. Off,
it all happens in the frame asked as before.

A snapshot (`FDreamCityBlockSnapshot`) keeps what a save keeps of each piece that stands other than baked -- knocked over,
broken, bent, moved, a door open, a game's flags; one going where it is now, one carried put down where it is, taken from
whoever carries it as the snapshot is taken back (`OnCarryLost`) -- and of each block its print: where its middle is, how
large it is, its region, the roads round it and its corners -- where its boundary turns from one of them to another. What an
owner hid or drew another in place of is the owner's, and a door's lock a game's to set as it goes: neither is taken, put
back or reset. What was flung from a piece broken is not kept: a piece broken is taken back broken, nothing flung. A snapshot
is kept in memory; every field is a save's, should a game write it.

Baked anew, a block whose identity is no more is found again by its print (`DreamCity::Blocks::Follow`): the block of its
region whose middle is within 8 m and whose area is from half to twice, sharing the most of its roads, then of its corners,
then the nearest; a
piece whose identity is no more, by its kit's slot within a metre of where it was baked, in its block. A block not found is
left as the city has it, its pieces lost. `RestoreBlocks` gives back what it did block by block
(`FDreamCityBlockRestoreReport`) and says it in a line (`DCI1025`), a warning where a block or a piece was not found.

`DreamCity::Blocks` (`DreamCityBlockQuery.h`) asks of a city's blocks on any thread, by their shapes to the road centrelines,
not their bounds: the block a point is in (`BlockAt`, none on a centreline or outside the city), those a circle or a polygon
meets (`BlocksWithin`, `BlocksIn`, by identity), a block's region (`RegionOf`).

A blueprint asks the same of a city (`UDreamCityBlocksLibrary`: `BlockAt`, `BlocksWithin`, `BlocksIn`, `FindBlock`,
`RegionOfBlock`) and takes, puts back and resets blocks through the city's interaction component (`CaptureBlocks`,
`RestoreBlocks`, `ResetBlocks`, `NumChangedIn`), each block named by its identity as text. A name that is no block's is said
(`DCI1026`) and left out; of names none of which is a block's, nothing is taken or reset -- not the whole city, as none named
is. How long taking back 200 pieces takes is timed by `CityPerf.Interact.Blocks`.

## A story's pieces

A piece a story changes for good -- a kiosk broken that stays broken -- is kept as it is over rounds, `SetPieceKept(City,
Piece, true)`, whether it stands as baked yet or not: a new round, its block put back as baked (`ResetBlocks`), nobody having
seen it for a while and too many pieces changed leave it as it is, however it is changed since. `RestorePiece` puts it back as
baked and a snapshot taken back sets it as the snapshot had it, kept still either way; `SetPieceKept(City, Piece, false)` lets
it go, as it stands, to be put back as any piece is. Being kept is a game's to set, as a door's lock is: no snapshot takes
it; a save does.

A gate a story opens and shuts is a door of a kit, its react `Knock = Fixed; Kick = Fixed;` where nothing should break it
open: `SetGateOpen(City, Item, bOpen)` opens it -- the story's lock let go, opened as if forced -- or shuts it and locks it,
`Owner` the story's (`"Story"` unsaid), so that nobody opens it, the navigation as a door locked, until the story opens it.
The lock is let go as a new round begins, as every game's is: a story sets it each round.

A game finds the pieces by the anchor and a tag a city's .dct and grammars give them (City.md, Story pieces):
`UDreamCityStoryLibrary` finds the nearest, reskins it or keeps it, and opens or shuts every door tagged `gate` on an
anchor's lot through `SetGateOpen`, `Owner` `Story`, each leaf kept over rounds (`SetPieceKept`) so that the city does not put
it back as it puts back the oldest of the pieces it changed.

## Seen and counted

`DreamCity.Interact.Report` says how many pieces are moved, hidden, drawn with another mesh, drawn moved or changed and with a
body; under `DreamCity.Interact.Debug` those near the view are drawn as their boxes -- moved a muted blue, hidden grey, bent or
drawn with another mesh a muted red, with a body amber. `stat DreamCity` counts them, and what making them ready and putting
them back costs. A door is drawn so while it stands open; its ways through as off while it lets nobody in particular through
from outside. `stat DreamCity` counts the doors moving.

The test host's placeholder player opens or shuts the door before them, E, and kicks what is before its feet, F; `-DreamCityKnock=x,y,z,vx,vy,vz[,kg]` throws a box the
size of a small car from there at that speed, and `-DreamCityKick=x,y,z,vx,vy,vz` kicks the piece that reacts nearest
x,y,z, within 3 m, once, `-DreamCityThrowAt=` seconds in: for a shot tour to see them hit. Its log says what each box hits
-- the piece of a city, or that it is none -- and how the first piece it hit stands 8 s later; `-DreamCityWatch=x,y,z` says
the points within 2.5 m of there and their state as it throws and every 2 s after, for 10 s. Under
`DreamCity.Interact.Debug` each door near the view is drawn with the sweep its leaf takes each way it may open -- or slide --
and where it stands now, and over it whether it lets nobody in particular in from its street and which of its layers says so:
`open (default)`, `locked (shop)`, `not ready (interior)`.
`-DreamCityOpenDoor=x,y,z[,inside][,force]` opens the door nearest there, within 3 m, as the first player;
`-DreamCityStand=x,y,z,seconds` stands someone there, in the way as a pawn is, for so many seconds; `-DreamCityShops=<weight>`
sends more of a crowd's people to the shops' doors at every hour; and `-DreamCityHour=<h>` keeps the city's clock at that hour
whatever a tour's sun sets it to. `-DreamCityCarry=x,y,z,s` has the first placeholder player, stood beside the piece that may
be carried nearest there, within 3 m, pick it up so many seconds in; `-DreamCityCarryTo=x,y,z,yaw,s` its feet there, turned so,
put down what it carries before it; `-DreamCityThrowCarried=s` throw it; and `-DreamCitySaveLoad=s` takes the agents' state and
gives it back at once, a save and a load. What the doors, the points used and the pieces carried tell is said in its log.

## Diagnostics

| | | |
| --- | --- | --- |
| `DCI1003` | warning | a save taken back held a point of a piece, or a component's, there no longer -- the city baked again since -- or taken: let go, each said |
| `DCI1004` | warning | a point component names a kit's slot that no kit read in the editor, nor any city of the world, has, or one with no points |
| `DCI1005` | warning | a point component a game made as it ran has no key: what is held of it is not kept |
| `DCI1006` | warning | a point component has a key another has already: what is held of it is not kept |
| `DCI1007` | display | a crowd's people of a type have no pose for a kind of point near the players: they stand by it, holding it |
| `DCI1008` | warning | a save taken back changed a piece the city draws no instance of now -- baked again since: let go, each said and how many |
| `DCI1009` | display | a city has more pieces changed that may be put back than are kept (how many, and how many held to): the oldest seen by nobody lately put back |
| `DCI1010` | display | as many pieces have a body of their own as may: one more is not given one now |
| `DCI1011` | warning | a piece to hide, draw with another mesh or set going is none the city draws as an instance |
| `DCI1012` | warning | a point's `Event` names no registered gameplay tag: used is told without it, said once each |
| `DCI1013` | warning | a door to open, shut or ask the lock of is none: the item is no door |
| `DCI1014` | display | as many doors move as may at once: one more is put where it goes at once |
| `DCI1015` | warning | a piece to carry, put down, throw, put away or place may not be: its kit says no carry, someone carries it already or nobody does, it is going still, it is put away or not, or its carry says it is not thrown |
| `DCI1016` | log | whoever carried a piece is gone: it is put down where it was |
| `DCI1017` | log | a piece broken, no body left for one of its pieces to fling: those fewer flung |
| `DCI1018` | warning | a piece breaks into a geometry collection, which nothing here breaks: put away whole, said once of each |
| `DCI1019` | log | a door broken open, what is behind it not ready: it stands open, nobody let through |
| `DCI1020` | warning | a point's kind has no gameplay tag `DreamCity.Spot.<Kind>` as its Smart Object definition is made: its slot is of `DreamCity.Spot` (`Extras/DreamCitySmartObjects`) |
| `DCI1021` | warning | a world has no Smart Objects running: none of its points made Smart Objects, said once |
| `DCI1022` | display | more points come within reach of the players in a frame than are made a frame: the rest made the frames after |
| `DCI1023` | warning | a slot claimed or taken into use through the Smart Objects that Dream City will not have them hold: put out of it |
| `DCI1024` | warning | no Smart Object definitions named, or none of a kind of point: those points not made Smart Objects, said once each |
| `DCI1025` | log, warning | a snapshot of blocks taken back: how many of its blocks and pieces by identity, found again and not found; a warning where any was not, or a block to take is none |
| `DCI1026` | warning | a blueprint named a block of a city's that is none, to take, reset or count: left out |
| `DCG5082` | warning | a piece of a slot that moves is bent onto a curve (`Fit = Deform`): drawn as triangles, it does not move and is no item |

## Not yet

- A piece that breaks into a geometry collection is put away whole: breaking one is for a plugin of its own.
- What stands on a piece carried off and does not react stays where it stood, in the air: a kit's pieces stacked on one
  another that may be carried should all react.
- A piece bent onto a curve (`Fit = Deform`) is drawn as triangles, not an instance: no item of the table, it does not move.
- The points near the players are Smart Objects only through a plugin of its own, `Extras/DreamCitySmartObjects` (its
  `README.md`), Dream City's table the truth; what needs an actor of the object's -- GameplayInteractions, ContextualAnim, a
  smart object's world conditions -- is not met.
