// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentsState.h"
#include "DreamCityLife.h"
#include "StructUtils/InstancedStruct.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityShopsSubsystem.generated.h"

class UDreamCityData;

DREAMCITYLIFE_API DECLARE_LOG_CATEGORY_EXTERN(LogDreamCityLife, Log, All);

/** What a world's shops keep over a save: those a game set open and those it set shut, whatever their hours. */
USTRUCT(BlueprintType)
struct DREAMCITYLIFE_API FDreamCityShopsSaved
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	TArray<FDreamCityShopId> Open;

	UPROPERTY(SaveGame)
	TArray<FDreamCityShopId> Closed;
};

/**
 * A world's shops as they run (Life.md, Shops): open as their hours say (DreamCity::Life::IsOpen), unless a game sets one open
 * or shut -- a story's -- which every door, light and room then takes; held open by a room a player is still in after hours,
 * its shutter up and its light on though it is shut. Their say on their doors among the interaction's door rules: a shop's
 * door open from outside while it is open, locked while it is shut, nothing said from inside. And the doors told as shops
 * open and shut (UDreamCityInteractionSubsystem::DoorRulesChanged), those of a frame at once, every door when the time jumps or
 * a save is taken back. What a game set is kept over a save with the agents (IDreamCityAgentsSaved).
 */
UCLASS()
class DREAMCITYLIFE_API UDreamCityShopsSubsystem : public UTickableWorldSubsystem, public IDreamCityShopStates, public IDreamCityAgentsSaved
{
	GENERATED_BODY()

public:
	static UDreamCityShopsSubsystem* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Sets a shop of City open, shut, or as its hours say again: every door, light and room takes it at once. */
	void SetShopState(const UDreamCityData& City, const FDreamCityShopId& Shop, EDreamCityShopState State);
	EDreamCityShopState GetShopState(const FDreamCityShopId& Shop) const;

	/** Holds a shop open, or lets it go: a room a player is still in after hours keeps its shutter up and its light on, though
	 *  the shop is shut. */
	void HoldOpen(const UDreamCityData& City, const FDreamCityShopId& Shop, bool bHold);
	virtual bool IsHeldOpen(const FDreamCityShopId& Shop) const override;

	/** Whether a shop of City is open now, on the city's clock. */
	bool IsOpenNow(const UDreamCityData& City, const FDreamCityShopId& Shop) const;

	/** The doors told since the world began that their shops opened or shut, a count for the tests and stat. */
	int32 GetDoorsTold() const
	{
		return DoorsTold;
	}

	// IDreamCityShopStates
	virtual TOptional<bool> StateOf(const UDreamCityData& City, const FDreamCityShopId& Shop) const override;

	// IDreamCityAgentsSaved
	virtual FInstancedStruct CaptureAgents() const override;
	virtual void RestoreAgents(const FInstancedStruct& State) override;
	virtual FString GetAgentsKey() const override
	{
		return TEXT("Life.Shops");
	}

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	/** What a game set, by shop; and those held open. */
	TMap<FDreamCityShopId, bool> Set;
	TSet<FDreamCityShopId> Held;

	/** The hour the shops were looked at last, and the jump of the time they were told after. */
	double LookedAt = -1.0;
	int32 SeenJump = INDEX_NONE;
	int32 DoorsTold = 0;

	/** A save was taken back: every door is told on the next look. */
	bool bTellAll = false;

	/** The doors of the shops of City that opened or shut between From and To, told; every door of every city where bAll. */
	void TellDoors(double From, double To, bool bAll);

	/** The cities of the world: what their actors draw. */
	TArray<const UDreamCityData*> CitiesOfWorld() const;

	/** Tells the doors of one shop. */
	void TellShop(const UDreamCityData& City, const FDreamCityShopId& Shop);
};
