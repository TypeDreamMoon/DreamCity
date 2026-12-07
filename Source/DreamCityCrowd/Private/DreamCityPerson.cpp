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
		Standing = nullptr;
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
	if (Posed)
	{
		Play(Posed, bPosedLoops);
	}
	else if (Speed > StandingSpeed && WalkAnimation && GaitDistance >= 0.0 && DrivesItsAnimation())
	{
		// In step with everyone: as far into its walk as the crowd's shared clock has walked.
		Play(WalkAnimation, true, 0.0f);
		const double Length = FMath::Max(double(WalkAnimation->GetPlayLength()), UE_DOUBLE_KINDA_SMALL_NUMBER);
		Body->SetPosition(float(FMath::Fmod(GaitDistance / double(FMath::Max(WalkAnimationSpeed, 1.0f)), Length)), false);
	}
	else if (Speed > StandingSpeed && WalkAnimation)
	{
		Play(WalkAnimation, true, Speed / FMath::Max(WalkAnimationSpeed, 1.0f));
	}
	else if (Standing)
	{
		Play(Standing, bStandingLoops);
	}
	else
	{
		Play(IdleAnimation ? IdleAnimation.Get() : WalkAnimation.Get(), true, IdleAnimation ? 1.0f : 0.0f);
	}
}

void ADreamCityPerson::SetCrowdAnimation(UAnimSequenceBase* Animation, const bool bLoop)
{
	Standing = Animation;
	bStandingLoops = bLoop;
}

void ADreamCityPerson::SetCrowdPose(UAnimSequenceBase* Animation, const bool bLoop)
{
	Posed = Animation;
	bPosedLoops = bLoop;
}

void ADreamCityPerson::SetCrowdUmbrella(UStaticMesh* Mesh, const FName Socket, UAnimSequenceBase* Pose)
{
	// Down or knocked about, it lets go of it.
	const bool bHeld = Mesh && !IsReacting() && State != EDreamCityPersonState::Limp;
	if (!bHeld)
	{
		if (UmbrellaHeld && UmbrellaHeld->IsVisible())
		{
			UmbrellaHeld->SetVisibility(false);
		}
		return;
	}
	if (!UmbrellaHeld)
	{
		UmbrellaHeld = NewObject<UStaticMeshComponent>(this, TEXT("Umbrella"), RF_Transient);
		UmbrellaHeld->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		UmbrellaHeld->SetGenerateOverlapEvents(false);
		UmbrellaHeld->SetCanEverAffectNavigation(false);
		UmbrellaHeld->RegisterComponent();
	}
	// In its body's hand where it has the socket and an animation Blueprint to raise the arm by (GetUmbrellaPose); else held up
	// before it, from its feet, as the crowd holds it far off -- a hand hanging at its side would hold it sideways at its hip.
	const bool bSocket = HasBody() && !DrivesItsAnimation() && !Socket.IsNone() && Body->DoesSocketExist(Socket);
	USceneComponent* Hand = bSocket ? static_cast<USceneComponent*>(Body) : static_cast<USceneComponent*>(Capsule);
	if (UmbrellaHeld->GetAttachParent() != Hand || UmbrellaSocket != Socket)
	{
		UmbrellaHeld->AttachToComponent(Hand, FAttachmentTransformRules::SnapToTargetNotIncludingScale, bSocket ? Socket : NAME_None);
		UmbrellaHeld->SetRelativeTransform(bSocket ? FTransform::Identity
			: FTransform(FVector(14.0, 16.0, Capsule->GetScaledCapsuleHalfHeight() * (2.0 * 0.6 - 1.0))));
		UmbrellaSocket = Socket;
	}
	if (UmbrellaHeld->GetStaticMesh() != Mesh)
	{
		UmbrellaHeld->SetStaticMesh(Mesh);
	}
	UmbrellaPlays = Pose;
	if (!UmbrellaHeld->IsVisible())
	{
		UmbrellaHeld->SetVisibility(true);
	}
}

UAnimSequenceBase* ADreamCityPerson::GetUmbrellaPose() const
{
	return UmbrellaHeld && UmbrellaHeld->IsVisible() ? UmbrellaPlays.Get() : nullptr;
}

