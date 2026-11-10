// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRoundabouts.h"

#include "Algo/Reverse.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityStreets.h"
#include "Hash/xxhash.h"

namespace DreamCityRoundaboutsPrivate
{
	using namespace DreamCity;

	FGuid GuidOf(const FString& Text)
	{
		const FTCHARToUTF8 Utf8(*Text);
		const FXxHash128 Hash = FXxHash128::HashBuffer(Utf8.Get(), Utf8.Length());
		return FGuid(static_cast<uint32>(Hash.HashHigh >> 32), static_cast<uint32>(Hash.HashHigh), static_cast<uint32>(Hash.HashLow >> 32), static_cast<uint32>(Hash.HashLow));
	}

	bool IsGroundRoad(const FDreamCityRoad& Road)
	{
		return Road.Kind == EDreamCityRoadKind::Road && Road.Layer == 0 && Road.Points.Num() >= 2;
	}

	/** A road's segments, the closing one too where it is closed: from point Index to point Index + 1, round. */
	int32 NumSegments(const FDreamCityRoad& Road)
	{
		return Road.bClosed ? Road.Points.Num() : Road.Points.Num() - 1;
	}

	const FVector& PointOf(const FDreamCityRoad& Road, const int32 Index)
	{
		return Road.Points[Index % Road.Points.Num()];
	}

