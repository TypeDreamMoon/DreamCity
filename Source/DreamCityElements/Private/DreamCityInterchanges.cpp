// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityInterchanges.h"

namespace DreamCityInterchangesPrivate
{
	/** How far the road over has to pass above the road under, cm. */
	constexpr double LeastClearance = 500.0;

	/** A cubic's control arms for a quarter circle, as a share of its radius. */
	constexpr double QuarterArm = 0.5523;

	/** Where a ramp leaves or joins, it turns this much off the road's way: a tangent of about 15 degrees. */
	constexpr double Lean = 0.27;

	/** A loop leaves its road and joins the other along a straight this far off their ways, radians: a taper, under the 30
	 *  degrees a junction takes a ramp along a freeway at as one (FDreamCityJunctionInput::AcuteAngle). */
	constexpr double LoopAngle = UE_DOUBLE_PI * 25.0 / 180.0;

	/** How far a loop's deck keeps from either road's, and an outer ramp's from a loop's, cm. */
	constexpr double LoopGap = 200.0;

	/** How near the crossing an outer ramp passes, its middle, as a share of how far from it it leaves and joins its roads:
	 *  the cubic of a quarter circle leaning in at Lean at both ends, about half. */
	constexpr double OuterNearest = 0.5;

	/** A stack's flyover's control arms, as a share of its Reach: as long, so it sweeps through the middle of the crossing, a
	 *  few tens of metres from it. How far its outer ramps reach unless told, likewise: further out than the flyovers, round
	 *  the outside of them. */
	constexpr double FlyoverArm = 1.0;
	constexpr double StackOuter = 1.25;

	/** How far from either end of a ramp a crossing is where it meets a road, not a crossing: its nose, cm. */
	constexpr double EndSkip = 100.0;

	/** How much more than LeastClearance a ramp keeps from what it passes over or under, for the vertical curves the road is
	 *  built round to round off, cm. */
	constexpr double ClearanceMargin = 50.0;

	/** A trumpet's loop's least radius, cm: where the stem ends nearer the through road than leaves room for this, it is said. */
	constexpr double LeastTrumpetLoop = 2000.0;

	/** How far a trumpet's loop and the ramp round it run straight from the stem's end before they turn, beyond the stem's
	 *  half width and the two ramps', cm: the room the junction where the stem splits takes. */
	constexpr double SplitRun = 1000.0;

	/** How far a trumpet's ramp round its loop keeps off the loop's deck, cm. */
	constexpr double RoundGap = 1500.0;

	/** Where two lines cross in plan, each a polyline with how far along it each point lies: how far along each, away from
	 *  both ends of both. */
	void CrossingsOf(const TArray<FVector2D>& A, const TArray<double>& RunA, const TArray<FVector2D>& B, const TArray<double>& RunB, TArray<TPair<double, double>>& Out)
	{
		const double LengthA = RunA.Last();
		const double LengthB = RunB.Last();
		for (int32 I = 0; I + 1 < A.Num(); ++I)
		{
			const FVector2D R = A[I + 1] - A[I];
			for (int32 J = 0; J + 1 < B.Num(); ++J)
			{
				const FVector2D S = B[J + 1] - B[J];
				const double Den = FVector2D::CrossProduct(R, S);
				if (FMath::Abs(Den) < UE_SMALL_NUMBER)
				{
					continue;
				}
				const double T = FVector2D::CrossProduct(B[J] - A[I], S) / Den;
				const double U = FVector2D::CrossProduct(B[J] - A[I], R) / Den;
				if (T < 0.0 || T > 1.0 || U < 0.0 || U > 1.0)
				{
					continue;
				}
				const double AlongA = FMath::Lerp(RunA[I], RunA[I + 1], T);
				const double AlongB = FMath::Lerp(RunB[J], RunB[J + 1], U);
				if (AlongA > EndSkip && AlongA < LengthA - EndSkip && AlongB > EndSkip && AlongB < LengthB - EndSkip)
				{
					Out.Emplace(AlongA, AlongB);
				}
			}
		}
	}

	/**
	 * Where a straight leaves a road to touch a circle Along from the crossing along the road and Off from its line, of
	 * radius Radius, on the side the straight turns to: at LoopAngle, At from the crossing; or, where that would be nearer
	 * the crossing than Least, at Least, as steep as it then has to be.
	 */
	void TouchFrom(const double Along, const double Off, const double Radius, const double Least, double& OutAngle, double& OutAt)
	{
		OutAngle = LoopAngle;
		OutAt = Along - (Off * FMath::Cos(LoopAngle) - Radius) / FMath::Sin(LoopAngle);
		if (OutAt < Least)
		{
			// (Along - Least) sin a - Off cos a = -Radius.
			const double Run = Along - Least;
			OutAt = Least;
			OutAngle = FMath::Atan2(Off, Run) - FMath::Asin(FMath::Min(Radius / FMath::Sqrt(Run * Run + Off * Off), 1.0));
		}
	}

