# DreamCity architecture: decisions

The design itself -- the three source languages, stable identities, the layout stages, the grammar VM,
the two ways a compiled city is consumed -- is worked out in the design notes. This page records the
decisions that code depends on, with the reason for each, so they are not reopened by accident. Change one
by adding a dated entry, not by editing the old one away.

## 2026-09-24

### The compiler's middle end drives PCGEx elements from C++

`dcc` runs its layout stages as C++ that executes stock PCGEx elements one at a time -- fusing roads,
finding cells, offsetting -- and calls PCGEx's pure-geometry entry points (the planar face enumerator)
directly. It does not generate PCG graph assets, and it does not reimplement what those elements do.

Why: running whole elements without a graph works and is deterministic to the bit under PCGEx's own
threading (see [PCGEx.md](PCGEx.md)); PCGEx's intersection internals cannot be used on their own, but the
elements that use them can. Generating graphs would add an asset layer to version, and a world tick to
wait on, for nothing the direct route lacks.

What it takes: an execution source for the element contexts -- a transient PCG component in a transient
world when there is no editor world -- and a driver that waits for paused contexts and runs the game
thread's queue while it waits, as `Fixtures/DreamCityPCGElementRunner` does.

Consequence for identity: a road's identity has to survive fusing. Fused edges are always pieces of input
segments, so each output edge's parent is found geometrically -- the input segment both its endpoints lie
on -- and DreamCity never depends on PCGEx carrying an attribute through its blending.

### Expressions: values, not a language

The expression language in `.dct` and `.dcg` is limited to

- literals: numbers with units, strings, booleans, ranges `a .. b`, distributions (`a .. b ~ skew(k)`,
  `lognormal(...)`), weighted sets `{ A: 80, B: 20 }`;
- arithmetic, comparison and boolean operators, and a conditional;
- built-in functions from a fixed, versioned table (`min`, `max`, `clamp`, `lerp`, `abs`, `floor`, `ceil`,
  `round`, `noise`, `dist`, `inside`, `east`/`west` and the like), added to only in C++;
- read-only access to the current `lot.*`, `scope.*`, `district.*` and `city.*` values.

No user-defined functions, no loops, no assignment. Every random draw comes from the random stream of the
scope it is evaluated in.

Why: every value an expression reads must be one the identity and caching rules already account for.
A general-purpose language would let a grammar reach state that no cache key covers.

### Hand edits attach to lots and to instances

A hand edit is recorded against a stable identity at one of two levels:

- **lot** -- grammar parameter overrides, a different grammar, or detaching the lot entirely (its building
  is then hand-made and generation leaves it alone);
- **instance** -- one emitted mesh instance: a transform offset, a different mesh, or hidden.

Layout (nodes, roads, blocks) is edited through its sources -- splines and `.dct` -- not by overrides. A
shared wall follows the lot that owns it.

Why: "edit one building, change a global parameter, rebuild, the edit survives" needs exactly these two
levels; anything finer would pin identities the grammar is free to rearrange.

### Compiled city data is plain arrays in one asset

`UDreamCityData` is a UObject asset holding plain USTRUCT arrays -- nodes, edges with their parent edges,
faces as boundary-edge sets, lots with face, frontage edge and ordinal, each with its stable identity and
seed -- and a content fingerprint per source. It holds no PCG data objects. Each consumer converts: the
bake writes instances and meshes; the runtime element unpacks to clusters and polygons.

Why: plain arrays serialize the same way for as long as the struct does, diff as text, and can be compared
against goldens; PCG data objects would tie compiled cities to PCG's serialization and its versions.

### No interiors in the first version

Buildings are shells. There is no interior syntax in `.dcg` and no interior operator; if interiors are
needed later they go into a module of their own, after hand edits work.

Why: interiors multiply the identity and override surface without helping the first version's promise.

## 2026-10-06

### Road networks are layered from the start

Every road edge carries a layer -- 0 for the ground, positive for elevated levels, negative for underground --
in the network data, in `UDreamCityData` and in the PCG attributes (`DC/Layer`). Planarization connects only
edges of the same layer; blocks are the faces of the ground layer alone; an elevated road's footprint reaches
the lots below it only as a value (`lot.clearance`). Spline heights are kept, not flattened on the way in. The
first version only produced layer 0; raised and sunken roads, interchanges and decks came on 2026-10-18 ([City.md](City.md),
Raised and sunken roads).

The layer is a value, not part of any identity: parent edges, sub-edges, nodes, blocks and lots keep the
recipes they have. A road changed from ground to elevated changes identities exactly as the topology changes
-- its level crossings disappear, the blocks it divided merge -- and a new viaduct that never meets the ground
changes none.

