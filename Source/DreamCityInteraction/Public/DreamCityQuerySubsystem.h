// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAnchors.h"
#include "DreamCityId.h"
#include "Subsystems/WorldSubsystem.h"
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

private:
	TMap<TObjectKey<UDreamCityData>, TSharedPtr<FDreamCityWhereIndex>> Indexes;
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