	/** Points on to To from where Points ends, at most Spacing apart. */
	void StraightTo(TArray<FVector2D>& Points, const FVector2D& To, const double Spacing)
	{
		const FVector2D From = Points.Last();
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(From, To) / FMath::Max(Spacing, 100.0)));
		for (int32 Step = 1; Step <= Steps; ++Step)
		{
			Points.Add(FMath::Lerp(From, To, double(Step) / Steps));
		}
	}

	/** Where on a line: a segment and how far along it. */
	struct FOnLine
	{
		int32 Segment = INDEX_NONE;
		double T = 0.0;
	};

	FVector PointOf(const TConstArrayView<FVector> Line, const FOnLine& At)
	{
		return FMath::Lerp(Line[At.Segment], Line[At.Segment + 1], At.T);
	}

	FVector2D TangentOf(const TConstArrayView<FVector> Line, const FOnLine& At)
	{
		return FVector2D(Line[At.Segment + 1] - Line[At.Segment]).GetSafeNormal();
	}

	/** The first place along A where A and B cross in plan. */
	bool FindCrossing(const TConstArrayView<FVector> A, const TConstArrayView<FVector> B, FOnLine& OutA, FOnLine& OutB)
	{
		for (int32 I = 0; I + 1 < A.Num(); ++I)
		{
			const FVector2D P(A[I]);
			const FVector2D R = FVector2D(A[I + 1]) - P;
			double BestT = TNumericLimits<double>::Max();
			FOnLine BestB;
			for (int32 J = 0; J + 1 < B.Num(); ++J)
			{
				const FVector2D Q(B[J]);
				const FVector2D S = FVector2D(B[J + 1]) - Q;
				const double Den = FVector2D::CrossProduct(R, S);
				if (FMath::Abs(Den) < UE_SMALL_NUMBER)
				{
					continue;
				}
				const double T = FVector2D::CrossProduct(Q - P, S) / Den;
				const double U = FVector2D::CrossProduct(Q - P, R) / Den;
				if (T >= 0.0 && T <= 1.0 && U >= 0.0 && U <= 1.0 && T < BestT)
				{
					BestT = T;
					BestB = { J, U };
				}
			}
			if (BestB.Segment != INDEX_NONE)
			{
				OutA = { I, BestT };
				OutB = BestB;
				return true;
			}
		}
		return false;
	}

	/** The place Distance along Line from From, in plan: forward when positive, back when negative. False past its ends. */
	bool Along(const TConstArrayView<FVector> Line, const FOnLine& From, double Distance, FOnLine& Out)
	{
		int32 Segment = From.Segment;
		double T = From.T;
		const auto LengthOf = [&Line](const int32 Index) { return FVector2D::Distance(FVector2D(Line[Index]), FVector2D(Line[Index + 1])); };
		if (Distance >= 0.0)
		{
			while (true)
			{
				const double Length = LengthOf(Segment);
				const double Left = (1.0 - T) * Length;
				if (Length > 0.0 && Distance <= Left)
				{
					Out = { Segment, T + Distance / Length };
					return true;
				}
				Distance -= Left;
				if (++Segment + 1 >= Line.Num())
				{
					return false;
				}
				T = 0.0;
			}
		}
		Distance = -Distance;
		while (true)
		{
			const double Length = LengthOf(Segment);
			const double Left = T * Length;
			if (Length > 0.0 && Distance <= Left)
			{
				Out = { Segment, T - Distance / Length };
				return true;
			}
			Distance -= Left;
			if (--Segment < 0)
			{
				return false;
			}
			T = 1.0;
		}
	}

	/** Cubic pieces, each three control points after the first point, laid as points at most Spacing apart. */
	TArray<FVector2D> Lay(const TArray<FVector2D>& Controls, const double Spacing)
	{
		TArray<FVector2D> Out;
		Out.Add(Controls[0]);
		for (int32 Start = 0; Start + 3 < Controls.Num(); Start += 3)
		{
			const FVector2D& P0 = Controls[Start];
			const FVector2D& P1 = Controls[Start + 1];
			const FVector2D& P2 = Controls[Start + 2];
			const FVector2D& P3 = Controls[Start + 3];
			const double Hull = FVector2D::Distance(P0, P1) + FVector2D::Distance(P1, P2) + FVector2D::Distance(P2, P3);
			const int32 Steps = FMath::Max(2, FMath::CeilToInt32(Hull / FMath::Max(Spacing, 100.0)));
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				const double U = double(Step) / Steps;
				const double V = 1.0 - U;
				Out.Add(P0 * (V * V * V) + P1 * (3.0 * V * V * U) + P2 * (3.0 * V * U * U) + P3 * (U * U * U));
			}
		}
		return Out;
	}

	/** A cubic's control arms from heading From to heading To, Chord apart: an arc's, of the turn between them. */
	double ArcArm(const FVector2D& From, const FVector2D& To, const double Chord)
	{
		const double Turn = FMath::Abs(FMath::Atan2(FVector2D::CrossProduct(From, To), FVector2D::DotProduct(From, To)));
		return Turn < 1e-3 ? Chord / 3.0 : Chord * (4.0 / 3.0) * FMath::Tan(Turn / 4.0) / (2.0 * FMath::Sin(Turn / 2.0));
	}

	/** On from where Controls ends to To in a straight line, as a cubic's controls. */
	void StraightOn(TArray<FVector2D>& Controls, const FVector2D& To)
	{
		const FVector2D From = Controls.Last();
		Controls.Append({ FMath::Lerp(From, To, 1.0 / 3.0), FMath::Lerp(From, To, 2.0 / 3.0), To });
	}

	/** How far along Line from At to its last point, Forward, or to its first. */
	double ToEnd(const TConstArrayView<FVector> Line, const FOnLine& At, const bool bForward)
	{
		const auto LengthOf = [&Line](const int32 Index) { return FVector2D::Distance(FVector2D(Line[Index]), FVector2D(Line[Index + 1])); };
		double Run = LengthOf(At.Segment) * (bForward ? 1.0 - At.T : At.T);
		for (int32 Index = bForward ? At.Segment + 1 : At.Segment - 1; bForward ? Index + 1 < Line.Num() : Index >= 0; Index += bForward ? 1 : -1)
		{
			Run += LengthOf(Index);
		}
		return Run;
	}
}

