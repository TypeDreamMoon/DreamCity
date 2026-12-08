// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityQuerySubsystem.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "DreamCityQueryLibrary.generated.h"

/** What a game's Blueprints -- its debug panel, its story -- ask of its cities (Query.md): UDreamCityQuerySubsystem's answers. */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityQueryLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Where in the world's cities Location is: its city, district, block, lot and address. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static FDreamCityPlaceInfo WhereIs(const UObject* WorldContext, FVector Location);

	/** Where the first player's pawn stands -- at its feet. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static FDreamCityPlaceInfo WhereAmI(const UObject* WorldContext);

	/** The place as WhereAmI says it, a line each. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query")
	static FString PlaceToString(const FDreamCityPlaceInfo& Place);

	/** Takes the first player's pawn to Place, X and Y in metres, onto the ground there once it is loaded
	 *  (DreamCity.Debug.GoTo). Whether it goes. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static bool TeleportTo(const UObject* WorldContext, FVector2D Place);

	/** Where the anchor named Id of the world's cities stands and which way it faces (City.md, Anchors). Whether there is one. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static bool AnchorTransform(const UObject* WorldContext, FName Id, FTransform& Transform);

	/** Every anchor of the world's cities with Tag among its tags. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static TArray<FDreamCityAnchor> AnchorsTagged(const UObject* WorldContext, FName Tag);

	/** Takes the first player's pawn to the anchor named Id: stood where it is, facing as it does (DreamCity.Debug.GoTo <Id>).
	 *  Whether there is one and it went. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static bool TeleportToAnchor(const UObject* WorldContext, FName Id);

	/** How far To is from From on foot, cm, over the city's walk graph -- loaded or not -- through no blockade closed now where
	 *  bHonourBlockades; under 0 where it cannot be walked. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static float WalkDistance(const UObject* WorldContext, FVector From, FVector To, bool bHonourBlockades = true);

	/** How far the anchor named To is from the one named From on foot, cm; under 0 where it cannot be walked or either is none. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static float AnchorWalkDistance(const UObject* WorldContext, FName From, FName To, bool bHonourBlockades = true);

	/** How long the way from From to To over the navigation mesh is, cm, of what is loaded; under 0 where there is none. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static float NavPathLength(const UObject* WorldContext, FVector From, FVector To);

	/** Every station of the world's cities: where it is, its halls, its ways out to the street and its gates. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static TArray<FDreamCityStationInfo> Stations(const UObject* WorldContext);

	/** The station nearest From on foot, through no blockade closed now: how far, cm, and its way out (-1, a gate). Whether
	 *  one can be walked to. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static bool NearestStation(const UObject* WorldContext, FVector From, FDreamCityStationInfo& Station, float& Distance, int32& Exit);

	/** The points the world's cities tag Tag -- "speaker", "screen", "ad" -- within Radius of Center, anywhere where it is under
	 *  0; of the regions open now only where bOpenOnly. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static TArray<FDreamCityMarkedPoint> PointsTagged(const UObject* WorldContext, FName Tag, FVector Center, float Radius = -1.0f, bool bOpenOnly = false);

	/** The places along the streets between Inner and Outer of Center that Filter lets through: where to bring enemies on from
	 *  as a sweep closes on Center. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Query", meta = (WorldContext = "WorldContext"))
	static TArray<FDreamCitySweepPoint> SweepPoints(const UObject* WorldContext, FVector Center, float Inner, float Outer, const FDreamCitySweepFilter& Filter);
};
