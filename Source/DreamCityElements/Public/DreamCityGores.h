// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

struct FDreamCityLayout;

// Where two roads leave a node side by side -- a ramp parting from its freeway or joining it, a raised road forking -- the
// gore between their facing edges: from where they part, nothing between them, out to its nose, where they are GoreNose
// apart. It is paved as their carriageways are, its sides lined and chevrons painted across it pointing back to where it
// starts (DreamCity::BakeStreets); on a deck it is decked over, a parapet across its nose (DreamCity::BakeViaducts); and a
// road class's gore profile dresses it (DreamCity::DressGores).

/** One gore between two roads leaving a node. */
struct DREAMCITYELEMENTS_API FDreamCityGore
{
	/** The node the two roads leave, by its index in the network's nodes, and the roads, by their sub-edges: Near the one along
	 *  whose edge it was walked, Far the other. */
	int32 Node = INDEX_NONE;
	int32 Near = INDEX_NONE;
	int32 Far = INDEX_NONE;

	/** Its two sides, rib by rib from where they part out to its nose -- Right and Left as one looks out along it, a point of
	 *  each to a rib -- at the heights the roads' edges lie at. */
	TArray<FVector> Right;
	TArray<FVector> Left;

	/** Traffic beside it runs out along it, from where its sides part towards its nose -- one road parting from another -- so
	 *  its nose faces that traffic; not where the two join. */
	bool bFaced = false;

	/** It lies on a deck, and a parapet stands across its nose. */
	bool bDecked = false;

	/** Its middle, rib by rib, and each rib's distance along it from the first, cm. */
	TArray<FVector> Middle() const;
	TArray<double> Stations() const;

	/** Along its middle out to its nose, and across its nose, cm. */
	double Length() const;
	double Width() const;

	/** Its outline in plan: out along its right side and back along its left. */
	TArray<FVector2D> Outline() const;

	/** How high it lies at a point within it, between its sides, cm. */
	double HeightAt(const FVector2D& Point) const;
};

namespace DreamCity
{
	/** Two roads that leave a node less than GoreAngle apart part at a gore -- as near as a ramp meets a freeway at
	 *  (FDreamCityJunctionInput::AcuteAngle), so a cloverleaf's loop leaving at 25 degrees has one -- walked out to where
	 *  their facing edges are GoreNose apart while they lie within GoreRise of each other in height. Radians, cm. */
	inline constexpr double GoreAngle = UE_DOUBLE_PI / 6.0;
	inline constexpr double GoreNose = 300.0;
	inline constexpr double GoreRise = 50.0;

	/**
	 * Every gore of the layout: between two raised roads leaving a node, and on the ground or below it where ramps meet a
	 * freeway (FDreamCityJunction::bMerge), not between two streets, whose sliver of block is ground. Each road's facing edge
	 * is its outer edge -- street line, or kerb where it has no sidewalk -- at its surface's rows and between them at most
	 * SunkenRowStep apart; a rib from each point of one out to the other, none where the two still overlap by the node, out to
	 * where they are GoreNose apart, the last rib there. Node by node; at most one between two roads.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityGore> Gores(const FDreamCityLayout& Layout);
}
