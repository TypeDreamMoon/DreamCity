// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPerson.h"

#include "Animation/AnimSequenceBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "PhysicsEngine/BodyInstance.h"

namespace DreamCityPersonPrivate
{
	/** Slower than this, it stands, cm/s. */
	constexpr float StandingSpeed = 10.0f;

	/** A limp body slower than this is still, cm/s; and still this long, it gets up, s. */
	constexpr double StillSpeed = 30.0;
	constexpr double StillFor = 1.0;

	/** How fast a stagger pushes it back, cm/s, and how soon that dies away, s. */
	constexpr double StaggerPush = 150.0;
	constexpr double PushFades = 0.3;

	/** A thrown body goes up this much of how fast it was hit, as well as along. */
	constexpr double ThrownUp = 0.15;

	/** On the ground: Velocity along it alone. */
	FVector Flat(const FVector& Velocity)
	{
		return FVector(Velocity.X, Velocity.Y, 0.0);
	}
}

ADreamCityPerson::ADreamCityPerson()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;

	Capsule = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
	Capsule->InitCapsuleSize(35.0f, 90.0f);
	// A pawn to the players, who bump into it and see it in their traces; nothing else, so a car is not stopped dead by it:
	// what hits it the crowd tells it.
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Capsule->SetCollisionObjectType(ECC_Pawn);
	Capsule->SetCollisionResponseToAllChannels(ECR_Ignore);
	Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	Capsule->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	Capsule->SetGenerateOverlapEvents(false);
	Capsule->SetCanEverAffectNavigation(false);
	RootComponent = Capsule;

	Body = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(Capsule);
	// Its feet at the capsule's bottom, facing the way the actor does: a character's mesh, as made, faces +Y.
	Body->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -90.0), FRotator(0.0, -90.0, 0.0));
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetGenerateOverlapEvents(false);
	Body->SetCanEverAffectNavigation(false);
	Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::OnlyTickMontagesWhenNotRendered;

	Outfit = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Outfit"));
	Outfit->SetupAttachment(Body);
	Outfit->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Outfit->SetGenerateOverlapEvents(false);
	Outfit->SetCanEverAffectNavigation(false);

	Look = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Look"));
	Look->SetupAttachment(Capsule);
	Look->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Look->SetGenerateOverlapEvents(false);
	Look->SetCanEverAffectNavigation(false);
}

void ADreamCityPerson::PostInitializeComponents()
{
	Super::PostInitializeComponents();
	BodyOnCapsule = Body->GetRelativeTransform();
	LookOnCapsule = Look->GetRelativeTransform();
	// Whatever it wears follows the body; a body dressed is a skeleton, moved and not drawn, its pose kept up all the same.
	TArray<USkeletalMeshComponent*> Skins;
	GetComponents(Skins);
	bool bDressed = false;
	for (USkeletalMeshComponent* Skin : Skins)
	{
		if (Skin != Body && Skin->GetSkeletalMeshAsset())
		{
			Skin->SetLeaderPoseComponent(Body);
			bDressed = true;
		}
	}
	if (bDressed && HasBody())
	{
		Body->SetHiddenInGame(true);
		Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	}
}

bool ADreamCityPerson::HasBody() const
{
	return Body && Body->GetSkeletalMeshAsset();
}

bool ADreamCityPerson::CanGoLimp() const
{
	return HasBody() && Body->GetPhysicsAsset();
}

bool ADreamCityPerson::DrivesItsAnimation() const
{
	return HasBody() && (Body->GetAnimationMode() != EAnimationMode::AnimationBlueprint || !Body->GetAnimClass());
}

void ADreamCityPerson::Play(UAnimSequenceBase* Animation, const bool bLoop, const float Rate)
{
	if (!Animation || !DrivesItsAnimation())
	{
		return;
	}
	if (Playing != Animation)
	{
		Body->PlayAnimation(Animation, bLoop);
		Playing = Animation;
	}
	Body->SetPlayRate(Rate);
}

void ADreamCityPerson::Become(const EDreamCityPersonState InState, const double For)
{
	State = InState;
	Left = For;
}

