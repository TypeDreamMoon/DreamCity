// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRegions.h"

#include "Algo/AnyOf.h"
#include "DreamCityCity.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityRandom.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTransit.h"

namespace DreamCityRegionsPrivate
{
	int32 RoundOf(const FDreamCityRegionDefinition& Region)
	{
		return Region.Opens == INDEX_NONE ? TNumericLimits<int32>::Max() : Region.Opens;
	}

	/** The point Distance along a polyline from its start, or from its end where bFromEnd -- before its first point or past its
	 *  last, on along the line of its first or last segment -- and the way along it there, level, pointing away from where it is
	 *  measured from. */
	FVector PointAlong(const TArray<FVector>& Points, const double Distance, const bool bFromEnd, FVector2D& OutAway)
	{
		const int32 Num = Points.Num();
		double Left = Distance;
		for (int32 Step = 0; Step + 1 < Num; ++Step)
		{
			const FVector& A = bFromEnd ? Points[Num - 1 - Step] : Points[Step];
			const FVector& B = bFromEnd ? Points[Num - 2 - Step] : Points[Step + 1];
			const double Length = FVector2D::Distance(FVector2D(A), FVector2D(B));
			OutAway = FVector2D(B - A).GetSafeNormal();
			if (Left <= Length || Step + 2 == Num)
			{
				return FMath::Lerp(A, B, Length > 0.0 ? (Step + 2 == Num ? Left / Length : FMath::Min(Left / Length, 1.0)) : 0.0);
			}
			Left -= Length;
		}
		OutAway = FVector2D::ZeroVector;
		return Num > 0 ? Points[0] : FVector::ZeroVector;
	}

	double LengthOf(const TArray<FVector>& Points)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Length += FVector2D::Distance(FVector2D(Points[Index]), FVector2D(Points[Index + 1]));
		}
		return Length;
	}

	/** How far along a polyline the point nearest Point is, cm. */
	double DistanceAlong(const TArray<FVector>& Points, const FVector2D& Point)
	{
		const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Points, /*bClosed*/ false);
		double Along = 0.0;
		for (int32 Index = 0; Index < Hit.Segment && Index + 1 < Points.Num(); ++Index)
		{
			Along += FVector2D::Distance(FVector2D(Points[Index]), FVector2D(Points[Index + 1]));
		}
		if (Points.IsValidIndex(Hit.Segment + 1))
		{
			Along += Hit.T * FVector2D::Distance(FVector2D(Points[Hit.Segment]), FVector2D(Points[Hit.Segment + 1]));
		}
		return Along;
	}

	bool IsOpenGround(const FDreamCityLot& Lot)
	{
		return Lot.Values.Contains(DreamCity::LotValues::Reserved) && (Lot.Use == TEXT("Park") || Lot.Use == TEXT("Plaza") || Lot.Use == TEXT("Square"));
	}

	FDreamCityBlockade& Add(TArray<FDreamCityBlockade>& Out, const EDreamCityBlockadeKind Kind, const FDreamCityId& Way, const FName Inside, const FName Outside,
		const int64 Which, const FVector& Location, const FVector2D& Across, const double Width)
	{
		FDreamCityBlockade& Blockade = Out.AddDefaulted_GetRef();
		Blockade.Id = DreamCity::Regions::BlockadeId(Way, Inside, Outside, Which);
		Blockade.Kind = Kind;
		Blockade.Inside = Inside;
		Blockade.Outside = Outside;
		Blockade.Way = Way;
		Blockade.Location = Location;
		Blockade.Across = Across.GetSafeNormal();
		Blockade.Width = float(Width);
		Blockade.MinZ = float(Location.Z - DreamCity::Regions::BlockadeBelow);
		Blockade.MaxZ = float(Location.Z + DreamCity::Regions::BlockadeAbove);
		return Blockade;
	}

	/** A straight run of a polyline's line offset to one side, from A to B, and the left of the polyline's way there. */
	struct FOffsetRun
	{
		FVector A;
		FVector B;
		FVector2D Left;
	};

	/** A polyline's line Offset to the left of its points' way, from From to To along it -- before its start or past its end
	 *  on along its first or last segment -- as straight runs, one along each segment it passes, each meeting the next
	 *  where their lines do: round a bend, no gap on its outside and no overlap on its inside. */
	void OffsetRuns(const TArray<FVector>& Points, const double From, const double To, const double Offset, TArray<FOffsetRun>& OutRuns)
	{
		TArray<FVector, TInlineAllocator<16>> Kept;
		for (const FVector& Point : Points)
		{
			if (Kept.IsEmpty() || FVector2D::Distance(FVector2D(Kept.Last()), FVector2D(Point)) > 1.0)
			{
				Kept.Add(Point);
			}
		}
		const int32 Segments = Kept.Num() - 1;
		if (Segments < 1 || To <= From)
		{
			return;
		}
		TArray<FVector2D, TInlineAllocator<16>> Ways;
		TArray<FVector2D, TInlineAllocator<16>> Lefts;
		TArray<double, TInlineAllocator<16>> Starts;
		double Run = 0.0;
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const FVector2D Way(Kept[Segment + 1] - Kept[Segment]);
			Starts.Add(Run);
			Run += Way.Size();
			Ways.Add(Way.GetSafeNormal());
			Lefts.Add(FVector2D(-Ways.Last().Y, Ways.Last().X));
		}
		Starts.Add(Run);
		// Where the offset lines of the segments either side of a point meet; turning nearly back on itself, none: the
		// segment's own line there.
		const auto Joint = [&Kept, &Lefts, Segments, Offset](const int32 Point, const int32 Segment)
		{
			if (Point > 0 && Point < Segments)
			{
				const double Meet = 1.0 + FVector2D::DotProduct(Lefts[Point - 1], Lefts[Point]);
				if (Meet > 0.2)
				{
					return FVector2D(Kept[Point]) + (Lefts[Point - 1] + Lefts[Point]) * (Offset / Meet);
				}
			}
			return FVector2D(Kept[Point]) + Lefts[Segment] * Offset;
		};
		for (int32 Segment = 0; Segment < Segments; ++Segment)
		{
			const double Low = Segment == 0 ? From : FMath::Max(From, Starts[Segment]);
			const double High = Segment + 1 == Segments ? To : FMath::Min(To, Starts[Segment + 1]);
			if (High <= Low)
			{
				continue;
			}
			const double Long = Starts[Segment + 1] - Starts[Segment];
			const auto On = [&](const double Along)
			{
				return FVector2D(Kept[Segment]) + Ways[Segment] * (Along - Starts[Segment]) + Lefts[Segment] * Offset;
			};
			const FVector2D A = Segment > 0 && Low <= Starts[Segment] ? Joint(Segment, Segment) : On(Low);
			const FVector2D B = Segment + 1 < Segments && High >= Starts[Segment + 1] ? Joint(Segment + 1, Segment) : On(High);
			// Turned back on itself, shorter than a centimetre: none.
			if (FVector2D::DotProduct(B - A, Ways[Segment]) <= 1.0)
			{
				continue;
			}
			const auto ZAt = [&](const double Along)
			{
				return FMath::Lerp(Kept[Segment].Z, Kept[Segment + 1].Z, Long > 0.0 ? FMath::Clamp((Along - Starts[Segment]) / Long, 0.0, 1.0) : 0.0);
			};
			OutRuns.Add({ FVector(A, ZAt(Low)), FVector(B, ZAt(High)), Lefts[Segment] });
		}
	}

	/** A fence along a way's line Offset to the left of its points' way, from From to To along it, as OffsetRuns lays it, in
	 *  pieces of at most FenceStretch, each facing Facing times the left there; Which the first's, the rest's on from it. */
	void FenceAlong(TArray<FDreamCityBlockade>& Out, const FDreamCitySubEdge& Way, const double From, const double To, const double Offset,
		const double Facing, const FName Inside, const FName Outside, const int64 Which)
	{
		TArray<FOffsetRun> Runs;
		OffsetRuns(Way.Points, From, To, Offset, Runs);
		int64 Count = 0;
		for (const FOffsetRun& Run : Runs)
		{
			const double Length = FVector2D::Distance(FVector2D(Run.A), FVector2D(Run.B));
			const int32 Pieces = FMath::Max(1, FMath::CeilToInt32(Length / DreamCity::Regions::FenceStretch));
			for (int32 Piece = 0; Piece < Pieces; ++Piece)
			{
				Add(Out, EDreamCityBlockadeKind::Fence, Way.Id, Inside, Outside, Which + Count++, FMath::Lerp(Run.A, Run.B, (Piece + 0.5) / Pieces),
					Run.Left * Facing, Length / Pieces);
			}
		}
	}

	/** Of the water's edges, the point nearest Point, and how far it is; none nearer than Within, Within. */
	double ToWater(const TConstArrayView<FDreamCityArea> Water, const FVector2D& Point, const double Within, FVector2D& OutEdge)
	{
		double Least = Within;
		const auto Ring = [&Point, &Least, &OutEdge](const TArray<FVector2D>& Points)
		{
			const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Points, /*bClosed*/ true);
			if (Points.IsValidIndex(Hit.Segment) && Hit.Distance < Least)
			{
				Least = Hit.Distance;
				OutEdge = FMath::Lerp(Points[Hit.Segment], Points[(Hit.Segment + 1) % Points.Num()], Hit.T);
			}
		};
		for (const FDreamCityArea& Area : Water)
		{
			Ring(Area.Outer.Points);
			for (const FDreamCityRing& Hole : Area.Holes)
			{
				Ring(Hole.Points);
			}
		}
		return Least;
	}

	/** The widest a bank is looked for, cm: a shore with no water so near has none to stop up. */
	constexpr double WidestBank = 5000.0;
}

