// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCityExpandBuilding.generated.h"

class UDreamCityData;

// Expand Building: lots in, as the polygons DreamCityLotData.h makes of them, and each lot's kit pieces out, as points,
// grown from the grammars and kits a city's asset keeps (UDreamCityData::Expansion) exactly as the bake grew them; and the
// polygons their grammars made -- a poly(), a roof, a tiling's cut edge -- as one dynamic mesh, gathered as the bake
// gathers them. It is runtime code, so a packaged game can run it in a graph.

namespace DreamCity::PieceAttributes
{
	/** The mesh as a loader takes it, a static mesh spawner's mesh by attribute: a piece with no mesh names the engine's
	 *  unit cube (DreamCity::BoxMesh), stretched to its slot's box as the bake draws it. */
	inline const FName Mesh = TEXT("DC/Mesh");

	/** H(Instance, scope): what hands change the piece by. */
	inline const FName InstanceId = TEXT("DC/InstanceId");

	inline const FName LotId = TEXT("DC/LotId");

	/** A material slot's material as a loader takes it, for a static mesh spawner's material overrides by attribute:
	 *  DC/Material0, DC/Material1 and on, at least MinimumMaterialAttributes of them and as many as a lot's pieces have;
	 *  none keeps the mesh's own. */
	inline FName MaterialAttribute(const int32 Slot)
	{
		return FName(*FString::Printf(TEXT("DC/Material%d"), Slot));
	}

	/** Expand Building always writes this many material attributes, so a spawner set to them finds every one. */
	inline constexpr int32 MinimumMaterialAttributes = 4;

	/** The piece's tint, linear RGB, white when its rule gives none: what a spawner's instance data packer by attribute
	 *  hands a material as the instance's custom data 0 to 2. */
	inline const FName Tint = TEXT("DC/Tint");

	/** The piece's grime, 0 to 1, and how high its origin stands over its ground, cm: packed after the tint, the instance's
	 *  custom data 3 and 4, which the plugin's surfaces darken its foot by (Kits.md, Grime). */
	inline const FName Grime = TEXT("DC/Grime");
	inline const FName Rise = TEXT("DC/Rise");

	/** A window's light (Kits.md, Lit windows): what its part of its building is for and its randoms, packed after the grime and
	 *  rise as the instance's custom data 5 to 7; zero for a piece that is no window. */
	inline const FName Light = TEXT("DC/Light");

	/** When the piece is drawn: 0 always, 1 by day alone, 2 by night alone (EDreamCityShown); a spawner shows what the time
	 *  of day shows. It is no custom data: the spawner draws it apart. */
	inline const FName Shown = TEXT("DC/Shown");
}

/**
 * Grows each lot it is given into its kit pieces: one point data per lot, in the order the lots come, each with the
 * lot's tags, a point per piece placed where the bake placed it -- turned into its scope's axes, a box where its slot
 * has no mesh, hidden, moved or given another mesh by hand. A lot let go of grows nothing: it has an actor of its own.
 *
 * Lots are grown one at a time and the element hands control back whenever its time is up, so PCG's frame budget
 * reaches between them; one lot is the smallest step.
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class DREAMCITYELEMENTS_API UDreamCityExpandBuildingSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	//~Begin UPCGSettings interface
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override
	{
		return FName(TEXT("DreamCityExpandBuilding"));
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
	/** The city's asset: its grammars, kits and overrides, as baked. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	TSoftObjectPtr<UDreamCityData> City;

	/** Load the city's asset on the spot rather than wait for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = Settings, AdvancedDisplay)
	bool bSynchronousLoad = false;

	static const FName LotsPin;
	static const FName PiecesPin;

	/** The polygons the lots' grammars made, as one dynamic mesh: a section per material, as the bake draws them. */
	static const FName PolygonsPin;
};
