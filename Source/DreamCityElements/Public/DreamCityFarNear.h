// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "WorldPartition/WorldPartitionStreamingSource.h"
#include "DreamCityFarNear.generated.h"

namespace DreamCity::Far
{
	/** How far about each player a world's cells are drawn in full, m: what the game says (DreamCity.Far.NearRange, under 0 to
	 *  follow on), else what the project does (UDreamCityFarSettings::NearRange); 0 as far as the map loads them. */
	DREAMCITYELEMENTS_API float NearRangeOf(float Game, float Project);

	/** The same, as the game and the project say now. */
	DREAMCITYELEMENTS_API float NearRangeNow();

	/** The streaming source of the Player-th local player's view, Range m round it: a sphere, loading every grid's cells
	 *  within it. */
	DREAMCITYELEMENTS_API FWorldPartitionStreamingSource NearSourceOf(const FVector& View, const FRotator& Facing, float Range, int32 Player);
}

/**
 * The players' near range (Far.md, Its settings): where DreamCity::Far::NearRangeNow says more than 0, a streaming source
 * round each local player's view, a sphere as wide, so that its world partition loads every cell within it -- as well as
 * all it loads of itself. The far view hides its buildings in the cells drawn, wherever they are. Play worlds alone.
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityFarNearSubsystem : public UWorldSubsystem, public IWorldPartitionStreamingSourceProvider
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;

	virtual bool GetStreamingSources(TArray<FWorldPartitionStreamingSource>& Sources) const override;
	virtual const UObject* GetStreamingSourceOwner() const override { return this; }

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	bool bRegistered = false;
	/** Whether it said its world has no world partition to load more of, once. */
	mutable bool bToldNoPartition = false;
};
