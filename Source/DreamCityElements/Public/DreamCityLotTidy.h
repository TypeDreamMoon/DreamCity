// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

// Lots as a block is cut into them can be shapes no one would build on: strips a few metres across, footprints with
// notches and steps, corners like a knife's edge. What follows tidies the lots of one block once they are cut and
// conformed -- every edge shared whole with one lot, or with nothing -- so that the lots still tile the land they
// tiled: a lot too thin to build on joins the lot beside it, the shared boundaries between lots are straightened where
// a step or a notch is too small to mean anything, and the tip of a sharp corner is cut off. Lengths in centimetres,
// angles in degrees.

namespace DreamCityLotTidy
{
	/** Corners closer than this are one corner, and a point this near an edge lies on it, cm. */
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

	struct FLot
	{
		/** Counter-clockwise. */
		TArray<FVector2D> Ring;

		/** Breaks ties, so the same lots are always tidied the same way. */
		FDreamCityId Id;

		/** The street the lot is named after, or INDEX_NONE: a thin lot joins a lot on its own street by preference. */
		int32 Street = INDEX_NONE;

		/** A lot left as it is -- and its boundaries with the lots round it: a flag lot, whose pole is no sliver. */
		bool bFrozen = false;

		/** Joined to another lot, or given up to open ground. */
		bool bGone = false;
	};

	/** Whether the edge from A to B, which no lot lies across, runs along a street or a boundary: where a lot ends on
	 *  the land of the street, its edge stays. */
	using FAlongStreet = TFunctionRef<bool(const FVector2D& A, const FVector2D& B)>;

	/**
	 * Each lot narrower than Rules.MinWidth, the thinnest first, joins the lot it shares the longest boundary with when
	 * the two together are wide enough -- preferring a lot on its own street -- and is given up to open ground when no
	 * such lot is there. The lot it joins keeps its identity. Frame is the block's, so the lots meet as they were cut.
	 * Returns whether any lot changed.
	 */
	DREAMCITYELEMENTS_API bool JoinSlivers(TArray<FLot>& Lots, const FRules& Rules, const FBox2D& Frame);

	/**
	 * Folds away what is too small to mean anything on the boundaries lots share with each other, and on the edges they
	 * keep from land no street borders: a run of corners that a straight edge between its ends stays within half of
	 * Rules.Notch of -- a step, a jag, a vertex that is hardly a corner -- or that bays or bulges narrower than
	 * Rules.Notch. A boundary shared by two lots moves for both, so they still meet along it; the end of a boundary
	 * (where a third lot, a street or open ground meets it) never moves, and neither does anything of a frozen lot. A
	 * lot's own edge borders on open ground only gives up land, never takes it. Returns whether any lot changed.
	 */
	DREAMCITYELEMENTS_API bool Regularise(TArray<FLot>& Lots, const FRules& Rules, FAlongStreet AlongStreet);

	/**
	 * Cuts off the tip of each corner sharper than Rules.MinCorner, across, about as wide as a notch: the land goes to
	 * open ground. Returns whether any lot changed.
	 */
	DREAMCITYELEMENTS_API bool TrimSpikes(TArray<FLot>& Lots, const FRules& Rules);
}
