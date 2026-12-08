// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTestPlayer.h"

#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionComponent.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractorComponent.h"
#include "DreamCityPieceActor.h"
#include "DreamCityTestPoses.h"
#include "Engine/DataAsset.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "UObject/UObjectIterator.h"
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
	const TCHAR* const WalkPath = TEXT("/Game/Characters/Mannequins/Anims/Unarmed/Walk/MF_Unarmed_Walk_Fwd.MF_Unarmed_Walk_Fwd");

	/** The kinds of point the host has poses for; and its poses of carrying, in both hands and in one. */
	const FName Kinds[] = { TEXT("seat"), TEXT("lean"), TEXT("lie") };
	const FName CarryKinds[] = { TEXT("carry"), TEXT("hold") };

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
	// What it carries in both hands held where its pose of carrying has its hands.
	Interactor->HoldAt = DreamCityTestPoses::HoldAt;
}

void ADreamCityTestPlayer::BeginPlay()
{
	Super::BeginPlay();
	Interactor->OnPutDown.AddDynamic(this, &ADreamCityTestPlayer::HearLetGo);
	Interactor->OnCarryLost.AddDynamic(this, &ADreamCityTestPlayer::HearLetGo);
	Interactor->OnLost.AddDynamic(this, &ADreamCityTestPlayer::HearLost);
}

void ADreamCityTestPlayer::HearLost(const FDreamCitySpotFocus& Held, const EDreamCitySpotLoss Why)
{
	using namespace DreamCityTestPlayerPrivate;
	// Put off what it sat on -- the piece knocked over or broken under it: on its feet at once, where it came on to it from.
	if (bSat)
	{
		bSat = false;
		MoveTo(Held.Entry, LoadObject<UAnimSequence>(nullptr, IdlePath));
	}
}

bool ADreamCityTestPlayer::PickUpBefore()
{
	FDreamCityPieceFocus Piece;
	Interactor->LookForFocus();
	if (bSat || !Interactor->GetPieceFocus(Piece))
	{
		return false;
	}
	// In one hand, at the hand; in both, at the interactor's own hold before the chest.
	const bool bOneHand = Piece.Hands <= 1 && GetMesh()->DoesSocketExist(DreamCityTestPoses::HoldHand);
	Interactor->SetHoldAt(bOneHand ? GetMesh() : nullptr, bOneHand ? DreamCityTestPoses::HoldHand : NAME_None);
	if (!Interactor->PickUp())
	{
		Interactor->SetHoldAt(nullptr);
		return false;
	}
	if (UAnimSequence* Holding = UDreamCityTestSitDemo::PoseFor(this, bOneHand ? FName(TEXT("hold")) : FName(TEXT("carry"))))
	{
		GetMesh()->PlayAnimation(Holding, true);
	}
	return true;
}

void ADreamCityTestPlayer::HearLetGo(const FDreamCityPieceFocus& Piece)
{
	using namespace DreamCityTestPlayerPrivate;
	Interactor->SetHoldAt(nullptr);
	if (!bSat)
	{
		GetMesh()->PlayAnimation(LoadObject<UAnimSequence>(nullptr, IdlePath), true);
	}
}

void ADreamCityTestPlayer::SetupPlayerInputComponent(UInputComponent* Input)
{
	Super::SetupPlayerInputComponent(Input);
	Input->BindKey(EKeys::E, IE_Pressed, this, &ADreamCityTestPlayer::ToggleSit);
	Input->BindKey(EKeys::F, IE_Pressed, this, &ADreamCityTestPlayer::KickAhead);
	Input->BindKey(EKeys::T, IE_Pressed, this, &ADreamCityTestPlayer::ThrowCarried);
}

void ADreamCityTestPlayer::ThrowCarried()
{
	const bool bThrown = Interactor->ThrowCarried();
	UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s throws %s"), *GetName(), bThrown ? TEXT("what it carries") : TEXT("nothing"));
}

void ADreamCityTestPlayer::KickAhead()
{
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	if (!Interaction || bSat)
	{
		return;
	}
	// Before its feet, knee high, a metre and a half on.
	const FVector Forward = GetActorForwardVector();
	const FVector Knee = GetActorLocation() - FVector(0.0, 0.0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * 0.5);
	FHitResult Hit;
	FCollisionQueryParams Params(TEXT("DreamCityKick"), false, this);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Knee, Knee + Forward * 150.0, ECC_WorldStatic, Params))
	{
		return;
	}
	const UDreamCityData* City = nullptr;
	FDreamCityId Piece;
	if (Interaction->ResolveHit(Hit, City, Piece) && City)
	{
		const bool bKicked = Interaction->Kick(*City, Piece, Forward * 700.0 + FVector(0.0, 0.0, 150.0), this);
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s kicks %s: %s"), *GetName(), *Piece.ToString(), bKicked ? TEXT("it goes") : TEXT("it does not move"));
	}
}