	double DistanceToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		return FVector2D::Distance(Point, FMath::ClosestPointOnSegment2D(Point, A, B));
	}

	/** Where segments AB and CD cross in plan, as a share along AB; false where they do not. */
	bool Cross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D, double& OutT)
	{
		const FVector2D R = B - A;
		const FVector2D S = D - C;
		const double Denominator = FVector2D::CrossProduct(R, S);
		if (FMath::Abs(Denominator) < UE_DOUBLE_SMALL_NUMBER)
		{
			return false;
		}
		const double T = FVector2D::CrossProduct(C - A, S) / Denominator;
		const double U = FVector2D::CrossProduct(C - A, R) / Denominator;
		if (T < 0.0 || T > 1.0 || U < 0.0 || U > 1.0)
		{
			return false;
		}
		OutT = T;
		return true;
	}

	/** Where the roads on the ground meet nearest At, within RoundaboutReach: where two cross, or where one ends on another,
	 *  within Tolerance of it. */
	bool FindMiddle(const TArray<FDreamCityRoad>& Roads, const FVector2D& At, const double Tolerance, FVector& OutMiddle)
	{
		struct FSegment
		{
			int32 Road = INDEX_NONE;
			FVector A = FVector::ZeroVector;
			FVector B = FVector::ZeroVector;
		};
		TArray<FSegment> Near;
		for (int32 Index = 0; Index < Roads.Num(); ++Index)
		{
			const FDreamCityRoad& Road = Roads[Index];
			for (int32 Segment = 0; IsGroundRoad(Road) && Segment < NumSegments(Road); ++Segment)
			{
				const FVector& A = PointOf(Road, Segment);
				const FVector& B = PointOf(Road, Segment + 1);
				if (DistanceToSegment(At, FVector2D(A), FVector2D(B)) <= RoundaboutReach + Tolerance)
				{
					Near.Add({ Index, A, B });
				}
			}
		}
		bool bFound = false;
		double Best = RoundaboutReach;
		const auto Consider = [&](const FVector& Point)
		{
			const double Distance = FVector2D::Distance(FVector2D(Point), At);
			if (Distance < Best)
			{
				Best = Distance;
				OutMiddle = Point;
				bFound = true;
			}
		};
		for (int32 First = 0; First < Near.Num(); ++First)
		{
			for (int32 Second = First + 1; Second < Near.Num(); ++Second)
			{
				double T = 0.0;
				if (Near[First].Road != Near[Second].Road && Cross(FVector2D(Near[First].A), FVector2D(Near[First].B), FVector2D(Near[Second].A), FVector2D(Near[Second].B), T))
				{
					Consider(FMath::Lerp(Near[First].A, Near[First].B, T));
				}
			}
		}
		for (int32 Index = 0; Index < Roads.Num(); ++Index)
		{
			const FDreamCityRoad& Road = Roads[Index];
			if (!IsGroundRoad(Road) || Road.bClosed)
			{
				continue;
			}
			for (const FVector& End : { Road.Points[0], Road.Points.Last() })
			{
				const FSegment* On = Near.FindByPredicate([&](const FSegment& Other)
				{
					return Other.Road != Index && DistanceToSegment(FVector2D(End), FVector2D(Other.A), FVector2D(Other.B)) <= Tolerance;
				});
				if (On)
				{
					Consider(End);
				}
			}
		}
		return bFound;
	}

	/** What of a road lies outside a circle: its runs, each its points in order from the road's start or where it leaves the
	 *  circle to its end or where it comes into it; whether any of it lies inside; and whether each stretch inside comes
	 *  within Meet of the circle's middle. */
	struct FCut
	{
		TArray<TArray<FVector>> Outside;
		bool bInside = false;
		bool bMeets = true;
	};

	FCut CutRoad(const FDreamCityRoad& Road, const FVector2D& Middle, const double Radius, const double Meet)
	{
		FCut Out;
		const int32 NumPoints = Road.Points.Num();
		const auto IsInside = [&Middle, Radius](const FVector& Point) { return FVector2D::DistSquared(FVector2D(Point), Middle) < Radius * Radius; };
		// A closed road is walked from a point of it outside, so that no stretch inside runs round past its start.
		int32 Start = 0;
		if (Road.bClosed)
		{
			Start = INDEX_NONE;
			for (int32 Index = 0; Index < NumPoints && Start == INDEX_NONE; ++Index)
			{
				Start = IsInside(Road.Points[Index]) ? INDEX_NONE : Index;
			}
			if (Start == INDEX_NONE)
			{
				Out.bInside = true;
				Out.bMeets = false;
				return Out;
			}
		}
		const int32 NumSegs = NumSegments(Road);
		bool bIn = IsInside(PointOf(Road, Start));
		double Nearest = bIn ? FVector2D::Distance(FVector2D(PointOf(Road, Start)), Middle) : TNumericLimits<double>::Max();
		Out.bInside = bIn;
		TArray<FVector> Run;
		if (!bIn)
		{
			Run.Add(PointOf(Road, Start));
		}
		for (int32 Step = 0; Step < NumSegs; ++Step)
		{
			const FVector A = PointOf(Road, Start + Step);
			const FVector B = PointOf(Road, Start + Step + 1);
			// Where it crosses the circle along it: |A + t (B - A) - Middle| = Radius, in plan.
			const FVector2D Along(B - A);
			const FVector2D From = FVector2D(A) - Middle;
			const double QA = Along.SizeSquared();
			const double QB = 2.0 * FVector2D::DotProduct(From, Along);
			const double QC = From.SizeSquared() - Radius * Radius;
			TArray<double, TInlineAllocator<2>> Crossings;
			const double Discriminant = QB * QB - 4.0 * QA * QC;
			if (QA > UE_DOUBLE_SMALL_NUMBER && Discriminant >= 0.0)
			{
				const double Root = FMath::Sqrt(Discriminant);
				for (const double T : { (-QB - Root) / (2.0 * QA), (-QB + Root) / (2.0 * QA) })
				{
					if (T > 0.0 && T <= 1.0)
					{
						Crossings.Add(T);
					}
				}
			}
			FVector Was = A;
			for (const double T : Crossings)
			{
				const FVector Point = FMath::Lerp(A, B, T);
				if (bIn)
				{
					// Out of the circle: the stretch inside is done.
					Nearest = FMath::Min(Nearest, DistanceToSegment(Middle, FVector2D(Was), FVector2D(Point)));
					Out.bMeets &= Nearest <= Meet;
					Run = { Point };
				}
				else
				{
					// Into it: the run outside ends here.
					Run.Add(Point);
					Out.Outside.Add(MoveTemp(Run));
					Run.Reset();
					Nearest = TNumericLimits<double>::Max();
					Out.bInside = true;
				}
				bIn = !bIn;
				Was = Point;
			}
			if (bIn)
			{
				Nearest = FMath::Min(Nearest, DistanceToSegment(Middle, FVector2D(Was), FVector2D(B)));
			}
			else
			{
				Run.Add(B);
			}
		}
		if (bIn)
		{
			Out.bMeets &= Nearest <= Meet;
		}
		else if (Run.Num() >= 2)
		{
			Out.Outside.Add(MoveTemp(Run));
		}
		// Round a closed road, its first run and its last are one, through its start.
		if (Road.bClosed && Out.bInside && Out.Outside.Num() >= 2)
		{
			TArray<FVector> Through = Out.Outside.Pop();
			Through.Append(Out.Outside[0].GetData() + 1, Out.Outside[0].Num() - 1);
			Out.Outside[0] = MoveTemp(Through);
		}
		return Out;
	}

	FDreamCityDiagnostic Said(const FDreamCityRoundaboutDefinition& Roundabout, const FString& Why)
	{
		FDreamCityDiagnostic Diagnostic;
		Diagnostic.Code = TEXT("DCT5505");
		Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
		Diagnostic.Line = Roundabout.Position.Line;
		Diagnostic.Column = Roundabout.Position.Column;
		Diagnostic.Message = FString::Printf(TEXT("roundabout %s %s, and is left out"), *Roundabout.Name.ToString(), *Why);
		return Diagnostic;
	}
}

