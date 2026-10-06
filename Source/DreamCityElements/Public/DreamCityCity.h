// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityExpr.h"
#include "DreamCityFills.h"
#include "DreamCityLayout.h"
#include "DreamCityReserve.h"

class FDreamCityPCGRunner;

// A city from what a .dct says: authored roads, road classes, districts with their rules. Zoning happens in two
// levels. A district's Where is asked of every primary block -- a block the authored roads and the boundary close --
// and the first district that answers yes takes it; its Fill lays roads in it. A patchwork fill splits a block into
// patches, and each patch takes the first of the district's patch districts whose Where holds there, whose own fill
// lays the patch's streets. Every block of the finished layout belongs to the district of the primary block, or of
// the patch, it lies in: that district's reservations take whole blocks, its lot rules cut the rest, and each lot
// draws its height and its grammar from the district's rules. Differences between lots of one district are the
// grammar's business, through lot.* in its conditions.

/** A road class: its cross-section, and what it adds at junctions. */
struct FDreamCityRoadClass
{
	FName Name;

	/** Carriageway width, and sidewalk width on each side, cm. */
	double Width = 1000;
	double Sidewalk = 200;

	FDreamCityStreetClass Street;
};

enum class EDreamCityFillKind : uint8
{
	None,
	Grid,
	Patchwork,
	Organic,
};

struct FDreamCityFillRules
{
	EDreamCityFillKind Kind = EDreamCityFillKind::None;

	/** Only the settings of the kind are read; their Class names the class of the roads laid. */
	FDreamCityGridSettings Grid;
	FDreamCityPatchworkSettings Patchwork;
	FDreamCityOrganicSettings Organic;
};

struct FDreamCityDistrictRules
{
	/** H(District, city, Name). */
	FName Name;

	/** Asked of a block (or a patch): block.area, block.x, block.y, noise, dist(), inside(). INDEX_NONE answers yes:
	 *  the `else` district. */
	int32 Where = INDEX_NONE;

	FDreamCityFillRules Fill;

	/** For a patchwork fill: the districts its patches may be, by index, asked in order. */
	TArray<int32> PatchDistricts;

	FDreamCityLotRules Lots;

	/** lot.height, asked of each lot, its draws from the lot's own stream; INDEX_NONE leaves it unset. */
	int32 Height = INDEX_NONE;

	/** The grammars a lot draws from, by weight. */
	TArray<TPair<FName, double>> Grammars;

	/** Blocks reserved whole, by share or by merit: a reserved block is one lot whose grammar is the reservation's
	 *  name. A reservation with a count chooses by the score its expression gives each block (ReserveScores, in the
	 *  same order; INDEX_NONE for a share). */
	TArray<FDreamCityReservation> Reserve;
	TArray<int32> ReserveScores;
};

/** Everything a city is made from: what a .dct compiles to. */
struct FDreamCityDefinition
{
	FString City;
	int64 Seed = 0;

	/** Arterials, rings, the boundary: the roads drawn by hand. A road's width and sidewalk come from its class when
	 *  the class is listed. */
	TArray<FDreamCityRoad> Roads;

	TArray<FDreamCityRoadClass> Classes;
	bool bKeepRight = true;

	/** Named lines and areas the expressions measure from, cm, closed rings for areas. */
	TMap<FName, TArray<FVector2D>> Areas;

	/** Every expression the districts refer to. */
	TArray<FDreamCityExprNode> Expressions;

	/** In declaration order: the first district whose Where holds takes a block. */
	TArray<FDreamCityDistrictRules> Districts;

	double FuseTolerance = 50.0;
	bool bRecordRecipes = false;
};

namespace DreamCity
{
	/** H(District, city, name). */
	DREAMCITYELEMENTS_API FDreamCityId DistrictId(const FDreamCityId& City, FName Name);

	/** The city: its layout with every lot's district, height, grammar and reservation. Deterministic to the bit. */
	DREAMCITYELEMENTS_API FDreamCityLayout BuildCity(const FDreamCityDefinition& Definition, FDreamCityPCGRunner* Runner = nullptr);
}
