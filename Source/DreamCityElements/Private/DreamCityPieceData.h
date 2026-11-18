// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityKit.h"

class UPCGBasePointData;

// How kit pieces travel as PCG points, for every node that gives them -- Expand Building's lots' and City Street Pieces' --
// so a spawner reads both the same way: a point per piece at the piece's transform, with DC/Mesh, DC/InstanceId,
// DC/LotId, DC/Material0 and on, DC/Tint, DC/Grime, DC/Rise, DC/Light and DC/Shown (DreamCityExpandBuilding.h).

/** One piece, as the point it becomes reads it; the references stay with the caller. */
struct FDreamCityPieceView
{
	/** As the city names it; empty for a box. */
	const FString* Mesh = nullptr;
	const FTransform* Transform = nullptr;
	FDreamCityId Instance;

	/** The lot the piece was grown on; a road's sub-edge for what a street profile placed. */
	FDreamCityId Lot;

	/** Per material slot of the mesh; empty entries keep the mesh's own. */
	TConstArrayView<FString> Materials;
	bool bTinted = false;
	FLinearColor Tint = FLinearColor::White;

	/** How grimy it is, and how high its origin stands over its ground, cm. */
	float Grime = 0.0f;
	float Rise = 0.0f;

	/** A window's light; zero for a piece that is no window. */
	FVector3f Light = FVector3f::ZeroVector;
	/** When it is drawn. */
	EDreamCityShown Shown = EDreamCityShown::Always;
};

namespace DreamCity
{
	/** Sets Points to Count points, the piece ViewOf gives for each index in order. */
	void WritePieces(UPCGBasePointData& Points, int32 Count, TFunctionRef<FDreamCityPieceView(int32)> ViewOf);
}
