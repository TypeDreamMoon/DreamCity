// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityUnderground.h"

#include "DreamCityGeometry.h"

namespace DreamCityUndergroundPrivate
{
	/** How finely the street is walked to find where it lies inside the boundary, and a stair laid along it, cm. */
	constexpr double Step = 100.0;
	constexpr double StairStep = 200.0;

	/** How far a stair keeps from another street's line, cm. */
	constexpr double Clear = 300.0;

	/** How far behind the street line a stair's top stands, cm. */
	constexpr double TopBehind = 50.0;

	/** A line walked by its length: its points, and how far along it each lies. */
	struct FWalked
	{
		TArray<FVector> Points;
		TArray<double> Stations;

		explicit FWalked(TConstArrayView<FVector> InPoints)
		{
			double Along = 0.0;
			for (int32 Index = 0; Index < InPoints.Num(); ++Index)
			{
				if (Index > 0)
				{
					const double Length = FVector::Dist2D(InPoints[Index - 1], InPoints[Index]);
					if (Length <= KINDA_SMALL_NUMBER)
					{
						continue;
					}
					Along += Length;
				}
				Points.Add(InPoints[Index]);
				Stations.Add(Along);
			}
		}

		double Length() const
		{
			return Stations.IsEmpty() ? 0.0 : Stations.Last();
		}

		/** Where it is At along it, and which way it runs there in plan. */
		FVector At(const double Station, FVector2D& OutWay) const
		{
			const int32 Last = Points.Num() - 1;
			int32 Segment = 0;
			while (Segment + 1 < Last && Stations[Segment + 1] < Station)
			{
				++Segment;
			}
			const double Span = Stations[Segment + 1] - Stations[Segment];
			const double T = Span > 0.0 ? FMath::Clamp((Station - Stations[Segment]) / Span, 0.0, 1.0) : 0.0;
			OutWay = FVector2D(Points[Segment + 1] - Points[Segment]).GetSafeNormal();
			return FMath::Lerp(Points[Segment], Points[Segment + 1], T);
		}
	};

	double DistanceToLine(TConstArrayView<FVector> Line, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			double T = 0.0;
			Nearest = FMath::Min(Nearest, DreamCityGeometry::DistanceToSegment(Point, FVector2D(Line[Index]), FVector2D(Line[Index + 1]), T));
		}
		return Nearest;
	}
}

namespace DreamCity
{
	using namespace DreamCityUndergroundPrivate;

	bool MakeUnderground(const TConstArrayView<FVector> Street, const FDreamCityUndergroundSpec& Spec, TArray<FDreamCityUndergroundLine>& OutLines, FString& OutError)
	{
		OutLines.Reset();
		const FWalked Walked(Street);
		if (Walked.Points.Num() < 2)
		{
			OutError = TEXT("its street has no length");
			return false;
		}
		const bool bBounded = Spec.Boundary.Num() >= 3;
		const auto Inside = [&Spec, bBounded](const FVector2D& Point)
		{
			return !bBounded || DreamCityGeometry::PointInRing(Point, Spec.Boundary);
		};

		// The longest stretch of the street inside the boundary, less the insets.
		double BestFrom = 0.0;
		double BestTo = -1.0;
		double RunFrom = -1.0;
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Walked.Length() / Step));
		for (int32 Index = 0; Index <= Steps; ++Index)
		{
			const double Station = Walked.Length() * Index / Steps;
			FVector2D Way;
			const bool bIn = Inside(FVector2D(Walked.At(Station, Way)));
			if (bIn && RunFrom < 0.0)
			{
				RunFrom = Station;
			}
			if ((!bIn || Index == Steps) && RunFrom >= 0.0)
			{
				const double RunTo = bIn ? Station : Walked.Length() * (Index - 1) / Steps;
				if (RunTo - RunFrom > BestTo - BestFrom)
				{
					BestFrom = RunFrom;
					BestTo = RunTo;
				}
				RunFrom = -1.0;
			}
		}
		const double From = BestFrom + Spec.Inset;
		const double To = BestTo - Spec.Inset;
		if (To - From <= Step)
		{
			OutError = TEXT("too little of its street lies inside the city for a way under it");
			return false;
		}

		// The way: Depth under the street's middle, from From to To, through each of the street's points between.
		FDreamCityUndergroundLine& Way = OutLines.AddDefaulted_GetRef();
		Way.Label = TEXT("way");
		const FVector Down(0.0, 0.0, -Spec.Depth);
		FVector2D Ignored;
		Way.Points.Add(Walked.At(From, Ignored) + Down);
		for (int32 Index = 0; Index < Walked.Points.Num(); ++Index)
		{
			if (Walked.Stations[Index] > From + 1.0 && Walked.Stations[Index] < To - 1.0)
			{
				Way.Points.Add(Walked.Points[Index] + Down);
			}
		}
		Way.Points.Add(Walked.At(To, Ignored) + Down);

		// The stairs, alternate sides, each going down along the street behind its street line, then under it to the way.
		const double Run = Spec.Depth * Spec.StairRun;
		const double Behind = Spec.StreetHalfWidth + Spec.StairWidth * 0.5;
		int32 Count = 0;
		int32 Kept = 0;
		// The landing is the stair's width along the street, and the stair goes down only past it.
		const double Landing = Spec.StairWidth * 0.5 + TopBehind;
		for (double Top = From + Spec.Entrances * 0.5; Top + Landing + Run <= To; Top += Spec.Entrances)
		{
			// On the other side from the last one kept.
			const double Side = Kept % 2 == 0 ? 1.0 : -1.0;
			FDreamCityUndergroundLine Stair;
			Stair.Label = FString::Printf(TEXT("stair/%d"), Count);
			Stair.bStair = true;
			bool bClear = true;
			const int32 Treads = FMath::Max(1, FMath::CeilToInt32(Run / StairStep));
			for (int32 Index = -2; Index <= Treads; ++Index)
			{
				const double Station = Index < 0 ? Top : Top + Landing + Run * Index / Treads;
				FVector2D Way2;
				const FVector Middle = Walked.At(Station, Way2);
				// A driver's right, in Unreal's world: along +X, +Y.
				const FVector2D Right(-Way2.Y, Way2.X);
				// First a landing, level with the sidewalk, from just behind the street line -- for people to step onto it from
				// the sidewalk -- back to the stair's line, and along it the landing's width to where the stair goes down.
				const FVector2D Plan = FVector2D(Middle) + Right * (Side * (Index == -2 ? Spec.StreetHalfWidth + TopBehind : Behind));
				Stair.Points.Emplace(Plan, Middle.Z + Spec.Kerb - (Spec.Depth + Spec.Kerb) * FMath::Max(Index, 0) / Treads);
				bClear &= Inside(Plan);
				for (int32 Other = 0; bClear && Other < Spec.Others.Num(); ++Other)
				{
					const double HalfWidth = Spec.OtherHalfWidths.IsValidIndex(Other) ? Spec.OtherHalfWidths[Other] : 0.0;
					bClear &= DistanceToLine(Spec.Others[Other], Plan) > HalfWidth + Clear + Spec.StairWidth * 0.5;
				}
			}
			// Then across, under the sidewalk and the street, to the way's middle.
			Stair.Points.Add(Walked.At(Top + Landing + Run, Ignored) + Down);
			++Count;
			if (bClear)
			{
				OutLines.Add(MoveTemp(Stair));
				++Kept;
			}
		}
		return true;
	}
}
