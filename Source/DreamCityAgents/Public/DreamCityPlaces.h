// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCrowdLevels.h"
#include "DreamCityId.h"
#include "DreamCityPlaces.generated.h"

class FDreamCityLaneGraph;
class FDreamCityWalkGraph;
class UDreamCityData;
class FDreamCityRandom;

/** Where people or vehicles go at the hours of the city's clock it holds: what for, by weight. */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityTripHours
{
	GENERATED_BODY()

	/** From this hour to that one, past midnight where To is the smaller. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "24"))
	float FromHour = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "24"))
	float ToHour = 24.0f;

	/** What they go to -- a lot's Use, Home or Shop, or a place's tag, seat or stop -- and how often. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TMap<FName, float> Goals;
};

/**
 * How many people or vehicles come where and when: along the lots for Uses, in Districts, from one hour of the city's clock to
 * another, a factor of the density; and what kinds of them, a factor of each type's weight. Every rule that holds counts.
 */
USTRUCT(BlueprintType)
struct DREAMCITYAGENTS_API FDreamCityDensityRule
{
	GENERATED_BODY()

	/** What the lots along the way are for; none, whatever they are for. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FName> Uses;

	/** The districts the lots are in, by name; none, any. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FName> Districts;

	/** From this hour to that one, past midnight where To is the smaller. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "24"))
	float FromHour = 0.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "24"))
	float ToHour = 24.0f;

	/** How many more or fewer come there: a factor of the density. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	float DensityScale = 1.0f;

	/** How much more or less often each type comes there, by the index of the component's types: 0 never; one not given, as
	 *  ever. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = "0"))
	TArray<float> TypeWeights;
};

/** What density rules make of a city's walkways or lanes at an hour: per walk edge or lane, a factor of the density, and the
 *  kinds' weights there -- an index into KindSets, INDEX_NONE for the kinds' own. */
struct FDreamCityDensity
{
	TArray<float> Scale;
	TArray<int32> Sets;
	TArray<TArray<double>> KindSets;

	bool IsEmpty() const
	{
		return Scale.IsEmpty();
	}
};

/** A place of the city's people and vehicles go to (FDreamCityPoint), as they find their way to it. */
struct FDreamCityPlace
{
	/** Its point in the asset (UDreamCityData::Points); INDEX_NONE for a point of a piece that is used, or one marked to be. */
	int32 Point = INDEX_NONE;

	/** A point someone uses (UDreamCityData::Interaction): its item, and which of the item's points (DreamCity::Interaction::
	 *  SpotsOf); INDEX_NONE for any other place. */
	int32 Item = INDEX_NONE;
	int32 Spot = INDEX_NONE;

	FVector Location = FVector::ZeroVector;

	/** The way it faces, level: out of its building. */
	FVector Forward = FVector::ForwardVector;

	TArray<FName> Tags;

	/** The lot it is on (UDreamCityData::Lots) and what that is for; none for a street's. */
	int32 Lot = INDEX_NONE;
	FName Use;

	/** Where it is reached on foot: a walk edge that is not a crossing, and how far along it from its start; INDEX_NONE where
	 *  none is near. */
	int32 WalkEdge = INDEX_NONE;
	double WalkDistance = 0.0;

	/** Where a lot's is reached by road: a lane's track, and how far along it; INDEX_NONE where none is near. */
	int32 Lane = INDEX_NONE;
	double LaneDistance = 0.0;

	/** A station's way up from the street, on one side of its line: the station (FDreamCityTransit::Stations) and the side,
	 *  +1 the right of the line's way; Station INDEX_NONE for any other place. Its platform: its middle, at its top, and the
	 *  way the line runs there. */
	int32 Station = INDEX_NONE;
	int32 Side = 0;

	/** It is on the platform itself, its stairs walked up to it (DreamCityStationStairs.h), not at their foot on the street. */
	bool bOnPlatform = false;
	FVector Platform = FVector::ZeroVector;
	FVector PlatformDirection = FVector::ForwardVector;
};

/**
 * The places of a city's people and vehicles go to: found by what their lot is for, by their tags or by the story their lot
 * is in, each with where it is reached on foot and by road; and, along each walkway and lane, what the lots there are for
 * and the district they are in. Built once for a baked city and only read after: share it.
 */
struct FDreamCityPoint;

namespace DreamCity::Places
{
	/**
	 * The tags of a point of the asset that is no place to go to, whatever else it says: a rail along a kerb (barrier), a
	 * signal head (signal), a lamp (light) -- a street's, or one over a shop's front -- a screen's face (screen), an
	 * advertisement's (ad) and a public speaker (speaker). A feature
	 * that marks a point for anything but people and vehicles to go to adds its tag here (Runtime.md, What the asset keeps).
	 */
	DREAMCITYAGENTS_API TConstArrayView<FName> NotPlaces();

	/** Whether people and vehicles go to Point: none of its tags is one NotPlaces lists. */
	DREAMCITYAGENTS_API bool IsPlace(const FDreamCityPoint& Point);
}

class DREAMCITYAGENTS_API FDreamCityPlaces
{
public:
	/** How far a place may be from the walkway or the lane it is reached by, cm. */
	static constexpr double WalkReach = 4000.0;
	static constexpr double LaneReach = 6000.0;

	/** How far a station's way up may be from the foot of its platform, in plan, cm. */
	static constexpr double StationReach = 4000.0;

	FDreamCityPlaces(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, const FDreamCityLaneGraph& Lanes);

	FDreamCityPlaces(const FDreamCityPlaces&) = delete;
	FDreamCityPlaces& operator=(const FDreamCityPlaces&) = delete;

	const TArray<FDreamCityPlace>& GetPlaces() const
	{
		return Places;
	}

	/** The ways into the lots for Use. */
	TConstArrayView<int32> OfUse(FName Use) const;

	/** The places with Tag. */
	TConstArrayView<int32> WithTag(FName Tag) const;

	/** The ways into the lot whose story is Story. */
	TConstArrayView<int32> OfStory(FName Story) const;

	/** What a goal names: the ways into the lots for it as a use, else the places with it as a tag. */
	TConstArrayView<int32> OfGoal(FName Goal) const;

	/** A station's way up on Side, +1 the right of its line's way; INDEX_NONE where it has none there. Either side's, where
	 *  bEither and it has none on Side. */
	int32 StationAccess(int32 Station, int32 Side, bool bEither = true) const;

	/** What the lots along a walk edge, or a lane, are for, and the district they are in: none where no lot is along it. */
	FName UseAlongWalk(int32 Edge) const;

	/** The lot along a walk edge, of the asset's lots; INDEX_NONE for none. */
	int32 LotAlongWalk(int32 Edge) const
	{
		return WalkLots.IsValidIndex(Edge) ? WalkLots[Edge] : INDEX_NONE;
	}
	FDreamCityId DistrictAlongWalk(int32 Edge) const;
	FName UseAlongLane(int32 Lane) const;
	FDreamCityId DistrictAlongLane(int32 Lane) const;

	/**
	 * One of Candidates for someone at From to go to: of those reached on foot -- by road, bByRoad -- and between MinDistance
	 * and MaxDistance away in a straight line, the Nearest nearest, one drawn from Random, the nearer the likelier. INDEX_NONE
	 * for none.
	 */
	int32 Choose(TConstArrayView<int32> Candidates, const FVector& From, FDreamCityRandom& Random, bool bByRoad, double MinDistance, double MaxDistance,
		int32 Nearest = 8) const;

	/** As Choose draws, of places PlaceOf finds by their numbers -- null for no such place: the city's, and others a crowd keeps
	 *  besides, numbered after them. */
	static int32 ChooseAmong(TConstArrayView<int32> Candidates, TFunctionRef<const FDreamCityPlace*(int32)> PlaceOf, const FVector& From,
		FDreamCityRandom& Random, bool bByRoad, double MinDistance, double MaxDistance, int32 Nearest = 8);

	/** Where a place at Location is reached on foot: the nearest walk edge within Reach at its level that is not a crossing, and
	 *  how far along it from its start. False where there is none. */
	static bool FindWalk(const FDreamCityWalkGraph& Walks, const FVector& Location, double Reach, int32& OutEdge, double& OutDistance);

	/** Whether From to To holds Hour, past midnight where To is the smaller. */
	static bool HoldsHour(double From, double To, double Hour);

	/**
	 * What Rules make of the walkways -- the lanes, bLanes -- at Hour: per walk edge or lane, the product of the density factors
	 * of those that hold there, and the kinds' weights, KindWeights times the type weights of those that hold, each kind's type
	 * KindTypes says. City names the districts. A walk edge's factor is its share of the crowd too, rules or none: busier along
	 * a main street, with more doors onto it and nearer a station's way up or a crossing, and, as its shops shut, emptier
	 * (UDreamCityData::Crowd, DreamCity::CrowdLevels).
	 */
	FDreamCityDensity Density(TConstArrayView<FDreamCityDensityRule> Rules, double Hour, bool bLanes, TConstArrayView<double> KindWeights,
		TConstArrayView<int32> KindTypes, const FDreamCityId& City) const;

	/** Of Hours, the first that holds Hour; null for none. */
	static const FDreamCityTripHours* HoursAt(TConstArrayView<FDreamCityTripHours> Hours, double Hour);

	/** A goal drawn from Hours by weight, of those there are places for; none where there are none. In order of the goals'
	 *  names, whatever order Hours holds them in. */
	FName DrawGoal(const FDreamCityTripHours& Hours, FDreamCityRandom& Random) const;

	/** As DrawGoal draws, of those there are places for here or where AlsoHas says there are: a crowd's own besides. */
	FName DrawGoal(const FDreamCityTripHours& Hours, FDreamCityRandom& Random, TFunctionRef<bool(FName Goal)> AlsoHas) const;

private:
	TArray<FDreamCityPlace> Places;
	TMap<FName, TArray<int32>> ByUse;
	TMap<FName, TArray<int32>> ByTag;
	TMap<FName, TArray<int32>> ByStory;

	/** Per walk edge and per lane, the lot along it (an index into the asset's lots); INDEX_NONE for none. */
	TArray<int32> WalkLots;
	TArray<int32> LaneLots;

	/** Per walk edge, its share of a crowd to its length (DreamCity::CrowdLevels::Base), 1 for a crossing, and the doors into
	 *  shops onto its side of its street; and the city's levels, for the hour. */
	TArray<float> WalkBases;
	TArray<int32> WalkShops;
	FDreamCityCrowdLevels Levels;

	/** The hours of the shops onto each side of a street (DreamCity::Life::HoursCode), and per walk edge its side's, or
	 *  INDEX_NONE where the city's shops have no door onto it. */
	TArray<TArray<uint32>> SideHours;
	TArray<int32> WalkSides;

	/** The ways up to the stations, by station and side. */
	TMap<TPair<int32, int32>, int32> Accesses;

	/** Per lot of the asset, what it is for and its district. */
	TArray<FName> LotUses;
	TArray<FDreamCityId> LotDistricts;
};
