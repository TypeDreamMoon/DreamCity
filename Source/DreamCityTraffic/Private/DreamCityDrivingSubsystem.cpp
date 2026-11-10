// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDrivingSubsystem.h"

#include "Chaos/SimCallbackInput.h"
#include "Chaos/SimCallbackObject.h"
#include "Components/BoxComponent.h"
#include "DreamCityVehicle.h"
#include "Engine/World.h"
#include "PBDRigidsSolver.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PhysicsProxy/SingleParticlePhysicsProxy.h"

/** A body to drive, as the frame before the physics scene's steps left it. */
struct FDreamCityDrivenBody
{
	Chaos::FSingleParticlePhysicsProxy* Proxy = nullptr;
	FDreamCityDriveInputs Inputs;
	FDreamCityBodyDriving Driving;
};

/** What the steps after a frame drive: the bodies on their wheels. */
struct FDreamCityDrivingInput : public Chaos::FSimCallbackInput
{
	TArray<FDreamCityDrivenBody> Bodies;

	void Reset()
	{
		Bodies.Reset();
	}
};

/** Each step of the physics scene, before it simulates: each body pushed by its inputs for the step's length. */
class FDreamCityDrivingCallback : public Chaos::TSimCallbackObject<FDreamCityDrivingInput>
{
public:
	virtual FName GetFNameForStatId() const override
	{
		const static FLazyName StaticName("FDreamCityDrivingCallback");
		return StaticName;
	}

private:
	virtual void OnPreSimulate_Internal() override
	{
		const FDreamCityDrivingInput* Input = GetConsumerInput_Internal();
		const double Seconds = GetDeltaTime_Internal();
		if (!Input || Seconds <= 0.0)
		{
			return;
		}
		for (const FDreamCityDrivenBody& Body : Input->Bodies)
		{
			// A body taken out of the scene since has no handle on this side of it.
			Chaos::FRigidBodyHandle_Internal* Handle = Body.Proxy ? Body.Proxy->GetPhysicsThreadAPI() : nullptr;
			if (!Handle || (Handle->ObjectState() != Chaos::EObjectStateType::Dynamic && Handle->ObjectState() != Chaos::EObjectStateType::Sleeping))
			{
				continue;
			}
			FVector Linear;
			FVector Angular;
			Body.Driving.Push(Body.Inputs, FTransform(Handle->R(), Handle->X()), Handle->V(), Handle->W(), Seconds, Linear, Angular);
			if (Linear.IsNearlyZero() && Angular.IsNearlyZero())
			{
				continue;
			}
			// So much faster for so long, added to what else pushes it this step.
			Handle->SetLinearImpulse(Handle->LinearImpulseVelocity() + Linear * Seconds, /*bIsVelocity*/ true);
			Handle->SetAngularImpulse(Handle->AngularImpulseVelocity() + Angular * Seconds, /*bIsVelocity*/ true);
		}
	}
};

UDreamCityDrivingSubsystem* UDreamCityDrivingSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityDrivingSubsystem>() : nullptr;
}

bool UDreamCityDrivingSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE || WorldType == EWorldType::Editor;
}

void UDreamCityDrivingSubsystem::Drive(ADreamCityVehicle* Vehicle)
{
	if (!Vehicle)
	{
		return;
	}
	Begin();
	Driven.AddUnique(Vehicle);
}

void UDreamCityDrivingSubsystem::LetGo(ADreamCityVehicle* Vehicle)
{
	Driven.Remove(Vehicle);
}

void UDreamCityDrivingSubsystem::Begin()
{
	if (Callback)
	{
		return;
	}
	UWorld* World = GetWorld();
	FPhysScene_Chaos* Physics = World ? World->GetPhysicsScene() : nullptr;
	if (!Physics || !Physics->GetSolver())
	{
		return;
	}
	Scene = Physics;
	Callback = Scene->GetSolver()->CreateAndRegisterSimCallbackObject_External<FDreamCityDrivingCallback>();
	PreTick = Scene->OnPhysScenePreTick.AddUObject(this, &UDreamCityDrivingSubsystem::HandOver);
}

void UDreamCityDrivingSubsystem::End()
{
	if (Scene)
	{
		Scene->OnPhysScenePreTick.Remove(PreTick);
		if (Callback && Scene->GetSolver())
		{
			Scene->GetSolver()->UnregisterAndFreeSimCallbackObject_External(Callback);
		}
	}
	Callback = nullptr;
	Scene = nullptr;
	PreTick.Reset();
}

void UDreamCityDrivingSubsystem::Deinitialize()
{
	End();
	Driven.Reset();
	Super::Deinitialize();
}

void UDreamCityDrivingSubsystem::HandOver(FPhysScene_Chaos* InScene, const float DeltaSeconds)
{
	if (!Callback)
	{
		return;
	}
	FDreamCityDrivingInput* Input = Callback->GetProducerInputData_External();
	Input->Reset();
	Driven.RemoveAll([](const TWeakObjectPtr<ADreamCityVehicle>& Each) { return !Each.IsValid(); });
	for (const TWeakObjectPtr<ADreamCityVehicle>& Each : Driven)
	{
		ADreamCityVehicle* Vehicle = Each.Get();
		if (!Vehicle->PrepareToDrive())
		{
			continue;
		}
		const FBodyInstance* Instance = Vehicle->Body->GetBodyInstance();
		if (!Instance || !Instance->GetPhysicsActor())
		{
			continue;
		}
		FDreamCityDrivenBody& Body = Input->Bodies.AddDefaulted_GetRef();
		Body.Proxy = Instance->GetPhysicsActor();
		Body.Inputs = Vehicle->GetInputs();
		Body.Driving = Vehicle->GetBodyDriving();
	}
}
