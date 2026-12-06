// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityMegastructures.h"

#include "Algo/Reverse.h"
#include "DreamCityGeometry.h"
#include "DreamCityRandom.h"
#include "DreamCityWalkedLine.h"
#include "Hash/xxhash.h"

namespace DreamCityMegastructuresPrivate
{
	/** How many times a tower draws its place before it is left out. */
	constexpr int32 Draws = 200;

	/** How far a stair keeps from another street's line, and the streets an edge fronts, how far its street line may lie
	 *  from the edge and how square it runs to it: the cosine of 20 degrees, cm. */
	constexpr double Clear = 300.0;
	constexpr double LineSlack = 200.0;
	constexpr double Along = 0.94;

	/** How far apart a stair's treads are laid along it, cm. */
	constexpr double StairStep = 200.0;

	double DistanceToRing(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			double T = 0.0;
			Nearest = FMath::Min(Nearest, DreamCityGeometry::DistanceToSegment(Point, Ring[Index], Ring[(Index + 1) % Ring.Num()], T));
		}
		return Nearest;
	}
}

namespace DreamCity
{
	bool MakeMegastructure(const FDreamCityMegastructureSpec& Spec, FDreamCityMegastructurePlan& OutPlan, FString& OutError)
	{
		using namespace DreamCityMegastructuresPrivate;
		OutPlan = FDreamCityMegastructurePlan();
		TArray<FVector2D> Ring = Spec.Footprint;
		if (Ring.Num() < 3 || FMath::Abs(DreamCityGeometry::SignedArea(Ring)) < 1.0)
		{
			OutError = TEXT("its footprint has no area");
			return false;
		}
		if (DreamCityGeometry::SignedArea(Ring) < 0.0)
		{
			Algo::Reverse(Ring);
		}
		const int32 Count = Ring.Num();

		// The towers, square to its longest edge.
		int32 Longest = 0;
		for (int32 Edge = 1; Edge < Count; ++Edge)
		{
			if (FVector2D::DistSquared(Ring[Edge], Ring[(Edge + 1) % Count]) > FVector2D::DistSquared(Ring[Longest], Ring[(Longest + 1) % Count]))
			{
				Longest = Edge;
			}
		}
		const FVector2D Way = (Ring[(Longest + 1) % Count] - Ring[Longest]).GetSafeNormal();
		const FVector2D Side(-Way.Y, Way.X);
		const FBox2D Box(Ring);
		FDreamCityRandom Random(Spec.Seed);
		TArray<TPair<FVector2D, double>> Placed;
		for (int32 Tower = 0; Tower < Spec.Towers; ++Tower)
		{
			const double Size = Random.Range(Spec.MinSize, FMath::Max(Spec.MinSize, Spec.MaxSize) + KINDA_SMALL_NUMBER);
			const double Half = Size * 0.5;
			for (int32 Draw = 0; Draw < Draws; ++Draw)
			{
				const FVector2D Middle(Random.Range(Box.Min.X, Box.Max.X), Random.Range(Box.Min.Y, Box.Max.Y));
				bool bFits = true;
				for (const FVector2D& Offset : { FVector2D(-1, -1), FVector2D(1, -1), FVector2D(1, 1), FVector2D(-1, 1), FVector2D(0, -1), FVector2D(1, 0), FVector2D(0, 1), FVector2D(-1, 0) })
				{
					const FVector2D Point = Middle + Way * (Offset.X * Half) + Side * (Offset.Y * Half);
					bFits = bFits && DreamCityGeometry::PointInRing(Point, Ring) && DistanceToRing(Point, Ring) >= Spec.Inset;
				}
				for (const TPair<FVector2D, double>& Other : Placed)
				{
					// Apart by half the larger's width, whichever way they stand from each other.
					const FVector2D Between = Middle - Other.Key;
					const double Gap = FMath::Max(FMath::Abs(FVector2D::DotProduct(Between, Way)), FMath::Abs(FVector2D::DotProduct(Between, Side))) - Half - Other.Value * 0.5;
					bFits = bFits && Gap >= FMath::Max(Half, Other.Value * 0.5);
				}
				if (!bFits)
				{
					continue;
				}
				Placed.Emplace(Middle, Size);
				OutPlan.Towers.Add({ Middle - Way * Half - Side * Half, Middle + Way * Half - Side * Half, Middle + Way * Half + Side * Half, Middle - Way * Half + Side * Half });
				break;
			}
		}

		MakeMegastructureStairs(Spec, OutPlan.Stairs);
		return true;
	}