Why: viaducts, tunnels, ramps and interchanges break the assumption that every crossing is a junction. If
that assumption were baked into the data or into the identity recipes, adding them later would rename
existing junctions and blocks and orphan every hand edit attached to them. Deciding now costs a field and two
rules; PCGEx already tests crossings in three dimensions, so fusing does not stand in the way.

### Left and right are a driver's, in the engine's world

A road's left and right are as a driver on it sees them in Unreal's world: travelling along +X, +Y is on the
right. Winding stays algebraic -- counter-clockwise is a positive signed area in X/Y terms -- which the
editor's top view shows clockwise, and drawings with Y up show mirrored.

Why: Unreal's world is left-handed, so the plane's textbook left normal, (-y, x), points to a driver's right.
Profiles are authored by people who think of the kerb a car pulls up to, and a one-sided sidewalk, a bus lane
or which side traffic keeps to must come out on the side they wrote.

## 2026-10-07

### The layout's draws leave the city seed out

Lot widths, wide lots and cut angles are drawn from streams seeded by each lot's identity alone, not by the
city's seed root. A lot's building seed still comes from the seed root.

Why: identities must not depend on the seed. If the seed moved lot widths, a street could gain or lose a lot
when the seed changed, and every lot after it along the street would be renumbered.

### Dead ends carve lots, they do not re-cut them

A dead end added inside a block is subtracted from the lots it runs through; the block is not cut again. The
lots keep their identities and lose the dead end's road surface.

Why: a dead end does not change a block's identity, and cutting the block again would rename every lot in it.

### The pipeline refines the network, not the roads

The network's pipeline works on the fused network -- it removes sub-edges and moves nodes and points -- rather than
editing the roads and fusing them again.

Why: every sub-edge and node that stays must keep its identity. Taking a stretch out of a road and fusing again would
join the two sub-edges either side of a junction that lost a road into one, under a new identity, and would split a
road that lost a middle stretch into pieces needing parent edges of their own. On the network, what stays is untouched,
and a node that loses roads keeps the name it had.

### A city's asset keeps what its lots were grown with

The bake writes the compiled grammars and kits, the overrides of pieces and the meshes it did not find into
`UDreamCityData::Expansion`, and places every piece through `DreamCity::PlacePiece`, which whatever grows the lots again
calls too. The expansion is written as properties in binary, names once each, behind a fingerprint of the structs'
layout and beside a schema of it: each struct reached, its properties in the order written, by name and kind
(`DreamCityBinarySchema.h`). A build whose structs match reads it straight back; one whose structs have changed reads
it by the schema, field by field by name. Only an asset written before the schema, whose fingerprint does not match,
reads as empty and asks to be baked again.

Why: the compiler is UncookedOnly, so a game has only the asset; and "the same buildings to the bit" holds only if the
grammars, the kits and the placing are the bake's own, not copies of them. Tagged properties would spend a name and a
size on every field of every expression node; binary without the fingerprint would misread an asset after a field
was added; and binary with only the fingerprint made every change to those structs -- a field added to an expression
node -- a reason to bake every city again. The schema is a few kilobytes once per asset.

### Growing at run time paces itself

The Expand Building node grows one lot per step and yields when its time is up; the run-time component queues lots by
identity, grows them on worker threads and places a few per frame.

Why: PCG's executor checks its frame budget only between an element's Execute calls, and may run an element that
could go to a worker on the game thread. Its time slicing covers an element only as finely as the element yields.

## 2026-10-08

### Street profiles run on the grammar's interpreter, and are baked, not grown again

A road class's street profile is a `profile` block in a `.dcg`, compiled into the grammar's IR and run by the
interpreter that grows buildings, over each road straightened into a section between its junctions' crossings; what it
places is bent back onto the road by its distance along the centreline, one U for the whole road, each piece upright
and turned where its origin stands. The bake keeps what the profiles placed in the city's asset, apart from the lots'
pieces, and the preview, the cells and the run-time component draw it from there; nothing grows it again in a game.

Why: one interpreter is one set of operators, one fitter and one identity scheme -- a road's pieces hang off its
sub-edge as a building's hang off its lot, so they survive edits elsewhere. The centreline's U is the one that neither
shears nor seams at a bend; junction faces are the streets' own. And a road's piece depends on its junctions' shapes,
which the asset does not keep: growing it in a game would mean shaping the streets again, for far fewer pieces than the
buildings have.

## 2026-10-15

