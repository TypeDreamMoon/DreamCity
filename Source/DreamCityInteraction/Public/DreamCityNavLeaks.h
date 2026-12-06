// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ARecastNavMesh;
class UDreamCityData;

/** A way the navigation leads from a region open into one shut, nothing stopping it (Navigation.md, Leaks). */
struct FDreamCityNavLeak
{
	/** Where it starts, on the ground of a lot of a region open, and where it comes to, of a lot of one shut. */
	FVector From = FVector::ZeroVector;
	FVector To = FVector::ZeroVector;
	FName FromRegion;
	FName ToRegion;

	/** The way the mesh finds between them, by no blockade and no locked door: where it crosses out of the open region is the gap. */
	TArray<FVector> Way;

	/** The first point of Way on a lot of a region shut: where it comes through the gap. */
	FVector Gap = FVector::ZeroVector;
};

namespace DreamCity::Navigation
{
	/**
	 * Where Mesh lets a way out of City's regions open -- IsOpen says which -- into one shut (Navigation.md, Leaks): what of the mesh
	 * joins what, a blockade's and a locked door's polygons joined to none, and of each piece joining a lot of a region open and
	 * one of a region shut, a way found between them. Only lots' ground is judged: roads and pavements join, belonging to no lot.
	 * At most Most leaks, one a piece, the first found. Over the mesh as it is, whole; game thread.
	 */
	DREAMCITYINTERACTION_API TArray<FDreamCityNavLeak> FindLeaks(const ARecastNavMesh& Mesh, const UDreamCityData& City, TFunctionRef<bool(FName Region)> IsOpen, int32 Most = 16);
}
