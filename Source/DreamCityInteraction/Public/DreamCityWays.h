// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLaneGraph.h"

#include "DreamCityWays.generated.h"

struct FDreamCityBlockade;
class UDreamCityData;

// How far it is on foot between places of a city, and where its streets are to come from (Query.md): over its walk graph,
// whole and always there, whatever of the city is loaded.

/**
 * How far every place is on foot from one place, over a city's walk graph (FDreamCityWalkGraph): along its sidewalks, its
 * crossings, its ways over and under the streets and across open ground, each walked either way -- someone running takes an
 * escalator against it as they take the stairs beside it -- at its length, a lift at its height. No edge Shut sets is gone
 * along. A place is reached from the nearest point of a way open to it, no further off than MaxGap, its distance from that
 * point added: a door's to its sidewalk, say.
 */
class DREAMCITYINTERACTION_API FDreamCityWalkField
{
public:
	FDreamCityWalkField(const FDreamCityWalkGraph& Walks, const FVector& From, const TBitArray<>* Shut = nullptr, double MaxGap = DefaultGap);

	/** From whichever of several places is nearest: how far the nearest of them is on foot. */
	FDreamCityWalkField(const FDreamCityWalkGraph& Walks, TConstArrayView<FVector> From, const TBitArray<>* Shut = nullptr, double MaxGap = DefaultGap);

	/** Whether From -- any of them -- is near enough a way open to it to be walked from. */
	bool IsValid() const
	{
		return !Starts.IsEmpty();
	}

	/** How far Point is on foot from From, cm, the gaps either end included; under 0 where it cannot be walked to. */
	double DistanceTo(const FVector& Point, double MaxGap = DefaultGap) const;

	/** The nearest point to Point of a way Shut does not set, no further off than MaxGap; none where there is no such way. */
	static FDreamCityWalkPoint NearestOpen(const FDreamCityWalkGraph& Walks, const FVector& Point, const TBitArray<>* Shut, double MaxGap);

	/** How far off a way a place may be and still be walked from or to, cm. */
	static constexpr double DefaultGap = 6000.0;

private:
	const FDreamCityWalkGraph* Walks = nullptr;
	TBitArray<> Shut;
	TArray<FDreamCityWalkPoint> Starts;
	TArray<double> NodeDistance;
};

/** A place along a city's streets for a game to bring something on from (Query.md, Sweep points): its enemies, as a sweep closes in. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCitySweepPoint
{
	GENERATED_BODY()

	/** Where it stands, on the street, cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	/** The way its street runs there, level, as the road is drawn: a game turns what it brings on as it will. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Along = FVector::ForwardVector;

	/** The block whose street it is on, its identity as text (FDreamCityId::ToString). */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Block;

	/** The region it is open with: its road's, where the road is of one (UDreamCityData::RoadRegions), else its block's. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Region;

	/** On the carriageway -- the middle of the block's half of it -- rather than the middle of the block's sidewalk. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	bool bCarriageway = false;

	/** On a main road: one whose class ranks at MainRank or more (FDreamCityBakedRoadClass::Rank). */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	bool bMainRoad = false;

	/** Room for something large: clear for LargeClear either side and LargeHeadroom over it, as far as the city knows. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	bool bLarge = false;

	/** How far it is clear either side, cm: to the edge of its strip of street, or to the nearest lamp, tree, signal, rail,
	 *  seat or stop sign. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Clearance = 0.0f;

	FDreamCityId BlockId;

	/** The road's sub-edge it is along. */
	FDreamCityId Road;
};

/** Which sweep points a game asks for (UDreamCityQuerySubsystem::SweepPoints). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCitySweepFilter
{
	GENERATED_BODY()

	/** Only those of the regions open now (UDreamCityZonesSubsystem): what the player can be in. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	bool bOpenOnly = true;

	/** Only those with room for something large. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	bool bLargeOnly = false;

	/** Only those on main roads. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	bool bMainRoadOnly = false;

	/** None within StageRadius of any of these: where a story is staged, kept clear. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	TArray<FVector> Stages;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	float StageRadius = 0.0f;
};

namespace DreamCity::Ways
{
	inline constexpr double DefaultSweepSpacing = 2000.0;
	inline constexpr int32 DefaultMainRank = 3;
	inline constexpr double DefaultLargeClear = 200.0;
	inline constexpr double DefaultLargeHeadroom = 300.0;

	/** The edges of Walks that each blockade of City IsClosed says is shut crosses (FDreamCityWalkGraph::EdgesAcross), each set
	 *  whole. */
	DREAMCITYINTERACTION_API TBitArray<> ShutBy(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, TFunctionRef<bool(const FDreamCityBlockade&)> IsClosed);

	/** The regions of City open by round Round: each whose Opens is no later. */
	DREAMCITYINTERACTION_API TSet<FName> RegionsOpenBy(const UDreamCityData& City, int32 Round);

	/** Whether a blockade is shut with only Open's regions open, as UDreamCityZonesSubsystem would shut it: ground of no region
	 *  open always. */
	DREAMCITYINTERACTION_API bool IsClosedWith(const FDreamCityBlockade& Blockade, const TSet<FName>& Open);

	/**
	 * The places along City's streets a game may bring something on from: along each side of each block, every Spacing or so,
	 * one in the middle of the block's sidewalk and one in the middle of its half of the carriageway -- along a way of the
	 * ground with no sidewalk, one down its middle, of the block on its right -- none nearer a junction than the roads meeting
	 * there reach, none on a
	 * road of a layer over or under the ground's. Each with its block, its region, whether it is on a main road -- of a class
	 * ranked MainRank or more -- and whether there is room there for something large: LargeClear clear either side of it, of
	 * its strip's edges and of the lamps, trees, signals, rails, seats and stop signs the city marks, and nothing of the ways
	 * over the street lower than LargeHeadroom over it. In the order of the blocks, then along their sides.
	 */
	DREAMCITYINTERACTION_API TArray<FDreamCitySweepPoint> SweepPointsOf(const UDreamCityData& City, const FDreamCityWalkGraph& Walks, double Spacing = DefaultSweepSpacing,
		int32 MainRank = DefaultMainRank, double LargeClear = DefaultLargeClear, double LargeHeadroom = DefaultLargeHeadroom);
}
