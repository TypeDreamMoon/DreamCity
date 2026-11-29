// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityId.h"
#include "DreamCityStreetProfiles.h"

class FDreamCityCeilings;
class IDreamCityFields;
struct FDreamCityKitSlot;
struct FDreamCityLayout;
struct FDreamCityRoadClass;

// The city's dressing settled among itself (Docs/City.md, Settling): every piece the profiles, the corners, the stops and
// the open ground laid -- what stands together, the cell of a split it stands in, as one -- placed one by one in an order of
// the whole city's, the earliest stage first, of one stage the larger first, of one size by identity; each where nothing
// kept clear forbids it, clear of what was placed before as its table says, within its limits and caps, or moved along its
// row as far as it may slide to where it is, or in the place of the one piece it takes there, or left out with why. A pure
// function of the dressing, the layout and the table, whatever the threads: what one piece keeps or loses turns only on what
// stands near it.

/** Why a piece was left out. */
enum class EDreamCitySettleReason : uint8
{
	/** It stands on ground a zone keeps clear. */
	Zone,
	/** It reaches what is over the street (DreamCityCeilings.h). */
	Overhead,
	/** It stands too near a piece placed before it. */
	Apart,
	/** Its limit has as many as it allows where it stands. */
	Limit,
	/** A cap has as many of its classes on that stretch of the street. */
	Cap,
	/** It is an occupant's and stands off the ground its occupant holds. */
	Territory,
	/** A piece placed after it, finding no room along its row, took its place (Takes). */
	Taken,
};

/** One piece left out. */
struct DREAMCITYELEMENTS_API FDreamCitySettleLeft
{
	/** The least identity of what stands together in it, and where the first of them stands. */
	FDreamCityId Id;
	FVector At = FVector::ZeroVector;

	EDreamCityDressingSource Source = EDreamCityDressingSource::Street;
	EDreamCitySettleReason Reason = EDreamCitySettleReason::Zone;

	/** When it was placed. */
	EDreamCitySettleStage Stage = EDreamCitySettleStage::Filler;

	/** The zone's, the limit's or the cap's name; for Apart, the first class of the piece it stood too near; for Taken, of
	 *  the piece that took its place. */
	FName What;

	/** Apart: the piece it stood too near; Taken: the piece that took its place. */
	FDreamCityId Other;

	TArray<FName> Tags;
};

/** One of a building's pieces to carry left out where it stood in the street's dressing (DreamCity::SettleCarried). */
struct FDreamCitySettleCarried
{
	/** The lot the building is of, the piece's instance identity, and where it stood. */
	FDreamCityId Lot;
	FDreamCityId Id;
	FVector At = FVector::ZeroVector;

	/** The piece of dressing it stood in, by its instance identity, and its slot; or, bDoor, the door or the entry point it
	 *  stood in the way of, and its tag. */
	FDreamCityId Other;
	FName OtherSlot;
	bool bDoor = false;
};

/** The ground an occupant holds, as it is settled: what occupy held, less the walks, the ways out and what was held before. */
struct FDreamCitySettleTerritory
{
	FDreamCityId Owner;
	EDreamCityDressingSource Source = EDreamCityDressingSource::Street;

	/** Its outlines in plan, world space, none holed; none where nothing of it is left. */
	TArray<TArray<FVector2D>> Ground;
};

/** What settling did. */
struct DREAMCITYELEMENTS_API FDreamCitySettleReport
{
	/** The table, or none for the built-in one. */
	FName Table;

	/** The pieces there were; of them those kept where they were laid, those moved, and those left out, in the order they
	 *  were placed in. */
	int32 Pieces = 0;
	int32 Kept = 0;
	int32 Moved = 0;
	TArray<FDreamCitySettleLeft> Left;

	/** The anchors that stand where a zone that keeps them keeps ground clear, kept there all the same: what is said of each
	 *  as of a piece left out, What the zone. */
	TArray<FDreamCitySettleLeft> InZone;

	/** Each occupant's ground as it was settled, in the order it was held. */
	TArray<FDreamCitySettleTerritory> Territories;

	/** The buildings' pieces to carry left out where they stood in the dressing as it was settled, building by building in
	 *  the order of the lots, each's in the order it laid them (DreamCity::SettleCarried). */
	TArray<FDreamCitySettleCarried> Carried;

	double Seconds = 0;

	int32 LeftFor(EDreamCitySettleReason Reason) const;

	/** One line: how many kept, moved and left out, and why -- of those left out of a zone, how many anchors -- and how many
	 *  anchors stand in a zone. */
	FString Summary() const;
};

