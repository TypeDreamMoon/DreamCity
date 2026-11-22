// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityViaducts.h"

#include "DreamCityCeilings.h"
#include "DreamCityData.h"
#include "DreamCityDecks.h"
#include "DreamCityGeometry.h"
#include "DreamCityGores.h"
#include "DreamCityLayout.h"
#include "DreamCityTerrain.h"
#include "DreamCityStationStairs.h"
#include "DreamCityTransit.h"
#include "DreamCityWalkways.h"
#include "Misc/Optional.h"

namespace DreamCityViaductsPrivate
{
	using DreamCityGeometry::FPolygon;

	/** A deck is walked this finely for where its piers may stand, cm. */
	constexpr double PierStep = 50.0;

	/** A pier's column stands at least this far off the lanes under its deck, cm. */
	constexpr double PierMargin = 50.0;

	/** A pier's column is this long along the road, cm; across it, this share of the deck's width, within these limits. */
	constexpr double ColumnLength = 200.0;
	constexpr double ColumnShare = 0.15;
	constexpr double ColumnLeast = 150.0;
	constexpr double ColumnMost = 400.0;

	/** The cap under the deck that the column carries: how deep, how long along the road, and this share of the deck's width
	 *  across it at least. */
	constexpr double CapDepth = 80.0;
	constexpr double CapLength = 300.0;
	constexpr double CapShare = 0.6;

	/** A pier stands this far into the ground, cm. */
	constexpr double Footing = 50.0;

	/** A deck's column is this wide each way, cm. */
	constexpr double DeckColumn = 80.0;

	/** A parapet is left open this much wider than the way on foot that comes through it, cm. */
	constexpr double ParapetGap = 50.0;

	/** How near a deck's edge a way on foot has to cross it to come through its parapet, in plan and in height, cm. */
	constexpr double ParapetReach = 300.0;
	constexpr double ParapetHeight = 150.0;

	/** A railing stands along a cutting's wall where it drops more than this to the road below, cm. */
	constexpr double RailingDrop = 100.0;

	/** How far into the ground a wall standing on it reaches -- a fill's, a cutting's outside, a node's edge on the ground --
	 *  so it meets the land however finely that is drawn, cm. */
	constexpr double WallFoot = 50.0;

	/** How far a road's paving stands over its surface's points, cm: a sidewalk's, a way's for people on foot. */
	constexpr double PavingLift = 1.0;

	/** A raised node's edges are looked at in pieces no longer than this, to find where a road carries on along them, cm. */
	constexpr double EdgePiece = 200.0;

	/** How near a road's edge or end an edge of a raised node's face lies where the road carries on along it, and how far
	 *  beyond an edge the face's own pieces reach where the face carries on across it, cm. */
	constexpr double CarriedOn = 5.0;

	/** A junction on the ground that rises to meet a raised road has a parapet where its edge stands this high and more, cm. */
	constexpr double OnGroundParapet = 100.0;

	/** A pier whose footprint is covered more than this by lanes stands on them. */
	constexpr double LaneShare = 0.1;

	/** How far either side of its line a way people walk keeps a column off however narrow it says it is, cm: a person's
	 *  width and a little. A road's pier keeps off the way's whole width; a way on foot's slender column only this. */
	constexpr double WalkwayHalfLeast = 60.0;

	/** A column whose footprint, grown by WalkwayClearance, is covered more than this by a way people walk stands on it:
	 *  next to nothing, so that only a sliver of rounding is let by. */
	constexpr double WalkedShare = 0.01;
	constexpr double WalkwayClearance = 20.0;

	/** Rows closer than this are one, cm. */
	constexpr double SameRow = 1e-3;

	/** A track's bed, how wide and how high above its deck, and a rail's half width, cm; its top is DreamCity::RailTop. */
	constexpr double RailBedWidth = 300.0;
	constexpr double RailBedHeight = 25.0;
	constexpr double RailHalfWidth = 4.0;

	/** How far over the road a rail laid flush in it at a level crossing stands, cm. */
	constexpr double FlushRail = 1.0;

	/** The outer edges of a road's surface, street line to street line, row by row; the carriageway's where it has no sidewalk. */
	void OuterEdges(const FDreamCityRoadSurface& Road, const TArray<FVector>*& OutLeft, const TArray<FVector>*& OutRight)
	{
		const int32 Rows = FMath::Min(Road.Carriageway.Left.Num(), Road.Carriageway.Right.Num());
		OutLeft = !Road.LeftSidewalk.IsEmpty() && Road.LeftSidewalk.Left.Num() == Rows ? &Road.LeftSidewalk.Left : &Road.Carriageway.Left;
		OutRight = !Road.RightSidewalk.IsEmpty() && Road.RightSidewalk.Right.Num() == Rows ? &Road.RightSidewalk.Right : &Road.Carriageway.Right;
	}

	/** A raised road's deck as drawn: the middle of its carriageway row by row, how far along that is, and how wide the
	 *  surface is there. */
	struct FDeck
	{
		TArray<FVector> Centre;
		TArray<double> Width;
		TArray<double> Station;

		double Length() const
		{
			return Station.IsEmpty() ? 0.0 : Station.Last();
		}

		FVector At(const double Along, FVector2D& OutDirection, double& OutWidth) const
		{
			int32 Segment = 0;
			while (Segment + 2 < Centre.Num() && Station[Segment + 1] <= Along)
			{
				++Segment;
			}
			const double Span = Station[Segment + 1] - Station[Segment];
			const double T = Span > 0 ? FMath::Clamp((Along - Station[Segment]) / Span, 0.0, 1.0) : 0.0;
			OutDirection = FVector2D(Centre[Segment + 1] - Centre[Segment]).GetSafeNormal();
			OutWidth = FMath::Lerp(Width[Segment], Width[Segment + 1], T);
			return FMath::Lerp(Centre[Segment], Centre[Segment + 1], T);
		}
	};

	FDeck DeckOf(const FDreamCityRoadSurface& Road)
	{
		FDeck Deck;
		const FDreamCityRoadStrip& Carriageway = Road.Carriageway;
		const TArray<FVector>* Left = nullptr;
		const TArray<FVector>* Right = nullptr;
		OuterEdges(Road, Left, Right);
		const int32 Rows = FMath::Min(Carriageway.Left.Num(), Carriageway.Right.Num());
		for (int32 Row = 0; Row < Rows; ++Row)
		{
			const FVector Middle = (Carriageway.Left[Row] + Carriageway.Right[Row]) * 0.5;
			if (!Deck.Centre.IsEmpty() && FVector2D::Distance(FVector2D(Deck.Centre.Last()), FVector2D(Middle)) < SameRow)
			{
				continue;
			}
			Deck.Station.Add(Deck.Centre.IsEmpty() ? 0.0 : Deck.Station.Last() + FVector2D::Distance(FVector2D(Deck.Centre.Last()), FVector2D(Middle)));
			Deck.Centre.Add(Middle);
			Deck.Width.Add(FVector2D::Distance(FVector2D((*Left)[Row]), FVector2D((*Right)[Row])));
		}
		return Deck;
	}

