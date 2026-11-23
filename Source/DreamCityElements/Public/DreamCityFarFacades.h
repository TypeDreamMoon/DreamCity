// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityFar.h"
#include "DreamCityId.h"

// A far box's facades (Far.md, Its facades): its building's windows as runs of storeys alike up its faces, each a grid of
// bays and storeys, each cell drawn as its run's card and lit at night as the window there would be, by the same code its
// windows are lit by near.

namespace DreamCity::Far
{
	/** A card's side, texels: one cell of a run, where its windows are. */
	inline constexpr int32 CardSide = 32;
	inline constexpr int32 CardTexels = CardSide * CardSide;

	/** How many cards a city keeps at most: past that, a run is given the card most like its own. */
	inline constexpr int32 MostCards = 4096;

	/** How many cards along a row of the atlas the far view draws them from. */
	inline constexpr int32 CardsPerRow = 64;

	/** How many runs of storeys a box has at most: those over them are drawn as wall. */
	inline constexpr int32 MostRuns = 64;

	/** How many runs along a row of the texture the far view reads them from, three texels each. */
	inline constexpr int32 RunsPerRow = 256;

	/** A facade's Hours where its shops keep no hours: lit as a shop's front by the share of the hour. */
	inline constexpr float ShopsOfNoHours = 0.5f;

	/** How far from a face a window may stand, in or out, cm, to be drawn on it. */
	inline constexpr double WindowReach = 300.0;

	/** A building's window, as a bake has it: its lot, its place, its mesh's bounds, its light and its rise
	 *  (FDreamCityInstanceGroup::Lights, Grimes); and its origin as its grammar laid it, what its rise and a home's household
	 *  are of (FDreamCityGrammarInstance::Transform, DreamCity::Windows::LightOf). */
	struct FFarWindow
	{
		FDreamCityId Lot;
		FTransform Transform;
		FVector Origin = FVector::ZeroVector;
		FBox Mesh = FBox(ForceInit);
		/** Its mesh's glass, three corners a triangle, its mesh's own space: where it is a window. None, all of its bounds. */
		TConstArrayView<FVector3f> Glass;
		FVector3f Light = FVector3f::ZeroVector;
		float Rise = 0.0f;
	};

	/** Where a point is on a box's face: which face -- 0 its +X, 1 its -X, 2 its +Y, 3 its -Y -- how far along it, cm, from its
	 *  left as it is seen from outside, how high over the box's bottom and how far in from it (out, below 0). */
	struct FFacePoint
	{
		int32 Face = INDEX_NONE;
		double U = 0.0;
		double Z = 0.0;
		double Depth = 0.0;
	};

	/** How long a box's face is, cm. */
	DREAMCITYELEMENTS_API double FaceLength(const FDreamCityFarMass& Mass, int32 Face);

	/** Where a point is on a face of a box; on the nearest, Face INDEX_NONE. */
	DREAMCITYELEMENTS_API FFacePoint OnFace(const FDreamCityFarMass& Mass, const FVector& Point, int32 Face = INDEX_NONE);

	/** The point a place on a box's face is, world cm. */
	DREAMCITYELEMENTS_API FVector FacePointOf(const FDreamCityFarMass& Mass, const FFacePoint& At);

	/**
	 * Each box's facade, from the windows of its lot nearest one of its faces: their rows, those alike in storey, bays and
	 * where their bays start together as a run, bottom to top -- kept in Storeys, their cards in Cards, alike ones once -- what
	 * they are for, their building's random and their shops' hours. A box none is near keeps none. How many cards there are.
	 */
	DREAMCITYELEMENTS_API int32 SetFacades(TArrayView<FDreamCityFarMass> Masses, TConstArrayView<FFarWindow> Windows, TArray<FDreamCityFarStoreys>& Storeys,
		TArray<uint8>& Cards);

	/** A cell of a box's facade: its face, its bay along it, its run of storeys (of the facade's) and its storey in that. */
	struct FFacadeCell
	{
		int32 Face = INDEX_NONE;
		int32 Bay = 0;
		int32 Run = INDEX_NONE;
		int32 Row = 0;
	};

	/** The cell a place on a box's face is in; false where none is, between or over its runs, or on a face of no windows. */
	DREAMCITYELEMENTS_API bool CellAt(const FDreamCityFarMass& Mass, TConstArrayView<FDreamCityFarStoreys> Storeys, const FFacePoint& At, FFacadeCell& Out);

	/** A window of a facade's cell as the far view lights it: where its origin is, world cm, its rise and its light -- what that
	 *  part of its building is for, its building's random, its own (a household's, its shop's hours, the cell's). */
	struct FFarWindowLight
	{
		FVector Pivot = FVector::ZeroVector;
		float Rise = 0.0f;
		FVector3f Light = FVector3f::ZeroVector;
	};

	DREAMCITYELEMENTS_API FFarWindowLight WindowAt(const FDreamCityFarMass& Mass, TConstArrayView<FDreamCityFarStoreys> Storeys, const FFacadeCell& Cell);

	/**
	 * The material code that draws a box's facade, as CellAt and WindowAt work it out and DreamCity::Night::WindowLitCode
	 * lights it. Inputs: Tint (its colour by day), Local (its mesh's place, cm of the unit box: which face is its), HalfX,
	 * HalfY, Height and Yaw (the box's, cm and radians: DreamCity::Far::Data), WorldPos, Storeys (the city's runs, RGBA32F, three texels each, RunsPerRow
	 * along a row: Bottom, Height, Count, Card; Bay, PivotU, PivotZ, Faces; the four Phases), Cards and CardsSize (the atlas
	 * and its texels), Hour, Night, ShopGlow, WindowGlow, Glow (a window's light at night) and the facade's data
	 * (DreamCity::Far::Data, First on, and Random). It returns the colour and sets Emissive.
	 */
	DREAMCITYELEMENTS_API FString FacadeCode();

	/** DreamCity::Night::HouseholdCode as FacadeCode has it: what it returns kept in fcHome. Empty where it does not end in its
	 *  one return. */
	DREAMCITYELEMENTS_API FString HouseholdInline();
}
