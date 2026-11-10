// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityVehicle.h"

#include "Components/BoxComponent.h"
#include "DreamCityDrivingSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/World.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

namespace DreamCityVehiclePrivate
{
	/** How far below its body a vehicle looks for the road, beyond its own half height, cm. */
	constexpr double GroundReach = 40.0;

	/** The share of its speed the air takes a second, on its wheels. */
	constexpr float BodyDamping = 0.05f;
}

using DreamCityVehiclePrivate::BodyDamping;

void FDreamCityBodyDriving::Push(const FDreamCityDriveInputs& Inputs, const FTransform& Frame, const FVector& Velocity, const FVector& Turning,
	const double Seconds, FVector& OutLinear, FVector& OutAngular) const
{
	OutLinear = FVector::ZeroVector;
	OutAngular = FVector::ZeroVector;
	if (Seconds <= 0.0)
	{
		return;
	}
	const FVector Forward = Frame.GetUnitAxis(EAxis::X);
	const FVector Right = Frame.GetUnitAxis(EAxis::Y);
	const FVector Up = Frame.GetUnitAxis(EAxis::Z);
	const double Along = FVector::DotProduct(Velocity, Forward);
	const double Across = FVector::DotProduct(Velocity, Right);

	// Along: throttle, brake -- never past standing still -- and rolling.
	double Ahead = Inputs.Throttle * Acceleration - Along * RollingResistance;
	if (Inputs.Brake > 0.0f || Inputs.bHandbrake)
	{
		const double Stop = FMath::Abs(Along) / Seconds;
		Ahead -= FMath::Sign(Along) * FMath::Min(FMath::Max(Inputs.Brake, Inputs.bHandbrake ? 0.5f : 0.0f) * Braking, Stop);
	}
	// Across: the road's grip, as much of it as it has; less with the handbrake, so it slides.
	const double Hold = Inputs.bHandbrake ? Grip / 3.0 : Grip;
	OutLinear = Forward * Ahead + Right * FMath::Clamp(-Across / Seconds, -Hold, Hold);

	// Turning about its up, as its speed and its wheels' angle say.
	const double Wanted = Along / WheelBase * FMath::Tan(Inputs.Steering * MaxSteerAngle);
	OutAngular = Up * FMath::Clamp((Wanted - FVector::DotProduct(Turning, Up)) * SteerResponse, -MaxTurnChange, MaxTurnChange);
}

ADreamCityVehicle::ADreamCityVehicle()
{
	// Driven by the physics scene's steps, not its own tick.
	PrimaryActorTick.bCanEverTick = false;
	AutoPossessAI = EAutoPossessAI::Disabled;

	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	Body->SetBoxExtent(FVector(225.0, 90.0, 75.0));
	Body->SetCollisionProfileName(UCollisionProfile::Vehicle_ProfileName);
	Body->SetNotifyRigidBodyCollision(true);
	Body->SetLinearDamping(DreamCityVehiclePrivate::BodyDamping);
	Body->SetAngularDamping(1.0f);
	Body->SetCanEverAffectNavigation(false);
	Body->SetMobility(EComponentMobility::Movable);
	RootComponent = Body;

	Look = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Look"));
	Look->SetupAttachment(Body);
	Look->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Look->SetCanEverAffectNavigation(false);
}

void ADreamCityVehicle::SetInputs(const FDreamCityDriveInputs& InInputs)
{
	Inputs = InInputs;
	Inputs.Throttle = FMath::Clamp(Inputs.Throttle, -1.0f, 1.0f);
	Inputs.Brake = FMath::Clamp(Inputs.Brake, 0.0f, 1.0f);
	Inputs.Steering = FMath::Clamp(Inputs.Steering, -1.0f, 1.0f);
}

void ADreamCityVehicle::SetDriveInputs(const FDreamCityDriveInputs& InInputs)
{
	SetInputs(InInputs);
}

UPrimitiveComponent* ADreamCityVehicle::GetTrafficBody() const
{
	return Body;
}

FTransform ADreamCityVehicle::GetTrafficOffset() const
{
	return FTransform(FVector(0.0, 0.0, Body->GetUnscaledBoxExtent().Z));
}

double ADreamCityVehicle::GetTrafficWheelBase() const
{
	return WheelBase;
}

