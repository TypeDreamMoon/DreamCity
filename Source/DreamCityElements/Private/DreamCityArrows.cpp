// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityArrows.h"

#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityLettering.h"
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

namespace DreamCityArrowsPrivate
{
	/** The height of the strip at a point in plan, each pair of its rows taken as two triangles; false off it. */
	bool StripHeightAt(const FDreamCityRoadStrip& Strip, const FVector2D& At, double& OutZ)
	{
		const int32 Rows = FMath::Min(Strip.Left.Num(), Strip.Right.Num());
		for (int32 Row = 0; Row + 1 < Rows; ++Row)
		{
			const FVector* Triangles[2][3] = {
				{ &Strip.Left[Row], &Strip.Right[Row], &Strip.Right[Row + 1] },
				{ &Strip.Left[Row], &Strip.Right[Row + 1], &Strip.Left[Row + 1] },
			};
			for (const auto& Corners : Triangles)
			{
				const FVector2D A(*Corners[0]);
				const FVector2D B(*Corners[1]);
				const FVector2D C(*Corners[2]);
				const double Area = FVector2D::CrossProduct(B - A, C - A);
				if (FMath::Abs(Area) < 1.0)
				{
					continue;
				}
				const double OfA = FVector2D::CrossProduct(B - At, C - At) / Area;
				const double OfB = FVector2D::CrossProduct(C - At, A - At) / Area;
				const double OfC = 1.0 - OfA - OfB;
				if (OfA >= -1e-6 && OfB >= -1e-6 && OfC >= -1e-6)
				{
					OutZ = OfA * Corners[0]->Z + OfB * Corners[1]->Z + OfC * Corners[2]->Z;
					return true;
				}
			}
		}
		return false;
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

	FVector OnCarriageway(const FDreamCityLayout& Layout, const FDreamCityLane& Lane, const double Along, const double Across)
	{
		FVector Point = OnLane(Lane, Along, Across);
		const int32 SubEdge = Layout.Network.FindSubEdge(Lane.SubEdge);
		double Z = 0.0;
		if (Layout.Streets.Roads.IsValidIndex(SubEdge) && DreamCityArrowsPrivate::StripHeightAt(Layout.Streets.Roads[SubEdge].Carriageway, FVector2D(Point), Z))
		{
			Point.Z = Z;
		}
		return Point;
	}

	void AddStopWords(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout, const TConstArrayView<int32> Lanes, const FString& Word, const FString& Font)
	{
		// As high over the lane as its markings are.
		constexpr double Lift = 3.0;
		// How far back from its stop line the arrows on each lane reach.
		TMap<int32, double> ArrowsBack;
		for (const FDreamCityTurnArrow& Arrow : TurnArrows(Layout))
		{
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Arrow.Lane];
			double LaneLength = 0.0;
			for (int32 Index = 1; Index < Lane.Points.Num(); ++Index)
			{
				LaneLength += FVector2D::Distance(FVector2D(Lane.Points[Index - 1]), FVector2D(Lane.Points[Index]));
			}
			double& Back = ArrowsBack.FindOrAdd(Arrow.Lane, 0.0);
			Back = FMath::Max(Back, LaneLength - Lane.StopBack - Arrow.Tail);
		}
		for (const int32 Index : Lanes)
		{
			if (!Layout.Traffic.Lanes.IsValidIndex(Index))
			{
				continue;
			}
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Index];
			if (Lane.StopBack < 0.0 || Lane.Points.Num() < 2)
			{
				continue;
			}
			TArray<FVector2D> Corners;
			if (!Lettering::Shape(Word, Font, WordHeight, FMath::Max(Lane.Width - 2.0 * WordMargin, WordHeight), Corners) || Corners.IsEmpty())
			{
				continue;
			}
			double LaneLength = 0.0;
			for (int32 Point = 1; Point < Lane.Points.Num(); ++Point)
			{
				LaneLength += FVector2D::Distance(FVector2D(Lane.Points[Point - 1]), FVector2D(Lane.Points[Point]));
			}
			// Its letters' bottoms at the end nearer the stop line; it stands where the lane has room for it.
			FBox2D Bounds(ForceInit);
			for (const FVector2D& Corner : Corners)
			{
				Bounds += Corner;
			}
			const double Near = LaneLength - Lane.StopBack - WordBeforeStop - ArrowsBack.FindRef(Index);
			const double Far = Near - Bounds.GetSize().Y * WordStretch;
			if (Far < 0.0)
			{
				continue;
			}
			// Read from behind the stop line: the reader's right is the lane's, and a letter's top is further along the lane.
			TArray<FVector> World;
			TArray<FVector2D> UVs;
			for (int32 Corner = 0; Corner + 2 < Corners.Num(); Corner += 3)
			{
				FVector Placed[3];
				for (int32 Each = 0; Each < 3; ++Each)
				{
					const FVector2D& Flat = Corners[Corner + Each];
					Placed[Each] = OnCarriageway(Layout, Lane, Far + (Flat.Y - Bounds.Min.Y) * WordStretch, Flat.X) + FVector(0.0, 0.0, Lift);
				}
				// Each faced up.
				if (FVector::CrossProduct(Placed[1] - Placed[0], Placed[2] - Placed[0]).Z < 0.0)
				{
					Swap(Placed[1], Placed[2]);
				}
				for (const FVector& Point : Placed)
				{
					World.Add(Point);
					UVs.Add(FVector2D(Point));
				}
			}
			Mesh.AddTriangles(World, UVs);
		}
	}
}
