// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityDressedStreet;
struct FDreamCityKitSlot;
struct FDreamCityLayout;

// What is over the streets: the decks of the raised roads and walkways, of their raised junctions and of the raised rail lines
// and their stations' platforms; the decks for people on foot; the bridges between buildings; the roofs of the tunnels; and the
// pieces of buildings over a way or a street. What a profile stands on a street under one of them keeps clear of it -- a lamp, a
// tree, a pole that would reach it is left out, with what stands with it -- and no wire is hung through one.

/** One thing over the streets, as a slab: its plan, its underside -- level, or sloping evenly along a way -- and how deep it
 *  is over that, cm. */
struct DREAMCITYELEMENTS_API FDreamCityCeiling
{
	/** Its plan, a ring either way round, and the box round it. */
	TArray<FVector2D> Ring;
	FBox2D Bounds = FBox2D(ForceInit);

	/** Its underside's height at Origin, and how much it rises for each centimetre along X and along Y. */
	FVector2D Origin = FVector2D::ZeroVector;
	double Underside = 0.0;
	FVector2D Rise = FVector2D::ZeroVector;

	double Depth = 0.0;

	/** A level one over Ring. */
	static FDreamCityCeiling Level(TArray<FVector2D> Ring, double Underside, double Depth);

	/** One over a stretch of a way, from its left and right edges at one row to those at the next, at their heights: its
	 *  underside Offset from the way's middle, sloping as the middle does from the one row to the other. */
	static FDreamCityCeiling Stretch(const FVector& LeftA, const FVector& RightA, const FVector& RightB, const FVector& LeftB, double Offset, double Depth);

	double UndersideAt(const FVector2D& Point) const
	{
		return Underside + FVector2D::DotProduct(Point - Origin, Rise);
	}
};

/** The ceilings over a city's streets, found by where they are. */
class DREAMCITYELEMENTS_API FDreamCityCeilings
{
public:
	FDreamCityCeilings() = default;
	explicit FDreamCityCeilings(TArray<FDreamCityCeiling> InCeilings);

	bool IsEmpty() const
	{
		return Ceilings.IsEmpty();
	}

	TConstArrayView<FDreamCityCeiling> Get() const
	{
		return Ceilings;
	}

	/** Whether something standing over Footprint -- a ring in plan, or a single point -- from Bottom up to Top is under a
	 *  ceiling and reaches it: overlaps it in plan, starts below its underside there and rises to within CeilingRoom of it. */
	bool Reaches(TConstArrayView<FVector2D> Footprint, double Bottom, double Top) const;

	/** Whether Point lies in a ceiling, or within CeilingRoom under it. */
	bool Holds(const FVector& Point) const;

private:
	TArray<FDreamCityCeiling> Ceilings;

	/** The ceilings whose boxes reach into each square of the grid, by index. */
	TMap<FIntPoint, TArray<int32>> Squares;

	template <typename FunctionType>
	bool AnyNear(const FBox2D& Box, FunctionType&& Test) const;
};

namespace DreamCity
{
	/** How far under a ceiling what stands on a street keeps at least, cm: nearer, a lamp's head looks pressed against it. */
	inline constexpr double CeilingRoom = 50.0;

	/**
	 * Everything over the layout's streets: what the raised ways and the tunnels make (DreamCity::AddCeilings); every piece of
	 * a building over a way or a street (lot.over), from its base up its height; every bridge between buildings, from its
	 * slab's underside to its roof; and every deck for people on foot, its slab under its floor.
	 */
	DREAMCITYELEMENTS_API FDreamCityCeilings Ceilings(const FDreamCityLayout& Layout);

	/**
	 * Leaves out of the dressed streets what reaches a ceiling, and what stands with it. A piece reaches one where its box, as
	 * SlotOf gives it and its transform places it, does (FDreamCityCeilings::Reaches), its footprint the box's base; a point,
	 * where it stands as high, rising from the street under it -- its road's middle where it is nearest, or its junction's
	 * node. What stands with either is everything placed in the same cell of a split, as its path says: the pole, the lamp on
	 * its arm and the points marked on it go together. A piece SlotOf knows nothing of reaches nothing itself; a street dressed
	 * without paths leaves out what reaches alone.
	 */
	DREAMCITYELEMENTS_API void KeepUnderCeilings(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, const FDreamCityCeilings& Ceilings,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf);

	/** Leaves out of the dressed streets but the stops' what stands in any of Rings in plan, and what stands with it, as
	 *  KeepUnderCeilings does: the stretch of sidewalk a bus or tram stop takes, kept for its own dressing. */
	DREAMCITYELEMENTS_API void KeepClearOf(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, TConstArrayView<TArray<FVector2D>> Rings,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf);
}