void ADreamCityPerson::SetCrowdMode(const EDreamCityPersonMode InMode)
{
	Mode = InMode;
	if (Mode == EDreamCityPersonMode::Stored)
	{
		if (Body->IsSimulatingPhysics())
		{
			Body->SetSimulatePhysics(false);
			Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Body->AttachToComponent(Capsule, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
			Body->SetRelativeTransform(BodyOnCapsule);
		}
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Become(EDreamCityPersonState::Walking, 0.0);
		Speed = 0.0f;
		SetActorHiddenInGame(true);
		SetActorEnableCollision(false);
		SetActorTickEnabled(false);
		return;
	}
	SetActorHiddenInGame(false);
	SetActorEnableCollision(true);
	SetActorTickEnabled(true);
}

void ADreamCityPerson::SetCrowdWalk(const FTransform& Feet, const float InSpeed, const bool bWaiting)
{
	using namespace DreamCityPersonPrivate;
	if (IsReacting())
	{
		return;
	}
	SetActorLocationAndRotation(Feet.GetLocation() + FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight()),
		FRotator(0.0, Feet.Rotator().Yaw, 0.0), false, nullptr, ETeleportType::None);
	Speed = InSpeed;
	State = bWaiting ? EDreamCityPersonState::Waiting : EDreamCityPersonState::Walking;
	if (Speed > StandingSpeed && WalkAnimation)
	{
		Play(WalkAnimation, true, Speed / FMath::Max(WalkAnimationSpeed, 1.0f));
	}
	else
	{
		Play(IdleAnimation ? IdleAnimation.Get() : WalkAnimation.Get(), true, IdleAnimation ? 1.0f : 0.0f);
	}
}

void ADreamCityPerson::ReactToHit(const EDreamCityHit Hit, const FVector& Velocity)
{
	using namespace DreamCityPersonPrivate;
	if (State == EDreamCityPersonState::Limp || (IsReacting() && Hit != EDreamCityHit::Thrown))
	{
		return;
	}
	OnHit(Hit, Velocity);
	const FVector Along = Flat(Velocity).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, GetActorForwardVector());
	Speed = 0.0f;
	if (Hit == EDreamCityHit::Stagger)
	{
		// Pushed back from what brushed it, turning to it.
		SetActorRotation(FRotator(0.0, (-Along).Rotation().Yaw, 0.0));
		Push = Along * StaggerPush;
		Become(EDreamCityPersonState::Staggering, StaggerTime);
		Play(StaggerAnimation ? StaggerAnimation.Get() : IdleAnimation.Get(), false);
		return;
	}
	if (Hit == EDreamCityHit::KnockDown && FallAnimation && DrivesItsAnimation())
	{
		// Falling back, away from what hit it.
		SetActorRotation(FRotator(0.0, (-Along).Rotation().Yaw, 0.0));
		bFaceUp = true;
		Play(FallAnimation, false);
		Become(EDreamCityPersonState::Down, FallAnimation->GetPlayLength() + LieTime);
		return;
	}
	if (CanGoLimp())
	{
		GoLimp(Hit == EDreamCityHit::Thrown ? Velocity : Velocity * 0.5);
		return;
	}
	// Nothing to fall with: it tips over where it stands, and lies.
	bFaceUp = true;
	Look->AddLocalRotation(FRotator(-90.0, 0.0, 0.0));
	Become(EDreamCityPersonState::Down, LieTime);
}

void ADreamCityPerson::GoLimp(const FVector& Velocity)
{
	using namespace DreamCityPersonPrivate;
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetSimulatePhysics(true);
	Body->SetAllPhysicsLinearVelocity(Velocity * ThrowShare + FVector(0.0, 0.0, Velocity.Size2D() * ThrownUp));
	Body->WakeAllRigidBodies();
	Playing = nullptr;
	Still = 0.0;
	LimpFor = 0.0;
	Become(EDreamCityPersonState::Limp, MaxLimpTime);
}