double ADreamCityVehicle::GetTrafficMaxSteerAngle() const
{
	return MaxSteerAngle;
}

void ADreamCityVehicle::SetTrafficLook(UStaticMesh* Mesh, const FTransform& Placement, const FVector& Size)
{
	Body->SetBoxExtent(Size * 0.5);
	Look->SetStaticMesh(Mesh);
	// Placed in the traffic's frame, its middle on the road; the body's middle is half its height above that.
	Look->SetRelativeTransform(Placement * FTransform(FVector(0.0, 0.0, -Size.Z * 0.5)));
	// Weighted low, so that it leans in a turn rather than rolls.
	Body->SetCenterOfMass(FVector(0.0, 0.0, -Size.Z * 0.3));
}

void ADreamCityVehicle::SetTrafficMode(const EDreamCityVehicleMode InMode, const FVector& Velocity)
{
	Mode = InMode;
	Inputs = FDreamCityDriveInputs();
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
		if (!Slippery)
		{
			Slippery = NewObject<UPhysicalMaterial>(this);
			Slippery->Friction = 0.0f;
			Slippery->StaticFriction = 0.0f;
			Slippery->FrictionCombineMode = EFrictionCombineMode::Min;
			Slippery->bOverrideFrictionCombineMode = true;
			Slippery->Restitution = 0.1f;
			// Made into the physics scene's material when first used, as it is now.
			Body->SetPhysMaterialOverride(Slippery);
		}
		Body->SetSimulatePhysics(true);
		Body->SetMassOverrideInKg(NAME_None, Mass, true);
		// A body that begins to move lying in another is pushed out of it slowly, and a fast one is not let through.
		Body->SetMaxDepenetrationVelocity(NAME_None, MaxPushOut);
		Body->SetUseCCD(true);
		Body->SetLinearDamping(BodyDamping);
		Body->SetPhysicsLinearVelocity(Velocity);
		Body->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
		break;
	}
	// A body is driven each step of the physics scene; anything else not.
	if (UDreamCityDrivingSubsystem* Driving = UDreamCityDrivingSubsystem::Get(this))
	{
		if (Mode == EDreamCityVehicleMode::Physics)
		{
			Driving->Drive(this);
		}
		else
		{
			Driving->LetGo(this);
		}
	}
}

bool ADreamCityVehicle::IsOnItsWheels() const
{
	const UWorld* World = GetWorld();
	const FTransform Frame = Body->GetComponentTransform();
	if (!World || Frame.GetUnitAxis(EAxis::Z).Z < 0.7)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(DreamCityVehicleGround), false, this);
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_WorldStatic);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	FHitResult Hit;
	const FVector From = Frame.GetLocation();
	const FVector To = From - FVector::UpVector * (Body->GetScaledBoxExtent().Z + DreamCityVehiclePrivate::GroundReach);
	return World->LineTraceSingleByObjectType(Hit, From, To, Objects, Params);
}

FDreamCityBodyDriving ADreamCityVehicle::GetBodyDriving() const
{
	FDreamCityBodyDriving Driving;
	Driving.Acceleration = Acceleration;
	Driving.Braking = Braking;
	Driving.Grip = Grip;
	Driving.WheelBase = FMath::Max(WheelBase, 1.0f);
	Driving.MaxSteerAngle = FMath::DegreesToRadians(MaxSteerAngle);
	Driving.SteerResponse = SteerResponse;
	Driving.RollingResistance = RollingResistance;
	Driving.MaxTurnChange = MaxTurnChange;
	return Driving;
}

bool ADreamCityVehicle::PrepareToDrive()
{
	using namespace DreamCityVehiclePrivate;
	if (Mode != EDreamCityVehicleMode::Physics || !Body->IsSimulatingPhysics())
	{
		return false;
	}
	// Off its wheels no road holds it, and its body slides on nothing: it is slowed as if dragged.
	const bool bOnWheels = IsOnItsWheels();
	Body->SetLinearDamping(bOnWheels ? BodyDamping : OffWheelsDamping);
	return bOnWheels;
}

void ADreamCityVehicle::EndPlay(const EEndPlayReason::Type Reason)
{
	if (UDreamCityDrivingSubsystem* Driving = UDreamCityDrivingSubsystem::Get(this))
	{
		Driving->LetGo(this);
	}
	Super::EndPlay(Reason);
}
