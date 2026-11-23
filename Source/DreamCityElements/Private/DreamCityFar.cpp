// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFar.h"

#include "Algo/Reverse.h"
#include "CompGeom/PolygonTriangulation.h"
#include "DreamCityData.h"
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
}
