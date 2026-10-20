// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityThrough.h"

#include "Algo/BinarySearch.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "DreamCityLayout.h"
#include "DreamCityLayoutIds.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityRandom.h"
#include "DreamCitySkybridges.h"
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

	TArray<FDreamCityLot> PlaceSpans(const FDreamCityLayout& Layout, const TFunctionRef<const FDreamCitySpanRules*(const FDreamCityLot&)> RulesOf,
		TArray<FDreamCityIdentityRecord>& Identities, const bool bRecord)
	{
		TArray<const FDreamCitySpanRules*> Rules;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			const FDreamCitySpanRules* Asked = RulesOf(Lot);
			Rules.Add(Asked && Asked->IsSet() ? Asked : nullptr);
		}
		const TArray<FDreamCityLotsAcross> Across = LotsAcross(Layout, [&Layout, &Rules](const FDreamCityLot& Lot)
		{
			const FDreamCitySpanRules* Asked = Rules[&Lot - Layout.Lots.GetData()];
			return Asked ? Asked->Width : 0.0;
		});

		// Each drawn, along each street in turn, those too near one kept before it left out.
		TArray<FDreamCityLot> Out;
		int32 LastRoad = INDEX_NONE;
		double LastStation = 0.0;
		for (const FDreamCityLotsAcross& Pair : Across)
		{
			const FDreamCityLot& First = Layout.Lots[Pair.First];
			const FDreamCityLot& Second = Layout.Lots[Pair.Second];
			const FDreamCitySpanRules& Asked = *Rules[Pair.First];
			const DreamCityIds::FMade Id = DreamCityIds::LotSpan(First.Id, Second.Id, bRecord);
			FDreamCityRandom Random(SeedFor(Layout.SeedRoot, Id.Id));
			if (Random.Fraction() >= Asked.Chance)
			{
				continue;
			}
			// Its floor, raised while the street would not pass under it.
			const double Base = FMath::Max(First.BaseZ, Second.BaseZ);
			const double Top = FMath::Min(First.BaseZ + First.Values.FindRef(LotValues::Height), Second.BaseZ + Second.Values.FindRef(LotValues::Height));
			int32 Floor = Random.RangeInt(Asked.MinFloor, FMath::Max(Asked.MinFloor, Asked.MaxFloor));
			while (Floor <= Asked.MaxFloor && Base + Floor * Asked.FloorHeight - Pair.RoadZ < TunnelHeadroom)
			{
				++Floor;
			}
			const double FloorZ = Base + Floor * Asked.FloorHeight;
			if (Floor > FMath::Max(Asked.MinFloor, Asked.MaxFloor) || Top - FloorZ < 2.0 * Asked.FloorHeight)
			{
				continue;
			}
			if (Pair.Road == LastRoad && Pair.Station - LastStation < Asked.Spacing)
			{
				continue;
			}
			LastRoad = Pair.Road;
			LastStation = Pair.Station;

			// Across the street, on into each building past its street line by its setback.
			const FVector2D From = Pair.OnFirst - Pair.FirstOut * (First.Values.FindRef(LotValues::StreetSetback) + SkybridgeEmbed);
			const FVector2D To = Pair.OnSecond - Pair.SecondOut * (Second.Values.FindRef(LotValues::StreetSetback) + SkybridgeEmbed);
			const FVector2D Way = (To - From).GetSafeNormal();
			const FVector2D Half = FVector2D(-Way.Y, Way.X) * (Asked.Width * 0.5);
			FDreamCityLot& Span = Out.AddDefaulted_GetRef();
			Span.Id = Id.Id;
			Span.Face = First.Face;
			Span.District = First.District;
			Span.FrontageEdge = First.FrontageEdge;
			Span.Building = First.Id;
			Span.Seed = First.Seed;
			Span.Grammar = First.Grammar;
			Span.BaseZ = FloorZ;
			// Along the street on its right, across into the second building, back along it, and across into the first.
			Span.Polygon = { From - Half, To - Half, To + Half, From + Half };
			Span.Edges.SetNum(4);
			for (const TPair<int32, const FDreamCityLot*> End : { TPair<int32, const FDreamCityLot*>(1, &Second), TPair<int32, const FDreamCityLot*>(3, &First) })
			{
				FDreamCityLotEdge& Edge = Span.Edges[End.Key];
				const DreamCityIds::FMade Wall = DreamCityIds::Party(Span.Id, End.Value->Id, 0, bRecord);
				Edge.Category = EDreamCityEdgeCategory::Party;
				Edge.Neighbor = End.Value->Id;
				Edge.Party = Wall.Id;
				Edge.PartySeed = SeedFor(Layout.SeedRoot, Wall.Id);
				Edge.bOwnsParty = false;
				Identities.Insert(DreamCityIds::Record(Wall), Algo::LowerBound(Identities, Wall.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
			}
			Span.Values.Add(LotValues::Height, Top - FloorZ);
			Span.Values.Add(LotValues::Through, 1.0);
			Span.Values.Add(LotValues::Over, FloorZ - First.BaseZ);
			Span.Values.Add(LotValues::Area, Asked.Width * FVector2D::Distance(From, To));
			Span.Values.Add(LotValues::Frontage, Asked.Width);
			Span.Values.Add(LotValues::Depth, FVector2D::Distance(From, To));
			Identities.Insert(DreamCityIds::Record(Id, First.Id), Algo::LowerBound(Identities, Id.Id, [](const FDreamCityIdentityRecord& Item, const FDreamCityId& Value) { return Item.Id < Value; }));
		}
		return Out;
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
