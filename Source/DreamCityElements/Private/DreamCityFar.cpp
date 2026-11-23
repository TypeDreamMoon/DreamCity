// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFar.h"

#include "Algo/Reverse.h"
#include "CompGeom/PolygonTriangulation.h"
#include "DreamCityData.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityNavMarks.h"
#include "DreamCityPolygon.h"
#include "IndexTypes.h"
#include "VectorTypes.h"

namespace DreamCityFarPrivate
{
	double Cross(const FVector2D& O, const FVector2D& A, const FVector2D& B)
	{
		return (A.X - O.X) * (B.Y - O.Y) - (A.Y - O.Y) * (B.X - O.X);
	}

	/** The convex hull, counter-clockwise (Andrew's monotone chain). */
	TArray<FVector2D> HullOf(TConstArrayView<FVector2D> Points)
	{
		TArray<FVector2D> Sorted(Points.GetData(), Points.Num());
		Sorted.Sort([](const FVector2D& A, const FVector2D& B) { return A.X < B.X || (A.X == B.X && A.Y < B.Y); });
		if (Sorted.Num() < 3)
		{
			return Sorted;
		}
		TArray<FVector2D> Hull;
		Hull.SetNum(2 * Sorted.Num());
		int32 Count = 0;
		for (const FVector2D& Point : Sorted)
		{
			while (Count >= 2 && Cross(Hull[Count - 2], Hull[Count - 1], Point) <= 0.0)
			{
				--Count;
			}
			Hull[Count++] = Point;
		}
		for (int32 Index = Sorted.Num() - 2, Lower = Count + 1; Index >= 0; --Index)
		{
			while (Count >= Lower && Cross(Hull[Count - 2], Hull[Count - 1], Sorted[Index]) <= 0.0)
			{
				--Count;
			}
			Hull[Count++] = Sorted[Index];
		}
		Hull.SetNum(Count - 1);
		return Hull;
	}

	/** How far a point is from a polygon's inside: 0 within it, else the distance to its nearest edge. */
	double DistanceOut(const FVector2D& Point, TConstArrayView<FVector2D> Polygon)
	{
		if (DreamCity::Polygon::Contains(Polygon, Point))
		{
			return 0.0;
		}
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			const FVector2D& A = Polygon[Index];
			const FVector2D& B = Polygon[(Index + 1) % Polygon.Num()];
			const FVector2D Along = B - A;
			const double Length2 = Along.SizeSquared();
			const double T = Length2 > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Length2, 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + Along * T));
		}
		return Best;
	}

	/** A polygon's convex pieces, each counter-clockwise: the triangles it is cut into, joined while they stay convex. */
	TArray<TArray<FVector2D>> ConvexPiecesOf(TConstArrayView<FVector2D> Polygon)
	{
		TArray<FVector2d> Flat;
		for (const FVector2D& Point : Polygon)
		{
			Flat.Emplace(Point.X, Point.Y);
		}
		TArray<UE::Geometry::FIndex3i> Triangles;
		PolygonTriangulation::TriangulateSimplePolygon<double>(Flat, Triangles, false);
		TArray<FVector> Corners;
		for (const UE::Geometry::FIndex3i& Triangle : Triangles)
		{
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const FVector2d& At = Flat[Triangle[Corner]];
				Corners.Add(FVector(At.X, At.Y, 0.0));
			}
		}
		TArray<TArray<FVector>> Pieces3;
		DreamCity::Navigation::ConvexPieces(Corners, Pieces3);
		TArray<TArray<FVector2D>> Out;
		for (const TArray<FVector>& Piece : Pieces3)
		{
			TArray<FVector2D>& Into = Out.AddDefaulted_GetRef();
			for (const FVector& Point : Piece)
			{
				Into.Add(FVector2D(Point));
			}
		}
		return Out;
	}
}

namespace DreamCity::Far
{
	void FFootprintBox::Corners(FVector2D (&Out)[4]) const
	{
		const double Radians = FMath::DegreesToRadians(Yaw);
		const FVector2D X(FMath::Cos(Radians), FMath::Sin(Radians));
		const FVector2D Y(-X.Y, X.X);
		Out[0] = Center - X * Half.X - Y * Half.Y;
		Out[1] = Center + X * Half.X - Y * Half.Y;
		Out[2] = Center + X * Half.X + Y * Half.Y;
		Out[3] = Center - X * Half.X + Y * Half.Y;
	}