namespace DreamCityInterchangesPrivate
{
	/**
	 * Gives each planned ramp its heights: where in plan it crosses either road or another ramp away from their ends, the one
	 * running higher there by its natural line goes over, LeastClearance and a margin clear, never below Floor; each climbs no
	 * more steeply than Grade, and runs on its natural line elsewhere as far as that lets it. A ramp crossing nothing keeps its
	 * natural line to the bit. False where a ramp cannot be clear of all it crosses within its length.
	 */
	template <typename FPlannedType, typename FNatural>
	bool GiveHeights(TArray<FPlannedType>& Planned, const TConstArrayView<FVector> Over, const TConstArrayView<FVector> Under, const double Floor, const double Grade,
		const FNatural& NaturalOf, TArray<FDreamCityRampLine>& OutRamps, FString& OutError)
	{
		const double Clear = LeastClearance + ClearanceMargin;
		// The roads as lines in plan, how far along each point lies, and their heights.
		struct FDeck
		{
			TArray<FVector2D> Plan;
			TArray<double> Run;
			TArray<double> Z;
		};
		FDeck Decks[2];
		const TConstArrayView<FVector> Lines[2] = { Over, Under };
		for (int32 Deck = 0; Deck < 2; ++Deck)
		{
			for (const FVector& Point : Lines[Deck])
			{
				Decks[Deck].Run.Add(Decks[Deck].Plan.IsEmpty() ? 0.0 : Decks[Deck].Run.Last() + FVector2D::Distance(Decks[Deck].Plan.Last(), FVector2D(Point)));
				Decks[Deck].Plan.Add(FVector2D(Point));
				Decks[Deck].Z.Add(Point.Z);
			}
		}
		const auto DeckZ = [](const FDeck& Deck, const double At)
		{
			for (int32 Index = 0; Index + 1 < Deck.Run.Num(); ++Index)
			{
				if (At <= Deck.Run[Index + 1])
				{
					const double Span = Deck.Run[Index + 1] - Deck.Run[Index];
					return FMath::Lerp(Deck.Z[Index], Deck.Z[Index + 1], Span > 0.0 ? (At - Deck.Run[Index]) / Span : 0.0);
				}
			}
			return Deck.Z.Last();
		};

		// How high a ramp can be at a place climbing at Grade from its ends and to and from what it passes under, and how low
		// falling from them and from what it passes over, never below Floor.
		const auto Highest = [Grade](const FPlannedType& Ramp, const double At)
		{
			double Most = FMath::Min(Ramp.FromZ + Grade * At, Ramp.ToZ + Grade * (Ramp.Run.Last() - At));
			for (const TPair<double, double>& Bound : Ramp.Under)
			{
				Most = FMath::Min(Most, Bound.Value + Grade * FMath::Abs(At - Bound.Key));
			}
			return Most;
		};
		const auto Lowest = [Grade, Floor](const FPlannedType& Ramp, const double At)
		{
			double Least = FMath::Max3(Floor, Ramp.FromZ - Grade * At, Ramp.ToZ - Grade * (Ramp.Run.Last() - At));
			for (const TPair<double, double>& Bound : Ramp.Over)
			{
				Least = FMath::Max(Least, Bound.Value - Grade * FMath::Abs(At - Bound.Key));
			}
			return Least;
		};

		// What each passes over and under: over a road where it runs higher than it by its natural line, or where it cannot get
		// under it; then, of two ramps, the higher going over, unless only the other can, the gap between them as near the
		// middle of their natural heights as the roads they pass over and under let them climb to.
		TArray<TPair<double, double>> Crossings;
		for (FPlannedType& Ramp : Planned)
		{
			for (const FDeck& Deck : Decks)
			{
				Crossings.Reset();
				CrossingsOf(Ramp.Plan, Ramp.Run, Deck.Plan, Deck.Run, Crossings);
				for (const TPair<double, double>& Crossing : Crossings)
				{
					const double At = Crossing.Key;
					const double Height = DeckZ(Deck, Crossing.Value);
					const bool bCanOver = Highest(Ramp, At) >= Height + Clear;
					const bool bCanUnder = Lowest(Ramp, At) <= Height - Clear;
					const bool bOver = NaturalOf(Ramp, At) >= Height ? bCanOver || !bCanUnder : !bCanUnder && bCanOver;
					if (bOver)
					{
						Ramp.Over.Emplace(At, Height + Clear);
					}
					else
					{
						Ramp.Under.Emplace(At, Height - Clear);
					}
				}
			}
		}
		for (int32 First = 0; First < Planned.Num(); ++First)
		{
			FPlannedType& Ramp = Planned[First];
			for (int32 Second = First + 1; Second < Planned.Num(); ++Second)
			{
				FPlannedType& Other = Planned[Second];
				Crossings.Reset();
				CrossingsOf(Ramp.Plan, Ramp.Run, Other.Plan, Other.Run, Crossings);
				for (const TPair<double, double>& Crossing : Crossings)
				{
					const double Mine = NaturalOf(Ramp, Crossing.Key);
					const double Theirs = NaturalOf(Other, Crossing.Value);
					bool bMineOver = Mine >= Theirs;
					// The top of the gap under the one going over: no lower than the one under can fall, no higher than the one over can
					// climb, less the clearance.
					const auto Room = [&](const bool bOver, double& OutLeast, double& OutMost)
					{
						OutLeast = bOver ? Lowest(Other, Crossing.Value) : Lowest(Ramp, Crossing.Key);
						OutMost = (bOver ? Highest(Ramp, Crossing.Key) : Highest(Other, Crossing.Value)) - Clear;
					};
					double Least = 0.0;
					double Most = 0.0;
					Room(bMineOver, Least, Most);
					if (Least > Most)
					{
						double OtherLeast = 0.0;
						double OtherMost = 0.0;
						Room(!bMineOver, OtherLeast, OtherMost);
						if (OtherLeast <= OtherMost)
						{
							bMineOver = !bMineOver;
							Least = OtherLeast;
							Most = OtherMost;
						}
					}
					const double Low = FMath::Clamp((Mine + Theirs - Clear) * 0.5, Least, FMath::Max(Least, Most));
					(bMineOver ? Ramp : Other).Over.Emplace(bMineOver ? Crossing.Key : Crossing.Value, Low + Clear);
					(bMineOver ? Other : Ramp).Under.Emplace(bMineOver ? Crossing.Value : Crossing.Key, Low);
				}
			}
		}

		// Each ramp's heights, its crossings among its points: as near its natural line as climbing at Grade from its ends and to
		// and from what it passes over and under lets it.
		OutRamps.Reset();
		for (FPlannedType& Ramp : Planned)
		{
			FDreamCityRampLine& Line = OutRamps.AddDefaulted_GetRef();
			Line.Label = Ramp.Label;
			Line.bFromOver = Ramp.bFromOver;
			if (Ramp.Over.IsEmpty() && Ramp.Under.IsEmpty())
			{
				for (int32 Index = 0; Index < Ramp.Plan.Num(); ++Index)
				{
					Line.Points.Emplace(Ramp.Plan[Index], NaturalOf(Ramp, Ramp.Run[Index]));
				}
				continue;
			}
			TArray<double> Stations = Ramp.Run;
			for (const TArray<TPair<double, double>>* Bounds : { &Ramp.Over, &Ramp.Under })
			{
				for (const TPair<double, double>& Bound : *Bounds)
				{
					Stations.Add(Bound.Key);
				}
			}
			Stations.Sort();
			const double Length = Ramp.Run.Last();
			for (int32 Index = 0; Index < Stations.Num(); ++Index)
			{
				const double At = Stations[Index];
				if (Index > 0 && At - Stations[Index - 1] < 1.0 && Index + 1 < Stations.Num())
				{
					continue;
				}
				const double Up = Highest(Ramp, At);
				const double Down = Lowest(Ramp, At);
				if (Down > Up + 1.0)
				{
					OutError = FString::Printf(TEXT("ramp %s cannot pass %.0f m clear of what it crosses, climbing at %.0f%% at most: give the interchange more room"),
						*Ramp.Label, LeastClearance / 100.0, Grade * 100.0);
					OutRamps.Reset();
					return false;
				}
				// Where along its plan the station lies.
				int32 Segment = 0;
				while (Segment + 2 < Ramp.Run.Num() && Ramp.Run[Segment + 1] < At)
				{
					++Segment;
				}
				const double Span = Ramp.Run[Segment + 1] - Ramp.Run[Segment];
				const FVector2D Where = FMath::Lerp(Ramp.Plan[Segment], Ramp.Plan[Segment + 1], Span > 0.0 ? FMath::Clamp((At - Ramp.Run[Segment]) / Span, 0.0, 1.0) : 0.0);
				Line.Points.Emplace(Where, FMath::Clamp(NaturalOf(Ramp, At), Down, Up));
			}
		}
		return true;
	}
}

