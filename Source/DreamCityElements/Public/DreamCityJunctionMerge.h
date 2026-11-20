// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityJunction.h"

// Deciding which junctions are one junction.
//
// Two junctions overlap when the faces they need, plus their crossings, do not fit on the road between them.
// Shaping them separately then leaves the road between them half paved twice, with crossings that cannot be
// placed; merging them, where that gives a sane junction, is the fix. This plans the merges; rewriting the road
// graph to match is the layout's job.
//
// The rules come from what a working road post-processor learned the hard way:
//  - prefer the merge whose result has the fewest roads, then the worst overlap, then identity order -- so two
//    branches 14 m apart become one cross before either swallows the crossing 10 m beyond;
//  - never make a junction of more roads than MaxDegree, nor one where two roads leave almost together;
//  - the merged junction stays where its highest-class road's junction was, so an arterial is never dragged;
//  - re-shape after every merge and look again, until nothing overlaps or nothing more may merge;
//  - what still overlaps is reported, to be moved apart or re-routed, never silently clamped.

/** A road a junction site shares with another site. */
struct FDreamCityJunctionLink
{
	int32 SiteA = INDEX_NONE;
	int32 SiteB = INDEX_NONE;

	/** The road's length between the two sites, cm. */
	double Length = 0;
};

/** A junction before merging: where it is, the roads that leave it, and which of them lead to other sites. */
struct FDreamCityJunctionSite
{
	FDreamCityId Node;

	FVector2D Center = FVector2D::ZeroVector;

	/** Higher is more important (an arterial over a local street). A merged junction stays at its most
	 *  important site. */
	int32 ClassRank = 0;

	/** The roads leaving the site, as junction shaping takes them; Available is ignored here. */
	TArray<FDreamCityJunctionLeg> Legs;

	/** For each leg, the link it runs along to another site, or INDEX_NONE for a road leading elsewhere. */
	TArray<int32> LegLinks;

	/** For each leg, whether its road runs to the site its link leads to in one straight stretch: where that site is merged
	 *  into a junction standing elsewhere, the merge ends the road there, and it leaves this end toward it too. None given,
	 *  none is. */
	TArray<bool> LegStraight;
};

struct FDreamCityJunctionMergeSettings
{
	/** No merged junction may have more roads than this. */
	int32 MaxDegree = 5;

	/** No merged junction may have two roads leaving closer than this. Radians. */
	double MinLegAngle = FMath::DegreesToRadians(12.0);

	/** Sites further apart than this are never merged, whatever overlaps, cm. */
	double MaxMergeDistance = 3500.0;

	/** Shaping parameters for the needs, and for re-shaping merged junctions. */
	FDreamCityJunctionInput Shaping;
};

enum class EDreamCityJunctionMergeRefusal : uint8
{
	TooManyRoads,
	RoadsTooClose,
	TooFar,
};

/** An overlap left standing, and why it could not be merged away. */
struct FDreamCityJunctionConflict
{
	/** Groups (indices into the plan's groups) on either side of the link. */
	int32 GroupA = INDEX_NONE;
	int32 GroupB = INDEX_NONE;
	int32 Link = INDEX_NONE;

	/** Faces plus crossings on both sides, and the road between them, cm. */
	double Needed = 0;
	double Length = 0;

	EDreamCityJunctionMergeRefusal Refusal = EDreamCityJunctionMergeRefusal::TooManyRoads;
};

struct FDreamCityJunctionMergePlan
{
	/** Every site belongs to exactly one group; a group of one is a junction left as it was. Groups are ordered by
	 *  their smallest member, and members within a group ascending. */
	TArray<TArray<int32>> Groups;

	/** Where each group's junction stands. */
	TArray<FVector2D> Centers;

	/** Overlaps that remain. */
	TArray<FDreamCityJunctionConflict> Conflicts;
};

/** Plans the merges. A pure function: sites and links in any order give the same groups. */
DREAMCITYELEMENTS_API FDreamCityJunctionMergePlan PlanJunctionMerges(const TArray<FDreamCityJunctionSite>& Sites, const TArray<FDreamCityJunctionLink>& Links,
	const FDreamCityJunctionMergeSettings& Settings);
