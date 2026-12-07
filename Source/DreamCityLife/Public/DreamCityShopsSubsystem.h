// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityAgentsState.h"
#include "DreamCityLife.h"
#include "DreamCitySpotUser.h"
#include "StructUtils/InstancedStruct.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityShopsSubsystem.generated.h"

class UDreamCityData;

DREAMCITYLIFE_API DECLARE_LOG_CATEGORY_EXTERN(LogDreamCityLife, Log, All);

namespace DreamCity::Life
{
	/** A piece of a shop shown by its hours (EDreamCityShown::Closed, Open): its identity, its mesh and materials, and whether
	 *  it is shown while the shop is shut. */
	struct FShutterPiece
	{
		FDreamCityId Piece;
		FString Mesh;
		TArray<FString> Materials;
		bool bWhileShut = true;
	};

	/** How a piece shown by its shop's hours is drawn otherwise than its hours have it: hidden, or drawn down. */
	enum class EShutterDrawn : uint8
	{
		Hidden,
		Down,
	};
}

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
 *
 * Its shutters (Life.md, Shutters) roll up and down by its hours in their material, at no cost here; only where a game has a
 * shop open or shut otherwise, or holds it open, are they drawn otherwise: hidden while it is up against its hours
 * (UDreamCityInteractionSubsystem::HidePiece), drawn down in a material that keeps no hours while it is shut in them
 * (ReskinPiece), and put back as its hours have it again.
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

	/**
	 * Whether User is a shop's staff at work at Shop of City at Hour (Life.md, Routines): someone of a crowd whose routine is a
	 * shop's staff, at this shop, from BeforeOpen before it opens to AfterClose after it shuts (UDreamCityCrowdComponent::
	 * IsOnShift). What lets them in at its door from outside while it is shut, the shops' layer's and the interiors'.
	 */
	bool IsOnShift(const UDreamCityData& City, const FDreamCityShopId& Shop, const FDreamCitySpotUser& User, double Hour) const;

	/** The doors told since the world began that their shops opened or shut, a count for the tests and stat. */
	int32 GetDoorsTold() const
	{
		return DoorsTold;
	}

	/** How many shutters are drawn otherwise than their shops' hours have them now: hidden, and drawn down. */
	int32 NumShuttersHidden() const;
	int32 NumShuttersDown() const;

	/** Who hides and draws again the shutters it draws otherwise (UDreamCityInteractionSubsystem::HidePiece). */
	static const FName ShuttersOwner;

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

	/** Whether every shop was open at every hour as last looked at (FDreamCityAmbience::bShopsAlwaysOpen). */
	bool bAllOpenSeen = false;

	/** The doors of the shops of City that opened or shut between From and To, told; every door of every city where bAll. */
	void TellDoors(double From, double To, bool bAll);

	/** The cities of the world: what their actors draw. */
	TArray<const UDreamCityData*> CitiesOfWorld() const;

	/** Tells the doors of one shop. */
	void TellShop(const UDreamCityData& City, const FDreamCityShopId& Shop);

	using FShutterPiece = DreamCity::Life::FShutterPiece;
	using EShutterDrawn = DreamCity::Life::EShutterDrawn;

	/** By city, the pieces shown by their shops' hours, by their lots: made as a city is first asked of. */
	TMap<TObjectKey<UDreamCityData>, TMap<FDreamCityId, TArray<FShutterPiece>>> Shutters;

	/** The pieces drawn otherwise, of each city: hidden, or drawn down. */
	TMap<TPair<TObjectKey<UDreamCityData>, FDreamCityId>, EShutterDrawn> Drawn;

	/** The round the pieces were drawn otherwise in: a new round puts every piece back. */
	int32 DrawnRound = INDEX_NONE;

	/** The pieces of the shop of City's Lot shown by its hours. */
	const TArray<FShutterPiece>* ShuttersOf(const UDreamCityData& City, const FDreamCityId& Lot);

	/** Draws a shop's shutters as it is now: as their material has them, or hidden, or down. */
	void DrawShutters(const UDreamCityData& City, const FDreamCityShopId& Shop, double Hour);

	/** Draws again every shop's shutters a game has otherwise, or holds open, or that are drawn otherwise. */
	void DrawShuttersOtherwise(double Hour);
};
