// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityJunction.h"

namespace DreamCityJunctionPrivate
{
	struct FLeg
	{
		int32 Input = INDEX_NONE;
		FVector2D D = FVector2D::ZeroVector;
		FVector2D N = FVector2D::ZeroVector; // left normal
		double Angle = 0;
		double Hl = 0;
		double Hr = 0;
		double Available = 0;
		double Radius = 0;
		double Crossing = 0;
		double NeedLeft = 0;  // what the corner on the road's left asks of its cut
		double NeedRight = 0; // what the corner on its right asks
		double Setback = 0;
	};

	enum class ECorner : uint8
	{
		Convex,   // the kerbs converge: a fillet
		Straight, // the kerb carries straight on
		Reflex,   // the outside of a bend: wrap round the node
	};

	struct FCorner
	{
		ECorner Kind = ECorner::Straight;
		double Theta = 0;
		FVector2D K = FVector2D::ZeroVector; // where the two kerbs meet
		double AlongI = 0;                   // K's distance along the road on the corner's right
		double AlongJ = 0;                   // and along the road on its left
		double Radius = 0;
		double Tau = 0;                      // tangent length from K to each end of the fillet
		FVector2D Ti = FVector2D::ZeroVector;
		FVector2D Tj = FVector2D::ZeroVector;
		FVector2D ArcCenter = FVector2D::ZeroVector;
	};

	double Cross(const FVector2D& A, const FVector2D& B)
	{
		return A.X * B.Y - A.Y * B.X;
	}

	double AngleOf(const FVector2D& V)
	{
		double Angle = FMath::Atan2(V.Y, V.X);
		if (Angle < 0)
		{
			Angle += UE_DOUBLE_TWO_PI;
		}
		return Angle;
	}

	void AppendPoint(TArray<FVector2D>& Points, const FVector2D& Point)
	{
		if (Points.IsEmpty() || !Points.Last().Equals(Point, 1e-6))
		{
			Points.Add(Point);
		}
	}

	/** The points strictly between the ends of an arc; the radius moves linearly from one end to the other. */
	void AppendArc(TArray<FVector2D>& Points, const FVector2D& Center, const double RadiusFrom, const double RadiusTo,
		const double AngleFrom, const double Sweep, const int32 PerQuarter)
	{
		const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Abs(Sweep) / UE_DOUBLE_HALF_PI * FMath::Max(PerQuarter, 1)));
		for (int32 Step = 1; Step < Steps; ++Step)
		{
			const double T = static_cast<double>(Step) / Steps;
			const double Angle = AngleFrom + Sweep * T;
			AppendPoint(Points, Center + FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * FMath::Lerp(RadiusFrom, RadiusTo, T));
		}
	}

	double SignedArea(const TArray<FVector2D>& Polygon)
	{
		double Sum = 0;
		for (int32 Index = 0; Index < Polygon.Num(); ++Index)
		{
			Sum += Cross(Polygon[Index], Polygon[(Index + 1) % Polygon.Num()]);
		}
		return Sum * 0.5;
	}

	bool SegmentsCross(const FVector2D& A, const FVector2D& B, const FVector2D& C, const FVector2D& D)
	{
		const double D1 = Cross(B - A, C - A);
		const double D2 = Cross(B - A, D - A);
		const double D3 = Cross(D - C, A - C);
		const double D4 = Cross(D - C, B - C);
		return ((D1 > 1e-9 && D2 < -1e-9) || (D1 < -1e-9 && D2 > 1e-9)) && ((D3 > 1e-9 && D4 < -1e-9) || (D3 < -1e-9 && D4 > 1e-9));
	}

	bool IsSelfIntersecting(const TArray<FVector2D>& Polygon)
	{
		const int32 Num = Polygon.Num();
		for (int32 First = 0; First < Num; ++First)
		{
			for (int32 Second = First + 2; Second < Num; ++Second)
			{
				if (First == 0 && Second == Num - 1)
				{
					continue; // neighbours across the closing edge
				}
				if (SegmentsCross(Polygon[First], Polygon[(First + 1) % Num], Polygon[Second], Polygon[(Second + 1) % Num]))
				{
					return true;
				}
			}
		}
		return false;
	}
}