void ADreamCityPerson::GetUp()
{
	const FBodyInstance* Root = Body->GetBodyInstance();
	const FTransform Lying = Root ? Root->GetUnrealWorldTransform() : Body->GetComponentTransform();
	// A character's front is its mesh's +Y, its head its +Z: face up when its front looks up; it gets up facing where its
	// head lay.
	const FTransform Mesh = Body->GetComponentTransform();
	bFaceUp = Mesh.GetUnitAxis(EAxis::Y).Z >= 0.0;
	const FVector Head = FVector(Mesh.GetUnitAxis(EAxis::Z).X, Mesh.GetUnitAxis(EAxis::Z).Y, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, GetActorForwardVector());

	// Its feet on the ground under where it lies.
	FVector Feet = Lying.GetLocation() - FVector(0.0, 0.0, 20.0);
	FHitResult Ground;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DreamCityPersonGround), false, this);
	if (GetWorld() && GetWorld()->LineTraceSingleByChannel(Ground, Lying.GetLocation() + FVector(0.0, 0.0, 50.0), Lying.GetLocation() - FVector(0.0, 0.0, 300.0), ECC_WorldStatic, Query))
	{
		Feet = Ground.ImpactPoint;
	}

	Body->SetSimulatePhysics(false);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->AttachToComponent(Capsule, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	Body->SetRelativeTransform(BodyOnCapsule);
	SetActorLocationAndRotation(Feet + FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight()), FRotator(0.0, Head.Rotation().Yaw, 0.0), false, nullptr, ETeleportType::TeleportPhysics);
	Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

	UAnimSequenceBase* Up = bFaceUp ? GetUpFaceUpAnimation.Get() : GetUpFaceDownAnimation.Get();
	Playing = nullptr;
	Play(Up, false);
	Become(EDreamCityPersonState::GettingUp, Up && DrivesItsAnimation() ? Up->GetPlayLength() : 0.0);
}

void ADreamCityPerson::Tick(const float DeltaSeconds)
{
	using namespace DreamCityPersonPrivate;
	Super::Tick(DeltaSeconds);
	switch (State)
	{
	case EDreamCityPersonState::Staggering:
		AddActorWorldOffset(Push * DeltaSeconds);
		Push *= FMath::Exp(-DeltaSeconds / PushFades);
		Left -= DeltaSeconds;
		if (Left <= 0.0)
		{
			Become(EDreamCityPersonState::Walking, 0.0);
		}
		break;

	case EDreamCityPersonState::Down:
		Left -= DeltaSeconds;
		if (Left <= 0.0)
		{
			if (Body->IsSimulatingPhysics())
			{
				GetUp();
				break;
			}
			Look->SetRelativeTransform(LookOnCapsule);
			UAnimSequenceBase* Up = bFaceUp ? GetUpFaceUpAnimation.Get() : GetUpFaceDownAnimation.Get();
			Play(Up, false);
			Become(EDreamCityPersonState::GettingUp, Up && DrivesItsAnimation() ? Up->GetPlayLength() : 0.0);
		}
		break;

	case EDreamCityPersonState::Limp:
	{
		LimpFor += DeltaSeconds;
		const FBodyInstance* Root = Body->GetBodyInstance();
		const double Moving = Root ? Root->GetUnrealWorldVelocity().Size() : 0.0;
		Still = Moving < StillSpeed ? Still + DeltaSeconds : 0.0;
		if (Still >= StillFor || LimpFor >= MaxLimpTime)
		{
			GetUp();
		}
		break;
	}

	case EDreamCityPersonState::GettingUp:
		Left -= DeltaSeconds;
		if (Left <= 0.0)
		{
			Become(EDreamCityPersonState::Walking, 0.0);
		}
		break;

	default:
		break;
	}
}

bool ADreamCityPerson::IsReacting() const
{
	return State == EDreamCityPersonState::Staggering || State == EDreamCityPersonState::Down || State == EDreamCityPersonState::Limp
		|| State == EDreamCityPersonState::GettingUp;
}

FTransform ADreamCityPerson::GetCrowdFeet() const
{
	return FTransform(FRotator(0.0, GetActorRotation().Yaw, 0.0), GetActorLocation() - FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight()));
}

void ADreamCityPerson::SetCrowdLook(UStaticMesh* Mesh, const FTransform& Placement)
{
	if (HasBody())
	{
		Look->SetStaticMesh(nullptr);
		return;
	}
	Look->SetStaticMesh(Mesh);
	LookOnCapsule = Placement * FTransform(FVector(0.0, 0.0, -Capsule->GetScaledCapsuleHalfHeight()));
	Look->SetRelativeTransform(LookOnCapsule);
}
