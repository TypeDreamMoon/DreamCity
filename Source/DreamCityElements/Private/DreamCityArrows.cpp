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

	/** How far along a polyline the point of it nearest Place lies, cm. */
	double AlongOf(TConstArrayView<FVector> Points, const FVector2D& Place)
	{
		double Travelled = 0.0;
		double Best = TNumericLimits<double>::Max();
		double Along = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector2D A(Points[Index]);
			const FVector2D Segment = FVector2D(Points[Index + 1]) - A;
			const double Span = Segment.Size();
			const double T = Span > UE_DOUBLE_SMALL_NUMBER ? FMath::Clamp(FVector2D::DotProduct(Place - A, Segment) / (Span * Span), 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::DistSquared(Place, A + Segment * T);
			if (Distance < Best)
			{
				Best = Distance;
				Along = Travelled + Span * T;
			}
			Travelled += Span;
		}
		return Along;
	}

	/** How far past the crossing its road has where it starts a lane's paint begins, cm: the paint along a road stops a metre
	 *  short of a crossing (Roads.md), and what is painted in a lane does too. 0 where the lane starts by no crossing. */
	constexpr double PaintPastCrossing = 100.0;
	double PaintStart(const FDreamCityLayout& Layout, const FDreamCityLane& Lane)
	{
		const int32 SubEdge = Layout.Network.FindSubEdge(Lane.SubEdge);
		if (!Layout.Streets.Roads.IsValidIndex(SubEdge) || Lane.Points.Num() < 2)
		{
			return 0.0;
		}
		const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
		const FVector2D First(Lane.Points[0]);
		const FVector2D Last(Lane.Points.Last());
		double Start = 0.0;
		for (const FDreamCityRoadStrip* Crossing : { &Road.StartCrossing, &Road.EndCrossing })
		{
			if (Crossing->Left.IsEmpty() || Crossing->Right.IsEmpty())
			{
				continue;
			}
			// The crossing by the lane's start, not the one by its end.
			const FVector2D Middle = FVector2D(Crossing->Left[0] + Crossing->Right[0] + Crossing->Left.Last() + Crossing->Right.Last()) * 0.25;
			if (FVector2D::DistSquared(Middle, First) > FVector2D::DistSquared(Middle, Last))
			{
				continue;
			}
			for (const TArray<FVector>* Side : { &Crossing->Left, &Crossing->Right })
			{
				for (const FVector& Corner : *Side)
				{
					Start = FMath::Max(Start, AlongOf(Lane.Points, FVector2D(Corner)) + PaintPastCrossing);
				}
			}
		}
		return Start;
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
	TArray<TArray<FVector2D>> Glyph(const bool bStraight, const bool bLeft, const bool bRight, const double Squeeze)
	{
		using namespace DreamCityArrowsPrivate;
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
		using namespace DreamCityArrowsPrivate;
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
			// On the lane's paint only: an arrow that would reach back over the crossing the lane starts by is left out.
			const double Start = PaintStart(Layout, Lane);
			for (const double Before : { BeforeStop, SecondAt })
			{
				Arrow.Tail = Stop - Before - Length;
				if (Arrow.Tail < Start)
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
		using namespace DreamCityArrowsPrivate;
		FVector2D Ahead;
		const FVector Middle = PointOn(Lane.Points, Along, Ahead);
		// On the right of the way on, in the world's axes: +Y is to the right of +X.
		return Middle + FVector(-Ahead.Y, Ahead.X, 0.0) * Across;
	}

	FVector OnCarriageway(const FDreamCityLayout& Layout, const FDreamCityLane& Lane, const double Along, const double Across)
	{
		using namespace DreamCityArrowsPrivate;
		FVector Point = OnLane(Lane, Along, Across);
		const int32 SubEdge = Layout.Network.FindSubEdge(Lane.SubEdge);
		double Z = 0.0;
		if (Layout.Streets.Roads.IsValidIndex(SubEdge) && DreamCityArrowsPrivate::StripHeightAt(Layout.Streets.Roads[SubEdge].Carriageway, FVector2D(Point), Z))
		{
			Point.Z = Z;
		}
		return Point;
	}

	/** How far back from its stop line the arrows on each lane reach, cm. */
	static TMap<int32, double> ArrowsBackOf(const FDreamCityLayout& Layout)
	{
		using namespace DreamCityArrowsPrivate;
		using namespace DreamCityArrowsPrivate;
		TMap<int32, double> ArrowsBack;
		for (const FDreamCityTurnArrow& Arrow : TurnArrows(Layout))
		{
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Arrow.Lane];
			double& Back = ArrowsBack.FindOrAdd(Arrow.Lane, 0.0);
			Back = FMath::Max(Back, LengthOf(Lane.Points) - Lane.StopBack - Arrow.Tail);
		}
		return ArrowsBack;
	}

	/** A word's letters, Corners round Bounds, on Lane from Far along it, drawn out WordStretch times along it: read by a driver
	 *  coming up to it, its letters' tops away from the driver. */
	static void PaintWord(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout, const FDreamCityLane& Lane, const TConstArrayView<FVector2D> Corners, const FBox2D& Bounds,
		const double Far)
	{
		// Read from behind: the reader's right is the lane's, and a letter's top is further along the lane.
		TArray<FVector> World;
		TArray<FVector2D> UVs;
		for (int32 Corner = 0; Corner + 2 < Corners.Num(); Corner += 3)
		{
			FVector Placed[3];
			for (int32 Each = 0; Each < 3; ++Each)
			{
				const FVector2D& Flat = Corners[Corner + Each];
				Placed[Each] = OnCarriageway(Layout, Lane, Far + (Flat.Y - Bounds.Min.Y) * WordStretch, Flat.X);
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

	/** Word shaped to fit inside a lane Width wide, and the box round it; false where it cannot be. */
	static bool ShapeWord(const FString& Word, const FString& Font, const double Width, TArray<FVector2D>& OutCorners, FBox2D& OutBounds)
	{
		OutCorners.Reset();
		if (!Lettering::Shape(Word, Font, WordHeight, FMath::Max(Width - 2.0 * WordMargin, WordHeight), OutCorners) || OutCorners.IsEmpty())
		{
			return false;
		}
		OutBounds = FBox2D(ForceInit);
		for (const FVector2D& Corner : OutCorners)
		{
			OutBounds += Corner;
		}
		return true;
	}

	void AddStopWords(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout, const TConstArrayView<int32> Lanes, const FString& Word, const FString& Font)
	{
		using namespace DreamCityArrowsPrivate;
		using namespace DreamCityArrowsPrivate;
		const TMap<int32, double> ArrowsBack = ArrowsBackOf(Layout);
		for (const int32 Index : Lanes)
		{
			if (!Layout.Traffic.Lanes.IsValidIndex(Index))
			{
				continue;
			}
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Index];
			TArray<FVector2D> Corners;
			FBox2D Bounds;
			if (Lane.StopBack < 0.0 || Lane.Points.Num() < 2 || !ShapeWord(Word, Font, Lane.Width, Corners, Bounds))
			{
				continue;
			}
			// Its letters' bottoms at the end nearer the stop line; it stands where the lane has room for it.
			const double Near = LengthOf(Lane.Points) - Lane.StopBack - WordBeforeStop - ArrowsBack.FindRef(Index);
			const double Far = Near - Bounds.GetSize().Y * WordStretch;
			if (Far >= PaintStart(Layout, Lane))
			{
				PaintWord(Mesh, Layout, Lane, Corners, Bounds, Far);
			}
		}
	}

	void AddBusWords(FDreamCitySurfaceMesh& Mesh, const FDreamCityLayout& Layout, const FString& Word, const FString& Font)
	{
		using namespace DreamCityArrowsPrivate;
		using namespace DreamCityArrowsPrivate;
		const TMap<int32, double> ArrowsBack = ArrowsBackOf(Layout);
		for (int32 Index = 0; Index < Layout.Traffic.Lanes.Num(); ++Index)
		{
			const FDreamCityLane& Lane = Layout.Traffic.Lanes[Index];
			TArray<FVector2D> Corners;
			FBox2D Bounds;
			if (!Lane.bBus || Lane.Points.Num() < 2 || !ShapeWord(Word, Font, Lane.Width, Corners, Bounds))
			{
				continue;
			}
			// From past the crossing the lane starts by to short of its arrows, its stop word and its stop line: as often as the
			// lane has room for, the first where it starts.
			const double Long = Bounds.GetSize().Y * WordStretch;
			const double Last = LengthOf(Lane.Points) - FMath::Max(Lane.StopBack, 0.0) - ArrowsBack.FindRef(Index) - BusWordBeforeEnd - Long;
			for (double Far = BusWordFromStart; Far <= Last; Far += BusWordSpacing)
			{
				PaintWord(Mesh, Layout, Lane, Corners, Bounds, Far);
			}
		}
	}
}
