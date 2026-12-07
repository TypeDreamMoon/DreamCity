// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityChaosVehicle.h"

#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DreamCityChaosGrounds.h"
#include "DreamCityChaosSteering.h"
#include "DreamCityChaosWheels.h"
#include "DreamCityLog.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

namespace DreamCityChaosVehiclePrivate
{
	/**
	 * Whether World's physics step may be running now: as it ticks its StartPhysics or DuringPhysics group, or its EndPhysics
	 * one before the step is done. Once it is, hits are told -- still in EndPhysics -- and a vehicle may be made again in them.
	 */
	bool StepMayBeRunning(const UWorld* World)
	{
		if (!World || !World->bInTick)
		{
			return false;
		}
		if (World->TickGroup == TG_StartPhysics || World->TickGroup == TG_DuringPhysics)
		{
			return true;
		}
		const FPhysScene* Scene = World->GetPhysicsScene();
		return World->TickGroup == TG_EndPhysics && Scene && Scene->AreAnyTasksPending();
	}

	/**
	 * One body on Mesh's root of every shape of Panels' bodies, each where its bone is as the mesh was made: the car whole.
	 * A convex shape is its bounds' box -- no hull is made at run time.
	 */
	UPhysicsAsset* MakeWhole(UObject* Outer, const UPhysicsAsset& Panels, const USkeletalMesh& Mesh)
	{
		const FReferenceSkeleton& Skeleton = Mesh.GetRefSkeleton();
		const TArray<FTransform>& Local = Skeleton.GetRefBonePose();
		if (Local.IsEmpty())
		{
			return nullptr;
		}
		TArray<FTransform> Made;
		Made.SetNum(Local.Num());
		for (int32 Bone = 0; Bone < Local.Num(); ++Bone)
		{
			const int32 Parent = Skeleton.GetParentIndex(Bone);
			Made[Bone] = Parent == INDEX_NONE ? Local[Bone] : Local[Bone] * Made[Parent];
		}
		const FName Root = Skeleton.GetBoneName(0);
		UPhysicsAsset* Whole = NewObject<UPhysicsAsset>(Outer, NAME_None, RF_Transient);
		USkeletalBodySetup* Body = NewObject<USkeletalBodySetup>(Whole, NAME_None, RF_Transient);
		Body->BoneName = Root;
		Body->PhysicsType = PhysType_Default;
		for (const USkeletalBodySetup* Each : Panels.SkeletalBodySetups)
		{
			const int32 Bone = Each ? Skeleton.FindBoneIndex(Each->BoneName) : INDEX_NONE;
			if (Bone == INDEX_NONE)
			{
				continue;
			}
			if (Each->BoneName == Root)
			{
				// As the frame collides and is made of.
				Body->CollisionTraceFlag = Each->CollisionTraceFlag;
				Body->PhysMaterial = Each->PhysMaterial;
				Body->DefaultInstance.CopyBodyInstancePropertiesFrom(&Each->DefaultInstance);
			}
			const FTransform Where = Made[Bone].GetRelativeTransform(Made[0]);
			const FKAggregateGeom& Geometry = Each->AggGeom;
			for (FKBoxElem Box : Geometry.BoxElems)
			{
				const FTransform At = FTransform(Box.Rotation, Box.Center) * Where;
				Box.Center = At.GetLocation();
				Box.Rotation = At.Rotator();
				Body->AggGeom.BoxElems.Add(Box);
			}
			for (FKSphylElem Sphyl : Geometry.SphylElems)
			{
				const FTransform At = FTransform(Sphyl.Rotation, Sphyl.Center) * Where;
				Sphyl.Center = At.GetLocation();
				Sphyl.Rotation = At.Rotator();
				Body->AggGeom.SphylElems.Add(Sphyl);
			}
			for (FKSphereElem Sphere : Geometry.SphereElems)
			{
				Sphere.Center = Where.TransformPosition(Sphere.Center);
				Body->AggGeom.SphereElems.Add(Sphere);
			}
			for (const FKConvexElem& Convex : Geometry.ConvexElems)
			{
				const FBox Bounds = Convex.ElemBox;
				if (!Bounds.IsValid)
				{
					continue;
				}
				const FTransform At = FTransform(Bounds.GetCenter()) * Convex.GetTransform() * Where;
				FKBoxElem Box(float(Bounds.GetSize().X), float(Bounds.GetSize().Y), float(Bounds.GetSize().Z));
				Box.Center = At.GetLocation();
				Box.Rotation = At.Rotator();
				Body->AggGeom.BoxElems.Add(Box);
			}
		}
		// It tells of its hits: what wrecks it.
		Body->DefaultInstance.SetInstanceNotifyRBCollision(true);
		Whole->SkeletalBodySetups.Add(Body);
		Whole->UpdateBodySetupIndexMap();
		Whole->UpdateBoundsBodiesArray();
		return Whole;
	}
}