FDreamCityJunction ShapeJunction(const FDreamCityJunctionInput& Input)
{
	using namespace DreamCityJunctionPrivate;

	FDreamCityJunction Out;
	Out.Node = Input.Node;
	Out.Cuts.SetNum(Input.Legs.Num());

	TArray<FLeg> Legs;
	for (int32 Index = 0; Index < Input.Legs.Num(); ++Index)
	{
		const FDreamCityJunctionLeg& In = Input.Legs[Index];
		FDreamCityJunctionCut& Cut = Out.Cuts[Index];
		Cut.SubEdge = In.SubEdge;
		Cut.Left = Input.Center;
		Cut.Right = Input.Center;

		const FVector2D Direction = In.Direction.GetSafeNormal();
		if (Direction.IsNearlyZero())
		{
			Out.Issues.Add({ EDreamCityJunctionIssue::DegenerateLeg, Index, FString::Printf(TEXT("Road %s leaves the junction in no direction; it is ignored."), *In.SubEdge.ToString()) });
			continue;
		}
		FLeg& Leg = Legs.AddDefaulted_GetRef();
		Leg.Input = Index;
		Leg.D = Direction;
		Leg.N = FVector2D(-Direction.Y, Direction.X);
		Leg.Angle = AngleOf(Direction);
		Leg.Hl = FMath::Max(In.LeftHalfWidth, 0.0);
		Leg.Hr = FMath::Max(In.RightHalfWidth, 0.0);
		Leg.Available = FMath::Max(In.Available, 0.0);
		Leg.Radius = FMath::Max(In.CornerRadius, 0.0);
		Leg.Crossing = FMath::Max(In.CrossingDepth, 0.0);
	}

	// Counter-clockwise. Two roads leaving in exactly the same direction are ordered by identity, then by input
	// position, so the input's order never decides anything that identities can.
	Legs.Sort([&Input](const FLeg& A, const FLeg& B)
	{
		if (A.Angle != B.Angle)
		{
			return A.Angle < B.Angle;
		}
		const FDreamCityId& IdA = Input.Legs[A.Input].SubEdge;
		const FDreamCityId& IdB = Input.Legs[B.Input].SubEdge;
		if (IdA != IdB)
		{
			return IdA < IdB;
		}
		return A.Input < B.Input;
	});

	const auto SetCut = [&Input, &Out](const FLeg& Leg, const double Setback, const double Needed, const bool bClamped)
	{
		FDreamCityJunctionCut& Cut = Out.Cuts[Leg.Input];
		Cut.Setback = Setback;
		Cut.Needed = Needed;
		Cut.bClamped = bClamped;
		Cut.Left = Input.Center + Leg.D * Setback + Leg.N * Leg.Hl;
		Cut.Right = Input.Center + Leg.D * Setback - Leg.N * Leg.Hr;
	};

	const int32 NumLegs = Legs.Num();
	if (NumLegs <= 1)
	{
		// A dead end: the road simply stops.
		for (const FLeg& Leg : Legs)
		{
			SetCut(Leg, 0, 0, false);
		}
		return Out;
	}

	// Corners[k] lies between Legs[k], on its right, and Legs[k + 1], on its left: Legs[k]'s left kerb meets
	// Legs[k + 1]'s right kerb there.
	TArray<FCorner> Corners;
	Corners.SetNum(NumLegs);
	for (int32 K = 0; K < NumLegs; ++K)
	{
		FLeg& I = Legs[K];
		FLeg& J = Legs[(K + 1) % NumLegs];
		FCorner& Corner = Corners[K];
		Corner.Theta = J.Angle - I.Angle;
		if (Corner.Theta <= 0)
		{
			Corner.Theta += UE_DOUBLE_TWO_PI;
		}
		if (FMath::Abs(Corner.Theta - UE_DOUBLE_PI) <= Input.StraightTolerance)
		{
			Corner.Kind = ECorner::Straight;
			continue;
		}
		if (Corner.Theta > UE_DOUBLE_PI)
		{
			Corner.Kind = ECorner::Reflex;
			continue;
		}

		Corner.Kind = ECorner::Convex;
		// Each kerb passes abreast of the node at its half width; solve Pi + a Di = Pj + b Dj.
		const FVector2D Pi = Input.Center + I.N * I.Hl;
		const FVector2D Pj = Input.Center - J.N * J.Hr;
		const FVector2D W = Pj - Pi;
		const double Denominator = Cross(I.D, J.D);
		Corner.AlongI = Cross(W, J.D) / Denominator;
		Corner.AlongJ = Cross(W, I.D) / Denominator;
		Corner.K = Pi + I.D * Corner.AlongI;
		Corner.Radius = FMath::Min(I.Radius, J.Radius);
		Corner.Tau = Corner.Radius / FMath::Tan(Corner.Theta * 0.5);
		Corner.Ti = Corner.K + I.D * Corner.Tau;
		Corner.Tj = Corner.K + J.D * Corner.Tau;
		Corner.ArcCenter = Corner.K + (I.D + J.D).GetSafeNormal() * (Corner.Radius / FMath::Sin(Corner.Theta * 0.5));
		I.NeedLeft = FMath::Max(Corner.AlongI + Corner.Tau, 0.0);
		J.NeedRight = FMath::Max(Corner.AlongJ + Corner.Tau, 0.0);

		if (Corner.Theta < Input.AcuteAngle)
		{
			Out.Issues.Add({ EDreamCityJunctionIssue::AcuteApproach, I.Input, FString::Printf(TEXT("Roads %s and %s meet at %.1f degrees; their kerbs part only %.0f cm out."),
				*Input.Legs[I.Input].SubEdge.ToString(), *Input.Legs[J.Input].SubEdge.ToString(), FMath::RadiansToDegrees(Corner.Theta), Corner.AlongI) });
		}
	}

	// A road carrying straight on at the same width needs no face; one that changes width tapers.
	double TaperSetback = 0;
	if (NumLegs == 2 && Corners[0].Kind == ECorner::Straight)
	{
		// The first road's left kerb continues as the second road's right kerb, and the other way round.
		const double Change = FMath::Max(FMath::Abs(Legs[0].Hl - Legs[1].Hr), FMath::Abs(Legs[0].Hr - Legs[1].Hl));
		if (Change <= Input.WidthTolerance)
		{
			for (const FLeg& Leg : Legs)
			{
				SetCut(Leg, 0, 0, false);
			}
			return Out;
		}
		TaperSetback = Change * Input.TaperRatio * 0.5;
	}

	for (FLeg& Leg : Legs)
	{
		const double Needed = FMath::Max3(Leg.NeedLeft, Leg.NeedRight, TaperSetback);
		const double Room = FMath::Max(Leg.Available - Leg.Crossing, 0.0);
		const bool bClamped = Needed > Room + UE_KINDA_SMALL_NUMBER;
		Leg.Setback = bClamped ? Room : Needed;
		SetCut(Leg, Leg.Setback, Needed, bClamped);
		if (bClamped)
		{
			Out.Issues.Add({ EDreamCityJunctionIssue::Clamped, Leg.Input, FString::Printf(TEXT("Road %s needs %.0f cm of the junction but has %.0f cm before the next one."),
				*Input.Legs[Leg.Input].SubEdge.ToString(), Needed + Leg.Crossing, Leg.Available) });
		}
	}

	// The face, counter-clockwise: each road's cut from its right kerb to its left, then the corner to the next road.
	Out.Kerbs.SetNum(NumLegs);
	for (int32 K = 0; K < NumLegs; ++K)
	{
		const FLeg& I = Legs[K];
		const FLeg& J = Legs[(K + 1) % NumLegs];
		const FCorner& Corner = Corners[K];
		const FDreamCityJunctionCut& CutI = Out.Cuts[I.Input];
		const FDreamCityJunctionCut& CutJ = Out.Cuts[J.Input];

		AppendPoint(Out.Polygon, CutI.Right);
		AppendPoint(Out.Polygon, CutI.Left);

		TArray<FVector2D>& Kerb = Out.Kerbs[K];
		Kerb.Add(CutI.Left);
		switch (Corner.Kind)
		{
		case ECorner::Convex:
			if (I.Setback >= Corner.AlongI + Corner.Tau - 1e-6 && J.Setback >= Corner.AlongJ + Corner.Tau - 1e-6)
			{
				// Back along the left kerb to the fillet, round it the short way, out along the next right kerb.
				AppendPoint(Kerb, Corner.Ti);
				const double From = AngleOf(Corner.Ti - Corner.ArcCenter);
				double Sweep = AngleOf(Corner.Tj - Corner.ArcCenter) - From;
				if (Sweep > UE_DOUBLE_PI)
				{
					Sweep -= UE_DOUBLE_TWO_PI;
				}
				else if (Sweep < -UE_DOUBLE_PI)
				{
					Sweep += UE_DOUBLE_TWO_PI;
				}
				AppendArc(Kerb, Corner.ArcCenter, Corner.Radius, Corner.Radius, From, Sweep, Input.ArcPointsPerQuarter);
				AppendPoint(Kerb, Corner.Tj);
			}
			else if (Corner.AlongI <= I.Setback && Corner.AlongJ <= J.Setback)
			{
				// Cut short: no room for the fillet, so the kerbs meet at their sharp corner.
				AppendPoint(Kerb, Corner.K);
			}
			// Otherwise the cuts stop before the kerbs even meet, and the face closes straight from cut to cut.
			break;

		case ECorner::Reflex:
		{
			// Back along the left kerb to abreast of the node, round the node, out along the next right kerb.
			AppendPoint(Kerb, Input.Center + I.N * I.Hl);
			AppendArc(Kerb, Input.Center, I.Hl, J.Hr, AngleOf(I.N), Corner.Theta - UE_DOUBLE_PI, Input.ArcPointsPerQuarter);
			AppendPoint(Kerb, Input.Center - J.N * J.Hr);
			break;
		}

		case ECorner::Straight:
			break;
		}
		AppendPoint(Kerb, CutJ.Right);

		for (int32 Point = 1; Point < Kerb.Num() - 1; ++Point)
		{
			AppendPoint(Out.Polygon, Kerb[Point]);
		}
	}
	if (Out.Polygon.Num() > 1 && Out.Polygon.Last().Equals(Out.Polygon[0], 1e-6))
	{
		Out.Polygon.Pop();
	}

	if (Out.Polygon.Num() < 3 || SignedArea(Out.Polygon) <= 0 || IsSelfIntersecting(Out.Polygon))
	{
		Out.Issues.Add({ EDreamCityJunctionIssue::SelfIntersecting, INDEX_NONE, FString::Printf(TEXT("The face of junction %s crosses itself: its roads are too wide for the room between them."),
			*Input.Node.ToString()) });
	}
	return Out;
}
