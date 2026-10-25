// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBakeSource.h"
#include "DreamCityBuildings.h"
#include "DreamCityProject.h"

namespace DreamCity::Project
{
	bool DeformPiece(const FDreamCityPlacedPiece& Piece, FDreamCityBuildingTarget& Target)
	{
		if (!Piece.Bend || Piece.Bend->Curve.IsEmpty() || Piece.Mesh.IsEmpty())
		{
			return false;
		}
		Target.bReadsAssets = true;
		struct FBent
		{
			FDreamCitySurfaceLayout Layout;
			TArray<FDreamCityMeshCorner> Corners;
		};
		TMap<FString, FBent> Bent;
		// The triangles in the space the curve measures, each corner with its attributes; the curve keeps the way a
		// triangle winds, so which way it faces there is which way it faces bent.
		const bool bRead = DreamCityBakeSource::Read(Piece, Piece.Bend->Straight, [&](const FDreamCitySurfaceLayout& Layout, const DreamCityBakeSource::FPlacedTriangle& Source)
		{
			FDreamCityMeshCorner Corners[3] = { Source.Corners[0], Source.Corners[1], Source.Corners[2] };
			const FVector Winds = FVector::CrossProduct(Corners[1].Position - Corners[0].Position, Corners[2].Position - Corners[0].Position);
			if (Winds.SizeSquared() <= UE_SMALL_NUMBER)
			{
				return;
			}
			if (FVector::DotProduct(Winds, Source.Facing) < 0)
			{
				Swap(Corners[1], Corners[2]);
			}
			FBent& Into = Bent.FindOrAdd(*Source.Material);
			Into.Layout = Layout;
			Piece.Bend->Curve.BendTriangles(Corners, Layout.Carried(), Into.Corners);
		});
		if (!bRead)
		{
			return false;
		}
		for (TPair<FString, FBent>& Each : Bent)
		{
			DreamCityBakeSource::Tint(Piece, Each.Value.Layout, Each.Value.Corners);
			Target.AddMeshTriangles(Each.Key, Each.Value.Layout, Each.Value.Corners);
		}
		return true;
	}
}