namespace DreamCity
{
	FGuid RoundaboutSource(const FName Roundabout)
	{
		return DreamCityRoundaboutsPrivate::GuidOf(FString::Printf(TEXT("roundabout/%s"), *Roundabout.ToString()));
	}

	FGuid RoundaboutPieceSource(const FGuid& Source, const FName Roundabout, const int32 Piece)
	{
		return DreamCityRoundaboutsPrivate::GuidOf(FString::Printf(TEXT("%s/roundabout/%s/%d"), *Source.ToString(EGuidFormats::Digits), *Roundabout.ToString(), Piece));
	}

	FDreamCityRoundaboutsResult LayRoundabouts(TArray<FDreamCityRoad>& Roads, const TConstArrayView<FDreamCityRoundaboutDefinition> Roundabouts,
		const TConstArrayView<FDreamCityRoadClass> Classes, const bool bKeepRight, const double Tolerance)
	{
		using namespace DreamCityRoundaboutsPrivate;
		FDreamCityRoundaboutsResult Result;
		const auto ClassOf = [&Classes](const FName Name) { return Classes.FindByPredicate([Name](const FDreamCityRoadClass& Class) { return Class.Name == Name; }); };
		const double Meet = FMath::Max(Tolerance, 1.0);
		for (const FDreamCityRoundaboutDefinition& Roundabout : Roundabouts)
		{
			FVector Middle = FVector::ZeroVector;
			if (!FindMiddle(Roads, Roundabout.At, Tolerance, Middle))
			{
				Result.Diagnostics.Add(Said(Roundabout, FString::Printf(TEXT("finds no junction of roads on the ground within %.0f m of (%.0f m, %.0f m)"),
					RoundaboutReach / 100.0, Roundabout.At.X / 100.0, Roundabout.At.Y / 100.0)));
				continue;
			}
			const FVector2D Centre(Middle);
			const double Radius = Roundabout.Radius;

			// Every road on the ground the circle takes in: each stretch of it inside must come to the middle.
			TArray<TPair<int32, FCut>> Cuts;
			FString Through;
			for (int32 Index = 0; Index < Roads.Num(); ++Index)
			{
				if (!IsGroundRoad(Roads[Index]))
				{
					continue;
				}
				FCut Cut = CutRoad(Roads[Index], Centre, Radius, Meet);
				if (!Cut.bInside)
				{
					continue;
				}
				if (!Cut.bMeets && Through.IsEmpty())
				{
					Through = Roads[Index].Class.ToString();
				}
				Cuts.Emplace(Index, MoveTemp(Cut));
			}
			if (!Through.IsEmpty())
			{
				Result.Diagnostics.Add(Said(Roundabout, FString::Printf(TEXT("has a road of class %s run through its ring away from its middle; draw it to the junction, or move the roundabout"),
					*Through)));
				continue;
			}

			// The ring's class: its own, or the most important of the roads that come into it.
			const FDreamCityRoadClass* Class = nullptr;
			if (!Roundabout.Class.IsNone())
			{
				Class = ClassOf(Roundabout.Class);
			}
			else
			{
				for (const TPair<int32, FCut>& Cut : Cuts)
				{
					const FDreamCityRoadClass* Each = ClassOf(Roads[Cut.Key].Class);
					Class = Each && (!Class || Each->Street.Rank > Class->Street.Rank) ? Each : Class;
				}
			}
			if (!Class)
			{
				Result.Diagnostics.Add(Said(Roundabout, FString::Printf(TEXT("has no class for its ring: the city declares no class %s"),
					Roundabout.Class.IsNone() ? TEXT("for the roads that come into it") : *Roundabout.Class.ToString())));
				continue;
			}
			const double Island = Radius - Class->Width * 0.5;
			if (Island < RoundaboutIslandLeast)
			{
				Result.Diagnostics.Add(Said(Roundabout, FString::Printf(TEXT("leaves its island %.1f m across inside its ring of class %s, %.0f m wide: make its Radius %.0f m or more"),
					FMath::Max(Island, 0.0) * 2.0 / 100.0, *Class->Name.ToString(), Class->Width / 100.0, FMath::CeilToDouble((Class->Width * 0.5 + RoundaboutIslandLeast) / 100.0))));
				continue;
			}

			// The roads cut back to the ring: each in its place, its pieces after it. Where one meets the ring, how far round it,
			// and its height there.
			TArray<TPair<double, double>> Meets;
			TArray<FDreamCityRoad> Laid;
			Laid.Reserve(Roads.Num() + Cuts.Num());
			int32 NextCut = 0;
			for (int32 Index = 0; Index < Roads.Num(); ++Index)
			{
				if (NextCut >= Cuts.Num() || Cuts[NextCut].Key != Index)
				{
					Laid.Add(MoveTemp(Roads[Index]));
					continue;
				}
				const FDreamCityRoad Whole = MoveTemp(Roads[Index]);
				const FCut& Cut = Cuts[NextCut++].Value;
				int32 Piece = 0;
				for (const TArray<FVector>& Run : Cut.Outside)
				{
					double Length = 0.0;
					for (int32 Point = 0; Point + 1 < Run.Num(); ++Point)
					{
						Length += FVector::Dist(Run[Point], Run[Point + 1]);
					}
					if (Length < 10.0)
					{
						continue;
					}
					FDreamCityRoad& Out = Laid.Add_GetRef(Whole);
					Out.Points = Run;
					Out.bClosed = false;
					if (Piece > 0)
					{
						Out.Source = RoundaboutPieceSource(Whole.Source, Roundabout.Name, Piece);
						Result.Pieces.Emplace(Out.Source, Whole.Source);
					}
					++Piece;
					for (const FVector& End : { Run[0], Run.Last() })
					{
						const FVector2D Off = FVector2D(End) - Centre;
						if (FMath::Abs(Off.Size() - Radius) < 1.0)
						{
							Meets.Emplace(FMath::Atan2(Off.Y, Off.X), End.Z);
						}
					}
				}
			}
			Roads = MoveTemp(Laid);
			Meets.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });

			// The ring: a point every RoundaboutStep at most, and one where each road meets it, its heights running evenly
			// round between theirs; the way its traffic runs, the island on the side away from the kerb.
			const int32 Even = FMath::Max(12, FMath::CeilToInt32(UE_DOUBLE_TWO_PI * Radius / RoundaboutStep));
			const double Clear = RoundaboutStep / 3.0 / Radius;
			TArray<double> Angles;
			for (int32 Point = 0; Point < Even; ++Point)
			{
				const double Angle = -UE_DOUBLE_PI + UE_DOUBLE_TWO_PI * Point / Even;
				const bool bNearMeet = Meets.ContainsByPredicate([Angle, Clear](const TPair<double, double>& At)
				{
					return FMath::Abs(FMath::FindDeltaAngleRadians(Angle, At.Key)) < Clear;
				});
				if (!bNearMeet)
				{
					Angles.Add(Angle);
				}
			}
			for (const TPair<double, double>& At : Meets)
			{
				Angles.Add(At.Key);
			}
			Angles.Sort();
			if (bKeepRight)
			{
				Algo::Reverse(Angles);
			}
			const auto HeightAt = [&Meets, &Middle](const double Angle)
			{
				if (Meets.IsEmpty())
				{
					return Middle.Z;
				}
				// The meets either side of Angle, round the circle.
				int32 After = Meets.IndexOfByPredicate([Angle](const TPair<double, double>& At) { return At.Key >= Angle; });
				After = After == INDEX_NONE ? 0 : After;
				const int32 Before = (After + Meets.Num() - 1) % Meets.Num();
				const double Span = FMath::Fmod(Meets[After].Key - Meets[Before].Key + 2.0 * UE_DOUBLE_TWO_PI, UE_DOUBLE_TWO_PI);
				const double Past = FMath::Fmod(Angle - Meets[Before].Key + 2.0 * UE_DOUBLE_TWO_PI, UE_DOUBLE_TWO_PI);
				return Span < UE_DOUBLE_SMALL_NUMBER ? Meets[Before].Value : FMath::Lerp(Meets[Before].Value, Meets[After].Value, Past / Span);
			};
			FDreamCityRoad& Ring = Roads.AddDefaulted_GetRef();
			Ring.Source = RoundaboutSource(Roundabout.Name);
			Ring.Class = Class->Name;
			Ring.Width = Class->Width;
			Ring.Sidewalk = Class->Sidewalk;
			Ring.ForwardLanes = FMath::Max(1, Class->Street.ForwardLanes + Class->Street.BackwardLanes);
			Ring.BackwardLanes = 0;
			Ring.Median = 0.0;
			Ring.Layer = 0;
			Ring.Kind = EDreamCityRoadKind::Road;
			Ring.bClosed = true;
			Ring.bRoundabout = true;
			for (const double Angle : Angles)
			{
				const TPair<double, double>* Exact = Meets.FindByPredicate([Angle](const TPair<double, double>& At) { return At.Key == Angle; });
				Ring.Points.Emplace(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius, Exact ? Exact->Value : HeightAt(Angle));
			}
			// A road that met it exactly there met it at the point it came to; the ring keeps that point as it was.
			for (FVector& Point : Ring.Points)
			{
				for (const FDreamCityRoad& Road : Roads)
				{
					if (&Road == &Ring || !IsGroundRoad(Road) || Road.bClosed)
					{
						continue;
					}
					for (const FVector& End : { Road.Points[0], Road.Points.Last() })
					{
						if (FVector2D::Distance(FVector2D(End), FVector2D(Point)) < 1.0)
						{
							Point = End;
						}
					}
				}
			}

			// The island: a landmark inside the ring's kerb.
			FDreamCityLandmark& Landmark = Result.Islands.AddDefaulted_GetRef();
			Landmark.Name = FName(FString::Printf(TEXT("island %s"), *Roundabout.Name.ToString()));
			Landmark.BaseZ = Middle.Z;
			Landmark.bIsland = true;
			Landmark.Grammars = Roundabout.Island;
			Landmark.Position = Roundabout.Position;
			Landmark.GrammarPosition = Roundabout.IslandPosition;
			const double Edge = Island - RoundaboutIslandGap;
			const int32 Corners = FMath::Max(24, FMath::CeilToInt32(UE_DOUBLE_TWO_PI * Edge / RoundaboutStep));
			for (int32 Corner = 0; Corner < Corners; ++Corner)
			{
				const double Angle = UE_DOUBLE_TWO_PI * Corner / Corners;
				Landmark.Footprint.Add(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Edge);
			}
		}
		return Result;
	}
}