void ADreamCityPerson::SetCrowdGait(const double Distance)
{
	GaitDistance = Distance;
}

float ADreamCityPerson::GetGaitPhase(const float CycleLength) const
{
	return GaitDistance < 0.0 ? -1.0f : float(FMath::Fmod(GaitDistance, double(FMath::Max(CycleLength, 1.0f))) / double(FMath::Max(CycleLength, 1.0f)));
}

void ADreamCityPerson::SetCrowdFade(const float Whiten, const float Fade)
{
	const FVector2f Now(FMath::Clamp(Whiten, 0.0f, 1.0f), FMath::Clamp(Fade, 0.0f, 1.0f));
	if (Now == Faded)
	{
		return;
	}
	Faded = Now;
	SetDrawnData(DreamCity::Crowd::WhitenData, Now.X);
	SetDrawnData(DreamCity::Crowd::FadeData, Now.Y);
}

void ADreamCityPerson::SetCrowdGlitch(const bool bInGlitch)
{
	if (bInGlitch == bGlitch)
	{
		return;
	}
	bGlitch = bInGlitch;
	// Drawn as it stood: its animation held where it was, too.
	if (HasBody())
	{
		Body->bPauseAnims = bGlitch;
	}
	SetDrawnData(DreamCity::Crowd::GlitchData, bGlitch ? 1.0f : 0.0f);
}

void ADreamCityPerson::SetDrawnData(const int32 Index, const float Value)
{
	for (UPrimitiveComponent* Each : { static_cast<UPrimitiveComponent*>(Body.Get()), static_cast<UPrimitiveComponent*>(Outfit.Get()), static_cast<UPrimitiveComponent*>(Look.Get()) })
	{
		if (Each)
		{
			Each->SetCustomPrimitiveDataFloat(Index, Value);
		}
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
	switch (Hit)
	{
	case EDreamCityHit::Stagger:
		Stagger(Velocity, StaggerTime);
		break;
	case EDreamCityHit::KnockDown:
		Fall(Velocity, LieTime);
		break;
	default:
		Throw(Velocity, MaxLimpTime);
		break;
	}
}

bool ADreamCityPerson::React(const FDreamCityReaction& Reaction)
{
	const auto Or = [](const float Duration, const float Own) { return Duration > 0.0f ? double(Duration) : double(Own); };
	switch (Reaction.Step)
	{
	case EDreamCityReaction::Hold:
		Hold(Reaction.Duration);
		return true;
	case EDreamCityReaction::Stagger:
		Stagger(Reaction.Velocity, Or(Reaction.Duration, StaggerTime));
		return true;
	case EDreamCityReaction::Fall:
		Fall(Reaction.Velocity, Or(Reaction.Duration, LieTime));
		return true;
	case EDreamCityReaction::Limp:
		Throw(Reaction.Velocity, Or(Reaction.Duration, MaxLimpTime));
		return true;
	case EDreamCityReaction::GetUp:
		GetUpNow();
		return true;
	default:
		return false;
	}
}

void ADreamCityPerson::Stagger(const FVector& Velocity, const double Duration)
{
	using namespace DreamCityPersonPrivate;
	if (State == EDreamCityPersonState::Limp || State == EDreamCityPersonState::Down)
	{
		return;
	}
	// Pushed back from what brushed it, turning to it.
	const FVector Along = Flat(Velocity).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, GetActorForwardVector());
	Speed = 0.0f;
	SetActorRotation(FRotator(0.0, (-Along).Rotation().Yaw, 0.0));
	Push = Along * StaggerPush;
	Become(EDreamCityPersonState::Staggering, Duration);
	Play(StaggerAnimation ? StaggerAnimation.Get() : IdleAnimation.Get(), false);
}

