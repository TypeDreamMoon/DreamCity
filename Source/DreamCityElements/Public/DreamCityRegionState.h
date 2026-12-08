// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "Engine/DeveloperSettings.h"
#include "DreamCityRegionState.generated.h"

class UWorld;

/** How a city's regions shut (Project Settings, Dream City Regions). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Regions"))
class DREAMCITYELEMENTS_API UDreamCityRegionSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/**
	 * Whether a region shut keeps the city's own crowd out too: its blockades stopping them, the doors of its lots locked to
	 * them, as to the player and a game's characters. Off, its people go through as if nothing were shut, and only the player
	 * and a game's characters are kept out.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Regions")
	bool bBlockadesStopCrowd = true;

	virtual FName GetCategoryName() const override
	{
		return TEXT("Plugins");
	}
};

/**
 * Which of a world's regions -- what a city's blocks are each of (FDreamCityBlock::Region), the city's regions opening to
 * the player round by round (City.md, Regions) -- are open now: what a game's zones, its rounds, set
 * (UDreamCityZonesSubsystem::SetOpenZones), and what is kept shut by it asks. Game thread.
 */
class IDreamCityRegionState
{
public:
	virtual ~IDreamCityRegionState() = default;

	/** Whether Region is open to the player now. A region the state knows nothing of is open. */
	virtual bool IsRegionOpen(FName Region) const = 0;

	/** Moved on each time any region opens or shuts: what keeps something of them checks it. */
	virtual uint32 GetRegionsVersion() const = 0;

	/** Whether the blockade Blockade (FDreamCityBlockade::Id, UDreamCityData::Blockades) is closed now, as the game keeps it:
	 *  its props shown, its way shut on the navigation, and of a station's gates (Kind Gate) -- a station closed in a round --
	 *  the gates locked. A state that closes no blockade by itself keeps none closed. Moved on with GetRegionsVersion, told by
	 *  DreamCity::Regions::OnChanged. */
	virtual bool IsBlockadeClosed(const FDreamCityId& Blockade) const
	{
		return false;
	}
};

namespace DreamCity::Regions
{
	/**
	 * The world's region state: whoever keeps a world's zones sets itself as the world begins and clears it (null) as it
	 * ends, and tells OnChanged as it does. Kept by the world's key, not its address: a world gone, another made where it was
	 * finds none of its.
	 */
	DREAMCITYELEMENTS_API void SetState(const UWorld& World, IDreamCityRegionState* State);

	/** The world's region state; null where none is set: every region open. */
	DREAMCITYELEMENTS_API IDreamCityRegionState* StateOf(const UWorld& World);

	/** Whether Region is open in World: its state's say, open where it has none. */
	DREAMCITYELEMENTS_API bool IsOpen(const UWorld& World, FName Region);

	/** Whether the blockade Blockade is closed in World: its state's say, none closed where it has none. */
	DREAMCITYELEMENTS_API bool IsBlockadeClosed(const UWorld& World, const FDreamCityId& Blockade);

	/** Told after a world's regions open or shut, and as its state is set or cleared. Game thread. */
	DREAMCITYELEMENTS_API TMulticastDelegate<void(const UWorld&)>& OnChanged();

	/** What a world's zones call as they open or shut regions: OnChanged told. */
	DREAMCITYELEMENTS_API void TellChanged(const UWorld& World);
}
