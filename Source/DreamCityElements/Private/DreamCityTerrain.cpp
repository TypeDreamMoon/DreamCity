// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTerrain.h"

#include "DreamCityLayout.h"
#include "DreamCityLot.h"
#include "DreamCityViaducts.h"

namespace DreamCityTerrainPrivate
{
	/** The side of the squares street pieces are kept in, for a point to find those near it, cm. */
	constexpr double BucketSize = 2500.0;

	FIntPoint BucketOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / BucketSize), FMath::FloorToInt32(Point.Y / BucketSize));
	}

	bool Inside(const FVector2D& Point, const TArray<FVector>& Ring)
	{
		bool bIn = false;
		for (int32 Index = 0, Last = Ring.Num() - 1; Index < Ring.Num(); Last = Index++)
		{
			const FVector& A = Ring[Index];
			const FVector& B = Ring[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	/** A piece's height at a point within it: a strip's row by row, the middle of one row to the next's; anything else level. */
	double HeightIn(const FVector2D& Point, const TArray<FVector>& Ring)
	{
		if (Ring.Num() == 4)
		{
			// Left of one row, left of the next, right of the next, right of the one.
			const FVector From = (Ring[0] + Ring[3]) * 0.5;
			const FVector To = (Ring[1] + Ring[2]) * 0.5;
			const FVector2D Along = FVector2D(To - From);
			const double Length2 = Along.SizeSquared();
			const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - FVector2D(From), Along) / Length2, 0.0, 1.0) : 0.0;
			return FMath::Lerp(From.Z, To.Z, T);
		}
		return Ring[0].Z;
	}
}

FDreamCityFittedGround::FDreamCityFittedGround(const FDreamCityLayout& InLayout)
	: Layout(InLayout)
{
	if (!IsSet())
	{
		return;
	}
	const FDreamCityNetwork& Network = Layout.Network;
	const FDreamCityStreets& Streets = Layout.Streets;
	// The roads on the ground, strip by strip and row by row.
	for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
	{
		if (Network.SubEdges[Index].Layer != 0)
		{
			continue;
		}
		const FDreamCityRoadSurface& Road = Streets.Roads[Index];
		for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk, &Road.Median, &Road.StartCrossing, &Road.EndCrossing })
		{
			for (int32 Row = 0; Row + 1 < Strip->Left.Num() && Row + 1 < Strip->Right.Num(); ++Row)
			{
				Add({ Strip->Left[Row], Strip->Left[Row + 1], Strip->Right[Row + 1], Strip->Right[Row] });
			}
		}
	}
	// A raised road low on its fill, the ground rising to it: an embankment.
	for (const DreamCity::FDreamCityRaisedRows& Raised : DreamCity::RaisedRows(Layout))
	{
		const TArray<FVector>& Left = Raised.Left;
		const TArray<FVector>& Right = Raised.Right;
		const int32 Rows = FMath::Min(Left.Num(), Right.Num());
		const auto Low = [&](const int32 Row)
		{
			const FVector Middle = (Left[Row] + Right[Row]) * 0.5;
			return Raised.Solid.IsValidIndex(Row) && Raised.Solid[Row] && Middle.Z - Layout.Ground.At(FVector2D(Middle)) < DreamCity::EmbankmentHeight;
		};
		for (int32 Row = 0; Row + 1 < Rows; ++Row)
		{
			if (Low(Row) && Low(Row + 1))
			{
				Add({ Left[Row], Left[Row + 1], Right[Row + 1], Right[Row] });
			}
		}
	}
	// The junctions on the ground, level at their nodes' heights.
	for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
	{
		if (Network.Nodes[Node].Layer != 0)
		{
			continue;
		}
		const double Z = Network.Nodes[Node].Position.Z;
		for (const TArray<FVector2D>& Piece : Streets.NodeSurface(Node))
		{
			TArray<FVector> Ring;
			for (const FVector2D& Point : Piece)
			{
				Ring.Emplace(Point, Z);
			}
			Add(MoveTemp(Ring));
		}
	}
}

void FDreamCityFittedGround::Add(TArray<FVector>&& Ring)
{
	using namespace DreamCityTerrainPrivate;
	if (Ring.Num() < 3)
	{
		return;
	}
	FPiece& Piece = Pieces.AddDefaulted_GetRef();
	Piece.Ring = MoveTemp(Ring);
	for (const FVector& Point : Piece.Ring)
	{
		Piece.Bounds += FVector2D(Point);
	}
	const FBox2D Reach = Piece.Bounds.ExpandBy(Ease);
	const FIntPoint Min = BucketOf(Reach.Min);
	const FIntPoint Max = BucketOf(Reach.Max);
	for (int32 Y = Min.Y; Y <= Max.Y; ++Y)
	{
		for (int32 X = Min.X; X <= Max.X; ++X)
		{
			Buckets.FindOrAdd(FIntPoint(X, Y)).Add(Pieces.Num() - 1);
		}
	}
}

bool FDreamCityFittedGround::IsSet() const
{
	return Layout.Ground.IsSet();
}

double FDreamCityFittedGround::At(const FVector2D& Point) const
{
	using namespace DreamCityTerrainPrivate;
	if (!IsSet())
	{
		return 0.0;
	}
	const double Own = Layout.Ground.At(Point);
	const TArray<int32>* Near = Buckets.Find(BucketOf(Point));
	if (!Near)
	{
		return Own;
	}
	// The street surface nearest, and its height where it comes nearest.
	double Nearest = TNumericLimits<double>::Max();
	double Surface = Own;
	for (const int32 Index : *Near)
	{
		const FPiece& Piece = Pieces[Index];
		if (!Piece.Bounds.ExpandBy(FMath::Min(Nearest, Ease)).IsInside(Point))
		{
			continue;
		}
		if (Inside(Point, Piece.Ring))
		{
			return HeightIn(Point, Piece.Ring);
		}
		for (int32 Edge = 0; Edge < Piece.Ring.Num(); ++Edge)
		{
			const FVector& A = Piece.Ring[Edge];
			const FVector& B = Piece.Ring[(Edge + 1) % Piece.Ring.Num()];
			const FVector2D Segment = FVector2D(B - A);
			const double Length2 = Segment.SizeSquared();
			const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - FVector2D(A), Segment) / Length2, 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::Distance(Point, FVector2D(A) + Segment * T);
			if (Distance < Nearest)
			{
				Nearest = Distance;
				Surface = FMath::Lerp(A.Z, B.Z, T);
			}
		}
	}
	if (Nearest >= Ease)
	{
		return Own;
	}
	return FMath::Lerp(Surface, Own, FMath::SmoothStep(0.0, 1.0, Nearest / Ease));
}

namespace DreamCity
{
	double TerraceHeight(const FDreamCityLot& Lot, const FDreamCityFittedGround& Ground)
	{
		const int32 Count = Lot.Polygon.Num();
		for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Count; ++Edge)
		{
			if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Front)
			{
				return Ground.At((Lot.Polygon[Edge] + Lot.Polygon[(Edge + 1) % Count]) * 0.5);
			}
		}
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Middle += Corner / FMath::Max(Count, 1);
		}
		return Ground.At(Middle);
	}
}
