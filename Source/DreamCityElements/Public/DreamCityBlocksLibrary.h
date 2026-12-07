// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DreamCityBlocksLibrary.generated.h"

class UDreamCityData;

/**
 * A city's blocks asked of by a blueprint (DreamCity::Blocks): which a point is in, which a circle or a polygon overlaps, and
 * what a block is. A block is named by its identity as text (FDreamCityId::ToString), what a snapshot of blocks is taken of
 * (UDreamCityInteractionComponent::CaptureBlocks). Positions are the world's, X and Y, cm.
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityBlocksLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** The block of City that Point is in; false, and Block empty, on a road's centreline or outside the city. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	static bool BlockAt(const UDreamCityData* City, FVector2D Point, FString& Block);

	/** The blocks of City a circle overlaps, by their shapes, sorted by identity. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	static TArray<FString> BlocksWithin(const UDreamCityData* City, FVector2D Center, double Radius);

	/** The blocks of City a polygon -- a ring, either way round -- overlaps, by their shapes, sorted by identity. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	static TArray<FString> BlocksIn(const UDreamCityData* City, const TArray<FVector2D>& Polygon);

	/** Where the block named Block of City has its middle, how large it is, cm^2, and the region it is of; false where City has
	 *  no such block. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	static bool FindBlock(const UDreamCityData* City, const FString& Block, FVector2D& Centroid, double& Area, FName& Region);

	/** The region the block named Block of City is of; None where it is of none, or City has no such block. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	static FName RegionOfBlock(const UDreamCityData* City, const FString& Block);
};