	TArray<FVector2D> Outline(const FDreamCityRoadStrip& Strip)
	{
		TArray<FVector2D> Ring;
		for (const FVector& Point : Strip.Left)
		{
			Ring.Emplace(Point.X, Point.Y);
		}
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Ring.Emplace(Strip.Right[Index].X, Strip.Right[Index].Y);
		}
		return Ring;
	}

	/** The corners of a rectangle Length along Direction and Across the way across it, about Centre. */
	TArray<FVector2D> Rectangle(const FVector2D& Centre, const FVector2D& Direction, const double Length, const double Across)
	{
		const FVector2D Side(-Direction.Y, Direction.X);
		const FVector2D Along = Direction * (Length * 0.5);
		const FVector2D Over = Side * (Across * 0.5);
		return { Centre - Along - Over, Centre + Along - Over, Centre + Along + Over, Centre - Along + Over };
	}

	/** The lanes of the roads near a raised one on the ground and on the layers below Below, the faces of the junctions
	 *  there and the ways people walk along and across them: where a pier is kept off. A median is no lane. bWhole takes
	 *  each road whole, street line to street line, median and sidewalks with it, and no walkway: what a fill may not stand
	 *  on. */
	class FLanes
	{
	public:
		FLanes(const FDreamCityLayout& Layout, const FBox2D& Reach, const bool bWhole = false, const int32 Below = 1)
		{
			const FDreamCityNetwork& Network = Layout.Network;
			const FDreamCityStreets& Streets = Layout.Streets;
			const auto Under = [Below](const int32 Layer) { return Layer >= 0 && Layer < Below; };
			for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
			{
				const FDreamCityRoadSurface& Road = Streets.Roads[Index];
				if (!Under(Network.SubEdges[Index].Layer) || Road.Carriageway.IsEmpty())
				{
					continue;
				}
				// A raised road below is kept off whole: a pier through its median would go through its deck.
				const bool bRoadWhole = bWhole || Network.SubEdges[Index].Layer > 0;
				TArray<FVector2D> Ring = Outline(Road.Carriageway);
				if (bRoadWhole)
				{
					const TArray<FVector>* Left = nullptr;
					const TArray<FVector>* Right = nullptr;
					OuterEdges(Road, Left, Right);
					Ring.Reset();
					for (const FVector& Point : *Left)
					{
						Ring.Add(FVector2D(Point));
					}
					for (int32 Point = Right->Num() - 1; Point >= 0; --Point)
					{
						Ring.Add(FVector2D((*Right)[Point]));
					}
				}
				FBox2D Box(ForceInit);
				for (const FVector2D& Point : Ring)
				{
					Box += Point;
				}
				if (!Reach.Intersect(Box))
				{
					continue;
				}
				TArray<FPolygon> Lanes = { DreamCityGeometry::RingPolygon(Ring) };
				if (!bRoadWhole && !Road.Median.IsEmpty())
				{
					TArray<FPolygon> Median;
					for (const FDreamCityRoadStrip& Piece : Road.Median)
					{
						Median.Add(DreamCityGeometry::RingPolygon(Outline(Piece)));
					}
					Lanes = DreamCityGeometry::Difference(Lanes, Median);
				}
				Add(Lanes);
			}
			for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
			{
				const FDreamCityJunction& Junction = Streets.Junctions[Node];
				if (!Under(Network.Nodes[Node].Layer))
				{
					continue;
				}
				for (const TArray<FVector2D>& Taper : Junction.Tapers)
				{
					Add({ DreamCityGeometry::RingPolygon(Taper) });
				}
				if (Junction.Polygon.Num() < 3)
				{
					continue;
				}
				FBox2D Box(ForceInit);
				for (const FVector2D& Point : Junction.Polygon)
				{
					Box += Point;
				}
				if (Reach.Intersect(Box))
				{
					Add(DreamCityGeometry::Union({ DreamCityGeometry::RingPolygon(Junction.Polygon) }));
				}
			}
			// And, taking the lanes alone, the ways people walk there -- a road's sidewalks, the corners round its junctions, its
			// crossings: each as wide as it is (FDreamCityWalkway::Width), what a road's pier keeps off; and its line alone,
			// WalkwayHalfLeast either side, what a way on foot's slender column keeps off. A fill, taking roads whole, has
			// their sidewalks already.
			if (bWhole)
			{
				return;
			}
			TMap<FDreamCityId, int32> LayerOf;
			for (const FDreamCitySubEdge& Sub : Network.SubEdges)
			{
				LayerOf.Add(Sub.Id, Sub.Layer);
			}
			for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
			{
				const bool bOnFoot = Walk.Kind == EDreamCityWalkwayKind::Sidewalk || Walk.Kind == EDreamCityWalkwayKind::Corner || Walk.Kind == EDreamCityWalkwayKind::Crossing;
				const int32* Layer = LayerOf.Find(Walk.SubEdge);
				if (!bOnFoot || Walk.Points.Num() < 2 || !Layer || !Under(*Layer))
				{
					continue;
				}
				const double Half = FMath::Max(Walk.Width * 0.5, WalkwayHalfLeast);
				TArray<FVector2D> Line;
				FBox2D Box(ForceInit);
				for (const FVector& Point : Walk.Points)
				{
					Line.Add(FVector2D(Point));
					Box += FVector2D(Point);
				}
				if (Reach.Intersect(Box.ExpandBy(Half)))
				{
					OnWalks.Add(DreamCityGeometry::Buffer(Line, /*bClosed=*/false, Half));
					OnWalkLines.Add(DreamCityGeometry::Buffer(Line, /*bClosed=*/false, WalkwayHalfLeast));
				}
			}
		}

		/** Whether lanes cover more of the footprint than a pier may stand on. */
		bool Covers(const FPolygon& Footprint) const
		{
			return OnLanes.Covers(Footprint, LaneShare);
		}

		/** Whether a column's footprint stands on a way people walk: a road's pier on any of its width, a way on foot's on its
		 *  line. */
		bool Walked(const FPolygon& Footprint, const bool bFoot) const
		{
			return (bFoot ? OnWalkLines : OnWalks).Covers(Footprint, WalkedShare);
		}

	private:
		/** Polygons, and the bounds of each. */
		struct FKeptOff
		{
			TArray<FPolygon> Polygons;
			TArray<FBox2D> Bounds;

			void Add(TConstArrayView<FPolygon> Added)
			{
				for (const FPolygon& Polygon : Added)
				{
					Polygons.Add(Polygon);
					Bounds.Add(DreamCityGeometry::PolygonBounds(Polygon));
				}
			}

			/** Whether they cover more than Share of the footprint. */
			bool Covers(const FPolygon& Footprint, const double Share) const
			{
				if (Polygons.IsEmpty())
				{
					return false;
				}
				const FBox2D Box = DreamCityGeometry::PolygonBounds(Footprint);
				double Covered = 0;
				for (int32 Index = 0; Index < Polygons.Num(); ++Index)
				{
					if (Bounds[Index].Intersect(Box))
					{
						Covered += DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, { Polygons[Index] }));
					}
				}
				return Covered > DreamCityGeometry::PolygonArea(Footprint) * Share;
			}
		};

		void Add(TConstArrayView<FPolygon> Added)
		{
			OnLanes.Add(Added);
		}

		FKeptOff OnLanes;
		FKeptOff OnWalks;
		FKeptOff OnWalkLines;
	};

	/** The height of the ground drawn at a point: the land of the block it lies in, else the ground road nearest it, else 0. */
	class FGround
	{
	public:
		FGround(const FDreamCityLayout& InLayout, const TConstArrayView<double> InLandZ)
			: Layout(InLayout)
			, LandZ(InLandZ)
		{
			for (const FDreamCityBlock& Block : Layout.Blocks)
			{
				FBox2D& Box = BlockBounds.Emplace_GetRef(ForceInit);
				for (const FDreamCityArea& Area : Block.Shape)
				{
					for (const FVector2D& Point : Area.Outer.Points)
					{
						Box += Point;
					}
				}
			}
		}

		double At(const FVector2D& Point) const
		{
			if (Layout.Ground.IsSet())
			{
				return Layout.Ground.At(Point);
			}
			for (int32 Block = 0; Block < Layout.Blocks.Num() && Block < LandZ.Num(); ++Block)
			{
				if (!BlockBounds[Block].IsInside(Point))
				{
					continue;
				}
				for (const FDreamCityArea& Area : Layout.Blocks[Block].Shape)
				{
					if (DreamCityGeometry::PointInPolygon(Point, DreamCityGeometry::ToPolygon(Area)))
					{
						return LandZ[Block];
					}
				}
			}
			double Nearest = TNumericLimits<double>::Max();
			double Z = 0;
			for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
			{
				if (Edge.Layer != 0 || !Layout.Network.ParentEdges.IsValidIndex(Edge.ParentIndex) || Layout.Network.ParentEdges[Edge.ParentIndex].Kind != EDreamCityRoadKind::Road)
				{
					continue;
				}
				const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Point, Edge.Points, false);
				if (Hit.Distance < Nearest)
				{
					Nearest = Hit.Distance;
					Z = DreamCityGeometry::PointAtParam(Edge.Points, false, Hit.Param()).Z;
				}
			}
			return Z;
		}

	private:
		const FDreamCityLayout& Layout;
		TConstArrayView<double> LandZ;
		TArray<FBox2D> BlockBounds;
	};

	/** A box's sides, and its underside if asked: Length along Direction and Across it, from Bottom to Top. */
	void AddBox(FDreamCitySurfaceMesh& Out, const FVector2D& Centre, const FVector2D& Direction, const double Length, const double Across, const double Bottom, const double Top, const bool bUnderside)
	{
		const TArray<FVector2D> Corners = Rectangle(Centre, Direction, Length, Across);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FVector2D& A = Corners[Index];
			const FVector2D& B = Corners[(Index + 1) % 4];
			const FVector2D Along = (B - A).GetSafeNormal();
			// The corners wind counter-clockwise, so the outside of a side is to the right of walking it.
			const FVector Outward(Along.Y, -Along.X, 0.0);
			Out.AddPolygon({ FVector(A, Bottom), FVector(B, Bottom), FVector(B, Top), FVector(A, Top) }, Outward,
				FVector(Along, 0.0), FVector::UpVector, FVector(A, Bottom));
		}
		if (bUnderside)
		{
			Out.AddPolygon({ FVector(Corners[0], Bottom), FVector(Corners[1], Bottom), FVector(Corners[2], Bottom), FVector(Corners[3], Bottom) }, FVector::DownVector);
		}
	}

	/** A parapet on a deck's edge from P to Q, DeckParapet high and DeckParapetThickness thick toward Inward's side of the edge:
	 *  its outer face, its top and its inner face; and its ends where asked, where the run of it starts or stops. */
	/** Square to an edge running Way, on Inward's side of it. */
	FVector2D ParapetSide(const FVector2D& Way, const FVector2D& Inward)
	{
		const FVector2D Side(-Way.Y, Way.X);
		return FVector2D::DotProduct(Side, Inward) < 0 ? -Side : Side;
	}

	void AddParapet(FDreamCitySurfaceMesh& Out, const FVector& P, const FVector& Q, const FVector2D& Inward, const bool bCapStart, const bool bCapEnd)
	{
		const FVector2D Way = FVector2D(Q - P).GetSafeNormal();
		if (Way.IsNearlyZero())
		{
			return;
		}
		const FVector2D Side = ParapetSide(Way, Inward);
		const FVector In(Side * DreamCity::DeckParapetThickness, 0.0);
		const FVector Up(0.0, 0.0, DreamCity::DeckParapet);
		const FVector Along(Way, 0.0);
		Out.AddPolygon({ P, Q, Q + Up, P + Up }, FVector(-Side, 0.0), Along, FVector::UpVector, P);
		Out.AddPolygon({ P + Up, Q + Up, Q + Up + In, P + Up + In }, FVector::UpVector, Along, FVector(Side, 0.0), P + Up);
		Out.AddPolygon({ Q + In, P + In, P + In + Up, Q + In + Up }, FVector(Side, 0.0), -Along, FVector::UpVector, Q + In);
		if (bCapStart)
		{
			Out.AddPolygon({ P + In, P, P + Up, P + In + Up }, -Along);
		}
		if (bCapEnd)
		{
			Out.AddPolygon({ Q, Q + In, Q + In + Up, Q + Up }, Along);
		}
	}

	/** Where two parapets meet at Joint turning away from the side they stand on, their inner faces part: the wedge between,
	 *  its top and its face, so nothing shows through between them. Turning the other way, their inner faces cross. */
	void AddParapetJoint(FDreamCitySurfaceMesh& Out, const FVector& Joint, const FVector2D& WayA, const FVector2D& InwardA, const FVector2D& WayB, const FVector2D& InwardB)
	{
		const FVector2D SideA = ParapetSide(WayA, InwardA);
		const FVector2D SideB = ParapetSide(WayB, InwardB);
		if (FVector2D::DotProduct(WayB, SideA) > -1e-3)
		{
			return;
		}
		const FVector A = Joint + FVector(SideA * DreamCity::DeckParapetThickness, 0.0);
		const FVector B = Joint + FVector(SideB * DreamCity::DeckParapetThickness, 0.0);
		const FVector Up(0.0, 0.0, DreamCity::DeckParapet);
		Out.AddPolygon({ Joint + Up, A + Up, B + Up }, FVector::UpVector);
		Out.AddPolygon({ A, B, B + Up, A + Up }, FVector((SideA + SideB).GetSafeNormal(), 0.0));
	}

	/** Parapets along a run of edge pieces, each with whether one stands there: a run's ends capped where it starts and stops,
	 *  and the wedge filled where two that stand meet turning away from the side they stand on. */
	void AddParapets(FDreamCitySurfaceMesh& Out, TConstArrayView<FVector> From, TConstArrayView<FVector> To, TConstArrayView<FVector2D> Inward, TConstArrayView<bool> Stands, const bool bLoop)
	{
		const int32 Count = Stands.Num();
		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!Stands[Index])
			{
				continue;
			}
			const bool bBefore = Index > 0 ? Stands[Index - 1] : bLoop && Stands[Count - 1];
			const bool bAfter = Index + 1 < Count ? Stands[Index + 1] : bLoop && Stands[0];
			AddParapet(Out, From[Index], To[Index], Inward[Index], !bBefore, !bAfter);
			const int32 Next = (Index + 1) % Count;
			if (bAfter && FVector::Dist(To[Index], From[Next]) < 1.0)
			{
				AddParapetJoint(Out, To[Index], FVector2D(To[Index] - From[Index]).GetSafeNormal(), Inward[Index], FVector2D(To[Next] - From[Next]).GetSafeNormal(), Inward[Next]);
			}
		}
	}

	void AddPier(FDreamCitySurfaceMesh& Out, const FDreamCityPier& Pier)
	{
		const double Bottom = Pier.Foot.Z - Footing;
		if (Pier.bFoot)
		{
			// A way on foot's: a slender column up to its slab.
			AddBox(Out, FVector2D(Pier.Foot), Pier.Along, DreamCity::FootColumn, DreamCity::FootColumn, Bottom, Pier.Top, /*bUnderside=*/false);
			return;
		}
		const double Across = FMath::Clamp(Pier.DeckWidth * ColumnShare, ColumnLeast, ColumnMost);
		const double CapBottom = Pier.Top - CapDepth;
		const FVector2D At(Pier.Foot.X, Pier.Foot.Y);
		AddBox(Out, At, Pier.Along, ColumnLength, Across, Bottom, CapBottom, /*bUnderside=*/false);
		AddBox(Out, At, Pier.Along, CapLength, FMath::Max(Across, Pier.DeckWidth * CapShare), CapBottom, Pier.Top, /*bUnderside=*/true);
	}

	/** The slab under one raised road's surfaces: its underside, its two edges, and its ends where the road ends there; where
	 *  it stands on a fill (Solid, row by row), a wall along each edge down to the ground drawn under it, an abutment across
	 *  where the fill meets the slab, and a wall across an end. A parapet along each edge, on the slab or on the fill, but
	 *  where ParapetAt says the edge lies against a face the road carries on into. A way on foot's slab is FootDeckThickness
	 *  deep. */
	void AddSlab(FDreamCitySurfaceMesh& Out, const DreamCity::FDreamCityRaisedRows& Raised, const bool bCloseStart, const bool bCloseEnd,
		const TFunctionRef<double(const FVector2D&)> GroundAt, const TFunctionRef<bool(const FVector&)> ParapetAt, const bool bFoot)
	{
		const TArray<FVector>* Left = &Raised.Left;
		const TArray<FVector>* Right = &Raised.Right;
		const TArray<bool>& Solid = Raised.Solid;
		const int32 Rows = FMath::Min(Left->Num(), Right->Num());
		if (Rows < 2)
		{
			return;
		}
		const FVector Drop(0.0, 0.0, -DreamCity::DeckThicknessOf(bFoot));
		const auto IsSolid = [&Solid](const int32 Row) { return Solid.IsValidIndex(Row) && Solid[Row]; };
		const auto Down = [&GroundAt](const FVector& Point) { return FVector(Point.X, Point.Y, FMath::Min(Point.Z, GroundAt(FVector2D(Point)))); };
		// A wall from the road's edge, or the slab's underside, down into the ground, A to B along its top, facing Facing.
		const auto AddWall = [&Out, &Down](const FVector& A, const FVector& B, const FVector2D& Facing)
		{
			if (A.Z - Down(A).Z < 1.0 && B.Z - Down(B).Z < 1.0)
			{
				return;
			}
			const FVector Foot(0.0, 0.0, WallFoot);
			const FVector2D Along = FVector2D(B - A).GetSafeNormal();
			Out.AddPolygon({ Down(A) - Foot, Down(B) - Foot, B, A }, FVector(Facing, 0.0), FVector(Along, 0.0), FVector::UpVector, Down(A) - Foot);
		};
		for (const bool bLeft : { true, false })
		{
			const TArray<FVector>& Edge = bLeft ? *Left : *Right;
			const TArray<FVector>& Opposite = bLeft ? *Right : *Left;
			TArray<FVector> From;
			TArray<FVector> To;
			TArray<FVector2D> Inward;
			TArray<bool> Stands;
			for (int32 Row = 0; Row + 1 < Rows; ++Row)
			{
				From.Add(Edge[Row]);
				To.Add(Edge[Row + 1]);
				Inward.Add(FVector2D(Opposite[Row] - Edge[Row]).GetSafeNormal());
				Stands.Add(ParapetAt((Edge[Row] + Edge[Row + 1]) * 0.5));
			}
			AddParapets(Out, From, To, Inward, Stands, false);
		}
		double Station = 0;
		for (int32 Row = 0; Row + 1 < Rows; ++Row)
		{
			const FVector& L0 = (*Left)[Row];
			const FVector& L1 = (*Left)[Row + 1];
			const FVector& R0 = (*Right)[Row];
			const FVector& R1 = (*Right)[Row + 1];
			if (IsSolid(Row) && IsSolid(Row + 1))
			{
				AddWall(L0, L1, FVector2D(L0 - R0).GetSafeNormal());
				AddWall(R1, R0, FVector2D(R0 - L0).GetSafeNormal());
				Station += FVector2D::Distance(FVector2D(L0), FVector2D(L1));
				continue;
			}
			// Where a fill meets the slab, an abutment across under it, facing the slab's way.
			if (IsSolid(Row) != IsSolid(Row + 1))
			{
				const int32 Fill = IsSolid(Row) ? Row : Row + 1;
				const FVector2D Way = FVector2D(((*Left)[Row + 1] + (*Right)[Row + 1]) - ((*Left)[Row] + (*Right)[Row])).GetSafeNormal();
				AddWall((*Right)[Fill] + Drop, (*Left)[Fill] + Drop, IsSolid(Row) ? Way : -Way);
			}
			Out.AddPolygon({ L0 + Drop, R0 + Drop, R1 + Drop, L1 + Drop }, FVector::DownVector);
			const FVector2D AlongLeft = FVector2D(L1 - L0).GetSafeNormal();
			const FVector2D AlongRight = FVector2D(R1 - R0).GetSafeNormal();
			if (!AlongLeft.IsNearlyZero())
			{
				Out.AddPolygon({ L0, L0 + Drop, L1 + Drop, L1 }, FVector(FVector2D(L0 - R0).GetSafeNormal(), 0.0), FVector(AlongLeft, 0.0), FVector::UpVector, L0, FVector2D(Station, 0.0));
			}
			if (!AlongRight.IsNearlyZero())
			{
				Out.AddPolygon({ R0, R0 + Drop, R1 + Drop, R1 }, FVector(FVector2D(R0 - L0).GetSafeNormal(), 0.0), FVector(AlongRight, 0.0), FVector::UpVector, R0, FVector2D(Station, 0.0));
			}
			Station += FVector2D::Distance(FVector2D(L0), FVector2D(L1));
		}
		if (bCloseStart)
		{
			const FVector2D Backward = -FVector2D(((*Left)[1] + (*Right)[1]) * 0.5 - ((*Left)[0] + (*Right)[0]) * 0.5).GetSafeNormal();
			if (IsSolid(0))
			{
				AddWall((*Left)[0], (*Right)[0], Backward);
			}
			else
			{
				Out.AddPolygon({ (*Left)[0], (*Left)[0] + Drop, (*Right)[0] + Drop, (*Right)[0] }, FVector(Backward, 0.0));
			}
		}
		if (bCloseEnd)
		{
			const FVector2D Forward = FVector2D(((*Left)[Rows - 1] + (*Right)[Rows - 1]) * 0.5 - ((*Left)[Rows - 2] + (*Right)[Rows - 2]) * 0.5).GetSafeNormal();
			if (IsSolid(Rows - 1))
			{
				AddWall((*Right)[Rows - 1], (*Left)[Rows - 1], Forward);
			}
			else
			{
				Out.AddPolygon({ (*Left)[Rows - 1], (*Left)[Rows - 1] + Drop, (*Right)[Rows - 1] + Drop, (*Right)[Rows - 1] }, FVector(Forward, 0.0));
			}
		}
	}
}

