// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityData.h"
#include "PCGSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCityCitySurfaces.generated.h"

// City Surfaces: a city's streets and ground out of its asset -- every surface the bake drew but its buildings', which a
// graph grows again with Expand Building -- as a dynamic mesh for a Spawn Dynamic Mesh node to draw, and its decals -- the
// streets' paint -- as another for Spawn Decals (DreamCitySpawnDecals.h), so a graph can draw a whole city: these, the lots'
// pieces and polygons, and the street pieces.

/**
 * The surfaces of a city's asset but its buildings' -- carriageways, sidewalks, ground, markings, viaducts, tunnels, what
 * the street profiles made of triangles -- whose triangles' middles lie in the bounds the graph runs in, a partition's cell
 * when the component is partitioned, or every one without bounds or when told so, a section per surface, each in the
 * material the bake drew it in: on Surfaces, one dynamic mesh of what is solid; on Decals, one of the surfaces whose
 * material is a decal -- the streets' paint -- for Spawn Decals to draw as the bake and the preview draw them, out of
 * shadows and traced rays. Paint on Decals that leads nowhere is said, as nothing draws it. Runtime code, so a packaged
 * game can run it.
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class DREAMCITYELEMENTS_API UDreamCitySurfacesSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	//~Begin UPCGSettings interface
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override
	{
		return FName(TEXT("DreamCitySurfaces"));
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

	/** Only the triangles in the bounds the graph runs in; every one of the city when off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	bool bInBounds = true;

	/** Load the city's asset on the spot rather than wait for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, AdvancedDisplay)
	bool bSynchronousLoad = false;

	static const FName SurfacesPin;
	static const FName DecalsPin;
};

namespace DreamCity
{
	/**
	 * Of Surfaces, those not of a kind Leave says, each with only its triangles whose middles lie in Bounds -- by X and Y,
	 * half-open, as the cells of a bake and of a city grown at run time count them -- and the vertices they use, in the order
	 * they first use them, with what each keeps; every triangle when Bounds has no area. A surface left with no triangle goes.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCitySurfaceMesh> SurfacesInBounds(TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FBox& Bounds,
		TFunctionRef<bool(EDreamCitySurfaceKind)> Leave);
}