void ADreamCityPerson::Fall(const FVector& Velocity, const double LieFor)
{
	using namespace DreamCityPersonPrivate;
	if (State == EDreamCityPersonState::Limp || State == EDreamCityPersonState::Down)
	{
		return;
	}
	Speed = 0.0f;
	if (FallAnimation && DrivesItsAnimation())
	{
		// Falling back, away from what hit it.
		const FVector Along = Flat(Velocity).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, GetActorForwardVector());
		SetActorRotation(FRotator(0.0, (-Along).Rotation().Yaw, 0.0));
		bFaceUp = true;
		Play(FallAnimation, false);
		Become(EDreamCityPersonState::Down, FallAnimation->GetPlayLength() + LieFor);
		return;
	}
	if (CanGoLimp())
	{
		GoLimp(Velocity * 0.5, MaxLimpTime);
		return;
	}
	// Nothing to fall with: it tips over where it stands, and lies.
	bFaceUp = true;
	Look->AddLocalRotation(FRotator(-90.0, 0.0, 0.0));
	Become(EDreamCityPersonState::Down, LieFor);
}

void ADreamCityPerson::Throw(const FVector& Velocity, const double MaxTime)
{
	if (State == EDreamCityPersonState::Limp)
	{
		return;
	}
	if (State == EDreamCityPersonState::Down)
	{
		// Knocked down already, with nothing to fall with: it lies as it lies.
		if (!CanGoLimp())
		{
			return;
		}
		Look->SetRelativeTransform(LookOnCapsule);
	}
	Speed = 0.0f;
	if (CanGoLimp())
	{
		GoLimp(Velocity, MaxTime);
		return;
	}
	bFaceUp = true;
	Look->AddLocalRotation(FRotator(-90.0, 0.0, 0.0));
	Become(EDreamCityPersonState::Down, LieTime);
}

void ADreamCityPerson::Hold(const double Duration)
{
	if (IsReacting())
	{
		return;
	}
	Speed = 0.0f;
	Play(IdleAnimation ? IdleAnimation.Get() : WalkAnimation.Get(), true, IdleAnimation ? 1.0f : 0.0f);
	Become(EDreamCityPersonState::Held, Duration > 0.0 ? Duration : 1.0);
}

void ADreamCityPerson::GetUpNow()
{
	if (State == EDreamCityPersonState::Limp)
	{
		GetUp();
	}
	else if (State == EDreamCityPersonState::Down)
	{
		Left = 0.0;
	}
}

void ADreamCityPerson::GoLimp(const FVector& Velocity, const double MaxTime)
{
	using namespace DreamCityPersonPrivate;
	Capsule->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetCollisionProfileName(TEXT("Ragdoll"));
	Body->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Body->SetSimulatePhysics(true);
	Body->SetAllPhysicsLinearVelocity(Velocity * ThrowShare + FVector(0.0, 0.0, Velocity.Size2D() * ThrowLift));
	Body->WakeAllRigidBodies();
	Playing = nullptr;
	Still = 0.0;
	LimpFor = 0.0;
	LimpLimit = MaxTime;
	Become(EDreamCityPersonState::Limp, MaxTime);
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
		Push *= FMath::Exp(-DeltaSeconds / FMath::Max(PushFades, 0.01f));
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
		if (Still >= StillFor || LimpFor >= LimpLimit)
		{
			GetUp();
		}
		break;
	}

	case EDreamCityPersonState::Held:
		Left -= DeltaSeconds;
		if (Left <= 0.0)
		{
			Become(EDreamCityPersonState::Walking, 0.0);
		}
		break;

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
		|| State == EDreamCityPersonState::GettingUp || State == EDreamCityPersonState::Held;
}

FTransform ADreamCityPerson::GetCrowdFeet() const
{
	return FTransform(FRotator(0.0, GetActorRotation().Yaw, 0.0), GetActorLocation() - FVector(0.0, 0.0, Capsule->GetScaledCapsuleHalfHeight()));
}

void ADreamCityPerson::SetCrowdBody(USkeletalMesh* InBody, UPhysicsAsset* Physics, UAnimSequenceBase* Walk, UAnimSequenceBase* Idle)
{
	if (InBody)
	{
		Body->SetSkeletalMeshAsset(InBody);
		Body->SetHiddenInGame(false);
		Playing = nullptr;
	}
	if (Physics)
	{
		Body->SetPhysicsAsset(Physics);
	}
	WalkAnimation = Walk ? Walk : WalkAnimation.Get();
	IdleAnimation = Idle ? Idle : IdleAnimation.Get();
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
