// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityYards.h"

#include "Algo/Reverse.h"
#include "Async/ParallelFor.h"
#include "DreamCityFootprint.h"
#include "DreamCityGeometry.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityGroundDressing.h"
#include "DreamCityKit.h"
#include "DreamCityLayout.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityRandom.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTerrain.h"

namespace DreamCityYardsPrivate
{
	using DreamCityGeometry::FPolygon;
	namespace Tags = DreamCity::YardEdgeTags;

	/** A point this near an edge lies on it, cm: far past the booleans' rounding, far short of anything drawn. */
	constexpr double OnLine = 1.0e-3;

	/** How far across an edge what lies there is looked for, cm. */
	constexpr double Probe = 0.1;

	/** Less ground than this, cm2, is none: a hairline the booleans leave where two boundaries meet. */
	constexpr double Hair = 1.0;

	/** How much of a yard's outline must lie along a street for it to face that street, cm. */
	constexpr double Faces = 50.0;

	/** How far past a lot the cells round its building reach, cm. */
	constexpr double Margin = 100.0;

	/** How far a way's strip reaches on past its building's wall and its street line before they cut it back, cm. */
	constexpr double WayPast = 10.0;

	/** Where a lot's front turns more than this, degrees, a corner ends the run of it the lot is named after. */
	constexpr double RunTurn = 40.0;

	/** The cells round a building, in its lot's frame: X along its front, Y in from it. */
	enum ECell : int32
	{
		FrontMiddle = 0,
		FrontRight,
		RightMiddle,
		BackRight,
		BackMiddle,
		BackLeft,
		LeftMiddle,
		FrontLeft,
		Centre,
		Whole,
	};

	/** The column and row of each cell, 0 to 2, X then Y. */
	const FIntPoint CellAt[] = { { 1, 0 }, { 2, 0 }, { 2, 1 }, { 2, 2 }, { 1, 2 }, { 0, 2 }, { 0, 1 }, { 0, 0 }, { 1, 1 } };

	TArray<FVector2D> OuterRing(const FPolygon& Polygon)
	{
		TArray<FVector2D> Ring = Polygon.GetOuter().GetVertices();
		if (DreamCityGeometry::SignedArea(Ring) < 0.0)
		{
			Algo::Reverse(Ring);
		}
		return Ring;
	}

	/** The parts of some polygons without holes that are ground: at least Hair, and wide enough to be a yard. */
	TArray<TArray<FVector2D>> Grounds(const TConstArrayView<FPolygon> Polygons)
	{
		TArray<TArray<FVector2D>> Out;
		for (const FPolygon& Polygon : Polygons)
		{
			for (const FPolygon& Part : DreamCityGeometry::WithoutHoles(Polygon))
			{
				TArray<FVector2D> Ring = OuterRing(Part);
				if (Ring.Num() >= 3 && DreamCityGeometry::SignedArea(Ring) >= Hair && DreamCity::FootprintWidth(Ring, 1.0) >= DreamCity::Yards::LeastWidth)
				{
					Out.Add(MoveTemp(Ring));
				}
			}
		}
		return Out;
	}

	TArray<FPolygon> PolygonsOf(const TConstArrayView<TArray<FVector2D>> Rings)
	{
		TArray<FPolygon> Out;
		for (const TArray<FVector2D>& Ring : Rings)
		{
			Out.Add(DreamCityGeometry::RingPolygon(Ring));
		}
		return Out;
	}