namespace DreamCity::Regions
{
	bool OpensBefore(const TConstArrayView<FDreamCityRegionDefinition> Regions, const int32 A, const int32 B)
	{
		const int32 RoundA = DreamCityRegionsPrivate::RoundOf(Regions[A]);
		const int32 RoundB = DreamCityRegionsPrivate::RoundOf(Regions[B]);
		return RoundA != RoundB ? RoundA < RoundB : A < B;
	}

	FVector2D MiddleOf(const FDreamCityBlock& Block)
	{
		TArray<DreamCityGeometry::FPolygon> Parts;
		int32 Largest = INDEX_NONE;
		double Most = -1.0;
		for (const FDreamCityArea& Area : Block.Shape)
		{
			const DreamCityGeometry::FPolygon& Part = Parts.Add_GetRef(DreamCityGeometry::ToPolygon(Area));
			if (DreamCityGeometry::PointInPolygon(Block.Centroid, Part))
			{
				return Block.Centroid;
			}
			const double Size = DreamCityGeometry::PolygonArea(Part);
			if (Size > Most)
			{
				Most = Size;
				Largest = Parts.Num() - 1;
			}
		}
		if (Largest == INDEX_NONE)
		{
			return Block.Centroid;
		}
		const DreamCityGeometry::FPolygon& Part = Parts[Largest];
		const FBox2D Bounds = DreamCityGeometry::PolygonBounds(Part);
		const double Lines[] = { FMath::Clamp(Block.Centroid.Y, Bounds.Min.Y, Bounds.Max.Y), (Bounds.Min.Y + Bounds.Max.Y) * 0.5 };
		for (const double Y : Lines)
		{
			// Where the line crosses the part's rings, left to right; inside between the first and the second, and so on.
			TArray<double> Crossings;
			const auto Cross = [&Crossings, Y](const TArray<FVector2d>& Ring)
			{
				for (int32 Index = 0; Index < Ring.Num(); ++Index)
				{
					const FVector2d& A = Ring[Index];
					const FVector2d& B = Ring[(Index + 1) % Ring.Num()];
					if ((A.Y > Y) != (B.Y > Y))
					{
						Crossings.Add(A.X + (Y - A.Y) / (B.Y - A.Y) * (B.X - A.X));
					}
				}
			};
			Cross(Part.GetOuter().GetVertices());
			for (const UE::Geometry::FPolygon2d& Hole : Part.GetHoles())
			{
				Cross(Hole.GetVertices());
			}
			Crossings.Sort();
			double Widest = 0.0;
			FVector2D Middle = Block.Centroid;
			for (int32 Index = 0; Index + 1 < Crossings.Num(); Index += 2)
			{
				if (Crossings[Index + 1] - Crossings[Index] > Widest)
				{
					Widest = Crossings[Index + 1] - Crossings[Index];
					Middle = FVector2D((Crossings[Index] + Crossings[Index + 1]) * 0.5, Y);
				}
			}
			if (Widest > 0.0)
			{
				return Middle;
			}
		}
		return Block.Centroid;
	}

	void Assign(FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRegionDefinition> Regions, const TConstArrayView<int32> Of,
		TArray<FDreamCityDiagnostic>& OutDiagnostics)
	{
		Layout.Regions.Reset();
		Layout.RoadRegions.Reset();
		const TArray<FDreamCitySubEdge>& SubEdges = Layout.Network.SubEdges;

		// Each block's region, and of each sub-edge on a block's edge, or loose in it, the first to open of those either side.
		TMap<FDreamCityId, int32> RegionOfBlock;
		TArray<TArray<int32>> BlocksOf;
		BlocksOf.SetNum(Regions.Num());
		TArray<int32> RoadOf;
		RoadOf.Init(INDEX_NONE, SubEdges.Num());
		const auto Hold = [&RoadOf, Regions](const int32 SubEdge, const int32 Region)
		{
			if (RoadOf.IsValidIndex(SubEdge) && (RoadOf[SubEdge] == INDEX_NONE || OpensBefore(Regions, Region, RoadOf[SubEdge])))
			{
				RoadOf[SubEdge] = Region;
			}
		};
		for (int32 Index = 0; Index < Layout.Blocks.Num(); ++Index)
		{
			FDreamCityBlock& Block = Layout.Blocks[Index];
			const int32 Region = Of.IsValidIndex(Index) && Regions.IsValidIndex(Of[Index]) ? Of[Index] : INDEX_NONE;
			Block.Region = Region == INDEX_NONE ? NAME_None : Regions[Region].Id;
			if (Region == INDEX_NONE)
			{
				continue;
			}
			RegionOfBlock.Add(Block.Id, Region);
			BlocksOf[Region].Add(Index);
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				Hold(Side.SubEdge, Region);
			}
			for (const int32 Spike : Block.Spikes)
			{
				Hold(Spike, Region);
			}
		}
		TMultiMap<FDreamCityId, int32> SubEdgesOf;
		for (int32 SubEdge = 0; SubEdge < SubEdges.Num(); ++SubEdge)
		{
			if (RoadOf[SubEdge] != INDEX_NONE)
			{
				Layout.RoadRegions.Add(SubEdges[SubEdge].Id, Regions[RoadOf[SubEdge]].Id);
				SubEdgesOf.Add(SubEdges[SubEdge].Parent, SubEdge);
			}
		}