	FFootprintBox SmallestBox(const TConstArrayView<FVector2D> Points)
	{
		using namespace DreamCityFarPrivate;
		FFootprintBox Best;
		const TArray<FVector2D> Hull = HullOf(Points);
		if (Hull.IsEmpty())
		{
			return Best;
		}
		double BestArea = TNumericLimits<double>::Max();
		// The smallest box round a convex polygon has a side along one of its edges.
		for (int32 Index = 0; Index < FMath::Max(1, Hull.Num()); ++Index)
		{
			const FVector2D Edge = Hull.Num() > 1 ? Hull[(Index + 1) % Hull.Num()] - Hull[Index] : FVector2D(1.0, 0.0);
			const FVector2D X = Edge.GetSafeNormal().IsNearlyZero() ? FVector2D(1.0, 0.0) : Edge.GetSafeNormal();
			const FVector2D Y(-X.Y, X.X);
			FVector2D Min(TNumericLimits<double>::Max());
			FVector2D Max(TNumericLimits<double>::Lowest());
			for (const FVector2D& Point : Hull)
			{
				const FVector2D Local(FVector2D::DotProduct(Point, X), FVector2D::DotProduct(Point, Y));
				Min = FVector2D::Min(Min, Local);
				Max = FVector2D::Max(Max, Local);
			}
			const double Area = (Max.X - Min.X) * (Max.Y - Min.Y);
			if (Area < BestArea - 1e-6)
			{
				BestArea = Area;
				const FVector2D Middle = (Min + Max) * 0.5;
				Best.Center = X * Middle.X + Y * Middle.Y;
				Best.Half = (Max - Min) * 0.5;
				Best.Yaw = FMath::RadiansToDegrees(FMath::Atan2(X.Y, X.X));
			}
		}
		return Best;
	}

	double Overshoot(const FFootprintBox& Box, const TConstArrayView<FVector2D> Polygon)
	{
		FVector2D Corners[4];
		Box.Corners(Corners);
		double Most = 0.0;
		for (const FVector2D& Corner : Corners)
		{
			Most = FMath::Max(Most, DreamCityFarPrivate::DistanceOut(Corner, Polygon));
		}
		return Most;
	}

	TArray<FFootprintBox> BoxesOf(const TConstArrayView<FVector2D> Polygon)
	{
		using namespace DreamCityFarPrivate;
		TArray<FFootprintBox> Out;
		if (Polygon.Num() < 3)
		{
			return Out;
		}
		TArray<FVector2D> Ccw(Polygon.GetData(), Polygon.Num());
		if (DreamCity::Polygon::SignedArea(Ccw) < 0.0)
		{
			Algo::Reverse(Ccw);
		}
		const FFootprintBox Whole = SmallestBox(Ccw);
		if (Overshoot(Whole, Ccw) <= MostOvershoot)
		{
			Out.Add(Whole);
			return Out;
		}
		// Its convex pieces, joined two at a time -- those whose box stands out of the whole least -- down to MostBoxes.
		TArray<TArray<FVector2D>> Pieces = ConvexPiecesOf(Ccw);
		if (Pieces.IsEmpty())
		{
			Out.Add(Whole);
			return Out;
		}
		while (Pieces.Num() > MostBoxes)
		{
			int32 BestA = 0;
			int32 BestB = 1;
			double BestOver = TNumericLimits<double>::Max();
			for (int32 A = 0; A < Pieces.Num(); ++A)
			{
				for (int32 B = A + 1; B < Pieces.Num(); ++B)
				{
					TArray<FVector2D> Both = Pieces[A];
					Both.Append(Pieces[B]);
					const double Over = Overshoot(SmallestBox(Both), Ccw);
					if (Over < BestOver)
					{
						BestOver = Over;
						BestA = A;
						BestB = B;
					}
				}
			}
			Pieces[BestA].Append(Pieces[BestB]);
			Pieces.RemoveAt(BestB);
		}
		for (const TArray<FVector2D>& Piece : Pieces)
		{
			Out.Add(SmallestBox(Piece));
		}
		return Out;
	}