void ADreamCityTestPlayer::ToggleSit()
{
	// Carrying: put down before it. A piece to pick up before it, nearer than any point: picked up.
	FDreamCityPieceFocus Piece;
	if (Interactor->GetCarried(Piece))
	{
		Interactor->PutDown();
		return;
	}
	if (!bSat)
	{
		Interactor->LookForFocus();
		FDreamCitySpotFocus Spot;
		const double ToPiece = Interactor->GetPieceFocus(Piece) ? FVector::Dist2D(Piece.Transform.GetLocation(), GetActorLocation()) : TNumericLimits<double>::Max();
		const double ToSpot = Interactor->GetFocus(Spot) ? FVector::Dist2D(Spot.Point.GetLocation(), GetActorLocation()) : TNumericLimits<double>::Max();
		if (ToPiece < ToSpot && PickUpBefore())
		{
			return;
		}
	}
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
	if (bSat || !Interactor->GetFocus(Focus))
	{
		return false;
	}
	// A door's way through: the door opened, or shut, nobody sat.
	if (Focus.Kind == DreamCity::Interaction::Use && Focus.Tags.Contains(TEXT("door")))
	{
		const bool bDid = Interactor->Interact(Entry, Point);
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s %s the door before them"), *GetName(), bDid ? TEXT("opens or shuts") : TEXT("is kept out by"));
		return bDid;
	}
	if (!Interactor->Interact(Entry, Point))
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
		&& (FParse::Param(FCommandLine::Get(), TEXT("DreamCityPoses")) || FParse::Value(FCommandLine::Get(), TEXT("DreamCitySitDemo="), Places)
			|| FParse::Value(FCommandLine::Get(), TEXT("DreamCityKnock="), Places) || FParse::Value(FCommandLine::Get(), TEXT("DreamCityKick="), Places)
			|| FParse::Value(FCommandLine::Get(), TEXT("DreamCityBreak="), Places)
			|| FParse::Value(FCommandLine::Get(), TEXT("DreamCityOpenDoor="), Places) || FParse::Value(FCommandLine::Get(), TEXT("DreamCityHour="), Places)
			|| FParse::Value(FCommandLine::Get(), TEXT("DreamCityStand="), Places) || FParse::Value(FCommandLine::Get(), TEXT("DreamCityCarry="), Places)
			|| FParse::Value(FCommandLine::Get(), TEXT("DreamCitySaveLoad="), Places) || FParse::Param(FCommandLine::Get(), TEXT("DreamCityTellCells"))
			|| FParse::Value(FCommandLine::Get(), TEXT("DreamCityCrowdPopulation="), Places) || FParse::Value(FCommandLine::Get(), TEXT("DreamCityGoals="), Places));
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
	// What the doors and the points used tell, said in the log: who opened what, who was kept out and why.
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&InWorld))
	{
		Agents->OnAgentEvent.AddWeakLambda(this, [Agents](const FDreamCityAgentEvent& Event)
		{
			if (const FDreamCityDoorEvent* Door = Event.Payload.GetPtr<FDreamCityDoorEvent>())
			{
				UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s: door %d (into %s) at %s by %s from %s at %.1f o'clock%s%s"), *Event.Tag.ToString(), Door->Item,
					*UEnum::GetValueAsString(Door->Kind), *Event.Location.ToString(), *Door->User.ToString(), *UEnum::GetValueAsString(Door->Side), Agents->GetHourOfDay(),
					Door->bForced ? TEXT(", forced") : TEXT(""),
					Event.Tag == DreamCity::Tags::DoorRefused ? *FString::Printf(TEXT(", %s by the %s layer"), *UEnum::GetValueAsString(Door->Access), *UEnum::GetValueAsString(Door->SaidBy)) : TEXT(""));
			}
			else if (const FDreamCityPieceEvent* Piece = Event.Payload.GetPtr<FDreamCityPieceEvent>(); Piece && (Event.Tag == DreamCity::Tags::PieceTaken || Event.Tag == DreamCity::Tags::PieceMoved))
			{
				UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s: piece %s at %s by %s%s"), *Event.Tag.ToString(), *Piece->Piece.ToString(), *Event.Location.ToString(),
					*Piece->Holder.ToString(), Piece->bStowed ? TEXT(", put away") : TEXT(""));
			}
			else if (const FDreamCityPieceEvent* Broken = Event.Payload.GetPtr<FDreamCityPieceEvent>(); Broken && Event.Tag == DreamCity::Tags::PieceBroken)
			{
				UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s: piece %s at %s by %s, %d of its pieces flung"), *Event.Tag.ToString(), *Broken->Piece.ToString(),
					*Event.Location.ToString(), *GetNameSafe(Broken->By.Get()), Broken->Flung);
			}
			else if (Event.Tag == DreamCity::Tags::SpotUsed)
			{
				const FDreamCitySpotEvent* Spot = Event.Payload.GetPtr<FDreamCitySpotEvent>();
				UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s: %s at %s by %s"), *Event.Tag.ToString(), Spot ? *FString::JoinBy(Spot->Tags, TEXT(","), [](const FName Tag) { return Tag.ToString(); }) : TEXT(""),
					*Event.Location.ToString(), Spot ? *Spot->User.ToString() : TEXT("?"));
			}
		});
	}
	// To save and load: each city given the interaction component a game keeps its pieces with.
	FString SaveAt;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCitySaveLoad="), SaveAt))
	{
		for (TActorIterator<ADreamCityActor> It(&InWorld); It; ++It)
		{
			if (It->City && !It->FindComponentByClass<UDreamCityInteractionComponent>())
			{
				UDreamCityInteractionComponent* Kept = NewObject<UDreamCityInteractionComponent>(*It, TEXT("DreamCitySaveDemo"));
				Kept->City = It->City;
				Kept->RegisterComponent();
			}
		}
	}
	// The city's clock held at the hour -DreamCityHour= says: a shop's door locked at night.
	float Hour = -1.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityHour="), Hour) && Hour >= 0.0f)
	{
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&InWorld))
		{
			Agents->HoldHourOfDay(Hour);
			UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: the city's clock held at %.1f"), Hour);
		}
	}
	// The host's poses, for every crowd whose people have none of a kind of point.
	if (USkeleton* Skeleton = LoadObject<USkeleton>(nullptr, DreamCityTestPoses::SkeletonPath))
	{
		for (const TConstArrayView<FName> Of : { TConstArrayView<FName>(Kinds), TConstArrayView<FName>(CarryKinds) })
		{
			for (const FName Kind : Of)
			{
				if (UAnimSequence* Made = DreamCityTestPoses::Make(*Skeleton, Kind, this))
				{
					Poses.Add(Made);
				}
			}
		}
	}
	for (const FName Kind : Kinds)
	{
		if (UAnimSequence* Each = PoseFor(this, Kind))
		{
			FDreamCityPersonPose& Pose = Given.AddDefaulted_GetRef();
			Pose.Kind = Kind;
			Pose.Loop = Each;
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
			// Of one kind of point alone, where the place says: a bench to lie on, not its seats.
			if (Numbers.IsValidIndex(4))
			{
				Player->Interactor->Kinds = { FName(*Numbers[4].TrimStartAndEnd()) };
			}
			Player->Interactor->PlayerIndex = Players.Num();
			Player->GetMesh()->PlayAnimation(LoadObject<UAnimSequence>(nullptr, IdlePath), true);
			Players.Add(Player);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %d placeholder players, %d poses made by code"), Players.Num(), Poses.Num());
}

void UDreamCityTestSitDemo::TendThrows()
{
	float At = 3.0f;
	FParse::Value(FCommandLine::Get(), TEXT("DreamCityThrowAt="), At);
	// The points within 2.5 m of where -DreamCityWatch=x,y,z says, and who holds them, as it throws and every 2 s for 10 s.
	FString WatchText;
	TArray<FString> Watch;
	if (Waited >= At + 2.0 * Watched && Watched <= 5 && FParse::Value(FCommandLine::Get(), TEXT("DreamCityWatch="), WatchText, /*bShouldStopOnSeparator*/ false) && WatchText.ParseIntoArray(Watch, TEXT(",")) == 3)
	{
		if (UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this))
		{
			FDreamCitySpotSearch Search;
			Search.Query.Location = FVector(FCString::Atod(*Watch[0]), FCString::Atod(*Watch[1]), FCString::Atod(*Watch[2]));
			Search.Query.Radius = 250.0;
			Search.Query.Below = 300.0;
			Search.Query.Above = 300.0;
			Search.bTaken = true;
			TArray<FDreamCityFoundSpot> Near;
			Interaction->FindSpots(Search, Near);
			TArray<FString> Said;
			for (const FDreamCityFoundSpot& Each : Near)
			{
				Said.Add(FString::Printf(TEXT("%s %s"), *Each.Spot.Kind.ToString(), *UEnum::GetValueAsString(Each.State).RightChop(21)));
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %.0f s after it throws, %d points near %s: %s"), 2.0 * Watched, Near.Num(), *Search.Query.Location.ToString(),
				*FString::Join(Said, TEXT(", ")));
		}
		++Watched;
	}
	// Going still 8 s after -- a lamp rolling on -- said once it lies still, 30 s after at the latest.
	const ADreamCityPieceActor* HitBody = bThrown && HitCity.IsValid() && UDreamCityInteractionSubsystem::Get(this)
		? UDreamCityInteractionSubsystem::Get(this)->FindPromoted(*HitCity, HitPiece) : nullptr;
	if (bThrown && !bToldHit && HitCity.IsValid() && Waited >= At + 8.0 && (!HitBody || !HitBody->IsLoose() || Waited >= At + 30.0))
	{
		bToldHit = true;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
		const FDreamCityPieceState* State = Interaction ? Interaction->PieceStateOf(*HitCity, HitPiece) : nullptr;
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %.0f s after, piece %s is %s at %s turned %s, off bits %d; %d with a body; %s"), Waited - At, *HitPiece.ToString(),
			State ? *UEnum::GetValueAsString(State->Where) : TEXT("as it was baked"), State ? *State->Transform.GetLocation().ToString() : TEXT("-"),
			State ? *State->Transform.Rotator().ToString() : TEXT("-"), State ? int32(State->Off) : 0, Interaction ? Interaction->NumPromoted() : 0,
			Interaction ? *Interaction->Report() : TEXT("no interaction"));
	}
	if (bThrown || Waited < At)
	{
		return;
	}
	bThrown = true;
	UWorld* World = GetWorld();
	if (const UDreamCityInteractionSubsystem* Before = UDreamCityInteractionSubsystem::Get(this))
	{
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: as it throws, %s"), *Before->Report());
	}
	const auto Each = [](const TCHAR* Switch, const int32 Least, TFunctionRef<void(const TArray<double>&)> Do)
	{
		FString Value;
		if (!FParse::Value(FCommandLine::Get(), Switch, Value, /*bShouldStopOnSeparator*/ false))
		{
			return;
		}
		TArray<FString> Entries;
		Value.ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			TArray<FString> Words;
			Entry.ParseIntoArray(Words, TEXT(","));
			TArray<double> Numbers;
			for (const FString& Word : Words)
			{
				Numbers.Add(FCString::Atod(*Word));
			}
			if (Numbers.Num() >= Least)
			{
				Do(Numbers);
			}
		}
	};
	// A box the size of a small car, thrown.
	Each(TEXT("DreamCityKnock="), 6, [this, World](const TArray<double>& Numbers)
	{
		AStaticMeshActor* Box = World->SpawnActor<AStaticMeshActor>(FVector(Numbers[0], Numbers[1], Numbers[2]), FVector(Numbers[3], Numbers[4], 0.0).Rotation());
		if (!Box)
		{
			return;
		}
		UStaticMeshComponent* Mesh = Box->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Box->SetActorScale3D(FVector(3.8, 1.7, 1.2));
		Mesh->SetSimulatePhysics(true);
		Mesh->SetMassOverrideInKg(NAME_None, float(Numbers.IsValidIndex(6) ? Numbers[6] : 1200.0), true);
		Mesh->SetNotifyRigidBodyCollision(true);
		Mesh->OnComponentHit.AddDynamic(this, &UDreamCityTestSitDemo::BoxHit);
		Mesh->SetPhysicsLinearVelocity(FVector(Numbers[3], Numbers[4], Numbers[5]));
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: a box thrown from %s at %s"), *Box->GetActorLocation().ToString(), *FVector(Numbers[3], Numbers[4], Numbers[5]).ToString());
	});
	// The piece that reacts nearest there, within 3 m, kicked.
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	Each(TEXT("DreamCityKick="), 6, [World, Interaction](const TArray<double>& Numbers)
	{
		const FVector At(Numbers[0], Numbers[1], Numbers[2]);
		const UDreamCityData* City = nullptr;
		int32 Item = INDEX_NONE;
		for (TActorIterator<ADreamCityActor> It(World); It && Item == INDEX_NONE; ++It)
		{
			if (const UDreamCityData* Data = It->City.Get())
			{
				const FDreamCityInteractionItems& Items = Data->Interaction.Items;
				TArray<int32> Found;
				DreamCity::Interaction::FindItems(Data->Interaction, At, 300.0, 300.0, 300.0,
					[&Items](const int32 Each) { return (Items.Flags[Each] & DreamCity::Interaction::ItemFlags::Reacts) != 0; }, 1, Found);
				if (!Found.IsEmpty())
				{
					City = Data;
					Item = Found[0];
				}
			}
		}
		const bool bKicked = Interaction && City && Interaction->Kick(*City, City->Interaction.Items.Pieces[Item], FVector(Numbers[3], Numbers[4], Numbers[5]));
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: kick near %s: %s"), *At.ToString(), !City ? TEXT("no piece that reacts there")
			: *FString::Printf(TEXT("the piece at %s %s"), *FVector(City->Interaction.Items.Locations[Item]).ToString(), bKicked ? TEXT("goes") : TEXT("does not move")));
	});
	// The piece that reacts nearest there, within 3 m, hit going at that speed: broken, where its react says Break.
	Each(TEXT("DreamCityBreak="), 6, [World, Interaction](const TArray<double>& Numbers)
	{
		const FVector At(Numbers[0], Numbers[1], Numbers[2]);
		const UDreamCityData* City = nullptr;
		int32 Item = INDEX_NONE;
		for (TActorIterator<ADreamCityActor> It(World); It && Item == INDEX_NONE; ++It)
		{
			if (const UDreamCityData* Data = It->City.Get())
			{
				const FDreamCityInteractionItems& Items = Data->Interaction.Items;
				TArray<int32> Found;
				DreamCity::Interaction::FindItems(Data->Interaction, At, 300.0, 300.0, 300.0,
					[&Items](const int32 Each) { return (Items.Flags[Each] & DreamCity::Interaction::ItemFlags::Reacts) != 0; }, 1, Found);
				if (!Found.IsEmpty())
				{
					City = Data;
					Item = Found[0];
				}
			}
		}
		const bool bHit = Interaction && City && Interaction->Knock(*City, City->Interaction.Items.Pieces[Item], FVector(Numbers[3], Numbers[4], Numbers[5]));
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: break near %s: %s"), *At.ToString(), !City ? TEXT("no piece that reacts there")
			: *FString::Printf(TEXT("the piece at %s %s"), *FVector(City->Interaction.Items.Locations[Item]).ToString(), bHit ? TEXT("is hit") : TEXT("does not move")));
	});
	// Someone standing there, as a player's capsule stands in the way, for so many seconds: what a door swinging stops at.
	Each(TEXT("DreamCityStand="), 4, [this, World](const TArray<double>& Numbers)
	{
		AActor* Figure = World->SpawnActor<AActor>(FVector(Numbers[0], Numbers[1], Numbers[2]), FRotator::ZeroRotator);
		if (!Figure)
		{
			return;
		}
		UCapsuleComponent* Body = NewObject<UCapsuleComponent>(Figure, TEXT("Body"));
		Body->InitCapsuleSize(25.0f, 90.0f);
		Body->SetCollisionObjectType(ECC_Pawn);
		Body->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Body->SetCollisionResponseToAllChannels(ECR_Overlap);
		Figure->SetRootComponent(Body);
		Body->RegisterComponent();
		Figure->SetActorLocation(FVector(Numbers[0], Numbers[1], Numbers[2] + 90.0));
		UStaticMeshComponent* Look = NewObject<UStaticMeshComponent>(Figure, TEXT("Look"));
		Look->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
		Look->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Look->SetupAttachment(Body);
		Look->SetRelativeScale3D(FVector(0.5, 0.5, 1.8));
		Look->RegisterComponent();
		Figure->SetLifeSpan(float(FMath::Max(Numbers[3], 0.1)));
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: someone stands at %s for %.1f s"), *Figure->GetActorLocation().ToString(), Numbers[3]);
	});
	// The door nearest there, within 3 m, opened by the first player: from inside where the fourth number is 1, whatever its
	// lock says where the fifth is.
	Each(TEXT("DreamCityOpenDoor="), 3, [World, Interaction](const TArray<double>& Numbers)
	{
		const FVector At(Numbers[0], Numbers[1], Numbers[2]);
		const UDreamCityData* City = nullptr;
		int32 Item = INDEX_NONE;
		for (TActorIterator<ADreamCityActor> It(World); It && Item == INDEX_NONE; ++It)
		{
			if (const UDreamCityData* Data = It->City.Get())
			{
				const FDreamCityInteractionItems& Items = Data->Interaction.Items;
				TArray<int32> Found;
				DreamCity::Interaction::FindItems(Data->Interaction, At, 300.0, 300.0, 300.0,
					[&Items](const int32 Each) { return (Items.Flags[Each] & DreamCity::Interaction::ItemFlags::Door) != 0; }, 1, Found);
				if (!Found.IsEmpty())
				{
					City = Data;
					Item = Found[0];
				}
			}
		}
		const EDreamCityDoorSide Side = Numbers.IsValidIndex(3) && Numbers[3] == 1.0 ? EDreamCityDoorSide::Inside : EDreamCityDoorSide::Outside;
		const bool bForce = Numbers.IsValidIndex(4) && Numbers[4] == 1.0;
		const bool bOpened = Interaction && City && Interaction->OpenDoor(*City, Item, FDreamCitySpotUser::OfPlayer(0), Side, bForce);
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: door near %s: %s"), *At.ToString(), !City ? TEXT("no door there")
			: *FString::Printf(TEXT("the door at %s %s"), *FVector(City->Interaction.Items.Locations[Item]).ToString(), bOpened ? TEXT("opens") : TEXT("is kept shut")));
	});
}

