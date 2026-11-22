// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCityData;
class UWorld;

// A city's map made ready for its navigation (Navigation.md): what the commandlet's -NavMesh sets.
namespace DreamCityEditor::Navigation
{
	/** A navigation mesh's tiles, cm: sixteen to a cell of 128 m, so that no tile lies across two cells' chunks. */
	inline constexpr float TileSize = 800.0f;

	/** Its voxels, cm: forty to a tile across, and how high each is. */
	inline constexpr float VoxelSize = 20.0f;
	inline constexpr float VoxelHeight = 10.0f;

	/** How many nodes a search for a way may open before it gives up and gives a partial way: as many as Detour can tell
	 *  apart, its nodes' indices being 16 bits and the last of them its null (DetourNode.h) -- no more without changing the
	 *  engine. A way from somewhere closed in -- inside a cloverleaf -- to across an arterial goes far round, and its search
	 *  opens nearly every polygon loaded: on HillPort some 24000, one such way in seven partial at 16384, none at this. It
	 *  costs about 4.4 MB of nodes a search pool, and a search for where it cannot reach opens every polygon it can reach
	 *  before it gives up (Navigation.md, The map). */
	inline constexpr float SearchNodes = 65535.0f;

	/** How far its bounds reach past the city's own: round it, below its lowest ground and above its highest roof, cm. */
	inline constexpr double Margin = 2000.0;
	inline constexpr double Below = 3000.0;
	inline constexpr double Above = 5000.0;

	/** How much of the map the engine's builder loads at once, cm: a square kilometre, not the whole of a large city. */
	inline constexpr uint32 BuilderLoadingSize = 102400;

	/**
	 * World's navigation as a city's game uses it: a Recast navigation mesh partitioned with the world, made again at run
	 * time only where its areas change (DynamicModifiersOnly), its tiles TileSize; bounds over Data's whole city, with
	 * Margin, Below and Above; and the world's navigation data in chunks of CellSize, a chunk a cell. A mesh and bounds
	 * already there are set so, not placed again; neither is spatially loaded. Its agent is the engine's default. False when
	 * Data has no bounds, so nothing is set.
	 */
	bool Furnish(UWorld& World, const UDreamCityData& Data, double CellSize);
}
