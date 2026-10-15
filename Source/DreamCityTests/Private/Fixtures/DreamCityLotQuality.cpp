// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityLotQuality.h"

#include "DreamCityFootprint.h"

namespace DreamCityTests
{
	namespace
	{
		/** A corner that turns less than this, degrees, is a vertex on a straight edge. */
		constexpr double StraightTurn = 5.0;

		bool IsCutBySubdivision(const FDreamCityLot& Lot)
		{
			for (const FName& Key : { DreamCity::LotValues::Reserved, DreamCity::LotValues::Landmark, DreamCity::LotValues::Field, DreamCity::LotValues::Wall,
				DreamCity::LotValues::Gate, DreamCity::LotValues::Tower })
			{
				if (Lot.Values.Contains(Key))
				{
					return false;
				}
			}
			return Lot.Polygon.Num() >= 3;
		}

		/** How far the ring turns to the left at a corner, degrees: positive at a convex corner. */
		double TurnAt(const TArray<FVector2D>& Ring, const int32 Index, const double Sign)
		{
			const int32 Count = Ring.Num();
			const FVector2D In = Ring[Index] - Ring[(Index + Count - 1) % Count];
			const FVector2D Out = Ring[(Index + 1) % Count] - Ring[Index];
			if (In.IsNearlyZero(0.01) || Out.IsNearlyZero(0.01))
			{
				return 0.0;
			}
			return FMath::RadiansToDegrees(FMath::Atan2(Sign * FVector2D::CrossProduct(In, Out), FVector2D::DotProduct(In, Out)));
		}
	}

