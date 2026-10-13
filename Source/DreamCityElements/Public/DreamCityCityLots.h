// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCityCityLots.generated.h"

class UDreamCityData;

// City Lots: a city's lots out of its asset, as the polygons DreamCityLotData.h makes of them -- what Expand Building
// takes. On a partitioned PCG component each partition's graph takes the lots in its own cell, so a city grows cell by
// cell as the world partition streams it, at run time too.

/**
 * The lots of a city's asset whose corners' centre lies in the bounds the graph runs in -- a partition's cell when the
 * component is partitioned, the component's own bounds otherwise -- or every lot, without bounds or when told so. A
 * lot let go of is left out: it has an actor of its own. One Polygon2D data per lot, in the asset's order. Runtime
 * code, so a packaged game can run it.
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class DREAMCITYELEMENTS_API UDreamCityCityLotsSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	//~Begin UPCGSettings interface
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override
	{
		return FName(TEXT("DreamCityLots"));
	}

	virtual FText GetDefaultNodeTitle() const override;
	virtual FText GetNodeTooltipText() const override;

	virtual EPCGSettingsType GetType() const override
	{
		return EPCGSettingsType::Spatial;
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

	/** Only the lots in the bounds the graph runs in; every lot of the city when off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	bool bInBounds = true;

	/** Load the city's asset on the spot rather than wait for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, AdvancedDisplay)
	bool bSynchronousLoad = false;

	static const FName LotsPin;
};

namespace DreamCity
{
	/** The tag City Lots puts on each lot it hands on: which bake of which city's asset the lot is of, so a node that grows
	 *  the lots with the same asset (Expand Building) can tell when the asset was baked again in between. */
	DREAMCITYELEMENTS_API FString RevisionTag(const UDreamCityData& City);

	/** The revision a lot's tags say it is of, and the asset's path; false when they say none. */
	DREAMCITYELEMENTS_API bool RevisionOfTags(const TSet<FString>& Tags, int32& OutRevision, FString& OutCity);

	/** The indices of a city's lots whose corners' centre lies in Bounds -- by X and Y, half-open, so a lot on the line
	 *  between two cells is in one of them, as a city grown at run time counts it -- in the asset's order, the lots let
	 *  go of left out; every such lot when Bounds has no area. */
	DREAMCITYELEMENTS_API TArray<int32> LotsInBounds(const UDreamCityData& City, const FBox& Bounds);
}
