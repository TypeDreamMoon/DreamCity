// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityOverrides.generated.h"

// What hands changed in a city, kept by identity so it survives the city being compiled again: a lot's grammar, its
// lot.* values, the lot let go of altogether or claimed for a building made by hand; a piece moved in its own frame, given another mesh, or hidden; a
// station moved along its line. The layout itself is never overridden. An override whose identity a compile no longer makes is reported, not dropped.

USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityLotOverride
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Lot;

	/** The grammar to grow it with instead of the one its district draws; none keeps that. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	FName Grammar;

	/** lot.* values set by hand over the ones zoning gives, cm and plain numbers: "height". */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	TMap<FName, double> Values;

	/** Let go of: the city grows it once more into a lot actor of its own, for hands to change, and never again. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bDetached = false;

	/** Claimed for a building made by hand: the lot stays where generation put it, but the city grows nothing on it and the
	 *  lots beside it build their own walls. Given back to the generator by clearing it. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bClaimed = false;
};

USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityInstanceOverride
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Instance;

	/** The lot the piece stood on when it was overridden: once the piece is gone, whether its lot went with it. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Lot;

	/** Applied first, in the piece's own frame: wherever the grammar puts it, it is moved by this. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	FTransform Offset = FTransform::Identity;

	/** A mesh instead of the kit's; empty keeps the kit's. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	FString Mesh;

	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bHidden = false;
};

/** A station moved by hand along its line. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityStationOverride
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Station;

	/** Where its middle stands, as a share of its line's length from its start: wherever the line is drawn, it stands that
	 *  far along it. */
	UPROPERTY(EditAnywhere, Category = "Dream City", meta = (ClampMin = "0", ClampMax = "1"))
	float Share = 0.0f;
};

UCLASS(BlueprintType)
class DREAMCITYELEMENTS_API UDreamCityOverrides : public UObject
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, Category = "Dream City")
	TArray<FDreamCityLotOverride> Lots;

	UPROPERTY(EditAnywhere, Category = "Dream City")
	TArray<FDreamCityInstanceOverride> Instances;

	UPROPERTY(EditAnywhere, Category = "Dream City")
	TArray<FDreamCityStationOverride> Stations;

	const FDreamCityStationOverride* FindStation(const FDreamCityId& Station) const;
	FDreamCityStationOverride& FindOrAddStation(const FDreamCityId& Station);

	const FDreamCityLotOverride* FindLot(const FDreamCityId& Lot) const;
	const FDreamCityInstanceOverride* FindInstance(const FDreamCityId& Instance) const;
	FDreamCityLotOverride& FindOrAddLot(const FDreamCityId& Lot);
	/** Lot, when given, is kept as the lot the piece stands on. */
	FDreamCityInstanceOverride& FindOrAddInstance(const FDreamCityId& Instance, const FDreamCityId& Lot = FDreamCityId());

	/** By identity, for applying them to a whole city at once. */
	TMap<FDreamCityId, const FDreamCityLotOverride*> LotsById() const;
	TMap<FDreamCityId, const FDreamCityInstanceOverride*> InstancesById() const;

#if WITH_EDITOR
	/** An edit that lands, an undo or a redo marks the cities that keep their overrides here, to be made again at the
	 *  end of the frame (DreamCityReevaluation.h); a value still being dragged marks nothing. */
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PostEditUndo() override;
#endif
};
