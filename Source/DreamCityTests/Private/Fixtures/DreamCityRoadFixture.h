// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"

namespace DreamCityTests
{
	/** A GUID derived from a name, so a test's roads keep their sources from run to run. */
	FGuid NameGuid(FStringView Name);

	/** A road from points in metres (X, Y; heights 0), widths in metres. */
	FDreamCityRoad MakeRoad(FStringView Name, TConstArrayView<FVector2D> PointsInMetres, double WidthMetres = 10.0, double SidewalkMetres = 2.0, bool bClosed = false,
		int32 Layer = 0, FName Class = NAME_None);

	/** The same road with its points in metres and heights kept. */
	FDreamCityRoad MakeRoad3D(FStringView Name, TConstArrayView<FVector> PointsInMetres, double WidthMetres, double SidewalkMetres, int32 Layer);

	FDreamCityRoad MakeBoundary(FStringView Name, TConstArrayView<FVector2D> PointsInMetres);

	/** The parent edge of the road made under this name: H(Edge, H(Source, NameGuid(name))). */
	FDreamCityId ParentOf(FStringView RoadName);

	/**
	 * The test town's roads: three east-west streets (H0, H1, H2 at y = 0, 100, 200 m, 12 m wide) and four
	 * north-south ones (V0..V3 at x = 0, 100, 200, 300 m, 10 m wide), each running 20 m past the last street it
	 * crosses: six 100 m blocks in three columns and two rows, every street with a 2 m sidewalk. V1 has a bend
	 * point where it crosses H1, so it can be dragged.
	 */
	TArray<FDreamCityRoad> TownRoads();

	/** The block of the town at a column and row, named by the four streets around it. */
	FDreamCityId TownBlock(int32 Column, int32 Row);
}
