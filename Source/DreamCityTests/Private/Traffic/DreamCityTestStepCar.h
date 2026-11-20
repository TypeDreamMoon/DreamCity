// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityVehicle.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "DreamCityTestStepCar.generated.h"

/**
 * The traffic's own vehicle, for the tests, minding when in its world's frame it is told its mode: whether while the
 * physics step may be running -- its world ticking its StartPhysics or DuringPhysics group, or its EndPhysics one before
 * the step is done (after it, hits are told) -- when a Chaos vehicle's physics is not to be made again.
 */
UCLASS(NotBlueprintable)
class ADreamCityTestStepCar : public ADreamCityVehicle
{
	GENERATED_BODY()

public:
	virtual void SetTrafficMode(const EDreamCityVehicleMode InMode, const FVector& Velocity) override
	{
		const UWorld* World = GetWorld();
		const FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
		const bool bInStep = World && World->bInTick && (World->TickGroup == TG_StartPhysics || World->TickGroup == TG_DuringPhysics
			|| (World->TickGroup == TG_EndPhysics && Scene && Scene->AreAnyTasksPending()));
		++Told;
		ToldBodies += InMode == EDreamCityVehicleMode::Physics ? 1 : 0;
		ToldAway += InMode == EDreamCityVehicleMode::Stored ? 1 : 0;
		if (bInStep)
		{
			++ToldInStep;
			StepGroup = World->TickGroup;
		}
		Super::SetTrafficMode(InMode, Velocity);
	}

	/** How many times it has been told its mode, how many of them to be a body and how many to be put away; how many while
	 *  the physics step may be running, and the tick group the last of those was told in. */
	int32 Told = 0;
	int32 ToldBodies = 0;
	int32 ToldAway = 0;
	int32 ToldInStep = 0;
	TEnumAsByte<ETickingGroup> StepGroup = TG_MAX;
};
