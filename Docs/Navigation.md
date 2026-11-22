# A city's navigation

A city's people find their way over it on the engine's own navigation: a Recast navigation mesh built over the city's
collision, streamed with its cells, so that a game's characters -- MoveTo, EQS, StateTree tasks -- and the city's crowd
walk the same mesh. Dream City says how the mesh is set up and what each part of the city is on it; the engine builds
and searches it.

## The map

`-run=DreamCityCompile ... -NavMesh` (or `dcc.ps1 compile -NavMesh`, `Project.md`) sets a city's map up for its navigation
once the city is baked into it (`DreamCityEditor::Navigation::Furnish`):

- **A navigation mesh partitioned with the world** (`ARecastNavMesh::bIsWorldPartitioned`): its tiles are kept in chunk
  actors the world partition streams, not in the mesh itself.
- **Made again at run time only where its areas change** (`ERuntimeGenerationType::DynamicModifiersOnly`): a game never
  voxelises the city again, it only marks a tile's cached layers anew where a modifier changed. So whatever moves -- what
  is knocked over or carried, a door's leaf -- is never part of the mesh's geometry; where it stands is told by a modifier.
- **Tiles of 8 m, voxels of 20 cm** (`DreamCityEditor::Navigation::TileSize`, `VoxelSize`): sixteen tiles to a cell of
  128 m, so no tile lies across two cells' chunks, and a chunk unloaded never takes a row of tiles its neighbour still
  holds. The agent is the engine's default (radius 34 cm, height 144 cm, a step of 35 cm, a slope of 44°).
- **Bounds over the whole city**: a navigation bounds volume over the city's bounds, 20 m round it, 30 m below its lowest
  ground and 50 m above its highest roof.
- **A chunk a cell**: the world's navigation data in chunks of the bake's cell size (`AWorldSettings::
  NavigationDataChunkGridSize`), the builder loading a square kilometre at a time, not the whole of a large city.

A mesh and bounds already in the map are set so, not placed again. None of it is set by the project's configuration, which
Dream City leaves alone: a map holds its own.

`dcc.ps1 compile -NavMesh` then builds the navigation by the engine's world partition builder
(`WorldPartitionBuilderCommandlet -Builder=WorldPartitionNavigationDataBuilder`), into chunk actors saved with the map.
