// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPlaces.h"

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityRandom.h"
#include "DreamCityStationStairs.h"
#include "DreamCityTransit.h"

namespace DreamCityPlacesPrivate
{
	/** A place this far above or below a walkway is not reached from it, cm: a raised walk over a street. */
	constexpr double LevelReach = 400.0;

	/** The nearest point of a polyline to Point: how far along it, and how far from it. */
	void NearestOn(const TArray<FVector>& Points, const TArray<double>& Distances, const FVector& Point, double& OutAlong, double& OutGap)
	{
		OutAlong = 0.0;
		OutGap = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector A = Points[Index];
			const FVector B = Points[Index + 1];
			const FVector Along = B - A;
			const double Length = Along.Size();
			const double T = Length > UE_DOUBLE_KINDA_SMALL_NUMBER ? FMath::Clamp(FVector::DotProduct(Point - A, Along) / (Length * Length), 0.0, 1.0) : 0.0;
			const double Gap = FVector::Dist(Point, A + Along * T);
			if (Gap < OutGap)
			{
				OutGap = Gap;
				OutAlong = (Distances.IsValidIndex(Index) ? Distances[Index] : 0.0) + Length * T;
			}
		}
	}

	FVector2D CentreOf(const FDreamCityLot& Lot)
	{
		FVector2D Centre = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Centre += Point / FMath::Max(Lot.Polygon.Num(), 1);
		}
		return Centre;
	}
}

namespace DreamCity::Places
{
	TConstArrayView<FName> NotPlaces()
	{
		static const FName Tags[] = { DreamCity::PointTags::Barrier, DreamCity::PointTags::Signal, DreamCity::PointTags::Light, DreamCity::PointTags::Screen,
			DreamCity::PointTags::Ad, DreamCity::PointTags::Speaker };
		return Tags;
	}

	bool IsPlace(const FDreamCityPoint& Point)
	{
		return !NotPlaces().ContainsByPredicate([&Point](const FName Tag) { return Point.HasTag(Tag); });
	}
}

