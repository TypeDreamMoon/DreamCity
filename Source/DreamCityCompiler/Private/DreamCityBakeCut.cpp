// Copyright DreamMoon. All Rights Reserved.

#include "CompGeom/PolygonTriangulation.h"
#include "DreamCityBakeSource.h"
#include "DreamCityBuildings.h"
#include "DreamCityProject.h"

namespace DreamCityBakeCutPrivate
{
	struct FCorner
	{
		FVector Position;
		FVector2D UV;
	};

	/** A point this near a wall (cm) counts as on its kept side. */
	constexpr double OnWall = 1e-6;

	/** Keeps what of a convex polygon lies on the side of a plane its normal faces, the texture coordinates carried along
	 *  each edge the plane cuts (Sutherland and Hodgman). */
	TArray<FCorner> KeepInFront(const TArray<FCorner>& In, const FVector& Point, const FVector& Normal)
	{
		TArray<FCorner> Out;
		for (int32 Index = 0; Index < In.Num(); ++Index)
		{
			const FCorner& A = In[Index];
			const FCorner& B = In[(Index + 1) % In.Num()];
			const double DA = FVector::DotProduct(A.Position - Point, Normal);
			const double DB = FVector::DotProduct(B.Position - Point, Normal);
			if (DA >= -OnWall)
			{
				Out.Add(A);
			}
			if ((DA >= -OnWall) != (DB >= -OnWall))
			{
				const double T = DA / (DA - DB);
				Out.Add({ FMath::Lerp(A.Position, B.Position, T), FMath::Lerp(A.UV, B.UV, T) });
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

		const bool bMirrored = DreamCityBakeSource::IsMirrored(Piece.Transform);
		Target.bReadsAssets = true;
		TMap<FString, TPair<TArray<FVector>, TArray<FVector2D>>> Cut;
		const bool bRead = DreamCityBakeSource::Read(Piece, [&](const DreamCityBakeSource::FTriangle& Source)
		{
			TArray<FCorner> Corners;
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Corners.Add({ Piece.Transform.TransformPosition(Source.Positions[Corner]), Source.UVs[Corner] });
			}
			// Outward: as its corners' normals say, else as the engine winds a mesh's triangles, (c - a) x (b - a).
			FVector Facing = DreamCityBakeSource::FacingOf(Source, Piece.Transform);
			if (Facing.IsNearlyZero())
			{
				Facing = FVector::CrossProduct(Corners[2].Position - Corners[0].Position, Corners[1].Position - Corners[0].Position) * (bMirrored ? -1.0 : 1.0);
			}
			TPair<TArray<FVector>, TArray<FVector2D>>& Into = Cut.FindOrAdd(*Source.Material);
			for (const TArray<FWall>& Walls : Prisms)
			{
				TArray<FCorner> Kept = Corners;
				for (const FWall& Wall : Walls)
				{
					Kept = KeepInFront(Kept, Wall.Point, Wall.Inward);
					if (Kept.Num() < 3)
					{
						break;
					}
				}
				for (int32 Index = 1; Index + 1 < Kept.Num(); ++Index)
				{
					const FCorner* A = &Kept[0];
					const FCorner* B = &Kept[Index];
					const FCorner* C = &Kept[Index + 1];
					const FVector Winds = FVector::CrossProduct(B->Position - A->Position, C->Position - A->Position);
					if (Winds.SizeSquared() <= UE_SMALL_NUMBER)
					{
						continue;
					}
					if (FVector::DotProduct(Winds, Facing) < 0)
					{
						Swap(B, C);
					}
					Into.Key.Append({ A->Position, B->Position, C->Position });
					Into.Value.Append({ A->UV, B->UV, C->UV });
				}
			}
		});
		if (!bRead)
		{
			return false;
		}
		for (const TPair<FString, TPair<TArray<FVector>, TArray<FVector2D>>>& Each : Cut)
		{
			Target.AddTriangles(Each.Key, Each.Value.Key, Each.Value.Value);
		}
		return true;
	}
}