ADreamCityChaosVehicle::ADreamCityChaosVehicle(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = true;
	AutoPossessAI = EAutoPossessAI::Disabled;
	// Its wheels drawn as Chaos has them, unless its Blueprint draws them its own way.
	GetMesh()->SetAnimationMode(EAnimationMode::AnimationBlueprint);
	GetMesh()->AnimClass = UDreamCityChaosWheels::StaticClass();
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
	// The traffic's to drive until a player takes it: its brake a brake.
	if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
	{
		bOwnReverseAsBrake = Movement->bReverseAsBrake;
		Movement->bReverseAsBrake = false;
	}
	if (Exterior && Exterior->GetSkeletalMeshAsset())
	{
		Exterior->SetLeaderPoseComponent(GetMesh());
	}
	// A car of panels is driven whole, one body of them all.
	USkeletalMeshComponent* Body = GetMesh();
	if (Panels && Body && Body->GetSkeletalMeshAsset())
	{
		Whole = DreamCityChaosVehiclePrivate::MakeWhole(this, *Panels, *Body->GetSkeletalMeshAsset());
		if (Whole)
		{
			Become(Whole, Body->IsSimulatingPhysics());
		}
		Body->SetNotifyRigidBodyCollision(true);
		Body->OnComponentHit.AddUniqueDynamic(this, &ADreamCityChaosVehicle::OnBodyHit);
	}
}

void ADreamCityChaosVehicle::BeginPlay()
{
	Super::BeginPlay();
	// What its wheels stand on forgotten whenever a body leaves the scene: the engine's suspension would read it gone.
	DreamCity::Traffic::ChaosGrounds::Add(*this);
}

void ADreamCityChaosVehicle::Tick(const float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bWreckWaiting)
	{
		Wreck(WreckAt, WreckSpeed);
	}
}

void ADreamCityChaosVehicle::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Reason == EEndPlayReason::Destroyed)
	{
		SayIfInStep(TEXT("destroyed"));
	}
	DreamCity::Traffic::ChaosGrounds::Remove(*this);
	Super::EndPlay(Reason);
}

void ADreamCityChaosVehicle::SayIfInStep(const TCHAR* What) const
{
	const UWorld* World = GetWorld();
	if (DreamCityChaosVehiclePrivate::StepMayBeRunning(World))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s %s while the physics step may be running (%s): the engine's Chaos vehicle code drives it on the physics thread meanwhile, reading what this makes again, and may crash. Change a vehicle from a tick before or after the step (Traffic.md, Outside the physics step)."),
			*GetName(), What, *UEnum::GetValueAsString(World->TickGroup.GetValue()));
	}
}

