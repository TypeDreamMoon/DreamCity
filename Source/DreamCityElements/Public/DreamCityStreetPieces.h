// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "PCGSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCityStreetPieces.generated.h"

// City Street Pieces: what a city's street profiles placed along its roads -- lamps, trees, bollards, kerbs -- out of its
// asset, as the points Expand Building gives a lot's pieces as, so one Static Mesh Spawner draws both. The bake keeps
// them apart from the lots' pieces (UDreamCityData::StreetPieces), drawn with the streets and never grown again, and so
// does this node: it reads what the bake placed.

/**
 * The street pieces of a city's asset whose origins lie in the bounds the graph runs in -- a partition's cell when the
 * component is partitioned, the component's own bounds otherwise -- or every piece, without bounds or when told so. One
 * point data in all, a point per piece at the transform the bake gave it, with DC/Mesh, DC/Material0 and on, DC/Tint,
 * DC/InstanceId and, as DC/LotId, the road's sub-edge the piece stands on (see UDreamCityExpandBuildingSettings for
 * what they are). Runtime code, so a packaged game can run it.
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class DREAMCITYELEMENTS_API UDreamCityStreetPiecesSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	//~Begin UPCGSettings interface
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override
	{
		return FName(TEXT("DreamCityStreetPieces"));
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

	/** Only the pieces in the bounds the graph runs in; every piece of the city when off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	bool bInBounds = true;

	/** Load the city's asset on the spot rather than wait for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, AdvancedDisplay)
	bool bSynchronousLoad = false;

	static const FName PiecesPin;
};

namespace DreamCity
{
	/** The street pieces of a city whose origins lie in Bounds -- by X and Y, half-open, so a piece on the line between two
	 *  cells is in one of them, as the cells of a bake and a city grown at run time count it -- gathered by mesh and
	 *  materials as the asset keeps them, in its order; every piece when Bounds has no area. */
	DREAMCITYELEMENTS_API TArray<FDreamCityInstanceGroup> StreetPiecesInBounds(const UDreamCityData& City, const FBox& Bounds);
}