FDreamCityPlaces::FDreamCityPlaces(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, const FDreamCityLaneGraph& Lanes)
{
	using namespace DreamCityPlacesPrivate;
	TMap<FDreamCityId, int32> LotIndex;
	LotUses.Reserve(City.Lots.Num());
	LotDistricts.Reserve(City.Lots.Num());
	for (int32 Index = 0; Index < City.Lots.Num(); ++Index)
	{
		LotIndex.Add(City.Lots[Index].Id, Index);
		LotUses.Add(City.Lots[Index].Use);
		LotDistricts.Add(City.Lots[Index].District);
	}

	const TArray<FDreamCityWalkEdge>& Edges = Walks.GetEdges();
	// A place where it stands, facing as it does, of its tags and on its lot -- or a street's -- with where it is reached on foot
	// and, a lot's, by road; found by its lot's use, its tags and its lot's story.
	const auto AddPlace = [&](const FVector& Location, const FVector& Forward, const TArray<FName>& Tags, const FDreamCityId& OnLot) -> FDreamCityPlace&
	{
		const int32 Placed = Places.AddDefaulted();
		FDreamCityPlace& Place = Places[Placed];
		Place.Location = Location;
		Place.Forward = Forward;
		Place.Tags = Tags;
		if (const int32* Lot = LotIndex.Find(OnLot))
		{
			Place.Lot = *Lot;
			Place.Use = City.Lots[*Lot].Use;
		}
		// On foot: the nearest walkway at its level that is not a crossing.
		FindWalk(Walks, Location, WalkReach, Place.WalkEdge, Place.WalkDistance);
		// By road: a lot's, the nearest lane cars drive.
		if (Place.Lot != INDEX_NONE)
		{
			const FDreamCityTrackPoint Lane = Lanes.FindNearest(Location, LaneReach, true, /*bForCars*/ true);
			if (Lane.IsValid())
			{
				Place.Lane = Lane.Track;
				Place.LaneDistance = Lane.Distance;
			}
		}
		if (!Place.Use.IsNone())
		{
			ByUse.FindOrAdd(Place.Use).Add(Placed);
		}
		for (const FName Tag : Place.Tags)
		{
			ByTag.FindOrAdd(Tag).AddUnique(Placed);
		}
		if (Place.Lot != INDEX_NONE && !City.Lots[Place.Lot].Story.IsNone())
		{
			ByStory.FindOrAdd(City.Lots[Place.Lot].Story).Add(Placed);
		}
		return Place;
	};
	for (int32 Index = 0; Index < City.Points.Num(); ++Index)
	{
		const FDreamCityPoint& Point = City.Points[Index];
		// A rail along a kerb is no place to go to, nor a signal head, nor a lamp: what NotPlaces lists.
		if (!DreamCity::Places::IsPlace(Point))
		{
			continue;
		}
		AddPlace(Point.Location, Point.Forward, Point.Tags, Point.Lot).Point = Index;
	}
	// And every point someone uses -- a bench's seats, a ledge's, a shelter's, a machine's -- tagged its kind and its own tags,
	// at the side it is come to from, facing as someone there faces.
	TArray<FDreamCitySpot> Spots;
	for (int32 Item = 0; Item < City.Interaction.Items.Num(); ++Item)
	{
		Spots.Reset();
		DreamCity::Interaction::SpotsOf(City.Interaction, Item, Spots);
		for (const FDreamCitySpot& Spot : Spots)
		{
			// A door's ways through are gone through, not gone to: a lot's way in is its door point's place.
			if (Spot.Point && Spot.Point->Tags.Contains(TEXT("door")))
			{
				continue;
			}
			TArray<FName> Tags = { Spot.Kind };
			for (const FString& Tag : Spot.Point->Tags)
			{
				Tags.AddUnique(FName(Tag));
			}
			FDreamCityPlace& Place = AddPlace(Spot.Transform.GetLocation(), Spot.Transform.GetUnitAxis(EAxis::X), Tags, City.Interaction.Items.Owners[Item]);
			Place.Item = Item;
			Place.Spot = Spot.Index;
		}
	}

	// A station's ways up: on each side of its line, its platform where its stairs come up to it -- the way along it nearest
	// its middle -- else the walkway on the ground nearest the foot of its platform, in plan.
	static const FName StationUse(TEXT("Station"));
	static const FName StationTag(TEXT("station"));
	for (int32 Index = 0; Index < City.Transit.Stations.Num(); ++Index)
	{
		const FDreamCityStation& Station = City.Transit.Stations[Index];
		if (!City.Transit.Lines.IsValidIndex(Station.Line))
		{
			continue;
		}
		const FDreamCityRail& Line = City.Transit.Lines[Station.Line];
		double Inner = 0.0;
		double Outer = 0.0;
		DreamCity::Transit::PlatformReach(Line, Inner, Outer);
		for (const int32 Side : { 1, -1 })
		{
			FVector Direction = FVector::ForwardVector;
			const FVector Platform = DreamCity::Transit::OffsetAt(Line, Station.Along, Side * (Inner + Outer) * 0.5, &Direction) + FVector(0.0, 0.0, DreamCity::Transit::PlatformHeight);
			const FVector Foot = DreamCity::Transit::OffsetAt(Line, Station.Along, Side * (Outer + 300.0));
			int32 Best = INDEX_NONE;
			double BestAlong = 0.0;
			double Least = TNumericLimits<double>::Max();
			const FDreamCityId PlatformWay = DreamCity::PlatformId(Station, Side);
			for (const int32 Edge : Walks.EdgesNear(Platform, Line.Platform))
			{
				if (!City.Traffic.Walkways.IsValidIndex(Edges[Edge].Walkway) || City.Traffic.Walkways[Edges[Edge].Walkway].SubEdge != PlatformWay || Edges[Edge].Points.Num() < 2)
				{
					continue;
				}
				double Along = 0.0;
				double Gap = 0.0;
				NearestOn(Edges[Edge].Points, Edges[Edge].Distances, Platform, Along, Gap);
				if (Gap < Least)
				{
					Least = Gap;
					Best = Edge;
					BestAlong = Along;
				}
			}
			const bool bOnPlatform = Best != INDEX_NONE;
			for (const int32 Edge : bOnPlatform ? TArray<int32>() : Walks.EdgesNear(Foot, StationReach))
			{
				if (Edges[Edge].Kind == EDreamCityWalkwayKind::Crossing || Edges[Edge].Points.Num() < 2)
				{
					continue;
				}
				TArray<FVector> Flat = Edges[Edge].Points;
				for (FVector& Point : Flat)
				{
					Point.Z = Foot.Z;
				}
				double Along = 0.0;
				double Gap = 0.0;
				NearestOn(Flat, Edges[Edge].Distances, Foot, Along, Gap);
				if (Gap < Least && Gap <= StationReach)
				{
					Least = Gap;
					Best = Edge;
					BestAlong = Along;
				}
			}
			if (Best == INDEX_NONE)
			{
				continue;
			}
			FDreamCityPlace& Place = Places.AddDefaulted_GetRef();
			Place.Location = Walks.PointAt(Best, BestAlong);
			Place.Forward = FVector(Side * Direction.Y, -Side * Direction.X, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
			Place.Tags = { StationTag };
			Place.Use = StationUse;
			Place.WalkEdge = Best;
			Place.WalkDistance = BestAlong;
			Place.Station = Index;
			Place.Side = Side;
			Place.bOnPlatform = bOnPlatform;
			Place.Platform = Platform;
			Place.PlatformDirection = Direction;
			const int32 Placed = Places.Num() - 1;
			ByUse.FindOrAdd(StationUse).Add(Placed);
			ByTag.FindOrAdd(StationTag).Add(Placed);
			Accesses.Add(TPair<int32, int32>(Index, Side), Placed);
		}
	}

	// The lots along each road: those whose front faces it, by the road it is a piece of.
	TMap<FDreamCityId, TArray<int32>> Along;
	for (int32 Index = 0; Index < City.Lots.Num(); ++Index)
	{
		for (const FDreamCityLotEdge& Edge : City.Lots[Index].Edges)
		{
			if (Edge.Category == EDreamCityEdgeCategory::Front && Edge.Neighbor.IsValid())
			{
				Along.FindOrAdd(Edge.Neighbor).AddUnique(Index);
			}
		}
	}
	// Of the lots along a stretch's road, the nearest to its middle.
	const auto LotBy = [&City, &Along](const FDreamCityId& SubEdge, const FVector& Middle)
	{
		const int32 Piece = City.Network.FindSubEdge(SubEdge);
		const TArray<int32>* Lots = Piece != INDEX_NONE ? Along.Find(City.Network.SubEdges[Piece].Parent) : nullptr;
		int32 Nearest = INDEX_NONE;
		double Least = TNumericLimits<double>::Max();
		for (const int32 Lot : Lots ? *Lots : TArray<int32>())
		{
			const double Distance = FVector2D::DistSquared(CentreOf(City.Lots[Lot]), FVector2D(Middle));
			if (Distance < Least)
			{
				Least = Distance;
				Nearest = Lot;
			}
		}
		return Nearest;
	};
	WalkLots.Init(INDEX_NONE, Edges.Num());
	for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
	{
		const int32 Walkway = Edges[Edge].Walkway;
		if (City.Traffic.Walkways.IsValidIndex(Walkway) && Edges[Edge].Points.Num() >= 2)
		{
			WalkLots[Edge] = LotBy(City.Traffic.Walkways[Walkway].SubEdge, Walks.PointAt(Edge, Edges[Edge].Length * 0.5));
		}
	}
	LaneLots.Init(INDEX_NONE, City.Traffic.Lanes.Num());
	for (int32 Lane = 0; Lane < City.Traffic.Lanes.Num(); ++Lane)
	{
		LaneLots[Lane] = LotBy(City.Traffic.Lanes[Lane].SubEdge, Lanes.PointAt(Lane, Lanes.GetTrack(Lane).Length * 0.5));
	}

	// Each sidewalk's share of a crowd: by its street's lanes, the doors onto its side of it, and how near a station's way up
	// and a crossing it is.
	Levels = City.Crowd;
	TMap<FDreamCityId, int32> LanesOf;
	for (const FDreamCityLane& Lane : City.Traffic.Lanes)
	{
		++LanesOf.FindOrAdd(Lane.SubEdge);
	}
	TArray<FVector> Stations;
	for (const FDreamCityPlace& Place : Places)
	{
		if (Place.Station != INDEX_NONE)
		{
			Stations.Add(Place.Location);
		}
	}
	TArray<FVector> Crossings;
	for (const FDreamCityWalkEdge& Edge : Edges)
	{
		if (Edge.Kind == EDreamCityWalkwayKind::Crossing && Edge.Points.Num() >= 2)
		{
			Crossings.Add(Edge.Points[0]);
			Crossings.Add(Edge.Points.Last());
		}
	}
	const auto Nearest = [](const TArray<FVector>& Points, const FVector& From)
	{
		double Least = TNumericLimits<double>::Max();
		for (const FVector& Point : Points)
		{
			Least = FMath::Min(Least, FVector::Dist2D(Point, From));
		}
		return Least;
	};
	// Which side of its road a lot is on, as its doors were met to it.
	TMap<TPair<FDreamCityId, FDreamCityId>, bool> SideOfLot;
	for (const FDreamCityConnection& Connection : City.Connections)
	{
		SideOfLot.Add({ Connection.Lot, Connection.Road }, Connection.bRight);
	}
	WalkBases.Init(1.0f, Edges.Num());
	WalkShops.Init(0, Edges.Num());
	// The hours of the shops onto each side of each street, by the doors into them.
	TMap<TPair<FDreamCityId, bool>, int32> Sides;
	SideHours.Reset();
	for (const FDreamCityShop& Shop : DreamCity::Life::ShopsOf(City))
	{
		TSet<int32> Onto;
		for (const int32 Door : Shop.Doors)
		{
			if (!City.Connections.IsValidIndex(Door))
			{
				continue;
			}
			const FDreamCityConnection& Connection = City.Connections[Door];
			int32& Side = Sides.FindOrAdd({ Connection.Road, Connection.bRight }, INDEX_NONE);
			if (Side == INDEX_NONE)
			{
				Side = SideHours.AddDefaulted();
			}
			bool bAlready = false;
			Onto.Add(Side, &bAlready);
			if (!bAlready)
			{
				SideHours[Side].Add(Shop.Hours);
			}
		}
	}
	WalkSides.Init(INDEX_NONE, Edges.Num());
	for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
	{
		const int32 Walkway = Edges[Edge].Walkway;
		if (Edges[Edge].Kind == EDreamCityWalkwayKind::Crossing || !City.Traffic.Walkways.IsValidIndex(Walkway) || Edges[Edge].Points.Num() < 2)
		{
			continue;
		}
		const FDreamCityId& Road = City.Traffic.Walkways[Walkway].SubEdge;
		const FVector Middle = Walks.PointAt(Edge, Edges[Edge].Length * 0.5);
		// Its side of its road: the side its lot's doors were met to, else the side of the road's line its middle is on, the
		// right of the road's way +Y of +X.
		const int32 Piece = City.Network.FindSubEdge(Road);
		const FDreamCityStreetDoors* Doors = nullptr;
		const bool* Known = City.Lots.IsValidIndex(WalkLots[Edge]) ? SideOfLot.Find({ City.Lots[WalkLots[Edge]].Id, Road }) : nullptr;
		bool bRight = false;
		if (Known)
		{
			bRight = *Known;
			Doors = City.DoorsAlong(Road, *Known);
		}
		else if (Piece != INDEX_NONE && City.Network.SubEdges[Piece].Points.Num() >= 2)
		{
			const TArray<FVector>& Line = City.Network.SubEdges[Piece].Points;
			int32 At = 0;
			double Least = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
			{
				const double Distance = FMath::PointDistToSegmentSquared(FVector(FVector2D(Middle), 0.0), FVector(FVector2D(Line[Index]), 0.0), FVector(FVector2D(Line[Index + 1]), 0.0));
				if (Distance < Least)
				{
					Least = Distance;
					At = Index;
				}
			}
			const FVector2D Way = FVector2D(Line[At + 1] - Line[At]);
			const FVector2D Out = FVector2D(Middle - Line[At]);
			bRight = Way.X * Out.Y - Way.Y * Out.X > 0.0;
			Doors = City.DoorsAlong(Road, bRight);
		}
		WalkShops[Edge] = Doors ? Doors->Shop : 0;
		WalkSides[Edge] = Sides.FindRef({ Road, bRight }, INDEX_NONE);
		WalkBases[Edge] = static_cast<float>(DreamCity::CrowdLevels::Base(Levels, LanesOf.FindRef(Road), Doors ? Doors->Per100m(Doors->Shop) : 0.0,
			Doors ? Doors->Per100m(Doors->Home) : 0.0, Nearest(Stations, Middle), Nearest(Crossings, Middle)));
	}
}

TConstArrayView<int32> FDreamCityPlaces::OfUse(const FName Use) const
{
	const TArray<int32>* Found = ByUse.Find(Use);
	return Found ? TConstArrayView<int32>(*Found) : TConstArrayView<int32>();
}

TConstArrayView<int32> FDreamCityPlaces::WithTag(const FName Tag) const
{
	const TArray<int32>* Found = ByTag.Find(Tag);
	return Found ? TConstArrayView<int32>(*Found) : TConstArrayView<int32>();
}

TConstArrayView<int32> FDreamCityPlaces::OfStory(const FName Story) const
{
	const TArray<int32>* Found = ByStory.Find(Story);
	return Found ? TConstArrayView<int32>(*Found) : TConstArrayView<int32>();
}

TConstArrayView<int32> FDreamCityPlaces::OfGoal(const FName Goal) const
{
	const TConstArrayView<int32> Lots = OfUse(Goal);
	return Lots.IsEmpty() ? WithTag(Goal) : Lots;
}

int32 FDreamCityPlaces::StationAccess(const int32 Station, const int32 Side, const bool bEither) const
{
	if (const int32* Found = Accesses.Find(TPair<int32, int32>(Station, Side)))
	{
		return *Found;
	}
	const int32* Other = bEither ? Accesses.Find(TPair<int32, int32>(Station, -Side)) : nullptr;
	return Other ? *Other : INDEX_NONE;
}

FName FDreamCityPlaces::UseAlongWalk(const int32 Edge) const
{
	return WalkLots.IsValidIndex(Edge) && LotUses.IsValidIndex(WalkLots[Edge]) ? LotUses[WalkLots[Edge]] : NAME_None;
}

FDreamCityId FDreamCityPlaces::DistrictAlongWalk(const int32 Edge) const
{
	return WalkLots.IsValidIndex(Edge) && LotDistricts.IsValidIndex(WalkLots[Edge]) ? LotDistricts[WalkLots[Edge]] : FDreamCityId();
}

FName FDreamCityPlaces::UseAlongLane(const int32 Lane) const
{
	return LaneLots.IsValidIndex(Lane) && LotUses.IsValidIndex(LaneLots[Lane]) ? LotUses[LaneLots[Lane]] : NAME_None;
}

FDreamCityId FDreamCityPlaces::DistrictAlongLane(const int32 Lane) const
{
	return LaneLots.IsValidIndex(Lane) && LotDistricts.IsValidIndex(LaneLots[Lane]) ? LotDistricts[LaneLots[Lane]] : FDreamCityId();
}

bool FDreamCityPlaces::FindWalk(const FDreamCityWalkGraph& Walks, const FVector& Location, const double Reach, int32& OutEdge, double& OutDistance)
{
	using namespace DreamCityPlacesPrivate;
	const TArray<FDreamCityWalkEdge>& Edges = Walks.GetEdges();
	double Best = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const int32 Edge : Walks.EdgesNear(Location, Reach))
	{
		if (Edges[Edge].Kind == EDreamCityWalkwayKind::Crossing || Edges[Edge].Points.Num() < 2)
		{
			continue;
		}
		double Along = 0.0;
		double Gap = 0.0;
		NearestOn(Edges[Edge].Points, Edges[Edge].Distances, Location, Along, Gap);
		const FVector At = Walks.PointAt(Edge, Along);
		if (Gap < Best && Gap <= Reach && FMath::Abs(At.Z - Location.Z) <= LevelReach)
		{
			Best = Gap;
			OutEdge = Edge;
			OutDistance = Along;
			bFound = true;
		}
	}
	return bFound;
}

