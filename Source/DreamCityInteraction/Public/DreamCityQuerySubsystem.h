// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAnchors.h"
#include "DreamCityId.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityTransit.h"
#include "DreamCityWays.h"
#include "Templates/SharedPointer.h"

#include "DreamCityQuerySubsystem.generated.h"

class ADreamCityActor;
class APawn;
class FDreamCityWhereIndex;
class UDreamCityData;

/** Where in a city a place is (UDreamCityQuerySubsystem::WhereIs; Query.md): its city, district, block and lot. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityPlaceInfo
{
	GENERATED_BODY()

	/** In a city's blocks or lots at all. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	bool bInCity = false;

	/** The city's name, as its .dct says. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString City;

	/** The district of the lot it is in, as the .dct names it: none off every lot, or in a district of no name of its own -- a
	 *  patch's, an infill's -- whose identity DistrictId has still. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName District;

	/** The block it is in, its identity as text (FDreamCityId::ToString): its area between the centrelines of the roads round it,
	 *  a road's nearer half with it. Empty out of every block. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Block;

	/** The lot it is in, its identity as text; empty off every lot -- on a road, a pavement, in a yard of no lot. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Lot;

	/** The lot's address, where it has one (City.md, Addresses). */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Address;

	/** The region of the block it is in (FDreamCityBlock::Region; City.md, Regions): none out of every block, or of a city of no
	 *  regions. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Region;

	/** The city's anchor nearest it (City.md, Anchors), and how far off it stands, cm: none, and under 0, in a city of none. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName NearestAnchor;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float AnchorDistance = -1.0f;

	FDreamCityId DistrictId;
	FDreamCityId BlockId;
	FDreamCityId LotId;

	/** The city it is in; null out of every one. */
	TWeakObjectPtr<const UDreamCityData> Data;

	/** Each on a line of its own, as WhereAmI says it. */
	FString ToString() const;
};

/** One of a station's ways out to the street (FDreamCityStationExit). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityStationExitInfo
{
	GENERATED_BODY()

	/** A stair, an escalator or a lift. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Kind;

	/** Where it lands on the street, and where it leaves the platform, cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Ground = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Top = FVector::ZeroVector;

	/** The way someone coming out of it onto the street faces, level. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Facing = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Width = 0.0f;
};

/** One of a station's fare gates (FDreamCityStationGate). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityStationGateInfo
{
	GENERATED_BODY()

	/** Its way through, on the floor, and the way through it out of the hall, level. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Facing = FVector::ForwardVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Width = 0.0f;

	/** Its hall's lot, its identity as text. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Lot;
};

/** A station of a city's rail lines (UDreamCityQuerySubsystem::Stations; Transit.md): where it is, its halls, its ways out, its
 *  gates. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityStationInfo
{
	GENERATED_BODY()

	/** Its identity as text, its name in the .dct and what it is called. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Id;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Name;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Title;

	/** Its line's name. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Line;

	/** Its middle on its line, at the top of the deck, and the way the line runs there, level. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Along = FVector::ForwardVector;

	/** The region it opens with: where its first way out lands, else its first gate stands, else its middle. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Region;

	/** The lots of its halls, their identities as text. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FString> HallLots;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FDreamCityStationExitInfo> Exits;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FDreamCityStationGateInfo> Gates;

	FDreamCityId StationId;

	/** Its city. */
	TWeakObjectPtr<const UDreamCityData> Data;
};

