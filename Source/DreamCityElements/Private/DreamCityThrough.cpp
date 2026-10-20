// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityThrough.h"

#include "Algo/BinarySearch.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityTransit.h"
#include "DreamCityViaducts.h"

namespace DreamCityThroughPrivate
{
	/** Where the ways passing over a piece are lowest and highest, at the top of their decks; false where none does. */
	bool WaysOver(const FDreamCityLot& Lot, const TConstArrayView<FDreamCityThroughWay> Ways, double& OutLowest, double& OutHighest)
	{
		OutLowest = TNumericLimits<double>::Max();
		OutHighest = -TNumericLimits<double>::Max();
		const DreamCityGeometry::FPolygon Footprint = DreamCityGeometry::RingPolygon(Lot.Polygon);
		TArray<FVector2D> Samples = Lot.Polygon;
		Samples.Add(DreamCityGeometry::Centroid(Lot.Polygon));
		for (const FDreamCityThroughWay& Way : Ways)
		{
			TArray<FVector2D> Centreline;
			for (const FVector& Point : Way.Line)
			{
				Centreline.Emplace(Point.X, Point.Y);
			}
			if (Centreline.Num() < 2)
			{
				continue;
			}
			const double Reach = Way.HalfWidth + Way.Margin + 1.0;
			if (DreamCityGeometry::PolygonsArea(DreamCityGeometry::Intersection({ Footprint }, DreamCityGeometry::Buffer(Centreline, Way.bClosed, Reach))) <= 1.0)
			{
				continue;
			}
			// Its heights across from the piece's corners and middle, and at its own points over the piece.
			const auto Take = [&OutLowest, &OutHighest](const double Z)
			{
				OutLowest = FMath::Min(OutLowest, Z);
				OutHighest = FMath::Max(OutHighest, Z);
			};
			for (const FVector2D& Sample : Samples)
			{
				const DreamCityGeometry::FPolylineHit Hit = DreamCityGeometry::ClosestOnPolyline(Sample, Way.Line, Way.bClosed);
				if (Hit.Distance <= Reach)
				{
					Take(DreamCityGeometry::PointAtParam(Way.Line, Way.bClosed, Hit.Param()).Z);
				}
			}
			for (const FVector& Point : Way.Line)
			{
				if (DreamCityGeometry::PointInRing(FVector2D(Point), Lot.Polygon))
				{
					Take(Point.Z);
				}
			}
		}
		return OutLowest <= OutHighest;
	}
}

namespace DreamCity
{
	using namespace DreamCityThroughPrivate;

	TArray<FDreamCityThroughWay> ThroughWays(const FDreamCityNetwork& Network, const TMap<FName, double>& Clearances, const FDreamCityTransit& Transit)
	{
		TArray<FDreamCityThroughWay> Ways;
		for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
		{
			const double* Clearance = Clearances.Find(SubEdge.Class);
			if (!Clearance || SubEdge.Layer <= 0 || SubEdge.Points.Num() < 2 || !Network.ParentEdges.IsValidIndex(SubEdge.ParentIndex)
				|| Network.ParentEdges[SubEdge.ParentIndex].Kind != EDreamCityRoadKind::Road)
			{
				continue;
			}
			FDreamCityThroughWay& Way = Ways.AddDefaulted_GetRef();
			Way.Line = SubEdge.Points;
			Way.HalfWidth = FMath::Max(SubEdge.Width, 0.0) * 0.5 + FMath::Max(SubEdge.Sidewalk, 0.0);
			Way.Margin = *Clearance;
		}
		for (const FDreamCityRail& Line : Transit.Lines)
		{
			if (!Line.bThrough || Line.Layer <= 0 || Line.Points.Num() < 2)
			{
				continue;
			}
			FDreamCityThroughWay& Way = Ways.AddDefaulted_GetRef();
			Way.Line = Line.Points;
			Way.bClosed = Line.bLoop;
			Way.HalfWidth = Line.Width * 0.5 + Line.PlatformWidth;
			Way.Margin = RailMargin;
		}
		return Ways;
	}

