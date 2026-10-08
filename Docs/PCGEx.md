# DreamCity and PCGEx

DreamCity builds its geometry on [PCGEx](https://github.com/PCGEx/PCGExtendedToolkit) rather than on a
half-edge graph of its own. This page is what DreamCity knows about PCGEx and relies on, and how it keeps
that knowledge true: every claim below is backed by a test in `Source/DreamCityTests`, and the fork the
host builds against is pinned by `Tools/TestHost/pcgex.json`.

## Which PCGEx

A fork, [TypeDreamMoon/PCGExtendedToolkit](https://github.com/TypeDreamMoon/PCGExtendedToolkit), branch
`dreamcity`: upstream `main` plus a few patches (the fork's `DREAMCITY.md` lists them). DreamCity pins one
commit of that branch. The rules for the fork are in [CONTRIBUTING.md](../CONTRIBUTING.md).

## Calling PCGEx without a graph

The compiler has to run PCGEx from C++ -- in a commandlet, in tests, in the editor -- without authoring or
generating PCG graph assets. Two ways work, and one does not.

**Whole elements, one at a time.** A PCGEx element runs to completion when given its settings object and
inputs, exactly as PCG's own element tests run elements: ask the element for a context, then call
`Execute` until it returns true. `FDreamCityPCGRunner` (DreamCityElements) does this; the layout runs Path : To
Clusters through it, and the tests' baseline chain runs Path : To Clusters, Find All Cells and Clipper2 : Offset
through it (`Fixtures/DreamCityPCGElementRunner` wraps it). What it takes:

- The settings object goes into the input collection: a context without a node looks for its settings
  there.
- The context needs an execution source that answers `GetWorld()`: PCGEx asks for it without checking. A
  transient PCG component in a world will do; it need not be registered. The runner spawns one in the editor's
  world when there is one, and in a transient world of its own otherwise (a commandlet, a game, or when asked).
- A paused context must not be executed. PCGEx pauses its context while its own async tasks run and those
  tasks move their results into the output; PCG's executor waits for them to unpause it, and so must any
  other driver. Executing a paused context validates an output array a worker is still filling -- it
  crashed the stress test before the runner learned this.
- Some PCGEx work is sent back to the game thread, so a driver that waits on the game thread has to run
  the game thread's task queue while it waits.
- A context is released with `FPCGContext::Release`, never deleted: PCGEx contexts own a handle.

**Pure geometry, directly.** Where PCGEx offers a cluster-free entry point it can be called like any
library. `PCGExClusters::FPlanarFaceEnumerator::Build(NumNodes, Edges, Positions)` takes node positions and
node-index edge pairs and enumerates faces with no cluster, point data or context.

**Not the internals of fusing.** Edge-edge intersection, point-edge snapping and the union graph
(`FIntersectionAllocations`, `FUnionProcessor`) are built on `PCGExData::FPointIO`, which carries a context
handle. They are reached through the element that uses them, not called on their own.

**Not its Clipper2 either.** PCGExElementsClipper2 bundles Clipper2, but exports none of it (`ClipperBase`,
`ClipperOffset` carry no API macro), so another module cannot link against it. Polygon booleans and offsets in
DreamCity's own code go through the engine's GeometryAlgorithms (GeometryProcessing plugin), Clipper2 underneath;
note that it treats an open path's offset as the full width, half on each side.

So the compiler's middle end is C++ that drives stock PCGEx elements in order and calls pure-geometry
entry points directly; see [Architecture.md](Architecture.md).

## What DreamCity relies on

Pinned by `DreamCity.PCGEx.PlanarFaces.*`:

- One face per block plus the unbounded outside, wound the other way round: a block has a negative signed
  area in X/Y terms (clockwise with X right and Y up, counter-clockwise in the editor's top view), the
  outside a positive one. Find All Cells returns cells wound the opposite way to raw faces.
- Face indices follow the edge input order and mean nothing across runs; the boundary of a face does not
  change when the graph is renumbered. A block's identity is its boundary edges, never its index.
- A dead end is walked out and back inside its block's loop: the loop visits the junction twice.
- A component not connected to the rest gets an outside face of its own; the block around it has no hole.
- The same input enumerates to the same loops, node for node.

Pinned by `DreamCity.PCGEx.ClusterCache.*`: PCGEx binds the cluster it built to the edge data and reuses it
while the vertex and edge counts match (`FCluster::IsValidWith`). Moving every vertex keeps the counts, and
cells still follow the moved vertices, with the default cache and with a prebuilt face enumerator: a reused
cluster reads positions from the new vertex data. What the count check cannot see is edges rewired to other
vertices with the count unchanged; DreamCity never edits cluster topology outside PCGEx elements, and code
that does must write new edge data rather than initialise it from the old.

## A network as a cluster

`DreamCity::NetworkToCluster` (DreamCityElements, `DreamCityNetworkData.h`) hands a road network to PCGEx as one of its
own clusters, and `ClusterToNetwork` reads it back, field for field and in the same order (pinned by
`DreamCity.Roads.Cluster.*`). What makes point data a cluster, as PCGEx 0.78 reads it:

- the vertices carry `PCGEx/VData`, H64(point index, edge count), and the edges `PCGEx/EData`, H64(start, end) in
  terms of those point indices;
- the vertices are tagged `PCGEx/Vtx`, the edges `PCGEx/Edges`, both `PCGEx/Cluster:<id>` with one id, which pairs
  them; one vertex set serves any number of edge sets, one per connected part as Path : To Clusters makes them;
- the data are PCGEx's own classes (`UPCGExClusterNodesData`, `UPCGExClusterEdgesData`), so a graph's pins take them.

The vertices are the nodes, then the bends of each sub-edge; the edges are the straight pieces of the sub-edges. A
node's fields ride on its vertex, a sub-edge's on every one of its pieces -- its ends' own heights and its places among
its nodes' links included -- and each road goes along as a path with its parent edge's fields on the data domain, as a
lot's go on its polygon (`DC/*`, identities as int64 bits). Find All Cells finds the blocks of such a cluster as it
finds those Path : To Clusters makes.

Vertices also carry `DC/OriginalPosition`. When PCG moves them, reading back moves every sub-edge endpoint by its
node's displacement, retaining that road's height above or below the node; bends use their new vertex positions.
The node links are then re-ordered from the new geometry. An untouched cluster still returns every field exactly.
Older clusters without this attribute keep their authored endpoint Z while taking endpoint X/Y from the nodes;
re-export them with `NetworkToCluster` before editing heights to retain relative elevations.
The `Vtx` pin edits the fused network geometry; the separate `Roads` pin keeps the authored paths used for parent
parameters, frontage and lot base heights. Transform `Roads` as well when translating or rotating the whole source
layout. Reading back never reconstructs those authored paths from the edited sub-edges.

## Determinism

`DreamCity.Baseline.*.TenRunsAgreeToTheBit*` run the baseline chain ten times and compare every vertex of
every block and lot bit for bit, in output order: a 4 x 4 grid, and a wavy 40 x 40 network with six long
diagonals (86 roads, 1913 blocks) -- past PCGEx's batch sizes (1024 points, 512 cluster nodes), so its
parallel paths run. Both agree to the bit. PCGEx schedules its own parallel work with `UE::Tasks` and
`ParallelFor`; it does not take PCG's task budget into account.

## Modules DreamCity needs

PCGEx has 40 modules, 378 thousand lines, 44 MB of editor DLLs. DreamCity's direct dependencies (Core,
Foundations, Blending, Graphs, ElementsClusters, ElementsPathfinding, ElementsClipper2, and ElementsTopology
for road meshes) pull in 16 modules: 242 thousand lines, 24 MB. The rest is not pruned. Recompiling one
module from scratch takes 10 to 18 seconds (Navmesh pathfinding 17.7, FloodFill 14.7, Sampling 18.1,
Paths 18.4, Tensors 9.5, Clusters 18.0; Core 28.3), and the whole plugin builds in about 80 seconds on 24
cores because those overlap. Pruning would save perhaps a quarter of that and 20 MB, at the price of a
patch on every module list upstream touches. Tensors stays in any case: tensor-field street layouts use it.

`PCGExElementsTopology` depends on the engine plugin `PCGGeometryScriptInterop`. On an engine where no
project enabled that plugin since the engine last changed, the first host build has to rebuild it; see
`Tools/TestHost/README.md`.

## Rebase log

| Date | From | To | Result |
| --- | --- | --- | --- |
| 2026-09-24 | `4721cec6a` (0.78) | `0251213ec` (0.78.1, 54 commits, 518 files) | No conflict; full rebuild 81 s; all DreamCity tests green, no golden changed. |