	bool CellsOf(const FFootprintBox& Box, const double CellSize, FIntPoint& OutCell, FIntPoint& OutSpan)
	{
		FVector2D Corners[4];
		Box.Corners(Corners);
		FIntPoint Min(TNumericLimits<int32>::Max());
		FIntPoint Max(TNumericLimits<int32>::Lowest());
		for (const FVector2D& Corner : Corners)
		{
			const FIntPoint Cell = UDreamCityData::CellOf(FVector(Corner, 0.0), CellSize);
			Min = FIntPoint(FMath::Min(Min.X, Cell.X), FMath::Min(Min.Y, Cell.Y));
			Max = FIntPoint(FMath::Max(Max.X, Cell.X), FMath::Max(Max.Y, Cell.Y));
		}
		OutCell = Min;
		OutSpan = FIntPoint(FMath::Min(Max.X - Min.X, MostSpan), FMath::Min(Max.Y - Min.Y, MostSpan));
		return Max.X - Min.X <= MostSpan && Max.Y - Min.Y <= MostSpan;
	}

	FDreamCityFarMass MassOf(const FDreamCityId& Lot, const FFootprintBox& Footprint, const double Base, const double Height, const EDreamCityFarRoof Roof,
		const double RoofHeight, const double CellSize)
	{
		FDreamCityFarMass Mass;
		Mass.Lot = Lot;
		Mass.Base = FVector3f(static_cast<float>(Footprint.Center.X), static_cast<float>(Footprint.Center.Y), static_cast<float>(Base));
		Mass.Half = FVector2f(Footprint.Half);
		Mass.Yaw = static_cast<float>(Footprint.Yaw);
		Mass.Height = static_cast<float>(FMath::Max(Height, 0.0));
		Mass.Roof = Roof;
		Mass.RoofHeight = Roof == EDreamCityFarRoof::Flat ? 0.0f : static_cast<float>(FMath::Max(RoofHeight, 0.0));
		if (CellSize > 0.0)
		{
			FIntPoint Span;
			CellsOf(Footprint, CellSize, Mass.Cell, Span);
			Mass.SpanX = static_cast<uint8>(Span.X);
			Mass.SpanY = static_cast<uint8>(Span.Y);
		}
		return Mass;
	}

	void AddMassesOf(const FDreamCityId& Lot, const TConstArrayView<FDreamCityGrammarMass> Masses, TArray<FDreamCityFarMass>& Out)
	{
		for (const FDreamCityGrammarMass& Mass : Masses)
		{
			// Lower than a storey, a hedge, a field's crop, a garden wall: no building's, nothing seen from afar.
			if (Mass.Height + Mass.RoofHeight < LeastHeight)
			{
				continue;
			}
			const EDreamCityFarRoof Roof = Mass.Roof == EDreamCityGrammarRoof::Pitched ? EDreamCityFarRoof::Gable : EDreamCityFarRoof::Flat;
			for (FFootprintBox Box : BoxesOf(Mass.Points))
			{
				// Its X its longer side: a gable's ridge runs along it.
				if (Box.Half.Y > Box.Half.X)
				{
					Box.Half = FVector2D(Box.Half.Y, Box.Half.X);
					Box.Yaw += 90.0;
				}
				Out.Add(MassOf(Lot, Box, Mass.Base, Mass.Height, Roof, Mass.RoofHeight, 0.0));
			}
		}
	}

	int32 SetCells(const TArrayView<FDreamCityFarMass> Masses, const double CellSize)
	{
		int32 Over = 0;
		for (FDreamCityFarMass& Mass : Masses)
		{
			FFootprintBox Box;
			Box.Center = FVector2D(Mass.Base.X, Mass.Base.Y);
			Box.Half = FVector2D(Mass.Half);
			Box.Yaw = Mass.Yaw;
			FIntPoint Span;
			Over += CellsOf(Box, CellSize, Mass.Cell, Span) ? 0 : 1;
			Mass.SpanX = static_cast<uint8>(Span.X);
			Mass.SpanY = static_cast<uint8>(Span.Y);
		}
		return Over;
	}

