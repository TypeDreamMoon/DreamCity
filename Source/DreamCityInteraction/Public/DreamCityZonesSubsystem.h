// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityRegionState.h"
#include "DreamCityRegions.h"
#include "Subsystems/WorldSubsystem.h"

#include "DreamCityZonesSubsystem.generated.h"

class UDreamCityData;

/**
 * Which of a world's regions are open to the player now, as a game's rounds open them (Navigation.md, Regions): the world's
 * region state (DreamCity::Regions), which the doors of a region shut and its ways out ask of. Every region open until a game
 * says which are; then those alone, and a block of no region always -- though what stands between a city's ground of no region
 * and its regions keeps to the round that ground opens in (IsNoneOpen).
 *
 * And which of its cities' blockades are closed (UDreamCityData::Blockades; Navigation.md, Blockades): any not between two
 * regions both open -- shut on the way into a region shut, and between two shut, lest a way round goes through them. Each closed
 * marked on the world's navigation (UDreamCityNavAreaBlockade), as the regions open and shut and as the world begins; what
 * else keeps to them -- a blockade's props, the crowd's walk edges, a station's gates -- asks IsBlockadeClosed as it is told.
 * Game thread.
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

	/** Shuts a blockade of a city's by its identity, whatever its regions -- a station's gates, which stand between its region
	 *  and none (Navigation.md, Blockades) -- or lets it be as its regions say again. What is kept shut by it told. */
	void SetBlockadeShut(const FDreamCityId& Blockade, bool bShut);

	/** Shuts each blockade of the station named Station -- its gates, or with none the foot of each of its ways out -- or
	 *  lets them be as their region says again. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Regions")
	void SetStationShut(FName Station, bool bShut);

	/** The world's cities' blockades closed now. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Regions")
	TArray<FDreamCityBlockade> GetClosedBlockades() const;

	/** Whether Blockade, of City's, is closed now: not between two regions both open, or shut by its identity -- the ground
	 *  of no region, on one side, open as IsNoneOpen says. A gate's, between its station's region and none, closed only with
	 *  its region or shut so. */
	bool IsClosed(const UDreamCityData& City, const FDreamCityBlockade& Blockade) const;

	/** Whether City's ground of no region is open now: once the rounds have come to the one it opens in (UDreamCityData::
	 *  NoneOpens, DreamCity::Regions::IsNoneOpen); always while every region is. */
	bool IsNoneOpen(const UDreamCityData& City) const;

	/** Each of City's blockades closed now. */
	void ForEachClosedBlockade(const UDreamCityData& City, TFunctionRef<void(const FDreamCityBlockade&)> Visit) const;

	/** Marks the closed blockades on the world's navigation again: for a city that came into the world after it began. */
	void Remark();

	/** The ground open now (Navigation.md, How far is open): the outlines of the world's cities' regions open, each region's as
	 *  the city keeps it -- its blocks between road centrelines put together, holes and all -- two regions next to each other
	 *  apart. Every region's while every one is open. */
	TArray<FDreamCityArea> GetOpenOutline() const;

	/** How far the farthest of the ground open now lies from Point, cm, level: where a round's sweep starts closing in from. 0
	 *  where none is open, or a city has no regions. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Regions")
	double FarthestOpenFrom(FVector Point) const;

	/** Whether Point is on the ground open now -- in a block of a region open, or of none once its city's ground of no region
	 *  is (IsNoneOpen) -- and, where the world's navigation has worked out
	 *  what reaches what, reaches the anchor named Anchor (City.md, Anchors) as the public walks: false of a place open but cut
	 *  off from it. A city of no regions is open all over. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Regions")
	bool IsOpenAt(FVector Point, FName Anchor = TEXT("CLOCK_TOWER")) const;

	virtual bool IsRegionOpen(FName Region) const override;
	virtual bool IsBlockadeClosed(const FDreamCityId& Blockade) const override;

	virtual uint32 GetRegionsVersion() const override
	{
		return Version;
	}

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

private:
	void Changed();

	/** The world's cities, as their actors draw them. */
	TArray<const UDreamCityData*> Cities() const;

	TSet<FName> Open;
	TSet<FDreamCityId> Shut;
	bool bAllOpen = true;
	uint32 Version = 0;
};
