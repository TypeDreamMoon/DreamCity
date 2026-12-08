// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityRegions.generated.h"

struct FDreamCityBlock;
struct FDreamCityDiagnostic;
struct FDreamCityLayout;
struct FDreamCityRegionDefinition;
struct FDreamCityRoadClass;
struct FDreamCityStationGate;
struct FDreamCityStreetPiece;
struct FDreamCityTransit;

/**
 * A region of a city (region <Id> { ... }; City.md, Regions): blocks a game opens to the player together, each block of one
 * region by where its middle lies. Not a zone: a .dct's zone is a patch of rules over lots.
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityRegion
{
	GENERATED_BODY()

	/** Its name in the .dct, as a game opens and shuts it by. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Id;

	/** Which round it opens in, as the .dct orders them (Opens = ...): of a road between two regions, the one opening first
	 *  holds it. INDEX_NONE where it says none. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	int32 Opens = INDEX_NONE;

	/** Its blocks put together, between road centrelines: world cm, counter-clockwise, holes clockwise. */
	UPROPERTY()
	TArray<FDreamCityArea> Outline;

	/** Its blocks, sorted. */
	UPROPERTY()
	TArray<FDreamCityId> Blocks;
};

/** What a blockade stops up where a way crosses from one region into another. */
UENUM(BlueprintType)
enum class EDreamCityBlockadeKind : uint8
{
	/** A road turning off a road between two regions into the one opening later: kerb to kerb across it, sidewalks too. */
	Road,
	/** A walkway crossing between them: a station's stairs, a platform, a skybridge, a way underground. */
	Walkway,
	/** Open ground meeting a road between them, or a gap between the lots facing it: a low fence along it. */
	Fence,
	/** A station's gates. */
	Gate,
};

/**
 * Where a way crosses from one region into another, stopped up while a game keeps one shut (City.md, Regions): its props
 * shown, a box keeping the player out, its navigation shut. Its identity is H(Blockade, the way, the two regions).
 */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityBlockade
{
	GENERATED_BODY()

	UPROPERTY()
	FDreamCityId Id;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	EDreamCityBlockadeKind Kind = EDreamCityBlockadeKind::Road;

	/** The region on its near side, opening first, and the one beyond it. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Inside;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FName Outside;

	/** The way it stops up: a road's sub-edge, a walkway, a station. */
	UPROPERTY()
	FDreamCityId Way;

	/** Its middle on the ground, world cm, and which way across it is out, a unit vector from Inside to Outside. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector Location = FVector::ZeroVector;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	FVector2D Across = FVector2D::ZeroVector;

	/** How wide it stands across the way, cm, and from how low to how high it stops it, world cm. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Width = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float MinZ = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float MaxZ = 0.0f;

	/** Its props: barriers, gates, signs, by identity. */
	UPROPERTY()
	TArray<FDreamCityId> Pieces;
};

namespace DreamCity::Regions
{
	/** Whether region A opens before region B: the earlier round first, one that says none after all that do, the .dct's order
	 *  among equals. */
	DREAMCITYELEMENTS_API bool OpensBefore(TConstArrayView<FDreamCityRegionDefinition> Regions, int32 A, int32 B);

	/** The middle a block's region is judged at: its centroid where that lies in it; else -- a block round a hole, a ring
	 *  between two roads, one bent far -- the middle of the widest run across its largest part along the centroid's line,
	 *  or along the line halfway up it. */
	DREAMCITYELEMENTS_API FVector2D MiddleOf(const FDreamCityBlock& Block);

	/**
	 * The regions of a city laid out, each block of the region Of names for it -- an index into Regions, INDEX_NONE for
	 * none: each block's Region; each lot its block's, none for a landmark's; each ground road's sub-edge the region of the
	 * blocks either side of it, of two the one opening first (OpensBefore), in RoadRegions; each lot the regions of the
	 * stretches of road its front edges face, each once (FacesRegions); and Layout.Regions, each region's blocks and
	 * their shapes put together. A region taking no block is said (DCT6121, a warning).
	 */
	DREAMCITYELEMENTS_API void Assign(FDreamCityLayout& Layout, TConstArrayView<FDreamCityRegionDefinition> Regions, TConstArrayView<int32> Of,
		TArray<FDreamCityDiagnostic>& OutDiagnostics);

	/** How far past the street line of the road it turns off a Road blockade stands; how far below and above a way a
	 *  blockade stops it; and the least gap between lots along a road a Fence stops up, cm. */
	inline constexpr double RoadBlockadeIn = 100.0;
	inline constexpr double BlockadeBelow = 100.0;
	inline constexpr double BlockadeAbove = 400.0;
	inline constexpr double LeastGap = 50.0;

	/** The longest a Fence is, cm: a longer stretch is stopped up by as few of equal length as are no longer. */
	inline constexpr double FenceStretch = 2000.0;

	/** How far apart the points a walkway is looked along for where it crosses from one region into another are, cm. */
	inline constexpr double WalkwayStep = 100.0;

	/** H(Blockade, the way, the two regions, which of the way's blockades between them it is). */
	DREAMCITYELEMENTS_API FDreamCityId BlockadeId(const FDreamCityId& Way, FName Inside, FName Outside, int64 Which);

