// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCitySkybridges.generated.h"

struct FDreamCityPoint;
struct FDreamCityTraffic;
struct FDreamCitySkybridgeDefinition;
struct FDreamCityDiagnostic;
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

	/** The street profile its floor is dressed with, none for bare (DreamCity::DressSkybridges). */
	FName Profile;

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

	/** The street profile its floor is dressed with; none for bare. */
	UPROPERTY()
	FName Profile;
};

/** Two lots facing each other across a street, where something joining them over it would stand. */
struct FDreamCityLotsAcross
{
	/** The two lots, by index into the layout's, the lesser identity first. */
	int32 First = INDEX_NONE;
	int32 Second = INDEX_NONE;

	/** The street between them, by sub-edge; how far along its centreline the middle between them lies, and its height
	 *  there. */
	int32 Road = INDEX_NONE;
	double Station = 0.0;
	double RoadZ = 0.0;

	/** How far their fronts overlap along the street; the middle of the overlap on each front's line, and each front's way
	 *  out of its lot. */
	double Overlap = 0.0;
	FVector2D OnFirst = FVector2D::ZeroVector;
	FVector2D OnSecond = FVector2D::ZeroVector;
	FVector2D FirstOut = FVector2D::ZeroVector;
	FVector2D SecondOut = FVector2D::ZeroVector;
};

namespace DreamCity
{
	/**
	 * Every pair of lots facing each other across a street on the ground that cars use: lots that front a street and have a
	 * height, both asked -- WidthOf says how wide what would join a lot is, 0 for one that asks for nothing -- their fronts
	 * facing each other within 20 degrees, 4 m to 60 m apart, overlapping along the street by the wider of their widths and
	 * a metre either side; for a pair of lots, the fronts that overlap most. By street, then along it.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityLotsAcross> LotsAcross(const FDreamCityLayout& Layout, TFunctionRef<double(const FDreamCityLot&)> WidthOf);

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
	 * The bridges the layout's lots ask for, as RulesOf says each lot's district bridges them (null for none): each pair of
	 * lots across a street from each other (LotsAcross), both bridged by their districts, as wide as their bridges.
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

	/**
	 * The bridges drawn by hand: each between the lot that holds its From and the one that holds its To, two lots built on,
	 * straight from the one to the other -- from where the line between its ends leaves the first lot to where it reaches the
	 * second, and on into each by the setback of the edge it crosses and SkybridgeEmbed -- at its Floor over the higher lot's
	 * base, as wide as it says; H(Lot, "skybridge", name), over the street it crosses where it crosses one. One whose ends lie
	 * in no lot built on, or in one lot, or in two that touch where it would cross, or whose floor would leave either building
	 * less than SkybridgeAbove over its roof, is left out, and said (DCT5305).
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCitySkybridge> PlaceDrawnSkybridges(const FDreamCityLayout& Layout, TConstArrayView<FDreamCitySkybridgeDefinition> Drawn,
		TArray<FDreamCityDiagnostic>& OutDiagnostics);

	/** Walks the bridges: across each, from its end at the one building to its end at the other along the middle of its floor,
	 *  a way on foot of the kind Bridge, H(Lane, bridge, "walk"), its two ends walk nodes of their own -- what people cross
	 *  by, from a door at one end to the door at the other. */
	DREAMCITYELEMENTS_API void WalkSkybridges(FDreamCityTraffic& Traffic, TConstArrayView<FDreamCitySkybridge> Bridges);

	/** The doors the bridges come to, into Out: at each end of each, at the middle of its floor, into the building there and
	 *  of its lot, H(Instance, scope "door[0]" or "door[1]" of the bridge). */
	DREAMCITYELEMENTS_API void SkybridgeDoors(TConstArrayView<FDreamCitySkybridge> Bridges, TArray<FDreamCityPoint>& Out);
}