namespace DreamCityViaductsPrivate
{
	/**
	 * The edges of a raised node's face that are open to the air -- its outline, less where a road it meets carries on: across
	 * the road's end, or along its edge where a taper lies against it; and less where the face's own pieces carry on across
	 * what its outline gives as an edge -- each with a face down to the slab's underside, or
	 * down to the ground where the roads meeting there stand on fills, and a parapet -- but where it runs against a building
	 * that opens onto it (Fronts).
	 */
	void AddNodeEdges(FDreamCitySurfaceMesh& Out, const FDreamCityLayout& Layout, TConstArrayView<DreamCity::FDreamCityRaisedRows> Raised, const int32 Node,
		const TArray<TArray<FVector>>& Rings, const TArray<FPolygon>& Pieces, const TFunctionRef<double(const FVector2D&)> GroundAt, const bool bOnGround = false,
		const TConstArrayView<FDreamCityWalkwayFront> Fronts = TConstArrayView<FDreamCityWalkwayFront>())
	{
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		const double Thickness = DreamCity::DeckThicknessOf(DreamCity::OnFootOnly(Layout, Node));
		TArray<TPair<FVector2D, FVector2D>> Carried;
		bool bSolid = true;
		int32 Roads = 0;
		for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
		{
			if (!Streets.Roads.IsValidIndex(Link.SubEdge) || Streets.Roads[Link.SubEdge].Carriageway.IsEmpty())
			{
				continue;
			}
			const TArray<FVector>* Left = nullptr;
			const TArray<FVector>* Right = nullptr;
			OuterEdges(Streets.Roads[Link.SubEdge], Left, Right);
			const int32 Rows = FMath::Min(Left->Num(), Right->Num());
			if (Rows < 1)
			{
				continue;
			}
			const int32 End = Link.bLeaves ? 0 : Rows - 1;
			Carried.Emplace(FVector2D((*Left)[End]), FVector2D((*Right)[End]));
			for (int32 Row = 0; Row + 1 < Rows; ++Row)
			{
				Carried.Emplace(FVector2D((*Left)[Row]), FVector2D((*Left)[Row + 1]));
				Carried.Emplace(FVector2D((*Right)[Row]), FVector2D((*Right)[Row + 1]));
			}
			++Roads;
			const TArray<bool>* Solid = Raised.IsValidIndex(Link.SubEdge) ? &Raised[Link.SubEdge].Solid : nullptr;
			const int32 RaisedEnd = Link.bLeaves || !Solid ? 0 : Solid->Num() - 1;
			bSolid &= Solid && Solid->IsValidIndex(RaisedEnd) && (*Solid)[RaisedEnd];
		}
		bSolid = bOnGround || (bSolid && Roads > 0);
		const auto IsCarried = [&Carried](const FVector2D& Point)
		{
			for (const TPair<FVector2D, FVector2D>& Segment : Carried)
			{
				double T = 0;
				if (DreamCityGeometry::DistanceToSegment(Point, Segment.Key, Segment.Value, T) < CarriedOn)
				{
					return true;
				}
			}
			return false;
		};
		// The face's height at a point of its outline: the piece's edge nearest it.
		const auto HeightAt = [&Rings](const FVector2D& Point)
		{
			double Closest = TNumericLimits<double>::Max();
			double Z = 0;
			for (const TArray<FVector>& Ring : Rings)
			{
				for (int32 Index = 0; Index < Ring.Num(); ++Index)
				{
					const FVector& A = Ring[Index];
					const FVector& B = Ring[(Index + 1) % Ring.Num()];
					double T = 0;
					const double Distance = DreamCityGeometry::DistanceToSegment(Point, FVector2D(A), FVector2D(B), T);
					if (Distance < Closest)
					{
						Closest = Distance;
						Z = FMath::Lerp(A.Z, B.Z, T);
					}
				}
			}
			return Z;
		};
		// Whether the face itself carries on just beyond a point of its outline: the union of its pieces, a fan round the node,
		// can come back as two outlines touching along an edge the pieces share, and that edge is no edge of the face.
		const auto IsFaceBeyond = [&Pieces](const FVector2D& Point)
		{
			return Pieces.ContainsByPredicate([&Point](const FPolygon& Piece) { return DreamCityGeometry::PointInPolygon(Point, Piece); });
		};
		for (const FPolygon& Face : DreamCityGeometry::Union(Pieces))
		{
			TArray<TPair<const TArray<FVector2D>*, bool>> Outlines = { { &Face.GetOuter().GetVertices(), false } };
			for (const UE::Geometry::FPolygon2d& Hole : Face.GetHoles())
			{
				Outlines.Emplace(&Hole.GetVertices(), true);
			}
			for (const TPair<const TArray<FVector2D>*, bool>& Each : Outlines)
			{
				const TArray<FVector2D>& Outline = *Each.Key;
				// Away from the face: to the right of walking an outline that winds counter-clockwise, or a hole that winds the
				// other way; else to the left.
				const bool bRight = (DreamCityGeometry::SignedArea(Outline) > 0) != Each.Value;
				TArray<FVector> From;
				TArray<FVector> To;
				TArray<FVector2D> Inward;
				TArray<bool> Stands;
				for (int32 Index = 0; Index < Outline.Num(); ++Index)
				{
					const FVector2D A = Outline[Index];
					const FVector2D B = Outline[(Index + 1) % Outline.Num()];
					const FVector2D Way = (B - A).GetSafeNormal();
					if (Way.IsNearlyZero())
					{
						continue;
					}
					const FVector2D Outward = bRight ? FVector2D(Way.Y, -Way.X) : FVector2D(-Way.Y, Way.X);
					const int32 Parts = FMath::Max(1, FMath::CeilToInt32(FVector2D::Distance(A, B) / EdgePiece));
					for (int32 Part = 0; Part < Parts; ++Part)
					{
						const FVector2D P = FMath::Lerp(A, B, double(Part) / Parts);
						const FVector2D Q = FMath::Lerp(A, B, double(Part + 1) / Parts);
						const bool bOpen = !IsCarried((P + Q) * 0.5) && !IsFaceBeyond((P + Q) * 0.5 + Outward * CarriedOn);
						const FVector Top0(P, HeightAt(P));
						const FVector Top1(Q, HeightAt(Q));
						const double Bottom0 = bSolid ? FMath::Min(Top0.Z, GroundAt(P)) : Top0.Z - Thickness;
						const double Bottom1 = bSolid ? FMath::Min(Top1.Z, GroundAt(Q)) : Top1.Z - Thickness;
						const double Foot = bSolid ? WallFoot : 0.0;
						From.Add(Top0);
						To.Add(Top1);
						Inward.Add(-Outward);
						// On the ground, a parapet only where the face stands a metre up and more.
						Stands.Add(bOpen && (!bOnGround || FMath::Min(Top0.Z - Bottom0, Top1.Z - Bottom1) > OnGroundParapet) && !DreamCity::AgainstWalkwayFront(Fronts, (Top0 + Top1) * 0.5));
						if (!bOpen)
						{
							continue;
						}
						if (Top0.Z - Bottom0 > 1.0 || Top1.Z - Bottom1 > 1.0)
						{
							Out.AddPolygon({ FVector(P, Bottom0 - Foot), FVector(Q, Bottom1 - Foot), Top1, Top0 }, FVector(Outward, 0.0), FVector(Way, 0.0), FVector::UpVector, FVector(P, Bottom0 - Foot));
						}
					}
				}
				AddParapets(Out, From, To, Inward, Stands, true);
			}
		}
	}

	/** A rail line's deck: its middle walked from its start, a loop's back to it, at the line's own width. */
	FDeck DeckOf(const FDreamCityRail& Line)
	{
		FDeck Deck;
		TArray<FVector> Points = Line.Points;
		if (Line.bLoop && Points.Num() > 2)
		{
			const FVector First = Points[0];
			Points.Add(First);
		}
		for (const FVector& Point : Points)
		{
			if (!Deck.Centre.IsEmpty() && FVector2D::Distance(FVector2D(Deck.Centre.Last()), FVector2D(Point)) < SameRow)
			{
				continue;
			}
			Deck.Station.Add(Deck.Centre.IsEmpty() ? 0.0 : Deck.Station.Last() + FVector2D::Distance(FVector2D(Deck.Centre.Last()), FVector2D(Point)));
			Deck.Centre.Add(Point);
			Deck.Width.Add(Line.Width);
		}
		return Deck;
	}

	/**
	 * Piers along a deck: never on the lanes of a road under it -- on the ground, or raised below Below -- nor on the ways
	 * people walk along and across it, which the deck spans, and elsewhere Spacing apart at most, evenly. Where nothing is under it they stand half a span in from its ends,
	 * as the piers of the deck it carries on from do; over a road, one stands each side of its lanes, clear of them; and
	 * between two roads too near for a pier each side, one in the middle, where its column fits.
	 */
	void PiersAlong(const FDreamCityLayout& Layout, const FDeck& Deck, const double Spacing, const int32 Below, const FDreamCityId& Of, TOptional<FGround>& Ground,
		const TConstArrayView<double> BlockLandZ, TArray<FDreamCityPier>& Piers, const bool bFoot = false)
	{
		if (Spacing <= 0 || Deck.Centre.Num() < 2 || Deck.Length() <= 0)
		{
			return;
		}
		if (!Ground.IsSet())
		{
			Ground.Emplace(Layout, BlockLandZ);
		}
		const double Length = Deck.Length();
		const int32 Count = FMath::Max(1, FMath::CeilToInt32(Length / Spacing));
		const double Span = Length / Count;
		FBox2D Reach(ForceInit);
		for (const FVector& Point : Deck.Centre)
		{
			Reach += FVector2D(Point);
		}
		const FLanes Lanes(Layout, Reach.ExpandBy(ColumnMost + PierMargin + 1000.0), /*bWhole=*/ false, Below);
		// Where across the deck a column standing at a station along it may stand: under its middle and, a way on foot's
		// slender column with no cap to centre, flush with either edge too -- so that one over a sidewalk stands to its side,
		// off the line people walk under it. The first of them that keeps its margin off the lanes under it, and its body
		// off the ways people walk there; unset where none does.
		const auto ColumnAt = [&Lanes, &Deck, bFoot](const double At) -> TOptional<FVector2D>
		{
			FVector2D Along = FVector2D::ZeroVector;
			double Width = 0;
			const FVector Centre = Deck.At(At, Along, Width);
			const double Across = bFoot ? DreamCity::FootColumn : FMath::Clamp(Width * ColumnShare, ColumnLeast, ColumnMost);
			const double Length = bFoot ? DreamCity::FootColumn : ColumnLength;
			const FVector2D Side(-Along.Y, Along.X);
			const double Edge = bFoot ? FMath::Max(0.0, (Width - Across) * 0.5) : 0.0;
			for (const double Offset : { 0.0, Edge, -Edge })
			{
				const FVector2D Here = FVector2D(Centre) + Side * Offset;
				if (!Lanes.Covers(DreamCityGeometry::RingPolygon(Rectangle(Here, Along, Length + 2.0 * PierMargin, Across + 2.0 * PierMargin)))
					&& !Lanes.Walked(DreamCityGeometry::RingPolygon(Rectangle(Here, Along, Length + 2.0 * WalkwayClearance, Across + 2.0 * WalkwayClearance)), bFoot))
				{
					return Here;
				}
				if (Edge <= 0.0)
				{
					break;
				}
			}
			return {};
		};
		const auto Clear = [&ColumnAt](const double At) { return ColumnAt(At).IsSet(); };
		// The deck walked, PierStep at a time: the runs of stations a column may stand at, first to last.
		const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / PierStep));
		const double Step = Length / Steps;
		TArray<TPair<int32, int32>> Runs;
		for (int32 Index = 0; Index <= Steps; ++Index)
		{
			if (!Clear(Index * Step))
			{
				continue;
			}
			if (!Runs.IsEmpty() && Runs.Last().Value == Index - 1)
			{
				Runs.Last().Value = Index;
			}
			else
			{
				Runs.Emplace(Index, Index);
			}
		}
		TArray<double> Stations;
		const bool bAllClear = Runs.Num() == 1 && Runs[0].Key == 0 && Runs[0].Value == Steps;
		if (bAllClear)
		{
			for (int32 Pier = 0; Pier < Count; ++Pier)
			{
				Stations.Add(Span * (Pier + 0.5));
			}
		}
		for (int32 Run = 0; Run < Runs.Num() && !bAllClear; ++Run)
		{
			// What carries the deck at the ends of a run: a pier at an end by a road, or, at the deck's own end, the pier of
			// the deck it carries on from, half a span past it.
			const bool bFromStart = Runs[Run].Key == 0;
			const bool bToEnd = Runs[Run].Value == Steps;
			const double First = Runs[Run].Key * Step;
			const double Last = Runs[Run].Value * Step;
			if (!bFromStart && !bToEnd && Last - First < Spacing * 0.5)
			{
				Stations.Add(((Runs[Run].Key + Runs[Run].Value) / 2) * Step);
				continue;
			}
			const double From = bFromStart ? -Span * 0.5 : First;
			const double To = bToEnd ? Length + Span * 0.5 : Last;
			if (!bFromStart)
			{
				Stations.Add(First);
			}
			const int32 Spans = FMath::Max(1, FMath::CeilToInt32((To - From) / Spacing - UE_KINDA_SMALL_NUMBER));
			for (int32 Pier = 1; Pier < Spans; ++Pier)
			{
				Stations.Add(From + (To - From) * Pier / Spans);
			}
			if (!bToEnd)
			{
				Stations.Add(Last);
			}
		}
		for (const double Station : Stations)
		{
			FVector2D Along = FVector2D::ZeroVector;
			double Width = 0;
			const FVector Centre = Deck.At(FMath::Clamp(Station, 0.0, Length), Along, Width);
			// Where across the deck it may stand; under its middle where nowhere is clear, as between two runs.
			const FVector2D Stands = ColumnAt(FMath::Clamp(Station, 0.0, Length)).Get(FVector2D(Centre));
			FDreamCityPier Made;
			Made.SubEdge = Of;
			Made.Foot = FVector(Stands.X, Stands.Y, Ground->At(Stands));
			Made.Top = Centre.Z - DreamCity::DeckThicknessOf(bFoot);
			Made.Along = Along;
			Made.DeckWidth = Width;
			Made.bFoot = bFoot;
			if (Made.Top - Made.Foot.Z >= DreamCity::LeastPierHeight)
			{
				Piers.Add(Made);
			}
		}
	}

	/** A strip between two offsets from a line's middle, Lift above it, row by row at Alongs: its face, up or, bDown, down; and
	 *  its sides down to Drop above it where Drop is below Lift. */
	void AddBand(FDreamCitySurfaceMesh& Face, FDreamCitySurfaceMesh* Sides, const FDreamCityRail& Line, TConstArrayView<double> Alongs, const double From, const double To,
		const double Lift, const double Drop, const bool bDown = false)
	{
		using namespace DreamCity::Transit;
		for (int32 Row = 0; Row + 1 < Alongs.Num(); ++Row)
		{
			const FVector Up(0.0, 0.0, Lift);
			const FVector Down(0.0, 0.0, Drop);
			const FVector L0 = OffsetAt(Line, Alongs[Row], From);
			const FVector L1 = OffsetAt(Line, Alongs[Row + 1], From);
			const FVector R0 = OffsetAt(Line, Alongs[Row], To);
			const FVector R1 = OffsetAt(Line, Alongs[Row + 1], To);
			if (FVector::DistSquared2D(L0, L1) < SameRow * SameRow && FVector::DistSquared2D(R0, R1) < SameRow * SameRow)
			{
				continue;
			}
			const FVector Along = ((L1 + R1) - (L0 + R0)).GetSafeNormal2D();
			const FVector Right = FVector(-Along.Y, Along.X, 0.0);
			// Its texture along the line and across it, cm.
			Face.AddPolygon({ L0 + Up, R0 + Up, R1 + Up, L1 + Up }, bDown ? FVector::DownVector : FVector::UpVector, Along, Right, L0 + Up, FVector2D(Alongs[Row], 0.0));
			if (Sides && Drop < Lift)
			{
				Sides->AddPolygon({ L0 + Down, L1 + Down, L1 + Up, L0 + Up }, -Right, Along, FVector::UpVector, L0 + Down, FVector2D(Alongs[Row], 0.0));
				Sides->AddPolygon({ R0 + Down, R0 + Up, R1 + Up, R1 + Down }, Right, Along, FVector::UpVector, R0 + Down, FVector2D(Alongs[Row], 0.0));
			}
		}
	}

	/** Where along a line its rows fall from From to To: at both, and at every point of the line between -- round a loop,
	 *  past its start either way. */
	TArray<double> RowsBetween(const FDreamCityRail& Line, const double From, const double To)
	{
		TArray<double> Points;
		double Walked = 0.0;
		for (int32 Index = 0; Index < Line.Points.Num(); ++Index)
		{
			Walked += Index > 0 ? FVector::Dist(Line.Points[Index - 1], Line.Points[Index]) : 0.0;
			Points.Add(Walked);
		}
		const double Length = DreamCity::Transit::LengthOf(Line);
		TArray<double> Rows = { From, To };
		for (int32 Lap = Line.bLoop ? -1 : 0; Lap <= (Line.bLoop ? 2 : 0); ++Lap)
		{
			for (const double At : Points)
			{
				const double Here = At + Lap * Length;
				if (Here > From + SameRow && Here < To - SameRow)
				{
					Rows.Add(Here);
				}
			}
		}
		Rows.Sort();
		return Rows;
	}
}

