// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UDreamCityData;

namespace DreamCity::Project
{
	/** How many triangles a far cell aims at, unless told. */
	constexpr int32 FarCellTriangles = 4000;

	/**
	 * Makes the city's far cells (UDreamCityData::FarCells): for each square cell of CellSize cm with lots -- a lot in the
	 * cell its corners' centre lies in, as a city grown at run time counts it, the lots let go of left out -- its buildings
	 * grown again from the asset as the bake grew them, their polygons, their pieces' meshes as the engine builds them to
	 * draw them (the engine's unit cube for a piece without one, the triangles the bake made of a piece it bent or cut, none
	 * for a mesh not there), as one mesh, simplified towards Triangles -- each piece's own surface welded, a piece's mesh never
	 * joined to another's. Reads meshes' sources, so it runs where they are: in the editor and its commandlets. Replaces the
	 * far cells there were. Returns how many it made.
	 */
	DREAMCITYCOMPILER_API int32 MakeFarCells(UDreamCityData& Data, double CellSize, int32 Triangles = FarCellTriangles);
}