### Levels meet only where one comes down to the ground

Roads on different layers never fuse, cross or form a junction, however they lie to one another; blocks are the faces
of the ground alone. A road on another layer than the ground joins the ground at an end that lies on a ground road and
has come down to its height, within a metre, and nowhere else: the ground road has a node there, of the ground layer,
and the other road's end is that node.

Why: a viaduct over a road, across it or along it has nothing to do with it, and any meeting two roads at different
heights were given by their plan alone is a junction no one can drive through. But a ramp has to reach the road it
leaves, and the height is what says it does: a deck 12 m up that ends over a road ends in the air, one that has come
down to the road is on it. The join is made inside the layer fuse, not after it, so that its nodes and sub-edges are
named by the recipes every other node and sub-edge is, and a ramp added to a city changes exactly the identities its
junction does; nothing in PCGEx is changed. A junction there is not merged into its neighbours: the roads that join
were drawn to meet where they meet.

### The ground under a raised road is kept open

A raised road keeps its deck, its sidewalks and 3 m either side of it clear of the lots of every block it crosses: the
earlier entry's `lot.clearance` is now written only for what stands where it is put, a landmark. The lots are cut as
if the road were not there and the open ground is carved out of them afterwards, as a dead end's surface is; a sunken
road keeps nothing open.

Why: a deck has piers, and a building under it would stand where they do. Keeping the corridor out of the land before the
lots are cut would end each frontage run at it and move the ordinals of every lot after it along the street, which is
every hand edit on that street; carving afterwards keeps every lot's identity, and a viaduct added to a city costs only
the lots under it.

### A raised road is drawn standing on piers

The bake draws a raised road with a slab under it and piers at its class's spacing, as surfaces of a kind of their own
(`Viaduct`), not as kit pieces. A pier stands on the ground the bake draws under it and never on the lanes of a road
under the deck: the deck spans those, a pier each side; a rail with no sidewalk has no sidewalk, kerb or crossing.

Why: the deck is the roads' own surfaces and the structure under it is geometry of the same sort, found from the
layout alone -- it needs no kit, no grammar and no mesh the bake might not find -- and a city gives it a material the way
it gives one to any street surface. Kit pieces would put the choice of a pier's look in a profile, where the roads
of one class under a rail and the roads of another over a river would each want one.

## 2026-10-16

### Traffic is planned on what the asset keeps

Traffic -- vehicles and people moving along the generated streets -- was not built yet (it was the same day: below, and
[Traffic.md](Traffic.md), [Crowd.md](Crowd.md)); what it would need that a baked
city would otherwise lack is kept now. The asset keeps the road classes its roads were built with
(`UDreamCityData::RoadClasses`: lanes each way, median, corners, crossings, rank), the side traffic keeps to
(`bKeepRight`) and the seed root (`SeedRoot`), at data version 7. The identity kinds `Lane` and `Movement` are reserved
after `Seed`: a lane is to be named from its sub-edge, its direction and its ordinal counted out from the road's middle,
so that a lane added at the kerb -- parking, a bus lane -- renames none; a movement from its node and its two lanes.
What traffic adds to a road -- a speed, a mode -- goes on its class, never on the road or the street class the layout's
cache is keyed by, so that changing a speed does not lay the network out again. The codes `DCT5500`-`DCT5899` are kept
for what traffic will say.

Why: the asset is all a game has, and its sub-edges already carry the network; but a road whose lanes are its class's
says -1, and without the classes and the side traffic keeps to no lane can be placed from the asset alone. Keeping them
now spares a migration later -- baking again is the migration, and a version bump says which assets need it. The lane
graph itself waited on choices made the same day, below: a simulator of DreamCity's own rather than Mass and ZoneGraph,
speeds and signals on the road classes, people walking the sidewalks, crossings and ways on foot.

### The traffic graph is DreamCity's own, and baked

The lanes, the movements through each junction and the walkways are built with the layout and kept in the asset
(`UDreamCityData::Traffic`, data version 8), as plain arrays like the rest of it, named the way the roads are. Nothing in
them is ZoneGraph's or Mass's; a ZoneGraph for MassCrowd or anything else would be made from them, by a step of its own.

Why: whatever runs on the streets needs the graph, and the asset is what a game has. ZoneGraph keeps a level's graph in
one actor that is always loaded and links no lane to another actor's, and the editor's Build ZoneGraph remakes every
graph of a level from zone shapes, emptying one written by other means; a city grown cell by cell around the player, or
baked into cells, fits none of that. Kept as DreamCity's, the graph grows and is named with the city, and the choice of
what runs on it stays open.

