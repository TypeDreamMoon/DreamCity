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
			FDreamCityMeshCorner Corners[3];
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Corners[Corner].Position = Piece.Straight.TransformPosition(Source.Positions[Corner]);
				Corners[Corner].Carried[0] = static_cast<float>(Source.UVs[Corner].X);
				Corners[Corner].Carried[1] = static_cast<float>(Source.UVs[Corner].Y);
			}
			// Outward: as its corners' normals say, else as the engine winds a mesh's triangles, (c - a) x (b - a).
			FVector Facing = DreamCityBakeSource::FacingOf(Source, Piece.Straight);
			if (Facing.IsNearlyZero())
			{
				Facing = FVector::CrossProduct(Corners[2].Position - Corners[0].Position, Corners[1].Position - Corners[0].Position) * (bMirrored ? -1.0 : 1.0);
			}
			const FVector Winds = FVector::CrossProduct(Corners[1].Position - Corners[0].Position, Corners[2].Position - Corners[0].Position);
			if (Winds.SizeSquared() <= UE_SMALL_NUMBER)
			{
				return;
			}
			if (FVector::DotProduct(Winds, Facing) < 0)
			{
				Swap(Corners[1], Corners[2]);
			}
			TArray<FDreamCityMeshCorner> Turned;
			Piece.Curve.BendTriangles(Corners, 2, Turned);
			TPair<TArray<FVector>, TArray<FVector2D>>& Into = Bent.FindOrAdd(*Source.Material);
			for (const FDreamCityMeshCorner& Corner : Turned)
			{
				Into.Key.Add(Corner.Position);
				Into.Value.Add(FVector2D(Corner.Carried[0], Corner.Carried[1]));
			}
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