void ADreamCityChaosVehicle::OnBodyHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, const FVector NormalImpulse, const FHitResult& Hit)
{
	USkeletalMeshComponent* Body = GetMesh();
	if (!Whole || bWrecked || Mode != EDreamCityVehicleMode::Physics || !Body)
	{
		return;
	}
	// How much the hit changed its speed: what a crash is, whatever hit what.
	const float Mass = Body->GetMass();
	const float Speed = Mass > 0.0f ? float(NormalImpulse.Size()) / Mass : 0.0f;
	if (Speed >= CrashSpeed && Speed > WreckSpeed)
	{
		bWreckWaiting = true;
		WreckAt = Hit.ImpactPoint;
		WreckSpeed = Speed;
	}
}

void ADreamCityChaosVehicle::Become(UPhysicsAsset* Asset, const bool bSimulate)
{
	USkeletalMeshComponent* Body = GetMesh();
	const bool bWasSimulating = Body->IsSimulatingPhysics();
	const FVector Velocity = bWasSimulating ? Body->GetPhysicsLinearVelocity() : FVector::ZeroVector;
	const FVector Turning = bWasSimulating ? Body->GetPhysicsAngularVelocityInRadians() : FVector::ZeroVector;
	Body->SetPhysicsAsset(Asset, /*bForceReInit*/ true);
	// Its bodies made again, each tells of its hits.
	Body->SetNotifyRigidBodyCollision(true);
	Body->SetSimulatePhysics(bSimulate);
	if (bSimulate)
	{
		// Going on as it went, every panel with it.
		Body->SetAllPhysicsLinearVelocity(Velocity);
		Body->SetAllPhysicsAngularVelocityInRadians(Turning);
	}
	if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
	{
		Movement->RecreatePhysicsState();
	}
}

void ADreamCityChaosVehicle::Wreck(const FVector& Where, const float Speed)
{
	SayIfInStep(TEXT("wrecked"));
	bWreckWaiting = false;
	WreckSpeed = 0.0f;
	USkeletalMeshComponent* Body = GetMesh();
	if (bWrecked || !Panels || !Body)
	{
		return;
	}
	bWrecked = true;
	if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
	{
		Movement->SetThrottleInput(0.0f);
		Movement->SetSteeringInput(0.0f);
	}
	Become(Panels, Body->IsSimulatingPhysics());
	if (Speed < LooseSpeed)
	{
		return;
	}
	// The panels near the hit come loose, each from what held it: near as the nearest of its body is, wherever its bone --
	// its hinge -- is. A hood hinged at the windscreen is hit at its front. A body of no shape that can be measured so
	// (none convex) is as near as its bone.
	const FName Root = Body->GetBoneName(0);
	TArray<FName> Loose;
	for (const FConstraintInstance* Joint : Body->Constraints)
	{
		const FName Child = Joint ? Joint->GetChildBoneName() : NAME_None;
		const FBodyInstance* Panel = Child.IsNone() || Child == Root ? nullptr : Body->GetBodyInstance(Child);
		if (!Panel)
		{
			continue;
		}
		FVector Nearest;
		const float OnBody = Panel->GetDistanceToBody(Where, Nearest);
		const double Distance = OnBody >= 0.0f ? OnBody : FVector::Dist(Panel->GetUnrealWorldTransform().GetLocation(), Where);
		if (Distance < LooseReach)
		{
			Loose.Add(Joint->JointName);
		}
	}
	for (const FName Joint : Loose)
	{
		Body->BreakConstraint(FVector::ZeroVector, Where, Joint);
	}
}

void ADreamCityChaosVehicle::Mend()
{
	SayIfInStep(TEXT("mended"));
	MendNow();
}

