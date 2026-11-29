// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityRegionState.h"
#include "Subsystems/WorldSubsystem.h"

#include "DreamCityZonesSubsystem.generated.h"

/**
 * Which of a world's regions are open to the player now, as a game's rounds open them (Navigation.md, Regions): the world's
 * region state (DreamCity::Regions), which the doors of a region shut and its ways out ask of. Every region open until a game
 * says which are; then those alone, and a block of no region always. Game thread.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityZonesSubsystem : public UWorldSubsystem, public IDreamCityRegionState
{
	GENERATED_BODY()

public:
	static UDreamCityZonesSubsystem* Get(const UObject* Context);

	/** Opens these regions, by the names the city's .dct gives them, and shuts every other: what is kept shut by them told
	 *  (DreamCity::Regions::OnChanged). */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Regions")
	void SetOpenZones(const TArray<FName>& Zones);

	/** Opens every region again, as before a game said which are. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Regions")
	void OpenAllZones();

	/** The regions open now, sorted; empty where every one is (AreAllOpen). */
	UFUNCTION(BlueprintPure, Category = "Dream City|Regions")
	TArray<FName> GetOpenZones() const;

	/** Whether no game has said which regions are open: every one is. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Regions")
	bool AreAllOpen() const
	{
		return bAllOpen;
	}

	virtual bool IsRegionOpen(FName Region) const override;

	virtual uint32 GetRegionsVersion() const override
	{
		return Version;
	}

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

private:
	void Changed();

	TSet<FName> Open;
	bool bAllOpen = true;
	uint32 Version = 0;
};
