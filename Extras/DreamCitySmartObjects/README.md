# Dream City Smart Objects

A plugin of its own, outside Dream City's: the points of a game's cities near its players as the engine's Smart Objects, so
that a game's code that uses them -- a StateTree's own find-and-claim task, a behavior tree's, the gameplay debugger -- finds,
claims and uses a city's seats, places to lean and lie, and what is used. Dream City knows nothing of it and builds and runs
without it; it needs Dream City and the engine's SmartObjects plugin (and, through it, MassEntity, GameplayAbilities and the
rest it brings).

Dream City's own table of who holds what (`Interaction.md`) is the truth. A Smart Object is no more than how a point near a
player is shown to whatever asks the engine's: made as the point comes within reach, gone as it leaves, and nothing of it
kept -- a seat held through them is held in the table, which a save keeps and the crowd's people far off share.

## Using it

Copy `Extras/DreamCitySmartObjects` into a project's `Plugins` beside Dream City and enable it, and SmartObjects. An engine
finds no plugin inside another plugin's folder: copy it.

Make the definitions of a city's points from the city as it is baked, with the editor's commandlet:

```
UnrealEditor-Cmd.exe Game.uproject -run=DreamCitySmartObjects -City=/Game/DreamCity/Town -Out=/Game/DreamCity/SmartObjects
```

one `USmartObjectDefinition` for each point of each kind of piece -- `SOD_<Kit>_<Slot>_<Point>`, a bench of two seats two
of them; of the points a grammar marked, one of each kind, `SOD_Marked_<kind>` -- and their list, `DA_DreamCitySmartObjects` (`UDreamCitySmartObjectDefinitions`), which keeps those of a city
made before and makes this city's again. The kits are the truth: make them again as the kits change. Name the list in the
project's settings, *Plugins > Dream City Smart Objects* (`UDreamCitySmartObjectsSettings`, in `DefaultGame.ini`):

```ini
[/Script/DreamCitySmartObjects.DreamCitySmartObjectsSettings]
Definitions=/Game/DreamCity/SmartObjects/DA_DreamCitySmartObjects.DA_DreamCitySmartObjects
Radius=4000
MaxPerFrame=50
```

Each definition is a slot of one, at the point's place and facing its way: a point laid along its piece as many times as it
fits (`Every`) is a Smart Object each time it is laid, and so is each point of a piece, every one claimed by itself. A slot's
activity tag is its point's kind -- `DreamCity.Spot.Seat`, `.Lean`, `.Lie`, `.Use`, `.Stand` -- or, of a game's own kind,
`DreamCity.Spot.<Kind>` where the project has that tag, else `DreamCity.Spot` (`DCI1020`). It has a way in 60 cm out to
each side the point is come to from, facing it, and its behavior definition is a `UDreamCitySmartObjectBehavior`: the point's
kind, the word its animation goes by and its event. The animation is the game's to play.

## As it runs

In a game's world (`UDreamCitySmartObjectsSubsystem`), the points within `Radius` (40 m) of each local player's view across
the ground are Smart Objects, the nearest first, `MaxPerFrame` (50) made a frame (`DCI1022` where more come at once); a point
made stays until it is 5 m further, then goes. The further `Radius`, the more each search of the engine's has to go through:
measured over 100,000 of them in a city's own spread, a search 50 m across either way took 75 us, one 200 m 0.6 ms --
leave it near the 40 m it is. Its owner data (`FDreamCitySmartObjectOwner`) says which city, point (`FDreamCitySpotRef`) and
piece it is of.

- A point anyone holds otherwise -- someone of a crowd, a player through Dream City's own interactor -- or taken with another
  of its piece is claimed for Dream City (`FDreamCitySmartObjectMirror`, at the highest priority): shown claimed, and
  claimed by nobody through the Smart Objects.
- A slot claimed through them is reserved in the table as the claimer's: a `FDreamCitySmartObjectUser` claims it as
  whoever it names -- a player, someone of a cast; an actor's user data (`FSmartObjectActorUserData`), as a game's character
  of that actor; anything else, as one of the slot's own. Their reservation is kept as long as their claim; taken into use
  (`MarkSlotAsOccupied`, of `UDreamCitySmartObjectBehavior`), it is in use in the table; let go, let go of.
- One the table will not have them hold (`DCI1023`), or that is no longer theirs in it -- a player before them took it -- and
  one gone off, its piece knocked over, carried or broken, is made again: the engine tells whoever held it their claim is
  lost. One off is made once it is on again.
- One held through them is not let go of out of reach while it is theirs.
- One whose piece is moved goes with it.

`DreamCity.SmartObjects.Report` says how many points are Smart Objects now, and how many held through them. `SetViewers`
and `SetDefinitions` put a test's or a tool's in place of the players' views and the settings' definitions.

## Not met

What needs an actor of the object's -- GameplayInteractions, ContextualAnim, a smart object's world conditions -- or an
AI controller and a pawn of the user's -- GameplayBehaviors -- is not met: a city's pieces are instances, and its crowd's
people no pawns. A game's code that uses the subsystem's own find, claim, use and let go is.
