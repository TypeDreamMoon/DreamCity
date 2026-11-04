// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityId.h"
#include "DreamCityKeptStreets.generated.h"

struct FDreamCityFillFrame;
struct FDreamCityFillRoad;
struct FDreamCityPatch;

// The small roads a city's fills laid, kept as they are: a block whose roads are kept is not filled again when the roads
// round it change, its kept roads met to its outline as it now lies instead -- an end that met the outline carried on to it,
// or cut back where it now crosses it -- and what lies inside it left as it was. What a hand kept a city's overrides hold
// (UDreamCityOverrides::KeptStreets); a layout says what its fills laid, for keeping (FDreamCityLayout::Filled).

/** One small road kept. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityKeptStreet
{
	GENERATED_BODY()

	/** The road's identity, as its fill gave it. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Id;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FName Class;

	/** Its centreline in plan, cm. */
	UPROPERTY()
	TArray<FVector2D> Points;

	/** All round something its block holds: its last point runs back to its first. */
	UPROPERTY()
	bool bClosed = false;

	/** The obstacle it runs along, for a street along one; none for any other. */
	UPROPERTY()
	FDreamCityId Along;

	/** Which fill laid it: 0 a block's own, 1 a patch's of a patchwork, 2 a district's Infill in a block its fill closed. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	int32 Pass = 0;

	/** Whether each end met its block's outline when it was kept: such an end is met to it again wherever it now lies. */
	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	bool bStartMet = false;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	bool bEndMet = false;

	/** An end a hand locked stays where it is: where the outline moved off it, it is said rather than met again. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bStartLocked = false;

	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bEndLocked = false;
};

/** A patch of a patchwork kept, as its fill made it. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityKeptPatch
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY()
	FIntPoint Lattice = FIntPoint::ZeroValue;

	UPROPERTY()
	FVector2D Site = FVector2D::ZeroVector;

	UPROPERTY()
	TArray<FVector2D> Polygon;

	UPROPERTY()
	uint64 Seed = 0;
};

/** A block whose small roads are kept, as it lay when they were: its outline along its roads' centrelines. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityKeptArea
{
	GENERATED_BODY()

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	FDreamCityId Block;

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	int32 Pass = 0;

	UPROPERTY()
	TArray<FVector2D> Polygon;

	/** A patchwork's patches, which the blocks it made are filled by. */
	UPROPERTY()
	TArray<FDreamCityKeptPatch> Patches;
};

namespace DreamCity::Kept
{
	/** How much of a block kept areas must hold for it to keep its roads rather than be filled again. */
	constexpr double KeptShare = 0.5;

	/** How near its block's outline an end lies to have met it, cm. */
	constexpr double MetWithin = 100.0;

	/** How far an end that met the outline is carried on to meet it again, at most, cm. */
	constexpr double MostReach = 4000.0;

	/** Shorter than this a piece its block cut off a kept road is left out, cm; a whole road stays however short. */
	constexpr double LeastPiece = 500.0;

	/** Whether the kept areas of a pass hold KeptShare of the block a frame fills. */
	DREAMCITYELEMENTS_API bool IsKept(TConstArrayView<FDreamCityKeptArea> Areas, int32 Pass, const FDreamCityFillFrame& Frame);

	/**
	 * The kept roads of a pass that lie in a frame's block, met to it as it now lies: each cut to the block -- a piece of
	 * one cut in several keeps its identity, the rest H(Edge, its identity, "kept", k) in order along it -- and each end
	 * that met the outline when it was kept, and no longer does, carried on along its last stretch to the outline, else
	 * straight to the nearest point of it, within MostReach. A locked end is left, and so is one with nothing within reach;
	 * both are said (DCT5802, DCT5803). Pieces the block cut shorter than LeastPiece are left out.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityFillRoad> Adapt(TConstArrayView<FDreamCityKeptStreet> Streets, int32 Pass, const FDreamCityFillFrame& Frame,
		TArray<FDreamCityDiagnostic>& OutDiagnostics);

	/** Leaves out the roads a fill laid that run alongside a kept road -- more than a third of their length within Within of
	 *  one -- so a block filled again around a kept road crossing it does not double it. */
	DREAMCITYELEMENTS_API void DropAlongside(TArray<FDreamCityFillRoad>& Filled, TConstArrayView<FDreamCityFillRoad> Kept, double Within);

	/** A road a fill laid, as kept: its ends met or not as they lie on the frame's outline or holes. */
	DREAMCITYELEMENTS_API FDreamCityKeptStreet Keep(const FDreamCityFillRoad& Road, int32 Pass, const FDreamCityFillFrame& Frame);

	/** The patches kept with the areas of a pass whose sites lie in a frame's block. */
	DREAMCITYELEMENTS_API TArray<FDreamCityPatch> PatchesIn(TConstArrayView<FDreamCityKeptArea> Areas, int32 Pass, const FDreamCityFillFrame& Frame);

	/** A patch as kept. */
	DREAMCITYELEMENTS_API FDreamCityKeptPatch KeepPatch(const FDreamCityPatch& Patch);

	/** The kept roads and areas a box in plan holds, gone, for its blocks to be filled again: areas it touches go, and roads
	 *  wholly in it; a road crossing its edge stays, its block filled again round it. Returns how many went. */
	DREAMCITYELEMENTS_API int32 Replan(TArray<FDreamCityKeptStreet>& Streets, TArray<FDreamCityKeptArea>& Areas, const FBox2D& Box);
}