namespace DreamCity
{
	TArray<FDreamCityPier> PlacePiers(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ)
	{
		using namespace DreamCityViaductsPrivate;

		TArray<FDreamCityPier> Piers;
		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		TOptional<FGround> Ground;
		const TArray<FDreamCityRaisedRows> Raised = RaisedRows(Layout, BlockLandZ);
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			const FDreamCityRoadSurface& Road = Streets.Roads[Index];
			if (Edge.Layer <= 0 || Road.PierSpacing <= 0 || Road.Carriageway.IsEmpty())
			{
				continue;
			}
			const int32 First = Piers.Num();
			PiersAlong(Layout, DeckOf(Road), Road.PierSpacing, Edge.Layer, Edge.Id, Ground, BlockLandZ, Piers, Road.bFoot);
			// None where the road stands on a fill: by its row nearest.
			const FDreamCityRaisedRows& Rows = Raised[Index];
			for (int32 Pier = Piers.Num() - 1; Pier >= First && !Rows.Solid.IsEmpty(); --Pier)
			{
				int32 Nearest = 0;
				double Best = TNumericLimits<double>::Max();
				for (int32 Row = 0; Row < Rows.Left.Num() && Row < Rows.Right.Num(); ++Row)
				{
					const double Distance = FVector2D::DistSquared(FVector2D((Rows.Left[Row] + Rows.Right[Row]) * 0.5), FVector2D(Piers[Pier].Foot));
					if (Distance < Best)
					{
						Best = Distance;
						Nearest = Row;
					}
				}
				if (Rows.Solid.IsValidIndex(Nearest) && Rows.Solid[Nearest])
				{
					Piers.RemoveAt(Pier);
				}
			}
		}
		return Piers;
	}

	void OuterRows(const FDreamCityRoadSurface& Road, TArray<FVector>& OutLeft, TArray<FVector>& OutRight)
	{
		using namespace DreamCityViaductsPrivate;
		const TArray<FVector>* Left = nullptr;
		const TArray<FVector>* Right = nullptr;
		OuterEdges(Road, Left, Right);
		const int32 Surface = FMath::Min(Left->Num(), Right->Num());
		for (int32 Row = 0; Row < Surface; ++Row)
		{
			if (Row > 0)
			{
				const double Length = FMath::Max(FVector2D::Distance(FVector2D((*Left)[Row - 1]), FVector2D((*Left)[Row])), FVector2D::Distance(FVector2D((*Right)[Row - 1]), FVector2D((*Right)[Row])));
				const int32 Steps = FMath::CeilToInt32(Length / DreamCity::SunkenRowStep);
				for (int32 Step = 1; Step < Steps; ++Step)
				{
					OutLeft.Add(FMath::Lerp((*Left)[Row - 1], (*Left)[Row], double(Step) / Steps));
					OutRight.Add(FMath::Lerp((*Right)[Row - 1], (*Right)[Row], double(Step) / Steps));
				}
			}
			OutLeft.Add((*Left)[Row]);
			OutRight.Add((*Right)[Row]);
		}
	}

	TArray<FDreamCityRaisedRows> RaisedRows(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ)
	{
		using namespace DreamCityViaductsPrivate;

		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		TArray<FDreamCityRaisedRows> Out;
		Out.SetNum(Network.SubEdges.Num());
		TOptional<FGround> Ground;
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
		{
			const FDreamCityRoadSurface& Road = Streets.Roads[Index];
			if (Network.SubEdges[Index].Layer <= 0 || Road.Carriageway.IsEmpty())
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			FDreamCityRaisedRows& Raised = Out[Index];
			OuterRows(Road, Raised.Left, Raised.Right);
			const int32 Rows = Raised.Left.Num();
			FBox2D Reach(ForceInit);
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				Reach += FVector2D(Raised.Left[Row]);
				Reach += FVector2D(Raised.Right[Row]);
			}
			const FLanes Under(Layout, Reach.ExpandBy(100.0), /*bWhole=*/ true);
			Raised.Solid.Init(false, Rows);
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				const FVector Middle = (Raised.Left[Row] + Raised.Right[Row]) * 0.5;
				if (Middle.Z - Ground->At(FVector2D(Middle)) >= DreamCity::ElevatedHeight)
				{
					continue;
				}
				const int32 From = FMath::Max(Row - 1, 0);
				const int32 To = FMath::Min(Row + 1, Rows - 1);
				const TArray<FVector2D> Footprint = { FVector2D(Raised.Left[From]), FVector2D(Raised.Right[From]), FVector2D(Raised.Right[To]), FVector2D(Raised.Left[To]) };
				Raised.Solid[Row] = !Under.Covers(DreamCityGeometry::RingPolygon(Footprint));
			}
		}
		return Out;
	}

	TArray<FDreamCityPier> PlaceDeckColumns(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ)
	{
		using namespace DreamCityViaductsPrivate;
		TArray<FDreamCityPier> Out;
		const FGround Ground(Layout, BlockLandZ);
		for (const FDreamCityDeck& Deck : Layout.Decks)
		{
			if (Deck.Outline.Num() < 3 || Deck.Spacing <= 0)
			{
				continue;
			}
			const FBox2D Bounds(Deck.Outline);
			const FLanes Lanes(Layout, Bounds);
			const TArray<FPolygon> Within = DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Deck.Outline) }, -DeckColumn);
			const FVector2D Size = Bounds.GetSize();
			const int32 Columns = FMath::Max(1, FMath::RoundToInt32(Size.X / Deck.Spacing));
			const int32 Rows = FMath::Max(1, FMath::RoundToInt32(Size.Y / Deck.Spacing));
			for (int32 Row = 0; Row < Rows; ++Row)
			{
				for (int32 Column = 0; Column < Columns; ++Column)
				{
					const FVector2D At(Bounds.Min.X + Size.X * (Column + 0.5) / Columns, Bounds.Min.Y + Size.Y * (Row + 0.5) / Rows);
					if (!Within.ContainsByPredicate([&At](const FPolygon& Piece) { return DreamCityGeometry::PointInPolygon(At, Piece); })
						|| Lanes.Covers(DreamCityGeometry::RingPolygon(Rectangle(At, FVector2D(1.0, 0.0), DeckColumn, DeckColumn)))
						|| Lanes.Walked(DreamCityGeometry::RingPolygon(Rectangle(At, FVector2D(1.0, 0.0), DeckColumn + 2.0 * WalkwayClearance, DeckColumn + 2.0 * WalkwayClearance)), /*bFoot=*/false))
					{
						continue;
					}
					const double Foot = Ground.At(At);
					const double Top = Deck.Z - DreamCity::DeckSlab;
					if (Top - Foot < DreamCity::LeastPierHeight)
					{
						continue;
					}
					FDreamCityPier& Pier = Out.AddDefaulted_GetRef();
					Pier.SubEdge = Deck.Id;
					Pier.Foot = FVector(At, Foot);
					Pier.Top = Top;
					Pier.DeckWidth = DeckColumn;
				}
			}
		}
		return Out;
	}

	void BakeDecks(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out)
	{
		using namespace DreamCityViaductsPrivate;
		for (const FDreamCityDeck& Deck : Layout.Decks)
		{
			const TArray<FVector2D>& Ring = Deck.Outline;
			const int32 Count = Ring.Num();
			if (Count < 3)
			{
				continue;
			}
			const double Top = Deck.Z;
			const double Bottom = Deck.Z - DreamCity::DeckSlab;

			// Where a way on foot comes across the edge at the deck's height, or ends by it: its middle there, and how wide it is.
			struct FCrossing
			{
				FVector2D Middle;
				double Width = 0;
			};
			TArray<FCrossing> Crossings;
			for (int32 Index = 0; Index < Layout.Network.SubEdges.Num() && Index < Layout.Streets.Roads.Num(); ++Index)
			{
				if (!Layout.Streets.Roads[Index].bFoot)
				{
					continue;
				}
				const FDreamCitySubEdge& Sub = Layout.Network.SubEdges[Index];
				if (Sub.Points.Num() < 2)
				{
					continue;
				}
				for (int32 Point = 0; Point + 1 < Sub.Points.Num(); ++Point)
				{
					const FVector& P = Sub.Points[Point];
					const FVector& Q = Sub.Points[Point + 1];
					for (int32 Side = 0; Side < Count; ++Side)
					{
						FVector Hit;
						if (FMath::SegmentIntersection2D(FVector(P.X, P.Y, 0.0), FVector(Q.X, Q.Y, 0.0), FVector(Ring[Side], 0.0), FVector(Ring[(Side + 1) % Count], 0.0), Hit))
						{
							const double Share = FVector2D::Distance(FVector2D(P), FVector2D(Hit)) / FMath::Max(FVector2D::Distance(FVector2D(P), FVector2D(Q)), UE_DOUBLE_SMALL_NUMBER);
							if (FMath::Abs(FMath::Lerp(P.Z, Q.Z, Share) - Deck.Z) <= ParapetHeight)
							{
								Crossings.Add({ FVector2D(Hit), Sub.Width });
							}
						}
					}
				}
				for (const FVector& End : { Sub.Points[0], Sub.Points.Last() })
				{
					if (FMath::Abs(End.Z - Deck.Z) > ParapetHeight)
					{
						continue;
					}
					const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(FVector2D(End), Ring, true);
					if (Hit.Segment != INDEX_NONE && Hit.Distance <= ParapetReach)
					{
						Crossings.Add({ FMath::Lerp(Ring[Hit.Segment], Ring[(Hit.Segment + 1) % Count], Hit.T), Sub.Width });
					}
				}
			}

			// Its underside, and its edge round.
			TArray<FVector> Under;
			for (int32 Index = Count - 1; Index >= 0; --Index)
			{
				Under.Add(FVector(Ring[Index], Bottom));
			}
			Out.AddPolygon(Under, FVector::DownVector);
			double Station = 0;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				const FVector2D& A = Ring[Index];
				const FVector2D& B = Ring[(Index + 1) % Count];
				const double Length = FVector2D::Distance(A, B);
				const FVector2D Along = (B - A).GetSafeNormal();
				if (Along.IsNearlyZero())
				{
					continue;
				}
				// Counter-clockwise: the outside of a side is to the right of walking it.
				const FVector2D Outward(Along.Y, -Along.X);
				Out.AddPolygon({ FVector(A, Bottom), FVector(B, Bottom), FVector(B, Top), FVector(A, Top) }, FVector(Outward, 0.0),
					FVector(Along, 0.0), FVector::UpVector, FVector(A, Bottom), FVector2D(Station, 0.0));

				// The parapet along it, in pieces between the ways that come through.
				TArray<FVector2D> Gaps;
				for (const FCrossing& Crossing : Crossings)
				{
					const double At = FVector2D::DotProduct(Crossing.Middle - A, Along);
					const double Off = FMath::Abs(FVector2D::DotProduct(Crossing.Middle - A, Outward));
					if (Off < 1.0 && At >= -1.0 && At <= Length + 1.0)
					{
						const double Half = Crossing.Width * 0.5 + ParapetGap;
						Gaps.Emplace(At - Half, At + Half);
					}
				}
				Gaps.Sort([](const FVector2D& L, const FVector2D& R) { return L.X < R.X; });
				double From = 0;
				const auto Piece = [&](const double To)
				{
					if (To - From < DreamCity::DeckParapetThickness)
					{
						return;
					}
					const FVector2D Centre = A + Along * ((From + To) * 0.5) - Outward * (DreamCity::DeckParapetThickness * 0.5);
					AddBox(Out, Centre, Along, To - From, DreamCity::DeckParapetThickness, Top, Top + DreamCity::DeckParapet, /*bUnderside=*/false);
					const TArray<FVector2D> Cap = Rectangle(Centre, Along, To - From, DreamCity::DeckParapetThickness);
					Out.AddPolygon({ FVector(Cap[0], Top + DreamCity::DeckParapet), FVector(Cap[1], Top + DreamCity::DeckParapet),
						FVector(Cap[2], Top + DreamCity::DeckParapet), FVector(Cap[3], Top + DreamCity::DeckParapet) }, FVector::UpVector);
				};
				for (const FVector2D& Gap : Gaps)
				{
					Piece(FMath::Min(Gap.X, Length));
					From = FMath::Max(From, Gap.Y);
				}
				Piece(Length);
				Station += Length;
			}
		}
		for (const FDreamCityPier& Column : PlaceDeckColumns(Layout, BlockLandZ))
		{
			AddBox(Out, FVector2D(Column.Foot), Column.Along, DeckColumn, DeckColumn, Column.Foot.Z - Footing, Column.Top, /*bUnderside=*/false);
		}
	}

	TArray<FDreamCityPier> PlaceRailPiers(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ)
	{
		using namespace DreamCityViaductsPrivate;
		TArray<FDreamCityPier> Piers;
		TOptional<FGround> Ground;
		for (const FDreamCityRail& Line : Layout.Transit.Lines)
		{
			if (Line.Layer > 0)
			{
				PiersAlong(Layout, DeckOf(Line), Line.PierSpacing, /*Below=*/ 1, Line.Id, Ground, BlockLandZ, Piers);
			}
		}
		return Piers;
	}

	/** The ground as drawn: fitted to the streets on ground of the city's own, else the land of the blocks. */
	class FDrawnGround
	{
	public:
		FDrawnGround(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ)
			: Fitted(Layout)
			, Land(Layout, BlockLandZ)
		{
		}

		double At(const FVector2D& Point) const
		{
			return Fitted.IsSet() ? Fitted.At(Point) : Land.At(Point);
		}

	private:
		FDreamCityFittedGround Fitted;
		DreamCityViaductsPrivate::FGround Land;
	};

	/** An underground line along its rows -- at its points, at its stations' halls' ends, and at most SunkenRowStep apart --
	 *  the ground over each and how far below it its middle is there; and how far out either side of its middle its walls
	 *  stand from each row to the next: half its width, or round a station's platforms, its hall's. */
	struct FRailRows
	{
		TArray<double> Along;
		TArray<double> Ground;
		TArray<double> Depth;
		TArray<double> Half;

		int32 Num() const
		{
			return Along.Num();
		}

		bool Covered(const int32 Row) const
		{
			return Depth[Row] >= TunnelHeadroom + TunnelRoof;
		}

		bool Below(const int32 Row) const
		{
			return Depth[Row] > LeastCutDepth;
		}

		/** A stretch from a row to the next: roofed over; or open to the sky, between walls down to it where it is below the
		 *  ground at either end -- a cutting -- else on the ground. */
		bool Roofed(const int32 Row) const
		{
			return Covered(Row) && Covered(Row + 1);
		}

		bool Cut(const int32 Row) const
		{
			return !Roofed(Row) && (Below(Row) || Below(Row + 1));
		}
	};

	/** Where an entrance comes through an underground station's hall wall onto its platform: from and to how far along the line,
	 *  and on which side of it, +1 its right. */
	struct FHallOpening
	{
		double From = 0.0;
		double To = 0.0;
		int32 Side = 0;
	};

	FRailRows RailRows(const FDreamCityTransit& Transit, const int32 LineIndex, const TFunctionRef<double(const FVector2D&)> GroundAt,
		const TConstArrayView<FHallOpening> Openings = {})
	{
		using namespace DreamCityViaductsPrivate;
		using namespace DreamCity::Transit;
		const FDreamCityRail& Line = Transit.Lines[LineIndex];
		const double Length = LengthOf(Line);
		// The halls round its stations' platforms, along it, and how wide each is either side of its middle.
		TArray<TPair<double, double>> Halls;
		double Outer = Line.Width * 0.5;
		for (const FDreamCityStation& Station : Transit.Stations)
		{
			if (Station.Line == LineIndex)
			{
				Halls.Emplace(FMath::Max(0.0, Station.Along - Line.Platform * 0.5), FMath::Min(Length, Station.Along + Line.Platform * 0.5));
				double Inner = 0.0;
				PlatformReach(Line, Inner, Outer);
			}
		}
		TArray<double> Marks = RowsBetween(Line, 0.0, Length);
		for (const FHallOpening& Opening : Openings)
		{
			Marks.Add(Opening.From);
			Marks.Add(Opening.To);
		}
		for (const TPair<double, double>& Hall : Halls)
		{
			Marks.Add(Hall.Key);
			Marks.Add(Hall.Value);
		}
		Marks.Sort();
		FRailRows Out;
		for (const double Mark : Marks)
		{
			if (!Out.Along.IsEmpty())
			{
				const double From = Out.Along.Last();
				const double Gap = Mark - From;
				if (Gap < SameRow)
				{
					continue;
				}
				const int32 Steps = FMath::CeilToInt32(Gap / SunkenRowStep);
				for (int32 Step = 1; Step < Steps; ++Step)
				{
					Out.Along.Add(From + Gap * Step / Steps);
				}
			}
			Out.Along.Add(Mark);
		}
		for (const double Along : Out.Along)
		{
			const FVector Middle = PointAt(Line, Along);
			Out.Ground.Add(GroundAt(FVector2D(Middle)));
			Out.Depth.Add(Out.Ground.Last() - Middle.Z);
		}
		for (int32 Row = 0; Row + 1 < Out.Num(); ++Row)
		{
			const double Middle = (Out.Along[Row] + Out.Along[Row + 1]) * 0.5;
			const bool bInHall = Halls.ContainsByPredicate([Middle](const TPair<double, double>& Hall) { return Middle > Hall.Key && Middle < Hall.Value; });
			Out.Half.Add(bInHall ? Outer : Line.Width * 0.5);
		}
		return Out;
	}

	/**
	 * An underground line's tunnel, where it is roofed over: a floor at the line, a wall along either side TunnelHeadroom high
	 * and a roof over it, widened round each station's platforms into a hall, a wall across where the hall meets the tunnel,
	 * and a lamp along the middle of its roof every LampSpacing. Where it comes up, a portal over the mouth from the roof up to
	 * the ground, and on to where it reaches the ground a cutting: its floor, and a wall along either side TunnelWall thick up
	 * to the ground beside it, its coping out to where the ground is cut (OpenCuts) and a railing along it where it drops to
	 * the line. On the ground its walls are a ground line's (BakeRails). Closed at an open line's ends below the ground.
	 */
	void BakeRailTunnel(const FDreamCityTransit& Transit, const int32 LineIndex, const TFunctionRef<double(const FVector2D&)> GroundAt, FDreamCitySurfaceMesh& Out,
		FDreamCitySurfaceMesh& Lamps, const TConstArrayView<FHallOpening> Openings)
	{
		using namespace DreamCityViaductsPrivate;
		using namespace DreamCity::Transit;
		const FDreamCityRail& Line = Transit.Lines[LineIndex];
		const FRailRows Rows = RailRows(Transit, LineIndex, GroundAt, Openings);
		// Whether the wall on a side is open between two rows, an entrance coming through it.
		const auto Opened = [&Rows, Openings](const int32 Row, const int32 OnSide)
		{
			const double Middle = (Rows.Along[Row] + Rows.Along[Row + 1]) * 0.5;
			return Openings.ContainsByPredicate([Middle, OnSide](const FHallOpening& Opening) { return Opening.Side == OnSide && Middle > Opening.From && Middle < Opening.To; });
		};
		const FVector Up(0.0, 0.0, TunnelHeadroom);
		const auto At = [](const FVector& Point, const double Z) { return FVector(Point.X, Point.Y, Z); };
		const auto Side = [&Line, &Rows](const int32 Row, const double Across) { return OffsetAt(Line, Rows.Along[Row], Across); };
		// How high a cutting's wall stands at a row: up to the ground just outside it, never below the line.
		const auto CutTop = [&Side, &GroundAt](const int32 Row, const double Across)
		{
			const double Outside = Across + FMath::Sign(Across) * TunnelWall;
			return FMath::Max(GroundAt(FVector2D(Side(Row, Outside))), Side(Row, Across).Z);
		};
		// How high a wall across it stands at a row: to the roof where it is covered, to the ground where it is cut; none on it.
		const auto AcrossTop = [&Rows, &CutTop](const int32 Row, const double Across, const double Z)
		{
			return Rows.Covered(Row) ? Z + TunnelHeadroom : Rows.Below(Row) ? CutTop(Row, Across) : Z;
		};
		const auto Railed = [&Rows, &Side, &CutTop](const int32 Row, const double Sign)
		{
			if (Row < 0 || Row + 1 >= Rows.Num() || !Rows.Cut(Row))
			{
				return false;
			}
			const double Edge = Sign * Rows.Half[Row];
			return FMath::Min(CutTop(Row, Edge) - Side(Row, Edge).Z, CutTop(Row + 1, Edge) - Side(Row + 1, Edge).Z) > RailingDrop;
		};
		for (int32 Row = 0; Row + 1 < Rows.Num(); ++Row)
		{
			if (!Rows.Roofed(Row) && !Rows.Cut(Row))
			{
				continue;
			}
			const double Width = Rows.Half[Row];
			FVector Way;
			PointAt(Line, (Rows.Along[Row] + Rows.Along[Row + 1]) * 0.5, &Way);
			const FVector Along = Way.GetSafeNormal2D();
			const FVector Right(-Along.Y, Along.X, 0.0);
			const FVector L0 = Side(Row, -Width);
			const FVector L1 = Side(Row + 1, -Width);
			const FVector R0 = Side(Row, Width);
			const FVector R1 = Side(Row + 1, Width);
			Out.AddPolygon({ L0, R0, R1, L1 }, FVector::UpVector);
			if (Rows.Roofed(Row))
			{
				// Its roof's underside, and its walls, each facing in -- but where an entrance comes through.
				Out.AddPolygon({ L0 + Up, R0 + Up, R1 + Up, L1 + Up }, FVector::DownVector);
				if (!Opened(Row, -1))
				{
					Out.AddPolygon({ L0, L1, L1 + Up, L0 + Up }, Right);
				}
				if (!Opened(Row, 1))
				{
					Out.AddPolygon({ R0, R1, R1 + Up, R0 + Up }, -Right);
				}
				continue;
			}
			// A cutting: its walls up to the ground, their coping, and a railing where they drop to the line.
			for (const double Sign : { -1.0, 1.0 })
			{
				const double Edge = Sign * Width;
				const FVector Facing = Sign < 0.0 ? Right : -Right;
				const FVector P = Side(Row, Edge);
				const FVector Q = Side(Row + 1, Edge);
				const double TopP = CutTop(Row, Edge);
				const double TopQ = CutTop(Row + 1, Edge);
				Out.AddPolygon({ P, Q, At(Q, TopQ), At(P, TopP) }, Facing);
				const FVector OutP = Side(Row, Edge + Sign * TunnelWall);
				const FVector OutQ = Side(Row + 1, Edge + Sign * TunnelWall);
				Out.AddPolygon({ At(P, TopP), At(Q, TopQ), At(OutQ, TopQ), At(OutP, TopP) }, FVector::UpVector);
				if (Railed(Row, Sign))
				{
					AddParapet(Out, At(P, TopP), At(Q, TopQ), FVector2D(-Facing), !Railed(Row - 1, Sign), !Railed(Row + 1, Sign));
				}
			}
			// A portal over its mouth, from the roof up to the ground, facing the cutting.
			if (Rows.Covered(Row) != Rows.Covered(Row + 1))
			{
				const int32 Mouth = Rows.Covered(Row) ? Row : Row + 1;
				const FVector Facing = Rows.Covered(Row) ? Along : -Along;
				const double Roof = PointAt(Line, Rows.Along[Mouth]).Z + TunnelHeadroom;
				const FVector Left = Side(Mouth, -(Width + TunnelWall));
				const FVector RightSide = Side(Mouth, Width + TunnelWall);
				const double OverLeft = FMath::Max(GroundAt(FVector2D(Left)), Roof + TunnelRoof);
				const double OverRight = FMath::Max(GroundAt(FVector2D(RightSide)), Roof + TunnelRoof);
				Out.AddPolygon({ At(Left, Roof), At(RightSide, Roof), At(RightSide, OverRight), At(Left, OverLeft) }, Facing);
			}
		}
		// Where a hall meets the tunnel or the cutting, a wall across from the narrower side out to the wider, facing the wider.
		for (int32 Row = 1; Row + 1 < Rows.Num(); ++Row)
		{
			if (FMath::IsNearlyEqual(Rows.Half[Row - 1], Rows.Half[Row]) || (!Rows.Below(Row) && !Rows.Covered(Row)))
			{
				continue;
			}
			FVector Way;
			const FVector Middle = PointAt(Line, Rows.Along[Row], &Way);
			const FVector Into = (Rows.Half[Row] > Rows.Half[Row - 1] ? Way : -Way).GetSafeNormal2D();
			const double Inner = FMath::Min(Rows.Half[Row - 1], Rows.Half[Row]);
			const double Wider = FMath::Max(Rows.Half[Row - 1], Rows.Half[Row]);
			for (const double Sign : { -1.0, 1.0 })
			{
				const FVector A = Side(Row, Sign * Inner);
				const FVector B = Side(Row, Sign * Wider);
				const double Top = AcrossTop(Row, Sign * Wider, Middle.Z);
				Out.AddPolygon({ A, B, At(B, Top), At(A, Top) }, Into);
			}
		}
		// An open line's ends, closed where they are below the ground.
		if (!Line.bLoop && Rows.Num() > 1)
		{
			for (const int32 Row : { 0, Rows.Num() - 1 })
			{
				if (!Rows.Below(Row))
				{
					continue;
				}
				FVector Way;
				const FVector Middle = PointAt(Line, Rows.Along[Row], &Way);
				const double Width = Rows.Half[Row == 0 ? 0 : Row - 1];
				const FVector Into = (Row == 0 ? Way : -Way).GetSafeNormal2D();
				const FVector L = Side(Row, -Width);
				const FVector R = Side(Row, Width);
				const double Top = AcrossTop(Row, Width, Middle.Z);
				Out.AddPolygon({ L, R, At(R, Top), At(L, Top) }, Into);
			}
		}
		// Its lamps, along the middle of its roof where it is roofed over.
		int32 Stretch = 0;
		for (double Lamp = LampSpacing * 0.5; Lamp < LengthOf(Line); Lamp += LampSpacing)
		{
			while (Stretch + 2 < Rows.Num() && Rows.Along[Stretch + 1] < Lamp)
			{
				++Stretch;
			}
			if (Rows.Num() < 2 || !Rows.Roofed(Stretch))
			{
				continue;
			}
			FVector Way;
			const FVector Middle = PointAt(Line, Lamp, &Way);
			const FVector2D Along = FVector2D(Way.GetSafeNormal2D()) * (LampLength * 0.5);
			const FVector2D Across = FVector2D(-Along.Y, Along.X).GetSafeNormal() * (LampWidth * 0.5);
			const double Z = Middle.Z + TunnelHeadroom - LampDrop;
			const FVector2D Here(Middle);
			Lamps.AddPolygon({ FVector(Here - Along - Across, Z), FVector(Here + Along - Across, Z), FVector(Here + Along + Across, Z), FVector(Here - Along + Across, Z) }, FVector::DownVector);
		}
	}

	void BakeRails(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ, const FDreamCityRailSurfaces& Out)
	{
		using namespace DreamCityViaductsPrivate;
		using namespace DreamCity::Transit;
		const FDreamCityTransit& Transit = Layout.Transit;
		TOptional<FDrawnGround> Ground;
		const auto GroundAt = [&Ground](const FVector2D& Point) { return Ground->At(Point); };
		for (int32 Index = 0; Index < Transit.Lines.Num(); ++Index)
		{
			const FDreamCityRail& Line = Transit.Lines[Index];
			const double Length = LengthOf(Line);
			if (Line.Points.Num() < 2 || Length <= 0.0)
			{
				continue;
			}
			if (Line.Layer < 0 && !Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			// Along stretches of it on the ground, its walls, either side outside its platforms' reach, closed at each end.
			const auto CorridorWalls = [&Line, &Out](const TConstArrayView<TPair<double, double>> Stretches)
			{
				const double WallAt = CorridorHalfWidth(Line) - CorridorWallThickness * 0.5;
				for (const TPair<double, double>& Stretch : Stretches)
				{
					const TArray<double> Along = RowsBetween(Line, Stretch.Key, Stretch.Value);
					for (const double Side : { -1.0, 1.0 })
					{
						const double Inner = Side * WallAt - CorridorWallThickness * 0.5;
						const double Outer = Side * WallAt + CorridorWallThickness * 0.5;
						AddBand(Out.Viaduct, &Out.Viaduct, Line, Along, Inner, Outer, CorridorWallHeight, 0.0);
						for (const double End : { Stretch.Key, Stretch.Value })
						{
							FVector Way;
							PointAt(Line, End, &Way);
							const FVector Facing = (End == Stretch.Key ? -Way : Way).GetSafeNormal2D();
							const FVector A = OffsetAt(Line, End, Inner);
							const FVector B = OffsetAt(Line, End, Outer);
							Out.Viaduct.AddPolygon({ A, B, B + FVector(0, 0, CorridorWallHeight), A + FVector(0, 0, CorridorWallHeight) }, Facing);
						}
					}
				}
			};
			const TArray<double> Rows = RowsBetween(Line, 0.0, Length);
			const double Half = Line.Width * 0.5;
			// At the ground, the roads that cross it at level crossings, along it: its beds and walls run between them, and across
			// a road its rails lie flush in it.
			TArray<TPair<double, double>> Crossed;
			for (const FDreamCityLevelCrossing& Crossing : Transit.Crossings)
			{
				if (Crossing.Line == Index && Crossing.To > 0.0 && Crossing.From < Length)
				{
					Crossed.Emplace(FMath::Max<double>(Crossing.From, 0.0), FMath::Min<double>(Crossing.To, Length));
				}
			}
			Crossed.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
			for (int32 Each = Crossed.Num() - 1; Each > 0; --Each)
			{
				if (Crossed[Each].Key <= Crossed[Each - 1].Value)
				{
					Crossed[Each - 1].Value = FMath::Max(Crossed[Each - 1].Value, Crossed[Each].Value);
					Crossed.RemoveAt(Each);
				}
			}
			const auto Between = [&Crossed](const TConstArrayView<TPair<double, double>> Stretches)
			{
				TArray<TPair<double, double>> Kept;
				for (const TPair<double, double>& Stretch : Stretches)
				{
					double Was = Stretch.Key;
					for (const TPair<double, double>& Road : Crossed)
					{
						if (Road.Value <= Was || Road.Key >= Stretch.Value)
						{
							continue;
						}
						if (Road.Key > Was + SameRow)
						{
							Kept.Emplace(Was, Road.Key);
						}
						Was = FMath::Max(Was, Road.Value);
					}
					if (Stretch.Value > Was + SameRow)
					{
						Kept.Emplace(Was, Stretch.Value);
					}
				}
				return Kept;
			};
			const TArray<TPair<double, double>> Whole = { { 0.0, Length } };
			const TArray<TPair<double, double>> Open = Between(Whole);
			if (Line.Layer == 0)
			{
				CorridorWalls(Open);
			}
			if (Line.Layer < 0)
			{
				// Where its stations' entrances come through the halls' walls onto the platforms: the ways on foot below the ground that
				// end on a platform of the line.
				TArray<FHallOpening> Openings;
				for (const FDreamCityStation& Station : Transit.Stations)
				{
					if (Station.Line != Index)
					{
						continue;
					}
					for (const int32 OnSide : { 1, -1 })
					{
						const FDreamCityId Platform = PlatformId(Station, OnSide);
						const int32 Deck = Layout.Platforms.IndexOfByPredicate([&Platform](const FDreamCityDeck& Each) { return Each.Id == Platform; });
						for (int32 Edge = 0; Deck != INDEX_NONE && Edge < Layout.Network.SubEdges.Num() && Edge < Layout.Streets.Roads.Num(); ++Edge)
						{
							const FDreamCitySubEdge& Sub = Layout.Network.SubEdges[Edge];
							if (Sub.Layer >= 0 || !Layout.Streets.Roads[Edge].bFoot || Sub.Points.Num() < 2)
							{
								continue;
							}
							for (const FVector& End : { Sub.Points[0], Sub.Points.Last() })
							{
								if (DeckAt(MakeArrayView(&Layout.Platforms[Deck], 1), End, 150.0) != INDEX_NONE)
								{
									const double Meets = AlongNearest(Line, FVector2D(End));
									Openings.Add({ Meets - Sub.Width * 0.5 - 20.0, Meets + Sub.Width * 0.5 + 20.0, OnSide });
								}
							}
						}
					}
				}
				BakeRailTunnel(Transit, Index, GroundAt, Out.Tunnel, Out.Lamp, Openings);
				// Where it has come up onto the ground, a ground line's walls.
				const FRailRows Under = RailRows(Transit, Index, GroundAt);
				TArray<TPair<double, double>> OnGround;
				for (int32 Row = 0; Row + 1 < Under.Num(); ++Row)
				{
					if (Under.Roofed(Row) || Under.Cut(Row))
					{
						continue;
					}
					if (!OnGround.IsEmpty() && FMath::IsNearlyEqual(OnGround.Last().Value, Under.Along[Row]))
					{
						OnGround.Last().Value = Under.Along[Row + 1];
					}
					else
					{
						OnGround.Emplace(Under.Along[Row], Under.Along[Row + 1]);
					}
				}
				CorridorWalls(Between(OnGround));
			}
			// The deck: its top, its edges and its underside, closed at the ends of an open line.
			if (Line.Layer > 0)
			{
				AddBand(Out.Viaduct, &Out.Viaduct, Line, Rows, -Half, Half, 0.0, -DeckThickness);
				AddBand(Out.Viaduct, nullptr, Line, Rows, -Half, Half, -DeckThickness, -DeckThickness, /*bDown*/ true);
			}
			if (Line.Layer > 0 && !Line.bLoop)
			{
				for (const double End : { 0.0, Length })
				{
					FVector Way;
					PointAt(Line, End, &Way);
					const FVector Outward = (End == 0.0 ? -Way : Way).GetSafeNormal2D();
					const FVector L = OffsetAt(Line, End, -Half);
					const FVector R = OffsetAt(Line, End, Half);
					Out.Viaduct.AddPolygon({ L, L - FVector(0, 0, DeckThickness), R - FVector(0, 0, DeckThickness), R }, Outward);
				}
			}
			// Each track: its bed, and its two rails on it; across a road, its rails flush in it.
			for (int32 Track = 0; Track < Line.Tracks; ++Track)
			{
				const double Middle = TrackOffset(Line, Track);
				const double Bed = FMath::Min(RailBedWidth * 0.5, Line.Tracks > 1 ? Line.Spacing * 0.5 - 10.0 : Half);
				for (const TPair<double, double>& Stretch : Open)
				{
					const TArray<double> Along = RowsBetween(Line, Stretch.Key, Stretch.Value);
					AddBand(Out.Trackbed, &Out.Trackbed, Line, Along, Middle - Bed, Middle + Bed, RailBedHeight, 0.0);
					for (const double Side : { -0.5, 0.5 })
					{
						const double At = Middle + Side * Line.Gauge;
						AddBand(Out.Rail, &Out.Rail, Line, Along, At - RailHalfWidth, At + RailHalfWidth, DreamCity::RailTop, RailBedHeight);
					}
				}
				for (const TPair<double, double>& Road : Crossed)
				{
					const TArray<double> Along = RowsBetween(Line, Road.Key, Road.Value);
					for (const double Side : { -0.5, 0.5 })
					{
						const double At = Middle + Side * Line.Gauge;
						AddBand(Out.Rail, nullptr, Line, Along, At - RailHalfWidth, At + RailHalfWidth, FlushRail, FlushRail);
					}
				}
			}
		}

		// The stations' platforms, along both sides of their decks: paved on top, their sides down to the deck's underside.
		for (const FDreamCityStation& Station : Transit.Stations)
		{
			if (!Transit.Lines.IsValidIndex(Station.Line))
			{
				continue;
			}
			const FDreamCityRail& Line = Transit.Lines[Station.Line];
			// On the ground a platform stands on the ground; raised or under it, on the deck's underside.
			const double Foot = Line.Layer == 0 ? 0.0 : -DeckThickness;
			const double From = Station.Along - Line.Platform * 0.5;
			const double To = Station.Along + Line.Platform * 0.5;
			const TArray<double> Rows = RowsBetween(Line, From, To);
			double Edge = 0.0;
			double Outer = 0.0;
			PlatformReach(Line, Edge, Outer);
			for (const double Sign : { -1.0, 1.0 })
			{
				const double Inner = FMath::Min(Sign * Edge, Sign * Outer);
				const double Outward = FMath::Max(Sign * Edge, Sign * Outer);
				AddBand(Out.Platform, &Out.Viaduct, Line, Rows, Inner, Outward, PlatformHeight, Foot);
				if (Line.Layer != 0)
				{
					AddBand(Out.Viaduct, nullptr, Line, Rows, Inner, Outward, -DeckThickness, -DeckThickness, /*bDown*/ true);
				}
				for (const double End : { From, To })
				{
					FVector Way;
					PointAt(Line, End, &Way);
					const FVector Facing = (End == From ? -Way : Way).GetSafeNormal2D();
					const FVector A = OffsetAt(Line, End, Inner);
					const FVector B = OffsetAt(Line, End, Outward);
					Out.Viaduct.AddPolygon({ A + FVector(0, 0, Foot), B + FVector(0, 0, Foot), B + FVector(0, 0, PlatformHeight), A + FVector(0, 0, PlatformHeight) }, Facing);
				}
			}
		}

		for (const FDreamCityPier& Pier : PlaceRailPiers(Layout, BlockLandZ))
		{
			AddPier(Out.Viaduct, Pier);
		}
	}

	/** A sunken road's rows, out to its outer edges, and how far below the ground drawn each is: the ground's height less the
	 *  middle's; and the ground's height just outside each wall. */
	struct FSunkenRows
	{
		TArray<FVector> Left;
		TArray<FVector> Right;
		int32 Rows = 0;
		TArray<double> Ground;
		TArray<double> Depth;
		TArray<double> LeftGround;
		TArray<double> RightGround;

		/** Where the outside of a wall stands at a row, TunnelWall out from the road's edge: where the ground is cut. */
		FVector2D Outside(const int32 Row, const bool bLeft) const
		{
			const FVector2D L(Left[Row]);
			const FVector2D R(Right[Row]);
			return (bLeft ? L : R) + (bLeft ? L - R : R - L).GetSafeNormal() * TunnelWall;
		}

		/** How high a wall rises at a row of a stretch: to the roof where the stretch is covered; where it is open, to the ground
		 *  beside it, never below the road -- at a tunnel's mouth too, where the portal over the road rises to the ground. */
		double SideTop(const int32 Row, const bool bLeft, const bool bCovered) const
		{
			return bCovered ? Middle(Row) + TunnelHeadroom : FMath::Max(bLeft ? LeftGround[Row] : RightGround[Row], bLeft ? Left[Row].Z : Right[Row].Z);
		}

		double Middle(const int32 Row) const
		{
			return (Left[Row].Z + Right[Row].Z) * 0.5;
		}

		bool Covered(const int32 Row) const
		{
			return Depth[Row] >= TunnelHeadroom + TunnelRoof;
		}

		bool Below(const int32 Row) const
		{
			return Depth[Row] > LeastCutDepth;
		}

		/** How high its walls rise at a row: to the ground where it is open, to the roof where it is covered. */
		double Top(const int32 Row) const
		{
			return Covered(Row) ? Middle(Row) + TunnelHeadroom : FMath::Max(Ground[Row], Middle(Row));
		}
	};

	bool SunkenRows(const FDreamCityRoadSurface& Road, const TFunctionRef<double(const FVector2D&)> GroundAt, FSunkenRows& Out)
	{
		const TArray<FVector>* Left = nullptr;
		const TArray<FVector>* Right = nullptr;
		DreamCityViaductsPrivate::OuterEdges(Road, Left, Right);
		const int32 Surface = FMath::Min(Left->Num(), Right->Num());
		if (Surface < 2)
		{
			return false;
		}
		for (int32 Row = 0; Row < Surface; ++Row)
		{
			Out.Left.Add((*Left)[Row]);
			Out.Right.Add((*Right)[Row]);
			if (Row + 1 == Surface)
			{
				break;
			}
			// Rows between, evenly, where the surface's are far apart.
			const double Length = FMath::Max(FVector2D::Distance(FVector2D((*Left)[Row]), FVector2D((*Left)[Row + 1])), FVector2D::Distance(FVector2D((*Right)[Row]), FVector2D((*Right)[Row + 1])));
			const int32 Steps = FMath::CeilToInt32(Length / DreamCity::SunkenRowStep);
			for (int32 Step = 1; Step < Steps; ++Step)
			{
				const double T = double(Step) / Steps;
				Out.Left.Add(FMath::Lerp((*Left)[Row], (*Left)[Row + 1], T));
				Out.Right.Add(FMath::Lerp((*Right)[Row], (*Right)[Row + 1], T));
			}
		}
		Out.Rows = Out.Left.Num();
		for (int32 Row = 0; Row < Out.Rows; ++Row)
		{
			const FVector Middle = (Out.Left[Row] + Out.Right[Row]) * 0.5;
			Out.Ground.Add(GroundAt(FVector2D(Middle)));
			Out.Depth.Add(Out.Ground.Last() - Middle.Z);
		}
		for (int32 Row = 0; Row < Out.Rows; ++Row)
		{
			Out.LeftGround.Add(GroundAt(Out.Outside(Row, true)));
			Out.RightGround.Add(GroundAt(Out.Outside(Row, false)));
		}
		return true;
	}

	TArray<TArray<FVector>> OpenCuts(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ)
	{
		using namespace DreamCityViaductsPrivate;

		TArray<TArray<FVector>> Out;
		const FDreamCityNetwork& Network = Layout.Network;
		TOptional<FDrawnGround> Ground;
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Layout.Streets.Roads.Num(); ++Index)
		{
			if (Network.SubEdges[Index].Layer >= 0 || Layout.Streets.Roads[Index].Carriageway.IsEmpty())
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			FSunkenRows Rows;
			if (!SunkenRows(Layout.Streets.Roads[Index], [&Ground](const FVector2D& Point) { return Ground->At(Point); }, Rows))
			{
				continue;
			}
			// Each run of stretches open to the sky -- covered at neither end -- however little below the ground: out to its
			// walls along a stretch that has them, one below the ground at either end, and elsewhere to its own edges, where
			// the road comes up level with the ground and has none; stepping from one to the other at the row between.
			const auto Open = [&Rows](const int32 Stretch) { return !(Rows.Covered(Stretch) && Rows.Covered(Stretch + 1)); };
			const auto Walled = [&Rows](const int32 Stretch) { return Rows.Below(Stretch) || Rows.Below(Stretch + 1); };
			const auto Edge = [&Rows](const int32 Row, const bool bLeft, const bool bWalled)
			{
				const FVector& Floor = bLeft ? Rows.Left[Row] : Rows.Right[Row];
				return FVector(bWalled ? Rows.Outside(Row, bLeft) : FVector2D(Floor), Floor.Z);
			};
			for (int32 Start = 0; Start + 1 < Rows.Rows;)
			{
				if (!Open(Start))
				{
					++Start;
					continue;
				}
				int32 End = Start;
				while (End + 1 < Rows.Rows - 1 && Open(End + 1))
				{
					++End;
				}
				// At each row, the side of the stretch it is walked from, then of the one it is walked on to where that differs.
				TArray<FVector>& Ring = Out.AddDefaulted_GetRef();
				for (int32 Row = Start; Row <= End + 1; ++Row)
				{
					const bool bFrom = Walled(Row > Start ? Row - 1 : Row);
					const bool bOn = Walled(Row <= End ? Row : Row - 1);
					Ring.Add(Edge(Row, true, bFrom));
					if (bOn != bFrom)
					{
						Ring.Add(Edge(Row, true, bOn));
					}
				}
				for (int32 Row = End + 1; Row >= Start; --Row)
				{
					const bool bFrom = Walled(Row <= End ? Row : Row - 1);
					const bool bOn = Walled(Row > Start ? Row - 1 : Row);
					Ring.Add(Edge(Row, false, bFrom));
					if (bOn != bFrom)
					{
						Ring.Add(Edge(Row, false, bOn));
					}
				}
				Start = End + 1;
			}
		}
		// And where an underground line comes up through a cutting, out to the outsides of its walls, stepping out round a
		// station's hall.
		for (int32 Index = 0; Index < Layout.Transit.Lines.Num(); ++Index)
		{
			const FDreamCityRail& Line = Layout.Transit.Lines[Index];
			if (Line.Layer >= 0 || Line.Points.Num() < 2)
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			const FRailRows Rows = RailRows(Layout.Transit, Index, [&Ground](const FVector2D& Point) { return Ground->At(Point); });
			const auto Edge = [&Line, &Rows](const int32 Row, const double Sign, const double Half)
			{
				return FVector(FVector2D(DreamCity::Transit::OffsetAt(Line, Rows.Along[Row], Sign * (Half + TunnelWall))), Rows.Ground[Row] - Rows.Depth[Row]);
			};
			for (int32 Start = 0; Start + 1 < Rows.Num();)
			{
				if (!Rows.Cut(Start))
				{
					++Start;
					continue;
				}
				int32 End = Start;
				while (End + 2 < Rows.Num() && Rows.Cut(End + 1))
				{
					++End;
				}
				TArray<FVector>& Ring = Out.AddDefaulted_GetRef();
				for (int32 Row = Start; Row <= End + 1; ++Row)
				{
					const double From = Rows.Half[Row > Start ? Row - 1 : Row];
					const double On = Rows.Half[Row <= End ? Row : Row - 1];
					Ring.Add(Edge(Row, -1.0, From));
					if (!FMath::IsNearlyEqual(On, From))
					{
						Ring.Add(Edge(Row, -1.0, On));
					}
				}
				for (int32 Row = End + 1; Row >= Start; --Row)
				{
					const double From = Rows.Half[Row <= End ? Row : Row - 1];
					const double On = Rows.Half[Row > Start ? Row - 1 : Row];
					Ring.Add(Edge(Row, 1.0, From));
					if (!FMath::IsNearlyEqual(On, From))
					{
						Ring.Add(Edge(Row, 1.0, On));
					}
				}
				Start = End + 1;
			}
		}
		return Out;
	}

	void BakeTunnels(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out, FDreamCitySurfaceMesh* Lamps)
	{
		using namespace DreamCityViaductsPrivate;

		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		TOptional<FDrawnGround> Ground;
		const auto GroundAt = [&Ground](const FVector2D& Point) { return Ground->At(Point); };
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			if (Edge.Layer >= 0 || Streets.Roads[Index].Carriageway.IsEmpty())
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			FSunkenRows Rows;
			if (!SunkenRows(Streets.Roads[Index], GroundAt, Rows))
			{
				continue;
			}
			const TArray<FVector>& Left = Rows.Left;
			const TArray<FVector>& Right = Rows.Right;
			const auto At = [](const FVector& Point, const double Z) { return FVector(Point.X, Point.Y, Z); };
			// Its lamps, along the middle of its roof wherever it is covered, every LampSpacing along it from its start.
			double Walked = 0;
			double NextLamp = LampSpacing * 0.5;
			for (int32 Row = 0; Lamps && Row + 1 < Rows.Rows; ++Row)
			{
				const FVector From = (Left[Row] + Right[Row]) * 0.5;
				const FVector To = (Left[Row + 1] + Right[Row + 1]) * 0.5;
				const double Step = FVector2D::Distance(FVector2D(From), FVector2D(To));
				while (Step > 0 && NextLamp <= Walked + Step)
				{
					const double T = (NextLamp - Walked) / Step;
					if (Rows.Covered(Row) && Rows.Covered(Row + 1))
					{
						const FVector2D Way = FVector2D(To - From).GetSafeNormal();
						const FVector2D Side(-Way.Y, Way.X);
						const FVector2D Middle = FMath::Lerp(FVector2D(From), FVector2D(To), T);
						const double Z = FMath::Lerp(Rows.Middle(Row), Rows.Middle(Row + 1), T) + TunnelHeadroom - LampDrop;
						const FVector2D Along = Way * (LampLength * 0.5);
						const FVector2D Across = Side * (LampWidth * 0.5);
						Lamps->AddPolygon({ FVector(Middle - Along - Across, Z), FVector(Middle + Along - Across, Z), FVector(Middle + Along + Across, Z), FVector(Middle - Along + Across, Z) }, FVector::DownVector);
					}
					NextLamp += LampSpacing;
				}
				Walked += Step;
			}
			for (int32 Row = 0; Row + 1 < Rows.Rows; ++Row)
			{
				if (!Rows.Below(Row) && !Rows.Below(Row + 1))
				{
					// Barely below the ground, it has no walls; the ground, cut at its edges, stands over them by its kerb's
					// height at most, and a face down to it closes that -- or, where the road stands over the ground beside it, a
					// stair's landing level with the sidewalk over land a little lower, a face from the ground up to its paving.
					const FVector2D Across = FVector2D(Right[Row] - Left[Row]).GetSafeNormal();
					for (const bool bLeft : { true, false })
					{
						const FVector A = bLeft ? Left[Row] : Right[Row];
						const FVector B = bLeft ? Left[Row + 1] : Right[Row + 1];
						const double GroundA = GroundAt(FVector2D(A));
						const double GroundB = GroundAt(FVector2D(B));
						if (GroundA - A.Z > 1.0 || GroundB - B.Z > 1.0)
						{
							Out.AddPolygon({ A, B, At(B, FMath::Max(GroundB, B.Z)), At(A, FMath::Max(GroundA, A.Z)) }, FVector(bLeft ? Across : -Across, 0.0));
						}
						else if (A.Z - GroundA > 1.0 || B.Z - GroundB > 1.0)
						{
							Out.AddPolygon({ At(A, FMath::Min(GroundA, A.Z)), At(B, FMath::Min(GroundB, B.Z)), At(B, B.Z + PavingLift), At(A, A.Z + PavingLift) },
								FVector(bLeft ? -Across : Across, 0.0));
						}
					}
					continue;
				}
				const FVector2D Along = FVector2D((Left[Row + 1] + Right[Row + 1]) - (Left[Row] + Right[Row])).GetSafeNormal();
				const FVector Up = FVector::UpVector;
				const bool bCovered = Rows.Covered(Row) && Rows.Covered(Row + 1);
				const FVector2D Inward = FVector2D(Right[Row] - Left[Row]).GetSafeNormal();
				for (const bool bLeft : { true, false })
				{
					// Its wall, facing the road, TunnelWall thick: where it is open, its coping out to where the ground is cut, its
					// outside down to the ground where the ground is lower, and a railing where it drops to the road; where it is
					// covered, its outside, closing the tunnel in.
					const TArray<FVector>& Side = bLeft ? Left : Right;
					const FVector2D Facing = bLeft ? Inward : -Inward;
					const double TopA = Rows.SideTop(Row, bLeft, bCovered);
					const double TopB = Rows.SideTop(Row + 1, bLeft, bCovered);
					const FVector A = Side[Row];
					const FVector B = Side[Row + 1];
					const FVector2D OutA = Rows.Outside(Row, bLeft);
					const FVector2D OutB = Rows.Outside(Row + 1, bLeft);
					Out.AddPolygon({ A, B, At(B, TopB), At(A, TopA) }, FVector(Facing, 0.0), FVector(bLeft ? Along : -Along, 0.0), Up, A);
					if (bCovered)
					{
						Out.AddPolygon({ FVector(OutA, A.Z - TunnelRoof), FVector(OutB, B.Z - TunnelRoof), FVector(OutB, TopB + TunnelRoof), FVector(OutA, TopA + TunnelRoof) }, FVector(-Facing, 0.0));
						continue;
					}
					Out.AddPolygon({ At(A, TopA), At(B, TopB), FVector(OutB, TopB), FVector(OutA, TopA) }, Up);
					const double GroundA = bLeft ? Rows.LeftGround[Row] : Rows.RightGround[Row];
					const double GroundB = bLeft ? Rows.LeftGround[Row + 1] : Rows.RightGround[Row + 1];
					if (TopA - GroundA > 1.0 || TopB - GroundB > 1.0)
					{
						Out.AddPolygon({ FVector(OutA, FMath::Min(GroundA, TopA) - WallFoot), FVector(OutB, FMath::Min(GroundB, TopB) - WallFoot), FVector(OutB, TopB), FVector(OutA, TopA) }, FVector(-Facing, 0.0));
					}
					if (FMath::Min(TopA - A.Z, TopB - B.Z) > RailingDrop)
					{
						const bool bBefore = Row > 0 && !(Rows.Covered(Row - 1) && Rows.Covered(Row)) && FMath::Min(Rows.SideTop(Row - 1, bLeft, false) - Side[Row - 1].Z, TopA - A.Z) > RailingDrop;
						const bool bAfter = Row + 2 < Rows.Rows && !(Rows.Covered(Row + 1) && Rows.Covered(Row + 2)) && FMath::Min(TopB - B.Z, Rows.SideTop(Row + 2, bLeft, false) - Side[Row + 2].Z) > RailingDrop;
						AddParapet(Out, At(A, TopA), At(B, TopB), -Facing, !bBefore, !bAfter);
					}
				}
				// Its roof, where it is covered at both ends of the stretch: its underside, and its top, under the ground.
				if (bCovered)
				{
					const double TopA = Rows.Middle(Row) + TunnelHeadroom;
					const double TopB = Rows.Middle(Row + 1) + TunnelHeadroom;
					Out.AddPolygon({ At(Left[Row], TopA), At(Right[Row], TopA), At(Right[Row + 1], TopB), At(Left[Row + 1], TopB) }, FVector::DownVector);
					Out.AddPolygon({ FVector(Rows.Outside(Row, true), TopA + TunnelRoof), FVector(Rows.Outside(Row, false), TopA + TunnelRoof),
						FVector(Rows.Outside(Row + 1, false), TopB + TunnelRoof), FVector(Rows.Outside(Row + 1, true), TopB + TunnelRoof) }, Up);
				}
				// A portal over a mouth, from the roof up to the ground beside it, facing the cutting.
				if (Rows.Covered(Row) != Rows.Covered(Row + 1))
				{
					const int32 Mouth = Rows.Covered(Row) ? Row : Row + 1;
					const FVector2D Facing = Rows.Covered(Row) ? Along : -Along;
					const double Roof = Rows.Middle(Mouth) + TunnelHeadroom;
					const double OverLeft = FMath::Max(Rows.LeftGround[Mouth], Roof + TunnelRoof);
					const double OverRight = FMath::Max(Rows.RightGround[Mouth], Roof + TunnelRoof);
					Out.AddPolygon({ At(Left[Mouth], Roof), At(Right[Mouth], Roof), At(Right[Mouth], OverRight), At(Left[Mouth], OverLeft) }, FVector(Facing, 0.0), FVector(Inward, 0.0), Up, At(Left[Mouth], Roof));
				}
			}
			// A wall across where the road ends below the ground.
			for (const bool bStart : { true, false })
			{
				const int32 Row = bStart ? 0 : Rows.Rows - 1;
				const int32 Node = bStart ? Edge.StartNode : Edge.EndNode;
				if (!Rows.Below(Row) || !Network.Nodes.IsValidIndex(Node) || Network.Nodes[Node].Links.Num() != 1
					|| DeckAt(Layout.Platforms, (Left[Row] + Right[Row]) * 0.5, 150.0) != INDEX_NONE)
				{
					continue;
				}
				const int32 Next = bStart ? 1 : Rows.Rows - 2;
				const FVector2D Facing = FVector2D((Left[Next] + Right[Next]) - (Left[Row] + Right[Row])).GetSafeNormal();
				Out.AddPolygon({ Left[Row], Right[Row], At(Right[Row], Rows.Top(Row)), At(Left[Row], Rows.Top(Row)) }, FVector(Facing, 0.0));
			}
		}
		// The roof over a junction below the ground, covered, and its walls round its corners, from one road's wall to the next's,
		// up to the roof.
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			const FDreamCityNode& Here = Network.Nodes[Node];
			if (Here.Layer >= 0)
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			if (Ground->At(FVector2D(Here.Position)) - Here.Position.Z < TunnelHeadroom + TunnelRoof)
			{
				continue;
			}
			for (const TArray<FVector2D>& Piece : Streets.NodeSurface(Node))
			{
				TArray<FVector> Ring;
				for (const FVector2D& Point : Piece)
				{
					Ring.Emplace(Point.X, Point.Y, Here.Position.Z + TunnelHeadroom);
				}
				Out.AddPolygon(Ring, FVector::DownVector);
			}
			const double Floor = Here.Position.Z;
			const double Top = Floor + TunnelHeadroom;
			for (const TArray<FVector2D>& Kerb : Streets.Junctions[Node].Kerbs)
			{
				for (int32 Index = 0; Index + 1 < Kerb.Num(); ++Index)
				{
					const FVector2D& A = Kerb[Index];
					const FVector2D& B = Kerb[Index + 1];
					if (FVector2D::Distance(A, B) < 1.0)
					{
						continue;
					}
					// The face lies on a corner's left, its kerb running counter-clockwise round it: the wall faces it.
					const FVector2D Along = (B - A).GetSafeNormal();
					Out.AddPolygon({ FVector(A, Floor), FVector(B, Floor), FVector(B, Top), FVector(A, Top) }, FVector(-Along.Y, Along.X, 0.0));
				}
			}
		}
	}

	void BakeViaducts(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out)
	{
		using namespace DreamCityViaductsPrivate;

		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		const TArray<FDreamCityRaisedRows> Raised = RaisedRows(Layout, BlockLandZ);
		// The ground as drawn under a fill: fitted to the streets on ground of the city's own, else the land of the blocks.
		const FDrawnGround Ground(Layout, BlockLandZ);
		const auto Drawn = [&Ground](const FVector2D& Point) { return Ground.At(Point); };
		// Where a walkway runs against the buildings that open onto it.
		const TArray<FDreamCityWalkwayFront> Fronts = WalkwayFronts(Layout);
		// Each raised node's face: its pieces at their heights, and the face grown a little, where a road's edge that lies
		// against it carries on into it and has no parapet.
		TArray<TArray<TArray<FVector>>> NodeRings;
		TArray<TArray<FPolygon>> NodePieces;
		TArray<TArray<FPolygon>> NodeReach;
		NodeRings.SetNum(Network.Nodes.Num());
		NodePieces.SetNum(Network.Nodes.Num());
		NodeReach.SetNum(Network.Nodes.Num());
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			if (Network.Nodes[Node].Layer <= 0)
			{
				continue;
			}
			NodeRings[Node] = Streets.NodeRings(Node, Network.Nodes[Node].Position.Z);
			for (const TArray<FVector>& Ring : NodeRings[Node])
			{
				TArray<FVector2D> Flat;
				for (const FVector& Point : Ring)
				{
					Flat.Add(FVector2D(Point));
				}
				if (Flat.Num() >= 3)
				{
					NodePieces[Node].Add(DreamCityGeometry::RingPolygon(Flat));
				}
			}
			NodeReach[Node] = DreamCityGeometry::Offset(DreamCityGeometry::Union(NodePieces[Node]), CarriedOn);
		}
		// Where two raised roads leave a node side by side, the gore between their decks (DreamCity::Gores): its slab's underside
		// out to its nose -- its top is paved with the streets -- and across the nose the slab's end with a parapet on it; each
		// road's edge along it carries on into it and has none.
		TArray<TArray<FPolygon>> Gores;
		Gores.SetNum(Network.SubEdges.Num());
		for (const FDreamCityGore& Gore : DreamCity::Gores(Layout))
		{
			if (!Gore.bDecked)
			{
				continue;
			}
			const FVector Drop(0.0, 0.0, -DreamCity::DeckThicknessOf(DreamCity::OnFootOnly(Layout, Gore.Node)));
			for (int32 Rib = 0; Rib + 1 < Gore.Right.Num(); ++Rib)
			{
				const FVector& R0 = Gore.Right[Rib];
				const FVector& R1 = Gore.Right[Rib + 1];
				const FVector& L0 = Gore.Left[Rib];
				const FVector& L1 = Gore.Left[Rib + 1];
				if (FVector::Dist2D(R0, L0) < 1.0 && FVector::Dist2D(R1, L1) < 1.0)
				{
					continue;
				}
				Out.AddPolygon({ R0 + Drop, L0 + Drop, L1 + Drop, R1 + Drop }, FVector::DownVector);
			}
			// Its nose: the slab's end across, and a parapet on it facing back along the gore.
			const FVector& NoseA = Gore.Right.Last();
			const FVector& NoseB = Gore.Left.Last();
			const TArray<FVector> Middle = Gore.Middle();
			const FVector2D Back = FVector2D(Middle[0] - Middle.Last()).GetSafeNormal();
			if (FVector::Dist2D(NoseA, NoseB) > DreamCity::DeckParapetThickness)
			{
				Out.AddPolygon({ NoseA + Drop, NoseB + Drop, NoseB, NoseA }, FVector(-Back, 0.0));
				AddParapet(Out, NoseA, NoseB, Back, true, true);
			}
			for (const FPolygon& Grown : DreamCityGeometry::Offset({ DreamCityGeometry::RingPolygon(Gore.Outline()) }, CarriedOn))
			{
				Gores[Gore.Near].Add(Grown);
				Gores[Gore.Far].Add(Grown);
			}
		}
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			if (Edge.Layer <= 0 || Streets.Roads[Index].Carriageway.IsEmpty())
			{
				continue;
			}
			const TArray<FPolygon>& Gore = Gores[Index];
			const bool bMoving = Streets.Roads[Index].Moving > 0.0;
			const auto ParapetAt = [&NodeReach, &Edge, &Gore, &Fronts, bMoving](const FVector& Edged)
			{
				// A way that moves has its profile's sides -- an escalator's balustrades -- and no parapet; and where it runs
				// against a building that opens onto it, the building's front stands in its place.
				if (bMoving || AgainstWalkwayFront(Fronts, Edged))
				{
					return false;
				}
				const FVector2D Point(Edged);
				for (const int32 Node : { Edge.StartNode, Edge.EndNode })
				{
					if (!NodeReach.IsValidIndex(Node))
					{
						continue;
					}
					for (const FPolygon& Reach : NodeReach[Node])
					{
						if (DreamCityGeometry::PointInPolygon(Point, Reach))
						{
							return false;
						}
					}
				}
				return !Gore.ContainsByPredicate([&Point](const FPolygon& Piece) { return DreamCityGeometry::PointInPolygon(Point, Piece); });
			};
			// A road that ends in the air is closed there; where it meets a junction the junction's own underside carries on.
			AddSlab(Out, Raised[Index], Network.Nodes[Edge.StartNode].Links.Num() == 1, Network.Nodes[Edge.EndNode].Links.Num() == 1, Drawn, ParapetAt, Streets.Roads[Index].bFoot);
		}
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			if (Network.Nodes[Node].Layer <= 0)
			{
				continue;
			}
			for (const TArray<FVector>& Ring : NodeRings[Node])
			{
				TArray<FVector> Under = Ring;
				for (FVector& Point : Under)
				{
					Point.Z -= DeckThicknessOf(OnFootOnly(Layout, Node));
				}
				Out.AddPolygon(Under, FVector::DownVector);
			}
			AddNodeEdges(Out, Layout, Raised, Node, NodeRings[Node], NodePieces[Node], Drawn, false, Fronts);
		}
		// A junction on the ground that a raised road comes down to rises to meet its cut: along each edge no road carries on
		// across, a wall down to the ground, at the heights the junction is drawn at.
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Streets.Junctions[Node];
			if (Network.Nodes[Node].Layer != 0 || Junction.bMerge || Junction.Polygon.Num() < 3
				|| !Network.Nodes[Node].Links.ContainsByPredicate([&Network](const FDreamCityNodeLink& Link) { return Network.SubEdges.IsValidIndex(Link.SubEdge) && Network.SubEdges[Link.SubEdge].Layer > 0; }))
			{
				continue;
			}
			const double Z = Network.Nodes[Node].Position.Z;
			const TArray<FVector> Cuts = DreamCity::JunctionCuts(Layout, Node);
			const auto FaceAt = [&Streets, Node, Z](const FVector2D& Point) { return Streets.FaceHeight(Node, Z, Point); };
			TArray<TArray<FVector2D>> Flat = { Junction.Polygon };
			for (int32 Corner = 0; Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
			{
				TArray<FVector2D>& Ring = Flat.Add_GetRef(Junction.Kerbs[Corner]);
				for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
				{
					Ring.Add(Junction.StreetLines[Corner][Index]);
				}
			}
			TArray<TArray<FVector>> Rings;
			TArray<FPolygon> Pieces;
			for (const TArray<FVector2D>& Ring : Flat)
			{
				if (Ring.Num() < 3 || FMath::Abs(DreamCityGeometry::SignedArea(Ring)) < 1.0)
				{
					continue;
				}
				const TArray<double> Heights = DreamCity::GradedRingHeights(Ring, Cuts, FaceAt);
				TArray<FVector>& Lifted = Rings.AddDefaulted_GetRef();
				for (int32 Index = 0; Index < Ring.Num(); ++Index)
				{
					Lifted.Emplace(Ring[Index], Heights[Index]);
				}
				Pieces.Add(DreamCityGeometry::RingPolygon(Ring));
			}
			AddNodeEdges(Out, Layout, Raised, Node, Rings, Pieces, Drawn, /*bOnGround=*/true);
		}
		for (const FDreamCityPier& Pier : PlacePiers(Layout, BlockLandZ))
		{
			AddPier(Out, Pier);
		}
	}

	void BakePierLights(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out)
	{
		using namespace DreamCityViaductsPrivate;
		if (!Layout.bPierLights)
		{
			return;
		}
		TArray<FDreamCityPier> Piers = PlacePiers(Layout, BlockLandZ);
		Piers.Append(PlaceRailPiers(Layout, BlockLandZ));
		for (const FDreamCityPier& Pier : Piers)
		{
			const double Across = FMath::Clamp(Pier.DeckWidth * ColumnShare, ColumnLeast, ColumnMost);
			const double Bottom = Pier.Foot.Z + PierLightFoot;
			const double Top = Pier.Top - CapDepth - PierLightHead;
			if (Pier.bFoot || Pier.Top - CapDepth - Pier.Foot.Z < PierLightLeast || Top <= Bottom)
			{
				continue;
			}
			const FVector2D Along = Pier.Along.GetSafeNormal();
			const FVector2D Side(-Along.Y, Along.X);
			const FVector2D At(Pier.Foot);
			// Each face: its way out, how far out it lies, and how wide it is.
			struct FFace
			{
				FVector2D Out;
				double Reach;
				double Width;
			};
			const FFace Faces[] = { { Side, Across * 0.5, ColumnLength }, { -Side, Across * 0.5, ColumnLength }, { Along, ColumnLength * 0.5, Across }, { -Along, ColumnLength * 0.5, Across } };
			for (const FFace& Face : Faces)
			{
				const FVector2D Out2D = Face.Out;
				const FVector2D Right(-Out2D.Y, Out2D.X);
				const double Half = Face.Width * 0.5 - PierLightInset;
				if (Half <= 0.0)
				{
					continue;
				}
				const FVector2D Middle = At + Out2D * (Face.Reach + PierLightProud);
				const FVector2D A = Middle - Right * Half;
				const FVector2D B = Middle + Right * Half;
				Out.AddPolygon({ FVector(A, Bottom), FVector(B, Bottom), FVector(B, Top), FVector(A, Top) }, FVector(Out2D, 0.0));
			}
		}
	}
}

