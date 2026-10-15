// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityViaducts.h"

#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "Misc/Optional.h"

namespace DreamCityViaductsPrivate
{
	using DreamCityGeometry::FPolygon;

	/** A pier is moved along its road, in steps of this share of its span and up to ShiftSteps of them either way, to clear
	 *  the lanes of a road under it. */
	constexpr double ShiftShare = 1.0 / 16.0;
	constexpr int32 ShiftSteps = 4;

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

	/** A pier whose footprint is covered more than this by lanes stands on them. */
	constexpr double LaneShare = 0.1;

	/** Rows closer than this are one, cm. */
	constexpr double SameRow = 1e-3;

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

	/** The lanes of the ground roads near a raised one, and the faces of the junctions there: where a pier is kept off. A
	 *  median is no lane. */
	class FLanes
	{
	public:
		FLanes(const FDreamCityLayout& Layout, const FBox2D& Reach)
		{
			const FDreamCityNetwork& Network = Layout.Network;
			const FDreamCityStreets& Streets = Layout.Streets;
			for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
			{
				const FDreamCityRoadSurface& Road = Streets.Roads[Index];
				if (Network.SubEdges[Index].Layer != 0 || Road.Carriageway.IsEmpty())
				{
					continue;
				}
				TArray<FVector2D> Ring = Outline(Road.Carriageway);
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
				if (!Road.Median.IsEmpty())
				{
					Lanes = DreamCityGeometry::Difference(Lanes, { DreamCityGeometry::RingPolygon(Outline(Road.Median)) });
				}
				Add(Lanes);
			}
			for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
			{
				const FDreamCityJunction& Junction = Streets.Junctions[Node];
				if (Network.Nodes[Node].Layer != 0 || Junction.Polygon.Num() < 3)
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
		}

		/** Whether lanes cover more of the footprint than a pier may stand on. */
		bool Covers(const FPolygon& Footprint) const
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
			return Covered > DreamCityGeometry::PolygonArea(Footprint) * LaneShare;
		}

	private:
		void Add(TConstArrayView<FPolygon> Added)
		{
			for (const FPolygon& Polygon : Added)
			{
				Polygons.Add(Polygon);
				Bounds.Add(DreamCityGeometry::PolygonBounds(Polygon));
			}
		}

		TArray<FPolygon> Polygons;
		TArray<FBox2D> Bounds;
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

	void AddPier(FDreamCitySurfaceMesh& Out, const FDreamCityPier& Pier)
	{
		const double Across = FMath::Clamp(Pier.DeckWidth * ColumnShare, ColumnLeast, ColumnMost);
		const double Bottom = Pier.Foot.Z - Footing;
		const double CapBottom = Pier.Top - CapDepth;
		const FVector2D At(Pier.Foot.X, Pier.Foot.Y);
		AddBox(Out, At, Pier.Along, ColumnLength, Across, Bottom, CapBottom, /*bUnderside=*/false);
		AddBox(Out, At, Pier.Along, CapLength, FMath::Max(Across, Pier.DeckWidth * CapShare), CapBottom, Pier.Top, /*bUnderside=*/true);
	}