### Traffic and people are simulated by DreamCity, in tiers by distance

What drives and walks the streets is DreamCity's own: `DreamCityAgents`, what both share -- the lane and walk graphs
made from the asset, the crossings, a fixed step, a pool of agents, tiers by distance to the players --
`DreamCityTraffic`, the vehicles, and `DreamCityCrowd`, the people, who cross by the traffic's lights and gaps; wheeled
vehicles of the engine's are apart in `DreamCityTrafficChaos`, so that the traffic itself links nothing of Chaos
Vehicles and a game's cars can be its own. It takes from Mass only its ideas: agents in plain arrays with handles, work
in phases, what each agent is decided by how near the players it is, spawning spread over frames. It has none of Mass's
general machinery -- archetypes, chunk queries, traits, StateTree -- since it serves two kinds of agent whose state is
fixed.

Every vehicle can be hit and driven, as in open-world games: one vehicle is, by its distance and what happens to it, a
place on a lane far off, an actor following its lane near, and a body in the physics scene where it is hit or driven or
near the player's car; it goes from one to the other and back. So can every person be knocked down: a place on a walkway
far off, an actor near, which a vehicle or a player hitting it sends staggering, down, or limp in the physics scene by
how fast it came, and which then gets up and walks back.

What is the same, and where it stops. The far tiers -- vehicles on lanes, people on walkways -- are numbers stepped at a
fixed rate from seeds: the same every run, at any frame rate, on any machine, for the same players, and over a save; they
are tested headlessly to the bit. Near the players everything decided is decided on those same steps and from them: which
vehicles and people are actors and which bodies, who is hit and who gets out of the way, how they walk back, how each body
is told to drive, when one let go of takes its lane again -- spawning and choosing from seeds, never from the frame. So the
near tiers are the same at any frame rate no lower than the step rate (each frame takes at most one step of each), for the
same players at each step; that too is tested to the bit, with nothing a body. Bodies are driven each step of the physics
scene rather than each frame. Where it stops is the physics scene: with physics stepped at a fixed rate, the same frames
and the same players give the same bodies every run on the same machine and build, and that is tested; across frame rates
the players' own motion and the hand-over between the game's frames and the physics steps differ, and across machines and
builds Chaos promises nothing -- its solver order, its threads and the processor's floating point may each differ. How an
actor reacts to a hit is its own, on the world's frames.

Why: Mass and ZoneGraph are experimental in every engine version from 5.3 to 5.8, their API changes with each, they
give the cheap parts -- storage, queries, LOD, instances -- and none of what traffic is -- following, junctions, lights,
spawning round the player -- and a run is not repeatable. City Sample's MassTraffic, which has the rest, ships with the
sample, not the engine, and is built on both. The graph is already the asset's; a simulation of its own reads it as it
is, grows with the city cell by cell, and costs what it does.

### Rail lines are a network of their own

A city's rail lines are drawn in the network's `transit` block, with classes of their own -- tracks, gauge, platforms, a
speed -- and stations placed along them by a share, a distance or a point, and they are laid out and kept apart from the
roads (`FDreamCityTransit`, `UDreamCityData::Transit`, data version 10). A line has no junction with a road -- a road on the
ground crosses one at a level crossing (`Transit.md`) -- cuts no block and has no lanes in the traffic graph. What it shares with a raised road is the ground under it, kept open from
the lots by the same carving, and the bake's deck and piers. A station is named by its name, not by where it stands, and
a station dragged in the editor is an override of its share of the line, not an edit of the text. Its trains run by a
timetable, a function of time alone, not by the traffic's step.

Why: a rail line drawn as a raised road of a narrow class -- what Xindu's ring did -- took a road's identities and
sub-edges, and so the junctions, the lanes and the traffic of one; and its stations, landmarks beside it, did not move
when it did. Apart, nothing of the roads changes when a line is added, and a line can be drawn again without moving a
lot it does not cover. Overriding a share rather than writing the text back keeps the text the one source of the line,
as hand edits of lots and pieces do; a share, not a distance, keeps the station where it was along a line redrawn
longer or shorter. Trains on a timetable cost nothing far off and are the same every run; nothing on the streets stops
them, so nothing needs to step them.

### Agents decide through policies, on one city clock

Where a vehicle or a person has a choice the numbers do not make -- which way at a junction, which way on, when to cross,
how to take a hit, whether to run -- the traffic and the crowd ask a policy and do as it says; their own policy is what
they always did, and draws from their own random stream, so the same seed still makes the same city. A world's traffic,
crowd and trains move by one clock, the world's Dream City Agents subsystem's, which can run faster or slower, stand, hold
the hour and start a new round; and what happens to them is told as events tagged under `DreamCity.Event`.

