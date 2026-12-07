// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DreamCityAgentsState.h"
#include "DreamCityBlockSnapshot.h"
#include "DreamCityId.h"
#include "DreamCityPieceStates.h"
#include "DreamCitySpotUser.h"
#include "DreamCityInteractionComponent.generated.h"

class UDreamCityData;

/** A point someone kept held over a save: by its piece's identity -- the point's, for one a grammar marked -- and which of its
 *  points; who, as their kind knows them; in use, or reserved for so long yet. */
USTRUCT()
struct DREAMCITYINTERACTION_API FDreamCityHeldSpotSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FDreamCityId Piece;

	UPROPERTY(SaveGame)
	int32 Point = INDEX_NONE;

	UPROPERTY(SaveGame)
	EDreamCitySpotUserKind Kind = EDreamCitySpotUserKind::None;

	UPROPERTY(SaveGame)
	int32 Number = INDEX_NONE;

	UPROPERTY(SaveGame)
	FName Name;

	UPROPERTY(SaveGame)
	bool bUsed = false;

	/** s. */
	UPROPERTY(SaveGame)
	double Left = 0.0;
};

/** What a city's interaction keeps over a save: the points of its pieces the players, a story's people and a game's characters
 *  hold. A crowd's people are made again as a save is taken back, and take their points again. */
USTRUCT()
struct DREAMCITYINTERACTION_API FDreamCityInteractionSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<FDreamCityHeldSpotSaved> Held;

	/** How its pieces stand where they differ from how they were baked (Interaction.md, Pieces changed). */
	UPROPERTY(SaveGame)
	TArray<FDreamCityPieceStateSaved> Pieces;
};

/**
 * A city's points someone uses as the world runs. Add it to a city's actor (its City is then the actor's), or to any actor with
 * City set: its points come into the world's interaction as it starts (UDreamCityInteractionSubsystem), and what of them the
 * players, a story's people and a game's characters hold is kept over a save with the city's agents (FDreamCityAgentsState),
 * by the identities of the pieces -- what a city baked again no longer has is said and let go (DCI1003). Without it the city's
 * points are held all the same, a crowd's people sitting on its benches; only nothing of them is kept.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Interaction"))
class DREAMCITYINTERACTION_API UDreamCityInteractionComponent : public UActorComponent, public IDreamCityAgentsSaved
{
	GENERATED_BODY()

public:
	/** The baked city whose points these are; when unset, the city actor's this is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** The city it stands for: City, or its actor's. */
	UDreamCityData* SourceCity() const;

	virtual FInstancedStruct CaptureAgents() const override;
	virtual void RestoreAgents(const FInstancedStruct& State) override;

	/**
	 * What it keeps over a save, written to Ar or read back from it, bound to no save game of a game's: what a game keeps of a
	 * city's state in a save of its own (Interaction.md, Over a save). False where what Ar holds is none of it. And the
	 * changes of its city's pieces after the numbered change Serial -- what a game sends on to others -- with the number of
	 * the latest.
	 */
	bool SaveState(FArchive& Ar) const;
	bool LoadState(FArchive& Ar);
	uint64 ChangesSince(uint64 Serial, TArray<TPair<FDreamCityId, FDreamCityPieceState>>& OutChanged, TArray<FDreamCityId>& OutPutBack) const;

	/**
	 * How the pieces of the blocks of its city named Blocks -- by identity as text (UDreamCityBlocksLibrary) -- stand now: a
	 * snapshot to take back later, kept by a game, in memory or in its save (UDreamCityInteractionSubsystem::CaptureBlocks).
	 * With none named, of the whole city; a name that is no block's is said (DCI1026) and left out, and with none of them a
	 * block's the snapshot holds nothing.
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Blocks")
	FDreamCityBlockSnapshot CaptureBlocks(const TArray<FString>& Blocks) const;

	/** Its city's blocks put back as Snapshot has them, the rest left as they are, in the frame; what it did, block by block
	 *  (UDreamCityInteractionSubsystem::RestoreBlocks). */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Blocks")
	FDreamCityBlockRestoreReport RestoreBlocks(const FDreamCityBlockSnapshot& Snapshot);

	/** Every piece of the blocks of its city named Blocks put back as baked but those a story keeps, in the frame -- with none named, the
	 *  whole city's -- how many (UDreamCityInteractionSubsystem::ResetBlocks). */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Blocks")
	int32 ResetBlocks(const TArray<FString>& Blocks);

	/** How many pieces of the block of its city named Block stand other than baked. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	int32 NumChangedIn(const FString& Block) const;

	/** Whether the world's blocks taken back or put back are set over frames, and how much a frame; off unless set
	 *  (UDreamCityInteractionSubsystem::SetBlockSpread). */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Blocks")
	void SetBlockSpread(const FDreamCityBlockSpread& Spread);

	/** Whether blocks taken back or put back over frames are being set still. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	bool IsSettingBlocks() const;

	/** What is left of blocks being set over frames set now. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Blocks")
	void FinishBlocks();

	/** How the last blocks taken back or put back were set: over how many frames, the longest frame's share. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Blocks")
	FDreamCityBlockSpreadStats GetBlockSpreadStats() const;

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
};