	double RingArea(const TConstArrayView<FVector2D> Ring)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Sum += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Sum * 0.5;
	}

	bool HasNotch(const FDreamCityLot& Lot, const double NotchSize)
	{
		const TArray<FVector2D>& Ring = Lot.Polygon;
		const int32 Count = Ring.Num();
		const double Sign = RingArea(Ring) >= 0 ? 1.0 : -1.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 Next = (Index + 1) % Count;
			if (FVector2D::Distance(Ring[Index], Ring[Next]) >= NotchSize || (Lot.Edges.IsValidIndex(Index) && Lot.Edges[Index].Category == EDreamCityEdgeCategory::Front))
			{
				continue;
			}
			// A short edge between two corners that really turn, one of them reflex: the wall of a notch, the bottom of
			// one, the riser of a step.
			const double A = TurnAt(Ring, Index, Sign);
			const double B = TurnAt(Ring, Next, Sign);
			if (FMath::Abs(A) >= StraightTurn && FMath::Abs(B) >= StraightTurn && (A < 0 || B < 0))
			{
				return true;
			}
		}
		return false;
	}

	FLotQuality MeasureLotQuality(const FDreamCityLayout& Layout, const FLotQualityLimits& Limits)
	{
		FLotQuality Quality;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (!IsCutBySubdivision(Lot))
			{
				continue;
			}
			++Quality.Lots;
			if (DreamCity::FootprintWidth(Lot.Polygon) < Limits.ThinWidth)
			{
				Quality.Thin.Add(Lot.Id);
			}
			if (HasNotch(Lot, Limits.NotchSize))
			{
				Quality.Notched.Add(Lot.Id);
			}
			if (DreamCity::SharpestCorner(Lot.Polygon) < Limits.SharpAngle)
			{
				Quality.Sharp.Add(Lot.Id);
			}
		}
		return Quality;
	}

	FString FLotQuality::Describe() const
	{
		return FString::Printf(TEXT("%d lots: %d thinner than 4 m, %d with a notch or step, %d with a corner under 30 degrees"), Lots, Thin.Num(), Notched.Num(), Sharp.Num());
	}

	namespace
	{
		bool InsideRing(const FVector2D& Point, const TArray<FVector2D>& Ring)
		{
			bool bInside = false;
			for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
			{
				const FVector2D& A = Ring[Index];
				const FVector2D& B = Ring[Previous];
				if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
				{
					bInside = !bInside;
				}
			}
			return bInside;
		}
	}

	int32 OverlappedSamples(const TArray<FDreamCityLot>& Lots, const double Spacing, TArray<TTuple<FVector2D, FDreamCityId, FDreamCityId>>* OutWhere)
	{
		TArray<FBox2D> Bounds;
		// The lots by the cells of a coarse grid their bounds reach, so a point looks only at the lots near it.
		constexpr double Cell = 2000.0;
		TMap<FIntPoint, TArray<int32>> Grid;
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			FBox2D Box(ForceInit);
			for (const FVector2D& Point : Lots[Index].Polygon)
			{
				Box += Point;
			}
			Bounds.Add(Box);
			if (Box.bIsValid)
			{
				for (int32 X = FMath::FloorToInt32(Box.Min.X / Cell); X <= FMath::FloorToInt32(Box.Max.X / Cell); ++X)
				{
					for (int32 Y = FMath::FloorToInt32(Box.Min.Y / Cell); Y <= FMath::FloorToInt32(Box.Max.Y / Cell); ++Y)
					{
						Grid.FindOrAdd(FIntPoint(X, Y)).Add(Index);
					}
				}
			}
		}
		int32 Overlapped = 0;
		for (int32 Index = 0; Index < Lots.Num(); ++Index)
		{
			if (!Bounds[Index].bIsValid)
			{
				continue;
			}
			for (double X = Bounds[Index].Min.X + Spacing * 0.37; X < Bounds[Index].Max.X; X += Spacing)
			{
				for (double Y = Bounds[Index].Min.Y + Spacing * 0.41; Y < Bounds[Index].Max.Y; Y += Spacing)
				{
					const FVector2D Point(X, Y);
					if (!InsideRing(Point, Lots[Index].Polygon))
					{
						continue;
					}
					const TArray<int32>* Near = Grid.Find(FIntPoint(FMath::FloorToInt32(X / Cell), FMath::FloorToInt32(Y / Cell)));
					if (!Near)
					{
						continue;
					}
					for (const int32 Other : *Near)
					{
						if (Other != Index && Bounds[Other].IsInside(Point) && InsideRing(Point, Lots[Other].Polygon))
						{
							++Overlapped;
							if (OutWhere)
							{
								OutWhere->Emplace(Point, Lots[Index].Id, Lots[Other].Id);
							}
							break;
						}
					}
				}
			}
		}
		return Overlapped;
	}

	double TotalArea(const TArray<FDreamCityLot>& Lots)
	{
		double Sum = 0;
		for (const FDreamCityLot& Lot : Lots)
		{
			Sum += RingArea(Lot.Polygon);
		}
		return Sum;
	}

	FCoverage CoverageOf(const TArray<FDreamCityLot>& Lots, const double Spacing)
	{
		FCoverage Coverage;
		FBox2D Bounds(ForceInit);
		for (const FDreamCityLot& Lot : Lots)
		{
			for (const FVector2D& Point : Lot.Polygon)
			{
				Bounds += Point;
			}
		}
		if (!Bounds.bIsValid)
		{
			return Coverage;
		}
		const auto Inside = [](const FVector2D& Point, const TArray<FVector2D>& Ring)
		{
			bool bInside = false;
			for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
			{
				const FVector2D& A = Ring[Index];
				const FVector2D& B = Ring[Previous];
				if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
				{
					bInside = !bInside;
				}
			}
			return bInside;
		};
		// A little off the grid lines, so a point never lies on a street the lots are cut to.
		for (double X = Bounds.Min.X + Spacing * 0.37; X < Bounds.Max.X; X += Spacing)
		{
			for (double Y = Bounds.Min.Y + Spacing * 0.41; Y < Bounds.Max.Y; Y += Spacing)
			{
				int32 Holding = 0;
				for (const FDreamCityLot& Lot : Lots)
				{
					Holding += Inside(FVector2D(X, Y), Lot.Polygon) ? 1 : 0;
				}
				(Holding == 0 ? Coverage.Bare : (Holding == 1 ? Coverage.Single : Coverage.Overlapped)) += 1;
			}
		}
		return Coverage;
	}
}