	TArray<FDreamCityFarMass> MassesRoundPieces(const UDreamCityData& City, const TConstArrayView<FBox> MeshBoxes, const double CellSize)
	{
		// Each lot's frame: its smallest box's turn, its middle the origin.
		struct FRound
		{
			FVector2D Origin = FVector2D::ZeroVector;
			FVector2D X = FVector2D(1.0, 0.0);
			FVector2D Y = FVector2D(0.0, 1.0);
			double Yaw = 0.0;
			double BaseZ = 0.0;
			FBox Local = FBox(ForceInit);
		};
		TMap<FDreamCityId, int32> LotIndex;
		TArray<FRound> Rounds;
		Rounds.SetNum(City.Lots.Num());
		for (int32 Index = 0; Index < City.Lots.Num(); ++Index)
		{
			const FDreamCityLot& Lot = City.Lots[Index];
			LotIndex.Add(Lot.Id, Index);
			const FFootprintBox Box = SmallestBox(Lot.Polygon);
			const double Radians = FMath::DegreesToRadians(Box.Yaw);
			Rounds[Index].Origin = Box.Center;
			Rounds[Index].X = FVector2D(FMath::Cos(Radians), FMath::Sin(Radians));
			Rounds[Index].Y = FVector2D(-Rounds[Index].X.Y, Rounds[Index].X.X);
			Rounds[Index].Yaw = Box.Yaw;
			Rounds[Index].BaseZ = Lot.BaseZ;
		}
		for (int32 GroupIndex = 0; GroupIndex < City.Instances.Num(); ++GroupIndex)
		{
			const FDreamCityInstanceGroup& Group = City.Instances[GroupIndex];
			const FBox Mesh = MeshBoxes.IsValidIndex(GroupIndex) && MeshBoxes[GroupIndex].IsValid ? MeshBoxes[GroupIndex] : FBox(FVector::ZeroVector, FVector::ZeroVector);
			FVector Corners[8];
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				Corners[Corner] = FVector(Corner & 1 ? Mesh.Max.X : Mesh.Min.X, Corner & 2 ? Mesh.Max.Y : Mesh.Min.Y, Corner & 4 ? Mesh.Max.Z : Mesh.Min.Z);
			}
			for (int32 Piece = 0; Piece < Group.Transforms.Num() && Piece < Group.Lots.Num(); ++Piece)
			{
				const int32* Index = LotIndex.Find(Group.Lots[Piece]);
				if (!Index)
				{
					continue;
				}
				FRound& Round = Rounds[*Index];
				const FTransform& Transform = Group.Transforms[Piece];
				for (const FVector& Corner : Corners)
				{
					const FVector World = Transform.TransformPosition(Corner);
					const FVector2D Flat = FVector2D(World) - Round.Origin;
					Round.Local += FVector(FVector2D::DotProduct(Flat, Round.X), FVector2D::DotProduct(Flat, Round.Y), World.Z);
				}
			}
		}
		TArray<FDreamCityFarMass> Out;
		for (int32 Index = 0; Index < Rounds.Num(); ++Index)
		{
			const FRound& Round = Rounds[Index];
			// A lot with no piece standing over its ground has no building to draw.
			if (!Round.Local.IsValid || Round.Local.Max.Z - Round.BaseZ < LeastHeight)
			{
				continue;
			}
			FFootprintBox Footprint;
			const FVector2D Middle = FVector2D(Round.Local.GetCenter());
			Footprint.Center = Round.Origin + Round.X * Middle.X + Round.Y * Middle.Y;
			Footprint.Half = FVector2D(Round.Local.GetExtent());
			Footprint.Yaw = Round.Yaw;
			const double Base = FMath::Min(Round.BaseZ, Round.Local.Min.Z);
			Out.Add(MassOf(City.Lots[Index].Id, Footprint, Base, Round.Local.Max.Z - Base, EDreamCityFarRoof::Flat, 0.0, CellSize));
		}
		return Out;
	}
}