	/** The region a point lies in, by the regions' outlines; none outside them all. */
	DREAMCITYELEMENTS_API FName RegionAt(TConstArrayView<FDreamCityRegion> Regions, const FVector2D& Point);

	/**
	 * Whether a city's ground of no region is open (City.md, Regions), it opening in round NoneOpens (UDreamCityData::NoneOpens)
	 * and IsOpen saying which of its Regions are: once a game's rounds have come to it -- any region opening in it or after open,
	 * whether or not those before still are. Open always where NoneOpens is INDEX_NONE: no region with a round beside it, or a
	 * city baked before it was kept.
	 */
	DREAMCITYELEMENTS_API bool IsNoneOpen(TConstArrayView<FDreamCityRegion> Regions, int32 NoneOpens, TFunctionRef<bool(FName)> IsOpen);

	/**
	 * The blockades of a city laid out whose regions are assigned (Assign), into Layout.Blockades (City.md, Regions). The
	 * ground of no region -- past the city's edge, a block of none; not past a shore or a wall -- counts as one region,
	 * opening with the earliest of the regions with a block beside it; a blockade into a region from it has Inside none.
	 * - Road: at every junction on the ground where a road of a region meets one of a region opening later, across the later
	 *   one, RoadRegions' widest street line of the earlier ones there -- or, where farther, where its own street lines
	 *   are clear of those of every other road there -- and RoadBlockadeIn into it, kerb to kerb and its sidewalks too,
	 *   short of the street lines at its other end, or at its middle where it is stopped up there too; and at every
	 *   junction on the ground of no region, across each road there of a region opening later than it, the edge's street
	 *   line and RoadBlockadeIn into it; a shore's bank as a road of its RoadRegions' region,
	 *   past the street lines of the roads at the junction -- a bridge aslant, past where they meet the water's edge -- and
	 *   RoadBlockadeIn on, from the shore to the water's edge in Layout.Water; a bridge -- a ground road from a shore to a
	 *   shore of no RoadRegions' region -- of the earliest of the roads and banks at its two ends, held as if by two;
	 * - Fence: along a road of a region opening earlier than the block beside it, at the street line, in each gap of
	 *   LeastGap or more the fronts of the block's lots facing it leave -- a front only where it stands within LeastGap of
	 *   the street line, a corner lot's cut-off corner back from it a gap -- from where its street line meets those of the
	 *   block's sides either side, the whole of it where none faces it; along any side of a block on a road stopped up at
	 *   its corner, the block opening later than the region let in up to the blockade, from the corner along the street
	 *   line to half BlockadeDepth past the blockade, in the gaps the lots' fronts along it leave -- or, a road too short
	 *   to be stopped up past the corner, stopped up at both ends, back from its blockade to the corner; where the next
	 *   side runs on straight along a road fenced too with its street line nearer the block, or one stopped up there, the
	 *   step between the two closed -- and across the whole front of a lot of open ground there (a park, a plaza, a
	 *   square); and along the whole of a block's side on the ground of no region opening before it, half BlockadeDepth
	 *   past the far street line; each in straight pieces of at most FenceStretch, two round a bend in the way meeting
	 *   where the lines either side of it do;
	 * - Walkway: where a way on foot off the ground -- of a class on foot, its Layer not 0 -- crosses from a region into one
	 *   opening later, looked at every WalkwayStep: a point over a road is the road's region, any other the region its
	 *   outline holds it in.
	 * Each stands BlockadeBelow under its way and BlockadeAbove over it, its Across from the earlier region into the later.
	 */
	DREAMCITYELEMENTS_API void Blockades(FDreamCityLayout& Layout, TConstArrayView<FDreamCityRegionDefinition> Regions, TConstArrayView<FDreamCityRoadClass> Classes);

	/**
	 * The Gate blockades of the stations of a city with regions, into OutBlockades: one for each row of a station's fare
	 * gates -- the gates of one hall lot facing one way -- across the row, Pieces what FlapsOf gives each gate; and for a
	 * station with no gates, one at the foot of each of its ways out, across it, Pieces none. Inside is the region the station
	 * stands in, Outside none: a station shut is the game's to say, by the blockade's identity.
	 */
	DREAMCITYELEMENTS_API void StationBlockades(const FDreamCityTransit& Transit, TConstArrayView<FDreamCityRegion> Regions,
		TFunctionRef<TArray<FDreamCityId>(const FDreamCityStationGate&)> FlapsOf, TArray<FDreamCityBlockade>& OutBlockades);

	/** How far along its way the piece of street a blockade is dressed on runs, its middle at the blockade, cm. */
	inline constexpr double BlockadeDepth = 100.0;

	/**
	 * The piece of street a blockade's profile dresses (City.md, Regions; DreamCity::DressStreet): straight along its way
	 * through its Location, BlockadeDepth long, from the region open first, out along Across; the section as wide as it, X
	 * from its right to its left as one goes out. Its identity is the blockade's, its seed H(seed, SeedRoot, blockade); a
	 * profile reads road.width, its Width, road.length, BlockadeDepth, road.layer, 0 on the ground, and road.lanes, the ways
	 * through a Gate's row of fare gates -- Gates -- 0 for any other. False where it has no width or no way across.
	 */
	DREAMCITYELEMENTS_API bool BlockadePiece(const FDreamCityBlockade& Blockade, int32 Gates, uint64 SeedRoot, FDreamCityStreetPiece& OutPiece);
}
