// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityHatching.h"

#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadNetwork.h"
#include "DreamCityStreets.h"
#include "DreamCityTraffic.h"

namespace DreamCityHatchingPrivate
{
	using DreamCityGeometry::FPolygon;

	/** How many points a movement's way through a junction is drawn with. */
	constexpr int32 WayPoints = 17;

	/** How far apart the points along a stop's box are at the most, cm. */
	constexpr double BoxStep = 200.0;

	/** How near a junction's edge what is left of its face comes, cm, to be hatched. */
	constexpr double EdgeReach = 10.0;

	/** A box nobody stops in: how much of it may lie beyond what is clear, cm2, how much of its length a side is drawn in by at
	 *  a time, at the least how far, cm, and how many times at the most. */
	constexpr double BoxSlack = 25.0;
	constexpr double BoxDrawIn = 0.05;
	constexpr double BoxLeastDrawIn = 5.0;
	constexpr int32 BoxMostDrawIns = 200;

	/** The way a zone's bars run: at 45 degrees to the way through nearest its middle. */
	FVector2D BarsOf(TConstArrayView<FVector2D> Ring, TConstArrayView<TArray<FVector2D>> Ways)
	{
		const FVector2D Middle = DreamCityGeometry::Centroid(Ring);
		FVector2D Nearest(1.0, 0.0);
		double Best = TNumericLimits<double>::Max();
		for (const TArray<FVector2D>& Way : Ways)
		{
			for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
			{
				double T = 0.0;
				const double Distance = DreamCityGeometry::DistanceToSegment(Middle, Way[Index], Way[Index + 1], T);
				if (Distance < Best && !(Way[Index + 1] - Way[Index]).IsNearlyZero())
				{
					Best = Distance;
					Nearest = (Way[Index + 1] - Way[Index]).GetSafeNormal();
				}
			}
		}
		return Nearest.GetRotated(45.0);
	}

	/** The part of a polyline from From to To along it, cm, with a point at each of its own within and at most Step apart. */
	TArray<FVector> Between(TConstArrayView<FVector> Points, const double From, const double To, const double Step)
	{
		TArray<FVector> Out;
		double Start = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const double Length = FVector::Dist2D(Points[Index], Points[Index + 1]);
			const double End = Start + Length;
			if (End > From && Start < To && Length > UE_KINDA_SMALL_NUMBER)
			{
				const double A = FMath::Max(From, Start);
				const double B = FMath::Min(To, End);
				const int32 Steps = FMath::Max(1, FMath::CeilToInt32((B - A) / Step));
				for (int32 Part = Out.IsEmpty() ? 0 : 1; Part <= Steps; ++Part)
				{
					const double At = FMath::Lerp(A, B, double(Part) / Steps);
					Out.Add(FMath::Lerp(Points[Index], Points[Index + 1], (At - Start) / Length));
				}
			}
			Start = End;
		}
		return Out;
	}

	/** The line Distance to the right of Points as they run -- +Y on the right of +X -- at their heights. */
	TArray<FVector> Beside(TConstArrayView<FVector> Points, const double Distance)
	{
		TArray<FVector> Out;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FVector2D Way = FVector2D(Points[FMath::Min(Index + 1, Points.Num() - 1)] - Points[FMath::Max(Index - 1, 0)]).GetSafeNormal();
			Out.Add(Points[Index] + FVector(-Way.Y, Way.X, 0.0) * Distance);
		}
		return Out;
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

double FDreamCityHatch::HeightAlong(const FVector2D& Point) const
{
	if (Along.IsEmpty())
	{
		return 0.0;
	}
	const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Along, /*bClosed=*/false);
	return Hit.Segment == INDEX_NONE ? Along[0].Z : DreamCityGeometry::PointAtParam(Along, /*bClosed=*/false, Hit.Param()).Z;
}