int32 FDreamCityPlaces::Choose(const TConstArrayView<int32> Candidates, const FVector& From, FDreamCityRandom& Random, const bool bByRoad, const double MinDistance,
	const double MaxDistance, const int32 Nearest) const
{
	return ChooseAmong(Candidates, [this](const int32 Candidate) { return Places.IsValidIndex(Candidate) ? &Places[Candidate] : nullptr; }, From, Random, bByRoad,
		MinDistance, MaxDistance, Nearest);
}

int32 FDreamCityPlaces::ChooseAmong(const TConstArrayView<int32> Candidates, const TFunctionRef<const FDreamCityPlace*(int32)> PlaceOf, const FVector& From,
	FDreamCityRandom& Random, const bool bByRoad, const double MinDistance, const double MaxDistance, const int32 Nearest)
{
	TArray<TPair<double, int32>, TInlineAllocator<64>> Reached;
	for (const int32 Candidate : Candidates)
	{
		const FDreamCityPlace* Found = PlaceOf(Candidate);
		if (!Found)
		{
			continue;
		}
		const FDreamCityPlace& Place = *Found;
		if ((bByRoad ? Place.Lane : Place.WalkEdge) == INDEX_NONE)
		{
			continue;
		}
		const double Distance = FVector::Dist(From, Place.Location);
		if (Distance >= MinDistance && Distance <= MaxDistance)
		{
			Reached.Emplace(Distance, Candidate);
		}
	}
	if (Reached.IsEmpty())
	{
		return INDEX_NONE;
	}
	Reached.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key != B.Key ? A.Key < B.Key : A.Value < B.Value; });
	const int32 Count = FMath::Min(FMath::Max(Nearest, 1), Reached.Num());
	TArray<double, TInlineAllocator<16>> Weights;
	for (int32 Index = 0; Index < Count; ++Index)
	{
		Weights.Add(1.0 / (Reached[Index].Key + 1000.0));
	}
	const int32 Pick = Random.Weighted(Weights);
	return Pick != INDEX_NONE ? Reached[Pick].Value : INDEX_NONE;
}

