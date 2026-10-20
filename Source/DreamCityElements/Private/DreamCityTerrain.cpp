// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTerrain.h"

#include "DreamCityData.h"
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

	/** A piece's height at a point within it: a strip's row by row, the middle of one row to the next's; anything else on the
	 *  plane through its corners -- level where they are, a taper's sloping with its freeway. */
	double HeightIn(const FVector2D& Point, const TArray<FVector>& Ring, const bool bStrip)
	{
		if (!bStrip || Ring.Num() != 4)
		{
			// The plane through its first corner and the two that make the widest triangle with it.
			const FVector& A = Ring[0];
			double Widest = 0;
			FVector Normal = FVector::UpVector;
			for (int32 B = 1; B < Ring.Num(); ++B)
			{
				for (int32 C = B + 1; C < Ring.Num(); ++C)
				{
					const FVector Cross = FVector::CrossProduct(Ring[B] - A, Ring[C] - A);
					if (FMath::Abs(Cross.Z) > Widest)
					{
						Widest = FMath::Abs(Cross.Z);
						Normal = Cross;
					}
				}
			}
			if (Widest < UE_KINDA_SMALL_NUMBER)
			{
				return A.Z;
			}
			return A.Z - (Normal.X * (Point.X - A.X) + Normal.Y * (Point.Y - A.Y)) / Normal.Z;
		}
		// Left of one row, left of the next, right of the next, right of the one.
		const FVector From = (Ring[0] + Ring[3]) * 0.5;
		const FVector To = (Ring[1] + Ring[2]) * 0.5;
		const FVector2D Along = FVector2D(To - From);
		const double Length2 = Along.SizeSquared();
		const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - FVector2D(From), Along) / Length2, 0.0, 1.0) : 0.0;
		return FMath::Lerp(From.Z, To.Z, T);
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
			// A sidewalk a kerb above its road.
			const FVector Up(0.0, 0.0, Strip == &Road.LeftSidewalk ? Streets.KerbOf(Index, false) : Strip == &Road.RightSidewalk ? Streets.KerbOf(Index, true) : 0.0);
			for (int32 Row = 0; Row + 1 < Strip->Left.Num() && Row + 1 < Strip->Right.Num(); ++Row)
			{
				Add({ Strip->Left[Row] + Up, Strip->Left[Row + 1] + Up, Strip->Right[Row + 1] + Up, Strip->Right[Row] + Up }, true);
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
				Add({ Left[Row], Left[Row + 1], Right[Row + 1], Right[Row] }, true);
			}
		}
	}
	// The junctions on the ground, at their nodes' heights; a merge's tapers at the freeway's.
	for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
	{
		if (Network.Nodes[Node].Layer != 0)
		{
			continue;
		}
		// Its corners' sidewalks first, graded along their outlines from the cuts as they are drawn -- not on the face's plane,
		// as the node's own rings have them -- so what stands against them, a terrace's wall, meets them.
		for (TArray<FVector>& Ring : CornerRings(Node))
		{
			Add(MoveTemp(Ring), false, true);
		}
		for (TArray<FVector>& Ring : Streets.NodeRings(Node, Network.Nodes[Node].Position.Z))
		{
			Add(MoveTemp(Ring));
		}
	}
}

TArray<TArray<FVector>> FDreamCityFittedGround::CornerRings(const int32 Node) const
{
	TArray<TArray<FVector>> Out;
	const FDreamCityNetwork& Network = Layout.Network;
	const FDreamCityStreets& Streets = Layout.Streets;
	if (!Streets.Junctions.IsValidIndex(Node) || !Network.Nodes.IsValidIndex(Node))
	{
		return Out;
	}
	const FDreamCityJunction& Junction = Streets.Junctions[Node];
	if (Junction.bMerge)
	{
		return Out;
	}
	const TArray<FVector> Cuts = DreamCity::JunctionCuts(Layout, Node);
	const double Z = Network.Nodes[Node].Position.Z;
	const auto FaceAt = [&Streets, Node, Z](const FVector2D& Point) { return Streets.FaceHeight(Node, Z, Point); };
	const double Kerb = Streets.CornerKerb(Network, Node);
	for (int32 Corner = 0; Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
	{
		TArray<FVector2D> Outline = Junction.Kerbs[Corner];
		for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
		{
			Outline.Add(Junction.StreetLines[Corner][Index]);
		}
		if (Outline.Num() < 3)
		{
			continue;
		}
		// A kerb above the face, as it is drawn.
		const TArray<double> Heights = DreamCity::GradedRingHeights(Outline, Cuts, FaceAt);
		TArray<FVector>& Ring = Out.AddDefaulted_GetRef();
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			Ring.Emplace(Outline[Index], Heights[Index] + Kerb);
		}
	}
	return Out;
}

void FDreamCityFittedGround::Add(TArray<FVector>&& Ring, const bool bStrip, const bool bOutline)
{
	using namespace DreamCityTerrainPrivate;
	if (Ring.Num() < 3)
	{
		return;
	}
	FPiece& Piece = Pieces.AddDefaulted_GetRef();
	Piece.Ring = MoveTemp(Ring);
	Piece.bStrip = bStrip;
	Piece.bOutline = bOutline;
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
			if (!Piece.bOutline)
			{
				return HeightIn(Point, Piece.Ring, Piece.bStrip);
			}
			// As high as its outline where it comes nearest.
			double Closest = TNumericLimits<double>::Max();
			double Height = Piece.Ring[0].Z;
			for (int32 Edge = 0; Edge < Piece.Ring.Num(); ++Edge)
			{
				const FVector& A = Piece.Ring[Edge];
				const FVector& B = Piece.Ring[(Edge + 1) % Piece.Ring.Num()];
				const FVector2D Segment = FVector2D(B - A);
				const double Length2 = Segment.SizeSquared();
				const double T = Length2 > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - FVector2D(A), Segment) / Length2, 0.0, 1.0) : 0.0;
				const double Distance = FVector2D::Distance(Point, FVector2D(A) + Segment * T);
				if (Distance < Closest)
				{
					Closest = Distance;
					Height = FMath::Lerp(A.Z, B.Z, T);
				}
			}
			return Height;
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