namespace DreamCity::Hatching
{
	TArray<FDreamCityHatch> Channels(const FDreamCityLayout& Layout)
	{
		using namespace DreamCityHatchingPrivate;
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		const FDreamCityTraffic& Traffic = Layout.Traffic;

		// The movements through each junction.
		TMap<int32, TArray<int32>> Through;
		for (int32 Index = 0; Index < Traffic.Movements.Num(); ++Index)
		{
			Through.FindOrAdd(Traffic.Movements[Index].Node).Add(Index);
		}

		TArray<FDreamCityHatch> Out;
		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Network.Nodes.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			const TArray<int32>* Movements = Through.Find(Node);
			if (Junction.bMerge || Junction.Polygon.Num() < 3 || !Movements)
			{
				continue;
			}
			int32 Roads = 0;
			bool bAsked = false;
			for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
			{
				if (Streets.Roads.IsValidIndex(Link.SubEdge) && !Streets.Roads[Link.SubEdge].bFoot)
				{
					++Roads;
					bAsked |= Streets.Roads[Link.SubEdge].bChannelize;
				}
			}
			if (!bAsked || Roads < 3)
			{
				continue;
			}

			// What traffic takes of the face: each movement's way through, as wide as its lane and a margin either side; and a
			// band along each kerb.
			TArray<FPolygon> Taken;
			TArray<TArray<FVector2D>> Ways;
			for (const int32 Index : *Movements)
			{
				const FDreamCityMovement& Movement = Traffic.Movements[Index];
				if (!Traffic.Lanes.IsValidIndex(Movement.From))
				{
					continue;
				}
				TArray<FVector2D>& Way = Ways.AddDefaulted_GetRef();
				for (const FVector& Point : Traffic.PathOf(Movement, WayPoints))
				{
					Way.Add(FVector2D(Point));
				}
				Taken.Append(DreamCityGeometry::Buffer(Way, /*bClosed=*/false, Traffic.Lanes[Movement.From].Width * 0.5 + WayMargin));
			}
			for (const TArray<FVector2D>& Kerb : Junction.Kerbs)
			{
				if (Kerb.Num() >= 2)
				{
					Taken.Append(DreamCityGeometry::Buffer(Kerb, /*bClosed=*/false, KerbMargin));
				}
			}
			const FPolygon Face = DreamCityGeometry::RingPolygon(Junction.Polygon);
			const FBox2D Frame = DreamCityGeometry::PolygonBounds(Face).ExpandBy(KerbMargin + 2000.0);
			for (const FPolygon& Piece : DreamCityGeometry::Difference({ Face }, Taken, Frame))
			{
				// One the ways through ring round in the middle is left: only what reaches the face's edge is hatched.
				const bool bEdge = Piece.GetOuter().GetVertices().ContainsByPredicate([&Junction](const FVector2D& Corner)
				{
					return DreamCityGeometry::ClosestOnPolyline(Corner, Junction.Polygon, /*bClosed=*/true).Distance <= EdgeReach;
				});
				if (!bEdge || DreamCityGeometry::PolygonArea(Piece) < LeastArea || DreamCityGeometry::Offset({ Piece }, -LeastWidth * 0.5).IsEmpty())
				{
					continue;
				}
				FDreamCityHatch& Hatch = Out.AddDefaulted_GetRef();
				Hatch.Node = Node;
				Hatch.Outline = Piece.GetOuter().GetVertices();
				for (const UE::Geometry::FPolygon2d& Hole : Piece.GetHoles())
				{
					Hatch.Holes.Add(Hole.GetVertices());
				}
				Hatch.Bars = BarsOf(Hatch.Outline, Ways);
			}
		}
		return Out;
	}

	TArray<FDreamCityHatch> StopBoxes(const FDreamCityLayout& Layout)
	{
		using namespace DreamCityHatchingPrivate;
		const FDreamCityTraffic& Traffic = Layout.Traffic;
		TArray<FDreamCityHatch> Out;
		for (int32 LineIndex = 0; LineIndex < Traffic.Lines.Num(); ++LineIndex)
		{
			const FDreamCityLine& Line = Traffic.Lines[LineIndex];
			for (int32 StopIndex = 0; Line.StopBox > 0.0f && StopIndex < Line.Stops.Num(); ++StopIndex)
			{
				const FDreamCityLineStop& Stop = Line.Stops[StopIndex];
				if (!Traffic.Lanes.IsValidIndex(Stop.Lane) || Traffic.Lanes[Stop.Lane].Points.Num() < 2)
				{
					continue;
				}
				const FDreamCityLane& Lane = Traffic.Lanes[Stop.Lane];
				// From just ahead of where a vehicle's front stands, back as far as the line says, within the lane.
				const double To = FMath::Min(Stop.Distance + StopBoxAhead, LengthOf(Lane.Points));
				const double From = FMath::Max(To - Line.StopBox, 0.0);
				const double Half = Lane.Width * 0.5 - StopBoxInset;
				if (To - From < BoxStep || Half <= 0.0)
				{
					continue;
				}
				const TArray<FVector> Along = Between(Lane.Points, From, To, BoxStep);
				const TArray<FVector> Left = Beside(Along, -Half);
				const TArray<FVector> Right = Beside(Along, Half);
				TArray<FVector2D> Ring;
				for (const FVector& Point : Left)
				{
					Ring.Add(FVector2D(Point));
				}
				for (int32 Index = Right.Num() - 1; Index >= 0; --Index)
				{
					Ring.Add(FVector2D(Right[Index]));
				}
				// Clear of its road's crossings by CrossingClear: the largest piece left, where one cuts across it.
				TArray<FPolygon> Crossings;
				const int32 SubEdge = Layout.Network.FindSubEdge(Lane.SubEdge);
				if (Layout.Streets.Roads.IsValidIndex(SubEdge))
				{
					const FDreamCityRoadSurface& Road = Layout.Streets.Roads[SubEdge];
					TArray<const FDreamCityRoadStrip*> Strips = { &Road.StartCrossing, &Road.EndCrossing };
					for (const FDreamCityRoadStrip& Mid : Road.MidCrossings)
					{
						Strips.Add(&Mid);
					}
					for (const FDreamCityRoadStrip* Strip : Strips)
					{
						if (Strip->Left.Num() >= 2 && Strip->Left.Num() == Strip->Right.Num())
						{
							TArray<FVector2D> Over;
							for (const FVector& Point : Strip->Left)
							{
								Over.Add(FVector2D(Point));
							}
							for (int32 Index = Strip->Right.Num() - 1; Index >= 0; --Index)
							{
								Over.Add(FVector2D(Strip->Right[Index]));
							}
							Crossings.Append(DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Over) }, CrossingClear));
						}
					}
				}
				const TArray<FPolygon> Pieces = Crossings.IsEmpty() ? TArray<FPolygon>{ DreamCityGeometry::RingPolygon(Ring) } : DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Ring) }, Crossings);
				const FPolygon* Kept = nullptr;
				for (const FPolygon& Piece : Pieces)
				{
					Kept = !Kept || DreamCityGeometry::PolygonArea(Piece) > DreamCityGeometry::PolygonArea(*Kept) ? &Piece : Kept;
				}
				if (!Kept || DreamCityGeometry::PolygonArea(*Kept) < BoxStep * Half)
				{
					continue;
				}
				FDreamCityHatch& Hatch = Out.AddDefaulted_GetRef();
				Hatch.Line = LineIndex;
				Hatch.Stop = StopIndex;
				Hatch.Along = Along;
				Hatch.Outline = Kept->GetOuter().GetVertices();
				Hatch.Bars = FVector2D(Along.Last() - Along[0]).GetSafeNormal().GetRotated(45.0);
			}
		}
		return Out;
	}

	TArray<FDreamCityHatch> KeepClear(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityHatch> Channels)
	{
		using namespace DreamCityHatchingPrivate;
		const FDreamCityStreets& Streets = Layout.Streets;
		TArray<FDreamCityHatch> Out;
		for (int32 Node = 0; Node < Streets.Junctions.Num() && Node < Streets.NodeCenters.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			if (Junction.KeepClear == EDreamCityKeepClear::None || Junction.bMerge || Junction.Polygon.Num() < 3 || Junction.Cuts.Num() < 3)
			{
				continue;
			}
			// Square to its main road: the widest coming in, the first of those as wide.
			const FVector2D Center = Streets.NodeCenters[Node];
			FVector2D Along(1.0, 0.0);
			double Widest = -1.0;
			for (const FDreamCityJunctionCut& Cut : Junction.Cuts)
			{
				const double Width = FVector2D::Distance(Cut.Left, Cut.Right);
				const FVector2D Way = (Cut.Left + Cut.Right) * 0.5 - Center;
				if (Width > Widest + 1.0 && !Way.IsNearlyZero())
				{
					Widest = Width;
					Along = Way.GetSafeNormal();
				}
			}
			const FVector2D Across(-Along.Y, Along.X);

			// What it may cover: the face, clear of its edge and of what is hatched on it.
			TArray<FPolygon> Clear = DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Junction.Polygon) }, -KeepClearInset);
			TArray<FPolygon> Hatched;
			for (const FDreamCityHatch& Channel : Channels)
			{
				if (Channel.Node == Node && Channel.Outline.Num() >= 3)
				{
					Hatched.Append(DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Channel.Outline) }, KeepClearInset));
				}
			}
			if (!Hatched.IsEmpty())
			{
				Clear = DreamCityGeometry::Difference(Clear, Hatched);
			}
			if (Clear.IsEmpty())
			{
				continue;
			}

			// From the face's bounds square to the main road, each side drawn in a little at a time towards the middle while
			// some of the box by it lies beyond what is clear, till none does.
			double Low[2] = { TNumericLimits<double>::Max(), TNumericLimits<double>::Max() };
			double High[2] = { TNumericLimits<double>::Lowest(), TNumericLimits<double>::Lowest() };
			for (const FVector2D& Corner : Junction.Polygon)
			{
				const double At[2] = { FVector2D::DotProduct(Corner - Center, Along), FVector2D::DotProduct(Corner - Center, Across) };
				for (int32 Axis = 0; Axis < 2; ++Axis)
				{
					Low[Axis] = FMath::Min(Low[Axis], At[Axis]);
					High[Axis] = FMath::Max(High[Axis], At[Axis]);
				}
			}
			const auto CornersOf = [&Center, &Along, &Across, &Low, &High]()
			{
				return TArray<FVector2D>{ Center + Along * Low[0] + Across * Low[1], Center + Along * High[0] + Across * Low[1],
					Center + Along * High[0] + Across * High[1], Center + Along * Low[0] + Across * High[1] };
			};
			bool bFits = false;
			for (int32 Time = 0; Time < BoxMostDrawIns && High[0] - Low[0] >= KeepClearLeast && High[1] - Low[1] >= KeepClearLeast; ++Time)
			{
				const TArray<FPolygon> Beyond = DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(CornersOf()) }, Clear);
				if (DreamCityGeometry::PolygonsArea(Beyond) <= BoxSlack)
				{
					bFits = true;
					break;
				}
				// Each side draws in where what lies beyond lies on its side of the box: in the triangle between it and the box's
				// middle -- at a corner, both sides' -- the box as it was.
				const TArray<FVector2D> Was = CornersOf();
				const FVector2D Middle = (Was[0] + Was[2]) * 0.5;
				const double Wide[2] = { High[0] - Low[0], High[1] - Low[1] };
				// The sides from each corner to the next: Low[1], High[0], High[1], Low[0].
				const TPair<int32, bool> Sides[] = { { 1, false }, { 0, true }, { 1, true }, { 0, false } };
				for (int32 Side = 0; Side < 4; ++Side)
				{
					const FPolygon Triangle = DreamCityGeometry::RingPolygon({ Middle, Was[Side], Was[(Side + 1) % 4] });
					if (DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection(Beyond, { Triangle })) > BoxSlack * 0.25)
					{
						const int32 Axis = Sides[Side].Key;
						const double By = FMath::Max(Wide[Axis] * BoxDrawIn, BoxLeastDrawIn);
						(Sides[Side].Value ? High[Axis] : Low[Axis]) += Sides[Side].Value ? -By : By;
					}
				}
			}
			if (!bFits)
			{
				continue;
			}
			FDreamCityHatch& Hatch = Out.AddDefaulted_GetRef();
			Hatch.Node = Node;
			Hatch.Outline = CornersOf();
			Hatch.Pattern = Junction.KeepClear == EDreamCityKeepClear::Grid ? EDreamCityHatchPattern::Grid : EDreamCityHatchPattern::Cross;
			Hatch.Bars = Along.GetRotated(45.0);
		}
		return Out;
	}
}
