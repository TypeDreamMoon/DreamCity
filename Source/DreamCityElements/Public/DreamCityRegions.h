// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityLayoutTypes.h"
#include "DreamCityRegions.generated.h"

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