namespace DreamCity
{
	bool OnFootOnly(const FDreamCityLayout& Layout, const int32 Node)
	{
		const FDreamCityNetwork& Network = Layout.Network;
		if (!Network.Nodes.IsValidIndex(Node) || Network.Nodes[Node].Links.IsEmpty())
		{
			return false;
		}
		return !Network.Nodes[Node].Links.ContainsByPredicate([&Layout](const FDreamCityNodeLink& Link)
		{
			return !Layout.Streets.Roads.IsValidIndex(Link.SubEdge) || !Layout.Streets.Roads[Link.SubEdge].bFoot;
		});
	}

	void AddCeilings(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ, TArray<FDreamCityCeiling>& Out)
	{
		using namespace DreamCityViaductsPrivate;

		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		// The raised roads' decks, row to row, and their raised nodes' faces.
		const TArray<FDreamCityRaisedRows> Raised = RaisedRows(Layout, BlockLandZ);
		for (int32 Index = 0; Index < Raised.Num(); ++Index)
		{
			const FDreamCityRaisedRows& Rows = Raised[Index];
			const double Thickness = DeckThicknessOf(Streets.Roads.IsValidIndex(Index) && Streets.Roads[Index].bFoot);
			for (int32 Row = 0; Row + 1 < Rows.Left.Num() && Row + 1 < Rows.Right.Num(); ++Row)
			{
				Out.Add(FDreamCityCeiling::Stretch(Rows.Left[Row], Rows.Right[Row], Rows.Right[Row + 1], Rows.Left[Row + 1], -Thickness, Thickness));
			}
		}
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			if (Network.Nodes[Node].Layer <= 0)
			{
				continue;
			}
			for (const TArray<FVector>& Ring : Streets.NodeRings(Node, Network.Nodes[Node].Position.Z))
			{
				TArray<FVector2D> Flat;
				double Lowest = TNumericLimits<double>::Max();
				for (const FVector& Point : Ring)
				{
					Flat.Add(FVector2D(Point));
					Lowest = FMath::Min(Lowest, Point.Z);
				}
				const double Thickness = DeckThicknessOf(OnFootOnly(Layout, Node));
				if (Flat.Num() >= 3)
				{
					Out.Add(FDreamCityCeiling::Level(MoveTemp(Flat), Lowest - Thickness, Thickness));
				}
			}
		}