void UDreamCityTestSitDemo::TendCarry()
{
	ADreamCityTestPlayer* Player = Players.IsEmpty() ? nullptr : Players[0].Get();
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	UWorld* World = GetWorld();
	// A switch's numbers, once its time -- its last number -- has come.
	const auto Due = [this](const TCHAR* Switch, const int32 Least, TArray<double>& Numbers)
	{
		FString Value;
		TArray<FString> Parts;
		if (CarryDone.Contains(Switch) || !FParse::Value(FCommandLine::Get(), Switch, Value, /*bShouldStopOnSeparator*/ false) || Value.ParseIntoArray(Parts, TEXT(",")) < Least)
		{
			return false;
		}
		Numbers.Reset();
		for (const FString& Part : Parts)
		{
			Numbers.Add(FCString::Atod(*Part));
		}
		if (Waited < Numbers.Last())
		{
			return false;
		}
		CarryDone.Add(Switch);
		return true;
	};
	// The ground under a place, else the place.
	const auto GroundAt = [World, Player](const FVector& At)
	{
		FHitResult Hit;
		FCollisionQueryParams Params(TEXT("DreamCityCarryDemo"), false, Player);
		return World && World->LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, 200.0), At - FVector(0.0, 0.0, 500.0), ECC_WorldStatic, Params) ? FVector(Hit.ImpactPoint) : At;
	};
	TArray<double> Numbers;
	if (Player && Interaction && Due(TEXT("DreamCityCarry="), 4, Numbers))
	{
		const FVector At(Numbers[0], Numbers[1], Numbers[2]);
		TArray<UDreamCityInteractionSubsystem::FCarriable> Found;
		Interaction->FindCarriable(At, 300.0, 300.0, 300.0, Found);
		bool bPicked = false;
		if (!Found.IsEmpty())
		{
			// Beside it, 80 cm off on the side the player was, facing it.
			const FVector Piece = Found[0].Transform.GetLocation();
			const FVector Away = (Player->GetActorLocation() - Piece).GetSafeNormal2D(UE_DOUBLE_SMALL_NUMBER, FVector::ForwardVector);
			Player->PutFeet(FTransform(FRotationMatrix::MakeFromX(-Away).Rotator(), GroundAt(Piece + Away * 80.0)));
			bPicked = Player->PickUpBefore();
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s picks up near %s: %s"), *Player->GetName(), *At.ToString(), Found.IsEmpty() ? TEXT("nothing to carry there")
			: bPicked ? *FString::Printf(TEXT("the piece at %s"), *Found[0].Transform.GetLocation().ToString()) : TEXT("it is not taken"));
	}
	if (Player && Due(TEXT("DreamCityCarryTo="), 5, Numbers))
	{
		Player->PutFeet(FTransform(FRotator(0.0, Numbers[3], 0.0), GroundAt(FVector(Numbers[0], Numbers[1], Numbers[2]))));
		FDreamCityPieceFocus Carried;
		Player->Interactor->GetCarried(Carried);
		const bool bDown = Player->Interactor->PutDown();
		const FDreamCityPieceState* State = bDown && Interaction ? Interaction->PieceStateOf(*Carried.City, Carried.Piece) : nullptr;
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s puts down what it carries: %s"), *Player->GetName(), State ? *FString::Printf(TEXT("at %s"), *State->Transform.GetLocation().ToString())
			: TEXT("nothing put down"));
	}
	if (Player && Due(TEXT("DreamCityThrowCarried="), 1, Numbers))
	{
		Player->ThrowCarried();
	}
	if (Interaction && FParse::Param(FCommandLine::Get(), TEXT("DreamCityTellCells")) && Waited >= CellsToldAt + 1.0)
	{
		CellsToldAt = Waited;
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: at %.1f s, %d cells drawn, %d pieces drawn moved"), Waited, Interaction->NumDrawnCells(), Interaction->NumMovedDrawn());
	}
	if (Due(TEXT("DreamCitySaveLoad="), 1, Numbers))
	{
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this))
		{
			const FDreamCityAgentsState Saved = Agents->CaptureState();
			if (Interaction)
			{
				Interaction->RestoreAll();
				UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: saved, %d parts; a new round begun: %s"), Saved.Parts.Num(), *Interaction->Report());
			}
			Agents->RestoreState(Saved);
			UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: loaded again: %s"), Interaction ? *Interaction->Report() : TEXT("no interaction"));
		}
	}
}

