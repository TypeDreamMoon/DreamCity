// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "DreamCityDrivingSubsystem.generated.h"

class ADreamCityVehicle;
class FDreamCityDrivingCallback;
class FPhysScene_Chaos;

/**
 * Drives a world's Dream City vehicles that are bodies, each step of its physics scene: before the scene steps, what each
 * vehicle's inputs are and whether it stands on its wheels is handed to it, and each step it takes -- one or more a frame,
 * on whichever thread it runs -- pushes the bodies by them, for that step's length. With physics stepped at a fixed rate
 * (Project Settings, Physics: Tick Physics Async, or substepping), a body is driven the same however fast the frames come.
 */
UCLASS()
class DREAMCITYTRAFFIC_API UDreamCityDrivingSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** The world's, of whatever is in it; null where there is none. */
	static UDreamCityDrivingSubsystem* Get(const UObject* WorldContext);

	/** Drives Vehicle each step of the physics scene from now on, until it is let go. */
	void Drive(ADreamCityVehicle* Vehicle);
	void LetGo(ADreamCityVehicle* Vehicle);

	/** How many it drives. */
	int32 NumDriven() const
	{
		return Driven.Num();
	}

	virtual void Deinitialize() override;

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	/** Before the physics scene steps: each vehicle driven made ready, and what it is driven by handed to the steps. */
	void HandOver(FPhysScene_Chaos* Scene, float DeltaSeconds);

	/** The physics scene's steps' part, made as the first vehicle is driven. */
	void Begin();
	void End();

	TArray<TWeakObjectPtr<ADreamCityVehicle>> Driven;
	FDreamCityDrivingCallback* Callback = nullptr;
	FPhysScene_Chaos* Scene = nullptr;
	FDelegateHandle PreTick;
};