		// Each lot its block's region, and those of the stretches of road its fronts face: of the parent road edge a front
		// faces, the sub-edge nearest the front's middle.
		for (FDreamCityLot& Lot : Layout.Lots)
		{
			Lot.Region = NAME_None;
			Lot.FacesRegions.Reset();
			const double* Landmark = Lot.Values.Find(DreamCity::LotValues::Landmark);
			if (Landmark && *Landmark > 0.0)
			{
				continue;
			}
			if (const int32* Region = RegionOfBlock.Find(Lot.Face))
			{
				Lot.Region = Regions[*Region].Id;
			}
			const int32 Corners = Lot.Polygon.Num();
			for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Corners; ++Edge)
			{
				const FDreamCityLotEdge& Side = Lot.Edges[Edge];
				if (Side.Category != EDreamCityEdgeCategory::Front || !Side.Neighbor.IsValid())
				{
					continue;
				}
				const FVector2D Middle = (Lot.Polygon[Edge] + Lot.Polygon[(Edge + 1) % Corners]) * 0.5;
				int32 Nearest = INDEX_NONE;
				double Least = TNumericLimits<double>::Max();
				for (TMultiMap<FDreamCityId, int32>::TConstKeyIterator It = SubEdgesOf.CreateConstKeyIterator(Side.Neighbor); It; ++It)
				{
					const double Distance = DreamCityGeometry::ClosestOnPolyline(Middle, SubEdges[It.Value()].Points, /*bClosed*/ false).Distance;
					if (Distance < Least)
					{
						Least = Distance;
						Nearest = It.Value();
					}
				}
				if (Nearest != INDEX_NONE)
				{
					Lot.FacesRegions.AddUnique(Regions[RoadOf[Nearest]].Id);
				}
			}
		}

		// The regions: their blocks, and their shapes put together.
		for (int32 Index = 0; Index < Regions.Num(); ++Index)
		{
			FDreamCityRegion& Region = Layout.Regions.AddDefaulted_GetRef();
			Region.Id = Regions[Index].Id;
			Region.Opens = Regions[Index].Opens;
			TArray<DreamCityGeometry::FPolygon> Shapes;
			for (const int32 Block : BlocksOf[Index])
			{
				Region.Blocks.Add(Layout.Blocks[Block].Id);
				for (const FDreamCityArea& Area : Layout.Blocks[Block].Shape)
				{
					Shapes.Add(DreamCityGeometry::ToPolygon(Area));
				}
			}
			Region.Blocks.Sort();
			for (const DreamCityGeometry::FPolygon& Part : DreamCityGeometry::Union(Shapes))
			{
				Region.Outline.Add(DreamCityGeometry::ToArea(Part));
			}
			if (Region.Blocks.IsEmpty())
			{
				FDreamCityDiagnostic& Diagnostic = OutDiagnostics.AddDefaulted_GetRef();
				Diagnostic.Severity = EDreamCityDiagnosticSeverity::Warning;
				Diagnostic.Code = TEXT("DCT6121");
				Diagnostic.Message = FString::Printf(TEXT("region %s takes no block: no block's middle is where it says"), *Region.Id.ToString());
				Diagnostic.Line = Regions[Index].Position.Line;
				Diagnostic.Column = Regions[Index].Position.Column;
			}
		}
	}

	FDreamCityId BlockadeId(const FDreamCityId& Way, const FName Inside, const FName Outside, const int64 Which)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Id(Way).Text(Inside.ToString()).Text(Outside.ToString()).Int(Which).Build();
	}

	FName RegionAt(const TConstArrayView<FDreamCityRegion> Regions, const FVector2D& Point)
	{
		for (const FDreamCityRegion& Region : Regions)
		{
			for (const FDreamCityArea& Part : Region.Outline)
			{
				if (DreamCityGeometry::PointInPolygon(Point, DreamCityGeometry::ToPolygon(Part)))
				{
					return Region.Id;
				}
			}
		}
		return NAME_None;
	}

	bool IsNoneOpen(const TConstArrayView<FDreamCityRegion> Regions, const int32 NoneOpens, const TFunctionRef<bool(FName)> IsOpen)
	{
		return NoneOpens == INDEX_NONE || Algo::AnyOf(Regions, [NoneOpens, &IsOpen](const FDreamCityRegion& Region)
		{
			return Region.Opens != INDEX_NONE && Region.Opens >= NoneOpens && IsOpen(Region.Id);
		});
	}

	void Blockades(FDreamCityLayout& Layout, const TConstArrayView<FDreamCityRegionDefinition> Regions, const TConstArrayView<FDreamCityRoadClass> Classes)
	{
		using namespace DreamCityRegionsPrivate;
		Layout.Blockades.Reset();
		Layout.NoneOpens = INDEX_NONE;
		if (Regions.IsEmpty())
		{
			return;
		}
		TMap<FName, int32> IndexOf;
		for (int32 Index = 0; Index < Regions.Num(); ++Index)
		{
			IndexOf.Add(Regions[Index].Id, Index);
		}
		// A region opening in a round before another's: two of one round are open together, nothing between them stopped up.
		const auto Earlier = [&IndexOf, Regions](const FName A, const FName B)
		{
			const int32* IndexA = IndexOf.Find(A);
			const int32* IndexB = IndexOf.Find(B);
			return IndexA && IndexB && RoundOf(Regions[*IndexA]) < RoundOf(Regions[*IndexB]);
		};
		const FDreamCityNetwork& Network = Layout.Network;
		const auto KindOf = [&Network](const int32 SubEdge)
		{
			const int32 Parent = Network.SubEdges.IsValidIndex(SubEdge) ? Network.SubEdges[SubEdge].ParentIndex : INDEX_NONE;
			return Network.ParentEdges.IsValidIndex(Parent) ? Network.ParentEdges[Parent].Kind : EDreamCityRoadKind::Road;
		};
		// A bridge -- a road on the ground from a shore to a shore, beside no block -- is the way across between its banks: of
		// the region opening first of the roads and banks at its two ends.
		TMap<int32, FName> Bridges;
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			const FDreamCitySubEdge& Road = Network.SubEdges[SubEdge];
			if (Road.Layer != 0 || KindOf(SubEdge) != EDreamCityRoadKind::Road || Layout.RoadRegions.Contains(Road.Id))
			{
				continue;
			}
			FName First = NAME_None;
			int32 Shores = 0;
			for (const int32 End : { Road.StartNode, Road.EndNode })
			{
				bool bShore = false;
				for (const FDreamCityNodeLink& Link : Network.Nodes.IsValidIndex(End) ? TConstArrayView<FDreamCityNodeLink>(Network.Nodes[End].Links) : TConstArrayView<FDreamCityNodeLink>())
				{
					bShore = bShore || KindOf(Link.SubEdge) == EDreamCityRoadKind::Water;
					const FName* Region = Link.SubEdge != SubEdge && Network.SubEdges.IsValidIndex(Link.SubEdge) ? Layout.RoadRegions.Find(Network.SubEdges[Link.SubEdge].Id) : nullptr;
					if (Region && (First.IsNone() || Earlier(*Region, First)))
					{
						First = *Region;
					}
				}
				Shores += bShore ? 1 : 0;
			}
			if (Shores == 2 && !First.IsNone())
			{
				Bridges.Add(SubEdge, First);
			}
		}
		const auto RoadOf = [&Layout, &Network, &Bridges](const int32 SubEdge)
		{
			const FName* Region = Network.SubEdges.IsValidIndex(SubEdge) ? Layout.RoadRegions.Find(Network.SubEdges[SubEdge].Id) : nullptr;
			const FName* Bridge = Region ? nullptr : Bridges.Find(SubEdge);
			return Region ? *Region : Bridge ? *Bridge : NAME_None;
		};
		// How many sides of blocks of a region each sub-edge is, a spike two: one, and the ground beyond it is of no region --
		// past the city's edge, or a block of none. Beyond a shore or a wall's face is water or wall, no ground, and either
		// side of a bridge: held as if by two.
		TMap<int32, int32> Held;
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			const EDreamCityRoadKind Kind = KindOf(SubEdge);
			if (Kind == EDreamCityRoadKind::Water || Kind == EDreamCityRoadKind::Wall || Bridges.Contains(SubEdge))
			{
				Held.Add(SubEdge, 2);
			}
		}
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			if (Block.Region.IsNone())
			{
				continue;
			}
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				++Held.FindOrAdd(Side.SubEdge);
			}
			for (const int32 Spike : Block.Spikes)
			{
				Held.FindOrAdd(Spike) += 2;
			}
		}
		// The ground of no region is open with the first region to reach it, all of it one: so, from the earliest round of
		// the regions whose blocks have a side on it. A region opening later is stopped up from it.
		int32 NoneOpens = TNumericLimits<int32>::Max();
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			const int32* Index = Block.Region.IsNone() ? nullptr : IndexOf.Find(Block.Region);
			if (Index && Algo::AnyOf(Block.Sides, [&Held](const FDreamCityBlockSide& Side) { return Held.FindRef(Side.SubEdge) < 2; }))
			{
				NoneOpens = FMath::Min(NoneOpens, RoundOf(Regions[*Index]));
			}
		}
		const auto StreetLineOf = [&Network](const int32 SubEdge)
		{
			return Network.SubEdges[SubEdge].Width * 0.5 + Network.SubEdges[SubEdge].Sidewalk;
		};
		// Or whose roads reach it, no block between: a road with its street line out past the city's edge or a road no block of
		// a region holds, running along it with its kerb beyond -- not only meeting it at a node, a junction on it. Water and
		// walls are no ground. Of each such road, on which side of its way the ground of no region is: 1 its left, -1 its right.
		TMap<int32, double> OnNone;
		{
			TArray<TPair<int32, FBox2D>> NoneSides;
			for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
			{
				const FDreamCitySubEdge& Side = Network.SubEdges[SubEdge];
				const EDreamCityRoadKind Kind = KindOf(SubEdge);
				if (Side.Layer == 0 && Kind != EDreamCityRoadKind::Water && Kind != EDreamCityRoadKind::Wall
					&& (RoadOf(SubEdge).IsNone() || Held.FindRef(SubEdge) < 2))
				{
					FBox2D Box(ForceInit);
					for (const FVector& Point : Side.Points)
					{
						Box += FVector2D(Point);
					}
					NoneSides.Add({ SubEdge, Box });
				}
			}
			// How near two ways come, from the points of each to the other but the ends of either at a node of both -- ways of a
			// network meet at their nodes alone -- and on which side of the first's way the other is there: 1 its left, -1 its
			// right.
			const auto Apart = [&Network](const int32 A, const int32 B, double& OutSide)
			{
				double Least = TNumericLimits<double>::Max();
				const TArray<FVector>& Along = Network.SubEdges[A].Points;
				for (const bool bFromA : { true, false })
				{
					const FDreamCitySubEdge& From = Network.SubEdges[bFromA ? A : B];
					const FDreamCitySubEdge& To = Network.SubEdges[bFromA ? B : A];
					for (int32 Point = 0; Point < From.Points.Num(); ++Point)
					{
						const int32 Node = Point == 0 ? From.StartNode : Point == From.Points.Num() - 1 ? From.EndNode : INDEX_NONE;
						if (Node != INDEX_NONE && (Node == To.StartNode || Node == To.EndNode))
						{
							continue;
						}
						const FVector2D Here(From.Points[Point]);
						const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Here, To.Points, false);
						if (Hit.Distance >= Least || !To.Points.IsValidIndex(Hit.Segment + 1))
						{
							continue;
						}
						Least = Hit.Distance;
						const FVector2D There = FMath::Lerp(FVector2D(To.Points[Hit.Segment]), FVector2D(To.Points[Hit.Segment + 1]), Hit.T);
						// A's way there, and the way from it to B.
						const int32 Segment = bFromA ? FMath::Min(Point, Along.Num() - 2) : Hit.Segment;
						const FVector2D Way(Along[Segment + 1] - Along[Segment]);
						OutSide = FVector2D::CrossProduct(Way, bFromA ? There - Here : Here - There) >= 0.0 ? 1.0 : -1.0;
					}
				}
				return Least;
			};
			for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
			{
				const FDreamCitySubEdge& Road = Network.SubEdges[SubEdge];
				const int32* Index = IndexOf.Find(RoadOf(SubEdge));
				const double Line = StreetLineOf(SubEdge);
				if (!Index || Road.Layer != 0 || KindOf(SubEdge) != EDreamCityRoadKind::Road || Line <= 0.0)
				{
					continue;
				}
				FBox2D Box(ForceInit);
				for (const FVector& Point : Road.Points)
				{
					Box += FVector2D(Point);
				}
				Box = Box.ExpandBy(Line);
				double Nearest = Line - 1.0;
				for (const TPair<int32, FBox2D>& Side : NoneSides)
				{
					double Beyond = 0.0;
					const double Distance = Side.Key != SubEdge && Box.Intersect(Side.Value) ? Apart(SubEdge, Side.Key, Beyond) : Nearest;
					if (Distance < Nearest)
					{
						Nearest = Distance;
						NoneOpens = FMath::Min(NoneOpens, RoundOf(Regions[*Index]));
						OnNone.Add(SubEdge, Beyond);
					}
				}
			}
		}
		// Kept, for a game's rounds to open it by (UDreamCityData::NoneOpens): none where no region with a round is beside it.
		Layout.NoneOpens = NoneOpens == TNumericLimits<int32>::Max() ? INDEX_NONE : NoneOpens;
		const auto AfterNone = [&IndexOf, Regions, NoneOpens](const FName Region)
		{
			const int32* Index = IndexOf.Find(Region);
			return Index && RoundOf(Regions[*Index]) > NoneOpens;
		};
		// The way a sub-edge leaves a node at one of its ends, level.
		const auto Leaving = [&Network](const int32 Edge, const int32 From)
		{
			const TArray<FVector>& Points = Network.SubEdges[Edge].Points;
			const bool bStart = Network.SubEdges[Edge].StartNode == From;
			return Points.Num() < 2 ? FVector2D::ZeroVector
				: FVector2D(bStart ? Points[1] - Points[0] : Points[Points.Num() - 2] - Points.Last()).GetSafeNormal();
		};
		// How far along a road from a node at one of its ends its street lines are clear of those of the node's other
		// roads: past where its street line on the side of each meets that one's -- far out in a sharp corner, near the middle
		// in a wide one. A road running on nearly straight from it reaches across none of it.
		const auto StreetLineAt = [&Network, &Leaving, &StreetLineOf](const int32 NodeIndex, const int32 SubEdge)
		{
			double Reach = 0.0;
			if (Network.Nodes.IsValidIndex(NodeIndex) && Network.SubEdges.IsValidIndex(SubEdge))
			{
				const FVector2D Along = Leaving(SubEdge, NodeIndex);
				for (const FDreamCityNodeLink& Link : Network.Nodes[NodeIndex].Links)
				{
					if (Link.SubEdge != SubEdge && Network.SubEdges.IsValidIndex(Link.SubEdge))
					{
						const FVector2D Other = Leaving(Link.SubEdge, NodeIndex);
						const double Sine = FMath::Abs(FVector2D::CrossProduct(Along, Other));
						if (Sine >= 0.25)
						{
							Reach = FMath::Max(Reach, (StreetLineOf(Link.SubEdge) + StreetLineOf(SubEdge) * FVector2D::DotProduct(Along, Other)) / Sine);
						}
					}
				}
			}
			return Reach;
		};
		// How far along a shore from a node at one of its ends the street lines of the node's roads out over the water are clear
		// of the water's edge too, Bank out from the shore the way Out: a bridge aslant, leaning over the bank, reaches out
		// farther along it there than along the shore.
		const auto BankLineAt = [&Network, &Leaving, &StreetLineOf, &KindOf](const int32 NodeIndex, const int32 SubEdge, const FVector2D& Out, const double Bank)
		{
			double Reach = 0.0;
			const FVector2D Along = Leaving(SubEdge, NodeIndex);
			for (const FDreamCityNodeLink& Link : Network.Nodes[NodeIndex].Links)
			{
				if (Link.SubEdge == SubEdge || !Network.SubEdges.IsValidIndex(Link.SubEdge)
					|| KindOf(Link.SubEdge) == EDreamCityRoadKind::Water || KindOf(Link.SubEdge) == EDreamCityRoadKind::Wall)
				{
					continue;
				}
				const FVector2D Other = Leaving(Link.SubEdge, NodeIndex);
				const double Sine = FVector2D::CrossProduct(Along, Other);
				if (FMath::Abs(Sine) >= 0.25 && FVector2D::DotProduct(Out, Other) > 0.0)
				{
					const double Lean = -FVector2D::CrossProduct(Out, Other) * FMath::Sign(Sine);
					Reach = FMath::Max(Reach, (StreetLineOf(Link.SubEdge) + Bank * Lean) / FMath::Abs(Sine));
				}
			}
			return Reach;
		};

		// Road: at each junction, across each road of a region opening later than the earliest of its roads there, or than
		// the ground of no region where the junction is on it; and so across a bank, the promenade along a shore, as the
		// block beside it is.
		// Of each road stopped up at a junction, how far along it from there, and the region let in up to it, none from the
		// ground of no region; and whether it is a bank.
		struct FStop { double Along; FName Inside; bool bBank; };
		TMap<TPair<int32, int32>, FStop> Stops;
		// At a junction, each of its roads to stop up there, the region let in up to it, and how far the street lines it is
		// stopped past reach out from the junction's middle.
		const auto ForEachStopped = [&](const int32 NodeIndex, const TFunctionRef<void(const FDreamCityNodeLink&, FName, double)> Visit)
		{
			const FDreamCityNode& Node = Network.Nodes[NodeIndex];
			if (Node.Layer != 0 || Node.Links.Num() < 2)
			{
				return;
			}
			FName First = NAME_None;
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				const FName Region = RoadOf(Link.SubEdge);
				if (!Region.IsNone() && (First.IsNone() || Earlier(Region, First)))
				{
					First = Region;
				}
			}
			// How far the earliest region's roads there reach out from the junction's middle: their street lines.
			double Reach = 0.0;
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				if (RoadOf(Link.SubEdge) == First)
				{
					Reach = FMath::Max(Reach, StreetLineOf(Link.SubEdge));
				}
			}
			// Whether the junction is on the ground of no region: on the city's edge, or a road there no block of a region
			// holds; and how far the street lines of the edge reach -- a road out past it runs on from the one stopped up.
			bool bOnNone = false;
			double NoneReach = 0.0;
			const auto IsNoneSide = [&Held, &RoadOf](const int32 SubEdge) { return RoadOf(SubEdge).IsNone() || Held.FindRef(SubEdge) < 2; };
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				if (IsNoneSide(Link.SubEdge))
				{
					bOnNone = true;
					NoneReach = RoadOf(Link.SubEdge).IsNone() ? NoneReach : FMath::Max(NoneReach, StreetLineOf(Link.SubEdge));
				}
			}
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				const FName Region = RoadOf(Link.SubEdge);
				const bool bAfterFirst = !Region.IsNone() && Earlier(First, Region);
				const bool bAfterNone = bOnNone && !IsNoneSide(Link.SubEdge) && AfterNone(Region);
				if (bAfterFirst || bAfterNone)
				{
					Visit(Link, bAfterFirst ? First : NAME_None, bAfterFirst ? Reach : NoneReach);
				}
			}
		};
		// Which ends of which roads are stopped up: a road too short to stop up past the street lines at both its ends is stopped
		// at its middle from each; at one alone, on up to the street lines at its other.
		TSet<TPair<int32, int32>> StoppedEnds;
		for (int32 NodeIndex = 0; NodeIndex < Network.Nodes.Num(); ++NodeIndex)
		{
			ForEachStopped(NodeIndex, [&StoppedEnds, NodeIndex](const FDreamCityNodeLink& Link, FName, double) { StoppedEnds.Add({ NodeIndex, Link.SubEdge }); });
		}
		for (int32 NodeIndex = 0; NodeIndex < Network.Nodes.Num(); ++NodeIndex)
		{
			ForEachStopped(NodeIndex, [&](const FDreamCityNodeLink& Link, const FName Inside, const double Reach)
			{
				const FName Region = RoadOf(Link.SubEdge);
				const FDreamCitySubEdge& Road = Network.SubEdges[Link.SubEdge];
				const double Length = LengthOf(Road.Points);
				FVector2D Away;
				if (KindOf(Link.SubEdge) == EDreamCityRoadKind::Water)
				{
					// A bank: past the street lines of the roads there -- a bridge, a street ending at the water -- along the shore
					// and along the water's edge both, and RoadBlockadeIn on, from the shore to the water's edge and half a
					// blockade's depth past either.
					const double AtShore = StreetLineAt(NodeIndex, Link.SubEdge);
					double Stopped = FMath::Min(AtShore + RoadBlockadeIn, Length * 0.5);
					FVector OnShore = PointAlong(Road.Points, Stopped, !Link.bLeaves, Away);
					FVector2D Edge;
					double Bank = ToWater(Layout.Water, FVector2D(OnShore), WidestBank, Edge);
					if (Bank < WidestBank && Bank > 0.0)
					{
						const double AtEdge = BankLineAt(NodeIndex, Link.SubEdge, (Edge - FVector2D(OnShore)) / Bank, Bank);
						if (AtEdge > AtShore)
						{
							Stopped = FMath::Min(AtEdge + RoadBlockadeIn, Length * 0.5);
							OnShore = PointAlong(Road.Points, Stopped, !Link.bLeaves, Away);
							Bank = ToWater(Layout.Water, FVector2D(OnShore), WidestBank, Edge);
						}
					}
					if (Bank < WidestBank && Bank > 0.0)
					{
						// Stopped up as a road is: the ground beside it, from the corner on to it, kept as along a road.
						Stops.Add({ NodeIndex, Link.SubEdge }, { Stopped, Inside, true });
						const FVector2D Middle = FMath::Lerp(FVector2D(OnShore), Edge, 0.5);
						Add(Layout.Blockades, EDreamCityBlockadeKind::Road, Road.Id, Inside, Region, Link.bLeaves ? 0 : 1, FVector(Middle, OnShore.Z), Away, Bank + BlockadeDepth);
					}
					return;
				}
				// A city's edge is no way in: nothing to stop up across nothing.
				if (Road.Width + 2.0 * Road.Sidewalk <= 0.0)
				{
					return;
				}
				// Past the earlier roads' street lines, and where it meets one aslant, past where its own cross theirs: kerb to
				// kerb all of it beyond the junction -- short of the street lines at its other end, or its middle where it is
				// stopped up there too.
				const int32 Far = Link.bLeaves ? Road.EndNode : Road.StartNode;
				const double Furthest = StoppedEnds.Contains({ Far, Link.SubEdge }) ? Length * 0.5 : FMath::Max(Length - StreetLineAt(Far, Link.SubEdge), Length * 0.5);
				const double Stopped = FMath::Min(FMath::Max(Reach, StreetLineAt(NodeIndex, Link.SubEdge)) + RoadBlockadeIn, Furthest);
				Stops.Add({ NodeIndex, Link.SubEdge }, { Stopped, Inside, false });
				const FVector Location = PointAlong(Road.Points, Stopped, !Link.bLeaves, Away);
				Add(Layout.Blockades, EDreamCityBlockadeKind::Road, Road.Id, Inside, Region, Link.bLeaves ? 0 : 1, Location, Away, Road.Width + 2.0 * Road.Sidewalk);
			});
		}

		// Where a block's street line along a side meets the next side's at one of its ends: how far along the side from that
		// end, past it where the corner is beyond the node; and the next side, how far along it, and the way out of the block
		// from it there. Sides running on straight meet at the node.
		struct FCorner
		{
			double Along = 0.0;
			int32 Next = INDEX_NONE;
			double NextAlong = 0.0;
			bool bStraight = false;
			FVector2D Out = FVector2D::ZeroVector;
		};
		const auto CornerAt = [&Network, &Leaving, &StreetLineOf](const FDreamCityBlockSide& Side, const bool bAtEnd)
		{
			FCorner Corner;
			const FDreamCitySubEdge& Way = Network.SubEdges[Side.SubEdge];
			const int32 NodeIndex = bAtEnd ? Way.EndNode : Way.StartNode;
			const TArray<FDreamCityNodeLink>* Links = Network.Nodes.IsValidIndex(NodeIndex) ? &Network.Nodes[NodeIndex].Links : nullptr;
			const int32 Here = Links ? Links->IndexOfByPredicate([&Side, bAtEnd](const FDreamCityNodeLink& Link) { return Link.SubEdge == Side.SubEdge && Link.bLeaves != bAtEnd; }) : INDEX_NONE;
			if (Here == INDEX_NONE || Links->Num() < 2)
			{
				return Corner;
			}
			// The block lies counter-clockwise of the side leaving the node where it is on the right of its points and they leave
			// it, or on their left and they come in to it: the next side round it, the next link that way.
			const bool bTurning = (*Links)[Here].bLeaves == Side.bRight;
			const int32 Count = Links->Num();
			Corner.Next = (*Links)[(Here + (bTurning ? 1 : Count - 1)) % Count].SubEdge;
			const FVector2D U = Leaving(Side.SubEdge, NodeIndex);
			const FVector2D V = Leaving(Corner.Next, NodeIndex);
			const FVector2D InA = bTurning ? FVector2D(-U.Y, U.X) : FVector2D(U.Y, -U.X);
			const FVector2D InB = bTurning ? FVector2D(V.Y, -V.X) : FVector2D(-V.Y, V.X);
			Corner.Out = -InB;
			const double LineA = StreetLineOf(Side.SubEdge);
			const double LineB = StreetLineOf(Corner.Next);
			const double Sine = FVector2D::CrossProduct(U, V);
			if (FMath::Abs(Sine) < 0.1)
			{
				Corner.bStraight = FVector2D::DotProduct(U, V) < 0.0;
				return Corner;
			}
			const FVector2D Between = InB * LineB - InA * LineA;
			const double Least = -(LineA + LineB);
			Corner.Along = FMath::Max(FVector2D::CrossProduct(Between, V) / Sine, Least);
			Corner.NextAlong = FMath::Max(FVector2D::CrossProduct(Between, U) / Sine, Least);
			return Corner;
		};

		// Fence: along a road of an earlier region, the gaps between the fronts of a later block's lots facing it -- from
		// where its street line meets those of the block's sides either side, the whole of it where none faces it -- and the
		// fronts of its open ground; and along a later block's side on the ground of no region, the whole of it, on the far
		// side of the road.
		TMap<FDreamCityId, TArray<const FDreamCityLot*>> LotsOf;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (!Lot.Region.IsNone())
			{
				LotsOf.FindOrAdd(Lot.Face).Add(&Lot);
			}
		}
		// The fronts of lots along a road's stretch, as stretches along it, each with its lot; open ground's apart.
		struct FStretch { double From; double To; const FDreamCityLot* Lot; };
		const auto FrontsAlong = [](const TArray<const FDreamCityLot*>* Lots, const FDreamCitySubEdge& Way, const double StreetLine, TArray<FStretch>& OutFronts, TArray<FStretch>& OutOpen)
		{
			for (const FDreamCityLot* Lot : Lots ? TConstArrayView<const FDreamCityLot*>(*Lots) : TConstArrayView<const FDreamCityLot*>())
			{
				const int32 Corners = Lot->Polygon.Num();
				for (int32 Edge = 0; Edge < Lot->Edges.Num() && Edge < Corners; ++Edge)
				{
					if (Lot->Edges[Edge].Category != EDreamCityEdgeCategory::Front || Lot->Edges[Edge].Neighbor != Way.Parent)
					{
						continue;
					}
					const FVector2D A = Lot->Polygon[Edge];
					const FVector2D B = Lot->Polygon[(Edge + 1) % Corners];
					// Only a front along this stretch of the parent road.
					if (DreamCityGeometry::ClosestOnPolyline((A + B) * 0.5, Way.Points, false).Distance > StreetLine + 300.0)
					{
						continue;
					}
					if (IsOpenGround(*Lot))
					{
						const double AlongA = DistanceAlong(Way.Points, A);
						const double AlongB = DistanceAlong(Way.Points, B);
						OutOpen.Add({ FMath::Min(AlongA, AlongB), FMath::Max(AlongA, AlongB), Lot });
						continue;
					}
					// Only where it stands on the street line: back from it -- a corner lot's cut-off corner -- it leaves the
					// block's ground before it open to the road, a way in even between the lot's own fronts.
					const double BackA = DreamCityGeometry::ClosestOnPolyline(A, Way.Points, false).Distance - StreetLine;
					const double BackB = DreamCityGeometry::ClosestOnPolyline(B, Way.Points, false).Distance - StreetLine;
					if (BackA > LeastGap && BackB > LeastGap)
					{
						continue;
					}
					const bool bWhole = BackA <= LeastGap && BackB <= LeastGap;
					const FVector2D From = BackA > LeastGap ? FMath::Lerp(A, B, (BackA - LeastGap) / (BackA - BackB)) : A;
					const FVector2D To = BackB > LeastGap ? FMath::Lerp(A, B, (LeastGap - BackA) / (BackB - BackA)) : B;
					const double AlongA = DistanceAlong(Way.Points, From);
					const double AlongB = DistanceAlong(Way.Points, To);
					OutFronts.Add({ FMath::Min(AlongA, AlongB), FMath::Max(AlongA, AlongB), bWhole ? Lot : nullptr });
				}
			}
			OutFronts.Sort([](const FStretch& A, const FStretch& B) { return A.From < B.From; });
		};
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			if (Block.Region.IsNone())
			{
				continue;
			}
			const TArray<const FDreamCityLot*>* Lots = LotsOf.Find(Block.Id);
			for (const FDreamCityBlockSide& Side : Block.Sides)
			{
				const FName Road = RoadOf(Side.SubEdge);
				// Along a road of an earlier region; or on the ground of no region, the road -- the city's edge, of no width,
				// or one no other block of a region holds -- the block's own and the ground beyond it open before it.
				const bool bAlongEarlier = !Road.IsNone() && Earlier(Road, Block.Region);
				const bool bOnNone = !bAlongEarlier && Held.FindRef(Side.SubEdge) < 2 && AfterNone(Block.Region);
				const FDreamCitySubEdge& Way = Network.SubEdges[Side.SubEdge];
				const double StreetLine = StreetLineOf(Side.SubEdge);
				const double Length = LengthOf(Way.Points);
				// The block's side of the road: to the left of its points' way, or to their right.
				const double Facing = Side.bRight ? 1.0 : -1.0;
				if (!bAlongEarlier && !bOnNone)
				{
					// Along a road stopped up at a corner of the block, the block opening later than the region let in up to
					// its blockade: from the corner on along its street line to the blockade, in the gaps the fronts of the
					// block's lots along it leave, open ground's no front -- or, a road too short to stop up past the corner,
					// back from the blockade's end to the corner. Whatever stands beside it, the block's, kept from those let in.
					for (const bool bAtEnd : { false, true })
					{
						const FStop* Stop = Stops.Find({ bAtEnd ? Way.EndNode : Way.StartNode, Side.SubEdge });
						if (!Stop || !(Stop->Inside.IsNone() ? AfterNone(Block.Region) : Earlier(Stop->Inside, Block.Region)))
						{
							continue;
						}
						const double Corner = CornerAt(Side, bAtEnd).Along;
						// From and Until along it from the corner's end.
						const auto Lay = [&](const double From, const double Until)
						{
							const int64 Which = (int64(GetTypeHash(Block.Id)) << 32) + (FMath::RoundToInt64(From / 100.0) * 2 + (bAtEnd ? 1 : 0)) * 4096;
							FenceAlong(Layout.Blockades, Way, bAtEnd ? Length - Until : From, bAtEnd ? Length - From : Until, Facing * StreetLine, Facing,
								Stop->Inside, Block.Region, Which);
						};
						if (Stop->Along < Corner)
						{
							Lay(Stop->Along, Corner);
							continue;
						}
						TArray<FStretch> Fronts;
						TArray<FStretch> Open;
						FrontsAlong(Lots, Way, StreetLine, Fronts, Open);
						for (FStretch& Front : Fronts)
						{
							Front = bAtEnd ? FStretch{ Length - Front.To, Length - Front.From, Front.Lot } : Front;
						}
						Fronts.Sort([](const FStretch& A, const FStretch& B) { return A.From < B.From; });
						const double To = Stop->Along + BlockadeDepth * 0.5;
						double Reached = Corner;
						for (const FStretch& Front : Fronts)
						{
							if (FMath::Min(Front.From, To) - Reached >= LeastGap)
							{
								Lay(Reached, FMath::Min(Front.From, To));
							}
							Reached = FMath::Max(Reached, Front.To);
						}
						if (To - Reached >= LeastGap)
						{
							Lay(Reached, To);
						}
					}
					continue;
				}
				// A fence from From to To along the road, facing the block: on the block's street line, or half a blockade's
				// depth past the far one, on the ground beyond whatever stands along the edge.
				const auto FenceAt = [&](const double From, const double To, const FDreamCityLot* Before, const FDreamCityLot* After)
				{
					// The lots either side of it and where along the road it starts, to the metre, and which piece: one of its own.
					const int64 Which = (int64(GetTypeHash(Before ? Before->Id : FDreamCityId())) ^ (int64(GetTypeHash(After ? After->Id : FDreamCityId())) << 32))
						+ FMath::RoundToInt64(From / 100.0) * 4096;
					FenceAlong(Layout.Blockades, Way, From, To, Facing * (bOnNone ? -(StreetLine + BlockadeDepth * 0.5) : StreetLine), Facing,
						bOnNone ? NAME_None : Road, Block.Region, Which);
				};
				if (bOnNone)
				{
					// From the street lines of the roads at its ends.
					const double Start = FMath::Min(StreetLineAt(Way.StartNode, Side.SubEdge), Length * 0.5);
					const double End = FMath::Max(Length - StreetLineAt(Way.EndNode, Side.SubEdge), Start);
					if (End - Start >= LeastGap)
					{
						FenceAt(Start, End, nullptr, nullptr);
					}
					continue;
				}
				// From corner to corner of the block's street lines.
				const FCorner AtStart = CornerAt(Side, /*bAtEnd*/ false);
				const FCorner AtEnd = CornerAt(Side, /*bAtEnd*/ true);
				const double Start = FMath::Min(AtStart.Along, Length * 0.5);
				const double End = FMath::Max(Length - AtEnd.Along, Start);
				// Where the next side runs on straight from it, along a road fenced too whose street line is nearer the block's
				// middle, or one stopped up at the corner, the step between the two street lines.
				for (const FCorner* Corner : { &AtStart, &AtEnd })
				{
					if (!Corner->bStraight || !Network.SubEdges.IsValidIndex(Corner->Next))
					{
						continue;
					}
					const int32 NodeIndex = Corner == &AtStart ? Way.StartNode : Way.EndNode;
					const double NextLine = StreetLineOf(Corner->Next);
					const FName NextRoad = RoadOf(Corner->Next);
					const bool bNextFenced = !NextRoad.IsNone() && Earlier(NextRoad, Block.Region);
					const FStop* NextStop = Stops.Find({ NodeIndex, Corner->Next });
					if ((bNextFenced && StreetLine - NextLine >= LeastGap) || (NextStop && !NextStop->bBank && FMath::Abs(StreetLine - NextLine) >= LeastGap))
					{
						const FVector2D In = -Corner->Out;
						const FVector2D Across = Leaving(Side.SubEdge, NodeIndex);
						const FVector2D At = FVector2D(Network.Nodes[NodeIndex].Position) + In * ((StreetLine + NextLine) * 0.5);
						Add(Layout.Blockades, EDreamCityBlockadeKind::Fence, Way.Id, Road, Block.Region, Corner == &AtStart ? -1 : -2,
							FVector(At, Network.Nodes[NodeIndex].Position.Z), Across, FMath::Abs(StreetLine - NextLine) + BlockadeDepth);
					}
				}
				TArray<FStretch> Fronts;
				TArray<FStretch> Open;
				FrontsAlong(Lots, Way, StreetLine, Fronts, Open);
				// The gaps from Start to End the fronts leave, each up to the next front not covered by the ones before it;
				// a gap between a lot's own fronts round a bend is no way in.
				double Reached = Start;
				const FDreamCityLot* Last = nullptr;
				for (const FStretch& Front : Fronts)
				{
					if (FMath::Min(Front.From, End) - Reached >= LeastGap && (Last == nullptr || Last != Front.Lot))
					{
						FenceAt(Reached, FMath::Min(Front.From, End), Last, Front.Lot);
					}
					if (Front.To > Reached)
					{
						Reached = Front.To;
						Last = Front.Lot;
					}
				}
				if (End - Reached >= LeastGap)
				{
					FenceAt(Reached, End, Last, nullptr);
				}
				for (const FStretch& Ground : Open)
				{
					if (Ground.To - Ground.From >= LeastGap)
					{
						FenceAt(Ground.From, Ground.To, Ground.Lot, Ground.Lot);
					}
				}
			}
		}

		// Fence: along a road of a region opening after the ground of no region, its kerb out past the city's edge, the whole of
		// it on that ground, half a blockade's depth past its street line -- at either end on past the node to where it meets the
		// one along the road going on there, round a bend away from it: no gap on the outside of the bend.
		for (const TPair<int32, double>& Each : OnNone)
		{
			const FName Region = RoadOf(Each.Key);
			if (!AfterNone(Region))
			{
				continue;
			}
			const FDreamCitySubEdge& Way = Network.SubEdges[Each.Key];
			const double Offset = StreetLineOf(Each.Key) + BlockadeDepth * 0.5;
			const auto Past = [&](const int32 NodeIndex)
			{
				if (!Network.Nodes.IsValidIndex(NodeIndex))
				{
					return 0.0;
				}
				// Out to the ground of no region from the road there, and from the road going on.
				const FVector2D U = Leaving(Each.Key, NodeIndex);
				const FVector2D Forward = Way.StartNode == NodeIndex ? U : -U;
				const FVector2D Out = FVector2D(-Forward.Y, Forward.X) * Each.Value;
				for (const FDreamCityNodeLink& Link : Network.Nodes[NodeIndex].Links)
				{
					if (Link.SubEdge == Each.Key || !Network.SubEdges.IsValidIndex(Link.SubEdge)
						|| Network.SubEdges[Link.SubEdge].ParentIndex != Way.ParentIndex)
					{
						continue;
					}
					const FVector2D V = Leaving(Link.SubEdge, NodeIndex);
					FVector2D On(-V.Y, V.X);
					On = FVector2D::DotProduct(On, Out) < 0.0 ? -On : On;
					const double Meet = 1.0 + FVector2D::DotProduct(Out, On);
					return Meet > 0.2 ? FMath::Clamp(FVector2D::DotProduct((Out + On) * (Offset / Meet) - Out * Offset, -U), 0.0, Offset) : 0.0;
				}
				return 0.0;
			};
			FenceAlong(Layout.Blockades, Way, -Past(Way.StartNode), LengthOf(Way.Points) + Past(Way.EndNode), Each.Value * Offset, -Each.Value,
				NAME_None, Region, int64(1) << 40);
		}

		// Walkway: where a way on foot off the ground crosses from a region into a later one.
		TSet<FName> Foot;
		for (const FDreamCityRoadClass& Class : Classes)
		{
			if (Class.Street.bFoot)
			{
				Foot.Add(Class.Name);
			}
		}
		const auto RegionUnder = [&](const FVector2D& Point)
		{
			for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
			{
				const FDreamCitySubEdge& Road = Network.SubEdges[SubEdge];
				if (Road.Layer == 0 && DreamCityGeometry::ClosestOnPolyline(Point, Road.Points, false).Distance <= Road.Width * 0.5 + Road.Sidewalk)
				{
					const FName Region = RoadOf(SubEdge);
					if (!Region.IsNone())
					{
						return Region;
					}
				}
			}
			return RegionAt(Layout.Regions, Point);
		};
		for (const FDreamCitySubEdge& Way : Network.SubEdges)
		{
			if (Way.Layer == 0 || !Foot.Contains(Way.Class) || Way.Points.Num() < 2)
			{
				continue;
			}
			const double Length = LengthOf(Way.Points);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / WalkwayStep));
			FVector2D Away;
			FName Was = RegionUnder(FVector2D(PointAlong(Way.Points, 0.0, false, Away)));
			int32 Crossings = 0;
			for (int32 Step = 1; Step <= Steps; ++Step)
			{
				const FVector At = PointAlong(Way.Points, Length * Step / Steps, false, Away);
				const FName Now = RegionUnder(FVector2D(At));
				if (!Was.IsNone() && !Now.IsNone() && (Earlier(Was, Now) || Earlier(Now, Was)))
				{
					const bool bInto = Earlier(Was, Now);
					Add(Layout.Blockades, EDreamCityBlockadeKind::Walkway, Way.Id, bInto ? Was : Now, bInto ? Now : Was, Crossings++, At, bInto ? Away : -Away, Way.Width);
				}
				Was = Now.IsNone() ? Was : Now;
			}
		}
	}

	void StationBlockades(const FDreamCityTransit& Transit, const TConstArrayView<FDreamCityRegion> Regions,
		const TFunctionRef<TArray<FDreamCityId>(const FDreamCityStationGate&)> FlapsOf, TArray<FDreamCityBlockade>& OutBlockades)
	{
		using namespace DreamCityRegionsPrivate;
		if (Regions.IsEmpty())
		{
			return;
		}
		for (const FDreamCityStation& Station : Transit.Stations)
		{
			if (!Station.Gates.IsEmpty())
			{
				// A row: the gates of one hall lot facing one way.
				TArray<TArray<const FDreamCityStationGate*>> Rows;
				for (const FDreamCityStationGate& Gate : Station.Gates)
				{
					TArray<const FDreamCityStationGate*>* Row = Rows.FindByPredicate([&Gate](const TArray<const FDreamCityStationGate*>& Each)
					{
						return Each[0]->Lot == Gate.Lot && FVector::DotProduct(Each[0]->Facing, Gate.Facing) > 0.99;
					});
					(Row ? *Row : Rows.AddDefaulted_GetRef()).Add(&Gate);
				}
				for (int32 Index = 0; Index < Rows.Num(); ++Index)
				{
					const TArray<const FDreamCityStationGate*>& Row = Rows[Index];
					FVector Middle = FVector::ZeroVector;
					for (const FDreamCityStationGate* Gate : Row)
					{
						Middle += Gate->Location;
					}
					Middle /= Row.Num();
					const FVector2D Through(Row[0]->Facing);
					const FVector2D Along(-Through.Y, Through.X);
					double Low = TNumericLimits<double>::Max();
					double High = -TNumericLimits<double>::Max();
					for (const FDreamCityStationGate* Gate : Row)
					{
						const double At = FVector2D::DotProduct(FVector2D(Gate->Location - Middle), Along);
						Low = FMath::Min(Low, At - Gate->Width * 0.5);
						High = FMath::Max(High, At + Gate->Width * 0.5);
					}
					const FName Inside = RegionAt(Regions, FVector2D(Middle) + Through * 500.0);
					// Into the station: against the way out of the hall.
					FDreamCityBlockade& Blockade = Add(OutBlockades, EDreamCityBlockadeKind::Gate, Station.Id, Inside, NAME_None, Index, Middle, -Through, High - Low);
					for (const FDreamCityStationGate* Gate : Row)
					{
						for (const FDreamCityId& Flap : FlapsOf(*Gate))
						{
							Blockade.Pieces.AddUnique(Flap);
						}
					}
				}
				continue;
			}
			// No gates: the foot of each way out.
			for (int32 Index = 0; Index < Station.Exits.Num(); ++Index)
			{
				const FDreamCityStationExit& Exit = Station.Exits[Index];
				const FName Inside = RegionAt(Regions, FVector2D(Exit.Ground) + FVector2D(Exit.Facing) * 300.0);
				Add(OutBlockades, EDreamCityBlockadeKind::Gate, Station.Id, Inside, NAME_None, 100 + Index, Exit.Ground, -FVector2D(Exit.Facing), Exit.Width);
			}
		}
	}

	bool BlockadePiece(const FDreamCityBlockade& Blockade, const int32 Gates, const uint64 SeedRoot, FDreamCityStreetPiece& OutPiece)
	{
		const FVector Along(Blockade.Across.GetSafeNormal(), 0.0);
		if (Blockade.Width <= 0.0f || Along.IsNearlyZero())
		{
			return false;
		}
		FDreamCityStreetPiece Piece;
		Piece.Points = { Blockade.Location - Along * (BlockadeDepth * 0.5), Blockade.Location + Along * (BlockadeDepth * 0.5) };
		Piece.Stations = { 0.0, BlockadeDepth };
		Piece.Right = Blockade.Width * 0.5;
		FDreamCityRoadSection& Section = Piece.Section;
		Section.Id = Blockade.Id;
		Section.Seed = DreamCity::SeedFor(SeedRoot, Blockade.Id);
		Section.Width = Blockade.Width;
		Section.Length = BlockadeDepth;
		Section.Road = FDreamCityDeformCurve::Through(Piece.Points, Piece.Stations);
		Section.Right = Piece.Right;
		Section.Layer = Blockade.Kind == EDreamCityBlockadeKind::Walkway ? 1 : 0;
		Section.Values.Add(DreamCity::RoadValues::Width, Blockade.Width);
		Section.Values.Add(DreamCity::RoadValues::Length, BlockadeDepth);
		Section.Values.Add(DreamCity::RoadValues::Layer, Section.Layer);
		Section.Values.Add(DreamCity::RoadValues::Lanes, Gates);
		OutPiece = MoveTemp(Piece);
		return true;
	}
}
