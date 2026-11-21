// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTestPlayer.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityInteractorComponent.h"
#include "DreamCityTestPoses.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace DreamCityTestPlayerPrivate
{
	const TCHAR* const BodyPath = TEXT("/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple.SKM_Manny_Simple");
	const TCHAR* const IdlePath = TEXT("/Game/Characters/Mannequins/Anims/Unarmed/MM_Idle.MM_Idle");

	/** The kinds of point the host has poses for. */
	const FName Kinds[] = { TEXT("seat"), TEXT("lean"), TEXT("lie") };

	/** Seconds onto what it takes, or off it. */
	constexpr double MoveTime = 0.3;
}

ADreamCityTestPlayer::ADreamCityTestPlayer()
{
	using namespace DreamCityTestPlayerPrivate;
	PrimaryActorTick.bCanEverTick = true;
	Interactor = CreateDefaultSubobject<UDreamCityInteractorComponent>(TEXT("Interactor"));
	if (USkeletalMesh* Body = LoadObject<USkeletalMesh>(nullptr, BodyPath))
	{
		GetMesh()->SetSkeletalMesh(Body);
	}
	// The mannequin made facing +Y, its feet at the foot of the capsule.
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.0, 0.0, -GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()), FRotator(0.0, -90.0, 0.0));
}

void ADreamCityTestPlayer::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindKey(EKeys::E, IE_Pressed, this, &ADreamCityTestPlayer::ToggleSit);
}

void ADreamCityTestPlayer::ToggleSit()
{
	if (bSat)
	{
		Stand();
	}
	else
	{
		Sit();
	}
}

void ADreamCityTestPlayer::PutFeet(const FTransform& Feet)
{
	SetActorLocationAndRotation(Feet.GetLocation() + FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()), FRotator(0.0, Feet.Rotator().Yaw, 0.0));
}

void ADreamCityTestPlayer::MoveTo(const FTransform& Feet, UAnimSequence* Play)
{
	From = FTransform(GetActorRotation(), GetActorLocation() - FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight()));
	To = Feet;
	Moving = 0.0;
	if (Play)
	{
		GetMesh()->PlayAnimation(Play, true);
	}
}

bool ADreamCityTestPlayer::Sit()
{
	using namespace DreamCityTestPlayerPrivate;
	FTransform Entry;
	FTransform Point;
	Interactor->LookForFocus();
	FDreamCitySpotFocus Focus;
	if (bSat || !Interactor->GetFocus(Focus) || !Interactor->Interact(Entry, Point))
	{
		return false;
	}
	// Stepped to its way in at once, and onto it; still, colliding with none of it, and in use as it is on it.
	GetCharacterMovement()->DisableMovement();
	SetActorEnableCollision(false);
	PutFeet(Entry);
	Pose = UDreamCityTestSitDemo::PoseFor(this, Focus.Kind);
	MoveTo(Point, Pose);
	bSat = true;
	return true;
}

void ADreamCityTestPlayer::Stand()
{
	using namespace DreamCityTestPlayerPrivate;
	FDreamCitySpotFocus Held;
	if (!bSat || !Interactor->GetHeld(Held))
	{
		bSat = false;
		return;
	}
	Interactor->Release();
	MoveTo(Held.Entry, LoadObject<UAnimSequence>(nullptr, IdlePath));
	bSat = false;
}

void ADreamCityTestPlayer::Tick(const float DeltaSeconds)
{
	using namespace DreamCityTestPlayerPrivate;
	Super::Tick(DeltaSeconds);
	if (Moving < 0.0)
	{
		return;
	}
	Moving += DeltaSeconds;
	const double Share = FMath::Clamp(Moving / MoveTime, 0.0, 1.0);
	FTransform Between;
	Between.Blend(From, To, float(Share));
	PutFeet(Between);
	if (Share >= 1.0)
	{
		Moving = -1.0;
		if (bSat)
		{
			Interactor->Occupy();
		}
		else
		{
			SetActorEnableCollision(true);
			GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
	}
}

bool UDreamCityTestSitDemo::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	FString Places;
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld()
		&& (FParse::Param(FCommandLine::Get(), TEXT("DreamCityPoses")) || FParse::Value(FCommandLine::Get(), TEXT("DreamCitySitDemo="), Places));
}

