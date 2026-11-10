// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "DreamCityTestPopulation.generated.h"

class UAnimSequence;
class UPhysicsAsset;
class USkeletalMesh;
class UStaticMesh;

/** A variant of a population as DreamVEd makes one, by the names DreamCity reads (DreamCityPopulation.h), for the tests:
 *  DreamCity depends on no other tool's types. */
USTRUCT()
struct FDreamCityTestPopulationVariant
{
	GENERATED_BODY()

	UPROPERTY()
	FName Id;

	UPROPERTY()
	TSoftObjectPtr<USkeletalMesh> SkeletalMesh;

	UPROPERTY()
	TSoftObjectPtr<UStaticMesh> FarMesh;

	UPROPERTY()
	float Weight = 1.0f;

	UPROPERTY()
	TArray<FName> Tags;

	UPROPERTY()
	TArray<FName> OverBudgetPlatforms;
};

/** A population as DreamVEd makes one, for the tests. */
UCLASS()
class UDreamCityTestPopulation : public UPrimaryDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY()
	TArray<FDreamCityTestPopulationVariant> Variants;

	UPROPERTY()
	TSoftObjectPtr<UPhysicsAsset> PhysicsAsset;

	UPROPERTY()
	TSoftObjectPtr<UAnimSequence> WalkAnimation;

	UPROPERTY()
	TSoftObjectPtr<UAnimSequence> IdleAnimation;
};
