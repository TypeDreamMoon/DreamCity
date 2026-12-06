// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPieceActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "MaterialShared.h"
#include "Materials/MaterialInterface.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"

ADreamCityPieceActor::ADreamCityPieceActor()
{
	PrimaryActorTick.bCanEverTick = false;
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetMobility(EComponentMobility::Movable);
	Body->SetHiddenInGame(true);
	Body->SetCanEverAffectNavigation(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetNotifyRigidBodyCollision(true);
	RootComponent = Body;
	Drawn = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Drawn"));
	Drawn->SetupAttachment(Body);
	Drawn->SetMobility(EComponentMobility::Movable);
	Drawn->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drawn->SetCanEverAffectNavigation(false);
	Drawn->SetVisibility(false);
	Body->OnComponentHit.AddDynamic(this, &ADreamCityPieceActor::BodyHit);
}

namespace DreamCity::Interaction
{
	bool DrawsWithNanite(const TConstArrayView<UMaterialInterface*> Materials)
	{
		return !Materials.ContainsByPredicate([](const UMaterialInterface* Each) { return Each && !IsOpaqueOrMaskedBlendMode(*Each); });
	}
}

void ADreamCityPieceActor::TakeUp(UStaticMesh* Mesh, const TConstArrayView<UMaterialInterface*> Materials, const TConstArrayView<float> CustomData, const FTransform& Where,
	const double Mass)
{
	PutAway();
	Body->SetStaticMesh(Mesh);
	// None of the last piece's materials kept: one with fewer of its own would be drawn with them.
	Drawn->EmptyOverrideMaterials();
	Drawn->bDisallowNanite = !DreamCity::Interaction::DrawsWithNanite(Materials);
	Drawn->SetStaticMesh(Mesh);
	for (int32 Slot = 0; Slot < Materials.Num(); ++Slot)
	{
		Drawn->SetMaterial(Slot, Materials[Slot]);
	}
	Drawn->MarkRenderStateDirty();
	SetActorTransform(Where, false, nullptr, ETeleportType::TeleportPhysics);
	Drawn->ClearInstances();
	Drawn->SetNumCustomDataFloats(CustomData.Num());
	Drawn->AddInstance(FTransform::Identity, /*bWorldSpace*/ false);
	if (!CustomData.IsEmpty())
	{
		Drawn->SetCustomData(0, CustomData, /*bMarkRenderStateDirty*/ true);
	}
	Drawn->SetVisibility(true);
	if (Mass > 0.0)
	{
		Body->SetMassOverrideInKg(NAME_None, Mass, true);
	}
	else
	{
		Body->SetMassOverrideInKg(NAME_None, 0.0f, false);
	}
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	bTakenUp = true;
}

void ADreamCityPieceActor::LetGo(const EDreamCityPieceReaction Reaction, const FVector& Velocity, const bool bDebris)
{
	if (!bTakenUp)
	{
		return;
	}
	FBodyInstance& Instance = Body->BodyInstance;
	switch (Reaction)
	{
	case EDreamCityPieceReaction::Fly:
	case EDreamCityPieceReaction::Tip:
		Instance.SetDOFLock(EDOFMode::None);
		break;
	case EDreamCityPieceReaction::Slide:
		// Upright: turning only about its up.
		Instance.bLockXRotation = true;
		Instance.bLockYRotation = true;
		Instance.bLockZRotation = false;
		Instance.SetDOFLock(EDOFMode::SixDOF);
		break;
	default:
		return;
	}
	bLoose = true;
	// A body's own damping otherwise: a round piece broken off would roll on and on, never at rest.
	Body->SetLinearDamping(bDebris ? 0.8f : 0.01f);
	Body->SetAngularDamping(bDebris ? 5.0f : 0.0f);
	Body->SetSimulatePhysics(true);
	Body->SetPhysicsLinearVelocity(Reaction == EDreamCityPieceReaction::Slide ? FVector(Velocity.X, Velocity.Y, 0.0) : Velocity);
	if (Reaction == EDreamCityPieceReaction::Tip)
	{
		// Held at its foot on the side it falls away from, turning over it as fast as it was struck at its top.
		const FBox Bounds = Body->Bounds.GetBox();
		const FVector Away = FVector(Velocity.X, Velocity.Y, 0.0).GetSafeNormal();
		// Its edge that way, on the ground: as far from its middle as its box reaches along Away.
		const FVector Extent = Bounds.GetExtent();
		const double Reach = FMath::Min(FMath::Abs(Away.X) > UE_KINDA_SMALL_NUMBER ? Extent.X / FMath::Abs(Away.X) : TNumericLimits<double>::Max(),
			FMath::Abs(Away.Y) > UE_KINDA_SMALL_NUMBER ? Extent.Y / FMath::Abs(Away.Y) : TNumericLimits<double>::Max());
		const FVector At = FVector(Bounds.GetCenter().X, Bounds.GetCenter().Y, Bounds.Min.Z) + Away * (Away.IsNearlyZero() ? 0.0 : Reach);
		Foot = NewObject<UPhysicsConstraintComponent>(this, NAME_None, RF_Transient);
		Foot->SetupAttachment(Body);
		Foot->SetWorldLocation(At);
		Foot->SetLinearXLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
		Foot->SetLinearYLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
		Foot->SetLinearZLimit(ELinearConstraintMotion::LCM_Locked, 0.0f);
		Foot->SetAngularSwing1Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Foot->SetAngularSwing2Limit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Foot->SetAngularTwistLimit(EAngularConstraintMotion::ACM_Free, 0.0f);
		Foot->RegisterComponent();
		Foot->SetConstrainedComponents(Body, NAME_None, nullptr, NAME_None);
		const double Height = FMath::Max(Bounds.GetSize().Z, 30.0);
		const FVector Axis = FVector::CrossProduct(FVector::UpVector, Away);
		Body->SetPhysicsAngularVelocityInRadians(Axis * (Velocity.Size2D() / Height));
	}
}

void ADreamCityPieceActor::TendFoot()
{
	if (Foot && LeanDegrees() > 60.0)
	{
		Foot->BreakConstraint();
		Foot->DestroyComponent();
		Foot = nullptr;
	}
}

void ADreamCityPieceActor::Hold(USceneComponent* Hand, const FName Socket, const FVector& Grip)
{
	if (!bTakenUp || !Hand)
	{
		return;
	}
	Body->SetSimulatePhysics(false);
	Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore);
	Body->SetCollisionResponseToChannel(ECC_Vehicle, ECR_Ignore);
	// Turned to the hand as it is now, its grip at the socket.
	FTransform Relative = GetActorTransform().GetRelativeTransform(Hand->GetSocketTransform(Socket));
	Relative.SetLocation(-Relative.GetRotation().RotateVector(Relative.GetScale3D() * Grip));
	AttachToComponent(Hand, FAttachmentTransformRules::KeepWorldTransform, Socket);
	Body->SetRelativeTransform(Relative, false, nullptr, ETeleportType::TeleportPhysics);
	bHeld = true;
}