void UDreamCityTestSitDemo::BoxHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit)
{
	if (++BoxHits > 8 || !HitComponent)
	{
		return;
	}
	const UDreamCityData* City = nullptr;
	FDreamCityId Piece;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(this);
	const bool bPiece = Interaction && Interaction->ResolveHit(Hit, City, Piece) && City;
	if (bPiece && !HitCity.IsValid())
	{
		HitCity = City;
		HitPiece = Piece;
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: the box hit %s (%s, instance %d, %s) at %s going %.0f cm/s, impulse %.0f: %s"),
		*GetNameSafe(OtherComp), *GetNameSafe(OtherActor), Hit.Item,
		!OtherComp ? TEXT("none") : OtherComp->Mobility == EComponentMobility::Movable ? TEXT("movable") : TEXT("not movable"),
		*FVector(Hit.ImpactPoint).ToString(), HitComponent->GetPhysicsLinearVelocity().Size(), NormalImpulse.Size(),
		bPiece ? *FString::Printf(TEXT("piece %s of %s"), *Piece.ToString(), *GetNameSafe(City)) : TEXT("no piece of a city"));
}

void UDreamCityTestSitDemo::TendCrowds()
{
	using namespace DreamCityTestPlayerPrivate;
	// Each crowd of the world once, as it comes -- a tour's own among them, made as it begins.
	float Seats = 0.0f;
	const bool bSeats = FParse::Value(FCommandLine::Get(), TEXT("DreamCitySeats="), Seats);
	float Stops = 0.0f;
	const bool bStops = FParse::Value(FCommandLine::Get(), TEXT("DreamCityStops="), Stops);
	float Shops = 0.0f;
	const bool bShops = FParse::Value(FCommandLine::Get(), TEXT("DreamCityShops="), Shops);
	FString Far;
	const bool bBody = FParse::Value(FCommandLine::Get(), TEXT("DreamCityCrowdBody="), Far);
	// Goals of other kinds -- -DreamCityGoals=lean:6,lie:6, a point's kind or tag and its weight -- at every hour.
	TArray<TPair<FName, float>> Goals;
	FString GoalsSaid;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityGoals="), GoalsSaid, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Parts;
		GoalsSaid.ParseIntoArray(Parts, TEXT(","));
		for (const FString& Part : Parts)
		{
			FString Name;
			FString Weight;
			if (Part.Split(TEXT(":"), &Name, &Weight))
			{
				Goals.Emplace(FName(*Name.TrimStartAndEnd()), FCString::Atof(*Weight));
			}
		}
	}
	// A population of people to be made of -- DreamVEd's, a data asset read by its properties' names -- in place of the crowd's.
	FString PopulationPath;
	UDataAsset* Population = FParse::Value(FCommandLine::Get(), TEXT("DreamCityCrowdPopulation="), PopulationPath) ? LoadObject<UDataAsset>(nullptr, *PopulationPath) : nullptr;
	for (TObjectIterator<UDreamCityCrowdComponent> It; It; ++It)
	{
		UDreamCityCrowdComponent* Crowd = *It;
		if (Crowd->GetWorld() != GetWorld() || Tended.Contains(Crowd))
		{
			continue;
		}
		Tended.Add(Crowd);
		if (Crowd->Poses.IsEmpty())
		{
			Crowd->Poses = Given;
		}
		// Actors near the players, to be seen sat by the poses.
		if (FParse::Param(FCommandLine::Get(), TEXT("DreamCityCrowdActors")))
		{
			Crowd->bActors = true;
		}
		// So near a player its people are actors: -DreamCityCrowdActorRadius=1, all of them drawn as from far off.
		if (float Radius = 0.0f; FParse::Value(FCommandLine::Get(), TEXT("DreamCityCrowdActorRadius="), Radius))
		{
			Crowd->ActorRadius = Radius;
		}
		// More of them to the seats, the stops and the shops' doors, at every hour, and to those near: to be seen sat, or going in,
		// within a minute or two.
		// Their city's life for the while: one routine everyone keeps, out all day to them (Life.md, Routines).
		if ((bSeats || bStops || bShops || !Goals.IsEmpty()) && Crowd->City)
		{
			FDreamCityLife Life;
			FDreamCityRoutine& Routine = Life.Routines.AddDefaulted_GetRef();
			Routine.Name = TEXT("Shot");
			Routine.Share = 1.0f;
			FDreamCityRoutineStep& Step = Routine.Day.AddDefaulted_GetRef();
			Step.Activity = EDreamCityActivity::Leisure;
			Step.From = 0.0f;
			Step.To = 24.0f;
			for (const TPair<FName, float>& Goal : Goals)
			{
				Step.Goals.Add(Goal.Key);
			}
			for (const TPair<bool, const TCHAR*> Each : { TPair<bool, const TCHAR*>(bSeats, TEXT("seat")), TPair<bool, const TCHAR*>(bStops, TEXT("stop")),
					 TPair<bool, const TCHAR*>(bShops, TEXT("shop")) })
			{
				if (Each.Key)
				{
					Step.Goals.Add(Each.Value);
				}
			}
			Crowd->City->Life = Life;
			Crowd->MinTripDistance = 0.0f;
			Crowd->TripDistance = FMath::Min(Crowd->TripDistance, 8000.0f);
		}
		// One kind of person: a baked walk far off, the mannequin near the players.
		if (UStaticMesh* Mesh = bBody ? LoadObject<UStaticMesh>(nullptr, *Far) : nullptr)
		{
			FDreamCityPersonType Type;
			Type.Mesh = Mesh;
			Type.Body = LoadObject<USkeletalMesh>(nullptr, BodyPath);
			Type.WalkAnimation = LoadObject<UAnimSequenceBase>(nullptr, WalkPath);
			Type.IdleAnimation = LoadObject<UAnimSequenceBase>(nullptr, IdlePath);
			Crowd->People = { Type };
			Crowd->Population = nullptr;
			Crowd->Restart();
		}
		else if (Population)
		{
			Crowd->People.Reset();
			Crowd->Population = Population;
			Crowd->Restart();
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s given %d poses%s%s%s%s"), *Crowd->GetPathName(), Crowd->Poses.Num(), bSeats ? TEXT(", seats at every hour") : TEXT(""),
			Goals.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(", %s at every hour"), *GoalsSaid), bBody ? TEXT(", the mannequin") : TEXT(""),
			Population && !bBody ? *FString::Printf(TEXT(", the people of %s"), *Population->GetName()) : TEXT(""));
	}
}

