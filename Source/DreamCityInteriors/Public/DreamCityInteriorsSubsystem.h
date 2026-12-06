// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDoorLocks.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityInteriorsSubsystem.generated.h"

class UDreamCityInteriorComponent;

/**
 * A world's shops' rooms (City.md, Rooms): as the world begins play, a room component (UDreamCityInteriorComponent) on each of
 * its city actors whose city has rooms; and the one rule of the interiors' layer of its doors (EDreamCityDoorLayer::Interior),
 * asking each room component in turn.
 */
UCLASS()
class DREAMCITYINTERIORS_API UDreamCityInteriorsSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDreamCityInteriorsSubsystem* Get(const UObject* Context);

	/** A room component answers for its city's doors from now on, and no longer. */
	void Add(UDreamCityInteriorComponent& Component);
	void Remove(UDreamCityInteriorComponent& Component);

	/** What the room components say of a door: the first that says anything. */
	TOptional<EDreamCityDoorAccess> AccessOf(const FDreamCityDoorQuery& Query) const;

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	TArray<TWeakObjectPtr<UDreamCityInteriorComponent>> Components;
	TSharedPtr<IDreamCityDoorRule> Rule;
};
