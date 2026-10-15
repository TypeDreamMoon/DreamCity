// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFootprint.h"

#include "DreamCityGeometry.h"

namespace
{
	/** Corners between edges shorter than this are not corners, cm. */
	constexpr double ShortestEdge = 1.0;

	/** How far a point is from the boundary of a ring: positive inside it, negative outside. */
	double SignedDistance(const FVector2D& Point, const TConstArrayView<FVector2D> Ring)
	{
		bool bInside = false;
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
			double T = 0;
			Nearest = FMath::Min(Nearest, DreamCityGeometry::DistanceToSegment(Point, A, B, T));
		}
		return bInside ? Nearest : -Nearest;
	}

	/** A square of the plane the search for the widest circle may still find it in. */
	struct FCell
	{
		FCell(const FVector2D& InCentre, const double InHalf, const TConstArrayView<FVector2D> Ring)
			: Centre(InCentre)
			, Half(InHalf)
			, Distance(SignedDistance(InCentre, Ring))
			, Reach(Distance + InHalf * UE_SQRT_2)
		{
		}

		FVector2D Centre;
		double Half;

		/** The circle centred in the cell reaches this far from the boundary. */
		double Distance;

		/** No circle centred in the cell reaches further than this. */
		double Reach;
	};
}

namespace DreamCity
{
	double FootprintWidth(const TConstArrayView<FVector2D> Ring, const double Precision)
	{
		if (Ring.Num() < 3 || FMath::Abs(DreamCityGeometry::SignedArea(Ring)) < UE_DOUBLE_SMALL_NUMBER)
		{
			return 0.0;
		}
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Ring)
		{
			Bounds += Point;
		}
		// A ring thinner than the precision is no wider than it, and need not be told apart from one thinner still.
		const double Size = FMath::Max(FMath::Min(Bounds.GetSize().X, Bounds.GetSize().Y), Precision);

		// The widest circle's centre is found by looking at squares, the most promising first, and splitting each
		// that could still hold a wider circle than the best found until none could by more than Precision.
		const auto Promising = [](const FCell& A, const FCell& B) { return A.Reach > B.Reach; };
		TArray<FCell> Heap;
		const double Half = Size * 0.5;
		for (double X = Bounds.Min.X; X < Bounds.Max.X; X += Size)
		{
			for (double Y = Bounds.Min.Y; Y < Bounds.Max.Y; Y += Size)
			{
				Heap.HeapPush(FCell(FVector2D(X + Half, Y + Half), Half, Ring), Promising);
			}
		}
		FCell Best(DreamCityGeometry::Centroid(Ring), 0.0, Ring);
		const FCell Middle(Bounds.GetCenter(), 0.0, Ring);
		if (Middle.Distance > Best.Distance)
		{
			Best = Middle;
		}
		while (!Heap.IsEmpty())
		{
			const FCell Cell = Heap.HeapTop();
			Heap.HeapPopDiscard(Promising, EAllowShrinking::No);
			if (Cell.Distance > Best.Distance)
			{
				Best = Cell;
			}
			if (Cell.Reach - Best.Distance <= Precision * 0.5)
			{
				continue;
			}
			const double Quarter = Cell.Half * 0.5;
			for (const FVector2D& Step : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(-1, 1), FVector2D(1, 1) })
			{
				Heap.HeapPush(FCell(Cell.Centre + Step * Quarter, Quarter, Ring), Promising);
			}
		}
		return FMath::Max(0.0, Best.Distance * 2.0);
	}

	double SharpestCorner(const TConstArrayView<FVector2D> Ring)
	{
		const int32 Count = Ring.Num();
		if (Count < 3)
		{
			return 180.0;
		}
		const double Sign = DreamCityGeometry::SignedArea(Ring) >= 0 ? 1.0 : -1.0;
		double Sharpest = 180.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FVector2D In = Ring[Index] - Ring[(Index + Count - 1) % Count];
			const FVector2D Out = Ring[(Index + 1) % Count] - Ring[Index];
			if (In.Size() < ShortestEdge || Out.Size() < ShortestEdge)
			{
				continue;
			}
			// How far the ring turns to the left here (to the right, if it winds clockwise): a convex corner turns
			// left, and the interior angle is what is left of a half turn.
			const double Turn = FMath::RadiansToDegrees(FMath::Atan2(Sign * FVector2D::CrossProduct(In, Out), FVector2D::DotProduct(In, Out)));
			if (Turn > 0)
			{
				Sharpest = FMath::Min(Sharpest, 180.0 - Turn);
			}
		}
		return Sharpest;
	}
}
