// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityArrows.h"

#include "DreamCityLayout.h"
#include "DreamCityTraffic.h"

namespace DreamCityArrowsPrivate
{
	/** The shaft's half width; a head's half width and length; a turn's bar, from where it leaves the shaft to how far out
	 *  it reaches, and its head's reach beyond, cm. */
	constexpr double Shaft = 15.0;
	constexpr double HeadHalf = 45.0;
	constexpr double HeadLength = 150.0;
	constexpr double TurnOut = 40.0;
	constexpr double TurnHeadHalf = 40.0;
	constexpr double TurnHead = 110.0;

	/** How far the widest arrow reaches to either side of its middle, and what it keeps clear of the lane's edge, cm. */
	constexpr double Reach = TurnOut + TurnHead;
	constexpr double Clear = 15.0;

	/** A bar from A to B, HalfWidth either side. */
	TArray<FVector2D> Bar(const FVector2D& A, const FVector2D& B, const double HalfWidth)
	{
		const FVector2D Along = (B - A).GetSafeNormal();
		const FVector2D Side(-Along.Y * HalfWidth, Along.X * HalfWidth);
		return { A - Side, B - Side, B + Side, A + Side };
	}

	/** The way on along a polyline at a distance along it, and the point there. */
	FVector PointOn(TConstArrayView<FVector> Points, const double Along, FVector2D& OutAhead)
	{
		double Travelled = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const double Span = FVector::Dist2D(Points[Index], Points[Index + 1]);
			if (Along <= Travelled + Span || Index + 2 == Points.Num())
			{
				OutAhead = FVector2D(Points[Index + 1] - Points[Index]).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER);
				const double T = Span > UE_DOUBLE_SMALL_NUMBER ? (Along - Travelled) / Span : 0.0;
				return FMath::Lerp(Points[Index], Points[Index + 1], T);
			}
			Travelled += Span;
		}
		OutAhead = FVector2D(1.0, 0.0);
		return Points.IsEmpty() ? FVector::ZeroVector : Points[0];
	}

	double LengthOf(TConstArrayView<FVector> Points)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Length += FVector::Dist2D(Points[Index], Points[Index + 1]);
		}
		return Length;
	}
}

namespace DreamCity::Arrows
{
	using namespace DreamCityArrowsPrivate;

	TArray<TArray<FVector2D>> Glyph(const bool bStraight, const bool bLeft, const bool bRight, const double Squeeze)
	{
		TArray<TArray<FVector2D>> Rings;
		const double Neck = Length - HeadLength;
		// Turning only, the shaft ends where the turns leave it; going straight on too, it runs on to the head.
		const double TurnFrom = bStraight ? 180.0 : 200.0;
		const double TurnTo = bStraight ? 280.0 : 300.0;
		Rings.Add(Bar(FVector2D(0.0, 0.0), FVector2D(bStraight ? Neck : TurnTo, 0.0), Shaft * Squeeze));
		if (bStraight)
		{
			Rings.Add({ FVector2D(Neck, -HeadHalf * Squeeze), FVector2D(Length, 0.0), FVector2D(Neck, HeadHalf * Squeeze) });
		}
		for (const double Side : { -1.0, 1.0 })
		{
			if ((Side < 0.0 && !bLeft) || (Side > 0.0 && !bRight))
			{
				continue;
			}
			const FVector2D Out(TurnTo, Side * TurnOut * Squeeze);
			Rings.Add(Bar(FVector2D(TurnFrom, 0.0), Out, Shaft * Squeeze));
			Rings.Add({ FVector2D(TurnTo - TurnHeadHalf, Out.Y), FVector2D(TurnTo, Side * Reach * Squeeze), FVector2D(TurnTo + TurnHeadHalf, Out.Y) });
		}
		return Rings;
	}

	TArray<FDreamCityTurnArrow> TurnArrows(const FDreamCityLayout& Layout)
	{
		const FDreamCityTraffic& Traffic = Layout.Traffic;
		const FDreamCityStreets& Streets = Layout.Streets;
		TArray<FDreamCityTurnArrow> Out;
		for (int32 Index = 0; Index < Traffic.Lanes.Num(); ++Index)
		{
			const FDreamCityLane& Lane = Traffic.Lanes[Index];
			// Into a junction of three roads or more where traffic stops, beside another lane going the same way.
			if (Lane.StopBack < 0.0 || Lane.Points.Num() < 2 || (Lane.Left == INDEX_NONE && Lane.Right == INDEX_NONE)
				|| !Streets.Junctions.IsValidIndex(Lane.ToNode) || Streets.Junctions[Lane.ToNode].bMerge || Streets.Junctions[Lane.ToNode].Cuts.Num() < 3)
			{
				continue;
			}
			FDreamCityTurnArrow Arrow;
			Arrow.Lane = Index;
			for (int32 Movement = Lane.FirstMovement; Movement < Lane.FirstMovement + Lane.NumMovements && Traffic.Movements.IsValidIndex(Movement); ++Movement)
			{
				const EDreamCityTurn Turn = Traffic.Movements[Movement].Turn;
				Arrow.bStraight |= Turn == EDreamCityTurn::Straight;
				Arrow.bLeft |= Turn == EDreamCityTurn::Left;
				Arrow.bRight |= Turn == EDreamCityTurn::Right;
			}
			if (!Arrow.bStraight && !Arrow.bLeft && !Arrow.bRight)
			{
				continue;
			}
			Arrow.Squeeze = FMath::Clamp((Lane.Width * 0.5 - Clear) / Reach, 0.3, 1.0);
			const double Stop = LengthOf(Lane.Points) - Lane.StopBack;
			for (const double Before : { BeforeStop, SecondAt })
			{
				Arrow.Tail = Stop - Before - Length;
				if (Arrow.Tail < 0.0)
				{
					break;
				}
				Out.Add(Arrow);
			}
		}
		return Out;
	}

	FVector OnLane(const FDreamCityLane& Lane, const double Along, const double Across)
	{
		FVector2D Ahead;
		const FVector Middle = PointOn(Lane.Points, Along, Ahead);
		// On the right of the way on, in the world's axes: +Y is to the right of +X.
		return Middle + FVector(-Ahead.Y, Ahead.X, 0.0) * Across;
	}
}
