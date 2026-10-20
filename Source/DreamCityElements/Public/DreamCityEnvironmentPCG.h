// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCityEnvironmentPCG.generated.h"

class UDreamCityData;

// City Environment: what a city is to the points of a PCG graph that scatters what grows round it -- trees, grass, rocks.
// Each point is told how built the city has the place it stands, how far it is from what the city built and from the
// city's edge, and how high the city's ground is there (DreamCityEnvironment.h); and those on what is built, or too near it,
// go, those near it thin out, and those on the city's ground stand on it, as it is asked.

/**
 * Points in, points out, each given the city's environment where it stands as the attributes CityOccupancy, CityDistance
 * (from what is built, cm), CityEdgeDistance (from the city's edge, cm, negative inside) and CityGroundHeight (cm, 0
 * where the city draws none). Runtime code, so a packaged game can run it.
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class DREAMCITYELEMENTS_API UDreamCityEnvironmentSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	//~Begin UPCGSettings interface
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override
	{
		return FName(TEXT("DreamCityEnvironment"));
	}

	virtual FText GetDefaultNodeTitle() const override;
	virtual FText GetNodeTooltipText() const override;

	virtual EPCGSettingsType GetType() const override
	{
		return EPCGSettingsType::PointOps;
	}
#endif

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override;
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override;
	virtual FPCGElementPtr CreateElement() const override;
	//~End UPCGSettings interface

public:
	/** The city's asset. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	TSoftObjectPtr<UDreamCityData> City;

	/** A point where the city has built more than BuiltShare of the place goes: on its roads, its lots, its plazas. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	bool bRemoveOnBuilt = true;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable, ClampMin = "0", ClampMax = "1", EditCondition = "bRemoveOnBuilt"))
	float BuiltShare = 0.5f;

	/** A point nearer what the city built than this goes, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable, Units = "cm", ClampMin = "0"))
	float Clearance = 0.0f;

	/** Beyond Clearance, over this much more, a point's density rises from nothing to its own: what grows thins out towards
	 *  the city. 0 for none, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable, Units = "cm", ClampMin = "0"))
	float ThinOut = 0.0f;

	/** A point where the city draws ground stands on it: in its parks, on its verges. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	bool bOnCityGround = false;

	/** Load the city's asset on the spot rather than wait for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, AdvancedDisplay)
	bool bSynchronousLoad = false;

	/** The attributes each point is given. */
	static const FName OccupancyAttribute;
	static const FName DistanceAttribute;
	static const FName EdgeDistanceAttribute;
	static const FName GroundHeightAttribute;
};
