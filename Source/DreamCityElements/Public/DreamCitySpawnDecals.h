// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "PCGSettings.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCitySpawnDecals.generated.h"

class AActor;

// Spawn Decals: draws dynamic meshes of decals -- a city's paint, City Surfaces' Decals -- as the bake and a city's preview
// draw them, which Spawn Dynamic Mesh cannot: its components cast shadows and traced rays meet them.

/**
 * For each dynamic mesh it is given, a dynamic mesh component on the target actor drawn as a decal is
 * (DreamCityDrawing::DrawAsDecals): nothing collides with it, it casts no shadow, and neither traced rays nor distance
 * fields know it is there -- the paint lies a centimetre over the carriageway, and the sun's traced rays, meeting it on
 * their way up from the carriageway under it, would shade the carriageway, and the paint with it. Its materials are the
 * data's, its tags the data's with the PCG component's; the PCG component keeps it, and takes it away when it generates
 * again or cleans up. What it is given it gives on. Runtime code, so a packaged game can run it.
 */
UCLASS(BlueprintType, ClassGroup = (Procedural))
class DREAMCITYELEMENTS_API UDreamCitySpawnDecalsSettings : public UPCGSettings
{
	GENERATED_BODY()

public:
	//~Begin UPCGSettings interface
#if WITH_EDITOR
	virtual FName GetDefaultNodeName() const override
	{
		return FName(TEXT("DreamCitySpawnDecals"));
	}

	virtual FText GetDefaultNodeTitle() const override;
	virtual FText GetNodeTooltipText() const override;

	virtual EPCGSettingsType GetType() const override
	{
		return EPCGSettingsType::Spawner;
	}
#endif

protected:
	virtual TArray<FPCGPinProperties> InputPinProperties() const override;
	virtual TArray<FPCGPinProperties> OutputPinProperties() const override;
	virtual FPCGElementPtr CreateElement() const override;
	//~End UPCGSettings interface

public:
	/** The actor to draw on: the one the graph runs for when none is given. */
	UPROPERTY(BlueprintReadWrite, Category = Settings, meta = (PCG_Overridable))
	TSoftObjectPtr<AActor> TargetActor;
};
