// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "AI/NavigationModifier.h"
#include "NavAreas/NavArea.h"
#include "NavRelevantComponent.h"
#include "DreamCityNavigation.generated.h"

class UDreamCityData;

/** A road's carriageway on the navigation mesh: walked, and dearly, so that a way over the city keeps to its sidewalks,
 *  crossings, plazas and parks unless the road is far the shorter. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaRoad : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaRoad();
};

/** A crossing over a road on the navigation mesh: walked as the sidewalks are, and told apart from them. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaCrossing : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaCrossing();
};

/** A lift's link from one floor of ways to another: as far as it goes, and a wait to get in, as the walk graph counts a lift
 *  (FDreamCityWalkGraph::LiftWait) -- taken where it saves a long way round, not before the stairs beside it. */
UCLASS(Config = Engine)
class DREAMCITYAGENTS_API UDreamCityNavAreaLift : public UNavArea
{
	GENERATED_BODY()

public:
	UDreamCityNavAreaLift();
};

/**
 * A city on the navigation mesh: its carriageways and crossings marked on whatever navigation mesh the world builds over the
 * city -- its ground, streets and buildings, which the mesh is built on as on any other collision -- the roads dear, the
 * crossings as the sidewalks, so that a way found over it keeps off the roads: a crowd's way back to the walkways, a game's
 * own characters'. Add it to a city's actor, or to any actor with City set; the world builds the mesh where its navigation
 * bounds say, as ever.
 */
UCLASS(ClassGroup = (DreamCity), meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Navigation"))
class DREAMCITYAGENTS_API UDreamCityNavigationComponent : public UNavRelevantComponent
{
	GENERATED_BODY()

public:
	UDreamCityNavigationComponent();

	/** The baked city; none, the city of the actor it is on. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** What its carriageways -- bus lanes too -- and its crossings are on the navigation mesh. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Navigation")
	TSubclassOf<UNavArea> RoadArea;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Navigation")
	TSubclassOf<UNavArea> CrossingArea;

	/** How far above and below its surfaces it marks the mesh, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dream City|Navigation", meta = (Units = "cm", ClampMin = "1"))
	float Reach = 100.0f;

	UDreamCityData* SourceCity() const;

	/** What it marks: a modifier for each triangle of its carriageways, of RoadArea, then for each of its crossings, of
	 *  CrossingArea over what the road marked. As the navigation mesh is given it (GetNavigationData). */
	void GatherAreas(TArray<FAreaNavModifier>& Out) const;

	/** Tells the navigation mesh again: of a city baked anew, or another set. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Navigation")
	void Refresh();

	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;
	virtual void CalcAndCacheBounds() const override;
};