	FBox2D BoundsOf(const TConstArrayView<FVector2D> Ring)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Point : Ring)
		{
			Box += Point;
		}
		return Box;
	}

	bool OnSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B, double& OutT)
	{
		return DreamCityGeometry::DistanceToSegment(Point, A, B, OutT) <= OnLine;
	}

	/** How long the boundary two rings share: the stretches of their edges that lie along each other. */
	double SharedLength(const TConstArrayView<FVector2D> A, const TConstArrayView<FVector2D> B)
	{
		double Shared = 0.0;
		for (int32 I = 0; I < A.Num(); ++I)
		{
			const FVector2D& P = A[I];
			const FVector2D& Q = A[(I + 1) % A.Num()];
			const double Length = FVector2D::Distance(P, Q);
			if (Length <= OnLine)
			{
				continue;
			}
			const FVector2D Along = (Q - P) / Length;
			for (int32 J = 0; J < B.Num(); ++J)
			{
				const FVector2D& R = B[J];
				const FVector2D& S = B[(J + 1) % B.Num()];
				double T = 0.0;
				const FVector2D Cross(Along.Y, -Along.X);
				if (FMath::Abs(FVector2D::DotProduct(R - P, Cross)) > OnLine || FMath::Abs(FVector2D::DotProduct(S - P, Cross)) > OnLine)
				{
					continue;
				}
				const double From = FMath::Max(0.0, FMath::Min(FVector2D::DotProduct(R - P, Along), FVector2D::DotProduct(S - P, Along)));
				const double To = FMath::Min(Length, FMath::Max(FVector2D::DotProduct(R - P, Along), FVector2D::DotProduct(S - P, Along)));
				Shared += FMath::Max(0.0, To - From);
			}
		}
		return Shared;
	}

	/** The one ring round two that meet, or nothing where they do not make one ring without holes. */
	bool Joined(const TArray<FVector2D>& A, const TArray<FVector2D>& B, TArray<FVector2D>& Out)
	{
		const TArray<FPolygon> United = DreamCityGeometry::Union({ DreamCityGeometry::RingPolygon(A), DreamCityGeometry::RingPolygon(B) });
		if (United.Num() != 1 || United[0].HasHoles())
		{
			return false;
		}
		Out = OuterRing(United[0]);
		return true;
	}

	/** A lot's frame: its origin where its polygon starts, X along the run of its front from there -- the chord of the street it
	 *  is named after -- and Y in from it; an inner lot's along its first edge. */
	struct FLotFrame
	{
		FVector2D Origin = FVector2D::ZeroVector;
		FVector2D X = FVector2D(1.0, 0.0);
		FVector2D Y = FVector2D(0.0, 1.0);

		FVector2D Local(const FVector2D& Point) const
		{
			const FVector2D D = Point - Origin;
			return FVector2D(FVector2D::DotProduct(D, X), FVector2D::DotProduct(D, Y));
		}

		/** How many of the lot's edges from its first are the front it is named after: its run along that street, ended where the
		 *  street turns a corner, as a lot's frontage runs are (Layout.md, Lots); 0 for a lot that faces none. */
		int32 Named = 0;

		FVector2D World(const double U, const double V) const
		{
			return Origin + X * U + Y * V;
		}

		static FLotFrame Of(const FDreamCityLot& Lot)
		{
			FLotFrame Frame;
			const int32 Count = Lot.Polygon.Num();
			Frame.Origin = Lot.Polygon[0];
			int32 End = 1;
			const auto Direction = [&Lot, Count](const int32 Edge) { return (Lot.Polygon[(Edge + 1) % Count] - Lot.Polygon[Edge]).GetSafeNormal(); };
			if (Lot.Edges.IsValidIndex(0) && Lot.Edges[0].Category == EDreamCityEdgeCategory::Front)
			{
				const double MostTurn = FMath::Cos(FMath::DegreesToRadians(RunTurn));
				while (End < Count && Lot.Edges.IsValidIndex(End) && Lot.Edges[End].Category == EDreamCityEdgeCategory::Front && Lot.Edges[End].Neighbor == Lot.Edges[0].Neighbor
					&& FVector2D::DotProduct(Direction(End - 1), Direction(End)) >= MostTurn)
				{
					++End;
				}
				Frame.Named = End;
			}
			FVector2D Along = Lot.Polygon[End % Count] - Frame.Origin;
			if (!Along.Normalize())
			{
				Along = Lot.Polygon[1 % Count] - Frame.Origin;
				if (!Along.Normalize())
				{
					Along = FVector2D(1.0, 0.0);
				}
			}
			Frame.X = Along;
			Frame.Y = FVector2D(-Along.Y, Along.X);
			return Frame;
		}
	};

	/** A piece of a lot's yard as it is cut: its ring, its kind and the cell round the building it is named by. */
	struct FPart
	{
		TArray<FVector2D> Ring;
		EDreamCityYardKind Kind = EDreamCityYardKind::Front;
		int32 Cell = FrontMiddle;
	};

	/** The ground of one lot: its building's, its yards uncarved and the strips its ways out take. */
	struct FLotGround
	{
		int32 Lot = INDEX_NONE;
		bool bLaid = false;
		TArray<FPolygon> Building;
		TArray<FPolygon> Yard;
		FLotFrame Frame;
		TArray<FPart> Parts;
		/** The ways out of its building, by index in the layout's connections, with the strip each takes. */
		TArray<int32> Ways;
		TArray<TArray<FVector2D>> Strips;
	};

	/** Of how much a ring's outline lies along its lot's edges of each kind: along a street or open ground other than the run of
	 *  front the lot is named after -- another street, or the same round a corner -- and along any front at all. */
	void FrontsOf(const TArray<FVector2D>& Ring, const FDreamCityLot& Lot, const int32 Named, double& OutOther, double& OutAny)
	{
		OutOther = 0.0;
		OutAny = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const FVector2D Middle = (A + B) * 0.5;
			for (int32 Edge = 0; Edge < Lot.Polygon.Num(); ++Edge)
			{
				double T = 0.0;
				if (Lot.Edges[Edge].Category != EDreamCityEdgeCategory::Front || !OnSegment(Middle, Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()], T))
				{
					continue;
				}
				const double Length = FVector2D::Distance(A, B);
				OutAny += Length;
				if (Edge >= Named)
				{
					OutOther += Length;
				}
				break;
			}
		}
	}

	/**
	 * A lot's yard -- its land less its building -- cut into the pieces round the building: the building's box in the lot's
	 * frame cuts the lot in nine cells, and each cell's yard is of the place it lies round the building (DreamCityYards.h).
	 */
	void CutYard(FLotGround& Ground, const FDreamCityLot& Lot)
	{
		Ground.Frame = FLotFrame::Of(Lot);
		const FLotFrame& Frame = Ground.Frame;
		FBox2D Built(ForceInit);
		for (const FPolygon& Polygon : Ground.Building)
		{
			for (const FVector2D& Point : Polygon.GetOuter().GetVertices())
			{
				Built += Frame.Local(Point);
			}
		}
		FBox2D Whole(ForceInit);
		for (const FVector2D& Point : Lot.Polygon)
		{
			Whole += Frame.Local(Point);
		}
		const double Xs[4] = { Whole.Min.X - Margin, Built.Min.X, Built.Max.X, Whole.Max.X + Margin };
		const double Ys[4] = { Whole.Min.Y - Margin, Built.Min.Y, Built.Max.Y, Whole.Max.Y + Margin };

		// Each cell's pieces.
		struct FPiece
		{
			TArray<FVector2D> Ring;
			int32 Cell = 0;
			EDreamCityYardKind Kind = EDreamCityYardKind::Front;
			bool bDone = false;
		};
		TArray<FPiece> Pieces;
		for (int32 Cell = 0; Cell < Centre + 1; ++Cell)
		{
			const FIntPoint At = CellAt[Cell];
			const TArray<FVector2D> Box = { Frame.World(Xs[At.X], Ys[At.Y]), Frame.World(Xs[At.X + 1], Ys[At.Y]), Frame.World(Xs[At.X + 1], Ys[At.Y + 1]),
				Frame.World(Xs[At.X], Ys[At.Y + 1]) };
			if (Xs[At.X + 1] - Xs[At.X] <= OnLine || Ys[At.Y + 1] - Ys[At.Y] <= OnLine)
			{
				continue;
			}
			for (TArray<FVector2D>& Ring : Grounds(DreamCityGeometry::Intersection(Ground.Yard, { DreamCityGeometry::RingPolygon(Box) })))
			{
				FPiece& Piece = Pieces.AddDefaulted_GetRef();
				Piece.Ring = MoveTemp(Ring);
				Piece.Cell = Cell;
			}
		}

		// The middles: before the building and behind it, on a street or open ground they face it -- before it, on its own --
		// else they are behind; beside it, on another street a corner's second front, else a gap.
		const bool bNamed = Frame.Named > 0;
		for (FPiece& Piece : Pieces)
		{
			double Other = 0.0;
			double Any = 0.0;
			FrontsOf(Piece.Ring, Lot, Frame.Named, Other, Any);
			switch (Piece.Cell)
			{
			case FrontMiddle:
				Piece.Kind = (bNamed && Any >= Faces) || Other >= Faces ? EDreamCityYardKind::Front : EDreamCityYardKind::Back;
				break;
			case BackMiddle:
				Piece.Kind = Other >= Faces ? EDreamCityYardKind::Front : EDreamCityYardKind::Back;
				break;
			case LeftMiddle:
			case RightMiddle:
				Piece.Kind = Other >= Faces ? EDreamCityYardKind::Front : EDreamCityYardKind::Side;
				break;
			default:
				// A corner on its own faces a street it lies along, and is a gap where it lies along none.
				Piece.Kind = Any >= Faces ? EDreamCityYardKind::Front : EDreamCityYardKind::Side;
				break;
			}
		}

		// The corners: where both the middles beside them face streets, a corner of their own; else part of the middle beside
		// them that ranks first -- before it, behind it, beside it.
		const auto Rank = [](const EDreamCityYardKind Kind) { return Kind == EDreamCityYardKind::Front ? 3 : Kind == EDreamCityYardKind::Back ? 2 : 1; };
		const auto Beside = [](const int32 Cell, const int32 Which) { return Which == 0 ? (Cell + 7) % 8 : (Cell + 1) % 8; };
		TArray<FPart> Parts;
		TArray<int32> PartOf;
		PartOf.Init(INDEX_NONE, Pieces.Num());
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			if (Pieces[Index].Cell % 2 == 0 && Pieces[Index].Cell != Centre)
			{
				PartOf[Index] = Parts.Num();
				Parts.Add({ Pieces[Index].Ring, Pieces[Index].Kind, Pieces[Index].Cell });
			}
		}
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			FPiece& Corner = Pieces[Index];
			if (Corner.Cell % 2 == 0 || Corner.Cell == Centre)
			{
				continue;
			}
			// The piece of each middle beside it it shares the most boundary with.
			int32 Touching[2] = { INDEX_NONE, INDEX_NONE };
			double Shared[2] = { 0.0, 0.0 };
			for (int32 Which = 0; Which < 2; ++Which)
			{
				for (int32 Other = 0; Other < Pieces.Num(); ++Other)
				{
					if (Pieces[Other].Cell != Beside(Corner.Cell, Which))
					{
						continue;
					}
					const double Length = SharedLength(Corner.Ring, Pieces[Other].Ring);
					if (Length > OnLine && Length > Shared[Which])
					{
						Shared[Which] = Length;
						Touching[Which] = Other;
					}
				}
			}
			const bool bBoth = Touching[0] != INDEX_NONE && Touching[1] != INDEX_NONE;
			if (bBoth && Pieces[Touching[0]].Kind == EDreamCityYardKind::Front && Pieces[Touching[1]].Kind == EDreamCityYardKind::Front)
			{
				Parts.Add({ Corner.Ring, EDreamCityYardKind::Corner, Corner.Cell });
				continue;
			}
			int32 Into = INDEX_NONE;
			for (int32 Which = 0; Which < 2; ++Which)
			{
				const int32 Other = Touching[Which];
				if (Other != INDEX_NONE && (Into == INDEX_NONE || Rank(Pieces[Other].Kind) > Rank(Pieces[Into].Kind)
					|| (Rank(Pieces[Other].Kind) == Rank(Pieces[Into].Kind) && Shared[Which] > Shared[Which == 0 ? 1 : 0])))
				{
					Into = Other;
				}
			}
			TArray<FVector2D> Ring;
			if (Into != INDEX_NONE && Joined(Parts[PartOf[Into]].Ring, Corner.Ring, Ring))
			{
				Parts[PartOf[Into]].Ring = MoveTemp(Ring);
				continue;
			}
			Parts.Add({ Corner.Ring, Corner.Kind, Corner.Cell });
		}

		// What lies within the building's box -- the crook of an L, the land between a curved front and its chord -- is part of
		// the yard it opens onto most; what the building closes round is a court of its own.
		for (const FPiece& Pocket : Pieces)
		{
			if (Pocket.Cell != Centre)
			{
				continue;
			}
			int32 Into = INDEX_NONE;
			double Most = OnLine;
			for (int32 Part = 0; Part < Parts.Num(); ++Part)
			{
				const double Length = SharedLength(Pocket.Ring, Parts[Part].Ring);
				if (Length > Most)
				{
					Most = Length;
					Into = Part;
				}
			}
			TArray<FVector2D> Ring;
			if (Into != INDEX_NONE && Joined(Parts[Into].Ring, Pocket.Ring, Ring))
			{
				Parts[Into].Ring = MoveTemp(Ring);
				continue;
			}
			Parts.Add({ Pocket.Ring, EDreamCityYardKind::Courtyard, Centre });
		}
		Ground.Parts = MoveTemp(Parts);
	}

	/** Where along a cell's own way a piece lies: along the building's front for the cells before and behind it, along its side
	 *  for those beside it. */
	double OrderAlong(const FLotFrame& Frame, const int32 Cell, const TArray<FVector2D>& Ring)
	{
		const FVector2D Middle = Frame.Local(DreamCityGeometry::Centroid(Ring));
		return Cell == LeftMiddle || Cell == RightMiddle ? Middle.Y : Middle.X;
	}

	/** Whether a point lies in any of some rings. */
	int32 RingHolding(const FVector2D& Point, const TConstArrayView<const TArray<FVector2D>*> Rings)
	{
		for (int32 Index = 0; Index < Rings.Num(); ++Index)
		{
			if (Rings[Index] && DreamCityGeometry::PointInRing(Point, *Rings[Index]))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	bool InAny(const FVector2D& Point, const TConstArrayView<FPolygon> Polygons)
	{
		for (const FPolygon& Polygon : Polygons)
		{
			if (DreamCityGeometry::PointInPolygon(Point, Polygon))
			{
				return true;
			}
		}
		return false;
	}

	/** The ground of a block, for telling what lies across a yard's edge: its lots, by index, and the yards laid in it. */
	struct FBlockGround
	{
		TArray<int32> Lots;
		/** Every yard of the block, by index in the yards: lots' and open land's. */
		TArray<int32> Yards;
		/** The block's land no lot holds, as it was cut (FDreamCityOpenLand), for what its edges face. */
		TArray<const FDreamCityOpenLand*> Open;
	};

	/** One label of a stretch of a yard's edge. */
	struct FLabel
	{
		EDreamCityEdgeCategory Category = EDreamCityEdgeCategory::Side;
		FDreamCityId Neighbor;
		TArray<FName> Tags;
		/** It lies on its lot's line, or a block's land's edge: what a yard's outer edge is looked for along. */
		bool bLine = false;

		bool operator==(const FLabel& Other) const
		{
			return Category == Other.Category && Neighbor == Other.Neighbor && Tags == Other.Tags && bLine == Other.bLine;
		}
	};
}

namespace DreamCity::Yards
{
	FName StartOf(const EDreamCityYardKind Kind)
	{
		switch (Kind)
		{
		case EDreamCityYardKind::Front:
			return YardStarts::FrontYard;
		case EDreamCityYardKind::Side:
			return YardStarts::SideYard;
		case EDreamCityYardKind::Back:
			return YardStarts::BackYard;
		case EDreamCityYardKind::Corner:
			return YardStarts::CornerYard;
		case EDreamCityYardKind::Courtyard:
			return YardStarts::Courtyard;
		case EDreamCityYardKind::Spare:
			return YardStarts::Spare;
		case EDreamCityYardKind::Door:
			return YardStarts::Door;
		case EDreamCityYardKind::Drive:
			return YardStarts::Drive;
		case EDreamCityYardKind::Gap:
			return YardStarts::Gap;
		}
		return NAME_None;
	}

	bool HasYards(const FDreamCityLot& Lot)
	{
		using namespace DreamCity::LotValues;
		for (const FName& Name : { Reserved, Field, Wall, Gate, Tower, Claimed, Through, Over })
		{
			const double* Value = Lot.Values.Find(Name);
			if (Value && *Value != 0.0)
			{
				return false;
			}
		}
		return Lot.Polygon.Num() >= 3 && Lot.Edges.Num() == Lot.Polygon.Num();
	}

	TArray<FDreamCityYard> Lay(const FDreamCityLayout& Layout, const TConstArrayView<FDreamCityYardLot> Lots, const TMap<FDreamCityId, FName>& Blocks,
		TArray<FDreamCityIdentityRecord>* OutIdentities)
	{
		using namespace DreamCityYardsPrivate;
		TArray<FDreamCityYard> Yards;
		const int32 LotCount = FMath::Min(Lots.Num(), Layout.Lots.Num());

		// Which lots are laid, and which lots and blocks are looked at: those and the lots beside them.
		TArray<FLotGround> LotGrounds;
		LotGrounds.SetNum(LotCount);
		TMap<FDreamCityId, FBlockGround> ByBlock;
		bool bAny = false;
		for (int32 Index = 0; Index < LotCount; ++Index)
		{
			LotGrounds[Index].Lot = Index;
			LotGrounds[Index].bLaid = !Lots[Index].Yard.IsNone() && HasYards(Layout.Lots[Index]);
			bAny |= LotGrounds[Index].bLaid;
		}
		for (const TPair<FDreamCityId, FName>& Block : Blocks)
		{
			bAny |= Layout.OpenLand.ContainsByPredicate([&Block](const FDreamCityOpenLand& Land) { return Land.Block == Block.Key; });
		}
		if (!bAny)
		{
			return Yards;
		}
		for (int32 Index = 0; Index < LotCount; ++Index)
		{
			ByBlock.FindOrAdd(Layout.Lots[Index].Face).Lots.Add(Index);
		}
		for (const FDreamCityOpenLand& Land : Layout.OpenLand)
		{
			ByBlock.FindOrAdd(Land.Block).Open.Add(&Land);
		}
		TSet<FDreamCityId> Looked;
		for (const TPair<FDreamCityId, FBlockGround>& Block : ByBlock)
		{
			const bool bLooked = Blocks.Contains(Block.Key) || Block.Value.Lots.ContainsByPredicate([&LotGrounds](const int32 Lot) { return LotGrounds[Lot].bLaid; });
			if (bLooked)
			{
				Looked.Add(Block.Key);
			}
		}

		// Each lot looked at: its building's ground; and of each lot laid its yard, cut round the building.
		TArray<int32> LotsLooked;
		for (int32 Index = 0; Index < LotCount; ++Index)
		{
			if (Looked.Contains(Layout.Lots[Index].Face))
			{
				LotsLooked.Add(Index);
			}
		}
		TMultiMap<FDreamCityId, int32> WaysOf;
		for (int32 Way = 0; Way < Layout.Connections.Num(); ++Way)
		{
			WaysOf.Add(Layout.Connections[Way].Lot, Way);
		}
		ParallelFor(LotsLooked.Num(), [&](const int32 At)
		{
			const int32 Index = LotsLooked[At];
			FLotGround& Ground = LotGrounds[Index];
			const FDreamCityLot& Lot = Layout.Lots[Index];
			const FPolygon Land = DreamCityGeometry::RingPolygon(Lot.Polygon);
			TArray<FPolygon> Footprints;
			for (const TArray<FVector2D>& Ring : Lots[Index].Footprints)
			{
				if (Ring.Num() >= 3)
				{
					Footprints.Add(DreamCityGeometry::RingPolygon(Ring));
				}
			}
			if (!Footprints.IsEmpty())
			{
				Ground.Building = DreamCityGeometry::Intersection(DreamCityGeometry::Union(Footprints), { Land });
			}
			if (!Ground.bLaid)
			{
				return;
			}
			const bool bBuilt = DreamCityGeometry::PolygonsArea(Ground.Building) >= Hair;
			if (!bBuilt && !Lots[Index].bEmpty)
			{
				// Built on without a mass on its ground: it is its grammar's, all of it.
				Ground.bLaid = false;
				return;
			}
			Ground.Yard = bBuilt ? DreamCityGeometry::Difference({ Land }, Ground.Building) : TArray<FPolygon>{ Land };
			if (!bBuilt)
			{
				Ground.Frame = FLotFrame::Of(Lot);
				for (TArray<FVector2D>& Ring : DreamCityYardsPrivate::Grounds(Ground.Yard))
				{
					Ground.Parts.Add({ MoveTemp(Ring), EDreamCityYardKind::Spare, Whole });
				}
			}
			else
			{
				CutYard(Ground, Lot);
			}
			// The strips its ways out take: to the street line each meets, or a landing before a door that meets none.
			TArray<int32> Ways;
			WaysOf.MultiFind(Lot.Id, Ways, /*bMaintainOrder=*/true);
			for (const int32 Way : Ways)
			{
				const FDreamCityConnection& Connection = Layout.Connections[Way];
				const bool bDrive = Connection.Kind == EDreamCityConnectionKind::Vehicle;
				FVector To = Connection.StreetLine;
				if (!Connection.bConnected)
				{
					const FVector2D Facing = FVector2D(Connection.Facing).GetSafeNormal();
					if (Facing.IsNearlyZero())
					{
						continue;
					}
					To = Connection.From + FVector(Facing, 0.0) * (bDrive ? DriveLanding : DoorLanding);
				}
				if (FVector2D::Distance(FVector2D(Connection.From), FVector2D(To)) < DreamCity::Connections::LeastLength)
				{
					continue;
				}
				// On past the building's wall and past the street line, so that the yard it crosses is parted across it, not
				// left joined by a hair where the strip's end and the yard's edge are a rounding apart; the building and the lot's
				// line take back what reaches past them.
				const FVector Way3 = To - Connection.From;
				const FVector Out = FVector(FVector2D(Way3).GetSafeNormal(), 0.0) * WayPast;
				Ground.Ways.Add(Way);
				Ground.Strips.Add(DreamCity::Connections::Strip(Connection.From - Out, Connection.bConnected ? To + Out : To, Connection.Width));
			}
		});

		// The land of each block laid no lot holds, less any lot -- one reshaped by hand may reach into it; each piece a gap where
		// most of it lies on a gap between lots.
		struct FOpen
		{
			FDreamCityId Block;
			TArray<FVector2D> Ring;
			bool bGap = false;
		};
		TArray<FDreamCityId> OpenBlocks;
		Blocks.GetKeys(OpenBlocks);
		OpenBlocks.Sort();
		TArray<TArray<FOpen>> OpenOf;
		OpenOf.SetNum(OpenBlocks.Num());
		ParallelFor(OpenBlocks.Num(), [&](const int32 At)
		{
			const FBlockGround* Block = ByBlock.Find(OpenBlocks[At]);
			if (!Block || Block->Open.IsEmpty())
			{
				return;
			}
			TArray<FPolygon> Land;
			TArray<FPolygon> Gaps;
			for (const FDreamCityOpenLand* Open : Block->Open)
			{
				Land.Add(DreamCityGeometry::RingPolygon(Open->Ring));
				if (Open->Why == EDreamCityOpenLandWhy::Gap)
				{
					Gaps.Add(Land.Last());
				}
			}
			TArray<FPolygon> Taken;
			for (const int32 Lot : Block->Lots)
			{
				Taken.Add(DreamCityGeometry::RingPolygon(Layout.Lots[Lot].Polygon));
			}
			for (TArray<FVector2D>& Ring : DreamCityYardsPrivate::Grounds(Taken.IsEmpty() ? Land : DreamCityGeometry::Difference(Land, Taken)))
			{
				bool bGap = false;
				if (!Gaps.IsEmpty())
				{
					const TArray<FPolygon> Piece = { DreamCityGeometry::RingPolygon(Ring) };
					bGap = DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection(Piece, Gaps)) * 2.0 >= DreamCityGeometry::PolygonsArea(Piece);
				}
				OpenOf[At].Add({ OpenBlocks[At], MoveTemp(Ring), bGap });
			}
		});

		// The ground each way out takes: its strip on its lot's yard, and, for a landing, on its block's open land.
		TMap<FDreamCityId, TArray<FPolygon>> OpenLandOf;
		for (int32 At = 0; At < OpenBlocks.Num(); ++At)
		{
			TArray<FPolygon>& Land = OpenLandOf.FindOrAdd(OpenBlocks[At]);
			for (const FOpen& Open : OpenOf[At])
			{
				Land.Add(DreamCityGeometry::RingPolygon(Open.Ring));
			}
		}
		struct FWayGround
		{
			int32 Lot = INDEX_NONE;
			int32 Way = INDEX_NONE;
			TArray<TArray<FVector2D>> Rings;
			/** The strip it takes, reaching on past its ends: what the yards are cut round, so that they part cleanly across it. */
			TArray<FVector2D> Strip;
		};
		TArray<TArray<FWayGround>> WayGrounds;
		WayGrounds.SetNum(LotCount);
		ParallelFor(LotCount, [&](const int32 Index)
		{
			FLotGround& Ground = LotGrounds[Index];
			if (!Ground.bLaid)
			{
				return;
			}
			const TArray<FPolygon>* Open = OpenLandOf.Find(Layout.Lots[Index].Face);
			for (int32 Each = 0; Each < Ground.Ways.Num(); ++Each)
			{
				const FDreamCityConnection& Connection = Layout.Connections[Ground.Ways[Each]];
				TArray<FPolygon> On = Ground.Yard;
				if (!Connection.bConnected && Open)
				{
					On.Append(*Open);
				}
				FWayGround& Way = WayGrounds[Index].AddDefaulted_GetRef();
				Way.Lot = Index;
				Way.Way = Ground.Ways[Each];
				Way.Strip = Ground.Strips[Each];
				Way.Rings = DreamCityYardsPrivate::Grounds(DreamCityGeometry::Intersection({ DreamCityGeometry::RingPolygon(Ground.Strips[Each]) }, DreamCityGeometry::Union(On)));
			}
			// Earlier ways first: a later one takes what an earlier left.
			for (int32 Each = 1; Each < WayGrounds[Index].Num(); ++Each)
			{
				TArray<FPolygon> Earlier;
				for (int32 Before = 0; Before < Each; ++Before)
				{
					Earlier.Append(PolygonsOf(WayGrounds[Index][Before].Rings));
				}
				FWayGround& Way = WayGrounds[Index][Each];
				if (!Way.Rings.IsEmpty() && !Earlier.IsEmpty())
				{
					Way.Rings = DreamCityYardsPrivate::Grounds(DreamCityGeometry::Difference(PolygonsOf(Way.Rings), Earlier));
				}
			}
		});
		// Landings of lots side by side may meet on the land between them: the lot first in the layout's order keeps what both
		// would take.
		ParallelFor(OpenBlocks.Num(), [&](const int32 At)
		{
			const FBlockGround* Block = ByBlock.Find(OpenBlocks[At]);
			if (!Block)
			{
				return;
			}
			TArray<FPolygon> Earlier;
			for (const int32 Lot : Block->Lots)
			{
				for (FWayGround& Way : WayGrounds[Lot])
				{
					if (Layout.Connections[Way.Way].bConnected)
					{
						continue;
					}
					if (!Earlier.IsEmpty() && !Way.Rings.IsEmpty())
					{
						Way.Rings = DreamCityYardsPrivate::Grounds(DreamCityGeometry::Difference(PolygonsOf(Way.Rings), Earlier));
					}
					Earlier.Append(PolygonsOf(Way.Rings));
				}
			}
		});

		// The yards: each lot's parts less its ways, each a yard of its own for each piece; its ways; and the block's open land
		// less the landings on it.
		const bool bRecord = OutIdentities != nullptr;
		TArray<TArray<FDreamCityYard>> LotYards;
		TArray<TArray<FString>> LotRecipes;
		LotYards.SetNum(LotCount);
		LotRecipes.SetNum(LotCount);
		ParallelFor(LotCount, [&](const int32 Index)
		{
			const FLotGround& Ground = LotGrounds[Index];
			if (!Ground.bLaid)
			{
				return;
			}
			const FDreamCityLot& Lot = Layout.Lots[Index];
			TArray<FPolygon> Taken;
			for (const FWayGround& Way : WayGrounds[Index])
			{
				if (!Way.Rings.IsEmpty())
				{
					Taken.Add(DreamCityGeometry::RingPolygon(Way.Strip));
				}
			}
			struct FCut
			{
				TArray<FVector2D> Ring;
				EDreamCityYardKind Kind;
				int32 Cell;
				double Along;
			};
			TArray<FCut> Cuts;
			for (const FPart& Part : Ground.Parts)
			{
				const TArray<TArray<FVector2D>> Rings = Taken.IsEmpty() ? TArray<TArray<FVector2D>>{ Part.Ring }
					: DreamCityYardsPrivate::Grounds(DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Part.Ring) }, Taken));
				for (const TArray<FVector2D>& Ring : Rings)
				{
					Cuts.Add({ Ring, Part.Kind, Part.Cell, OrderAlong(Ground.Frame, Part.Cell, Ring) });
				}
			}
			Cuts.Sort([](const FCut& A, const FCut& B) { return A.Cell != B.Cell ? A.Cell < B.Cell : A.Along < B.Along; });
			int32 Ordinal = 0;
			for (int32 At = 0; At < Cuts.Num(); ++At)
			{
				Ordinal = At > 0 && Cuts[At - 1].Cell == Cuts[At].Cell ? Ordinal + 1 : 0;
				const DreamCityIds::FMade Made = Cuts[At].Cell == Whole ? DreamCityIds::WholeYard(Lot.Id, bRecord) : DreamCityIds::Yard(Lot.Id, Cuts[At].Cell, Ordinal, bRecord);
				FDreamCityYard& Yard = LotYards[Index].AddDefaulted_GetRef();
				LotRecipes[Index].Add(Made.Recipe);
				Yard.Id = Made.Id;
				Yard.Lot = Lot.Id;
				Yard.Block = Lot.Face;
				Yard.Grammar = Lots[Index].Yard;
				Yard.Kind = Cuts[At].Kind;
				Yard.Polygon = Cuts[At].Ring;
				Yard.BaseZ = Lot.BaseZ;
			}
			for (const FWayGround& Way : WayGrounds[Index])
			{
				const FDreamCityConnection& Connection = Layout.Connections[Way.Way];
				TArray<TArray<FVector2D>> Rings = Way.Rings;
				const FVector2D Out = FVector2D(Connection.Facing).GetSafeNormal();
				Rings.Sort([&Connection, &Out](const TArray<FVector2D>& A, const TArray<FVector2D>& B)
				{
					return FVector2D::DotProduct(DreamCityGeometry::Centroid(A) - FVector2D(Connection.From), Out) < FVector2D::DotProduct(DreamCityGeometry::Centroid(B) - FVector2D(Connection.From), Out);
				});
				for (int32 Piece = 0; Piece < Rings.Num(); ++Piece)
				{
					const DreamCityIds::FMade Made = DreamCityIds::Way(Connection.Source, Piece, bRecord);
					FDreamCityYard& Yard = LotYards[Index].AddDefaulted_GetRef();
					LotRecipes[Index].Add(Made.Recipe);
					Yard.Id = Made.Id;
					Yard.Lot = Lot.Id;
					Yard.Block = Lot.Face;
					Yard.Grammar = Lots[Index].Yard;
					Yard.Kind = Connection.Kind == EDreamCityConnectionKind::Vehicle ? EDreamCityYardKind::Drive : EDreamCityYardKind::Door;
					Yard.Polygon = Rings[Piece];
					Yard.BaseZ = Lot.BaseZ;
					Yard.Way = Connection.Source;
					Yard.bConnected = Connection.bConnected;
				}
			}
		});

		// Open land less the landings on it, each piece of a block ordered by its centroid to the metre: position-anchored, as an
		// inner lot is.
		TArray<TArray<FDreamCityYard>> OpenYards;
		TArray<TArray<FString>> OpenRecipes;
		OpenYards.SetNum(OpenBlocks.Num());
		OpenRecipes.SetNum(OpenBlocks.Num());
		ParallelFor(OpenBlocks.Num(), [&](const int32 At)
		{
			if (OpenOf[At].IsEmpty())
			{
				return;
			}
			const FBlockGround& Block = ByBlock[OpenBlocks[At]];
			TArray<FPolygon> Taken;
			for (const int32 Lot : Block.Lots)
			{
				for (const FWayGround& Way : WayGrounds[Lot])
				{
					if (!Way.Rings.IsEmpty() && !Layout.Connections[Way.Way].bConnected)
					{
						Taken.Add(DreamCityGeometry::RingPolygon(Way.Strip));
					}
				}
			}
			// Each piece, and whether it is a gap's.
			TArray<TPair<TArray<FVector2D>, bool>> Rings;
			for (const FOpen& Open : OpenOf[At])
			{
				for (TArray<FVector2D>& Ring : Taken.IsEmpty() ? TArray<TArray<FVector2D>>{ Open.Ring } : DreamCityYardsPrivate::Grounds(DreamCityGeometry::Difference({ DreamCityGeometry::RingPolygon(Open.Ring) }, Taken)))
				{
					Rings.Add({ MoveTemp(Ring), Open.bGap });
				}
			}
			constexpr double Quantum = 100.0;
			Rings.Sort([](const TPair<TArray<FVector2D>, bool>& PA, const TPair<TArray<FVector2D>, bool>& PB)
			{
				const TArray<FVector2D>& A = PA.Key;
				const TArray<FVector2D>& B = PB.Key;
				const FVector2D CA = DreamCityGeometry::Centroid(A);
				const FVector2D CB = DreamCityGeometry::Centroid(B);
				const int64 AX = FMath::RoundToInt64(CA.X / Quantum);
				const int64 BX = FMath::RoundToInt64(CB.X / Quantum);
				if (AX != BX)
				{
					return AX < BX;
				}
				const int64 AY = FMath::RoundToInt64(CA.Y / Quantum);
				const int64 BY = FMath::RoundToInt64(CB.Y / Quantum);
				return AY != BY ? AY < BY : (CA.X != CB.X ? CA.X < CB.X : CA.Y < CB.Y);
			});
			// The ground of a block, as an inner lot's: its streets' height where they run round it, and its kerb.
			const int32 BlockIndex = Layout.FindBlock(OpenBlocks[At]);
			double Sum = 0.0;
			int32 Samples = 0;
			if (Layout.Blocks.IsValidIndex(BlockIndex))
			{
				for (const FDreamCityBlockSide& Side : Layout.Blocks[BlockIndex].Sides)
				{
					for (const FVector& Point : Layout.Network.SubEdges.IsValidIndex(Side.SubEdge) ? Layout.Network.SubEdges[Side.SubEdge].Points : TArray<FVector>())
					{
						Sum += Point.Z;
						++Samples;
					}
				}
			}
			const double BaseZ = (Samples > 0 ? Sum / Samples : 0.0) + (Layout.Blocks.IsValidIndex(BlockIndex) ? Layout.Streets.BlockKerb(Layout.Blocks[BlockIndex]) : 0.0);
			for (int32 Piece = 0; Piece < Rings.Num(); ++Piece)
			{
				const DreamCityIds::FMade Made = DreamCityIds::OpenLand(OpenBlocks[At], Piece, bRecord);
				FDreamCityYard& Yard = OpenYards[At].AddDefaulted_GetRef();
				OpenRecipes[At].Add(Made.Recipe);
				Yard.Id = Made.Id;
				Yard.Block = OpenBlocks[At];
				Yard.Grammar = Blocks.FindRef(OpenBlocks[At]);
				// A gap's piece is one; the rest are courtyards or spare land once it is known whether they face a street.
				Yard.Kind = Rings[Piece].Value ? EDreamCityYardKind::Gap : EDreamCityYardKind::Courtyard;
				Yard.Polygon = MoveTemp(Rings[Piece].Key);
				Yard.BaseZ = BaseZ;
			}
		});

		TArray<FString> Recipes;
		for (int32 Index = 0; Index < LotCount; ++Index)
		{
			Yards.Append(MoveTemp(LotYards[Index]));
			Recipes.Append(MoveTemp(LotRecipes[Index]));
		}
		for (int32 At = 0; At < OpenYards.Num(); ++At)
		{
			Yards.Append(MoveTemp(OpenYards[At]));
			Recipes.Append(MoveTemp(OpenRecipes[At]));
		}
		TSet<FDreamCityId> WayIds;
		for (FDreamCityYard& Yard : Yards)
		{
			Yard.Seed = DreamCity::SeedFor(Layout.SeedRoot, Yard.Id);
			if (Yard.Kind == EDreamCityYardKind::Door || Yard.Kind == EDreamCityYardKind::Drive)
			{
				WayIds.Add(Yard.Id);
			}
		}

		// What lies across each edge of every yard, the edge parted wherever that changes.
		TMap<FDreamCityId, int32> LotIndex;
		for (int32 Index = 0; Index < LotCount; ++Index)
		{
			LotIndex.Add(Layout.Lots[Index].Id, Index);
		}
		TArray<TArray<int32>> YardsOfLot;
		YardsOfLot.SetNum(LotCount);
		for (int32 Index = 0; Index < Yards.Num(); ++Index)
		{
			if (const int32* Lot = Yards[Index].Lot.IsValid() ? LotIndex.Find(Yards[Index].Lot) : nullptr)
			{
				YardsOfLot[*Lot].Add(Index);
			}
			ByBlock.FindOrAdd(Yards[Index].Block).Yards.Add(Index);
		}
		const auto IsWay = [](const FDreamCityYard& Yard) { return Yard.Kind == EDreamCityYardKind::Door || Yard.Kind == EDreamCityYardKind::Drive; };
		const auto WayTag = [](const FDreamCityYard& Yard) { return Yard.Kind == EDreamCityYardKind::Drive ? Tags::Drive : Tags::Path; };
		const auto OpenTag = [](const FDreamCityYard& Yard)
		{
			return Yard.Kind == EDreamCityYardKind::Spare ? Tags::Spare : Yard.Kind == EDreamCityYardKind::Gap ? Tags::Gap : Tags::Courtyard;
		};

		// Open land's kind waits on its edges: whether any faces a street. So it is labelled first, then the rest, which read it.
		// Each is labelled against the others as they were cut, its parted ring kept apart until every one is labelled.
		TArray<TArray<FLabel>> Labels;
		TArray<TArray<FVector2D>> Parted;
		Labels.SetNum(Yards.Num());
		Parted.SetNum(Yards.Num());
		const auto Label = [&](const int32 Self)
		{
			const FDreamCityYard& Yard = Yards[Self];
			const FBlockGround& Block = ByBlock[Yard.Block];
			const int32 Own = Yard.Lot.IsValid() ? LotIndex.FindRef(Yard.Lot, INDEX_NONE) : INDEX_NONE;
			const FDreamCityLot* OwnLot = Own != INDEX_NONE ? &Layout.Lots[Own] : nullptr;

			// What lies at a point just across an edge whose middle is Middle.
			const auto Across = [&](const FVector2D& Middle, const FVector2D& At) -> FLabel
			{
				FLabel Out;
				// Within a lot of the block.
				for (const int32 Lot : Block.Lots)
				{
					const FDreamCityLot& Other = Layout.Lots[Lot];
					if (!DreamCityGeometry::PointInRing(At, Other.Polygon))
					{
						continue;
					}
					const FLotGround& Ground = LotGrounds[Lot];
					int32 Found = INDEX_NONE;
					for (const int32 Each : YardsOfLot[Lot])
					{
						if (Each != Self && DreamCityGeometry::PointInRing(At, Yards[Each].Polygon))
						{
							Found = Each;
							break;
						}
					}
					if (Lot == Own)
					{
						if (InAny(At, Ground.Building))
						{
							Out.Category = EDreamCityEdgeCategory::Back;
							Out.Neighbor = Other.Id;
							Out.Tags.Add(Tags::Building);
						}
						else if (Found != INDEX_NONE)
						{
							Out.Neighbor = Yards[Found].Id;
							Out.Tags.Add(IsWay(Yards[Found]) ? WayTag(Yards[Found]) : IsWay(Yard) ? Tags::Yard : Tags::Seam);
						}
						return Out;
					}
					// Another lot: across its line, its building, a yard or a way of it, or only the lot.
					Out.Neighbor = Other.Id;
					Out.Tags.Add(Tags::Lot);
					if (!Yard.Lot.IsValid())
					{
						// Open land faces the buildings round it as a yard faces its own.
						if (InAny(At, Ground.Building))
						{
							Out.Category = EDreamCityEdgeCategory::Back;
							Out.Tags.Add(Tags::Building);
						}
						else if (Found != INDEX_NONE)
						{
							Out.Tags.Add(IsWay(Yards[Found]) ? WayTag(Yards[Found]) : Tags::Yard);
						}
						Out.bLine = true;
						return Out;
					}
					bool bOwn = true;
					if (InAny(At, Ground.Building))
					{
						Out.Tags.Add(Tags::Building);
					}
					else if (Found != INDEX_NONE)
					{
						Out.Tags.Add(IsWay(Yards[Found]) ? WayTag(Yards[Found]) : Tags::Yard);
						bOwn = OwnLot->Id < Other.Id;
					}
					if (bOwn && !IsWay(Yard))
					{
						Out.Tags.Add(Tags::Own);
					}
					Out.bLine = true;
					return Out;
				}
				// On the block's land no lot holds: a landing on it, or the land itself.
				for (const int32 Each : Block.Yards)
				{
					if (Each == Self || (Yards[Each].Lot.IsValid() && !IsWay(Yards[Each])))
					{
						continue;
					}
					if (!DreamCityGeometry::PointInRing(At, Yards[Each].Polygon))
					{
						continue;
					}
					Out.Neighbor = Yards[Each].Id;
					if (IsWay(Yards[Each]))
					{
						Out.Tags.Add(WayTag(Yards[Each]));
					}
					else
					{
						Out.Tags.Add(OpenTag(Yards[Each]));
						if (Yard.Lot.IsValid() && !IsWay(Yard))
						{
							Out.Tags.Add(Tags::Own);
						}
					}
					Out.bLine = true;
					return Out;
				}
				// Off the block's ground: what the lot's edge there faces, or the land's.
				if (OwnLot)
				{
					for (int32 Edge = 0; Edge < OwnLot->Polygon.Num(); ++Edge)
					{
						double T = 0.0;
						if (OnSegment(Middle, OwnLot->Polygon[Edge], OwnLot->Polygon[(Edge + 1) % OwnLot->Polygon.Num()], T))
						{
							const FDreamCityLotEdge& Line = OwnLot->Edges[Edge];
							Out.Category = Line.Category == EDreamCityEdgeCategory::Front ? EDreamCityEdgeCategory::Front : EDreamCityEdgeCategory::Side;
							Out.Neighbor = Line.Category == EDreamCityEdgeCategory::Front ? Line.Neighbor : FDreamCityId();
							Out.Tags = Line.Tags;
							Out.bLine = true;
							return Out;
						}
					}
					return Out;
				}
				for (const FDreamCityOpenLand* Land : Block.Open)
				{
					for (int32 Edge = 0; Edge < Land->Ring.Num(); ++Edge)
					{
						double T = 0.0;
						if (OnSegment(Middle, Land->Ring[Edge], Land->Ring[(Edge + 1) % Land->Ring.Num()], T))
						{
							const FDreamCityLotEdge& Line = Land->Edges[Edge];
							Out.Category = Line.Category;
							Out.Neighbor = Line.Category == EDreamCityEdgeCategory::Front ? Line.Neighbor : FDreamCityId();
							Out.Tags = Line.Tags;
							Out.bLine = true;
							return Out;
						}
					}
				}
				return Out;
			};

			// Every corner of the block's ground that lies on an edge: where what is across may change.
			TArray<const TArray<FVector2D>*> Around;
			for (const int32 Lot : Block.Lots)
			{
				Around.Add(&Layout.Lots[Lot].Polygon);
			}
			for (const int32 Each : Block.Yards)
			{
				if (Each != Self)
				{
					Around.Add(&Yards[Each].Polygon);
				}
			}
			TArray<TArray<FVector2D>> Buildings;
			for (const int32 Lot : Block.Lots)
			{
				for (const FPolygon& Polygon : LotGrounds[Lot].Building)
				{
					Buildings.Add(Polygon.GetOuter().GetVertices());
					for (const auto& Hole : Polygon.GetHoles())
					{
						Buildings.Add(Hole.GetVertices());
					}
				}
			}
			for (const TArray<FVector2D>& Ring : Buildings)
			{
				Around.Add(&Ring);
			}

			TArray<FVector2D> Ring;
			TArray<FLabel> Out;
			const int32 Count = Yard.Polygon.Num();
			for (int32 Edge = 0; Edge < Count; ++Edge)
			{
				const FVector2D A = Yard.Polygon[Edge];
				const FVector2D B = Yard.Polygon[(Edge + 1) % Count];
				const double Length = FVector2D::Distance(A, B);
				FBox2D Box(ForceInit);
				Box += A;
				Box += B;
				Box = Box.ExpandBy(OnLine);
				TArray<double> Cuts = { 0.0, 1.0 };
				for (const TArray<FVector2D>* Other : Around)
				{
					if (!Box.Intersect(BoundsOf(*Other)))
					{
						continue;
					}
					for (const FVector2D& Point : *Other)
					{
						double T = 0.0;
						if (OnSegment(Point, A, B, T) && T * Length > OnLine && (1.0 - T) * Length > OnLine)
						{
							Cuts.Add(T);
						}
					}
				}
				Cuts.Sort();
				const FVector2D Along = Length > 0.0 ? (B - A) / Length : FVector2D(1.0, 0.0);
				const FVector2D Outward(Along.Y, -Along.X);
				bool bStarted = false;
				for (int32 Piece = 0; Piece + 1 < Cuts.Num(); ++Piece)
				{
					if ((Cuts[Piece + 1] - Cuts[Piece]) * Length <= OnLine)
					{
						continue;
					}
					// The edge's own corner starts it, whatever the stretch is.
					const FVector2D From = bStarted ? FMath::Lerp(A, B, Cuts[Piece]) : A;
					const FVector2D Middle = FMath::Lerp(A, B, (Cuts[Piece] + Cuts[Piece + 1]) * 0.5);
					FLabel Got = Across(Middle, Middle + Outward * Probe);
					// A stretch labelled as the one before it on the same edge is the same stretch.
					if (bStarted && Out.Last() == Got)
					{
						continue;
					}
					bStarted = true;
					Ring.Add(From);
					Out.Add(MoveTemp(Got));
				}
			}
			Labels[Self] = MoveTemp(Out);
			Parted[Self] = MoveTemp(Ring);
		};
		TArray<int32> OpenFirst;
		TArray<int32> Others;
		for (int32 Index = 0; Index < Yards.Num(); ++Index)
		{
			(Yards[Index].Lot.IsValid() ? Others : OpenFirst).Add(Index);
		}
		ParallelFor(OpenFirst.Num(), [&](const int32 At) { Label(OpenFirst[At]); });
		for (const int32 Index : OpenFirst)
		{
			if (Yards[Index].Kind == EDreamCityYardKind::Gap)
			{
				continue;
			}
			const bool bStreet = Labels[Index].ContainsByPredicate([](const FLabel& Each) { return Each.Category == EDreamCityEdgeCategory::Front; });
			Yards[Index].Kind = bStreet ? EDreamCityYardKind::Spare : EDreamCityYardKind::Courtyard;
		}
		ParallelFor(Others.Num(), [&](const int32 At) { Label(Others[At]); });
		for (int32 Index = 0; Index < Yards.Num(); ++Index)
		{
			Yards[Index].Polygon = MoveTemp(Parted[Index]);
		}

		// Each yard from its outer edge, measured from it, and how many ways open onto it.
		ParallelFor(Yards.Num(), [&](const int32 Index)
		{
			FDreamCityYard& Yard = Yards[Index];
			TArray<FLabel>& Edges = Labels[Index];
			const int32 Count = Yard.Polygon.Num();
			if (Count < 3 || Edges.Num() != Count)
			{
				return;
			}
			const auto LongestRun = [&](TFunctionRef<bool(const FLabel&)> In) -> int32
			{
				int32 Best = INDEX_NONE;
				double BestLength = 0.0;
				const bool bAll = Edges.ContainsByPredicate([&In](const FLabel& Each) { return !In(Each); }) == false;
				for (int32 Edge = 0; Edge < Count; ++Edge)
				{
					if (!In(Edges[Edge]) || (!bAll && In(Edges[(Edge + Count - 1) % Count])))
					{
						continue;
					}
					double Length = 0.0;
					for (int32 Step = 0; Step < Count && In(Edges[(Edge + Step) % Count]); ++Step)
					{
						Length += FVector2D::Distance(Yard.Polygon[(Edge + Step) % Count], Yard.Polygon[(Edge + Step + 1) % Count]);
						if (bAll)
						{
							break;
						}
					}
					if (Length > BestLength + OnLine)
					{
						BestLength = Length;
						Best = Edge;
					}
				}
				return Best;
			};
			int32 Start = INDEX_NONE;
			if (IsWay(Yard))
			{
				Start = LongestRun([](const FLabel& Each) { return Each.Category == EDreamCityEdgeCategory::Back; });
			}
			else if (Yard.Kind != EDreamCityYardKind::Courtyard && Yard.Kind != EDreamCityYardKind::Gap)
			{
				Start = LongestRun([](const FLabel& Each) { return Each.Category == EDreamCityEdgeCategory::Front; });
				if (Start == INDEX_NONE)
				{
					Start = LongestRun([](const FLabel& Each) { return Each.bLine && Each.Category == EDreamCityEdgeCategory::Side; });
				}
			}
			if (Start == INDEX_NONE)
			{
				Start = LongestRun([](const FLabel&) { return true; });
			}
			Start = FMath::Max(Start, 0);
			TArray<FVector2D> Ring;
			Yard.Edges.Reset();
			TSet<FDreamCityId> Ways;
			for (int32 Step = 0; Step < Count; ++Step)
			{
				const int32 Edge = (Start + Step) % Count;
				Ring.Add(Yard.Polygon[Edge]);
				FDreamCityLotEdge& Out = Yard.Edges.AddDefaulted_GetRef();
				Out.Category = Edges[Edge].Category;
				Out.Neighbor = Edges[Edge].Neighbor;
				Out.Tags = Edges[Edge].Tags;
				if (WayIds.Contains(Out.Neighbor))
				{
					Ways.Add(Out.Neighbor);
				}
			}
			Yard.Polygon = MoveTemp(Ring);
			Yard.Doors = IsWay(Yard) ? 0 : Ways.Num();
			Yard.Area = DreamCityGeometry::SignedArea(Yard.Polygon);
			FVector2D X = Yard.Polygon[1] - Yard.Polygon[0];
			if (!X.Normalize())
			{
				X = FVector2D(1.0, 0.0);
			}
			const FVector2D Y(-X.Y, X.X);
			FBox2D Extent(ForceInit);
			for (const FVector2D& Point : Yard.Polygon)
			{
				Extent += FVector2D(FVector2D::DotProduct(Point - Yard.Polygon[0], X), FVector2D::DotProduct(Point - Yard.Polygon[0], Y));
			}
			Yard.Length = Extent.GetSize().X;
			Yard.Depth = Extent.GetSize().Y;
		});

		if (OutIdentities)
		{
			for (int32 Index = 0; Index < Yards.Num(); ++Index)
			{
				const FDreamCityYard& Yard = Yards[Index];
				OutIdentities->Add(DreamCityIds::Record({ Yard.Id, Recipes.IsValidIndex(Index) ? Recipes[Index] : FString() }, Yard.Lot.IsValid() ? Yard.Lot : Yard.Block,
					/*bPositionAnchored=*/!Yard.Lot.IsValid()));
			}
		}
		Yards.Sort([](const FDreamCityYard& A, const FDreamCityYard& B) { return A.Id < B.Id; });
		return Yards;
	}

	TMap<FName, double> ValuesOf(const FDreamCityYard& Yard)
	{
		using namespace DreamCity::YardValues;
		const bool bStreet = Yard.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; });
		return {
			{ Area, Yard.Area },
			{ Depth, Yard.Depth },
			{ Length, Yard.Length },
			{ YardValues::Doors, static_cast<double>(Yard.Doors) },
			{ Street, bStreet ? 1.0 : 0.0 },
			{ Connected, Yard.bConnected ? 1.0 : 0.0 },
		};
	}

	TArray<FDreamCityDressedStreet> Dress(const FDreamCityLayout& Layout, const TFunctionRef<const FDreamCityGrammarIR*(FName Grammar)> GrammarOf,
		const TFunctionRef<const FDreamCityKit*(const FString& Kit)> KitOf, const FDreamCityExpandOptions& Options)
	{
		using namespace DreamCityYardsPrivate;
		static const FDreamCityKit NoKit;
		TArray<FDreamCityDressedStreet> Out;
		if (Layout.Yards.IsEmpty())
		{
			return Out;
		}
		// What each yard is dressed with, asked on this thread: the callbacks are the caller's.
		struct FJob
		{
			int32 Yard = INDEX_NONE;
			const FDreamCityGrammarIR* Grammar = nullptr;
			const FDreamCityKit* Kit = nullptr;
			FName Name;
		};
		TArray<FJob> Jobs;
		for (int32 Index = 0; Index < Layout.Yards.Num(); ++Index)
		{
			const FDreamCityYard& Yard = Layout.Yards[Index];
			const FName Name = Yard.Grammar;
			const FDreamCityGrammarIR* Grammar = Name.IsNone() ? nullptr : GrammarOf(Name);
			if (!Grammar || !Grammar->bYard || Grammar->FindSymbol(StartOf(Yard.Kind)) == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityKit* Kit = KitOf(Grammar->Kit);
			Jobs.Add({ Index, Grammar, Kit ? Kit : &NoKit, Name });
		}
		// The ground a lot's yards may be dressed on: its yards, not its ways.
		TMap<FDreamCityId, FDreamCityDressingGround> GroundOf;
		for (const FDreamCityYard& Yard : Layout.Yards)
		{
			if (Yard.Lot.IsValid() && Yard.Kind != EDreamCityYardKind::Door && Yard.Kind != EDreamCityYardKind::Drive)
			{
				GroundOf.FindOrAdd(Yard.Lot).Rings.Add(Yard.Polygon);
			}
		}
		const FDreamCityFittedGround Fitted(Layout);
		TArray<FDreamCityDressedStreet> Dressed;
		Dressed.SetNum(Jobs.Num());
		ParallelFor(Jobs.Num(), [&](const int32 At)
		{
			const FJob& Job = Jobs[At];
			const FDreamCityYard& Yard = Layout.Yards[Job.Yard];
			const int32 Owner = Yard.Lot.IsValid() ? Layout.FindLot(Yard.Lot) : INDEX_NONE;
			FDreamCityLot Lot;
			Lot.Id = Yard.Id;
			Lot.Face = Yard.Block;
			Lot.Seed = Yard.Seed;
			Lot.Polygon = Yard.Polygon;
			Lot.Edges = Yard.Edges;
			Lot.BaseZ = Yard.BaseZ;
			Lot.Grammar = Job.Name;
			if (Layout.Lots.IsValidIndex(Owner))
			{
				const FDreamCityLot& Of = Layout.Lots[Owner];
				Lot.District = Of.District;
				Lot.Values = Of.Values;
				Lot.Use = Of.Use;
				Lot.Story = Of.Story;
			}
			else
			{
				Lot.bInner = true;
				Lot.Values.Add(DreamCity::LotValues::Area, Yard.Area);
				Lot.Values.Add(DreamCity::LotValues::Inner, 1.0);
			}
			const TMap<FName, double> Values = ValuesOf(Yard);
			FDreamCityExpandOptions Each = Options;
			Each.Start = StartOf(Yard.Kind);
			Each.Values = &Values;
			Each.bRecordPaths = true;
			FDreamCityDressingGround Ground;
			if (const FDreamCityDressingGround* Yards = Yard.Lot.IsValid() ? GroundOf.Find(Yard.Lot) : nullptr)
			{
				Ground = *Yards;
			}
			else
			{
				Ground.Rings.Add(Yard.Polygon);
			}
			const bool bFollow = !Yard.Lot.IsValid() && Fitted.IsSet();
			Dressed[At] = DreamCity::DressGround(Layout, Fitted, Lot, MoveTemp(Ground), Layout.FindBlock(Yard.Block), bFollow, EDreamCityDressingSource::Yard, *Job.Grammar,
				*Job.Kit, Each);
			// A lot's yard dresses the lot: what it places is of the lot, as the lot's own places are.
			if (Yard.Lot.IsValid())
			{
				Dressed[At].Lot = Yard.Lot;
			}
		});
		return Dressed;
	}
}
