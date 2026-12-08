// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ARecastNavMesh;
class UDreamCityData;

/** A way the navigation leads from a region open into one shut, nothing stopping it (Navigation.md, Leaks). */
struct FDreamCityNavLeak
{
	/** Where it sets out, on ground of a region open, and the first ground of one shut it comes to. */
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	FName FromRegion;
	FName ToRegion;

	/** The way the mesh finds between them, by no blockade and no locked door. */
	TArray<FVector> Way;

	/** Where it comes onto the ground shut: the middle of the edge of the mesh it crosses there. */
	FVector Gap = FVector::ZeroVector;
};

namespace DreamCity::Navigation
{
	/**
	 * Where Mesh lets a way out of City's regions open -- IsOpen says which -- into one shut (Navigation.md, Leaks): from all the
	 * ground open, out over the mesh by no blockade and no locked door, to where each way first comes onto ground shut -- a
	 * lot's by its region, a road's between its street lines by RoadRegions -- none running out past the city's edge, and none
	 * of its way in from the ground of no region, or from an end a blockade standing -- its region before open, beyond shut --
	 * stops it up at, up to past the nearest such (City's Blockades) -- else a block's; near a road open, where a blockade
	 * across a road turning off it may yet stand ahead, no one's. One leak to each gap: two into one region nearer than 20 m are
	 * one. At most Most, nearest the ground open first. None in a city of no regions. Over the mesh as it is, whole; game thread.
	 */
	DREAMCITYINTERACTION_API TArray<FDreamCityNavLeak> FindLeaks(const ARecastNavMesh& Mesh, const UDreamCityData& City, TFunctionRef<bool(FName Region)> IsOpen, int32 Most = 16);
}
