// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityBlockQuery.h"
#include "DreamCityId.h"
#include "DreamCityPieceStates.h"
#include "UObject/SoftObjectPtr.h"
#include "DreamCityBlockSnapshot.generated.h"

class UDreamCityData;

/** A piece of a block as a snapshot keeps it: its state, and what finds it again once the city is baked anew and its identity
 *  is no more -- the block it was baked in, its kit's slot and where it was baked. */
USTRUCT()
struct DREAMCITYINTERACTION_API FDreamCityBlockPieceSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FDreamCityPieceStateSaved Saved;

	/** The block it was baked in; none for one baked on a road's centreline or outside the city. */
	UPROPERTY(SaveGame)
	FDreamCityId Block;

	UPROPERTY(SaveGame)
	FName Slot;

	UPROPERTY(SaveGame)
	FTransform Baked;

	UPROPERTY(SaveGame)
	bool bBakedKnown = false;
};

/**
 * How the pieces of some blocks of a city stood as it was taken (UDreamCityInteractionSubsystem::CaptureBlocks): those that
 * stood other than baked, by identity -- knocked over, broken, moved, carried, a door open, a game's flags -- and each block's
 * print. Not what an owner hid or drew another in place of, nor a door's lock: those are a game's to set as it goes (Interaction.md,
 * Snapshots). Kept in memory by a game; every field a save's, should a game write it.
 */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityBlockSnapshot
{
	GENERATED_BODY()

	static constexpr int32 CurrentVersion = 1;

	UPROPERTY(SaveGame)
	TSoftObjectPtr<UDreamCityData> City;

	/** Of every block of the city, and of what stands on no block too. */
	UPROPERTY(SaveGame)
	bool bWhole = false;

	/** The blocks it was taken of, sorted by identity. */
	UPROPERTY(SaveGame)
	TArray<FDreamCityBlockPrint> Prints;

	/** Sorted by identity. */
	UPROPERTY(SaveGame)
	TArray<FDreamCityBlockPieceSaved> Pieces;

	UPROPERTY(SaveGame)
	int32 Version = CurrentVersion;
};

/** How a block of a snapshot was taken back. */
UENUM()
enum class EDreamCityBlockRestored : uint8
{
	/** The city has the block of its identity still. */
	Direct,
	/** Found again by its print (DreamCity::Blocks::Follow). */
	Followed,
	/** Not found: its pieces stand as the city has them. */
	Default,
};

USTRUCT()
struct DREAMCITYINTERACTION_API FDreamCityBlockRestored
{
	GENERATED_BODY()

	/** The block as the snapshot has it, and as the city has it now: the same, another found by the print, or none. */
	UPROPERTY()
	FDreamCityId Block;

	UPROPERTY()
	FDreamCityId Now;

	UPROPERTY()
	EDreamCityBlockRestored How = EDreamCityBlockRestored::Direct;

	/** Of its pieces the snapshot had: set by their identities, found again by their slots and where they were baked, and those
	 *  found nowhere. */
	UPROPERTY()
	int32 Direct = 0;

	UPROPERTY()
	int32 Followed = 0;

	UPROPERTY()
	int32 Lost = 0;
};

/** What taking back a snapshot did, block by block (Interaction.md, Snapshots). */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityBlockRestoreReport
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FDreamCityBlockRestored> Blocks;

	/** Of the snapshot's pieces, all its blocks': set by identity, found again, and lost. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 Direct = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 Followed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 Lost = 0;

	/** Pieces of its blocks that stood other than baked and the snapshot had not: put back. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 PutBack = 0;

	/** Of its blocks: those found again by their prints, and those not found, whose pieces stand as the city has them. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 BlocksFollowed = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 BlocksNotFound = 0;

	int32 NumBlocks(const EDreamCityBlockRestored How) const
	{
		return Blocks.FilterByPredicate([How](const FDreamCityBlockRestored& Each) { return Each.How == How; }).Num();
	}
};

/**
 * Whether blocks taken back or put back as baked (UDreamCityInteractionSubsystem::RestoreBlocks, ResetBlocks) are set over the
 * frames the world runs rather than all in the frame asked, and how much a frame (Interaction.md, Snapshots). Off, all in that
 * frame. On, what is set is worked out in that frame and its pieces set a share a frame, the first share in that frame; where
 * pieces changed and what stands in the way told once as the last is set.
 */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityBlockSpread
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Blocks")
	bool bSpread = false;

	/** The most pieces set a frame; at least one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Blocks", meta = (ClampMin = 1))
	int32 PiecesPerFrame = 50;

	/** How long a frame may set pieces for, ms, at least one piece a frame; none, 0. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Blocks", meta = (ClampMin = 0))
	float MillisecondsPerFrame = 0.0f;
};

/** How the last blocks taken back or put back were set: over how many frames, and how long the longest frame's share took, ms
 *  -- the last's with where pieces changed told. */
USTRUCT(BlueprintType)
struct DREAMCITYINTERACTION_API FDreamCityBlockSpreadStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 Frames = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	int32 Pieces = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	float WorstMilliseconds = 0.0f;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	float TotalMilliseconds = 0.0f;

	/** Of the last frame's, how long telling where pieces changed and what stands in the way took, ms. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City|Blocks")
	float TellMilliseconds = 0.0f;
};
