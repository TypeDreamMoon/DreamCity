// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

struct FDreamCityLotMesh;

// Lots as a block is cut into them can be shapes no one would build on: strips a few metres across, footprints with
// notches and steps, corners like a knife's edge. What follows tidies the lots of one block once they are cut, on the mesh
// they and the land among them make (FDreamCityLotMesh), so that they still tile the land they tiled: a lot too thin to
// build on joins the lot beside it, the shared boundaries between lots are straightened where a step or a notch is too
// small to mean anything, and the tip of a sharp corner is cut off. Whatever moves a boundary moves it for both sides.
// Lengths in centimetres, angles in degrees.

namespace DreamCityLotTidy
{
	/** Corners closer than this are one corner, and a run of corners straight to within this is straight, cm. */
	constexpr double MatchTolerance = 1.0;

	struct FRules
	{
		/** A lot no wider than this -- the largest circle in it -- joins the lot it shares the most boundary with, or
		 *  stays open ground. 0 leaves thin lots. */
		double MinWidth = 0;

		/** Steps and notches smaller than this are folded away. 0 leaves them. */
		double Notch = 0;

		/** A corner sharper than this is trimmed. 0 leaves it. */
		double MinCorner = 0;

		bool IsOff() const
		{
			return MinWidth <= 0 && Notch <= 0 && MinCorner <= 0;
		}
	};

	/** A lot as tidying knows it. On a mesh, the region whose Owner is a lot's index is that lot; a region of no lot is land
	 *  no lot holds, open ground. */
	struct FLot
	{
		/** Counter-clockwise: the lot's shape, where lots are tidied as rings rather than on a mesh. */
		TArray<FVector2D> Ring;

		/** Breaks ties, so the same lots are always tidied the same way. */
		FDreamCityId Id;

		/** The street the lot is named after, or INDEX_NONE: a thin lot joins a lot on its own street by preference. */
		int32 Street = INDEX_NONE;

		/** A lot left as it is -- and its boundaries with the lots round it: a flag lot, whose pole is no sliver. */
		bool bFrozen = false;

		/** Joined to another lot, or given up to open ground: as rings, once tidied. */
		bool bGone = false;
	};

	/** Whether the edge from A to B, which no lot lies across, runs along a street or a boundary: where a lot ends on
	 *  the land of the street, its edge stays. */
	using FAlongStreet = TFunctionRef<bool(const FVector2D& A, const FVector2D& B)>;

	/**
	 * Each lot narrower than Rules.MinWidth, the thinnest first, joins the lot it shares the longest boundary with when
	 * the two together are wide enough -- preferring a lot on its own street -- and is given up to open ground when no
	 * such lot is there. The lot it joins keeps its identity. Returns whether any lot changed.
	 */
	DREAMCITYELEMENTS_API bool JoinSlivers(FDreamCityLotMesh& Mesh, TConstArrayView<FLot> Lots, const FRules& Rules);

	/**
	 * Folds away what is too small to mean anything on the boundaries lots share with each other, and on the edges they
	 * keep from land no street borders: a run of corners that a straight edge between its ends stays within half of
	 * Rules.Notch of -- a step, a jag, a vertex that is hardly a corner -- or that bays or bulges narrower than
	 * Rules.Notch. A boundary shared by two lots moves for both, so they still meet along it; the end of a boundary
	 * (where a third lot, a street or open ground meets it) never moves, and neither does anything of a frozen lot. A
	 * lot's own edge borders on open ground only gives up land, never takes it. Returns whether any lot changed.
	 */
	DREAMCITYELEMENTS_API bool Regularise(FDreamCityLotMesh& Mesh, TConstArrayView<FLot> Lots, const FRules& Rules, FAlongStreet AlongStreet);

	/**
	 * Cuts off the tip of each corner sharper than Rules.MinCorner, across, about as wide as a notch: the land goes to
	 * open ground -- save a spike cut off whole that runs in between other lots, a lot across every edge of it, which joins
	 * the lot sharing the most of it where that lot keeps a shape a building fits. Returns whether any lot changed.
	 */
	DREAMCITYELEMENTS_API bool TrimSpikes(FDreamCityLotMesh& Mesh, TConstArrayView<FLot> Lots, const FRules& Rules);

	/**
	 * All of it, in order, as a block's lots are tidied: slivers joined, steps and notches folded, sharp tips cut off -- and,
	 * where a tip was cut, what the cuts leave folded as well. A cut across a tip meets the edges either side a reach along
	 * them, and what is left of an edge another lot shares can be a short wall that turns at once where the boundary runs on:
	 * a step folded as any other. Returns whether any lot changed.
	 */
	DREAMCITYELEMENTS_API bool Tidy(FDreamCityLotMesh& Mesh, TConstArrayView<FLot> Lots, const FRules& Rules, FAlongStreet AlongStreet);

	/** The same on lots given as rings: tidied on the mesh of their rings, then read back into them, bGone where no land is
	 *  left a lot. */
	DREAMCITYELEMENTS_API bool JoinSlivers(TArray<FLot>& Lots, const FRules& Rules);
	DREAMCITYELEMENTS_API bool Regularise(TArray<FLot>& Lots, const FRules& Rules, FAlongStreet AlongStreet);
	DREAMCITYELEMENTS_API bool TrimSpikes(TArray<FLot>& Lots, const FRules& Rules);
	DREAMCITYELEMENTS_API bool Tidy(TArray<FLot>& Lots, const FRules& Rules, FAlongStreet AlongStreet);

	/** How many notches or steps a counter-clockwise ring has: an edge shorter than Size between corners that really turn,
	 *  one of them reflex. */
	int32 NotchesOf(const TArray<FVector2D>& Ring, double Size);

	/** The same, each as the index of the corner its edge starts at. */
	TArray<int32> NotchEdgesOf(const TArray<FVector2D>& Ring, double Size);
}
