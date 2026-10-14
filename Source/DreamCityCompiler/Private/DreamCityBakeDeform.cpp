// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBakeSource.h"
#include "DreamCityBuildings.h"
#include "DreamCityProject.h"

namespace DreamCity::Project
{
	bool DeformPiece(const FDreamCityPlacedPiece& Piece, FDreamCityBuildingTarget& Target)
	{
		if (Piece.Curve.IsEmpty() || Piece.Mesh.IsEmpty())
		{
			return false;
		}
		const bool bMirrored = DreamCityBakeSource::IsMirrored(Piece.Straight);
		Target.bReadsAssets = true;
		TMap<FString, TPair<TArray<FVector>, TArray<FVector2D>>> Bent;
		const bool bRead = DreamCityBakeSource::Read(Piece, [&](const DreamCityBakeSource::FTriangle& Source)
		{
			// The triangle in the space the curve measures; the curve keeps the way a triangle winds, so which way it
			// faces there is which way it faces bent.
			FVector Corners[3];
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Corners[Corner] = Piece.Straight.TransformPosition(Source.Positions[Corner]);
			}
			// Outward: as its corners' normals say, else as the engine winds a mesh's triangles, (c - a) x (b - a).
			FVector Facing = DreamCityBakeSource::FacingOf(Source, Piece.Straight);
			if (Facing.IsNearlyZero())
			{
				Facing = FVector::CrossProduct(Corners[2] - Corners[0], Corners[1] - Corners[0]) * (bMirrored ? -1.0 : 1.0);
			}
			const FVector Winds = FVector::CrossProduct(Corners[1] - Corners[0], Corners[2] - Corners[0]);
			if (Winds.SizeSquared() <= UE_SMALL_NUMBER)
			{
				return;
			}
			FVector2D UVs[3] = { Source.UVs[0], Source.UVs[1], Source.UVs[2] };
			if (FVector::DotProduct(Winds, Facing) < 0)
			{
				Swap(Corners[1], Corners[2]);
				Swap(UVs[1], UVs[2]);
			}
			TPair<TArray<FVector>, TArray<FVector2D>>& Into = Bent.FindOrAdd(*Source.Material);
			Piece.Curve.BendTriangles(Corners, UVs, Into.Key, Into.Value);
		});
		if (!bRead)
		{
			return false;
		}
		for (const TPair<FString, TPair<TArray<FVector>, TArray<FVector2D>>>& Each : Bent)
		{
			Target.AddTriangles(Each.Key, Each.Value.Key, Each.Value.Value);
		}
		return true;
	}
}