void ADreamCityChaosVehicle::MendNow()
{
	bWreckWaiting = false;
	WreckSpeed = 0.0f;
	if (!bWrecked)
	{
		return;
	}
	bWrecked = false;
	if (Whole)
	{
		Become(Whole, Mode == EDreamCityVehicleMode::Physics);
	}
	// Its panels where they were made: none of them a body.
	GetMesh()->RefreshBoneTransforms();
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

double ADreamCityChaosVehicle::GetTrafficSteerAngleAt(const double Speed)
{
	const DreamCity::Traffic::ChaosSteering::FSteering* How = HowSteered();
	return How ? How->MostAt(Speed, GetTrafficMaxSteerAngle()) : GetTrafficMaxSteerAngle();
}

const DreamCity::Traffic::ChaosSteering::FSteering* ADreamCityChaosVehicle::HowSteered()
{
	using namespace DreamCity::Traffic::ChaosSteering;
	UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement();
	const USkeletalMeshComponent* Body = GetMesh();
	if (!Movement || !Body || !Body->GetSkeletalMeshAsset() || Movement->Wheels.IsEmpty() || Movement->Wheels.Num() != Movement->WheelSetups.Num() || !Movement->Wheels[0])
	{
		return nullptr;
	}
	// The engine reads how it is set as it makes its physics, and makes its wheels anew with it, whoever has it made: worked
	// out again as they are others.
	if (Steered && SteeredWheel.Get() == Movement->Wheels[0])
	{
		return Steered.Get();
	}
	TArray<FWheel> Wheels;
	for (int32 Index = 0; Index < Movement->Wheels.Num(); ++Index)
	{
		const UChaosVehicleWheel* Wheel = Movement->Wheels[Index];
		const FChaosWheelSetup& Setup = Movement->WheelSetups[Index];
		if (!Wheel || !Setup.WheelClass)
		{
			return nullptr;
		}
		FWheel& Each = Wheels.AddDefaulted_GetRef();
		Each.bSteered = Wheel->bAffectedBySteering;
		Each.Most = Wheel->MaxSteerAngle;
		// Where it stands at rest, as the engine places it.
		Each.At = Movement->LocateBoneOffset(Setup.BoneName, Setup.WheelClass.GetDefaultObject()->Offset + Setup.AdditionalOffset);
	}
	Steered = MakePimpl<FSteering>(Movement->SteeringInputRate, Movement->SteeringSetup, Wheels, GetTrafficMaxSteerAngle());
	SteeredWheel = Movement->Wheels[0];
	return Steered.Get();
}

float ADreamCityChaosVehicle::SteeringFor(const float Asked)
{
	using namespace DreamCity::Traffic::ChaosSteering;
	EWhy Why = EWhy::None;
	float Given = 0.0f;
	if (!FMath::IsFinite(Asked))
	{
		Why = EWhy::Asked;
	}
	else if (const FSteering* How = HowSteered())
	{
		Given = How->Give(Asked, FVector::DotProduct(GetMesh()->GetPhysicsLinearVelocity(), GetActorForwardVector()), Why);
	}
	else
	{
		// Not made yet: as it is this once, with nothing to say of it.
		Given = FMath::Clamp(Asked, -1.0f, 1.0f);
	}
	const uint32 Said = 1u << uint32(Why);
	if (Why != EWhy::None && !(SteeringSaid & Said))
	{
		SteeringSaid |= Said;
		UE_LOG(LogDreamCity, Warning, TEXT("%s: %s (Traffic.md, Wheeled vehicles)."), *GetName(), Say(Why));
	}
	return Given;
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
	Movement->SetSteeringInput(SteeringFor(Inputs.Steering));
	Movement->SetHandbrakeInput(Inputs.bHandbrake);
}

void ADreamCityChaosVehicle::SetTaken(const bool bTaken)
{
	if (UChaosWheeledVehicleMovementComponent* Movement = GetWheeledMovement())
	{
		Movement->bReverseAsBrake = bTaken && bOwnReverseAsBrake;
	}
}

void ADreamCityChaosVehicle::SetTrafficMode(const EDreamCityVehicleMode InMode, const FVector& Velocity)
{
	// A body made again, or one wrecked mended: either makes its physics again.
	SayIfInStep(TEXT("told what to be"));
	Mode = InMode;
	// Moved along or put away, it is whole again.
	if (Mode != EDreamCityVehicleMode::Physics)
	{
		MendNow();
	}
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
