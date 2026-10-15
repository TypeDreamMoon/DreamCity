// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPolylineIndex.h"

#include "Algo/Unique.h"

namespace DreamCityPolylineIndexPrivate
{
	/** Whether A is the better answer: nearer, then the smaller polyline, then the earlier segment. */
	bool Better(const FDreamCityPolylinePoint& A, const FDreamCityPolylinePoint& B)
	{
		if (A.Gap != B.Gap)
		{
			return A.Gap < B.Gap;
		}
		return A.Polyline != B.Polyline ? A.Polyline < B.Polyline : A.Segment < B.Segment;
	}
}

FDreamCityPolylineIndex::FDreamCityPolylineIndex(const double InCellSize)
	: CellSize(FMath::Max(InCellSize, 1.0))
{
}

FIntPoint FDreamCityPolylineIndex::CellOf(const FVector2D& Point) const
{
	return FIntPoint(FMath::FloorToInt32(Point.X / CellSize), FMath::FloorToInt32(Point.Y / CellSize));
}

void FDreamCityPolylineIndex::Add(const int32 Polyline, const TConstArrayView<FVector> Points, const TConstArrayView<double> Distances)
{
	check(Points.Num() == Distances.Num());
	Lines.Add(Polyline, { Points, Distances });
	for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
	{
		const FIntPoint From = CellOf(FVector2D(Points[Index]).ComponentMin(FVector2D(Points[Index + 1])));
		const FIntPoint To = CellOf(FVector2D(Points[Index]).ComponentMax(FVector2D(Points[Index + 1])));
		for (int32 Y = From.Y; Y <= To.Y; ++Y)
		{
			for (int32 X = From.X; X <= To.X; ++X)
			{
				Cells.FindOrAdd(FIntPoint(X, Y)).Add({ Polyline, Index });
			}
		}
		MinCell = MinCell.ComponentMin(From);
		MaxCell = MaxCell.ComponentMax(To);
	}
}

FDreamCityPolylinePoint FDreamCityPolylineIndex::Measure(const FSegment& Segment, const FVector& Point) const
{
	const FLine& Line = Lines.FindChecked(Segment.Polyline);
	const FVector& A = Line.Points[Segment.Segment];
	const FVector& B = Line.Points[Segment.Segment + 1];
	const FVector AB = B - A;
	const double LengthSquared = AB.SizeSquared();
	const double T = LengthSquared > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(Point - A, AB) / LengthSquared, 0.0, 1.0) : 0.0;

	FDreamCityPolylinePoint Out;
	Out.Polyline = Segment.Polyline;
	Out.Segment = Segment.Segment;
	Out.Location = A + AB * T;
	Out.Distance = FMath::Lerp(Line.Distances[Segment.Segment], Line.Distances[Segment.Segment + 1], T);
	Out.Gap = FVector::Dist(Out.Location, Point);
	return Out;
}

FDreamCityPolylinePoint FDreamCityPolylineIndex::FindNearest(const FVector& Point, const double MaxGap, const TFunctionRef<bool(int32)> Accept) const
{
	using namespace DreamCityPolylineIndexPrivate;
	FDreamCityPolylinePoint Best;
	if (Cells.IsEmpty())
	{
		return Best;
	}
	const FIntPoint Centre = CellOf(FVector2D(Point));
	// Out from the cell the point is in, a ring of cells at a time, until no cell further out can hold anything nearer: a
	// cell in ring R is at least (R - 1) cells away on the ground, and a gap in three dimensions is no less than on the ground.
	const int32 Furthest = FMath::Max(FMath::Max(FMath::Abs(Centre.X - MinCell.X), FMath::Abs(Centre.X - MaxCell.X)),
		FMath::Max(FMath::Abs(Centre.Y - MinCell.Y), FMath::Abs(Centre.Y - MaxCell.Y)));
	const double Rings = MaxGap / CellSize + 1.0;
	const int32 Reach = Rings >= Furthest ? Furthest : FMath::CeilToInt32(Rings);
	for (int32 Ring = 0; Ring <= Reach; ++Ring)
	{
		const double Nearest = FMath::Max(0, Ring - 1) * CellSize;
		if (Nearest > MaxGap || (Best.IsValid() && Nearest > Best.Gap))
		{
			break;
		}
		for (int32 Y = Centre.Y - Ring; Y <= Centre.Y + Ring; ++Y)
		{
			for (int32 X = Centre.X - Ring; X <= Centre.X + Ring; ++X)
			{
				if (FMath::Max(FMath::Abs(X - Centre.X), FMath::Abs(Y - Centre.Y)) != Ring)
				{
					continue;
				}
				const TArray<FSegment>* Segments = Cells.Find(FIntPoint(X, Y));
				if (!Segments)
				{
					continue;
				}
				for (const FSegment& Segment : *Segments)
				{
					if (!Accept(Segment.Polyline))
					{
						continue;
					}
					const FDreamCityPolylinePoint Found = Measure(Segment, Point);
					if (Found.Gap <= MaxGap && (!Best.IsValid() || Better(Found, Best)))
					{
						Best = Found;
					}
				}
			}
		}
	}
	return Best;
}

FDreamCityPolylinePoint FDreamCityPolylineIndex::FindNearest(const FVector& Point, const double MaxGap) const
{
	return FindNearest(Point, MaxGap, [](int32) { return true; });
}

TArray<int32> FDreamCityPolylineIndex::Near(const FVector& Center, const double Radius) const
{
	const FVector2D Here(Center);
	// Whether the segment from Points[Index] reaches within Radius of the centre on the ground.
	const auto Reaches = [&Here, Radius](const TConstArrayView<FVector> Points, const int32 Index)
	{
		const FVector2D A(Points[Index]);
		const FVector2D AB = FVector2D(Points[Index + 1]) - A;
		const double T = AB.SizeSquared() > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Here - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
		return FVector2D::Distance(A + AB * T, Here) <= Radius;
	};

	TArray<int32> Out;
	const FIntPoint From = CellOf(Here - FVector2D(Radius));
	const FIntPoint To = CellOf(Here + FVector2D(Radius));
	if (int64(To.X - From.X + 1) * int64(To.Y - From.Y + 1) > int64(Cells.Num()))
	{
		// A circle wider than all the cells: walking the cells it covers would cost more than looking at every polyline.
		for (const TPair<int32, FLine>& Line : Lines)
		{
			for (int32 Index = 0; Index + 1 < Line.Value.Points.Num(); ++Index)
			{
				if (Reaches(Line.Value.Points, Index))
				{
					Out.Add(Line.Key);
					break;
				}
			}
		}
		Out.Sort();
		return Out;
	}
	for (int32 Y = From.Y; Y <= To.Y; ++Y)
	{
		for (int32 X = From.X; X <= To.X; ++X)
		{
			if (const TArray<FSegment>* Segments = Cells.Find(FIntPoint(X, Y)))
			{
				for (const FSegment& Segment : *Segments)
				{
					if (Reaches(Lines.FindChecked(Segment.Polyline).Points, Segment.Segment))
					{
						Out.Add(Segment.Polyline);
					}
				}
			}
		}
	}
	Out.Sort();
	Out.SetNum(Algo::Unique(Out));
	return Out;
}