	void BuildThrough(TArray<FDreamCityLot>& Lots, const TConstArrayView<FDreamCityThroughWay> Ways, TArray<FDreamCityIdentityRecord>& Identities, const bool bRecord)
	{
		const auto IndexOf = [&Lots](const FDreamCityId& Id)
		{
			const int32 Index = Algo::LowerBound(Lots, Id, [](const FDreamCityLot& Lot, const FDreamCityId& Value) { return Lot.Id < Value; });
			return Lots.IsValidIndex(Index) && Lots[Index].Id == Id ? Index : INDEX_NONE;
		};

		// Every piece built as its building is, none of them -- the building's own lot neither -- covering less than its lot.
		TSet<FDreamCityId> Buildings;
		for (FDreamCityLot& Lot : Lots)
		{
			if (!Lot.Building.IsValid())
			{
				continue;
			}
			Buildings.Add(Lot.Building);
			const int32 Whole = IndexOf(Lot.Building);
			if (Whole == INDEX_NONE)
			{
				continue;
			}
			const FDreamCityLot& Building = Lots[Whole];
			Lot.Grammar = Building.Grammar;
			Lot.Use = Building.Use;
			for (const FName Key : { LotValues::Height, LotValues::StreetSetback, LotValues::SideSetback, LotValues::RearSetback })
			{
				if (const double* Value = Building.Values.Find(Key))
				{
					Lot.Values.Add(Key, *Value);
				}
				else
				{
					Lot.Values.Remove(Key);
				}
			}
		}
		for (FDreamCityLot& Lot : Lots)
		{
			if (Lot.Building.IsValid() || Buildings.Contains(Lot.Id) || Lot.Values.Contains(LotValues::Through))
			{
				Lot.Values.Remove(LotValues::Coverage);
			}
		}

		// Under each way and over it.
		TArray<FDreamCityLot> Over;
		TMap<FDreamCityId, FDreamCityId> OverOf;
		TSet<FDreamCityId> Gone;
		for (FDreamCityLot& Lot : Lots)
		{
			double Lowest = 0.0;
			double Highest = 0.0;
			if (!Lot.Values.Contains(LotValues::Through) || !WaysOver(Lot, Ways, Lowest, Highest))
			{
				continue;
			}
			const double Top = Lot.BaseZ + Lot.Values.FindRef(LotValues::Height);
			const double Floor = Highest + TunnelHeadroom;
			if (Top - Floor >= LeastPiece)
			{
				FDreamCityLot& Piece = Over.Add_GetRef(Lot);
				const DreamCityIds::FMade Id = DreamCityIds::LotOver(Lot.Id, bRecord);
				Piece.Id = Id.Id;
				Piece.Building = Lot.Building.IsValid() ? Lot.Building : Lot.Id;
				Piece.BaseZ = Floor;
				Piece.Use = NAME_None;
				Piece.Story = NAME_None;
				Piece.Values.Add(LotValues::Height, Top - Floor);
				Piece.Values.Add(LotValues::Over, Floor - Lot.BaseZ);
				Piece.Values.Remove(LotValues::Clearance);
				OverOf.Add(Lot.Id, Piece.Id);
				Identities.Insert(DreamCityIds::Record(Id, Lot.Id), Algo::LowerBound(Identities, Id.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
			}
			const double Under = FMath::Min(Lot.Values.FindRef(LotValues::Height), Lowest - DeckThickness - ThroughGap - Lot.BaseZ);
			if (Under < LeastPiece)
			{
				Gone.Add(Lot.Id);
			}
			else
			{
				Lot.Values.Add(LotValues::Height, Under);
			}
		}
		for (FDreamCityLot& Piece : Over)
		{
			for (FDreamCityLotEdge& Edge : Piece.Edges)
			{
				if (const FDreamCityId* Across = OverOf.Find(Edge.Neighbor))
				{
					Edge.Neighbor = *Across;
				}
				Edge.bOwnsParty = false;
			}
		}
		Lots.RemoveAll([&Gone](const FDreamCityLot& Lot) { return Gone.Contains(Lot.Id); });
		for (FDreamCityLot& Piece : Over)
		{
			const FDreamCityId Id = Piece.Id;
			Lots.Insert(MoveTemp(Piece), Algo::LowerBound(Lots, Id, [](const FDreamCityLot& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}
	}

	void BakeThrough(const TConstArrayView<FDreamCityLot> Lots, FDreamCitySurfaceMesh& Out)
	{
		for (const FDreamCityLot& Lot : Lots)
		{
			if (!Lot.Values.Contains(LotValues::Over) || Lot.Polygon.Num() < 3)
			{
				continue;
			}
			TArray<FVector> Underside;
			for (int32 Index = Lot.Polygon.Num() - 1; Index >= 0; --Index)
			{
				Underside.Emplace(Lot.Polygon[Index], Lot.BaseZ);
			}
			Out.AddPolygon(Underside, FVector::DownVector);
		}
	}
}
