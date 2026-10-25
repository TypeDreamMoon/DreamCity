// Copyright DreamMoon. All Rights Reserved.

#include "CompGeom/PolygonTriangulation.h"
#include "DreamCityBakeSource.h"
#include "DreamCityBuildings.h"
#include "DreamCityProject.h"

namespace DreamCityBakeCutPrivate
{
	/** A point this near a wall (cm) counts as on its kept side. */
	constexpr double OnWall = 1e-6;

	/** Keeps what of a convex polygon lies on the side of a plane its normal faces, what its corners carry mixed along
	 *  each edge the plane cuts (Sutherland and Hodgman). */
	TArray<FDreamCityMeshCorner> KeepInFront(const TArray<FDreamCityMeshCorner>& In, const FVector& Point, const FVector& Normal, const int32 Carried)
	{
		TArray<FDreamCityMeshCorner> Out;
		for (int32 Index = 0; Index < In.Num(); ++Index)
		{
			const FDreamCityMeshCorner& A = In[Index];
			const FDreamCityMeshCorner& B = In[(Index + 1) % In.Num()];
			const double DA = FVector::DotProduct(A.Position - Point, Normal);
			const double DB = FVector::DotProduct(B.Position - Point, Normal);
			if (DA >= -OnWall)
			{
				Out.Add(A);
			}
			if ((DA >= -OnWall) != (DB >= -OnWall))
			{
				Out.Add(FDreamCityMeshCorner::Mixed(A, B, DA / (DA - DB), Carried));
			}
		}
		return Out;
	}

	/** The normal the points wind counter-clockwise about (Newell's), unit, or zero. */
	FVector WindingNormal(const TArray<FVector>& Points)
	{
		FVector Normal = FVector::ZeroVector;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector& A = Points[Index];
			const FVector& B = Points[(Index + 1) % Points.Num()];
			Normal += FVector((A.Y - B.Y) * (A.Z + B.Z), (A.Z - B.Z) * (A.X + B.X), (A.X - B.X) * (A.Y + B.Y));
		}
		return Normal.GetSafeNormal();
	}

	/** A clip as convex pieces, each wound counter-clockwise about Normal: itself when it is convex, else its
	 *  triangles. */
	TArray<TArray<FVector>> ConvexPieces(const TArray<FVector>& Clip, const FVector& Normal)
	{
		bool bConvex = true;
		for (int32 Index = 0; Index < Clip.Num() && bConvex; ++Index)
		{
			const FVector& A = Clip[Index];
			const FVector& B = Clip[(Index + 1) % Clip.Num()];
			const FVector& C = Clip[(Index + 2) % Clip.Num()];
			bConvex = FVector::DotProduct(FVector::CrossProduct(B - A, C - B), Normal) >= -OnWall;
		}
		if (bConvex)
		{
			return { Clip };
		}
		FVector AxisU;
		FVector AxisV;
		Normal.FindBestAxisVectors(AxisU, AxisV);
		TArray<FVector2d> Flat;
		for (const FVector& Point : Clip)
		{
			Flat.Emplace(FVector::DotProduct(Point, AxisU), FVector::DotProduct(Point, AxisV));
		}
		TArray<UE::Geometry::FIndex3i> Triangles;
		PolygonTriangulation::TriangulateSimplePolygon<double>(Flat, Triangles, false);
		TArray<TArray<FVector>> Pieces;
		for (const UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			TArray<FVector> Piece = { Clip[Triangle.A], Clip[Triangle.B], Clip[Triangle.C] };
			if (FVector::DotProduct(WindingNormal(Piece), Normal) < 0)
			{
				Swap(Piece[1], Piece[2]);
			}
			Pieces.Add(MoveTemp(Piece));
		}
		return Pieces;
	}
}

namespace DreamCity::Project
{
	using namespace DreamCityBakeCutPrivate;

	bool CutPiece(const FDreamCityPlacedPiece& Piece, FDreamCityBuildingTarget& Target)
	{
		if (Piece.Clip.Num() < 3 || Piece.Mesh.IsEmpty())
		{
			return false;
		}
		const FVector Normal = WindingNormal(Piece.Clip);
		if (Normal.IsZero())
		{
			return false;
		}

		// The walls the clip's edges raise along its normal, facing in, piece by convex piece.
		struct FWall
		{
			FVector Point;
			FVector Inward;
		};
		TArray<TArray<FWall>> Prisms;
		for (const TArray<FVector>& Convex : ConvexPieces(Piece.Clip, Normal))
		{
			TArray<FWall>& Walls = Prisms.AddDefaulted_GetRef();
			for (int32 Index = 0; Index < Convex.Num(); ++Index)
			{
				const FVector Along = Convex[(Index + 1) % Convex.Num()] - Convex[Index];
				if (!Along.IsNearlyZero())
				{
					Walls.Add({ Convex[Index], FVector::CrossProduct(Normal, Along).GetSafeNormal() });
				}
			}
		}

		Target.bReadsAssets = true;
		struct FCut
		{
			FDreamCitySurfaceLayout Layout;
			TArray<FDreamCityMeshCorner> Corners;
		};
		TMap<FString, FCut> Cut;
		const bool bRead = DreamCityBakeSource::Read(Piece, Piece.Transform, [&](const FDreamCitySurfaceLayout& Layout, const DreamCityBakeSource::FPlacedTriangle& Source)
		{
			FCut& Into = Cut.FindOrAdd(*Source.Material);
			Into.Layout = Layout;
			const int32 Carried = Layout.Carried();
			for (const TArray<FWall>& Walls : Prisms)
			{
				TArray<FDreamCityMeshCorner> Kept = { Source.Corners[0], Source.Corners[1], Source.Corners[2] };
				for (const FWall& Wall : Walls)
				{
					Kept = KeepInFront(Kept, Wall.Point, Wall.Inward, Carried);
					if (Kept.Num() < 3)
					{
						break;
					}
				}
				for (int32 Index = 1; Index + 1 < Kept.Num(); ++Index)
				{
					const FDreamCityMeshCorner* A = &Kept[0];
					const FDreamCityMeshCorner* B = &Kept[Index];
					const FDreamCityMeshCorner* C = &Kept[Index + 1];
					const FVector Winds = FVector::CrossProduct(B->Position - A->Position, C->Position - A->Position);
					if (Winds.SizeSquared() <= UE_SMALL_NUMBER)
					{
						continue;
					}
					if (FVector::DotProduct(Winds, Source.Facing) < 0)
					{
						Swap(B, C);
					}
					Into.Corners.Append({ *A, *B, *C });
				}
			}
		});
		if (!bRead)
		{
			return false;
		}
		for (TPair<FString, FCut>& Each : Cut)
		{
			DreamCityBakeSource::Tint(Piece, Each.Value.Layout, Each.Value.Corners);
			Target.AddMeshTriangles(Each.Key, Each.Value.Layout, Each.Value.Corners);
		}
		return true;
	}
}
