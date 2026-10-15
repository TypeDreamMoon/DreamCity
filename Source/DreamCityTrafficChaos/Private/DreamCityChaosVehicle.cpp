// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityChaosVehicle.h"

#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"

ADreamCityChaosVehicle::ADreamCityChaosVehicle(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	AutoPossessAI = EAutoPossessAI::Disabled;
	Exterior = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Exterior"));
	Exterior->SetupAttachment(GetMesh());
	Exterior->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Exterior->SetCanEverAffectNavigation(false);
	if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
	{
		// The traffic drives it with no controller of its own.
		Movement->SetRequiresControllerForInputs(false);
	}
}

UChaosWheeledVehicleMovementComponent* ADreamCityChaosVehicle::GetWheeledMovement() const
{
	return Cast<UChaosWheeledVehicleMovementComponent>(GetVehicleMovementComponent());
}

void ADreamCityChaosVehicle::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	if (Exterior && Exterior->GetSkeletalMeshAsset())
	{
		Exterior->SetLeaderPoseComponent(GetMesh());
	}
}

UPrimitiveComponent* ADreamCityChaosVehicle::GetTrafficBody() const
{
	return GetMesh();
}

FTransform ADreamCityChaosVehicle::GetTrafficOffset() const
{
	return FTransform(RoadOffset);
}

double ADreamCityChaosVehicle::GetTrafficWheelBase() const
{
	return WheelBase;
}

void ADreamCityChaosVehicle::SetDriveInputs(const FDreamCityDriveInputs& Inputs)
{
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (!Movement || Mode != EDreamCityVehicleMode::Physics)
	{
		return;
	}
	Movement->SetThrottleInput(FMath::Clamp(Inputs.Throttle, 0.0f, 1.0f));
	Movement->SetBrakeInput(FMath::Clamp(Inputs.Brake, 0.0f, 1.0f));
	Movement->SetSteeringInput(FMath::Clamp(Inputs.Steering, -1.0f, 1.0f));
	Movement->SetHandbrakeInput(Inputs.bHandbrake);
}

void ADreamCityChaosVehicle::SetTrafficMode(const EDreamCityVehicleMode InMode, const FVector& Velocity)
{
	Mode = InMode;
	USkeletalMeshComponent* Body = GetMesh();
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	if (Movement)
	{
		Movement->SetThrottleInput(0.0f);
		Movement->SetSteeringInput(0.0f);
		Movement->SetBrakeInput(Mode == EDreamCityVehicleMode::Physics ? 0.0f : 1.0f);
		Movement->SetHandbrakeInput(false);
	}
	switch (Mode)
	{
	case EDreamCityVehicleMode::Stored:
		Body->SetSimulatePhysics(false);
		SetActorEnableCollision(false);
		SetActorHiddenInGame(true);
		break;
	case EDreamCityVehicleMode::Kinematic:
		Body->SetSimulatePhysics(false);
		SetActorEnableCollision(true);
		SetActorHiddenInGame(false);
		break;
	case EDreamCityVehicleMode::Physics:
		SetActorEnableCollision(true);
		SetActorHiddenInGame(false);
		Body->SetSimulatePhysics(true);
		if (Movement)
		{
			Movement->ResetVehicle();
			Movement->SetSleeping(false);
		}
		Body->SetPhysicsLinearVelocity(Velocity);
		Body->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
		break;
	}
}