/** What the dressing is settled by. */
struct FDreamCitySettleInputs
{
	/**
	 * The city's table; none for the built-in one, None: no classes, no pieces kept apart, only the driveways and the stops
	 * kept clear of the streets' dressing and what is over the streets clear of all of it but the open ground's, each piece
	 * measured by its slot's box and each point where it is, as the dressing always was. A piece tagged decal is a decal
	 * under it, and stands wherever it was laid.
	 */
	const FDreamCitySettleRules* Rules = nullptr;
	FName Table;

	/** What is over the streets; none for nothing. Not owned. */
	const FDreamCityCeilings* Ceilings = nullptr;

	/** The city's fields, for a Painted zone. Not owned. */
	const IDreamCityFields* Fields = nullptr;

	/** The road classes, for the corners a Corner or a Sight zone keeps clear. */
	TConstArrayView<FDreamCityRoadClass> Classes;

	bool bKeepRight = true;
};

namespace DreamCity
{
	/** What a slot or a mark is tagged that settles as a decal under the built-in table. */
	inline const FName DecalTag = TEXT("decal");

	/** How far a piece is moved at a time as it slides, cm. */
	inline constexpr double SettleStep = 10.0;

	/** How far a piece looks for the lot -- its block and district -- it stands by, cm. */
	inline constexpr double SettleLotReach = 2000.0;

	/** How far from a door or an entry a building marked a piece to carry it laid keeps, in plan, cm (SettleCarried). */
	inline constexpr double SettleDoorClear = 150.0;

	/** How far a piece may reach into the ground a zone keeps clear, or into a walk, and only touch it, cm: what reaches no
	 *  farther, across or along, takes none of it -- a piece flush with a zone's edge, a walk ending where a bench begins. */
	inline constexpr double SettleTouch = 1.0;

	/**
	 * The dressing settled (above): what is left out taken out of it, with what was said for settling it and where it stood
	 * before it was bent, and what moved moved, its place before it was bent with it. SlotOf gives each piece's slot, by the
	 * profile that laid it.
	 */
	DREAMCITYELEMENTS_API FDreamCitySettleReport Settle(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, const FDreamCitySettleInputs& Inputs,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf);

	/**
	 * Of what the buildings laid, each piece to carry (its slot's carry { ... }) that stands in a piece of the dressing as it
	 * was settled -- their boxes meeting in plan, farther than SettleTouch, and from bottom to top -- or within SettleDoorClear
	 * of a door or an entry any of the buildings marked, left out of its building, with what its rule said for settling it, and
	 * said in Report.Carried: a building's grammar and the street's lay what they lay apart, the buildings' first, and a
	 * carton by a shop's front sees no bike the street stands there, nor a building's rule every door another rule marks. A
	 * piece's base is the face of its box square to whichever of its scope's axes stands up. The dressing keeps all of it; a
	 * decal, and a piece that takes no ground, keeps nothing out. Lots are the buildings' lots, one each, by index;
	 * BuildingSlotOf gives a building's piece's slot, by the building's index, SlotOf a piece of dressing's, by its profile.
	 * How many were left out.
	 */
	DREAMCITYELEMENTS_API int32 SettleCarried(TArray<FDreamCityGrammarOutput>& Buildings, TConstArrayView<FDreamCityId> Lots, TConstArrayView<FDreamCityDressedStreet> Streets,
		TFunctionRef<const FDreamCityKitSlot*(int32 Building, FName Slot)> BuildingSlotOf, TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf,
		FDreamCitySettleReport& Report);

	/** The ground a zone of a table keeps clear in plan, each piece of it a ring; none for Painted, which a field paints. */
	DREAMCITYELEMENTS_API TArray<TArray<FVector2D>> SettleZoneGround(const FDreamCityLayout& Layout, TConstArrayView<FDreamCityDressedStreet> Streets,
		const FDreamCitySettleZoneRule& Zone, const FDreamCitySettleInputs& Inputs);

	/** Whether a piece of Footprint -- a convex ring either way round, or a point -- stands on the ground Ring keeps clear, as
	 *  every zone judges a piece: reaches into it farther than SettleTouch. */
	DREAMCITYELEMENTS_API bool SettleStandsIn(TConstArrayView<FVector2D> Ring, TConstArrayView<FVector2D> Footprint);

	/** How much of a walk's cross-section from A to B a piece of Footprint takes, cm, as the walks are checked: none where it
	 *  reaches no farther than SettleTouch into it, across it or along it. */
	DREAMCITYELEMENTS_API double SettleWalkTaken(const FVector2D& A, const FVector2D& B, TConstArrayView<FVector2D> Footprint);
}