void ADreamCityPieceActor::LetGoOfHand()
{
	if (!bHeld)
	{
		return;
	}
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	Body->SetCollisionResponseToAllChannels(ECR_Block);
	Body->SetCollisionEnabled(bTakenUp ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
	bHeld = false;
}

void ADreamCityPieceActor::PutAway()
{
	LetGoOfHand();
	if (Foot)
	{
		Foot->BreakConstraint();
		Foot->DestroyComponent();
		Foot = nullptr;
	}
	Body->SetSimulatePhysics(false);
	FBodyInstance& Instance = Body->BodyInstance;
	Instance.bLockXRotation = false;
	Instance.bLockYRotation = false;
	Instance.SetDOFLock(EDOFMode::None);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Drawn->ClearInstances();
	Drawn->SetVisibility(false);
	bTakenUp = false;
	bLoose = false;
}

bool ADreamCityPieceActor::IsAtRest() const
{
	return bLoose && !Body->RigidBodyIsAwake();
}

double ADreamCityPieceActor::LeanDegrees() const
{
	const FVector Up = Body->GetComponentQuat().GetUpVector();
	return FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Up, FVector::UpVector), -1.0, 1.0)));
}

FTransform ADreamCityPieceActor::PieceTransform() const
{
	return Body->GetComponentTransform();
}

void ADreamCityPieceActor::BodyHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (OnHit && bTakenUp)
	{
		OnHit(*this, OtherComp, NormalImpulse, Hit);
	}
}
