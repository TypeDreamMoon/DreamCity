// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityOverrides.generated.h"

// What hands changed in a city, kept by identity so it survives the city being compiled again: a lot's grammar, its
// lot.* values, the lot let go of altogether or claimed for a building made by hand; a piece moved in its own frame, given another mesh, or hidden; a
// station moved along its line. The layout itself is never overridden. An override whose identity a compile no longer makes is reported, not dropped --
// or, where its anchor says where it stood and a lot or a piece like it now stands there, it follows that one.

struct FDreamCityLot;
struct FDreamCityGrammarInstance;
struct FDreamCityGrammarOutput;

/** Where an override's lot or piece stood when the city last made it, to be found again by place once its identity is gone:
 *  a fill's roads laid with other parameters cut the same land into lots of other identities. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityOverrideAnchor
{
	GENERATED_BODY()

	/** Known: written when a bake finds the lot or piece. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	bool bSet = false;

	/** A lot's footprint's centroid at its ground; a piece's origin. Cm. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FVector Where = FVector::ZeroVector;

	/** A lot's area, cm2; a piece's largest scale. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	double Size = 0;

	/** A lot's district. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId District;

	/** A piece's kit slot, or the asset it names where it has none. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FName Slot;
};

USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityLotOverride
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Lot;

	/** The grammar to grow it with instead of the one its district draws; none keeps that. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	FName Grammar;

	/** Its footprint as a hand drew it, in plan, cm: the lot keeps its identity, grammar and values and is grown on this
	 *  instead of the outline the city cut, the lots beside it giving way where they overlap it (DreamCityLotReshape.h). A
	 *  plot reshaping the lot keeps it; empty keeps the city's. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	TArray<FVector2D> Outline;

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

	/** Where the lot stood when it was last made. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityOverrideAnchor Anchor;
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

	/** Where the piece stood when it was last made. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityOverrideAnchor Anchor;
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

	/** The small roads kept, and the blocks they were kept with (DreamCityKeptStreets.h): those blocks are not filled again
	 *  when the roads round them change. An older DreamCity kept them; nothing keeps them now, and a city actor's Let Kept
	 *  Small Roads Go lets them go, its roads moved with edits { } from then on. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Small Roads")
	TArray<FDreamCityKeptStreet> KeptStreets;

	UPROPERTY()
	TArray<FDreamCityKeptArea> KeptAreas;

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

namespace DreamCity
{
	/** How far from where an override's lot or piece stood another may stand and be taken for it, cm: 8 m for a lot,
	 *  2 m for a piece. */
	inline constexpr double LotAnchorReach = 800.0;
	inline constexpr double PieceAnchorReach = 200.0;

	/** Where a lot stands, for an anchor: its footprint's centroid at its ground, its area, its district. */
	DREAMCITYELEMENTS_API FDreamCityOverrideAnchor AnchorOf(const FDreamCityLot& Lot);

	/** Where a piece stands, for an anchor: its origin, its largest scale, its slot. */
	DREAMCITYELEMENTS_API FDreamCityOverrideAnchor AnchorOf(const FDreamCityGrammarInstance& Piece);

	/** Whether two anchors say the same, near enough that the one need not be written over with the other: within a
	 *  metre, the size within 1%, of the same district and slot. */
	DREAMCITYELEMENTS_API bool SameAnchor(const FDreamCityOverrideAnchor& A, const FDreamCityOverrideAnchor& B);

	/**
	 * The lots the overrides of lots Lots no longer holds follow, old identity to new: for each such override with an anchor,
	 * in the order of their identities, the lot nearest where it stood -- of its district, its centroid within
	 * LotAnchorReach, its area between half and twice -- that no override of its own identity holds and none followed before.
	 */
	DREAMCITYELEMENTS_API TMap<FDreamCityId, FDreamCityId> FollowLots(const UDreamCityOverrides& Overrides, TConstArrayView<FDreamCityLot> Lots);

	/**
	 * The same for pieces, Buildings one per lot: the piece nearest where it stood -- of its slot, its origin within
	 * PieceAnchorReach, its largest scale between half and twice -- that no override of its own identity holds; on the lot
	 * it stood on where that lot is still made, or on the lot that lot's override follows (LotsFollowed), else on any.
	 */
	DREAMCITYELEMENTS_API TMap<FDreamCityId, FDreamCityId> FollowPieces(const UDreamCityOverrides& Overrides, TConstArrayView<FDreamCityLot> Lots,
		TConstArrayView<FDreamCityGrammarOutput> Buildings, const TMap<FDreamCityId, FDreamCityId>& LotsFollowed);
}