	FGuid MegastructureStairSource(const FStringView Name, const int32 Index)
	{
		const FString Text = FString::Printf(TEXT("%.*s/stair/%d"), Name.Len(), Name.GetData(), Index);
		const FTCHARToUTF8 Utf8(*Text, Text.Len());
		const FXxHash128 Hash = FXxHash128::HashBuffer(Utf8.Get(), Utf8.Length());
		return FGuid(static_cast<uint32>(Hash.HashHigh >> 32), static_cast<uint32>(Hash.HashHigh), static_cast<uint32>(Hash.HashLow >> 32), static_cast<uint32>(Hash.HashLow));
	}

	void MakeMegastructureStairs(const FDreamCityMegastructureSpec& Spec, TArray<TArray<FVector>>& OutStairs, TArray<FString>* OutWhyNone)
	{
		using namespace DreamCityMegastructuresPrivate;
		OutStairs.Reset();
		TArray<FVector2D> Ring = Spec.Footprint;
		if (Spec.StairWidth <= 0.0 || Ring.Num() < 3 || FMath::Abs(DreamCityGeometry::SignedArea(Ring)) < 1.0)
		{
			return;
		}
		if (DreamCityGeometry::SignedArea(Ring) < 0.0)
		{
			Algo::Reverse(Ring);
		}
		const int32 Count = Ring.Num();
		const double Roof = Spec.BaseZ + Spec.Podium;
		const double Run = Spec.Podium * Spec.StairRun;
		TArray<FString> Why;
		for (int32 Edge = 0; Edge < Count; ++Edge)
		{
			const FVector2D A = Ring[Edge];
			const FVector2D B = Ring[(Edge + 1) % Count];
			const double Length = FVector2D::Distance(A, B);
			if (Length < Run + MegastructureLanding)
			{
				continue;
			}
			const FVector2D Forward = (B - A) / Length;
			// The footprint winds with its inside on the left of each edge: out is on its right.
			const FVector2D Out(Forward.Y, -Forward.X);
			const FVector2D Middle = (A + B) * 0.5;
			int32 Street = INDEX_NONE;
			double StreetZ = 0.0;
			// The street outside it whose line comes nearest the edge, for what is said where it fronts none.
			int32 Nearest = INDEX_NONE;
			double NearestOff = TNumericLimits<double>::Max();
			double NearestAngle = 0.0;
			for (int32 Index = 0; Index < Spec.Streets.Num() && Street == INDEX_NONE; ++Index)
			{
				const TArray<FVector>& Line = Spec.Streets[Index];
				const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Middle, Line, false);
				if (Hit.Segment == INDEX_NONE || !Line.IsValidIndex(Hit.Segment + 1))
				{
					continue;
				}
				const FVector Closest = DreamCityGeometry::PointAtParam(Line, false, Hit.Param());
				const FVector2D Running = FVector2D(Line[Hit.Segment + 1] - Line[Hit.Segment]).GetSafeNormal();
				const double StreetLine = Spec.HalfWidths.IsValidIndex(Index) && Spec.Sidewalks.IsValidIndex(Index) ? Spec.HalfWidths[Index] + Spec.Sidewalks[Index] : 0.0;
				const double Sidewalk = Spec.Sidewalks.IsValidIndex(Index) ? Spec.Sidewalks[Index] : 0.0;
				const bool bOutside = FVector2D::DotProduct(FVector2D(Closest) - Middle, Out) > 0.0;
				if (bOutside && FMath::Abs(Hit.Distance - StreetLine) <= LineSlack && FMath::Abs(FVector2D::DotProduct(Running, Forward)) >= Along
					&& Spec.StairWidth + MegastructureStairGap <= Sidewalk + 1.0)
				{
					Street = Index;
					StreetZ = Closest.Z;
				}
				else if (bOutside && FMath::Abs(Hit.Distance - StreetLine) < NearestOff)
				{
					Nearest = Index;
					NearestOff = FMath::Abs(Hit.Distance - StreetLine);
					NearestAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Min(FMath::Abs(FVector2D::DotProduct(Running, Forward)), 1.0)));
				}
			}
			const FString Said = FString::Printf(TEXT("its edge from (%.1f m, %.1f m) to (%.1f m, %.1f m)"), A.X * 0.01, A.Y * 0.01, B.X * 0.01, B.Y * 0.01);
			if (Street == INDEX_NONE)
			{
				if (Nearest == INDEX_NONE)
				{
					Why.Add(FString::Printf(TEXT("%s has no street on its outside"), *Said));
				}
				else
				{
					const double Sidewalk = Spec.Sidewalks.IsValidIndex(Nearest) ? Spec.Sidewalks[Nearest] : 0.0;
					Why.Add(FString::Printf(TEXT("%s fronts no street: the nearest outside it has its street line %.1f m off the edge (%.0f m at most), runs %.0f degrees to it (%.0f at most), its sidewalk %.2f m for a stair that needs %.2f m"),
						*Said, NearestOff * 0.01, LineSlack * 0.01, NearestAngle, FMath::RadiansToDegrees(FMath::Acos(Along)), Sidewalk * 0.01, (Spec.StairWidth + MegastructureStairGap) * 0.01));
				}
				continue;
			}
			const double Off = MegastructureStairGap + Spec.StairWidth * 0.5;
			const int32 Treads = FMath::Max(1, FMath::CeilToInt32(Run / StairStep));
			int32 Tried = 0;
			int32 Kept = 0;
			for (double From = Spec.Entrances * 0.5; From + Run + MegastructureLanding <= Length; From += Spec.Entrances)
			{
				++Tried;
				TArray<FVector> Stair;
				for (int32 Index = 0; Index <= Treads; ++Index)
				{
					const double Rise = double(Index) / Treads;
					Stair.Add(FVector(A + Forward * (From + Run * Rise) + Out * Off, StreetZ + Spec.Kerb + (Roof - StreetZ - Spec.Kerb) * Rise));
				}
				Stair.Add(FVector(A + Forward * (From + Run) - Out * (MegastructureLanding - Off), Roof));
				bool bClear = true;
				for (int32 Other = 0; bClear && Other < Spec.Streets.Num(); ++Other)
				{
					if (Other == Street)
					{
						continue;
					}
					// A street a fill laid only where the stair runs near the ground, looked at every StairStep along it.
					const bool bLaid = Spec.Laid.IsValidIndex(Other) && Spec.Laid[Other];
					const double Reach = (Spec.HalfWidths.IsValidIndex(Other) ? Spec.HalfWidths[Other] : 0.0) + (Spec.Sidewalks.IsValidIndex(Other) ? Spec.Sidewalks[Other] : 0.0) + Clear
						+ (bLaid ? Spec.StairWidth * 0.5 : 0.0);
					for (int32 Index = 0; bClear && Index < Stair.Num(); ++Index)
					{
						const FVector& Point = Stair[Index];
						if (!bLaid)
						{
							bClear = DistanceToLine(Spec.Streets[Other], FVector2D(Point)) > Reach;
							continue;
						}
						const FVector& To = Stair.IsValidIndex(Index + 1) ? Stair[Index + 1] : Point;
						const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(FVector2D(Point), FVector2D(To)) / StairStep));
						for (int32 Step = 0; bClear && Step <= Steps; ++Step)
						{
							const FVector At = FMath::Lerp(Point, To, double(Step) / Steps);
							bClear = At.Z - StreetZ >= MegastructureLowStair || DistanceToLine(Spec.Streets[Other], FVector2D(At)) > Reach;
						}
					}
				}
				if (bClear)
				{
					OutStairs.Add(MoveTemp(Stair));
					++Kept;
				}
			}
			if (Kept == 0)
			{
				Why.Add(FString::Printf(TEXT("%s fronts a street, but %s"), *Said, Tried == 0 ? TEXT("is too short for a stair every Entrances along it")
					: *FString::Printf(TEXT("each of its %d stairs would come within %.0f m of another street's line"), Tried, Clear * 0.01)));
			}
		}
		if (OutWhyNone && OutStairs.IsEmpty())
		{
			*OutWhyNone = MoveTemp(Why);
		}
	}
}