/** A point a city marks with a tag (FDreamCityPoint; UDreamCityQuerySubsystem::PointsTagged): a speaker, a screen, an ad. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityMarkedPoint
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	/** The way it faces, level. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Forward = FVector::ForwardVector;

	/** How wide and high a face it marks is, cm: a screen's, an ad's. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector2D Size = FVector2D::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	TArray<FName> Tags;

	/** The region of the block it is in. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Region;

	/** Its lot's identity as text; a street's has none, its road's instead. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Lot;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FString Road;

	FDreamCityId PointId;
};

/**
 * What a world's cities answer of a place (Query.md): where in a city it is, for a game's debugging, its story and its tools.
 * Reads the baked data alone, so it answers of a place whatever of the city is drawn there; each city's lots and blocks indexed
 * the first time one is asked of (FDreamCityWhereIndex), and again once it is baked again. Any world, the editor's too.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityQuerySubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDreamCityQuerySubsystem* Get(const UObject* Context);

	/** Where in the world's cities Location is: in the first, by the order of its actors, whose blocks or lots take it in; out of
	 *  every city, none. */
	FDreamCityPlaceInfo WhereIs(const FVector& Location);

	/** Where in City Location is. */
	FDreamCityPlaceInfo WhereIs(const UDreamCityData& City, const FVector& Location);

	/** City's index of where its lots and blocks are, built now if it is not, or was of an earlier bake. Game thread. */
	const FDreamCityWhereIndex& IndexOf(const UDreamCityData& City);

	/** The anchor named Id in the world's cities, the first by the order of their actors, and its city; null where none has it. */
	const FDreamCityAnchor* FindAnchor(FName Id, const UDreamCityData** OutCity = nullptr) const;

	/** Every anchor of the world's cities with Tag among its tags, in the order of the cities' actors and then of their names. */
	TArray<FDreamCityAnchor> AnchorsTagged(FName Tag) const;

	/** The world's city whose blocks or lots take Location in, the first by the order of their actors; else the first city; null
	 *  in a world of none. */
	const UDreamCityData* CityAt(const FVector& Location);

	/**
	 * How far To is from From on foot, cm, over the walk graph of the city From is in (FDreamCityWalkField): the whole city's,
	 * loaded or not; through no blockade the world's regions keep closed (UDreamCityZonesSubsystem) where bHonourBlockades. Under
	 * 0 where it cannot be walked: either is too far off every way open to it, or no way joins them.
	 */
	double WalkDistance(const FVector& From, const FVector& To, bool bHonourBlockades = true);

	/** How far the anchor named To is from the one named From on foot (WalkDistance); under 0 where either is none. */
	double AnchorWalkDistance(FName From, FName To, bool bHonourBlockades = true);

	/** How long the way from From to To over the world's navigation mesh is, cm, by its default filter: only of what is loaded and
	 *  built. Under 0 where there is none. */
	double NavPathLength(const FVector& From, const FVector& To) const;

	/** The edges of City's walk graph the blockades its world's regions close now cross; empty where they close none. Kept until
	 *  the regions change or the city is baked again. */
	const TBitArray<>& ShutNow(const UDreamCityData& City);

	/** Every station of the world's cities, by the order of their actors and then as each city lists them. */
	TArray<FDreamCityStationInfo> Stations() const;

	/**
	 * The station whose way out to the street -- else a gate -- is nearest From on foot (WalkDistance), honouring the
	 * blockades; how far, cm, and which way out, its index (INDEX_NONE for a gate). False where none can be walked to.
	 */
	bool NearestStation(const FVector& From, FDreamCityStationInfo& OutStation, double& OutDistance, int32& OutExit);

	/** The points of the world's cities tagged Tag within Radius of Center -- anywhere where Radius is under 0 -- of the regions
	 *  open now only where bOpenOnly; by the order of the cities, then as each lists them. */
	TArray<FDreamCityMarkedPoint> PointsTagged(FName Tag, const FVector& Center, double Radius = -1.0, bool bOpenOnly = false);

	/**
	 * The sweep points of the world's cities (DreamCity::Ways::SweepPointsOf) between Inner and Outer of Center on the ground --
	 * the ring before a sweep closing on it -- that Filter lets through. A game picks among them what its player cannot see.
	 */
	TArray<FDreamCitySweepPoint> SweepPoints(const FVector& Center, double Inner, double Outer, const FDreamCitySweepFilter& Filter);

	/** City's sweep points, made the first time they are asked for and again once it is baked again. */
	const TArray<FDreamCitySweepPoint>& SweepPointsOf(const UDreamCityData& City);

private:
	/** The world's cities, in the order of their actors. */
	TArray<const UDreamCityData*> Cities() const;

	/** Whether Region is open now: every one where the world keeps no regions. */
	bool IsRegionOpenNow(FName Region) const;

	TMap<TObjectKey<UDreamCityData>, TSharedPtr<FDreamCityWhereIndex>> Indexes;

	struct FShutCache
	{
		int32 Revision = INDEX_NONE;
		uint32 Version = 0;
		TBitArray<> Shut;
	};
	TMap<TObjectKey<UDreamCityData>, FShutCache> ShutCaches;

	struct FSweepCache
	{
		int32 Revision = INDEX_NONE;
		TArray<FDreamCitySweepPoint> Points;
	};
	TMap<TObjectKey<UDreamCityData>, FSweepCache> SweepCaches;
};

namespace DreamCity::Debug
{
	/** What DreamCity.Debug.GoTo is asked to go to: a place, X and Y in metres -- Z too where given -- or an anchor by name. */
	struct FGoTo
	{
		TOptional<FVector2D> Place;
		TOptional<double> Height;
		FName Anchor;
	};

	/** Reads DreamCity.Debug.GoTo's arguments: "<X> <Y> [Z]", in metres, commas between them or not, or "<Anchor>". False, and
	 *  why in OutError, where they are neither. */
	DREAMCITYINTERACTION_API bool ParseGoTo(TConstArrayView<FString> Args, FGoTo& Out, FString& OutError);

	/**
	 * Where a pawn HalfHeight tall from its middle to its feet stands at Place in World: on the first ground straight down from
	 * high over it -- from Above, cm, down to Below -- what it would stand on; else on the world's navigation mesh nearest Guess,
	 * Guess's height the ground a city gives the place; else nowhere, the ground not loaded there yet. Ignore is left out.
	 */
	DREAMCITYINTERACTION_API TOptional<FVector> LandingAt(const UWorld& World, const FVector2D& Place, double Guess, double HalfHeight, const AActor* Ignore,
		double Above = 200000.0, double Below = -200000.0);

	/**
	 * Takes Pawn to Place: held still over it while the ground there streams in, then stood on it (LandingAt), its movement given
	 * back; at most MaxSeconds held, then left where it was held, with a warning. Height, where given, is where it stands, in cm:
	 * nothing looked for. Whether it went.
	 */
	DREAMCITYINTERACTION_API bool TeleportPawn(APawn& Pawn, const FVector2D& Place, TOptional<double> Height = {}, double MaxSeconds = 30.0);

	/** Takes Pawn to the anchor named Id of its world's cities: stood where the anchor is, at its height, facing as it does. Whether
	 *  there is such an anchor and it went. */
	DREAMCITYINTERACTION_API bool TeleportPawnToAnchor(APawn& Pawn, FName Id);
}