TStatId UDreamCityTestSitDemo::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityTestSitDemo, STATGROUP_Tickables);
}

UAnimSequence* UDreamCityTestSitDemo::PoseFor(const UObject* Context, const FName Kind)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	const UDreamCityTestSitDemo* Demo = World ? World->GetSubsystem<UDreamCityTestSitDemo>() : nullptr;
	if (!Demo)
	{
		return nullptr;
	}
	for (UAnimSequence* Each : Demo->Poses)
	{
		if (Each && Each->GetName().EndsWith(Kind.ToString()))
		{
			return Each;
		}
	}
	return nullptr;
}

void UDreamCityTestSitDemo::OnWorldBeginPlay(UWorld& InWorld)
{
	using namespace DreamCityTestPlayerPrivate;
	Super::OnWorldBeginPlay(InWorld);
	// The host's poses, for every crowd whose people have none of a kind of point.
	if (USkeleton* Skeleton = LoadObject<USkeleton>(nullptr, DreamCityTestPoses::SkeletonPath))
	{
		for (const FName Kind : Kinds)
		{
			if (UAnimSequence* Made = DreamCityTestPoses::Make(*Skeleton, Kind, this))
			{
				Poses.Add(Made);
			}
		}
	}
	TArray<FDreamCityPersonPose> Given;
	for (const FName Kind : Kinds)
	{
		if (UAnimSequence* Each = PoseFor(this, Kind))
		{
			FDreamCityPersonPose& Pose = Given.AddDefaulted_GetRef();
			Pose.Kind = Kind;
			Pose.Loop = Each;
		}
	}
	for (TActorIterator<AActor> It(&InWorld); It && !Given.IsEmpty(); ++It)
	{
		TArray<UDreamCityCrowdComponent*> Crowds;
		It->GetComponents(Crowds);
		for (UDreamCityCrowdComponent* Crowd : Crowds)
		{
			if (Crowd->Poses.IsEmpty())
			{
				Crowd->Poses = Given;
			}
		}
	}
	// The placeholder players, each a player of its own, where the switch has them.
	FString Places;
	if (!FParse::Value(FCommandLine::Get(), TEXT("DreamCitySitDemo="), Places, /*bShouldStopOnSeparator*/ false))
	{
		return;
	}
	TArray<FString> Entries;
	Places.ParseIntoArray(Entries, TEXT(";"));
	for (const FString& Entry : Entries)
	{
		TArray<FString> Numbers;
		if (Entry.ParseIntoArray(Numbers, TEXT(",")) < 4)
		{
			continue;
		}
		const FVector At(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2]));
		FActorSpawnParameters Parameters;
		Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ADreamCityTestPlayer* Player = InWorld.SpawnActor<ADreamCityTestPlayer>(At + FVector(0.0, 0.0, 90.0), FRotator(0.0, FCString::Atod(*Numbers[3]), 0.0), Parameters);
		if (Player)
		{
			Player->Interactor->PlayerIndex = Players.Num();
			Player->GetMesh()->PlayAnimation(LoadObject<UAnimSequence>(nullptr, IdlePath), true);
			Players.Add(Player);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %d placeholder players, %d poses made by code"), Players.Num(), Poses.Num());
}

void UDreamCityTestSitDemo::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	Waited += DeltaTime;
	if (bSat || Players.IsEmpty() || Waited < 2.0)
	{
		return;
	}
	bSat = true;
	for (ADreamCityTestPlayer* Player : Players)
	{
		const bool bDid = Player && Player->Sit();
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s %s"), *GetNameSafe(Player), bDid ? TEXT("sits") : TEXT("found nothing to sit on"));
	}
}