	/** The slab under one raised road's surfaces: its underside, its two edges, and its ends where the road ends there. */
	void AddSlab(FDreamCitySurfaceMesh& Out, const FDreamCityRoadSurface& Road, const bool bCloseStart, const bool bCloseEnd)
	{
		const TArray<FVector>* Left = nullptr;
		const TArray<FVector>* Right = nullptr;
		OuterEdges(Road, Left, Right);
		const int32 Rows = FMath::Min(Left->Num(), Right->Num());
		if (Rows < 2)
		{
			return;
		}
		const FVector Drop(0.0, 0.0, -DreamCity::DeckThickness);
		double Station = 0;
		for (int32 Row = 0; Row + 1 < Rows; ++Row)
		{
			const FVector& L0 = (*Left)[Row];
			const FVector& L1 = (*Left)[Row + 1];
			const FVector& R0 = (*Right)[Row];
			const FVector& R1 = (*Right)[Row + 1];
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
			Out.AddPolygon({ (*Left)[0], (*Left)[0] + Drop, (*Right)[0] + Drop, (*Right)[0] }, FVector(Backward, 0.0));
		}
		if (bCloseEnd)
		{
			const FVector2D Forward = FVector2D(((*Left)[Rows - 1] + (*Right)[Rows - 1]) * 0.5 - ((*Left)[Rows - 2] + (*Right)[Rows - 2]) * 0.5).GetSafeNormal();
			Out.AddPolygon({ (*Left)[Rows - 1], (*Left)[Rows - 1] + Drop, (*Right)[Rows - 1] + Drop, (*Right)[Rows - 1] }, FVector(Forward, 0.0));
		}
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
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			const FDreamCityRoadSurface& Road = Streets.Roads[Index];
			if (Edge.Layer <= 0 || Road.PierSpacing <= 0 || Road.Carriageway.IsEmpty())
			{
				continue;
			}
			const FDeck Deck = DeckOf(Road);
			if (Deck.Centre.Num() < 2 || Deck.Length() <= 0)
			{
				continue;
			}
			if (!Ground.IsSet())
			{
				Ground.Emplace(Layout, BlockLandZ);
			}
			const int32 Count = FMath::Max(1, FMath::CeilToInt32(Deck.Length() / Road.PierSpacing));
			const double Span = Deck.Length() / Count;
			FBox2D Reach(ForceInit);
			for (const FVector& Point : Deck.Centre)
			{
				Reach += FVector2D(Point);
			}
			const FLanes Lanes(Layout, Reach.ExpandBy(Span * ShiftShare * ShiftSteps + 1000.0));
			for (int32 Pier = 0; Pier < Count; ++Pier)
			{
				const double Nominal = Span * (Pier + 0.5);
				FVector2D Along = FVector2D::ZeroVector;
				double Width = 0;
				FVector Centre = Deck.At(Nominal, Along, Width);
				// The nearest place to where it should stand, within a quarter of a span, that is clear of the lanes under
				// the deck; where there is none it stands where it should, and the road under it is left alone.
				const auto Clear = [&Lanes, &Deck](const double At, FVector2D& OutAlong, double& OutWidth, FVector& OutCentre)
				{
					OutCentre = Deck.At(FMath::Clamp(At, 0.0, Deck.Length()), OutAlong, OutWidth);
					return !Lanes.Covers(DreamCityGeometry::RingPolygon(Rectangle(FVector2D(OutCentre), OutAlong, ColumnLength, FMath::Clamp(OutWidth * ColumnShare, ColumnLeast, ColumnMost))));
				};
				if (!Clear(Nominal, Along, Width, Centre))
				{
					const FVector2D NominalAlong = Along;
					const double NominalWidth = Width;
					const FVector NominalCentre = Centre;
					bool bMoved = false;
					for (int32 Step = 1; Step <= ShiftSteps && !bMoved; ++Step)
					{
						for (const double Sign : { 1.0, -1.0 })
						{
							if (Clear(Nominal + Sign * Step * Span * ShiftShare, Along, Width, Centre))
							{
								bMoved = true;
								break;
							}
						}
					}
					if (!bMoved)
					{
						Along = NominalAlong;
						Width = NominalWidth;
						Centre = NominalCentre;
					}
				}
				FDreamCityPier Made;
				Made.SubEdge = Edge.Id;
				Made.Foot = FVector(Centre.X, Centre.Y, Ground->At(FVector2D(Centre)));
				Made.Top = Centre.Z - DeckThickness;
				Made.Along = Along;
				Made.DeckWidth = Width;
				if (Made.Top - Made.Foot.Z >= LeastPierHeight)
				{
					Piers.Add(Made);
				}
			}
		}
		return Piers;
	}

	void BakeViaducts(const FDreamCityLayout& Layout, const TConstArrayView<double> BlockLandZ, FDreamCitySurfaceMesh& Out)
	{
		using namespace DreamCityViaductsPrivate;

		const FDreamCityNetwork& Network = Layout.Network;
		const FDreamCityStreets& Streets = Layout.Streets;
		for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
		{
			const FDreamCitySubEdge& Edge = Network.SubEdges[Index];
			if (Edge.Layer <= 0 || Streets.Roads[Index].Carriageway.IsEmpty())
			{
				continue;
			}
			// A road that ends in the air is closed there; where it meets a junction the junction's own underside carries on.
			AddSlab(Out, Streets.Roads[Index], Network.Nodes[Edge.StartNode].Links.Num() == 1, Network.Nodes[Edge.EndNode].Links.Num() == 1);
		}
		for (int32 Node = 0; Node < Network.Nodes.Num() && Node < Streets.Junctions.Num(); ++Node)
		{
			if (Network.Nodes[Node].Layer <= 0)
			{
				continue;
			}
			for (const TArray<FVector2D>& Piece : Streets.NodeSurface(Node))
			{
				TArray<FVector> Ring;
				for (const FVector2D& Point : Piece)
				{
					Ring.Emplace(Point.X, Point.Y, Network.Nodes[Node].Position.Z - DeckThickness);
				}
				Out.AddPolygon(Ring, FVector::DownVector);
			}
		}
		for (const FDreamCityPier& Pier : PlacePiers(Layout, BlockLandZ))
		{
			AddPier(Out, Pier);
		}
	}
}
