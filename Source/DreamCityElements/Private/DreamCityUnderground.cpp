// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityUnderground.h"

#include "DreamCityGeometry.h"
#include "DreamCityWalkedLine.h"

namespace DreamCityUndergroundPrivate
{
	/** How finely the street is walked to find where it lies inside the boundary, and a stair laid along it, cm. */
	constexpr double Step = 100.0;
	constexpr double StairStep = 200.0;

	/** How far a stair keeps from another street's line, cm. */
	constexpr double Clear = 300.0;

	/** How far behind the street line a stair's top stands, cm. */
	constexpr double TopBehind = 50.0;
}

namespace DreamCity
{
	using namespace DreamCityUndergroundPrivate;

	bool MakeUnderground(const TConstArrayView<FVector> Street, const FDreamCityUndergroundSpec& Spec, TArray<FDreamCityUndergroundLine>& OutLines, FString& OutError)
	{
		OutLines.Reset();
		const FDreamCityWalkedLine Walked(Street);
		if (Walked.Points.Num() < 2)
		{
			OutError = TEXT("its street has no length");
			return false;
		}
		const auto Inside = [&Spec](const FVector2D& Point)
		{
			return Spec.Boundary.Num() < 3 || DreamCityGeometry::PointInRing(Point, Spec.Boundary);
		};

		// The longest stretch of the street inside the boundary, less the insets, within the stretch it keeps to.
		double BestFrom = 0.0;
		double BestTo = 0.0;
		Walked.LongestInside(Spec.Boundary, Step, BestFrom, BestTo);
		const double From = FMath::Max(BestFrom + Spec.Inset, Spec.AlongFrom);
		const double To = FMath::Min(BestTo - Spec.Inset, Spec.AlongTo);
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
		for (const FVector& Point : Walked.Between(From, To))
		{
			Way.Points.Add(Point + Down);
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