bool FDreamCityPlaces::HoldsHour(const double From, const double To, const double Hour)
{
	return From <= To ? Hour >= From && Hour < To : Hour >= From || Hour < To;
}

const FDreamCityTripHours* FDreamCityPlaces::HoursAt(const TConstArrayView<FDreamCityTripHours> Hours, const double Hour)
{
	for (const FDreamCityTripHours& Each : Hours)
	{
		if (HoldsHour(Each.FromHour, Each.ToHour, Hour))
		{
			return &Each;
		}
	}
	return nullptr;
}

FDreamCityDensity FDreamCityPlaces::Density(const TConstArrayView<FDreamCityDensityRule> Rules, const double Hour, const bool bLanes,
	const TConstArrayView<double> KindWeights, const TConstArrayView<int32> KindTypes, const FDreamCityId& City) const
{
	FDreamCityDensity Out;
	TArray<int32> Holding;
	TArray<TArray<FDreamCityId>> Districts;
	for (int32 Index = 0; Index < Rules.Num(); ++Index)
	{
		if (HoldsHour(Rules[Index].FromHour, Rules[Index].ToHour, Hour))
		{
			Holding.Add(Index);
			TArray<FDreamCityId>& Ids = Districts.AddDefaulted_GetRef();
			for (const FName Name : Rules[Index].Districts)
			{
				Ids.Add(DreamCity::DistrictId(City, Name));
			}
		}
	}
	// A sidewalk's share of a crowd, whatever rules hold.
	if (Holding.IsEmpty() && bLanes)
	{
		return Out;
	}
	const TArray<int32>& Lots = bLanes ? LaneLots : WalkLots;
	Out.Scale.Init(1.0f, Lots.Num());
	for (int32 Way = 0; !bLanes && Way < Lots.Num() && Way < WalkBases.Num(); ++Way)
	{
		// As many of its shops as are open by their hours; a side the city's shops have no door onto, by the shops' fronts' table.
		const int32 Side = WalkSides.IsValidIndex(Way) ? WalkSides[Way] : INDEX_NONE;
		Out.Scale[Way] = static_cast<float>(WalkBases[Way] * (SideHours.IsValidIndex(Side) ? DreamCity::CrowdLevels::AtHour(Levels, SideHours[Side], Hour)
			: DreamCity::CrowdLevels::AtHour(Levels, WalkShops[Way], Hour)));
	}
	Out.Sets.Init(INDEX_NONE, Lots.Num());
	TMap<uint32, int32> SetOf;
	for (int32 Way = 0; Way < Lots.Num(); ++Way)
	{
		const FName Use = LotUses.IsValidIndex(Lots[Way]) ? LotUses[Lots[Way]] : NAME_None;
		const FDreamCityId District = LotDistricts.IsValidIndex(Lots[Way]) ? LotDistricts[Lots[Way]] : FDreamCityId();
		uint32 Weighed = 0;
		TArray<double, TInlineAllocator<8>> Kinds(KindWeights.GetData(), KindWeights.Num());
		for (int32 Each = 0; Each < Holding.Num(); ++Each)
		{
			const FDreamCityDensityRule& Rule = Rules[Holding[Each]];
			if ((!Rule.Uses.IsEmpty() && !Rule.Uses.Contains(Use)) || (!Districts[Each].IsEmpty() && !Districts[Each].Contains(District)))
			{
				continue;
			}
			Out.Scale[Way] *= FMath::Max(Rule.DensityScale, 0.0f);
			if (!Rule.TypeWeights.IsEmpty())
			{
				Weighed = HashCombine(Weighed, GetTypeHash(Holding[Each] + 1));
				for (int32 Kind = 0; Kind < Kinds.Num(); ++Kind)
				{
					const int32 Type = KindTypes.IsValidIndex(Kind) ? KindTypes[Kind] : INDEX_NONE;
					Kinds[Kind] *= Rule.TypeWeights.IsValidIndex(Type) ? FMath::Max(Rule.TypeWeights[Type], 0.0f) : 1.0;
				}
			}
		}
		if (Weighed != 0)
		{
			if (const int32* Found = SetOf.Find(Weighed))
			{
				Out.Sets[Way] = *Found;
			}
			else
			{
				Out.Sets[Way] = SetOf.Add(Weighed, Out.KindSets.Add(TArray<double>(Kinds.GetData(), Kinds.Num())));
			}
		}
	}
	return Out;
}

FName FDreamCityPlaces::DrawGoal(const FDreamCityTripHours& Hours, FDreamCityRandom& Random) const
{
	return DrawGoal(Hours, Random, [](FName) { return false; });
}

FName FDreamCityPlaces::DrawGoal(const FDreamCityTripHours& Hours, FDreamCityRandom& Random, const TFunctionRef<bool(FName Goal)> AlsoHas) const
{
	TArray<FName, TInlineAllocator<16>> Goals;
	for (const TPair<FName, float>& Goal : Hours.Goals)
	{
		if (Goal.Value > 0.0f && (!OfGoal(Goal.Key).IsEmpty() || AlsoHas(Goal.Key)))
		{
			Goals.Add(Goal.Key);
		}
	}
	Goals.Sort(FNameLexicalLess());
	TArray<double, TInlineAllocator<16>> Weights;
	for (const FName Goal : Goals)
	{
		Weights.Add(Hours.Goals.FindRef(Goal));
	}
	const int32 Pick = Random.Weighted(Weights);
	return Pick != INDEX_NONE ? Goals[Pick] : NAME_None;
}