Why: the behaviour of what moves in the city is to be authored -- in StateTree, by a language of its own -- not written
into the simulations; a policy at each decision is where a behaviour plugs in, and leaves the numbers, the part that has to
be fast and the same every run, as they are. A story's time -- a city held at 9:17, rounds that start it again -- has to hold
for the lights, the trains and the people together, so there is one clock for them. Events as gameplay tags are what
StateTree's own events are, so a behaviour can hear the city as it is.

## 2026-10-17

### Behaviours set rules; the simulations read them

A vehicle's, a person's or a train's behaviour is a StateTree it runs of its own, in its simulation's fixed steps -- near
the players every step, far off a few times a second -- from its own seed. Where an agent decides, its simulation does not
run the tree: the states active set rules -- turn this way, never cross, drive slower -- and the simulation reads the rule
that holds. A rule can ask instead, and then the tree is sent the question as an event and run at once to answer it, the
answering state giving way, in the same run, to the state it took the agent from. What a behaviour has an agent do over
time -- drive slower, stand, turn back -- reaches the simulation the same way, as orders it reads each step.

Why: thousands of agents far off decide at every junction; running a tree for each decision would cost what the
simulations are tiered to save, and a decision made between steps would not be the same every run. Rules are read where
they are needed, cost nothing, and change only as the behaviour does, in its steps. Asking is there for what a rule cannot
say; answered in one run, it leaves the agent where it was. The simulations do not know StateTree: they ask a policy and
read orders, as a game could set them.

## 2026-10-18

### A train off its timetable is on it, late

A train told something -- held, slowed, stopped where it is, standing longer at a station or passing it by -- still goes by
its timetable. What it keeps is how late it is and how fast it goes through its timetable (1 on time, 0 standing), stepped
a fixed 1/30 s at a time from what it is told (`FDreamCityTrainRuns`); where it is is where the timetable has it at the
clock's time less its delay. A train later than the one ahead of it on its round keeps its distance from it, by their
places along the round; a train told nothing is on its timetable to the instant.

Why: the timetable is what makes trains cost nothing far off and the same every run. A delay keeps both -- a number or two
a train, stepped in fixed steps -- and leaves the places, the stations, the speeding up and slowing down to the timetable
as they were. Only a later train ahead can be nearer than the timetable keeps them, so trains on time need nothing more
than they had.

### Places, trips and the people the city keeps

What a lot is for is a word a district, a zone, a landmark or a plot says, drawn for each lot as its grammar is; where people go
in it is what a grammar marks with `point(...)`, a door made on its front where it marks none. At run time the places are
found by their use, their tags or their story, each joined to the walkways and the lanes it is reached by; people and
vehicles go to them by the graphs' A*, and a station's way up hands people to the trains. The cast are kept as data a crowd
is given, and what a save keeps is gathered by the city's agents from each component by its path in the world.

Why: a grammar knows where its doors are and a district what its lots are for; one word and one terminal say it where it is
already said, rather than a table kept beside the city. Trips, density and residents all read the same places, so a city
that says nothing of uses is the city it was: nobody goes anywhere, as before. A save game is the game's: the city gives it
what to keep -- what moves written as the simulations hold it, slot by slot, for them to go on as they would have; only the
behaviours, whose StateTrees keep nothing over a save, start again.

### A level joins any level nearer the ground

The 2026-10-15 rule, that levels meet only where one comes down to the ground, is now its first case: a road joins a road
of a level nearer the ground on its side -- the ground, a lower raised level, a shallower sunken one -- at an end that lies
on it and has come to its height, within a metre. The layers are fused in order of how far they are from the ground, so the
node a road joins at is made, and named, before the road that joins it is.

Why: an interchange's ramps leave one raised road for another or for the ground, and those that would cross one another
in plan have to be kept apart; levels do that already, one fuse to a layer, so a ramp is drawn on a level above both roads
it joins. Joining only nearer the ground keeps the order the layers are fused in a line -- no layer waits for one that waits
for it -- and keeps what the earlier entry kept: a road meets another only where it reaches it.

## The PCGEx fork

The fork's `main` only mirrors upstream; DreamCity's patches live on its `dreamcity` branch, one commit
each, and DreamCity pins a commit of that branch. How patches, rebases and upstream pull requests work is
in [CONTRIBUTING.md](../CONTRIBUTING.md).
