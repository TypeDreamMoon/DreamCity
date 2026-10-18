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
		const FVector2D Crossing(OverAt);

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

		// A ramp from Start to End, along cubic pieces, climbing or falling between their heights, easing in and out.
		const auto Ramp = [&](const FString& Label, const bool bFromOver, const TArray<FVector2D>& Controls, const double FromZ, const double ToZ)
		{
			const TArray<FVector2D> Plan = Lay(Controls, Spec.Spacing);
			TArray<double> Run;
			Run.Add(0.0);
			for (int32 Index = 1; Index < Plan.Num(); ++Index)
			{
				Run.Add(Run.Last() + FVector2D::Distance(Plan[Index - 1], Plan[Index]));
			}
			FDreamCityRampLine& Line = OutRamps.AddDefaulted_GetRef();
			Line.Label = Label;
			Line.bFromOver = bFromOver;
			for (int32 Index = 0; Index < Plan.Num(); ++Index)
			{
				const double U = Run.Last() > 0.0 ? Run[Index] / Run.Last() : 0.0;
				Line.Points.Emplace(Plan[Index], FMath::Lerp(FromZ, ToZ, U * U * (3.0 - 2.0 * U)));
			}
		};

		const bool bDiamond = Spec.Type == EDreamCityInterchangeType::Diamond;
		for (int32 Which = 0; Which < (bDiamond ? 1 : 2); ++Which)
		{
			const FRoad& X = Roads[Which];
			const FRoad& Y = Roads[1 - Which];
			for (const double Sign : { 1.0, -1.0 })
			{
				// Traffic along X one way, and the half of Y on its kerb's side.
				const FVector2D Way = X.Tangent * Sign;
				const double Side = FVector2D::DotProduct(Y.Tangent, Kerb(Way)) >= 0.0 ? 1.0 : -1.0;
				const FVector2D Aside = Y.Tangent * Side;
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
					Ramp(Ways + TEXT(".Off"), true, { From, From + (LeaveWay + Kerb(LeaveWay) * Lean).GetSafeNormal() * (0.45 * OffRun), Terminal - Way * (0.4 * OffRun), Terminal },
						Leave.Z, Meet.Z);
					Ramp(Ways + TEXT(".On"), false, { Terminal, Terminal + Way * (0.4 * OnRun), To - (JoinWay - Kerb(JoinWay) * Lean).GetSafeNormal() * (0.45 * OnRun), To },
						Meet.Z, Join.Z);
					continue;
				}

				// Right: an outer ramp leaving before the crossing and joining Y on the far side of it, round the outside of the loop.
				const double Loop = Spec.Radius;
				const double Wide = Spec.Outer > 0.0 ? Spec.Outer : 6.5 * Loop;
				{
					On(X, -Sign * Wide, Leave, LeaveTangent);
					On(Y, Side * Wide, Meet, MeetTangent);
					const FVector2D LeaveWay = LeaveTangent * Sign;
					const FVector2D MeetWay = MeetTangent * Side;
					const double Arm = QuarterArm * Wide;
					Ramp(Ways + TEXT(".Right"), Which == 0, { FVector2D(Leave), FVector2D(Leave) + (LeaveWay + Kerb(LeaveWay) * Lean).GetSafeNormal() * Arm,
						FVector2D(Meet) - (MeetWay - Kerb(MeetWay) * Lean).GetSafeNormal() * Arm, FVector2D(Meet) }, Leave.Z, Meet.Z);
				}
				// Left: a loop leaving after the crossing, three quarters round, joining Y on its near side going the other way.
				{
					On(X, Sign * Loop, Leave, LeaveTangent);
					On(Y, Side * Loop, Meet, MeetTangent);
					const FVector2D LeaveWay = LeaveTangent * Sign;
					const FVector2D MeetWay = -MeetTangent * Side;
					const double Arm = QuarterArm * Loop;
					const FVector2D Far = Crossing + Way * (2.0 * Loop) + Aside * Loop;
					const FVector2D Top = Crossing + Way * Loop + Aside * (2.0 * Loop);
					Ramp(Ways + TEXT(".Left"), Which == 0, { FVector2D(Leave), FVector2D(Leave) + (LeaveWay + Kerb(LeaveWay) * Lean).GetSafeNormal() * Arm, Far - Aside * Arm, Far,
						Far + Aside * Arm, Top + Way * Arm, Top,
						Top - Way * Arm, FVector2D(Meet) - (MeetWay - Kerb(MeetWay) * Lean).GetSafeNormal() * Arm, FVector2D(Meet) }, Leave.Z, Meet.Z);
				}
			}
		}
		if (!bFits)
		{
			OutRamps.Reset();
			return false;
		}
		return true;
	}
}