		// The raised rail lines' decks and their stations' platforms.
		const FDreamCityTransit& Rails = Layout.Transit;
		const auto Band = [&Out](const FDreamCityRail& Line, const TArray<double>& Rows, const double From, const double To)
		{
			for (int32 Row = 0; Row + 1 < Rows.Num(); ++Row)
			{
				Out.Add(FDreamCityCeiling::Stretch(Transit::OffsetAt(Line, Rows[Row], From), Transit::OffsetAt(Line, Rows[Row], To),
					Transit::OffsetAt(Line, Rows[Row + 1], To), Transit::OffsetAt(Line, Rows[Row + 1], From), -DeckThickness, DeckThickness));
			}
		};
		for (const FDreamCityRail& Line : Rails.Lines)
		{
			const double Length = Transit::LengthOf(Line);
			if (Line.Layer > 0 && Line.Points.Num() >= 2 && Length > 0.0)
			{
				Band(Line, RowsBetween(Line, 0.0, Length), -Line.Width * 0.5, Line.Width * 0.5);
			}
		}
		for (const FDreamCityStation& Station : Rails.Stations)
		{
			if (!Rails.Lines.IsValidIndex(Station.Line) || Rails.Lines[Station.Line].Layer <= 0)
			{
				continue;
			}
			const FDreamCityRail& Line = Rails.Lines[Station.Line];
			double Edge = 0.0;
			double Outer = 0.0;
			Transit::PlatformReach(Line, Edge, Outer);
			Band(Line, RowsBetween(Line, Station.Along - Line.Platform * 0.5, Station.Along + Line.Platform * 0.5), -Outer, Outer);
		}

