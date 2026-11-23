// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCitySpotUser.h"
#include "SmartObjectRuntime.h"
#include "SmartObjectTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCitySmartObjectsSubsystem.generated.h"

class UDreamCityInteractionSubsystem;
class UDreamCitySmartObjectDefinitions;
class USmartObjectSubsystem;
struct FDreamCityFoundSpot;

/**
 * The points of a game's cities near its players as the engine's Smart Objects, a slot each (UDreamCitySmartObjectsSettings):
 * made as they come within Radius, MaxPerFrame a frame, the nearest first, and gone as they leave it -- unless someone holds
 * one through the Smart Objects, which stays. Dream City's table of who holds what (UDreamCityInteractionSubsystem) is the
 * truth, the Smart Objects shown it:
 *  - a point anyone holds otherwise -- someone of a crowd, a player -- or taken with another of its piece is claimed by Dream
 *    City (FDreamCitySmartObjectMirror), and nobody takes it through them;
 *  - a slot a game's code claims, uses and lets go of is reserved, taken and let go of in the table as theirs
 *    (FDreamCitySmartObjectUser, an actor's, or the slot's own), their reservation kept as long as their claim;
 *  - one the table will not have them hold (DCI1023), or that is no longer theirs in it -- someone before them took it -- and
 *    one gone off, its piece knocked over, carried or broken: its Smart Object made again, whoever held it told so by the
 *    engine as their claim is lost;
 *  - one whose piece is moved goes with it.
 */
UCLASS()
class DREAMCITYSMARTOBJECTS_API UDreamCitySmartObjectsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The subsystem of the world Context is in; null in one that has none -- the editor's own. */
	static UDreamCitySmartObjectsSubsystem* Get(const UObject* Context);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Made from the project's settings; another's in their place -- a test's, a tool's -- or none for theirs again. */
	void SetDefinitions(const UDreamCitySmartObjectDefinitions* InDefinitions);

	/** Where the points are made round in place of the players' views -- a test's, a tool's; none for the players' again. */
	void SetViewers(TOptional<TArray<FVector>> InViewers);

	/** How far round each viewer, cm, and how many a frame at most: the settings', or as set. */
	double Radius = 4000.0;
	int32 MaxPerFrame = 50;

	/** The Smart Object and slot of a point, where it has one now. */
	FSmartObjectHandle HandleOf(const FDreamCitySpotRef& Spot) const;
	FSmartObjectSlotHandle SlotOf(const FDreamCitySpotRef& Spot) const;

	/** The point of a Smart Object made of one; an invalid one for none. */
	FDreamCitySpotRef SpotOf(FSmartObjectHandle Handle) const;

	/** Who holds a point through the Smart Objects; nobody for none. */
	FDreamCitySpotUser UserOf(const FDreamCitySpotRef& Spot) const;

	/** How many points are Smart Objects now, and how many of those someone holds through them. */
	int32 Num() const
	{
		return Objects.Num();
	}

	int32 NumHeld() const;

	/** "12 points as Smart Objects, 1 held through them, 3 claimed for Dream City" (DreamCity.SmartObjects.Report). */
	FString Report() const;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	struct FObject
	{
		FSmartObjectHandle Handle;
		FSmartObjectSlotHandle Slot;
		FTransform At;
		/** Dream City's claim of its slot, for whoever holds its point otherwise. */
		FSmartObjectClaimHandle Mirror;
		/** Who holds it through the Smart Objects, and whether in use. */
		FDreamCitySpotUser User;
		bool bUsed = false;
	};

	TMap<FDreamCitySpotRef, FObject> Objects;
	TMap<FSmartObjectHandle, FDreamCitySpotRef> ByHandle;

	/** Those to be made again: their holders through the Smart Objects put out. */
	TSet<FDreamCitySpotRef> ToRemake;

	TWeakObjectPtr<const UDreamCitySmartObjectDefinitions> Definitions;
	bool bOwnDefinitions = false;
	TOptional<TArray<FVector>> Viewers;

	double NextLook = 0.0;
	bool bSaidNoRuntime = false;
	bool bSaidNoDefinitions = false;
	double SaidFull = -1.0e9;
	TSet<FString> SaidMissing;

	UDreamCityInteractionSubsystem* Interaction() const;
	USmartObjectSubsystem* Engine() const;
	const UDreamCitySmartObjectDefinitions* DefinitionsNow();
	void ViewersNow(TArray<FVector>& Out) const;

	/** The points within Radius made, those gone from it let go of, each moved with its piece. */
	void Look(USmartObjectSubsystem& Engine, UDreamCityInteractionSubsystem& Table, const UDreamCitySmartObjectDefinitions& Library);

	/** Each point's slot as the table says, and its holder's reservation kept. */
	void Show(USmartObjectSubsystem& Engine, UDreamCityInteractionSubsystem& Table);

	bool Make(USmartObjectSubsystem& Engine, const UDreamCitySmartObjectDefinitions& Library, const FDreamCityFoundSpot& Found);

	/** Its Smart Object gone: whoever holds it through them let go of in the table, and told by the engine their claim is lost. */
	void Unmake(USmartObjectSubsystem* Engine, UDreamCityInteractionSubsystem* Table, const FDreamCitySpotRef& Spot);

	void HearObject(const FSmartObjectEventData& Event);

	/** Who claims a slot, as Dream City knows them, by the user data they claimed it with. */
	static FDreamCitySpotUser ClaimerOf(FConstStructView Payload, const FSmartObjectSlotHandle& Slot);
};
