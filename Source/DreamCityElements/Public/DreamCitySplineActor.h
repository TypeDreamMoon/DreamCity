// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCitySplineActor.generated.h"

class USplineComponent;

/**
 * A road, a coast or an area drawn in the level for a city to read. A .dct names it by its outliner folder and label,
 * spline("Island/Coast"); splines("Island/Arterials") reads every one in a folder. Its identity is SourceId, not its
 * name or its points: renaming, moving or reshaping it keeps every block and lot that hangs off it.
 *
 * A copy is a new road. The id is not copied (NonPIEDuplicateTransient), and a copy that arrives with one anyway --
 * pasted, or duplicated some other way -- is issued a new one when it registers. Play-in-editor keeps the id: the
 * copy there stands for the same road.
 */
UCLASS(ClassGroup = DreamCity, meta = (DisplayName = "Dream City Spline"))
class DREAMCITYELEMENTS_API ADreamCitySplineActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCitySplineActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<USplineComponent> Spline;

	UPROPERTY(VisibleAnywhere, NonPIEDuplicateTransient, Category = "Dream City")
	FGuid SourceId;

	virtual void PostRegisterAllComponents() override;
	virtual void UnregisterAllComponents(bool bForReregister = false) override;
};

/**
 * Every Dream City spline in a world, by id. An actor that registers without an id, or with one another actor
 * already has, is issued a new one -- unless it was loaded from disk and the other was not, in which case the other
 * is: of two roads that share an id, the one made in this session gives way, so which keeps it never depends on the
 * order things load in. Two loaded from disk keep theirs; the compile reports them (DCT8004).
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCitySourceRegistry : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	void Register(ADreamCitySplineActor& Actor);
	void Unregister(const ADreamCitySplineActor& Actor);

	/** The actors holding Id. */
	TArray<ADreamCitySplineActor*> Find(const FGuid& Id) const;

private:
	TMap<FGuid, TArray<TWeakObjectPtr<ADreamCitySplineActor>>> Actors;

	void Issue(ADreamCitySplineActor& Actor);
};