		// The tunnels' roofs, where they are covered, and the roofs over the covered junctions.
		TOptional<FDrawnGround> Ground;
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
		{
			if (Network.SubEdges[Index].Layer >= 0 || Streets.Roads[Index].Carriageway.IsEmpty())
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			FSunkenRows Rows;
			if (!SunkenRows(Streets.Roads[Index], [&Ground](const FVector2D& Point) { return Ground->At(Point); }, Rows))
			{
				continue;
			}
			for (int32 Row = 0; Row + 1 < Rows.Rows; ++Row)
			{
				if (Rows.Covered(Row) && Rows.Covered(Row + 1))
				{
					Out.Add(FDreamCityCeiling::Stretch(Rows.Left[Row], Rows.Right[Row], Rows.Right[Row + 1], Rows.Left[Row + 1], TunnelHeadroom, TunnelRoof));
				}
			}
		}
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			const FDreamCityNode& Here = Network.Nodes[Node];
			if (Here.Layer >= 0)
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			if (Ground->At(FVector2D(Here.Position)) - Here.Position.Z < TunnelHeadroom + TunnelRoof)
			{
				continue;
			}
			for (const TArray<FVector2D>& Piece : Streets.NodeSurface(Node))
			{
				Out.Add(FDreamCityCeiling::Level(Piece, Here.Position.Z + TunnelHeadroom, TunnelRoof));
			}
		}
	}
}