namespace DreamCity
{
	using namespace DreamCityInterchangesPrivate;

	bool MakeInterchange(const TConstArrayView<FVector> Over, const TConstArrayView<FVector> Under, const FDreamCityInterchangeSpec& Spec,
		TArray<FDreamCityRampLine>& OutRamps, FString& OutError)
	{
		OutRamps.Reset();
		FOnLine AtOver;
		FOnLine AtUnder;
		if (Over.Num() < 2 || Under.Num() < 2 || !FindCrossing(Over, Under, AtOver, AtUnder))
		{
			OutError = TEXT("the road over and the road under do not cross");
			return false;
		}
		const FVector OverAt = PointOf(Over, AtOver);
		const FVector UnderAt = PointOf(Under, AtUnder);
		if (OverAt.Z - UnderAt.Z < LeastClearance)
		{
			OutError = FString::Printf(TEXT("where they cross the road over runs %.1f m above the road under; it has to be 5 m above it at least"), (OverAt.Z - UnderAt.Z) / 100.0);
			return false;
		}

		// The kerb's side of a way: its right where traffic keeps right.
		const auto Kerb = [&Spec](const FVector2D& Way) { return Spec.bKeepRight ? FVector2D(-Way.Y, Way.X) : FVector2D(Way.Y, -Way.X); };

		struct FRoad
		{
			TConstArrayView<FVector> Line;
			FOnLine At;
			FVector2D Tangent;
			const TCHAR* Name;
		};
		const FRoad Roads[2] = { { Over, AtOver, TangentOf(Over, AtOver), TEXT("the road over") }, { Under, AtUnder, TangentOf(Under, AtUnder), TEXT("the road under") } };

		// The place Signed along a road from the crossing, and the road's way there as drawn.
		bool bFits = true;
		const auto On = [&](const FRoad& Road, const double Signed, FVector& OutPoint, FVector2D& OutTangent)
		{
			FOnLine Where;
			if (!Along(Road.Line, Road.At, Signed, Where))
			{
				if (bFits)
				{
					OutError = FString::Printf(TEXT("a ramp would leave or join %s %.0f m from where they cross, beyond its end"), Road.Name, FMath::Abs(Signed) / 100.0);
				}
				bFits = false;
				OutPoint = PointOf(Road.Line, Road.At);
				OutTangent = Road.Tangent;
				return;
			}
			OutPoint = PointOf(Road.Line, Where);
			OutTangent = TangentOf(Road.Line, Where);
		};

		// A ramp along a line in plan, climbing or falling between its ends' heights, easing in and out; a flyover's up to its
		// top and down again at Grade. Its heights are given once every ramp is planned: where it crosses a road or another, it
		// passes clear of it.
		struct FPlanned
		{
			FString Label;
			bool bFromOver = true;
			TArray<FVector2D> Plan;
			TArray<double> Run;
			double FromZ = 0.0;
			double ToZ = 0.0;
			double Top = TNumericLimits<double>::Lowest();
			/** Where along it it passes under something, and how high it may be there; and over, how high it has to be. */
			TArray<TPair<double, double>> Under;
			TArray<TPair<double, double>> Over;

			double Natural(const double At) const
			{
				const double Length = Run.Last();
				const double U = Length > 0.0 ? At / Length : 0.0;
				return FMath::Lerp(FromZ, ToZ, U * U * (3.0 - 2.0 * U));
			}
		};
		TArray<FPlanned> Planned;
		const auto Ramp = [&](const FString& Label, const bool bFromOver, const TArray<FVector2D>& Plan, const double FromZ, const double ToZ, const double Top)
		{
			FPlanned& Made = Planned.AddDefaulted_GetRef();
			Made.Label = Label;
			Made.bFromOver = bFromOver;
			Made.Plan = Plan;
			Made.FromZ = FromZ;
			Made.ToZ = ToZ;
			Made.Top = Top;
			Made.Run.Add(0.0);
			for (int32 Index = 1; Index < Plan.Num(); ++Index)
			{
				Made.Run.Add(Made.Run.Last() + FVector2D::Distance(Plan[Index - 1], Plan[Index]));
			}
		};
		constexpr double Eased = TNumericLimits<double>::Lowest();
		const double Grade = FMath::Max(Spec.Grade, 0.01);
		// How high a flyover's natural line runs at a place: up from its ends at Grade, as far as its top.
		const auto NaturalOf = [Grade](const FPlanned& Of, const double At)
		{
			if (Of.Top == TNumericLimits<double>::Lowest())
			{
				return Of.Natural(At);
			}
			return FMath::Max(Of.Natural(At), FMath::Min3(Of.FromZ + Grade * At, Of.Top, Of.ToZ + Grade * (Of.Run.Last() - At)));
		};

		const bool bDiamond = Spec.Type == EDreamCityInterchangeType::Diamond;
		const bool bStack = Spec.Type == EDreamCityInterchangeType::Stack;
		const bool bTrumpet = Spec.Type == EDreamCityInterchangeType::Trumpet;
		// A cloverleaf's loops reach as far from the crossing as their circles' centres, clear of both roads, and their
		// radius; its outer ramps pass round them, a ramp's width and a gap further out where they pass nearest.
		const double Loop = Spec.Radius;
		const double LoopReach = FMath::Sqrt(FMath::Square(Loop + Spec.RampHalfWidth + Spec.OverHalfWidth + LoopGap) + FMath::Square(Loop + Spec.RampHalfWidth + Spec.UnderHalfWidth + LoopGap)) + Loop;
		const double LeastOuter = (LoopReach + 2.0 * Spec.RampHalfWidth + LoopGap) / OuterNearest;
		const double Wide = Spec.Outer > 0.0 ? Spec.Outer : bStack ? StackOuter * Spec.Reach : FMath::Max(6.5 * Loop, LeastOuter);
		// A stack's flyovers climb over both roads, two tiers of them over one another.
		const double Highest = FMath::Max(OverAt.Z, UnderAt.Z);
		// A trumpet: the stem, the road ending nearer past the crossing, splits at its end into a loop and a ramp round it on
		// that side of the through road; on the other, each turns right onto the other by an outer ramp.
		if (bTrumpet)
		{
			double Nearest[2];
			bool bForward[2];
			for (int32 Which = 0; Which < 2; ++Which)
			{
				const double Back = ToEnd(Roads[Which].Line, Roads[Which].At, false);
				const double Forward = ToEnd(Roads[Which].Line, Roads[Which].At, true);
				bForward[Which] = Forward < Back;
				Nearest[Which] = FMath::Min(Back, Forward);
			}
			const int32 StemIndex = Nearest[0] < Nearest[1] ? 0 : 1;
			const bool bStemOver = StemIndex == 0;
			const FRoad& Stem = Roads[StemIndex];
			const FRoad& Through = Roads[1 - StemIndex];
			const TConstArrayView<FVector> StemLine = Stem.Line;
			const FVector End = bForward[StemIndex] ? StemLine.Last() : StemLine[0];
			const FVector2D Split(End);
			// Along the stem towards its end; from the crossing along the through road, the way whose kerb faces it.
			const FVector2D Into = (Split - FVector2D(bForward[StemIndex] ? StemLine[StemLine.Num() - 2] : StemLine[1])).GetSafeNormal();
			const double InSign = FVector2D::DotProduct(Into, Stem.Tangent) >= 0.0 ? 1.0 : -1.0;
			const FVector2D Origin(PointOf(Through.Line, Through.At));
			const double Sign = FVector2D::DotProduct(Split - Origin, Kerb(Through.Tangent)) >= 0.0 ? 1.0 : -1.0;
			const FVector2D U = Through.Tangent * Sign;
			const FVector2D N = Kerb(U);
			const double StemHalf = bStemOver ? Spec.OverHalfWidth : Spec.UnderHalfWidth;
			const double ThroughHalf = bStemOver ? Spec.UnderHalfWidth : Spec.OverHalfWidth;
			const double Past = FVector2D::DotProduct(Split - Origin, N);
			const auto WayName = [bStemOver](const bool bOfStem, const double Way)
			{
				return FString::Printf(TEXT("%s%s"), bOfStem == bStemOver ? TEXT("Over") : TEXT("Under"), Way > 0.0 ? TEXT("+") : TEXT("-"));
			};

			// The loop comes into the stem's end and the ramp round it leaves it LoopAngle either side of it, straight for the room
			// the junction there takes; the loop's circle, through where its straight starts, of its radius at most as keeps it
			// clear of the through road's deck.
			const FVector2D LoopIn = -Into * FMath::Cos(LoopAngle) - Kerb(-Into) * FMath::Sin(LoopAngle);
			const FVector2D RoundOut = Into * FMath::Cos(LoopAngle) + Kerb(Into) * FMath::Sin(LoopAngle);
			const double Straight = StemHalf + 2.0 * Spec.RampHalfWidth + LoopGap + SplitRun;
			const FVector2D LoopLast = Split - LoopIn * Straight;
			const FVector2D RoundFirst = Split + RoundOut * Straight;
			const double Clear = ThroughHalf + Spec.RampHalfWidth + LoopGap;
			const double Toward = FVector2D::DotProduct(Kerb(LoopIn), N);
			const double Radius = FMath::Min(Loop, (FVector2D::DotProduct(LoopLast - Origin, N) - Clear) / (1.0 - Toward));
			if (Radius < LeastTrumpetLoop)
			{
				const double Least = Past + Clear + LeastTrumpetLoop * (1.0 - Toward) - FVector2D::DotProduct(LoopLast - Origin, N);
				OutError = FString::Printf(TEXT("a trumpet's stem has to end %.0f m past the through road at least, for its loop to turn round clear of its deck; it ends %.0f m past it"),
					FMath::CeilToDouble(Least / 100.0), Past / 100.0);
				return false;
			}
			if (Past > Wide)
			{
				OutError = FString::Printf(TEXT("a trumpet's stem ends just past the through road, nearer than its outer ramps reach (%.0f m); it ends %.0f m past it"), Wide / 100.0, Past / 100.0);
				return false;
			}
			const FVector2D Centre = LoopLast + Kerb(LoopIn) * Radius;
			const FVector2D Outmost = Centre + U * Radius;
			const FVector2D Bottom = Centre + N * Radius;
			const double Wider = Radius + 2.0 * Spec.RampHalfWidth + RoundGap;
			const FVector2D RoundOutmost = Centre + U * Wider;
			const FVector2D RoundBottom = Centre + N * Wider;

			// The loop: off the through road past the stem's deck, out to its circle and round it, three quarters, into the
			// stem's end.
			const double Across = FMath::Max(FMath::Abs(FVector2D::CrossProduct(Through.Tangent, Stem.Tangent)), 0.5);
			FVector Leave;
			FVector2D LeaveTangent;
			On(Through, Sign * (StemHalf + Spec.RampHalfWidth + LoopGap) / Across, Leave, LeaveTangent);
			const FVector2D LeaveWay = LeaveTangent * Sign;
			const FVector2D Off = (LeaveWay + Kerb(LeaveWay) * Lean).GetSafeNormal();
			const FVector2D From(Leave);
			const double FirstArm = ArcArm(Off, N, FVector2D::Distance(From, Outmost));
			const double Quarter = QuarterArm * Radius;
			const double LastArm = ArcArm(-U, LoopIn, FVector2D::Distance(Bottom, LoopLast));
			TArray<FVector2D> LoopControls = { From, From + Off * FirstArm, Outmost - N * FirstArm, Outmost, Outmost + N * Quarter, Bottom + U * Quarter, Bottom,
				Bottom - U * LastArm, LoopLast - LoopIn * LastArm, LoopLast };
			StraightOn(LoopControls, Split);
			Ramp(WayName(false, Sign) + TEXT(".Left"), !bStemOver, Lay(LoopControls, Spec.Spacing), Leave.Z, End.Z, Eased);

			// The ramp round it: from the stem's end, round under the loop and up its far side, onto the through road beyond it.
			FVector Meet;
			FVector2D MeetTangent;
			On(Through, Sign * (FVector2D::DotProduct(RoundOutmost - Origin, U) + FVector2D::DotProduct(RoundOutmost - Origin, N)), Meet, MeetTangent);
			const FVector2D MeetWay = MeetTangent * Sign;
			const FVector2D Onto = (MeetWay - Kerb(MeetWay) * Lean).GetSafeNormal();
			const FVector2D To(Meet);
			const double RoundArm = ArcArm(RoundOut, U, FVector2D::Distance(RoundFirst, RoundBottom));
			const double WiderQuarter = QuarterArm * Wider;
			const double MergeArm = ArcArm(-N, Onto, FVector2D::Distance(RoundOutmost, To));
			TArray<FVector2D> RoundControls = { Split };
			StraightOn(RoundControls, RoundFirst);
			RoundControls.Append({ RoundFirst + RoundOut * RoundArm, RoundBottom - U * RoundArm, RoundBottom, RoundBottom + U * WiderQuarter, RoundOutmost + N * WiderQuarter,
				RoundOutmost, RoundOutmost - N * MergeArm, To - Onto * MergeArm, To });
			Ramp(WayName(true, InSign) + TEXT(".Left"), bStemOver, Lay(RoundControls, Spec.Spacing), End.Z, Meet.Z, Eased);

			// On the other side: off the through road's other way onto the stem going away from its end, and off the stem coming
			// in onto that way, each by an outer ramp.
			for (int32 Which = 0; Which < 2; ++Which)
			{
				const bool bOffThrough = Which == 0;
				FVector RightLeave;
				FVector2D RightLeaveTangent;
				FVector RightMeet;
				FVector2D RightMeetTangent;
				On(bOffThrough ? Through : Stem, bOffThrough ? Sign * Wide : -InSign * Wide, RightLeave, RightLeaveTangent);
				On(bOffThrough ? Stem : Through, bOffThrough ? -InSign * Wide : -Sign * Wide, RightMeet, RightMeetTangent);
				const FVector2D RightLeaveWay = RightLeaveTangent * (bOffThrough ? -Sign : InSign);
				const FVector2D RightMeetWay = RightMeetTangent * (bOffThrough ? -InSign : -Sign);
				const double Arm = QuarterArm * Wide;
				Ramp(WayName(!bOffThrough, bOffThrough ? -Sign : InSign) + TEXT(".Right"), bOffThrough != bStemOver,
					Lay({ FVector2D(RightLeave), FVector2D(RightLeave) + (RightLeaveWay + Kerb(RightLeaveWay) * Lean).GetSafeNormal() * Arm,
					FVector2D(RightMeet) - (RightMeetWay - Kerb(RightMeetWay) * Lean).GetSafeNormal() * Arm, FVector2D(RightMeet) }, Spec.Spacing), RightLeave.Z, RightMeet.Z, Eased);
			}
			if (!bFits)
			{
				OutRamps.Reset();
				return false;
			}
			return GiveHeights(Planned, Over, Under, FMath::Min(OverAt.Z, UnderAt.Z), Grade, NaturalOf, OutRamps, OutError);
		}
		if (!bDiamond && !bStack && Wide < LeastOuter)
		{
			OutError = FString::Printf(TEXT("outer ramps %.0f m out would run into the loops; Outer has to be %.0f m at least"), Wide / 100.0, FMath::CeilToDouble(LeastOuter / 100.0));
			return false;
		}
		// A stack's outer ramps leave before its flyovers do, far enough before to be a ramp's width and a gap off the road by
		// where they leave, leaning off it at Lean.
		const double LeastStackOuter = Spec.Reach + (2.0 * Spec.RampHalfWidth + LoopGap) / Lean;
		if (bStack && Wide < LeastStackOuter)
		{
			OutError = FString::Printf(TEXT("outer ramps %.0f m out would run into the flyovers; Outer has to be %.0f m at least"), Wide / 100.0, FMath::CeilToDouble(LeastStackOuter / 100.0));
			return false;
		}
		for (int32 Which = 0; Which < (bDiamond ? 1 : 2); ++Which)
		{
			const FRoad& X = Roads[Which];
			const FRoad& Y = Roads[1 - Which];
			for (const double Sign : { 1.0, -1.0 })
			{
				// Traffic along X one way, and the half of Y on its kerb's side.
				const FVector2D Way = X.Tangent * Sign;
				const double Side = FVector2D::DotProduct(Y.Tangent, Kerb(Way)) >= 0.0 ? 1.0 : -1.0;
				const FString Ways = FString::Printf(TEXT("%s%s"), Which == 0 ? TEXT("Over") : TEXT("Under"), Sign > 0.0 ? TEXT("+") : TEXT("-"));
				FVector Leave;
				FVector2D LeaveTangent;
				FVector Meet;
				FVector2D MeetTangent;
				if (bDiamond)
				{
					// Off before the crossing, down to the street; on from the same place, up to join it after.
					FVector Join;
					FVector2D JoinTangent;
					On(X, -Sign * Spec.Reach, Leave, LeaveTangent);
					On(Y, Side * Spec.Spread, Meet, MeetTangent);
					On(X, Sign * Spec.Reach, Join, JoinTangent);
					const FVector2D From(Leave);
					const FVector2D Terminal(Meet);
					const FVector2D To(Join);
					const FVector2D LeaveWay = LeaveTangent * Sign;
					const FVector2D JoinWay = JoinTangent * Sign;
					const double OffRun = FVector2D::Distance(From, Terminal);
					const double OnRun = FVector2D::Distance(Terminal, To);
					Ramp(Ways + TEXT(".Off"), true, Lay({ From, From + (LeaveWay + Kerb(LeaveWay) * Lean).GetSafeNormal() * (0.45 * OffRun), Terminal - Way * (0.4 * OffRun), Terminal },
						Spec.Spacing), Leave.Z, Meet.Z, Eased);
					Ramp(Ways + TEXT(".On"), false, Lay({ Terminal, Terminal + Way * (0.4 * OnRun), To - (JoinWay - Kerb(JoinWay) * Lean).GetSafeNormal() * (0.45 * OnRun), To },
						Spec.Spacing), Meet.Z, Join.Z, Eased);
					continue;
				}

				// Right: an outer ramp leaving before the crossing and joining Y on the far side of it, round the outside of the loop.
				{
					On(X, -Sign * Wide, Leave, LeaveTangent);
					On(Y, Side * Wide, Meet, MeetTangent);
					const FVector2D LeaveWay = LeaveTangent * Sign;
					const FVector2D MeetWay = MeetTangent * Side;
					const double Arm = QuarterArm * Wide;
					Ramp(Ways + TEXT(".Right"), Which == 0, Lay({ FVector2D(Leave), FVector2D(Leave) + (LeaveWay + Kerb(LeaveWay) * Lean).GetSafeNormal() * Arm,
						FVector2D(Meet) - (MeetWay - Kerb(MeetWay) * Lean).GetSafeNormal() * Arm, FVector2D(Meet) }, Spec.Spacing), Leave.Z, Meet.Z, Eased);
				}
				// Left, in a stack: a flyover leaving Reach before the crossing on the kerb's side and joining the other road Reach beyond
				// it, on the kerb's side of the way it goes, after sweeping over both; the flyovers turning off the one road on a tier of
				// their own, those off the other on one above.
				if (bStack)
				{
					On(X, -Sign * Spec.Reach, Leave, LeaveTangent);
					On(Y, -Side * Spec.Reach, Meet, MeetTangent);
					const FVector2D LeaveWay = LeaveTangent * Sign;
					const FVector2D MeetWay = MeetTangent * -Side;
					const double Arm = FlyoverArm * Spec.Reach;
					Ramp(Ways + TEXT(".Left"), Which == 0, Lay({ FVector2D(Leave), FVector2D(Leave) + (LeaveWay + Kerb(LeaveWay) * Lean).GetSafeNormal() * Arm,
						FVector2D(Meet) - (MeetWay - Kerb(MeetWay) * Lean).GetSafeNormal() * Arm, FVector2D(Meet) }, Spec.Spacing), Leave.Z, Meet.Z,
						Highest + (LeastClearance + ClearanceMargin) * (1 + Which));
					continue;
				}
				// Left: a loop leaving after the crossing along a straight LoopAngle off X's way, as far as its nose and on, round a
				// circle of its radius clear of both roads' decks, and along a straight LoopAngle off Y's way onto it on its near
				// side, going the other way: a taper where it leaves and where it joins, not a junction.
				{
					const double Hx = Which == 0 ? Spec.OverHalfWidth : Spec.UnderHalfWidth;
					const double Hy = Which == 0 ? Spec.UnderHalfWidth : Spec.OverHalfWidth;
					const double OffX = Loop + Spec.RampHalfWidth + Hx + LoopGap;
					const double OffY = Loop + Spec.RampHalfWidth + Hy + LoopGap;
					// Each straight meets its road past the other road's deck.
					double LeaveAngle = 0;
					double LeaveAt = 0;
					double MeetAngle = 0;
					double MeetAt = 0;
					TouchFrom(OffY, OffX, Loop, Hy + Spec.RampHalfWidth, LeaveAngle, LeaveAt);
					TouchFrom(OffX, OffY, Loop, Hx + Spec.RampHalfWidth, MeetAngle, MeetAt);
					On(X, Sign * LeaveAt, Leave, LeaveTangent);
					On(Y, Side * MeetAt, Meet, MeetTangent);
					const FVector2D LeaveWay = LeaveTangent * Sign;
					const FVector2D MeetWay = -MeetTangent * Side;
					const FVector2D Out = LeaveWay * FMath::Cos(LeaveAngle) + Kerb(LeaveWay) * FMath::Sin(LeaveAngle);
					const FVector2D In = MeetWay * FMath::Cos(MeetAngle) - Kerb(MeetWay) * FMath::Sin(MeetAngle);
					// The circle's centre, its radius to the kerb's side of both straights: Leave + Out t and Meet - In u, each moved
					// out that far, meet there.
					const FVector2D Moved = FVector2D(Meet) + Kerb(In) * Loop - (FVector2D(Leave) + Kerb(Out) * Loop);
					const double Den = FVector2D::CrossProduct(Out, In);
					const double T = FMath::Abs(Den) > UE_SMALL_NUMBER ? FVector2D::CrossProduct(Moved, In) / Den : -1.0;
					const double U = FMath::Abs(Den) > UE_SMALL_NUMBER ? FVector2D::CrossProduct(Out, Moved) / Den : -1.0;
					if (T <= 0.0 || U <= 0.0)
					{
						if (bFits)
						{
							OutError = FString::Printf(TEXT("the roads cross too sharply for loops of radius %.0f m to turn round between them"), Loop / 100.0);
						}
						bFits = false;
						continue;
					}
					const FVector2D Centre = FVector2D(Leave) + Kerb(Out) * Loop + Out * T;
					const FVector2D First = FVector2D(Leave) + Out * T;
					const FVector2D Last = FVector2D(Meet) - In * U;
					// Round the circle the way the loop turns, from where it touches the one straight to where it touches the other.
					const double Turn = FVector2D::CrossProduct(First - Centre, Out) >= 0.0 ? 1.0 : -1.0;
					const double From = FMath::Atan2(First.Y - Centre.Y, First.X - Centre.X);
					double Sweep = (FMath::Atan2(Last.Y - Centre.Y, Last.X - Centre.X) - From) * Turn;
					while (Sweep <= 0.0)
					{
						Sweep += 2.0 * UE_DOUBLE_PI;
					}
					TArray<FVector2D> Plan = { FVector2D(Leave) };
					StraightTo(Plan, First, Spec.Spacing);
					const int32 Steps = FMath::Max(2, FMath::CeilToInt32(Sweep * Loop / FMath::Max(Spec.Spacing, 100.0)));
					for (int32 Step = 1; Step <= Steps; ++Step)
					{
						const double Angle = From + Turn * Sweep * Step / Steps;
						Plan.Add(Centre + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Loop);
					}
					StraightTo(Plan, FVector2D(Meet), Spec.Spacing);
					Ramp(Ways + TEXT(".Left"), Which == 0, Plan, Leave.Z, Meet.Z, Eased);
				}
			}
		}
		if (!bFits)
		{
			OutRamps.Reset();
			return false;
		}
		return GiveHeights(Planned, Over, Under, FMath::Min(OverAt.Z, UnderAt.Z), Grade, NaturalOf, OutRamps, OutError);
	}
}
