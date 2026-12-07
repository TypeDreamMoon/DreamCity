# Crowd

The people on a city's walkways at run time, from what its asset keeps of them (`Roads.md`, What moves along the
streets): people moved along the sidewalks, round the corners and over the crossings a fixed step at a time, round the
players, crossing the roads as the traffic's lights and gaps let them. One module, `DreamCityCrowd`, on what traffic and
people share (`DreamCityAgents`, `Traffic.md`) and on the traffic itself.

## Using it

Add a **Dream City Crowd** component (`UDreamCityCrowdComponent`) to a city's actor -- its `City` is then the actor's --
or to any actor with `City` set to a baked city. With a Dream City Traffic on the same actor, people cross its roads by
its lights and gaps and it stops for them; `SetTraffic` names another. In a game, or in Play In Editor, the walkways fill
with people round the players at once, and keep them as they move.

| | |
| --- | --- |
| `People` | the kinds of person, each a static mesh, facing +X, standing on the bottom of its bounds as it was built -- less what they are stretched by to be drawn wherever its frames reach, a baked walk's -- its width the room they take; a weight for how often they come; the actor they are near the players, and the skinned body, physics asset and walk and idle animations a Dream City Person wears for them (below). With none, and no `Population`, plain figures |
| `Population`, `Platform` | more kinds, after `People`: a population another tool made -- DreamVEd's `DA_<crowd>` -- read by its properties' names (below); a variant over the budget of `Platform` (`PC_High`, `PC_Low`) left out |
| `MaxPeople`, `Density` | at most this many at once, as many as `Density` asks of the walkways round the players: people to a kilometre of walkway (300, 40), each sidewalk its share of them as its street is (`Agents.md`, Where and when) |
| `SpawnRadius`, `MinSpawnDistance`, `DespawnRadius`, `ViewDistance` | new people come between `MinSpawnDistance` and `SpawnRadius` of a player where no player sees them, and go beyond `DespawnRadius` of every player where none does; a player sees someone out to `ViewDistance` (150 m, 40 m, 180 m, 200 m) |
| `WalkSpeed` | how fast people like to walk, each a share faster or slower (1.35 m/s) |
| `Seed` | with the city's seed, what the crowd's randomness is drawn from |
| `StepRate` | steps a second (30) |
| `bStepAhead` | whether the next step is begun as the crowd's tick ends, on other threads while the rest of the frame goes on (on: Walking below) |
| `bActors`, `ActorRadius`, `MaxActors` | whether people near the players are actors; within `ActorRadius` of a player at most `MaxActors` are, the nearest (on, 50 m, 60) |
| `WayBackReach` | how far off the walkways someone near the players looks for the way back to them, where a way can be found (150 m: below) |
| `StaggerSpeed`, `KnockDownSpeed`, `ThrowSpeed` | how fast something must come at someone to make them stagger, knock them down, throw them (0.8 m/s, 4 m/s, 9 m/s) |
| `DodgeTime`, `DodgeSpeed` | someone a vehicle would reach within this long runs out of its way this fast (1.5 s, 4.5 m/s) |
| `DodgeFromSpeed`, `DodgeClearance` | what moves slower than this sends nobody running; someone runs from what would pass this near them, beyond its half width and their room (3 m/s, 1 m) |
| `SpawnsPerStep`, `StuckTime` | new people a step at most; someone stood still this long where no player sees them is taken away (4, 120 s) |
| `SpeedSpread`, `Acceleration`, `Deceleration` | how much faster or slower than `WalkSpeed` each walks; how fast they get up to speed and how hard they slow down (15%, 2 m/s², 5 m/s²) |
| `LookAhead`, `Gap`, `SideSpeed` | how far ahead they look for someone in their way, the gap they keep behind someone, how fast they step aside (4 m, 0.3 m, 0.7 m/s) |
| `AlongWeight`, `CornerWeight`, `CrossingWeight`, `OpenWeight` | at the end of a walkway, how likely each goes on along the sidewalk, round the corner, over the road or across open ground -- a park, a plaza, a square; 0 for a way never taken where there is another (2, 1, 1, 1) |
| `CrossingMargin`, `CrossingHurry` | over a crossing with lights people start only with this long to spare; they cross this much faster than they walk (2 s, 1.15) |
| `SirenLead` | nobody steps onto a crossing a vehicle with its siren on comes over within this long, green or not, whatever their behaviour says (8 s; Traffic.md, Duties); those on it go on over |
| `JaywalkShare`, `JaywalkGap`, `JaywalkMaxLanes` | away from its crossings, how likely people are to cross a road from each stretch of sidewalk they come onto; only into a gap in its traffic that leaves them this long when they are over each lane; never a road of more lanes than this (0.1, 3 s, 4) |
| `bLifeDensity` | whether how many are out follows the tide of the city's routines by the hour -- few at night, most as they go to work and come home (on; `Life.md`, Routines) |
| `TripDistance`, `MinTripDistance` | how far they go at most and at least, in a straight line (600 m, 30 m) |
| `MinStay`, `MaxStay` | how long someone stays where they come and do not go in (20 s, 90 s) |
| `MinUseStay`, `MaxUseStay` | how long someone stays at a point of the kind use -- a machine, a bin (3 s, 8 s) |
| `bAskHomeDoors` | whether the crowd's own trips to a home's door ask its lock as any other door's: who lives there in -- a resident at their own, a passer-by at the home their day drew them -- anyone else kept out and sent elsewhere (on: below) |
| `PassUseTags`, `PassUseChance`, `PassUseReach` | someone on a trip of the crowd's own uses a free point of the kind use with one of these tags within this of them on their way, with this chance each time they are looked at, every couple of seconds -- then goes on where they were going (none, 0, 4 m) |
| `LineWait` | how long someone come to a bus or tram stop waits for one before going on on foot (15 min: [Transit.md](Transit.md#buses-and-trams)) |
| `DensityRules` | how many people come where and when, and of what types (`Agents.md`, Where and when) |
| `Characters` | the people of a story the crowd keeps, always somewhere (`Agents.md`, The people the city knows) |

Changed in the details panel -- in Play In Editor too, on the component the game is running -- what only says how the
people there walk and come and go, or what is near the players, is taken on at once by the crowd walking, each keeping the
pace they were given; the kinds of person, their seed and the step rate make it again, filled at once, on the next tick.

`SetViewers` keeps the crowd round given points of view instead of the players'. `Restart` throws it away; it is made
again, filled at once, on the next tick, as it is when the city is baked again. `AddMover` adds something of a game's
own -- a vehicle not of the traffic -- for people to keep out of the way of and be hit by; the traffic's vehicles and the
players count already.

Which way people go on, when they cross, how they take a hit and whether they run from what comes at them a game can answer
for them; the crowd runs on the world's city clock, finds the traffic of its city wherever it is, and tells what happens to
its people (`Agents.md`). A type of person -- or the crowd -- can have a behaviour, a StateTree each of them runs: where
they go, when they cross, how fast they walk, how they take a hit, step by step (`Behaviour.md`).

## Walking

`FDreamCityCrowdSim` (`DreamCityCrowdSim.h`) is the crowd as numbers: each person a place on the walk graph -- the edge,
how far along it, which way, how far to one side of its middle -- and a speed. It draws nothing, collides with nothing
and loads nothing, so it runs the same in a test as in a game. Each step:

- **The way on.** Coming onto a walkway, someone chooses where they go at its end: along the next sidewalk twice as
  often as round a corner, over a road or across open ground, back the way they came only at a dead end. Across a park, a
  plaza or a square they walk from a corner of the sidewalks round it to its middle, and on from there to another corner
  (the walk graph's ways across open ground, `Traffic.md`); people come there as they come on the sidewalks, and a place
  in it -- a bench in a park -- is reached by them.
- **Never into each other.** Each step everyone moves one by one, whoever goes first first (below): each as far as they
  want, and as far across as they want, but never nearer anyone on the walkway they end on than the room both take --
  those already moved where they are now, those still to move where they were. Standing where they are always fits, as
  everyone before them kept clear of it, so nobody ever walks into anybody along a walkway, however crowded; where
  someone comes onto another walkway beside someone, they come onto it as near the side they would as there is room.
- **Who goes first.** One order for everyone, the same as each of two sees it: riding an escalator or a lift; over a road;
  just off one and leaving its kerb; let over one and stepping onto it; walking; and standing -- waiting at a kerb, told
  to, or come where they were going. Within each, whoever was made first. Everyone gives way only to whoever goes before
  them, so that nobody waits on anyone waiting on them: no two, nor any ring of them, ever stand waiting on each other.
  (Someone running from something, when a game tells them to, would go above walking and below those at the road.)
- **Keeping out of each other's way.** Everyone keeps to their side of the way -- the right, or the left where the city
  keeps left -- each at a distance of their own from the middle. From where everyone stood at the step's start, measured
  where they stand rather than along the walkways, which bend at the kerbs -- but along them for whoever is on the same
  walkway, on the next where they are about to go onto it, or about to come onto theirs, so that both of two see the same
  -- they slow behind whoever is ahead going their way. Where across their way they go is one choice: the clear place
  nearest where they would be, among everyone ahead in their way to go by -- coming at them, across their way, or slower
  -- by as much as they like to pass by, or with no room for that by the room both take; never across anyone beside them.
  So they step to the side of whoever is coming that there is room on, pass the slow on whichever side is clear, and go
  round what stands in the way -- but with anyone coming at them ahead, they keep as far to their own side as there is
  room, and never go over the middle into the half those coming keep to, to pass anyone or go round anything. Whoever goes first is let by: someone coming at them is waited for, short of them, where
  where they go across does not clear them; someone crossing their way is waited for; and whoever goes after them is only
  never walked into -- it is theirs to make way. With no room across to let someone who goes first by, they step back,
  slowly, out of their way -- all of a queue together, each seeing them coming -- until there is. Near the end of a
  walkway they look round the corner as they will face on the next, at those on other walkways; someone to one side of a bending way goes round the
  bend on its mitred side.
- **At a crossing's kerb, whoever comes off goes first.** Waiting to go over a crossing, someone stands back from its kerb
  by the room someone stepping off it there takes, as far to their own side as there is room: out of the way of those
  coming off it, who step off past them, and of those going on round the corner. Coming up to it along the same walkway
  to go over the same crossing, people queue there single file -- each behind the one ahead of them, never abreast of
  them nor round them -- so that nobody in front is held between whoever comes off and the one beside them. Someone coming off it near the kerb in
  their line is let off first: they hold back until they are. And nobody is let over a crossing -- whatever answers --
  without room to step off it at the far side: as the traffic keeps a junction clear, people keep a crossing so, never
  standing on it waiting for room at its far kerb with the traffic held for them.
- **Over a road.** Coming to a crossing, they ask whether they may go. At lights, only on red for the road crossed, with
  time to cross and two seconds to spare; anywhere, only when nothing coming over the crossing could not stop short of it
  comfortably, and no vehicle in the junction already is on its way out over it -- a crossing where a road leaves the
  junction -- however slowly it comes: it is let out first, or kept waiting by a busy crowd it would keep every way
  through the junction that crosses its own waiting too. Otherwise they wait at the kerb, facing the road. A road with no
  traffic, they cross as they come to it. Let over, but kept off the road at its kerb, standing there more than 2 s, they
  are let over no more -- nor the traffic kept off it for them -- and asked again; going on another way than the one they
  were let over for, they are asked again there.
- **Over a road away from its crossings.** Coming onto a stretch of sidewalk, now and then someone crosses its road
  straight over instead (`JaywalkShare`; the walk graph's ways over the roads, `Traffic.md`): someone going somewhere, where
  that saves them 20 m or more of the way round by a crossing to the sidewalk across it; someone going nowhere in
  particular, at a way over it ahead of them. Never over a road of more lanes than `JaywalkMaxLanes`. They step over to the
  kerb as they come to it, where nobody coming is in the way, and ask as at a crossing: there are no lights, and they go
  only into a gap in the traffic -- nothing on a lane they cross reaching where they cross it until `JaywalkGap` after
  they are over it -- or wait at the kerb, facing the road, ten seconds at most before walking on. Over, they wait up on
  the far kerb for room on the sidewalk, three seconds at most, and walk on along it the way they were walking, or on
  their way. Drawn from who they are and where, not from the crowd's own stream.
- **Coming and going.** People beyond `DespawnRadius` of every player, or stood still two minutes, where none sees them,
  go. New ones come, a few a step, on sidewalks and corners round the players, where none sees them, never within
  `MinSpawnDistance`, with room where they stand. When the crowd is first made the walkways fill at once, seen or not.

Anyone on a crossing, or let onto it, is an obstacle short of it on every track over it: the traffic stops for them. On
their way over a road away from its crossings, only on the lanes they have still to cross.

What stands in the way on a walkway, still -- what the world's agents say does (`Agents.md`, In the way), a bench knocked over
onto the walk -- is kept round as someone standing there is (`FDreamCityCrowdSim::SetBlocks`, each blocker a row of discs along
its length on the ground, `DreamCity::Agents::FootprintOf`): out of the line they keep to whichever side there is room, nearer their own, and slowed short of it while it is
in their way.

The same seed, players and traffic make the same people: everything is done in slot order, from one random stream. How
fast each walks and where across the way is worked out for everyone at once on the task graph, each reading only where
everyone stood; what they are let do at the roads -- which a game's or a behaviour's answer may decide -- and the moving
follow, one by one in slot order. With `bStepAhead`, the next step's working out is begun as the crowd's tick ends, on
other threads while the rest of the frame goes on, and taken up as the step is taken; anything told the crowd in between
-- someone added, ordered, put back on the walkways -- waits for it, and the step is worked out again. Written
(`FDreamCityCrowdSim::Serialize`) -- everyone in their slot, the stream where it is -- and read back into a crowd made for the
same walkways and kinds, it goes on as it would have (`Agents.md`, Over a save).

What its people do about the stimuli about them -- run, look on, keep out of the way -- the crowd works out each step,
far off as near (Life.md, Reactions), by the orders above laid over their behaviour's.

## Near the players

Within `ActorRadius` of a player a person is an actor: the kind's `Actor`, or a Dream City Person (`ADreamCityPerson`)
wearing its mesh, walked where the crowd says. Off the walkways it stays an actor whatever its distance until it is back.

- **Hit.** A vehicle, a player, or anything added, touching someone, hits them by how fast it came at them: slower than
  `StaggerSpeed`, a nudge; then a stagger; from `KnockDownSpeed`, knocked down; from `ThrowSpeed`, thrown. A player on foot
  only ever staggers them. The actor reacts on its own; once up again it walks back to the nearest walkway, to the side of
  it it comes from, and takes it up. Someone down, or about, in a lane is an obstacle there: the traffic stops for them.
  Back on a walkway beside the road -- a sidewalk, a corner a turn passes close by -- they are not, however near a lane.
- **Out of the way.** Someone a vehicle would pass within its half width and a metre of, in `DodgeTime`, runs across its
  path, away from it, for a second, and walks back.
- **Getting back.** Someone off the walkways -- got up again, run from a car -- goes back to the walkway nearest them by a
  way found: over the world's navigation mesh, where it has one (the city on it: Navigation below), or by the game's own,
  `FindWayBack`; from as far off as `WayBackReach`, along its points, found afresh every few seconds. With no way to be
  found, they walk straight back from no further than 30 m; further off, or with no way there, they stay where they are,
  and go once nobody sees them.

Who is an actor, who is hit, who gets out of the way and how they walk back are worked out on the crowd's own steps, from
where everyone and everything moving stood at the step -- someone off the walkways where their own steps have taken them
-- and each frame only puts the actors between two steps. So what the people near a player do is the same at any frame
rate no lower than the step rate, for the same players at each step; how an actor reacts to a hit -- staggering, falling,
limp in the physics scene, getting up -- is its own, on the world's frames (`Architecture.md`, Traffic and people are simulated by DreamCity).

**People of a game's own.** A kind's `Actor` is any actor that is an `IDreamCityCrowdPerson` (`DreamCityCrowdPerson.h`):
it is told what it is -- put away, walked, left to react -- where its feet go and how fast it walks while walked, and that
it was hit and how hard; it tells whether it is still reacting, and where its feet are.

**A Dream City Person.** A capsule players bump into and traces see, but which stops no car, and a skinned `Body`, or the
kind's mesh where it has none. Walking, the body plays `WalkAnimation` at the rate its speed asks of
`WalkAnimationSpeed`, and `IdleAnimation` standing -- unless it has an animation Blueprint of its own, which reads
`GetState`, `GetSpeed` and `IsFaceUp`. Hit, it:

- staggers back from what hit it for `StaggerTime`, turning to it, playing `StaggerAnimation`, pushed back at
  `StaggerPush` dying away in `PushFades`;
- knocked down, plays `FallAnimation` and lies `LieTime`; with no fall to play, it goes limp as thrown, at half the
  speed;
- thrown, goes limp in the physics scene by the body's physics asset, sent at `ThrowShare` of what hit it and up at
  `ThrowLift` of it, until it has been still a second, or `MaxLimpTime`;

and gets up where it lies, face up or face down by which way its front looks -- `GetUpFaceUpAnimation`,
`GetUpFaceDownAnimation` -- its feet on the ground beneath. With only a mesh, knocked down or thrown it tips over and
lies. `OnHit` is for a Blueprint to add a cry or a sound.

`Outfit`, and any other skinned mesh on the actor, follows the body's pose: for people like City Sample's, whose body is a
bare skeleton dressed by other meshes, the body is then moved and not drawn, its pose kept up all the same.

**A population.** `Population` is a data asset of people another tool made, read by the names of its properties, so that DreamCity and the tool depend on nothing of each other's (`DreamCityPopulation.h`): DreamVEd's population, `UDreamVEdPopulation`, is one. Each of its `Variants` is a kind -- its `FarMesh` far off, by its `Weight`; its `SkeletalMesh` the body a Dream City Person wears near the players, limp by the population's `PhysicsAsset`, walking and standing by its `WalkAnimation` and `IdleAnimation`; named by its `Id` -- after the kinds of `People`, so `DensityRules` and `Characters` name them by their place after those. A variant whose `OverBudgetPlatforms` names `Platform` is left out, and so is one with no far mesh, which the crowd draws its people by, and one whose `SkeletalMesh` does not load or cannot be moved, which worn would stand in its bind pose -- it has no skeleton, or runs an anim blueprint after its animation that has none and could not be compiled; the others come instead (`DreamCity.Crowd.Population.AVariantWhoseBodyCannotBeMovedIsLeftOut`). What is left out is said in the log, a warning for each variant as the crowd is made. A reference the asset holds soft is loaded as the crowd is made.

## Navigation

A baked city marks the navigation mesh its world builds over it (`Navigation.md`): each cell its roads, walked at ten times
the cost, its crossings over them, walked as the sidewalks are, what is no way at all -- roofs, a building's floors over
its ground floor, railways' tracks -- and its lifts, so that a way found over the city keeps to its sidewalks, crossings,
plazas and parks unless the road is far the shorter. As the game runs, what moves is marked over it too -- the pieces in
the way where they stand, each doorway by what its door lets through (`Navigation.md`, What moves). The crowd finds its
ways back over that mesh as the public walks, through no locked door, and so can a game's own characters, by the filter
that suits them -- with two budgets (`DreamCity::Navigation::FilterFor`):

- **The crowd's**: its ways are short, back to a walkway no further than `WayBackReach`, so its searches open no more than
  `CrowdSearchNodes` (4096) -- a search for where it cannot reach opens every node it may, on the game thread, some 0.8 ms
  at this. With no way found, the crowd does as it does without a mesh: walks straight back from no further than 30 m, or
  stays where it is. And a way not found is kept a few seconds (`FDreamCityNoWays`): from about the same place for about
  the same place, it is not looked for again until the navigation's marks change near it, within `WayBackReach`
  (`UDreamCityNavigationSubsystem::OnMarksChanged`), or the seconds are up.
- **A game's own characters'**: the mesh's whole, 65535 nodes (`Navigation.md`, The map), their ways as long as they go.

## Ways shut

A way can be shut to the crowd for a while -- a blockade between regions, a stage kept clear -- by the walk edges it shuts,
each told by whoever shuts it (`UDreamCityCrowdComponent::SetClosedWalkEdges(Source, Edges)`): each source's in place of
what it shut before, none given opening them, and what any source shuts is shut (`GetClosedWalkEdges`,
`OnClosedWalkEdgesChanged`). Each edge is all of it, or shut at a point along it (`FDreamCityShutEdge::At`): a blockade's
line. They are of the walk graph as the city is baked; a source tells its own again after a bake. Shut, an edge
(`FDreamCityCrowdSim::SetShut`):

- **is on no way found** (`FDreamCityWalkGraph::FindRoute`, its `Shut`): whoever is going somewhere finds their way again
  round it, and, with none, goes on as they will;
- **is walked onto by none**: at the end of a walkway each goes on along another, and back the way they came only where there
  is no other; none crosses a road away from the crossings onto it or from it;
- **is left by whoever is on it** away from where it is shut -- by its nearer end, where all of it is -- never past it; someone
  over a road away from its crossings, or at a point someone uses, is left to it;
- **is come on by none**: no one new comes on it -- on one shut at a point, only on the side of it where they may be (below).

What is shut is told to the crowd as it is made again, and not written with it: whoever shuts a way tells it again.

### Where people come

With ways shut, people come only where the players can walk to, and as far past what is shut as is in sight of it
(`FDreamCityCrowdSim::MayBeAt`). Each player is by the walkway nearest them within 50 m -- on one shut at a point, by its side
of the point. A walkway and its crossings, cut off from where the players are only by what is shut, has people only within
`SeenPastBlockade` (80 m, along the walkways, never past another way shut) of it; beyond, where none of the players could
walk anyway, as ever. Whoever is left past that out of sight is taken away. As many come as before: those that would have
been past go where the players can walk, more there where they were too few to go round. With nothing shut, the crowd is
the same to the last draw.

A game's areas kept clear shut theirs as the world's direction (Life.md, Profiles: `SetNoCrowdArea`, `bKeepOut`); where it has
none come, or fades them, no one spawns -- the crowd's own set of walk edges come on by none (`FDreamCityCrowdSim::SetNoneCome`).

## Drawing

Each kind is drawn with instances of its mesh, one instance a person for as long as they live; one whose person went is
hidden and kept for the next. A person is drawn between where they were a step ago and where they are. Each instance
has six custom data floats -- how far its person has walked, cm; how fast they walk, cm/s, 0 sitting, leaning or lying;
and how they are: 0 walking or standing, 1 sitting, 2 leaning, 3 lying; reacting to a stimulus 4 running, 5 cowering, 6 a
phone up (Life.md, Reactions); and 8 more under an umbrella in the rain (Life.md, Rain) -- for a material that animates the
mesh in step with them; then three a game directs (Life.md, Profiles): how far whitened, 0 to 1, and how far faded from sight,
0 to 1, as they go in a fade-out; and 1 while they drop frames, their instance held where it was. Walking in step, the first
is the one distance everyone has walked. Near, a person's character is told the same (`IDreamCityCrowdPerson::SetCrowdGait`,
`SetCrowdFade`, `SetCrowdGlitch`); a Dream City Person writes the fade on its meshes' custom primitive data 28 and 29 and the
dropped frames on 30, and pauses its animation while they last. An umbrella is drawn apart, an instance of it held up with each who carries one. Someone sitting, leaning or lying is drawn at their point, its
reference the instance's origin; a material that says it has fewer pose frames than that (its scalar `Poses`) has the mesh
made to look so: a little lower sat, stood before what it leans on, laid flat lying.

**A walk baked for far off.** A type's `Body` walking by its `WalkAnimation` is made such a mesh and material by baking
it (`DreamCity::Crowd::BakeWalk`, `DreamCityWalkBake.h`), in the editor or by

    -run=DreamCityBakeWalk -Body=/Game/.../SKM_Body -Walk=/Game/.../Walk [-Idle=/Game/.../Idle] -Out=/Game/Crowd/Walks
        [-Sit=/Game/.../Sit] [-Lean=/Game/.../Lean] [-Lie=/Game/.../Lie] [-Cower=/Game/.../Cower] [-Phone=/Game/.../Phone]
        [-Run=/Game/.../Run] [-Name=] [-Frames=24] [-RunFrames=16] [-LOD=] [-Speed=150] [-RunSpeed=330] [-Facing=-90]

which writes, under `Out`, `SM_<Name>` -- the body as it was made, of its fewest vertices unless `LOD` says, turned to
face +X, each vertex numbered in its second texture coordinates -- `T_<Name>`, each vertex's offset from there at each of
`Frames` frames of the walk's cycle and once more standing by `Idle` (or as the walk begins), its root held where it stands
however the walk moves it on; and `MI_<Name>`, an instance of `/DreamCity/Materials/M_CrowdWalk` that moves each vertex so,
between two frames, by how far its person has walked over the walk's stride, and as standing below a shuffle. The stride is
how far the walk's root moves over it, where it does; else its length at `Speed`, a Dream City Person's
`WalkAnimationSpeed`. `SM_<Name>` is the type's `Mesh`. Far off it is drawn in one colour, the instance's `Colour`, with the
normals it was made with; a game wanting more makes its own material read the walk's texture the same way. `Sit`, `Lean`
and `Lie` -- each the first frame of its animation, its root at the point's reference, as a type's `Poses` are -- are a
frame each after standing, as far as the last given, one not given standing's -- then, of a reaction, a frame standing
for the fourth, and `Cower` and `Phone`; the master draws one as the instance's third float says (but the fourth), and
`Poses` says how many there are. `Run` is a cycle of its own after them, `RunFrames` frames by how far its person has run
over its stride (its root's, else its length at `RunSpeed`): what the fourth, running, is drawn with; without, the walk.
Its parameters' names -- `Offsets`, `Width`, `Height`, `Rows`, `Frames`, `Stride`, `Poses`, `RunFrames`, `RunStride` -- are
what another tool's far materials share (DreamVEd's): not to be changed without telling it.

## At a point someone uses

A trip of the crowd's own whose goal is a point someone uses -- a seat, a rail leant on -- and `Person.Use` hold it in the
world's interaction (`Interaction.md`): reserved as they set out, renewed on their way, in use as they come, let go as they
leave or are gone; someone of the cast as the cast they are. Put off it on their way -- a player before them, its piece
knocked over -- a trip of the crowd's goes elsewhere and `Person.Use` fails. A place that is no such point -- a stop, a
park, a door -- is everyone's: two may go to one. A door's own ways through are no place to go to: a lot is gone into at its
door point. None of it asks for a city's interaction component, which keeps the points held over a game's save
(`Interaction.md`, Over a save).

Come to a way in with a door to it (`Interaction.md`, Doors), someone goes in through it. Near the players they open it for
real, from outside, and once it is open walk through it, off the walkway, to out of sight past it (`DoorWay`) and are gone in,
the door shutting behind them of itself; far off they go in as its lock lets them. Kept out by its lock -- a shop shut at
night -- a trip of the crowd's own goes somewhere else, and one of a behaviour's stays there, as its behaviour has them. A
home's door lets in those who live there -- a resident at their own, a passer-by at the home their day drew them (Life.md,
Routines) -- and keeps out the rest as any other door does (`bAskHomeDoors`, on); off, the crowd's own trips go in at any
home's door.

The points of what is put in a level by hand (`UDreamCitySpotComponent`) within 10 m of the walkways (`SpotReach`; 30 m, `StaffReach`, for one behind a shop's counter, tagged `staff`) are
places of the crowd's too, numbered after the city's (`FindPlace`), tagged their kind and their points' tags: its trips,
`Use` and `Go To` go to them as to the city's, and someone waiting at a stop sits on a bench put down under
its shelter (`sheltered`). They are looked at again as such components come, go or move; one gone, whoever was going to it
goes elsewhere. The cast keeps to the city's places. Over a save, a trip to one is not kept: taken back, they walk on.

Come to the point they hold, someone leaves the walkway where they stand for its way in nearest them, on the ground --
half its room and a step out, the way it is come to from -- settles onto it in a second and is there as its kind is:
sitting, leaning, lying, standing at a point to stand at or use. At it they are moved by none of the walkway's and are in
nobody's way, and they are stood still -- for `StuckTime` taking them away unseen -- only from when they are there. The point
no longer theirs, they get up and walk back to where they left the walkway; lost from under them -- its piece knocked over,
carried off, packed away at night -- they are on their feet at once, as the world's interaction tells it (`OnSpotLost`), where
they stepped onto it, drawn so near and far from that step, and walk back from there; run off it from a car, or knocked off it, they
are at it no more. Over a save a crowd keeps that someone was at a point, not the point: what its people held is not kept
(`Interaction.md`), so, a save taken back, those who were sat get up, walk back to the walkway and go on, and the point is
anyone's again.

Someone come to wait at a stop sits on the nearest seat under a shelter they may have within 8 m (`sheltered`), else stands
at the nearest point to stand at, else stands where they wait as ever; as one comes with room they get up, walk back and get
on.

Near the players a person at a point is put as their type's `Poses` say -- for each kind of point, a `Loop` of how they are
there, its root at the point's reference and facing +X, and where given `Enter`, sitting down, and `Leave`, getting up; the
crowd's own `Poses` for a type with none -- played over what they play standing (`IDreamCityCrowdPerson::SetCrowdPose`), their
feet at the point. With none for a kind they stand by it, where they would step onto it, holding it all the same, said once
(`DCI1007`). Someone sat far off becomes an actor sat, and back: what they hold is theirs throughout. A population's `Poses`,
its people's, are read by their names as its other properties are: a kind, a loop, sitting down and getting up.

## Not yet

- People on raised or sunken walkways meeting those below.
- Ways across the open ground a landmark keeps round it: only parks, plazas and squares taken whole have them.
