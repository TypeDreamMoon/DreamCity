// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCitySkybridges.generated.h"

struct FDreamCityLayout;
struct FDreamCityLot;
struct FDreamCitySurfaceMesh;

// Bridges between the buildings either side of a street, at a floor of theirs: an enclosed walk across, glass to either
// side and over it. A district says whether its lots are bridged -- Skybridges = bridges(...) -- and the city finds the
// pairs: two lots facing each other across one street, both tall enough, their fronts overlapping along it.

/** How a district's lots are bridged across its streets: `Skybridges = bridges(Chance, Floors, FloorHeight, Width,
 *  Spacing)`. */
struct FDreamCitySkybridgeRules
{
	/** The chance a pair of lots facing each other across a street is bridged, each pair drawing its own; 0 for none. */
	double Chance = 0.0;

	/** Which floor the bridge is at, drawn from MinFloor to MaxFloor, counted up from the ground floor, 0; each FloorHeight
	 *  high, cm. */
	int32 MinFloor = 2;
	int32 MaxFloor = 6;
	double FloorHeight = 350.0;

	/** How wide the walk is inside its glass, cm. */
	double Width = 400.0;

	/** How far apart bridges over one street stand at least, cm. */
	double Spacing = 6000.0;

	bool IsSet() const
	{
		return Chance > 0.0;
	}
};

/** One bridge between two buildings across a street. */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCitySkybridge
{
	GENERATED_BODY()

	/** H(Lot, "skybridge", the two lots' identities, the lesser first). */
	UPROPERTY()
	FDreamCityId Id;

	/** The two lots it joins, the lesser identity first. */
	UPROPERTY()
	FDreamCityId FromLot;

	UPROPERTY()
	FDreamCityId ToLot;

	/** The street it crosses: its sub-edge's identity. */
	UPROPERTY()
	FDreamCityId Road;

	/** The middle of its floor at either end, where it meets the building of FromLot and of ToLot, cm. */
	UPROPERTY()
	FVector From = FVector::ZeroVector;

	UPROPERTY()
	FVector To = FVector::ZeroVector;

	/** How wide the walk is inside its glass, cm. */
	UPROPERTY()
	double Width = 400.0;

	/** Its floor above the ground floor of each building, 0 for the ground floor. */
	UPROPERTY()
	int32 Floor = 0;
};

namespace DreamCity
{
	/** A bridge's section, cm: its slab under the floor, its glass from the floor to its roof, and the roof. */
	inline constexpr double SkybridgeSlab = 60.0;
	inline constexpr double SkybridgeHeadroom = 320.0;
	inline constexpr double SkybridgeRoof = 30.0;

	/** How far a bridge's floor stands over the street at least, and how far each building must rise over its roof, cm. */
	inline constexpr double SkybridgeClearance = 500.0;
	inline constexpr double SkybridgeAbove = 100.0;

	/** How far into each lot past its street line, over its street setback, a bridge reaches to meet its building, cm. */
	inline constexpr double SkybridgeEmbed = 50.0;

	/**
	 * The bridges the layout's lots ask for, as RulesOf says each lot's district bridges them (null for none): for each
	 * street on the ground that cars use, each pair of lots fronting it from either side, their fronts facing each other
	 * across it and overlapping along it by the bridge's width and a metre either side, both bridged by their districts.
	 * Each pair draws, from its own stream, whether it is bridged and at which floor -- the one with the lesser identity's
	 * rules -- lowered while either building would not rise SkybridgeAbove over its roof, and skipped where none is left or
	 * its floor stands less than SkybridgeClearance over the street; then, along each street, a bridge nearer than its
	 * Spacing to one kept before it is left out. Each runs straight across the street at the middle of the overlap, from
	 * one building's street line to the other's and on into each by its street setback and SkybridgeEmbed. By street, then
	 * along it. A pure function of its inputs.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCitySkybridge> PlaceSkybridges(const FDreamCityLayout& Layout, TFunctionRef<const FDreamCitySkybridgeRules*(const FDreamCityLot&)> RulesOf);

	/** Draws the bridges: each one's slab -- its underside and edges -- and its roof into Structure, its floor into Floor,
	 *  and the glass along its sides into Glazing. */
	DREAMCITYELEMENTS_API void BakeSkybridges(TConstArrayView<FDreamCitySkybridge> Bridges, FDreamCitySurfaceMesh& Structure, FDreamCitySurfaceMesh& Floor, FDreamCitySurfaceMesh& Glazing);
}