void UDreamCityTestSitDemo::Tick(const float DeltaTime)
{
	Super::Tick(DeltaTime);
	TendCrowds();
	Waited += DeltaTime;
	// The city's clock kept at the hour -DreamCityHour= says, whatever a tour's sun sets it to.
	float Hour = -1.0f;
	UDreamCityAgentsSubsystem* Agents = FParse::Value(FCommandLine::Get(), TEXT("DreamCityHour="), Hour) && Hour >= 0.0f ? UDreamCityAgentsSubsystem::Get(this) : nullptr;
	if (Agents && !FMath::IsNearlyEqual(Agents->GetHourOfDay(), Hour))
	{
		Agents->HoldHourOfDay(Hour);
	}
	TendThrows();
	TendCarry();
	if (bSat || Players.IsEmpty() || Waited < 2.0)
	{
		return;
	}
	bSat = true;
	for (ADreamCityTestPlayer* Player : Players)
	{
		const bool bDid = Player && Player->Sit();
		UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo: %s %s"), *GetNameSafe(Player), bDid ? TEXT("sits") : TEXT("found nothing to sit on"));
		// What is round it, said, where it found nothing: to tell a point out of reach from one not on its side.
		UDreamCityInteractionSubsystem* Interaction = Player && !bDid ? UDreamCityInteractionSubsystem::Get(Player) : nullptr;
		if (Interaction)
		{
			FDreamCitySpotSearch Search;
			Search.Query.Location = Player->GetActorLocation();
			Search.Query.Radius = 600.0;
			Search.Query.Below = 400.0;
			Search.Query.Above = 400.0;
			Search.bTaken = true;
			TArray<FDreamCityFoundSpot> Near;
			Interaction->FindSpots(Search, Near);
			for (const FDreamCityFoundSpot& Each : Near)
			{
				UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo:   near %s: %s at %s facing %s, %.0f cm off"), *GetNameSafe(Player), *Each.Spot.Kind.ToString(),
					*Each.Spot.Transform.GetLocation().ToString(), *Each.Spot.Transform.GetUnitAxis(EAxis::X).ToString(), Each.Distance);
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCitySitDemo:   %d points within 6 m of %s at %s"), Near.Num(), *GetNameSafe(Player), *Player->GetActorLocation().ToString());
		}
	}
}
