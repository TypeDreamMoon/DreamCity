// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityShotTour.h"
#include "DreamCityTestPlayer.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityInteriorComponent.h"
#include "DreamCityQuerySubsystem.h"
#include "DreamCityRounds.h"
#include "DreamCityStory.h"
#include "DreamCityRoomDrawing.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityLeaves.h"
#include "DreamCityWeather.h"
#include "NiagaraComponent.h"
#include "NiagaraDataSetAccessor.h"
#include "NiagaraEmitterInstance.h"
#include "NiagaraSystemInstance.h"
#include "NiagaraSystemInstanceController.h"
#include "NavigationData.h"
#include "NavigationInvokerComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityStimuli.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityNight.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "ChaosVehicleWheel.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "WheeledVehiclePawn.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Animation/SkeletalMeshActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/ConstraintInstance.h"
#include "PrimitiveSceneProxy.h"
#include "PhysicsEngine/PhysicsSettings.h"
#include "EngineUtils.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "UObject/Package.h"
#include "UObject/UObjectHash.h"
#include "UObject/UObjectIterator.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace DreamCityShotTourPrivate
{
	/** The longest it waits at one place for its cells, seconds: past this the picture is taken as it is. */
	constexpr double MostWait = 60.0;

	/** Frames it waits for a picture asked for to be written before it moves on. */
	constexpr int32 PictureFrames = 4;

	/** Of a shot named car_sent_<k>_*, which of the vehicles the tour sent it is aimed at, from 0; INDEX_NONE for any other. */
	int32 SentOf(const FString& Name)
	{
		const FString Prefix = TEXT("car_sent_");
		if (!Name.StartsWith(Prefix))
		{
			return INDEX_NONE;
		}
		const int32 Which = FCString::Atoi(*Name.RightChop(Prefix.Len()));
		return Which >= 1 ? Which - 1 : INDEX_NONE;
	}

	FString PathOf(const FString& Name)
	{
		return FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityShots") / (Name + TEXT(".png")));
	}

	/** How many of the world's crowds react to a stimulus now, by what they do (Life.md, Reactions): all of them, and those
	 *  within Near of Camera -- the ones a picture from it shows. The reactions' letters over their heads are a HUD's, which a
	 *  picture leaves out; this is what they would say. */
	FString ReactingReport(UWorld& World, const FVector& Camera, const double Near)
	{
		const UEnum* Kinds = StaticEnum<EDreamCityStimulusReaction>();
		TMap<EDreamCityStimulusReaction, int32> All;
		TMap<EDreamCityStimulusReaction, int32> Close;
		for (TObjectIterator<UDreamCityCrowdComponent> It; It; ++It)
		{
			const FDreamCityCrowdSim* Sim = It->GetWorld() == &World ? It->GetSim() : nullptr;
			if (!Sim)
			{
				continue;
			}
			Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
			{
				const EDreamCityStimulusReaction Reaction = It->GetReaction(int32(Person.Number));
				if (Reaction == EDreamCityStimulusReaction::None)
				{
					return;
				}
				++All.FindOrAdd(Reaction);
				if (FVector::Dist(Sim->TransformOf(Slot, 1.0).GetLocation(), Camera) < Near)
				{
					++Close.FindOrAdd(Reaction);
				}
			});
		}
		const auto Said = [Kinds](const TMap<EDreamCityStimulusReaction, int32>& Counts)
		{
			FString Out;
			for (int64 Value = 1; Value < Kinds->GetMaxEnumValue(); ++Value)
			{
				if (const int32* Count = Counts.Find(EDreamCityStimulusReaction(Value)))
				{
					Out += FString::Printf(TEXT(" %s %d"), *Kinds->GetNameStringByValue(Value), *Count);
				}
			}
			return Out.IsEmpty() ? FString(TEXT(" none")) : Out;
		};
		return FString::Printf(TEXT("reacting:%s; within %.0f m of the camera:%s"), *Said(All), Near / 100.0, *Said(Close));
	}

	/** A vehicle's box in its own frame, cm: its mesh's, or a car's where it has none. */
	FBox BoxOf(const AActor* Actor)
	{
		if (const AWheeledVehiclePawn* Pawn = Cast<AWheeledVehiclePawn>(Actor); Pawn && Pawn->GetMesh())
		{
			const FBoxSphereBounds Local = Pawn->GetMesh()->CalcBounds(FTransform::Identity);
			return Local.GetBox();
		}
		return FBox(FVector(-220.0, -90.0, 0.0), FVector(220.0, 90.0, 160.0));
	}

	/** How much further off a vehicle is looked at than a car is: as many times as it is longer than 4.5 m, a car's never
	 *  nearer. */
	double ScaleOf(const FBox& Box)
	{
		return FMath::Max(1.0, Box.GetSize().X / 450.0);
	}

	/** What the city's collection says of the round's look now, as the masters read it. */
	FString LookNow(UWorld& World)
	{
		const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		const UMaterialParameterCollectionInstance* Instance = Collection ? World.GetParameterCollectionInstance(Collection) : nullptr;
		if (!Instance)
		{
			return TEXT("no collection");
		}
		FString Out;
		for (const FName Parameter : { DreamCity::RoundLook::Peel, DreamCity::RoundLook::Cracks, DreamCity::RoundLook::Glitch, DreamCity::RoundLook::Damage })
		{
			float Value = 0.0f;
			Out += Instance->GetScalarParameterValue(Parameter, Value) ? FString::Printf(TEXT(" %s %.2f"), *Parameter.ToString(), Value)
				: FString::Printf(TEXT(" %s none"), *Parameter.ToString());
		}
		return Out;
	}

	/** The round the city is in, 1 to 4 (4 the final one), its look with it; any other left as it is. */
	void SetRound(UWorld& World, const int32 Round)
	{
		if (Round < 1 || Round > 4)
		{
			return;
		}
		if (UDreamCityRoundSubsystem* Rounds = World.GetSubsystem<UDreamCityRoundSubsystem>())
		{
			Rounds->SetRound(static_cast<EDreamCityRound>(Round - 1));
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: round %d, the collection's look:%s"), Round, *LookNow(World));
		}
	}

	/** How the rounds look: default, a round set asset's path, or <peel>,<cracks>,<glitch>,<damage> for every round. */
	void SetLook(UWorld& World, const FString& Text)
	{
		UDreamCityRoundSubsystem* Rounds = World.GetSubsystem<UDreamCityRoundSubsystem>();
		if (!Rounds)
		{
			return;
		}
		UDreamCityRoundSet* Set = nullptr;
		if (Text.StartsWith(TEXT("/")))
		{
			Set = LoadObject<UDreamCityRoundSet>(nullptr, *Text);
		}
		else if (Text != TEXT("default"))
		{
			TArray<FString> Numbers;
			Text.ParseIntoArray(Numbers, TEXT(","));
			FDreamCityRoundLook Look;
			Look.Peel = Numbers.IsValidIndex(0) ? FCString::Atof(*Numbers[0]) : 0.0f;
			Look.Cracks = Numbers.IsValidIndex(1) ? FCString::Atof(*Numbers[1]) : 0.0f;
			Look.Glitch = Numbers.IsValidIndex(2) ? FCString::Atof(*Numbers[2]) : 0.0f;
			Look.Damage = Numbers.IsValidIndex(3) ? FCString::Atof(*Numbers[3]) : 0.0f;
			Set = NewObject<UDreamCityRoundSet>(Rounds);
			Set->R1 = Look;
			Set->R2 = Look;
			Set->R3 = Look;
			Set->Final = Look;
		}
		Rounds->SetRoundSet(Set);
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: look %s (%s), the collection's look:%s"), *Text, Set ? *Set->GetName() : TEXT("none"), *LookNow(World));
	}

	/** Story gates opened by their anchors, <anchor>[,<anchor>...]. */
	void OpenGates(UWorld& World, const FString& Text)
	{
		TArray<FString> Names;
		Text.ParseIntoArray(Names, TEXT(","));
		for (const FString& Name : Names)
		{
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: gate %s opened, %d doors"), *Name, UDreamCityStoryLibrary::SetGateOpen(&World, FName(*Name), true));
		}
	}

	/** Story pieces knocked, <anchor>:<tag>@VX,VY,VZ[;...], the velocity in cm/s, each kept over rounds as a story keeps it. */
	void KnockPieces(UWorld& World, const FString& Text)
	{
		TArray<FString> Entries;
		Text.ParseIntoArray(Entries, TEXT(";"));
		UDreamCityInteractionSubsystem* Interaction = World.GetSubsystem<UDreamCityInteractionSubsystem>();
		const UDreamCityQuerySubsystem* Query = World.GetSubsystem<UDreamCityQuerySubsystem>();
		for (const FString& Entry : Entries)
		{
			FString Which;
			FString Where;
			FString Anchor;
			FString Tag;
			TArray<FString> Numbers;
			const UDreamCityData* City = nullptr;
			if (!Interaction || !Query || !Entry.Split(TEXT("@"), &Which, &Where) || !Which.Split(TEXT(":"), &Anchor, &Tag) || Where.ParseIntoArray(Numbers, TEXT(",")) < 3
				|| !Query->FindAnchor(FName(*Anchor), &City) || !City)
			{
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: nothing to knock for %s"), *Entry);
				continue;
			}
			const FDreamCityId Piece = DreamCity::Story::FindPiece(*City, FName(*Anchor), FName(*Tag));
			const FVector Velocity(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2]));
			// Kept first, as a game keeps a story's piece it changes for good: else the city, changing as many pieces as it keeps in
			// a minute or so, puts it back before the picture.
			if (Piece.IsValid())
			{
				Interaction->SetPieceKept(*City, Piece, true);
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s knocked at %s: %s"), *Piece.ToString(), *Velocity.ToString(),
				Piece.IsValid() && Interaction->Knock(*City, Piece, Velocity) ? TEXT("done") : TEXT("not done"));
		}
	}
}

bool UDreamCityShotTour::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	FString File;
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld() && FParse::Value(FCommandLine::Get(), TEXT("DreamCityShots="), File);
}

void UDreamCityShotTour::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// -DreamCityShotMap: the map toured, opened from the one the game started in -- a packaged game opens its default map
	// whatever map its command line names. This world is not toured.
	FString Map;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotMap="), Map) && FPackageName::ObjectPathToPackageName(Map) != InWorld.GetOutermost()->GetName())
	{
		bDone = true;
		UGameplayStatics::OpenLevel(&InWorld, FName(*Map));
		return;
	}
	// -DreamCityShotPackages=<package>+<package>: whether each is in the game, and what of it loads -- in a packaged game,
	// what it was cooked with.
	FString Packages;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotPackages="), Packages, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Names;
		Packages.ParseIntoArray(Names, TEXT("+"));
		for (const FString& Name : Names)
		{
			FString Found = TEXT("is not in the game");
			if (FPackageName::DoesPackageExist(Name))
			{
				const UPackage* Package = LoadPackage(nullptr, *Name, LOAD_None);
				TArray<FString> Assets;
				if (Package)
				{
					ForEachObjectWithPackage(Package, [&Assets](UObject* Object)
					{
						if (Object->HasAnyFlags(RF_Public))
						{
							Assets.Add(FString::Printf(TEXT("%s %s"), *Object->GetClass()->GetName(), *Object->GetName()));
						}
						return true;
					}, EGetObjectsFlags::None);
				}
				Found = Package ? FString::Printf(TEXT("is there: %s"), *FString::Join(Assets, TEXT(", "))) : TEXT("is there but does not load");
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: package %s %s"), *Name, *Found);
		}
	}
	FString File;
	FParse::Value(FCommandLine::Get(), TEXT("DreamCityShots="), File);
	FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotSettle="), Settle);
	double Elevation = 0.0;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotSun="), Elevation))
	{
		Sun = Elevation;
	}
	double EV100 = 0.0;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotExposure="), EV100))
	{
		Exposure = EV100;
	}
	bAgents = FParse::Param(FCommandLine::Get(), TEXT("DreamCityShotAgents"));
	FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotHeadway="), Headway);
	FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotJaywalk="), Jaywalk);
	FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotLamps="), LampsOn);
	FString PlateText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotPlate="), PlateText))
	{
		PlateMaterial = LoadObject<UMaterialInterface>(nullptr, *PlateText);
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: plates of %s"), PlateMaterial ? *PlateMaterial->GetPathName() : TEXT("nothing: it did not load"));
	}
	bNavMesh = FParse::Param(FCommandLine::Get(), TEXT("DreamCityShotNavMesh"));
	FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotReactingNear="), ReactingNear);
	FString MoveText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotMove="), MoveText, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Numbers;
		MoveText.ParseIntoArray(Numbers, TEXT(","));
		MoveFrames = Numbers.IsValidIndex(0) ? FCString::Atoi(*Numbers[0]) : 0;
		MoveSpeed = Numbers.IsValidIndex(1) ? FCString::Atod(*Numbers[1]) : 0.0;
		FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotEvery="), SaveEvery);
		SaveEvery = FMath::Max(SaveEvery, 1);
		const double Rate = Numbers.IsValidIndex(2) ? FCString::Atod(*Numbers[2]) : 30.0;
		if (MoveFrames > 0 && Rate > 0.0)
		{
			// Each frame the same step of time, however long it takes to draw and save: the same moves every run.
			FApp::SetUseFixedTimeStep(true);
			FApp::SetFixedDeltaTime(1.0 / Rate);
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: moving %d frames at %.0f cm/s at each place, %.0f frames a second"), MoveFrames, MoveSpeed, Rate);
			// The physics scene steps at most so long a frame, unless it steps in parts: in a longer frame it would fall
			// behind the game, the bodies near the camera going slower than everything else. Stepped in parts, no part
			// longer than it steps whole, it keeps up.
			UPhysicsSettings* Physics = UPhysicsSettings::Get();
			const double Step = 1.0 / Rate;
			if (Step > (Physics->bSubstepping ? Physics->MaxSubsteps * Physics->MaxSubstepDeltaTime : Physics->MaxPhysicsDeltaTime))
			{
				Physics->MaxSubstepDeltaTime = Physics->bSubstepping ? Physics->MaxSubstepDeltaTime : FMath::Min(Physics->MaxSubstepDeltaTime, Physics->MaxPhysicsDeltaTime);
				Physics->MaxSubsteps = FMath::Max(Physics->MaxSubsteps, FMath::CeilToInt32(Step / Physics->MaxSubstepDeltaTime - UE_KINDA_SMALL_NUMBER));
				Physics->bSubstepping = true;
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: physics steps at most %.4f s a frame, in parts %s (at most %d of %.4f s)"), Physics->MaxPhysicsDeltaTime,
				Physics->bSubstepping ? TEXT("yes") : TEXT("no"), Physics->MaxSubsteps, Physics->MaxSubstepDeltaTime);
		}
	}
	FString WalkText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotWalk="), WalkText, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Points;
		WalkText.ParseIntoArray(Points, TEXT(";"));
		for (const FString& Point : Points)
		{
			FString X;
			FString Y;
			if (Point.Split(TEXT(","), &X, &Y))
			{
				Walk.Add(FVector2D(FCString::Atod(*X), FCString::Atod(*Y)));
			}
		}
		FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotWalkSpeed="), WalkSpeed);
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the player walks %d points at %.0f cm/s"), Walk.Num(), WalkSpeed);
	}
	FString PathText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotPath="), PathText, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Numbers;
		PathText.ParseIntoArray(Numbers, TEXT(","));
		for (int32 Index = 0; Index + 2 < Numbers.Num(); Index += 3)
		{
			Path.Add(FVector(FCString::Atod(*Numbers[Index]), FCString::Atod(*Numbers[Index + 1]), FCString::Atod(*Numbers[Index + 2])));
		}
	}
	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *File))
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCity shot tour: cannot read %s"), *File);
		bDone = true;
		FPlatformMisc::RequestExit(false, TEXT("DreamCityShotTour"));
		return;
	}
	for (const FString& Line : Lines)
	{
		FString Text = Line;
		int32 Comment = INDEX_NONE;
		if (Text.FindChar(TEXT('#'), Comment))
		{
			Text.LeftInline(Comment);
		}
		TArray<FString> Words;
		Text.ParseIntoArrayWS(Words);
		if (Words.Num() < 6)
		{
			continue;
		}
		FShot& Shot = Shots.AddDefaulted_GetRef();
		Shot.Name = Words[0];
		Shot.Location = FVector(FCString::Atod(*Words[1]), FCString::Atod(*Words[2]), FCString::Atod(*Words[3]));
		Shot.Rotation = FRotator(FCString::Atod(*Words[4]), FCString::Atod(*Words[5]), 0.0);
		if (Words.IsValidIndex(6) && !Words[6].Contains(TEXT("=")))
		{
			Shot.FieldOfView = FCString::Atof(*Words[6]);
		}
		for (int32 Word = 6; Word < Words.Num(); ++Word)
		{
			if (Words[Word].StartsWith(TEXT("h=")))
			{
				Shot.Hour = FCString::Atof(*Words[Word].Mid(2));
			}
			else if (Words[Word].StartsWith(TEXT("at=")))
			{
				Shot.At = FCString::Atod(*Words[Word].Mid(3));
			}
			else if (Words[Word].StartsWith(TEXT("round=")))
			{
				Shot.Round = FCString::Atoi(*Words[Word].Mid(6));
			}
			else if (Words[Word].StartsWith(TEXT("gates=")))
			{
				Shot.Gates = Words[Word].Mid(6);
			}
			else if (Words[Word].StartsWith(TEXT("knock=")))
			{
				Shot.Knock = Words[Word].Mid(6);
			}
			else if (Words[Word].StartsWith(TEXT("look=")))
			{
				Shot.Look = Words[Word].Mid(5);
			}
		}
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %d shots from %s, %.0f s to settle at each"), Shots.Num(), *File, Settle);
	if (Shots.IsEmpty())
	{
		bDone = true;
		FPlatformMisc::RequestExit(false, TEXT("DreamCityShotTour"));
	}
}

bool UDreamCityShotTour::SetUp(UWorld& World)
{
	APlayerController* Player = World.GetFirstPlayerController();
	if (!Player)
	{
		return false;
	}
	// The player plays no more: its pawn hidden, deaf to it and nothing a body meets where it stood -- not destroyed, which
	// a game answers with a new one and the view on it -- and nothing of its own on the screen. Walking, its pawn stays, seen
	// and on the ground, deaf to the player still: the tour moves it.
	APawn* Pawn = Player->GetPawn();
	if (!Walk.IsEmpty())
	{
		// The walker held where it is until the walk sets off, the ground under it streamed in by then.
		if (ACharacter* Walker = WalkerOf(*Player))
		{
			Walker->GetCharacterMovement()->DisableMovement();
			Pawn = Walker;
		}
	}
	if (Pawn)
	{
		if (Walk.IsEmpty())
		{
			Pawn->SetActorHiddenInGame(true);
			Pawn->SetActorEnableCollision(false);
		}
		Pawn->DisableInput(Player);
	}
	Player->SetIgnoreMoveInput(Walk.IsEmpty());
	Player->SetIgnoreLookInput(true);
	if (AHUD* Hud = Player->GetHUD())
	{
		Hud->bShowHUD = false;
	}
	if (UGameViewportClient* Viewport = World.GetGameViewport())
	{
		Viewport->RemoveAllViewportWidgets();
	}
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Camera = World.SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	if (Exposure.IsSet())
	{
		FPostProcessSettings& Post = Camera->GetCameraComponent()->PostProcessSettings;
		Post.bOverride_AutoExposureMethod = true;
		Post.AutoExposureMethod = AEM_Manual;
		Post.bOverride_AutoExposureBias = true;
		Post.AutoExposureBias = static_cast<float>(Exposure.GetValue());
		Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
		Post.AutoExposureApplyPhysicalCameraExposure = false;
		Camera->GetCameraComponent()->PostProcessBlendWeight = 1.0f;
	}
	Player->SetViewTarget(Camera);

	// A navigation mesh round the camera, shown: the city's cells mark it as they are loaded (Navigation.md).
	if (bNavMesh)
	{
		UNavigationInvokerComponent* Invoker = NewObject<UNavigationInvokerComponent>(Camera, TEXT("ShotNavigation"));
		Invoker->SetGenerationRadii(8000.0f, 12000.0f);
		Invoker->RegisterComponent();
		Player->ConsoleCommand(TEXT("show Navigation"));
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: a navigation mesh round the camera"));
	}

	// The city's traffic and trains, where its actor has none of its own and the tour asks for them.
	for (TActorIterator<ADreamCityActor> It(&World); bAgents && It; ++It)
	{
		// The cars the tour is asked for, in place of the host's own -- a city's own traffic's too: each a far mesh, the actor
		// it is near the players, how often it comes among the others and how it is painted, each where given,
		// <mesh>@<actor class>*<weight>!<paint>.
		TArray<FDreamCityVehicleType> Cars;
		{
			FString CarsText;
			TArray<FString> Entries;
			if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotVehicles="), CarsText, /*bShouldStopOnSeparator*/ false))
			{
				CarsText.ParseIntoArray(Entries, TEXT(","));
			}
			for (const FString& Written : Entries)
			{
				// A duty after a caret: ^Duty, ^Patrol:Zone:Stay (Traffic.md, Duties).
				FString Given = Written;
				FString DutyText;
				if (Written.Contains(TEXT("^")))
				{
					Written.Split(TEXT("^"), &Given, &DutyText);
				}
				TArray<FString> DutyParts;
				DutyText.ParseIntoArray(DutyParts, TEXT(":"));
				FString Painted = Given;
				FString PaintText;
				if (Given.Contains(TEXT("!")))
				{
					Given.Split(TEXT("!"), &Painted, &PaintText);
				}
				FString Entry = Painted;
				FString WeightText;
				if (Painted.Contains(TEXT("*")))
				{
					Painted.Split(TEXT("*"), &Entry, &WeightText);
				}
				const int64 Paint = PaintText.IsEmpty() ? static_cast<int64>(EDreamCityVehiclePaintRule::Auto)
					: StaticEnum<EDreamCityVehiclePaintRule>()->GetValueByNameString(PaintText);
				if (Paint == INDEX_NONE)
				{
					UE_LOG(LogTemp, Error, TEXT("DreamCity shot tour: %s is no way a kind is painted -- Auto, Palette or Livery"), *PaintText);
					continue;
				}
				FString MeshPath = Entry;
				FString ActorPath;
				if (Entry.Contains(TEXT("@")))
				{
					Entry.Split(TEXT("@"), &MeshPath, &ActorPath);
				}
				const FString Object = MeshPath.Contains(TEXT(".")) ? MeshPath : MeshPath + TEXT(".") + FPackageName::GetShortName(MeshPath);
				if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object))
				{
					FDreamCityVehicleType& Vehicle = Cars.AddDefaulted_GetRef();
					Vehicle.Mesh = Mesh;
					Vehicle.Role = EDreamCityVehicleRole::Car;
					Vehicle.Actor = ActorPath.IsEmpty() ? nullptr : LoadObject<UClass>(nullptr, *ActorPath);
					Vehicle.Weight = WeightText.IsEmpty() ? 1.0f : FMath::Max(FCString::Atof(*WeightText), 0.0f);
					Vehicle.Paint = static_cast<EDreamCityVehiclePaintRule>(Paint);
					const int64 Duty = DutyParts.IsEmpty() ? 0 : StaticEnum<EDreamCityDuty>()->GetValueByNameString(DutyParts[0]);
					Vehicle.Duty = Duty == INDEX_NONE ? EDreamCityDuty::None : static_cast<EDreamCityDuty>(Duty);
					Vehicle.Zone = DutyParts.IsValidIndex(1) ? FName(*DutyParts[1]) : NAME_None;
					Vehicle.Stay = DutyParts.IsValidIndex(2) ? FCString::Atoi(*DutyParts[2]) : Vehicle.Stay;
					UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: car %s, near the players %s, weight %g, painted %s, on duty %s%s"), *Mesh->GetPathName(),
						Vehicle.Actor ? *Vehicle.Actor->GetPathName() : TEXT("the traffic's own"), Vehicle.Weight,
						*StaticEnum<EDreamCityVehiclePaintRule>()->GetNameStringByValue(Paint), *StaticEnum<EDreamCityDuty>()->GetNameStringByValue(int64(Vehicle.Duty)),
						Vehicle.Duty == EDreamCityDuty::Patrol ? *FString::Printf(TEXT(" in %s, %d kept"), *Vehicle.Zone.ToString(), Vehicle.Stay) : TEXT(""));
				}
			}
		}
		// -DreamCityShotDensity: as busy as that, the city's own traffic as well as the tour's.
		double Busy = 0.0;
		FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotDensity="), Busy);
		if (UDreamCityTrafficComponent* Own = It->FindComponentByClass<UDreamCityTrafficComponent>(); Own && (!Cars.IsEmpty() || Busy > 0.0))
		{
			if (!Cars.IsEmpty())
			{
				Own->Vehicles.RemoveAll([](const FDreamCityVehicleType& Type) { return Type.Role == EDreamCityVehicleRole::Car; });
				Own->Vehicles.Insert(Cars, 0);
			}
			if (Busy > 0.0)
			{
				Own->Density = static_cast<float>(Busy);
				Own->MaxVehicles = FMath::Max(Own->MaxVehicles, 400);
			}
			Own->Restart();
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the city's own traffic of the tour's %d cars, density %.2f"), Cars.Num(), Own->Density);
		}
		if (!It->FindComponentByClass<UDreamCityTrafficComponent>())
		{
			UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(*It, TEXT("ShotTraffic"));
			Traffic->Vehicles.Append(Cars);
			if (Busy > 0.0)
			{
				Traffic->Density = static_cast<float>(Busy);
				Traffic->MaxVehicles = FMath::Max(Traffic->MaxVehicles, 400);
			}
			// The host's cars and van, and its bus to run the city's bus lines; trams as boxes.
			const TPair<const TCHAR*, EDreamCityVehicleRole> Types[] = {
				{ TEXT("/Game/Vehicle/vehCar_vehicle02/Mesh/SM_vehCar_vehicle02.SM_vehCar_vehicle02"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehCar_vehicle03/Mesh/SM_vehCar_vehicle03.SM_vehCar_vehicle03"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehCar_vehicle05/Mesh/SM_vehCar_vehicle05.SM_vehCar_vehicle05"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehCar_vehicle06/Mesh/SM_vehCar_vehicle06.SM_vehCar_vehicle06"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehVan_vehicle01/Mesh/SM_vehVan_vehicle01.SM_vehVan_vehicle01"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehBus_vehicle10/Mesh/SM_vehBus_vehicle10.SM_vehBus_vehicle10"), EDreamCityVehicleRole::Bus },
			};
			for (const TPair<const TCHAR*, EDreamCityVehicleRole>& Type : Types)
			{
				if (!Cars.IsEmpty() && Type.Value == EDreamCityVehicleRole::Car)
				{
					continue;
				}
				if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Type.Key))
				{
					FDreamCityVehicleType& Vehicle = Traffic->Vehicles.AddDefaulted_GetRef();
					Vehicle.Mesh = Mesh;
					Vehicle.Role = Type.Value;
				}
			}
			Traffic->SetupAttachment(It->GetRootComponent());
			Traffic->RegisterComponent();
		}
		// -DreamCityShotNoBodies: the vehicles near the camera actors the traffic places, none of them bodies in the physics
		// scene -- what the traffic does, and nothing of how the cars' bodies drive.
		if (UDreamCityTrafficComponent* Any = It->FindComponentByClass<UDreamCityTrafficComponent>(); Any && FParse::Param(FCommandLine::Get(), TEXT("DreamCityShotNoBodies")))
		{
			Any->PhysicsRadius = 0.0f;
			Any->MaxBodies = 0;
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: no vehicle a body in the physics scene"));
		}
		if (!It->FindComponentByClass<UDreamCityTrainsComponent>())
		{
			UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(*It, TEXT("ShotTrains"));
			Trains->Headway = Headway > 0.0 ? static_cast<float>(Headway) : Trains->Headway;
			Trains->SetupAttachment(It->GetRootComponent());
			Trains->RegisterComponent();
		}
		if (!It->FindComponentByClass<UDreamCityCrowdComponent>())
		{
			// Plain figures, drawn only.
			UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(*It, TEXT("ShotCrowd"));
			Crowd->bActors = false;
			Crowd->JaywalkShare = Jaywalk >= 0.0 ? static_cast<float>(Jaywalk) : Crowd->JaywalkShare;
			int32 People = 0;
			if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotPeople="), People))
			{
				Crowd->MaxPeople = People;
			}
			Crowd->SetupAttachment(It->GetRootComponent());
			Crowd->RegisterComponent();
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: traffic, trains and people on %s"), *It->GetName());
	}

	// The stimuli it reports as it goes, and the rain.
	FString StimuliText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotStimulus="), StimuliText, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Entries;
		StimuliText.ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			FString Tag;
			FString Where;
			TArray<FString> Numbers;
			if (Entry.Split(TEXT("@"), &Tag, &Where) && Where.ParseIntoArray(Numbers, TEXT(",")) >= 4)
			{
				FStimulusAt& Stimulus = Stimuli.AddDefaulted_GetRef();
				Stimulus.Tag = Tag.Contains(TEXT(".")) ? Tag : TEXT("DreamCity.Stimulus.") + Tag;
				Stimulus.Location = FVector(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2]));
				Stimulus.At = FCString::Atod(*Numbers[3]);
			}
		}
	}
	FString DispatchText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotDispatch="), DispatchText, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Entries;
		DispatchText.ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			FString Duty;
			FString Where;
			TArray<FString> Numbers;
			// <Duty>@sent<k>+<cm>,<Seconds>[,<Dwell>]: to that far along the lane the k-th vehicle sent is on, as it is then --
			// past its end, on straight through the junction onto the lane after.
			if (Entry.Split(TEXT("@"), &Duty, &Where) && Where.StartsWith(TEXT("sent")) && Where.ParseIntoArray(Numbers, TEXT(",")) >= 2)
			{
				FString Which;
				FString Ahead;
				Numbers[0].RightChop(4).Split(TEXT("+"), &Which, &Ahead);
				FDispatchAt& Dispatch = Dispatches.AddDefaulted_GetRef();
				Dispatch.Duty = Duty;
				Dispatch.AfterSent = FCString::Atoi(*(Which.IsEmpty() ? Numbers[0].RightChop(4) : Which)) - 1;
				Dispatch.Ahead = FCString::Atod(*Ahead);
				Dispatch.At = FCString::Atod(*Numbers[1]);
				Dispatch.Dwell = Numbers.IsValidIndex(2) ? FCString::Atod(*Numbers[2]) : Dispatch.Dwell;
			}
			else if (Where.ParseIntoArray(Numbers, TEXT(",")) >= 4)
			{
				FDispatchAt& Dispatch = Dispatches.AddDefaulted_GetRef();
				Dispatch.Duty = Duty;
				// mid<X>: along the longest lane near there, rather than there.
				Dispatch.bMidLane = Numbers[0].StartsWith(TEXT("mid"));
				Numbers[0] = Dispatch.bMidLane ? Numbers[0].RightChop(3) : Numbers[0];
				Dispatch.Location = FVector(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2]));
				Dispatch.At = FCString::Atod(*Numbers[3]);
				Dispatch.Dwell = Numbers.IsValidIndex(4) ? FCString::Atod(*Numbers[4]) : Dispatch.Dwell;
			}
		}
	}
	FString ParkText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotPark="), ParkText, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Entries;
		ParkText.ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			FString Kind;
			FString Where;
			TArray<FString> Numbers;
			if (Entry.Split(TEXT("@"), &Kind, &Where) && Where.ParseIntoArray(Numbers, TEXT(",")) >= 4)
			{
				FParkAt& Park = Parks.AddDefaulted_GetRef();
				Park.bIn = !Kind.Equals(TEXT("Out"), ESearchCase::IgnoreCase);
				Park.Location = FVector(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2]));
				Park.At = FCString::Atod(*Numbers[3]);
			}
		}
	}
	float RainSet = -1.0f;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotRain="), RainSet))
	{
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World))
		{
			Agents->SetRain(RainSet);
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the rain set at %.2f"), RainSet);
		}
	}

	// The round the city is in, 1 to 4 (4 the final one): -DreamCityShotRound=<n>; story gates opened by their anchors:
	// -DreamCityShotGates=<anchor>[,<anchor>...]; story pieces knocked: -DreamCityShotKnock=<anchor>:<tag>@VX,VY,VZ[;...], the
	// velocity in cm/s. A shot's own round=, gates= and knock= do the same as the tour comes to it.
	int32 RoundSet = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotRound="), RoundSet))
	{
		DreamCityShotTourPrivate::SetRound(World, RoundSet);
	}
	FString GatesText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotGates="), GatesText, /*bShouldStopOnSeparator*/ false))
	{
		DreamCityShotTourPrivate::OpenGates(World, GatesText);
	}
	FString KnockText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotKnock="), KnockText, /*bShouldStopOnSeparator*/ false))
	{
		DreamCityShotTourPrivate::KnockPieces(World, KnockText);
	}

	// The meshes the tour stands in the world: -DreamCityShotSpawn=<mesh>[|<material>,...]@X,Y,Z,Yaw[,ScaleX,ScaleY,ScaleZ];...
	// -- with materials or a scale, a static mesh drawn as one instance of an instanced mesh, as a city draws its pieces, each
	// slot the material given for it (none, or an empty one, the mesh's own), a scale below 0 mirroring it.
	FString SpawnText;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotSpawn="), SpawnText, /*bShouldStopOnSeparator*/ false))
	{
		TArray<FString> Entries;
		SpawnText.ParseIntoArray(Entries, TEXT(";"));
		for (const FString& Entry : Entries)
		{
			FString MeshPath;
			FString Where;
			TArray<FString> Numbers;
			if (!Entry.Split(TEXT("@"), &MeshPath, &Where) || Where.ParseIntoArray(Numbers, TEXT(",")) < 4)
			{
				continue;
			}
			TArray<FString> MaterialPaths;
			FString MeshOnly;
			FString MaterialsText;
			if (MeshPath.Split(TEXT("|"), &MeshOnly, &MaterialsText))
			{
				MeshPath = MeshOnly;
				MaterialsText.ParseIntoArray(MaterialPaths, TEXT(","), /*InCullEmpty*/ false);
			}
			const FVector At(FCString::Atod(*Numbers[0]), FCString::Atod(*Numbers[1]), FCString::Atod(*Numbers[2]));
			const FRotator Facing(0.0, FCString::Atod(*Numbers[3]), 0.0);
			const FString Object = MeshPath.Contains(TEXT(".")) ? MeshPath : MeshPath + TEXT(".") + FPackageName::GetShortName(MeshPath);
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object); Mesh && (Numbers.Num() >= 7 || !MaterialPaths.IsEmpty()))
			{
				const FVector Scale = Numbers.Num() >= 7 ? FVector(FCString::Atod(*Numbers[4]), FCString::Atod(*Numbers[5]), FCString::Atod(*Numbers[6])) : FVector::OneVector;
				AActor* Actor = World.SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Spawn);
				UInstancedStaticMeshComponent* Instances = NewObject<UInstancedStaticMeshComponent>(Actor);
				Instances->SetMobility(EComponentMobility::Movable);
				Instances->SetStaticMesh(Mesh);
				for (int32 Slot = 0; Slot < MaterialPaths.Num(); ++Slot)
				{
					const FString Material = MaterialPaths[Slot].TrimStartAndEnd();
					if (!Material.IsEmpty())
					{
						const FString MaterialObject = Material.Contains(TEXT(".")) ? Material : Material + TEXT(".") + FPackageName::GetShortName(Material);
						Instances->SetMaterial(Slot, LoadObject<UMaterialInterface>(nullptr, *MaterialObject));
					}
				}
				Actor->SetRootComponent(Instances);
				Instances->RegisterComponent();
				Instances->AddInstance(FTransform(Facing, At, Scale), /*bWorldSpace*/ true);
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s instanced at %s scale %s, materials %s, Nanite %s"), *MeshPath, *At.ToString(), *Scale.ToString(),
					*FString::Join(MaterialPaths, TEXT(",")), Instances->SceneProxy && Instances->SceneProxy->IsNaniteMesh() ? TEXT("yes") : TEXT("no"));
				continue;
			}
			if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object))
			{
				AStaticMeshActor* Actor = World.SpawnActor<AStaticMeshActor>(At, Facing, Spawn);
				Actor->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
				Actor->GetStaticMeshComponent()->SetStaticMesh(Mesh);
			}
			else if (USkeletalMesh* Skeletal = LoadObject<USkeletalMesh>(nullptr, *Object))
			{
				ASkeletalMeshActor* Actor = World.SpawnActor<ASkeletalMeshActor>(At, Facing, Spawn);
				Actor->GetSkeletalMeshComponent()->SetSkeletalMeshAsset(Skeletal);
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s at %s"), *MeshPath, *At.ToString());
		}
	}

	// The rooms of the shops near the places the tour goes, as the city's room component grows and lays them near a player --
	// their shop's front made clear, a light in each, their seats -- every place the tour goes looked from at once, and each
	// room within that of its door laid before the first picture: -DreamCityShotRooms=<cm>.
	double RoomsWithin = 0.0;
	if (FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotRooms="), RoomsWithin) && RoomsWithin > 0.0)
	{
		TArray<FVector> Places;
		for (const FShot& Shot : Shots)
		{
			Places.Add(Shot.Location);
		}
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (!It->City || It->City->Rooms.IsEmpty())
			{
				continue;
			}
			UDreamCityInteriorComponent* Rooms = It->FindComponentByClass<UDreamCityInteriorComponent>();
			if (!Rooms)
			{
				Rooms = NewObject<UDreamCityInteriorComponent>(*It, NAME_None, RF_Transient);
				Rooms->City = It->City;
				Rooms->RegisterComponent();
			}
			Rooms->Start();
			Rooms->EnterRadius = static_cast<float>(RoomsWithin);
			Rooms->LeaveRadius = static_cast<float>(RoomsWithin) * 1.5f;
			Rooms->MaxRooms = It->City->Rooms.Num();
			Rooms->PiecesPerFrame = MAX_int32;
			Rooms->SetViewPoints(Places);
			Rooms->Update();
			for (int32 Frame = 0; Frame < 100000 && !Rooms->IsSettled(); ++Frame)
			{
				Rooms->WaitForGrowth();
				Rooms->Step();
			}
			for (const int32 Room : Rooms->RoomsAt(EDreamCityRoomStage::Shown))
			{
				const FDreamCityRoom& Of = It->City->Rooms[Room];
				const UDreamCityRoomDrawing* Drawing = Rooms->DrawingOf(Room);
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: room %s (%s) furnished by %s, %d pieces laid, %d panes made clear, %d seats and tills, %s"),
					*Of.Id.ToString(), *Of.Category.ToString(), *Of.Grammar.ToString(), Drawing ? Drawing->LaidCount() : 0, Rooms->GlassOf(Room).Num(),
					Rooms->SpotsOf(Room).Num(), Rooms->LightOf(Room) ? TEXT("lit") : TEXT("unlit"));
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %d rooms furnished, %d panes missed"), Rooms->NumShown(), Rooms->NumGlassMissed());
		}
	}

	// The sun where the tour stands it: a light pointing down as far as the sun stands up.
	if (Sun.IsSet())
	{
		for (TActorIterator<ADirectionalLight> It(&World); It; ++It)
		{
			It->GetLightComponent()->SetMobility(EComponentMobility::Movable);
			FRotator Rotation = It->GetActorRotation();
			Rotation.Pitch = -Sun.GetValue();
			It->SetActorRotation(Rotation);
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the sun %.0f degrees above the horizon"), Sun.GetValue());
	}
	return true;
}

ACharacter* UDreamCityShotTour::WalkerOf(APlayerController& Player) const
{
	APawn* Pawn = Player.GetPawn();
	if (ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		return Character;
	}
	UWorld* World = Player.GetWorld();
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	const FVector2D From = Walk[0];
	ADreamCityTestPlayer* Walker = World ? World->SpawnActor<ADreamCityTestPlayer>(FVector(From, 200.0), FRotator::ZeroRotator, Spawn) : nullptr;
	if (!Walker)
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCity shot tour: no character to walk, and none could be made"));
		return nullptr;
	}
	if (Pawn)
	{
		Player.UnPossess();
		Pawn->Destroy();
	}
	Player.Possess(Walker);
	UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the player walks a test player, the game's pawn being no character"));
	return Walker;
}

void UDreamCityShotTour::StandWalker(APawn& Pawn) const
{
	UWorld* World = Pawn.GetWorld();
	const FVector2D From = Walk[0];
	const FVector2D Towards = Walk.IsValidIndex(1) ? Walk[1] - From : FVector2D(1.0, 0.0);
	FHitResult Ground;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(DreamCityShotWalk), false, &Pawn);
	const bool bGround = World && World->LineTraceSingleByChannel(Ground, FVector(From, 100000.0), FVector(From, -100000.0), ECC_Visibility, Query);
	const double Feet = bGround ? Ground.ImpactPoint.Z : 0.0;
	const ACharacter* Character = Cast<ACharacter>(&Pawn);
	const double Half = Character && Character->GetCapsuleComponent() ? Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0;
	Pawn.SetActorLocationAndRotation(FVector(From, Feet + Half + 2.0), FRotator(0.0, FMath::RadiansToDegrees(FMath::Atan2(Towards.Y, Towards.X)), 0.0),
		false, nullptr, ETeleportType::TeleportPhysics);
	if (AController* Controller = Pawn.GetController())
	{
		Controller->SetControlRotation(Pawn.GetActorRotation());
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the walker stands at %s, ground %s"), *Pawn.GetActorLocation().ToCompactString(), bGround ? TEXT("found") : TEXT("not found"));
}

void UDreamCityShotTour::TendWalk(UWorld& World, const float DeltaTime)
{
	if (Walked < 0.0)
	{
		return;
	}
	Walked += DeltaTime;
	APlayerController* Player = World.GetFirstPlayerController();
	ACharacter* Walker = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr;
	if (!Walker || !Walk.IsValidIndex(WalkNext))
	{
		return;
	}
	const FVector2D At(Walker->GetActorLocation());
	FVector2D To = Walk[WalkNext] - At;
	if (To.Size() < 30.0)
	{
		if (++WalkNext >= Walk.Num())
		{
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the walker reached the last point after %.1f s, at %s"), Walked, *Walker->GetActorLocation().ToCompactString());
			return;
		}
		To = Walk[WalkNext] - At;
	}
	if (UCharacterMovementComponent* Movement = Walker->GetCharacterMovement())
	{
		Movement->MaxWalkSpeed = static_cast<float>(WalkSpeed);
	}
	Walker->AddMovementInput(FVector(To.GetSafeNormal(), 0.0), 1.0f);
}

bool UDreamCityShotTour::HourReady(UWorld& World, const float DeltaTime)
{
	if (bHourReady)
	{
		return true;
	}
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World);
	if (!Agents || !(Agents->IsHourOfDayHeld() || Agents->HasTimeSource()))
	{
		bHourReady = true;
		return true;
	}
	const auto CountPeople = [&World]()
	{
		int32 People = 0;
		for (TObjectIterator<UDreamCityCrowdComponent> It; It; ++It)
		{
			People += It->GetWorld() == &World ? It->NumPeople() : 0;
		}
		return People;
	};
	if (!bRedealt)
	{
		bRedealt = true;
		// The first place's hour held again: the city's night, the first time it looks, sets the clock to its sun's hour,
		// after the tour held it -- and keeps it after only where the sun moves.
		if (Shots[0].Hour.IsSet())
		{
			Agents->HoldHourOfDay(Shots[0].Hour.GetValue());
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: dealing the city again for %.2f h before the first picture (%d people)"), Agents->GetHourOfDay(), CountPeople());
		Agents->RedealCity(/*bEvenSeen*/ true);
		return false;
	}
	HourWaited += DeltaTime;
	const int32 People = CountPeople();
	PeopleSteady = People == PeopleWas ? PeopleSteady + DeltaTime : 0.0;
	PeopleWas = People;
	if ((HourWaited >= 2.0 && PeopleSteady >= 0.5) || HourWaited >= 15.0)
	{
		bHourReady = true;
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the city dealt for %.2f h after %.1f s, %d people%s"), Agents->GetHourOfDay(), HourWaited, People,
			PeopleSteady >= 0.5 ? TEXT("") : TEXT(", their number not yet settled"));
	}
	return bHourReady;
}

void UDreamCityShotTour::Place(const FShot& Shot)
{
	Camera->SetActorLocationAndRotation(Shot.Location, Shot.Rotation);
	Camera->GetCameraComponent()->SetFieldOfView(Shot.FieldOfView);
	if (Shot.Hour.IsSet())
	{
		if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Camera->GetWorld()))
		{
			Agents->HoldHourOfDay(Shot.Hour.GetValue());
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s with the clock held at %.2f h"), *Shot.Name, Shot.Hour.GetValue());
		}
	}
	if (UWorld* World = Camera->GetWorld())
	{
		if (!Shot.Look.IsEmpty())
		{
			DreamCityShotTourPrivate::SetLook(*World, Shot.Look);
		}
		DreamCityShotTourPrivate::SetRound(*World, Shot.Round);
		if (!Shot.Gates.IsEmpty())
		{
			DreamCityShotTourPrivate::OpenGates(*World, Shot.Gates);
		}
		if (!Shot.Knock.IsEmpty())
		{
			DreamCityShotTourPrivate::KnockPieces(*World, Shot.Knock);
		}
	}
	Waited = 0.0;
	Streamed = 0.0;
	Asked = INDEX_NONE;
	Moved = INDEX_NONE;
	// car_wreck_*: at the car the last place aimed at, as it was left -- the wreck a crash made -- aimed at already.
	const bool bWreck = Shot.Name.StartsWith(TEXT("car_wreck"));
	bAimed = bWreck;
	AimedTraffic = nullptr;
	AimedSlot = INDEX_NONE;
	AimWait = 0.0;
	if (!bWreck)
	{
		AimedActor = nullptr;
	}
	AimedWasAt.Reset();
	for (const TWeakObjectPtr<UStaticMeshComponent>& Mark : WheelMarks)
	{
		if (Mark.IsValid())
		{
			Mark->DestroyComponent();
		}
	}
	WheelMarks.Reset();
	if (Sun.IsSet())
	{
		for (TActorIterator<ASkyLight> It(Camera->GetWorld()); It; ++It)
		{
			It->GetLightComponent()->RecaptureSky();
		}
	}
}

void UDreamCityShotTour::TendStimuli(UWorld& World, const float DeltaTime)
{
	TourTime += DeltaTime;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World);
	for (FStimulusAt& Stimulus : Stimuli)
	{
		if (Stimulus.bReported || Stimulus.At > TourTime || !Agents)
		{
			continue;
		}
		Stimulus.bReported = true;
		const FGameplayTag Tag = FGameplayTag::RequestGameplayTag(FName(*Stimulus.Tag), /*ErrorIfNotFound*/ false);
		const bool bReported = Tag.IsValid() && Agents->ReportStimulus(Tag, Stimulus.Location);
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s at %s, %.1f s in: %s"), *Stimulus.Tag, *Stimulus.Location.ToString(), TourTime,
			bReported ? TEXT("reported") : TEXT("no such stimulus"));
	}
	for (FDispatchAt& Dispatch : Dispatches)
	{
		if (Dispatch.bSent || Dispatch.At > TourTime)
		{
			continue;
		}
		if (Dispatch.AfterSent != INDEX_NONE)
		{
			// Once that one stands: Ahead further on along its lane, short of the lane's end by 3 m at most, so that one sent
			// there comes along the lane past it. Not before the one it follows is sent.
			if (Dispatches.IsValidIndex(Dispatch.AfterSent) && !Dispatches[Dispatch.AfterSent].bSent)
			{
				continue;
			}
			const int32 After = Dispatches.IsValidIndex(Dispatch.AfterSent) ? Dispatches[Dispatch.AfterSent].Number : INDEX_NONE;
			bool bFound = false;
			bool bStands = false;
			double Ahead = 0.0;
			for (TObjectIterator<UDreamCityTrafficComponent> It; It && !bFound; ++It)
			{
				const FDreamCityVehicleSim* Sim = It->GetWorld() == &World ? It->GetSim() : nullptr;
				if (!Sim || After == INDEX_NONE)
				{
					continue;
				}
				Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
				{
					if (bFound || int32(Vehicle.Number) != After)
					{
						return;
					}
					bFound = true;
					bStands = Vehicle.PullStage == EDreamCityPullStage::Standing;
					const FDreamCityLaneGraph& Graph = Sim->GetGraph();
					// Past its lane's end: on straight through the junction onto the lane after it, as far again, up to three.
					int32 Lane = Vehicle.Place.Track;
					double Distance = Vehicle.Place.Distance + Dispatch.Ahead;
					Ahead = 0.0;
					for (int32 Hop = 0; Hop < 3 && Distance > Graph.GetTrack(Lane).Length - 300.0; ++Hop)
					{
						int32 Straight = INDEX_NONE;
						for (const int32 Through : Graph.NextOf(Lane))
						{
							Straight = Straight == INDEX_NONE && Graph.GetTrack(Through).Turn == EDreamCityTurn::Straight && !Graph.NextOf(Through).IsEmpty() ? Through : Straight;
						}
						if (Straight == INDEX_NONE || !Graph.GetTrack(Graph.NextOf(Straight)[0]).IsLane())
						{
							break;
						}
						Distance -= Graph.GetTrack(Lane).Length + Graph.GetTrack(Straight).Length;
						Ahead += Graph.GetTrack(Lane).Length + Graph.GetTrack(Straight).Length;
						Lane = Graph.NextOf(Straight)[0];
					}
					Distance = FMath::Clamp(Distance, 300.0, Graph.GetTrack(Lane).Length - 300.0);
					Ahead += Distance - Vehicle.Place.Distance;
					// Over towards that lane's kerb, so that the place found nearest is on its side of the road, not the other's: the
					// one sent comes up the same way.
					FVector Along;
					const FVector On = Graph.PointAt(Lane, Distance, &Along);
					const double Kerb = Sim->GetSettings().bKeepRight ? 1.0 : -1.0;
					Dispatch.Location = On + FVector(-Along.Y, Along.X, 0.0).GetSafeNormal() * (Kerb * 350.0);
				});
			}
			if (bFound && !bStands)
			{
				continue;
			}
			if (!bFound)
			{
				Dispatch.bSent = true;
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s not sent, %.1f s in: no sent vehicle %d"), *Dispatch.Duty, TourTime, Dispatch.AfterSent + 1);
				continue;
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s sent %.0f m on along the lane sent vehicle %d stands in"), *Dispatch.Duty, Ahead / 100.0, Dispatch.AfterSent + 1);
		}
		Dispatch.bSent = true;
		if (Dispatch.bMidLane)
		{
			for (TObjectIterator<UDreamCityTrafficComponent> It; It; ++It)
			{
				const FDreamCityVehicleSim* Sim = It->GetWorld() == &World ? It->GetSim() : nullptr;
				if (!Sim)
				{
					continue;
				}
				const FDreamCityLaneGraph& Graph = Sim->GetGraph();
				// The longest lane within 150 m; on it 30 m from its start, or a third of the way along one shorter than 90 m.
				int32 Best = INDEX_NONE;
				int32 Lanes = 0;
				for (const int32 Track : Graph.TracksNear(Dispatch.Location, 15000.0))
				{
					const bool bLane = Graph.GetTrack(Track).Lane != INDEX_NONE;
					Lanes += bLane ? 1 : 0;
					Best = bLane && (Best == INDEX_NONE || Graph.GetTrack(Track).Length > Graph.GetTrack(Best).Length) ? Track : Best;
				}
				const double Length = Best != INDEX_NONE ? Graph.GetTrack(Best).Length : 0.0;
				if (Best != INDEX_NONE)
				{
					Dispatch.Location = Graph.PointAt(Best, FMath::Min(Length / 3.0, 3000.0));
				}
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s sent along the longest of %d lanes near there, %.0f m long"), *Dispatch.Duty, Lanes, Length / 100.0);
				break;
			}
		}
		const int64 Duty = StaticEnum<EDreamCityDuty>()->GetValueByNameString(Dispatch.Duty);
		int32 Number = INDEX_NONE;
		for (TObjectIterator<UDreamCityTrafficComponent> It; It && Duty != INDEX_NONE && Number == INDEX_NONE; ++It)
		{
			Number = It->GetWorld() == &World ? It->Dispatch(static_cast<EDreamCityDuty>(Duty), Dispatch.Location, float(Dispatch.Dwell)) : INDEX_NONE;
		}
		if (Number != INDEX_NONE)
		{
			Dispatch.Number = Number;
			Dispatched.Add(Number);
			SentOnFrame = FMath::Max(Moved, 0);
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s sent to %s, %.1f s in: %s"), *Dispatch.Duty, *Dispatch.Location.ToString(), TourTime,
			Number != INDEX_NONE ? *FString::Printf(TEXT("vehicle #%d"), Number) : TEXT("none sent"));
	}
	for (FParkAt& Park : Parks)
	{
		if (Park.bDone || Park.At > TourTime)
		{
			continue;
		}
		Park.bDone = true;
		FString Told = TEXT("none there");
		for (TObjectIterator<UDreamCityTrafficComponent> It; It && Told == TEXT("none there"); ++It)
		{
			const FDreamCityVehicleSim* Sim = It->GetWorld() == &World ? It->GetSim() : nullptr;
			const UDreamCityData* City = It->GetCity();
			if (!Sim || !City)
			{
				continue;
			}
			if (Park.bIn)
			{
				// The vehicles 30 to 150 m from there coming towards it on that side of the road, nearest first, until one has a
				// free spot by its way near there.
				TArray<TPair<double, int32>> Near;
				Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
				{
					FVector Way;
					const FVector At = Sim->GetGraph().PointAt(Vehicle.Place.Track, Vehicle.Place.Distance, &Way);
					const FVector To = (Park.Location - At).GetSafeNormal2D();
					const double Off = FMath::Abs(FVector::CrossProduct(Way.GetSafeNormal2D(), Park.Location - At).Z);
					const double Far = FVector::Dist2D(At, Park.Location);
					if (Far > 3000.0 && Far < 15000.0 && Vehicle.PullStage == EDreamCityPullStage::None && FVector::DotProduct(Way.GetSafeNormal2D(), To) > 0.8 && Off < 500.0)
					{
						Near.Emplace(Far, int32(Vehicle.Number));
					}
				});
				Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key; });
				for (const TPair<double, int32>& Each : Near)
				{
					if (It->ParkVehicle(Each.Value, Park.Location))
					{
						Dispatched.Add(Each.Value);
						SentOnFrame = FMath::Max(Moved, 0);
						Told = FString::Printf(TEXT("vehicle #%d, %.0f m off, parks"), Each.Value, Each.Key / 100.0);
						break;
					}
				}
			}
			else
			{
				int32 Nearest = INDEX_NONE;
				double NearestFar = 3000.0;
				for (int32 Spot = 0; Spot < City->Traffic.Parking.Num(); ++Spot)
				{
					const double Far = FVector::Dist2D(City->Traffic.Parking[Spot].Location, Park.Location);
					if (Far < NearestFar && It->IsParked(Spot) && !It->IsSliding(Spot) && It->GetSpotLane(Spot) != INDEX_NONE)
					{
						Nearest = Spot;
						NearestFar = Far;
					}
				}
				if (Nearest != INDEX_NONE && It->LeaveSpot(Nearest))
				{
					Told = FString::Printf(TEXT("spot %d at %s leaves"), Nearest, *City->Traffic.Parking[Nearest].Location.ToCompactString());
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: park %s at %s, %.1f s in: %s"), Park.bIn ? TEXT("in") : TEXT("out"), *Park.Location.ToString(), TourTime, *Told);
	}
}

void UDreamCityShotTour::Tick(const float DeltaTime)
{
	using namespace DreamCityShotTourPrivate;

	UWorld* World = GetWorld();
	if (bDone || !World || !World->HasBegunPlay())
	{
		return;
	}
	if (!bSetUp)
	{
		bSetUp = SetUp(*World);
		if (bSetUp)
		{
			Current = 0;
			Place(Shots[0]);
		}
		return;
	}
	TendWalk(*World, DeltaTime);
	TendStimuli(*World, DeltaTime);
	// A picture asked for: a few frames for it to be written, then on to the next place, or done.
	if (Asked != INDEX_NONE)
	{
		if (++Asked < PictureFrames || FScreenshotRequest::IsScreenshotRequested())
		{
			return;
		}
		int32 People = 0;
		int32 Crowds = 0;
		for (TObjectIterator<UDreamCityCrowdComponent> It; It; ++It)
		{
			if (It->GetWorld() == Camera->GetWorld())
			{
				++Crowds;
				People += It->NumPeople();
				TArray<USceneComponent*> Children;
				It->GetChildrenComponents(false, Children);
				for (USceneComponent* Child : Children)
				{
					if (const UInstancedStaticMeshComponent* Mesh = Cast<UInstancedStaticMeshComponent>(Child))
					{
						FTransform First;
						Mesh->GetInstanceTransform(0, First, true);
						UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: crowd mesh %s, %d instances, visible %d hidden in game %d registered %d render state %d, first at %s scale %s, bounds %s"),
							Mesh->GetStaticMesh() ? *Mesh->GetStaticMesh()->GetName() : TEXT("none"), Mesh->GetInstanceCount(), Mesh->IsVisible(), Mesh->bHiddenInGame, Mesh->IsRegistered(),
							Mesh->IsRenderStateCreated(), *First.GetLocation().ToString(), *First.GetScale3D().ToString(), *Mesh->Bounds.ToString());
						for (int32 Index = 0; Index < FMath::Min(Mesh->GetInstanceCount(), 6); ++Index)
						{
							FTransform Each;
							Mesh->GetInstanceTransform(Index, Each, true);
							UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour:   instance %d at %s"), Index, *Each.GetLocation().ToString());
						}
					}
				}
				if (const FDreamCityCrowdSim* Sim = It->GetSim())
				{
					int32 Open = 0;
					int32 Jaywalks = 0;
					for (const FDreamCityWalkEdge& Edge : Sim->GetWalks().GetEdges())
					{
						Open += Edge.Kind == EDreamCityWalkwayKind::Open ? 1 : 0;
						Jaywalks += Edge.Kind == EDreamCityWalkwayKind::Jaywalk ? 1 : 0;
					}
					UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %d ways across open ground, %d over the roads away from the crossings"), Open, Jaywalks);
					int32 Told = 0;
					Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
					{
						if (Told++ < 4)
						{
							UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: someone at %s"), *Sim->TransformOf(Slot, 1.0).GetLocation().ToString());
						}
					});
				}
			}
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s after %.1f s -> %s (%d people in %d crowds)"), *Shots[Current].Name, Waited, *PathOf(Shots[Current].Name), People, Crowds);
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s %s"), *Shots[Current].Name, *ReactingReport(*Camera->GetWorld(), Camera->GetActorLocation(), ReactingNear));
		// How each city's night stood as the picture was taken: its lights, their shadows, whether MegaLights lit them.
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: night: %s"), *DreamCity::Night::Report(*Camera->GetWorld()));
		// Over the whole city: its vehicles, how many go at least as fast as a vehicle stirs leaves up at, and where.
		{
			TArray<FDreamCityStir> All;
			DreamCity::Leaves::StirsNear(*Camera->GetWorld(), Shots[Current].Location, 1.0e7, All);
			int32 Vehicles = 0;
			int32 Moving = 0;
			FString Where;
			for (const FDreamCityStir& Each : All)
			{
				if (Each.Kind != EDreamCityStirKind::Vehicle)
				{
					continue;
				}
				++Vehicles;
				if (Each.Velocity.Size2D() >= DreamCity::Leaves::StirRulesNow().VehicleMinSpeed && ++Moving <= 64)
				{
					Where += FString::Printf(TEXT(" (%.0f, %.0f, %.0f km/h)"), Each.At.X, Each.At.Y, Each.Velocity.Size2D() * 0.036);
				}
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, city vehicles %d, moving %d:%s"), *Shots[Current].Name, Vehicles, Moving, *Where);
		}
		if (++Current >= Shots.Num())
		{
			bDone = true;
			FPlatformMisc::RequestExit(false, TEXT("DreamCityShotTour"));
			return;
		}
		Place(Shots[Current]);
		return;
	}
	// Whatever the game does with its player, the view stays the tour's.
	if (APlayerController* Player = World->GetFirstPlayerController(); Player && Player->GetViewTarget() != Camera)
	{
		Player->SetViewTarget(Camera);
	}
	Waited += DeltaTime;
	const UWorldPartitionSubsystem* Partition = World->GetSubsystem<UWorldPartitionSubsystem>();
	const bool bStreamed = Waited > 0.5 && (!Partition || Partition->IsStreamingCompleted());
	Streamed = bStreamed ? Streamed + DeltaTime : 0.0;
	// The first place, settled, waits as well for the city to be dealt for its held hour: nothing there goes on before.
	if (Current == 0 && Streamed >= Settle && Waited < MostWait && !HourReady(*World, DeltaTime))
	{
		Streamed = Settle - UE_KINDA_SMALL_NUMBER;
	}
	// The walk sets off as the first place has settled, its picture taken as it does; a shot at=<s> waits for it.
	if (!Walk.IsEmpty() && Walked < 0.0 && (Streamed >= Settle || Waited >= MostWait))
	{
		Walked = 0.0;
		WalkNext = Walk.IsValidIndex(1) ? 1 : INDEX_NONE;
		APlayerController* Player = World->GetFirstPlayerController();
		if (ACharacter* Walker = Player ? Cast<ACharacter>(Player->GetPawn()) : nullptr)
		{
			StandWalker(*Walker);
			Walker->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		}
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: the walker sets off"));
	}
	const bool bWalkDue = !Shots[Current].At.IsSet() || Walked < 0.0 || Walked >= Shots[Current].At.GetValue();
	// The way over the navigation mesh, told point by point, as the shot is taken.
	if ((Streamed >= Settle || Waited >= MostWait) && bNavMesh && Path.Num() >= 2 && !bAimed)
	{
		bAimed = true;
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
		UNavigationPath* Way = Navigation ? Navigation->FindPathToLocationSynchronously(World, Path[0], Path[1]) : nullptr;
		const ARecastNavMesh* Mesh = Navigation ? Cast<ARecastNavMesh>(Navigation->GetDefaultNavDataInstance(FNavigationSystem::DontCreate)) : nullptr;
		UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: way from %s to %s: %s, %d points, %.0f cm"), *Path[0].ToString(), *Path[1].ToString(),
			!Way ? TEXT("none") : !Way->IsValid() ? TEXT("not valid") : Way->IsPartial() ? TEXT("partial") : TEXT("whole"),
			Way ? Way->PathPoints.Num() : 0, Way && Way->IsValid() ? Way->GetPathLength() : 0.0);
		if (Way && Way->GetPath().IsValid())
		{
			for (const FNavPathPoint& Point : Way->GetPath()->GetPathPoints())
			{
				const UClass* Area = Mesh ? Mesh->GetAreaClass(Mesh->GetPolyAreaID(Point.NodeRef)) : nullptr;
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour:   at %s in %s"), *Point.Location.ToString(), Area ? *Area->GetName() : TEXT("?"));
			}
		}
	}
	if ((Streamed >= Settle || Waited >= MostWait) && !bAimed && Shots[Current].Name.StartsWith(TEXT("pose_")))
	{
		// Someone settled sitting, leaning or lying, nearest where the shot stands, seen from before them a little to their side --
		// lying, from beside them: drawn as from far off (pose_far_, the crowd's actors only within a centimetre of a player), or as
		// the actor they are near (pose_near_, the one last framed so if they are still there); or truly far off, 70 m the same way
		// (pose_distant_, the crowd's actors as it has them).
		bAimed = true;
		const FString& Name = Shots[Current].Name;
		const bool bNear = Name.StartsWith(TEXT("pose_near_"));
		const bool bDistant = Name.StartsWith(TEXT("pose_distant_"));
		const uint8 Want = Name.Contains(TEXT("_seat")) ? 1 : Name.Contains(TEXT("_lean")) ? 2 : Name.Contains(TEXT("_lie")) ? 3 : 0;
		UDreamCityCrowdComponent* Found = nullptr;
		int32 FoundSlot = INDEX_NONE;
		double Best = TNumericLimits<double>::Max();
		for (TObjectIterator<UDreamCityCrowdComponent> It; It; ++It)
		{
			const FDreamCityCrowdSim* Sim = It->GetWorld() == World ? It->GetSim() : nullptr;
			if (!Sim)
			{
				continue;
			}
			It->ActorRadius = bNear || bDistant ? 5000.0f : 1.0f;
			Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
			{
				if (FDreamCityCrowdSim::PoseOf(Person) != Want || Person.AtSpot.Stage != EDreamCityAtSpot::There)
				{
					return;
				}
				const bool bSame = bNear && PoseKind == Want && PoseCrowd.Get() == *It && PoseSlot == Slot;
				const double Distance = bSame ? -1.0 : FVector::Dist(Sim->TransformOf(Slot, 1.0).GetLocation(), Shots[Current].Location);
				if (Distance < Best)
				{
					Best = Distance;
					Found = *It;
					FoundSlot = Slot;
				}
			});
		}
		if (!Found && Waited < MostWait)
		{
			// Nobody so there yet: look again next frame.
			bAimed = false;
			return;
		}
		if (Found)
		{
			const FDreamCityCrowdSim* Sim = Found->GetSim();
			const FTransform Them = Sim->TransformOf(FoundSlot, 1.0);
			FTransform Point;
			Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
			{
				if (Slot == FoundSlot)
				{
					Point = Person.AtSpot.Point;
				}
			});
			const FVector Ahead = Point.GetRotation().GetForwardVector();
			const FVector Side = Point.GetRotation().GetRightVector();
			const FVector At = Them.GetLocation();
			const FVector Look = At + FVector(0.0, 0.0, Want == 3 ? 40.0 : Want == 1 ? 60.0 : 90.0);
			const FVector Close = Want == 3 ? At + Side * 320.0 + FVector(0.0, 0.0, 220.0) : At + Ahead.GetSafeNormal2D() * 300.0 + Side * 140.0 + FVector(0.0, 0.0, 130.0);
			// 70 m off: the first way round from before them, a little above, with nothing in between.
			FVector From = Close;
			if (bDistant)
			{
				const FVector Before = Ahead.GetSafeNormal2D(UE_SMALL_NUMBER, FVector::ForwardVector);
				FCollisionQueryParams Query(TEXT("DreamCityShotPose"), false);
				for (int32 Step = 0; Step < 16; ++Step)
				{
					const double Turn = (Step % 2 == 0 ? 1.0 : -1.0) * double((Step + 1) / 2) * 22.5;
					const FVector Way = (Before.RotateAngleAxis(Turn, FVector::UpVector) + FVector(0.0, 0.0, 0.2)).GetSafeNormal();
					From = Look + Way * 7000.0;
					FHitResult Hit;
					if (!World->LineTraceSingleByChannel(Hit, Look + Way * 150.0, From, ECC_Visibility, Query))
					{
						break;
					}
				}
			}
			Camera->SetActorLocationAndRotation(From, (Look - From).Rotation());
			PoseCrowd = Found;
			PoseSlot = FoundSlot;
			PoseKind = Want;
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s at someone %s (slot %d, pose %d%s) at %s, the point at %s facing %s, seen from %s"), *Name,
				bNear ? TEXT("near") : bDistant ? TEXT("70 m off") : TEXT("as from far off"),
				FoundSlot, Want, Best < 0.0 ? TEXT(", the one framed before") : TEXT(""), *At.ToString(), *Point.GetLocation().ToString(), *Ahead.ToString(), *From.ToString());
		}
		// A moment more for the view to settle -- an actor to come in for one framed near.
		Streamed = Settle - (bNear ? 2.0 : 0.5);
		return;
	}
	if ((Streamed >= Settle || Waited >= MostWait) && !bAimed && Shots[Current].Name.StartsWith(TEXT("near_")))
	{
		// Behind whoever of the crowd is nearest, a little above, looking at them; a moment more for the view to settle.
		bAimed = true;
		double Best = TNumericLimits<double>::Max();
		FTransform Them;
		for (TObjectIterator<UDreamCityCrowdComponent> It; It; ++It)
		{
			const FDreamCityCrowdSim* Sim = It->GetWorld() == World ? It->GetSim() : nullptr;
			if (!Sim)
			{
				continue;
			}
			// near_jay_*: only someone crossing a road away from the crossings; near_open_*, someone across open ground.
			const bool bJaywalkers = Shots[Current].Name.StartsWith(TEXT("near_jay"));
			const bool bOpen = Shots[Current].Name.StartsWith(TEXT("near_open"));
			Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
			{
				const EDreamCityWalkwayKind Kind = Sim->GetWalks().GetEdges()[Person.Place.Edge].Kind;
				if ((bJaywalkers && Kind != EDreamCityWalkwayKind::Jaywalk) || (bOpen && Kind != EDreamCityWalkwayKind::Open))
				{
					return;
				}
				const FTransform Each = Sim->TransformOf(Slot, 1.0);
				const double Distance = FVector::Dist(Each.GetLocation(), Shots[Current].Location);
				if (Distance < Best)
				{
					Best = Distance;
					Them = Each;
				}
			});
		}
		const bool bJaywalkers = Shots[Current].Name.StartsWith(TEXT("near_jay"));
		if ((bJaywalkers || Shots[Current].Name.StartsWith(TEXT("near_open"))) && Best == TNumericLimits<double>::Max() && Waited < MostWait)
		{
			// Nobody over a road away from its crossings yet: look again next frame.
			bAimed = false;
			return;
		}
		if (Best < TNumericLimits<double>::Max())
		{
			// Behind them; someone crossing a road, from beside, along the road.
			const FVector Facing = Them.GetRotation().GetForwardVector().GetSafeNormal2D();
			const FVector Side(-Facing.Y, Facing.X, 0.0);
			const bool bAbove = Shots[Current].Name.StartsWith(TEXT("near_top"));
			const bool bLevel = Shots[Current].Name.StartsWith(TEXT("near_open"));
			const FVector From = bJaywalkers ? Them.GetLocation() + Side * 1000.0 - Facing * 300.0 + FVector(0.0, 0.0, 400.0)
				: bAbove ? Them.GetLocation() + FVector(-10.0, 0.0, 1500.0)
				: bLevel ? Them.GetLocation() + Side * 600.0 + FVector(0.0, 0.0, 150.0)
				: Them.GetLocation() - Facing * 800.0 + FVector(0.0, 0.0, 350.0);
			Camera->SetActorLocationAndRotation(From, (Them.GetLocation() + FVector(0.0, 0.0, 90.0) - From).Rotation());
			FHitResult Ground;
			const bool bGround = World->LineTraceSingleByChannel(Ground, Them.GetLocation() + FVector(0.0, 0.0, 10000.0), Them.GetLocation() - FVector(0.0, 0.0, 10000.0), ECC_Visibility);
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s behind someone at %s, the ground under them at %s"), *Shots[Current].Name, *Them.GetLocation().ToString(),
				bGround ? *FString::Printf(TEXT("%.0f"), Ground.ImpactPoint.Z) : TEXT("none"));
		}
		Streamed = Settle - 0.5;
		return;
	}
	if ((Streamed >= Settle || Waited >= MostWait) && !bAimed && Shots[Current].Name.StartsWith(TEXT("car_")))
	{
		// The nearest vehicle going at least 3 m/s within 60 m of the place, or for car_stop_* standing: car_side_* and
		// car_stop_* beside it, car_front_* ahead of it, car_rear_* behind it, car_wheel_* by its front wheel all through the
		// frames, looking at it; car_crash_* beside a wall the tour puts in its way, a second or so ahead.
		const bool bStanding = Shots[Current].Name.StartsWith(TEXT("car_stop"));
		// -DreamCityShotCarReach: how far from the place a car may be, cm.
		double Reach = 6000.0;
		FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotCarReach="), Reach);
		// -DreamCityShotCarClass: only a vehicle drawn as an actor whose class's name holds it -- one kind's, not the bus's.
		FString CarClass;
		FParse::Value(FCommandLine::Get(), TEXT("DreamCityShotCarClass="), CarClass);
		double Best = Reach;
		FTransform Them;
		double Speed = 0.0;
		uint32 Number = 0;
		AActor* BestActor = nullptr;
		UDreamCityTrafficComponent* BestTraffic = nullptr;
		int32 BestSlot = INDEX_NONE;
		// car_sent_<k>_*: the k-th vehicle the tour sent (-DreamCityShotDispatch, -DreamCityShotPark), wherever it is and
		// however fast it goes, once it is sent.
		const int32 Sent = DreamCityShotTourPrivate::SentOf(Shots[Current].Name);
		for (TObjectIterator<UDreamCityTrafficComponent> It; It; ++It)
		{
			const FDreamCityVehicleSim* Sim = It->GetWorld() == World ? It->GetSim() : nullptr;
			if (!Sim)
			{
				continue;
			}
			Sim->GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
			{
				if (Sent != INDEX_NONE)
				{
					if (Dispatches.IsValidIndex(Sent) && Dispatches[Sent].Number != INDEX_NONE && int32(Vehicle.Number) == Dispatches[Sent].Number)
					{
						Best = 0.0;
						Them = It->GetVehicleActor(Slot) ? It->GetVehicleActor(Slot)->GetActorTransform() : Sim->TransformOf(Slot, 1.0);
						Speed = Vehicle.Speed;
						Number = Vehicle.Number;
						BestActor = It->GetVehicleActor(Slot);
						BestTraffic = *It;
						BestSlot = Slot;
					}
					return;
				}
				if (bStanding ? Vehicle.Speed > 20.0 : Vehicle.Speed < 300.0)
				{
					return;
				}
				AActor* Actor = It->GetVehicleActor(Slot);
				if (!CarClass.IsEmpty() && (!Actor || !Actor->GetClass()->GetName().Contains(CarClass)))
				{
					return;
				}
				const FTransform Each = Actor ? Actor->GetActorTransform() : Sim->TransformOf(Slot, 1.0);
				const double Distance = FVector::Dist(Each.GetLocation(), Shots[Current].Location);
				if (Distance < Best)
				{
					Best = Distance;
					Them = Each;
					Speed = Vehicle.Speed;
					Number = Vehicle.Number;
					BestActor = Actor;
					BestTraffic = *It;
					BestSlot = Slot;
				}
			});
		}
		if (Best >= Reach && Waited < MostWait)
		{
			// None going near: look again next frame, as long as the tour waits.
			return;
		}
		bAimed = true;
		if (Best < Reach)
		{
			AimedTraffic = BestTraffic;
			AimedSlot = BestSlot;
			AimedNumber = Number;
			// A second for it to settle on its wheels, made a body as the camera comes near, the camera kept by it.
			AimWait = 1.0;
			PlaceByCar(*World, Them, BestActor);
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s at vehicle #%u, %.0f km/h, at %s"), *Shots[Current].Name, Number, Speed * 0.036, *Them.GetLocation().ToString());
		}
		return;
	}
	// Moving: a step ahead along the ground each frame, each frame saved, the last as the place's picture is.
	if (MoveFrames > 0 && (Moved != INDEX_NONE || ((Streamed >= Settle || Waited >= MostWait) && bWalkDue)))
	{
		if (FScreenshotRequest::IsScreenshotRequested())
		{
			return;
		}
		// At a car: by it while it settles, and all through the frames for car_wheel_*; bars on its wheels as they begin.
		FTransform Them;
		AActor* Actor = nullptr;
		const bool bCar = AimedCarNow(Them, Actor);
		if (Actor)
		{
			AimedActor = Actor;
		}
		else if (!bCar)
		{
			Actor = AimedActor.Get();
		}
		// -DreamCityShotLamps=<bits>: those of its lights on as well, whatever the traffic has on (DreamCity::Traffic::VehicleFlags):
		// the brake lights, turn signals, reversing and extra lamps the traffic lights none of.
		if (LampsOn != 0u && Actor)
		{
			DreamCity::Traffic::FDreamCityVehicleLook Look = DreamCity::Traffic::VehicleLookOn(*Actor);
			if ((Look.Flags & LampsOn) != LampsOn)
			{
				Look.Flags |= LampsOn;
				DreamCity::Traffic::ApplyVehicleLook(*Actor, Look);
			}
		}
		if (PlateMaterial && Actor)
		{
			TInlineComponentArray<UMeshComponent*> Meshes(Actor);
			for (UMeshComponent* Mesh : Meshes)
			{
				const int32 Slot = Mesh->GetMaterialIndex(TEXT("Plate"));
				if (Slot != INDEX_NONE && Mesh->GetMaterial(Slot) != PlateMaterial)
				{
					Mesh->SetMaterial(Slot, PlateMaterial);
				}
			}
		}
		if (bCar && (AimWait > 0.0 || Shots[Current].Name.StartsWith(TEXT("car_wheel")) || Shots[Current].Name.StartsWith(TEXT("car_plate"))
			|| Shots[Current].Name.StartsWith(TEXT("car_sent_"))))
		{
			PlaceByCar(*World, Them, Actor);
		}
		// At a wreck: by it all through the frames, as its parts lie.
		const bool bWreck = Shots[Current].Name.StartsWith(TEXT("car_wreck"));
		if (bWreck && Actor)
		{
			PlaceByCar(*World, Actor->GetActorTransform(), Actor);
		}
		if (AimWait > 0.0)
		{
			AimWait -= DeltaTime;
			return;
		}
		if (bCar && Moved == INDEX_NONE)
		{
			if (Shots[Current].Name.StartsWith(TEXT("car_crash")))
			{
				Crash(*World, Them, Actor);
			}
			else
			{
				MarkWheels(Actor);
			}
		}
		Moved = Moved == INDEX_NONE ? 0 : Moved + 1;
		// Every tenth frame, who reacts, by what they do: the letters the frames leave out; and where each vehicle sent is --
		// each frame for fifteen after one is sent.
		if (Moved % 10 == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d %s"), *Shots[Current].Name, Moved, *ReactingReport(*World, Camera->GetActorLocation(), ReactingNear));
			// Cars parking or leaving, or -DreamCityShotTellNear: every vehicle within 40 m of the camera, how it goes -- its duty,
			// its hazard lights (H) and beacon (B).
			static const bool bTellNear = FParse::Param(FCommandLine::Get(), TEXT("DreamCityShotTellNear"));
			for (TObjectIterator<UDreamCityTrafficComponent> It; It && (!Parks.IsEmpty() || bTellNear); ++It)
			{
				const FDreamCityVehicleSim* Sim = It->GetWorld() == World ? It->GetSim() : nullptr;
				FString Near;
				if (Sim)
				{
					Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each)
					{
						const FVector At = Sim->GetGraph().PointAt(Each.Place.Track, Each.Place.Distance);
						if (FVector::Dist2D(At, Camera->GetActorLocation()) < 4000.0)
						{
							namespace Bit = DreamCity::Traffic::VehicleFlags;
							const EDreamCityDuty Duty = It->GetDuty(Each.Kind);
							const bool bHazards = (Each.Lamps & (Bit::TurnLeft | Bit::TurnRight)) == (Bit::TurnLeft | Bit::TurnRight);
							Near += FString::Printf(TEXT(" [#%u%s%s%s (%.0f, %.0f) %.0f km/h stage %d side %.0f standing %.0f s]"), Each.Number,
								Duty == EDreamCityDuty::None ? TEXT("") : *(TEXT(" ") + StaticEnum<EDreamCityDuty>()->GetNameStringByValue(int64(Duty))),
								bHazards ? TEXT(" H") : TEXT(""), (Each.Lamps & Bit::Extra) != 0 ? TEXT(" B") : TEXT(""), At.X, At.Y, Each.Speed * 0.036, int32(Each.PullStage), Each.Side, Each.Standing);
						}
					});
					UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d near the camera:%s"), *Shots[Current].Name, Moved, *Near);
					// One near waiting at its line two minutes and more, not pulled over: its ways out, and what stands within 25 m.
					if (Moved % 60 == 0)
					{
						const FDreamCityLaneGraph& LongGraph = Sim->GetGraph();
						Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Long)
						{
							const FVector LongAt = LongGraph.PointAt(Long.Place.Track, Long.Place.Distance);
							if (Long.PullStage == EDreamCityPullStage::Standing || Long.WaitingSince < 0.0 || Sim->GetTime() - Long.WaitingSince < 60.0
								|| FVector::Dist2D(LongAt, Camera->GetActorLocation()) >= 8000.0)
							{
								return;
							}
							FString Stood = FString::Printf(TEXT(" #%u %d %.0f/%.0f line %.0f next %d stage %d waiting %.0f s; out"), Long.Number, Long.Place.Track, Long.Place.Distance,
								LongGraph.GetTrack(Long.Place.Track).Length, LongGraph.GetTrack(Long.Place.Track).StopAt, Long.NextMovement, int32(Long.PullStage), Sim->GetTime() - Long.WaitingSince);
							for (const int32 LongOut : Long.NextMovement != INDEX_NONE ? LongGraph.NextOf(Long.NextMovement) : TConstArrayView<int32>())
							{
								Stood += FString::Printf(TEXT(" %d (%.0f, from"), LongOut, LongGraph.GetTrack(LongOut).Length);
								for (const int32 LongInto : LongGraph.PreviousOf(LongOut))
								{
									Stood += FString::Printf(TEXT(" %d"), LongInto);
								}
								Stood += TEXT(")");
							}
							Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& By)
							{
								if (&By != &Long && FVector::Dist2D(LongGraph.PointAt(By.Place.Track, By.Place.Distance), LongAt) < 4000.0)
								{
									Stood += FString::Printf(TEXT(" [#%u %s %d %.0f/%.0f next %d %.0f km/h stage %d standing %.0f waiting %.0f way %d]"), By.Number,
										LongGraph.GetTrack(By.Place.Track).IsLane() ? TEXT("lane") : TEXT("mv"), By.Place.Track, By.Place.Distance,
										LongGraph.GetTrack(By.Place.Track).Length, By.NextMovement, By.Speed * 0.036, int32(By.PullStage), By.Standing,
										By.WaitingSince >= 0.0 ? Sim->GetTime() - By.WaitingSince : -1.0, By.HasWay());
								}
							});
							UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d long at its line:%s"), *Shots[Current].Name, Moved, *Stood);
						});
					}
				}
			}
		}
		if (Moved % 10 == 0 || (SentOnFrame != INDEX_NONE && Moved - SentOnFrame < 15))
		{
			for (const int32 Number : Dispatched)
			{
				bool bThere = false;
				for (TObjectIterator<UDreamCityTrafficComponent> It; It; ++It)
				{
					const FDreamCityVehicleSim* Sim = It->GetWorld() == World ? It->GetSim() : nullptr;
					const FDreamCityVehicle* Vehicle = nullptr;
					if (Sim)
					{
						Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each) { Vehicle = int32(Each.Number) == Number ? &Each : Vehicle; });
					}
					bThere |= Vehicle != nullptr;
					if (Vehicle)
					{
						UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d vehicle #%d at %s, %.0f km/h, siren %s, pulled over %d, called %d, leaving %d, %.0f m from the camera"),
							*Shots[Current].Name, Moved, Number, *Sim->GetGraph().PointAt(Vehicle->Place.Track, Vehicle->Place.Distance).ToCompactString(), Vehicle->Speed * 0.036,
							Vehicle->HasWay() ? TEXT("on") : TEXT("off"), int32(Vehicle->PullStage), It->HasCall(Number), Vehicle->Leaves(),
							FVector::Dist(Sim->GetGraph().PointAt(Vehicle->Place.Track, Vehicle->Place.Distance), Camera->GetActorLocation()) / 100.0);
						// Slow or standing: what it is held by -- the one ahead on its track or the next, its light, its turn at its line.
						if (Vehicle->Speed < 100.0)
						{
							const FDreamCityLaneGraph& Graph = Sim->GetGraph();
							const FDreamCityTrack& On = Graph.GetTrack(Vehicle->Place.Track);
							const FDreamCityVehicle* Ahead = nullptr;
							double Gap = TNumericLimits<double>::Max();
							const int32 Next = Vehicle->NextMovement;
							Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each)
							{
								const double Back = Each.Place.Distance - Sim->GetKinds()[Each.Kind].Length;
								const double Between = Each.Place.Track == Vehicle->Place.Track && Each.Place.Distance > Vehicle->Place.Distance ? Back - Vehicle->Place.Distance
									: Each.Place.Track == Next && Next != INDEX_NONE ? On.Length - Vehicle->Place.Distance + Back : TNumericLimits<double>::Max();
								if (&Each != Vehicle && Between < Gap)
								{
									Gap = Between;
									Ahead = &Each;
								}
							});
							const EDreamCitySignal Light = Next != INDEX_NONE ? Sim->SignalOf(Next) : EDreamCitySignal::None;
							UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d vehicle #%d held: %s %d at %.0f of %.0f, next %d light %d, at its line %d, waiting %.1f s, yield %d; ahead %s"),
								*Shots[Current].Name, Moved, Number, On.IsLane() ? TEXT("lane") : TEXT("movement"), Vehicle->Place.Track, Vehicle->Place.Distance, On.Length,
								Next, int32(Light), Vehicle->bStoppedAtLine, Vehicle->WaitingSince >= 0.0 ? Sim->GetTime() - Vehicle->WaitingSince : -1.0, int32(Vehicle->Yield),
								Ahead ? *FString::Printf(TEXT("#%u %.0f cm on, %.0f km/h, stage %d, standing %.0f s, way %d"), Ahead->Number, Gap, Ahead->Speed * 0.036,
									int32(Ahead->PullStage), Ahead->Standing, Ahead->HasWay()) : TEXT("none"));
							// What stands round one waiting at its line, within 40 m -- where it is, where it goes, how it stands -- and the ways out.
							const auto AroundOf = [Sim, &Graph](const FDreamCityVehicle& Held)
							{
								const int32 HeldNext = Held.NextMovement;
								const FVector HeldAt = Graph.PointAt(Held.Place.Track, Held.Place.Distance);
								FString AroundIt = FString::Printf(TEXT(" line %.0f; out"), Graph.GetTrack(Held.Place.Track).StopAt);
								if (HeldNext != INDEX_NONE)
								{
									for (const int32 Out : Graph.NextOf(HeldNext))
									{
										AroundIt += FString::Printf(TEXT(" %d (%.0f, from"), Out, Graph.GetTrack(Out).Length);
										for (const int32 Into : Graph.PreviousOf(Out))
										{
											AroundIt += FString::Printf(TEXT(" %d"), Into);
										}
										AroundIt += TEXT(")");
									}
								}
								Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each)
								{
									const FVector EachAt = Graph.PointAt(Each.Place.Track, Each.Place.Distance);
									if (&Each != &Held && FVector::Dist2D(EachAt, HeldAt) < 4000.0)
									{
										AroundIt += FString::Printf(TEXT(" [#%u %s %d %.0f/%.0f next %d %.0f km/h stage %d standing %.0f waiting %.0f way %d]"), Each.Number,
											Graph.GetTrack(Each.Place.Track).IsLane() ? TEXT("lane") : TEXT("mv"), Each.Place.Track, Each.Place.Distance,
											Graph.GetTrack(Each.Place.Track).Length, Each.NextMovement, Each.Speed * 0.036, int32(Each.PullStage), Each.Standing,
											Each.WaitingSince >= 0.0 ? Sim->GetTime() - Each.WaitingSince : -1.0, Each.HasWay());
									}
								});
								return AroundIt;
							};
							// Held with nothing ahead, short of its line: its way, its place, its side.
							if (!Ahead && Vehicle->WaitingSince < 0.0 && Moved % 30 == 0)
							{
								FString RouteOf;
								for (int32 Index = 0; Index < FMath::Min(Vehicle->Route.Num(), 6); ++Index)
								{
									RouteOf += FString::Printf(TEXT(" %d"), Vehicle->Route[Index]);
								}
								UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d vehicle #%d way:%s; place %d %.0f side %.0f; side %.0f, by centre %d, goal %d %.0f arrived %d; body %d across %d at %.0f offset %.0f, %.1f cm/s, standing %.1f s"),
									*Shots[Current].Name, Moved, Number, *RouteOf, Vehicle->Orders.PullOver.Track, Vehicle->Orders.PullOver.Distance, Vehicle->Orders.PullOver.Side,
									Vehicle->Side, Vehicle->bByCentre, Vehicle->GoalTrack, Vehicle->GoalDistance, Vehicle->bArrived, Vehicle->bExternal, Vehicle->bBodyAcross,
									Vehicle->BodyAcross, Vehicle->Offset, Vehicle->Speed, Vehicle->Standing);
								// What else may hold it: what stands in its lane besides the traffic, and those moving over near it.
								FString InLane;
								for (const FDreamCityObstacle& Obstacle : Sim->GetObstaclesOn(Vehicle->Place.Track))
								{
									InLane += FString::Printf(TEXT(" [%.0f long %.0f, %.0f cm/s]"), Obstacle.Distance, Obstacle.Length, Obstacle.Speed);
								}
								FString MovingOver;
								const FVector HeldHere = Graph.PointAt(Vehicle->Place.Track, Vehicle->Place.Distance);
								Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each)
								{
									if (&Each != Vehicle && Each.ChangeLeft > 0.0 && FVector::Dist2D(Graph.PointAt(Each.Place.Track, Each.Place.Distance), HeldHere) < 4000.0)
									{
										MovingOver += FString::Printf(TEXT(" [#%u %d %.0f from %d, %.1f s left, standing %.0f]"), Each.Number, Each.Place.Track, Each.Place.Distance,
											Each.ChangedFrom, Each.ChangeLeft, Each.Standing);
									}
								});
								UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d vehicle #%d in its lane:%s; moving over:%s;%s"), *Shots[Current].Name, Moved, Number,
									InLane.IsEmpty() ? TEXT(" none") : *InLane, MovingOver.IsEmpty() ? TEXT(" none") : *MovingOver, *AroundOf(*Vehicle));
							}
							// Queued: the one ahead of each ahead, up to the head of the queue -- what that one waits on.
							if (Ahead && Vehicle->WaitingSince < 0.0 && Moved % 30 == 0)
							{
								const auto AheadOf = [Sim, &Graph](const FDreamCityVehicle& Of)
								{
									const FDreamCityVehicle* NearestAhead = nullptr;
									double NearestGap = TNumericLimits<double>::Max();
									const double OfEnd = Graph.GetTrack(Of.Place.Track).Length - Of.Place.Distance;
									Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Other)
									{
										const double OtherBack = Other.Place.Distance - Sim->GetKinds()[Other.Kind].Length;
										const double Apart = Other.Place.Track == Of.Place.Track && Other.Place.Distance > Of.Place.Distance ? OtherBack - Of.Place.Distance
											: Other.Place.Track == Of.NextMovement && Of.NextMovement != INDEX_NONE ? OfEnd + OtherBack : TNumericLimits<double>::Max();
										if (&Other != &Of && Apart < NearestGap)
										{
											NearestGap = Apart;
											NearestAhead = &Other;
										}
									});
									return NearestGap < 1500.0 ? NearestAhead : nullptr;
								};
								FString Queue;
								const FDreamCityVehicle* Link = Ahead;
								const FDreamCityVehicle* Head = Ahead;
								for (int32 Hop = 0; Link && Hop < 20; ++Hop)
								{
									const FDreamCityTrack& LinkOn = Graph.GetTrack(Link->Place.Track);
									Queue += FString::Printf(TEXT(" [#%u %s %d %.0f/%.0f line %.0f next %d light %d %.0f km/h stage %d standing %.0f waiting %.0f]"), Link->Number,
										LinkOn.IsLane() ? TEXT("lane") : TEXT("mv"), Link->Place.Track, Link->Place.Distance, LinkOn.Length, LinkOn.StopAt, Link->NextMovement,
										Link->NextMovement != INDEX_NONE ? int32(Sim->SignalOf(Link->NextMovement)) : -1, Link->Speed * 0.036, int32(Link->PullStage),
										Link->Standing, Link->WaitingSince >= 0.0 ? Sim->GetTime() - Link->WaitingSince : -1.0);
									Head = Link;
									Link = AheadOf(*Link);
								}
								if (Head->WaitingSince >= 0.0)
								{
									Queue += FString::Printf(TEXT(" | head #%u at its line:%s"), Head->Number, *AroundOf(*Head));
								}
								UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d vehicle #%d queue:%s"), *Shots[Current].Name, Moved, Number, *Queue);
							}
							// Waiting at its line: what stands round it.
							if (Vehicle->WaitingSince >= 0.0 && Moved % 30 == 0)
							{
								UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d vehicle #%d around:%s"), *Shots[Current].Name, Moved, Number, *AroundOf(*Vehicle));
							}
						}
					}
				}
				if (!bThere)
				{
					UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s_m%03d vehicle #%d gone"), *Shots[Current].Name, Moved, Number);
				}
			}
		}
		const FVector Ahead = Camera->GetActorRotation().Vector().GetSafeNormal2D();
		Camera->SetActorLocation(Camera->GetActorLocation() + Ahead * MoveSpeed * DeltaTime);
		const FString Frame = PathOf(FString::Printf(TEXT("%s_m%03d"), *Shots[Current].Name, Moved));
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(Frame), true);
		// A wreck's last frame alone: it lies still. -DreamCityShotEvery=<n>: every n-th frame saved, and the last, the game
		// stepped the same between -- a long way followed in fewer pictures.
		if ((!bWreck || Moved >= MoveFrames - 1) && (Moved % SaveEvery == 0 || Moved >= MoveFrames - 1))
		{
			FScreenshotRequest::RequestScreenshot(Frame, false, false);
		}
		// The car aimed at, whatever it is: how far it went since the last picture over the game's time, against how fast
		// its body says it goes.
		if (Actor)
		{
			const FVector Where = Actor->GetActorLocation();
			if (AimedWasAt.IsSet() && DeltaTime > 0.0f)
			{
				const double Went = FVector::Dist2D(Where, AimedWasAt.GetValue());
				// And what the traffic makes of it: its speed there, the speed it tells the driver, and its lane's limit as
				// keen as it is.
				FString Told = TEXT("gone from the traffic");
				if (bCar)
				{
					const FDreamCityVehicleSim* Sim = AimedTraffic->GetSim();
					const FDreamCityVehicle& State = Sim->GetVehicles()[AimedSlot];
					Told = FString::Printf(TEXT("the traffic has it at %.1f, tells it %.1f, its lane %.1f km/h%s"), State.Speed * 0.036, State.Command * 0.036,
						Sim->LimitOf(State.Place.Track) * State.Keenness * 0.036, State.bExternal ? TEXT(", its body's") : TEXT(""));
				}
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, %s went %.1f cm in %.4f s of the game, %.1f km/h; its body goes %.1f km/h; %s"), *FPaths::GetBaseFilename(Frame),
					*Actor->GetClass()->GetName(), Went, DeltaTime, Went / DeltaTime * 0.036, Actor->GetVelocity().Size2D() * 0.036, *Told);
			}
			AimedWasAt = Where;
		}
		// The car aimed at: how far each wheel has turned, how far it steers, whether it is off the ground; and how its
		// wheel's bone is turned on the mesh, as drawn.
		if (const AWheeledVehiclePawn* Pawn = Cast<AWheeledVehiclePawn>(Actor))
		{
			if (const UChaosWheeledVehicleMovementComponent* Movement = Cast<UChaosWheeledVehicleMovementComponent>(Pawn->GetVehicleMovementComponent()))
			{
				FString Wheels;
				for (int32 Index = 0; Index < Movement->Wheels.Num(); ++Index)
				{
					if (const UChaosVehicleWheel* Wheel = Movement->Wheels[Index])
					{
						const FName Bone = Movement->WheelSetups.IsValidIndex(Index) ? Movement->WheelSetups[Index].BoneName : NAME_None;
						const FRotator Drawn = Pawn->GetMesh()->GetBoneQuaternion(Bone, EBoneSpaces::ComponentSpace).Rotator();
						Wheels += FString::Printf(TEXT(" [%d turned %.0f, steers %.1f%s; its bone pitch %.0f yaw %.1f]"), Index, Wheel->GetRotationAngle(), Wheel->GetSteerAngle(),
							Wheel->IsInAir() ? TEXT(", off the ground") : TEXT(""), Drawn.Pitch, Drawn.Yaw);
					}
				}
				// Its bodies, one while it is whole, and the joints of its panels that have come loose.
				FString Loose;
				for (FConstraintInstance* Joint : Pawn->GetMesh()->Constraints)
				{
					if (Joint && (Joint->IsTerminated() || Joint->IsBroken()))
					{
						Loose += TEXT(" ") + Joint->JointName.ToString();
					}
				}
				// Its gear, and its speed along itself, backwards below 0.
				UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, %.0f km/h, gear %d, %.0f cm/s ahead, %d bodies, loose:%s; its wheels:%s"), *FPaths::GetBaseFilename(Frame),
					Pawn->GetVelocity().Size() * 0.036, Movement->GetCurrentGear(), Movement->GetForwardSpeed(), Pawn->GetMesh()->Bodies.Num(), Loose.IsEmpty() ? TEXT(" none") : *Loose, *Wheels);
			}
		}
		if (Moved + 1 >= MoveFrames)
		{
			Asked = 0;
		}
		return;
	}
	if ((Streamed >= Settle || Waited >= MostWait) && bWalkDue)
	{
		IFileManager::Get().MakeDirectory(*FPaths::GetPath(PathOf(Shots[Current].Name)), true);
		if (Walked >= 0.0)
		{
			const APlayerController* Player = World->GetFirstPlayerController();
			const APawn* Walker = Player ? Player->GetPawn() : nullptr;
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, %.1f s into the walk, the walker at %s"), *Shots[Current].Name, Walked,
				Walker ? *Walker->GetActorLocation().ToCompactString() : TEXT("nowhere"));
		}
		// What the city's fallen leaves draw as the picture is taken.
		if (UWorld* Shown = GetWorld())
		{
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, leaves: %s"), *Shots[Current].Name, *DreamCity::Leaves::Report(*Shown));
			// Each vehicle the stir sources offer near the camera: how fast, and the leaves gathering out to each side behind it.
			{
				TArray<FDreamCityStir> Offered;
				DreamCity::Leaves::StirsNear(*Shown, Shots[Current].Location, 3000.0, Offered);
				for (TActorIterator<ADreamCityActor> It(Shown); It; ++It)
				{
					if (!It->Leaves)
					{
						continue;
					}
					const FTransform City = It->GetActorTransform();
					for (const FDreamCityStir& Each : Offered)
					{
						if (Each.Kind != EDreamCityStirKind::Vehicle)
						{
							continue;
						}
						const FVector Along = Each.Velocity.GetSafeNormal2D();
						const FVector Side(-Along.Y, Along.X, 0.0);
						FString Row;
						for (const double Way : { -1.0, 1.0 })
						{
							Row += Way < 0.0 ? TEXT(" left") : TEXT(" right");
							for (double Out = 0.0; Out <= 600.0; Out += 50.0)
							{
								float Gathering = -1.0f;
								float Height = 0.0f;
								const FVector Here = Each.At - Along * 150.0 + Side * (Way * Out);
								const bool bMap = DreamCity::Leaves::GroundAt(It->Leaves->GroundMaps(), FVector2D(City.InverseTransformPosition(Here)), Gathering, Height);
								Row += bMap ? FString::Printf(TEXT(" %.1f"), Gathering) : FString(TEXT(" -"));
							}
						}
						UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, vehicle at %s, %.0f km/h, maps %d, 0-6 m out:%s"), *Shots[Current].Name,
							*Each.At.ToCompactString(), Each.Velocity.Size2D() * 0.036, It->Leaves->GroundMaps().Num(), *Row);
					}
				}
			}
			// How high the camera stands over the ground, and the tree nearest it, to place the next shots by.
			const FVector At = Shots[Current].Location;
			FHitResult Under;
			const bool bUnder = Shown->LineTraceSingleByChannel(Under, At, At - FVector(0.0, 0.0, 10000.0), ECC_Visibility);
			FVector Nearest = FVector::ZeroVector;
			FVector2D Crown = FVector2D::ZeroVector;
			float NearestRate = 0.0f;
			int32 InTheAir = 0;
			FVector Shedding = FVector::ZeroVector;
			float SheddingRate = 0.0f;
			double SheddingAway = TNumericLimits<double>::Max();
			double Best = TNumericLimits<double>::Max();
			for (TActorIterator<ADreamCityActor> It(Shown); It; ++It)
			{
				for (const FDreamCityLeafTree& Tree : It->Leaves ? It->Leaves->Trees() : TArray<FDreamCityLeafTree>())
				{
					const FVector Root = It->GetActorTransform().TransformPosition(Tree.Root);
					const double Distance = FVector::DistXY(Root, At);
					const float Rate = DreamCity::Leaves::FallRate(Tree, UDreamCityWeatherLibrary::GetSeason(Shown), 0.0f, It->Leaves->LeafRate);
					if (Rate > 0.5f && Distance < SheddingAway)
					{
						SheddingAway = Distance;
						Shedding = Root;
						SheddingRate = Rate;
					}
					if (Distance < Best)
					{
						Best = Distance;
						Nearest = Root;
						Crown = Tree.Crown;
						NearestRate = DreamCity::Leaves::FallRate(Tree, UDreamCityWeatherLibrary::GetSeason(Shown), 0.0f, It->Leaves->LeafRate);
					}
				}
			}
			// The leaves the trees' falling systems hold now, falling or lying; of the system nearest the camera, where they are.
			FString Where = TEXT("no falling system near");
			double SystemAway = TNumericLimits<double>::Max();
			for (TActorIterator<ADreamCityActor> It(Shown); It; ++It)
			{
				TInlineComponentArray<UNiagaraComponent*> Systems(*It);
				for (const UNiagaraComponent* System : Systems)
				{
					const FNiagaraSystemInstanceControllerConstPtr Controller = It->Leaves && System->GetAsset() == It->Leaves->FallingLeaves.Get() ? System->GetSystemInstanceController() : nullptr;
					const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
					for (const FNiagaraEmitterInstanceRef& Emitter : Instance ? Instance->GetEmitters() : TConstArrayView<FNiagaraEmitterInstanceRef>())
					{
						InTheAir += Emitter->GetNumParticles();
						const FVector Root = System->GetComponentLocation();
						const double Away = FVector::DistXY(Root, At);
						const FNiagaraDataSet& Data = Emitter->GetParticleData();
						if (Away >= SystemAway || !System->IsActive() || !Data.GetCurrentData())
						{
							continue;
						}
						SystemAway = Away;
						FNiagaraDataSetAccessor<FNiagaraPosition> Position;
						FNiagaraDataSetAccessor<FVector3f> Scale;
						Position.Init(Data, TEXT("Position"));
						Scale.Init(Data, TEXT("Scale"));
						const auto Positions = Position.GetReader(Data);
						const auto Scales = Scale.GetReader(Data);
						const int32 Count = static_cast<int32>(Data.GetCurrentData()->GetNumInstances());
						int32 Up = 0;
						float Low = TNumericLimits<float>::Max();
						float High = TNumericLimits<float>::Lowest();
						float Spread = 0.0f;
						float Sized = 0.0f;
						for (int32 Index = 0; Index < Count; ++Index)
						{
							const FVector3f Each = Positions.GetSafe(Index, FNiagaraPosition(FVector3f::ZeroVector));
							Up += Each.Z > Root.Z + 30.0f ? 1 : 0;
							Low = FMath::Min(Low, Each.Z);
							High = FMath::Max(High, Each.Z);
							Spread = FMath::Max(Spread, static_cast<float>(FVector::DistXY(FVector(Each), Root)));
							Sized += Scales.GetSafe(Index, FVector3f::ZeroVector).X;
						}
						Where = FString::Printf(TEXT("the nearest falling system at (%.0f, %.0f, %.0f) holds %d leaves (position %s, scale %s), %d above the ground, heights %.0f to %.0f, out to %.0f cm from its root, mean scale %.2f"),
							Root.X, Root.Y, Root.Z, Count, Position.IsValid() ? TEXT("read") : TEXT("not found"), Scale.IsValid() ? TEXT("read") : TEXT("not found"), Up, Low, High, Spread, Count > 0 ? Sized / Count : 0.0f);
					}
				}
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s camera %s cm over the ground; nearest tree root (%.0f, %.0f, %.0f), crown %.0f by %.0f cm, %.0f cm away, its leaves falling %.2f a second in still air; the falling systems hold %d leaves; the nearest shedding over 0.5 a second at (%.0f, %.0f, %.0f), %.2f a second"),
				*Shots[Current].Name, bUnder ? *FString::Printf(TEXT("%.0f"), At.Z - Under.ImpactPoint.Z) : TEXT("none"), Nearest.X, Nearest.Y, Nearest.Z, Crown.X, Crown.Y, Best, NearestRate, InTheAir, Shedding.X, Shedding.Y, Shedding.Z, SheddingRate);
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, %s"), *Shots[Current].Name, *Where);
			// The stirred leaves within 30 m of the camera: how many in the air, how many lying where the ground's maps say leaves
			// gather -- the ground's material drawing its own there -- and how many lying where none do, on bare ground.
			// And every leaf lying within 30 m, stirred, whirled or fallen from a tree: how far over the ground under it, as the
			// world's collision has it, less the 0.3 cm a leaf lies over it -- within 3 cm flush, more floating, less sunk into it
			// -- and how many rays each looked down along for its ground as it fell (DreamCity.Looks).
			int32 Flying = 0;
			int32 OnLeaves = 0;
			int32 OnBare = 0;
			int32 Unread = 0;
			int32 Flush = 0;
			int32 Floating = 0;
			int32 Sunk = 0;
			int32 OverNothing = 0;
			double FloatMost = 0.0;
			double SunkMost = 0.0;
			double Rays = 0.0;
			int32 RaysCounted = 0;
			int32 RaysMost = 0;
			for (TActorIterator<ADreamCityActor> It(Shown); It; ++It)
			{
				if (!It->Leaves)
				{
					continue;
				}
				const FTransform City = It->GetActorTransform();
				TInlineComponentArray<UNiagaraComponent*> Systems(*It);
				for (const UNiagaraComponent* System : Systems)
				{
					const bool bStirred = System->GetAsset() == It->Leaves->StirredLeaves.Get() || System->GetAsset() == It->Leaves->WhirledLeaves.Get();
					const bool bFallen = System->GetAsset() == It->Leaves->FallingLeaves.Get();
					const FNiagaraSystemInstanceControllerConstPtr Controller = (bStirred || bFallen) && System->IsActive()
						&& FVector::DistXY(System->GetComponentLocation(), At) < 3000.0 ? System->GetSystemInstanceController() : nullptr;
					const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
					for (const FNiagaraEmitterInstanceRef& Emitter : Instance ? Instance->GetEmitters() : TConstArrayView<FNiagaraEmitterInstanceRef>())
					{
						const FNiagaraDataSet& Data = Emitter->GetParticleData();
						if (!Data.GetCurrentData())
						{
							continue;
						}
						FNiagaraDataSetAccessor<FNiagaraPosition> Position;
						FNiagaraDataSetAccessor<float> Landed;
						FNiagaraDataSetAccessor<float> Looked;
						Position.Init(Data, TEXT("Position"));
						Landed.Init(Data, TEXT("DreamCity.Landed"));
						Looked.Init(Data, TEXT("DreamCity.Looks"));
						if (!Position.IsValid() || !Landed.IsValid())
						{
							++Unread;
							continue;
						}
						const auto Positions = Position.GetReader(Data);
						const auto Lands = Landed.GetReader(Data);
						const int32 Count = static_cast<int32>(Data.GetCurrentData()->GetNumInstances());
						for (int32 Index = 0; Index < Count; ++Index)
						{
							if (Lands.GetSafe(Index, 0.0f) < 0.5f)
							{
								Flying += bStirred ? 1 : 0;
								continue;
							}
							const FVector3f Each = Positions.GetSafe(Index, FNiagaraPosition(FVector3f::ZeroVector));
							if (bStirred)
							{
								float Gathering = 0.0f;
								float Height = 0.0f;
								const bool bMap = DreamCity::Leaves::GroundAt(It->Leaves->GroundMaps(), FVector2D(City.InverseTransformPosition(FVector(Each))), Gathering, Height);
								(bMap && Gathering > 0.0f ? OnLeaves : OnBare) += 1;
							}
							FHitResult Down;
							if (Shown->LineTraceSingleByChannel(Down, FVector(Each) + FVector(0.0, 0.0, 50.0), FVector(Each) - FVector(0.0, 0.0, 200.0), ECC_Visibility,
								FCollisionQueryParams(SCENE_QUERY_STAT(DreamCityShotTourLeaf), false)))
							{
								const double Over = static_cast<double>(Each.Z) - Down.ImpactPoint.Z - 0.3;
								Floating += Over > 3.0 ? 1 : 0;
								Sunk += Over < -3.0 ? 1 : 0;
								Flush += FMath::Abs(Over) <= 3.0 ? 1 : 0;
								FloatMost = FMath::Max(FloatMost, Over);
								SunkMost = FMath::Max(SunkMost, -Over);
							}
							else
							{
								++OverNothing;
							}
							if (Looked.IsValid())
							{
								const int32 Looks = FMath::RoundToInt(Looked.GetReader(Data).GetSafe(Index, 0.0f));
								Rays += Looks;
								RaysMost = FMath::Max(RaysMost, Looks);
								++RaysCounted;
							}
						}
					}
				}
			}
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, stirred leaves within 30 m: %d in the air, %d lying where leaves gather, %d lying on bare ground%s"),
				*Shots[Current].Name, Flying, OnLeaves, OnBare, Unread > 0 ? *FString::Printf(TEXT(" (%d emitters unread)"), Unread) : TEXT(""));
			UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, leaves lying within 30 m: %d flush, %d floating (up to %.1f cm), %d sunk (down to %.1f cm), %d over nothing; rays a leaf %s"),
				*Shots[Current].Name, Flush, Floating, FloatMost, Sunk, SunkMost, OverNothing,
				RaysCounted > 0 ? *FString::Printf(TEXT("%.2f on the whole, %d at most"), Rays / RaysCounted, RaysMost) : TEXT("unread"));
			// Each whirlwind going: where from the camera (m, and the bearing off the way it looks, degrees), how long it holds its
			// leaves, how many it has and how many of those it holds; of those held, how high over its ground the lowest, on the
			// whole and the highest, how far off their own middle on the whole, and how far that middle has drifted from where it
			// started.
			for (TActorIterator<ADreamCityActor> It(Shown); It; ++It)
			{
				TInlineComponentArray<UNiagaraComponent*> Systems(*It);
				for (const UNiagaraComponent* System : Systems)
				{
					if (!It->Leaves || System->GetAsset() != It->Leaves->WhirledLeaves.Get() || !System->IsActive())
					{
						continue;
					}
					const auto& Set = System->GetOverrideParameters();
					const float Whirl = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Whirl")));
					const float Ground = Set.GetParameterValue<float>(FNiagaraVariable(FNiagaraTypeDefinition::GetFloatDef(), TEXT("User.Ground")));
					const FNiagaraSystemInstanceControllerConstPtr Controller = System->GetSystemInstanceController();
					const FNiagaraSystemInstance* Instance = Controller.IsValid() ? Controller->GetSystemInstance_Unsafe() : nullptr;
					for (const FNiagaraEmitterInstanceRef& Emitter : Instance ? Instance->GetEmitters() : TConstArrayView<FNiagaraEmitterInstanceRef>())
					{
						const FNiagaraDataSet& Data = Emitter->GetParticleData();
						FNiagaraDataSetAccessor<FNiagaraPosition> Position;
						FNiagaraDataSetAccessor<float> Landed;
						Position.Init(Data, TEXT("Position"));
						Landed.Init(Data, TEXT("DreamCity.Landed"));
						if (!Data.GetCurrentData() || !Position.IsValid() || !Landed.IsValid())
						{
							continue;
						}
						const auto Positions = Position.GetReader(Data);
						const auto Lands = Landed.GetReader(Data);
						const int32 Count = static_cast<int32>(Data.GetCurrentData()->GetNumInstances());
						TArray<FVector> Held;
						FVector Middle = FVector::ZeroVector;
						for (int32 Index = 0; Index < Count; ++Index)
						{
							if (Lands.GetSafe(Index, 0.0f) < -0.5f)
							{
								Held.Add(FVector(Positions.GetSafe(Index, FNiagaraPosition(FVector3f::ZeroVector))));
								Middle += Held.Last();
							}
						}
						Middle /= FMath::Max(Held.Num(), 1);
						float Lowest = Held.IsEmpty() ? 0.0f : TNumericLimits<float>::Max();
						float Highest = 0.0f;
						float Height = 0.0f;
						float Off = 0.0f;
						for (const FVector& Each : Held)
						{
							Lowest = FMath::Min(Lowest, static_cast<float>(Each.Z) - Ground);
							Highest = FMath::Max(Highest, static_cast<float>(Each.Z) - Ground);
							Height += static_cast<float>(Each.Z) - Ground;
							Off += static_cast<float>(FVector::DistXY(Each, Middle));
						}
						const FVector Axis = System->GetComponentLocation();
						const FVector2D To = FVector2D(Axis - At);
						const FVector2D Looking = FVector2D(Shots[Current].Rotation.Vector()).GetSafeNormal();
						const double Bearing = FMath::RadiansToDegrees(FMath::Atan2(Looking.X * To.Y - Looking.Y * To.X, FVector2D::DotProduct(Looking, To)));
						const int32 Many = FMath::Max(Held.Num(), 1);
						UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, whirlwind %.1f m off at %.0f degrees, holding %.1f s, %d leaves, %d held, %.0f to %.0f cm up, mean %.0f, %.0f cm off their middle, drifted %.2f m"),
							*Shots[Current].Name, To.Size() / 100.0, Bearing, Whirl, Count, Held.Num(), Lowest, Highest, Height / Many, Off / Many,
							Held.IsEmpty() ? 0.0 : FVector::DistXY(Middle, Axis) / 100.0);
					}
				}
			}
		}
		FScreenshotRequest::RequestScreenshot(PathOf(Shots[Current].Name), false, false);
		Asked = 0;
	}
}

bool UDreamCityShotTour::AimedCarNow(FTransform& Them, AActor*& Actor) const
{
	const UDreamCityTrafficComponent* Traffic = AimedTraffic.Get();
	const FDreamCityVehicleSim* Sim = Traffic ? Traffic->GetSim() : nullptr;
	if (!Sim || !Sim->GetVehicles().IsAlive(AimedSlot) || Sim->GetVehicles()[AimedSlot].Number != AimedNumber)
	{
		return false;
	}
	Actor = Traffic->GetVehicleActor(AimedSlot);
	Them = Actor ? Actor->GetActorTransform() : Sim->TransformOf(AimedSlot, 1.0);
	return true;
}

void UDreamCityShotTour::PlaceByCar(UWorld& World, const FTransform& Them, const AActor* Actor)
{
	const FVector Forward = Them.GetRotation().GetForwardVector().GetSafeNormal2D();
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	const FVector Car = Them.GetLocation();
	const FString& Name = Shots[Current].Name;
	// A van, a sweeper or a lorry from as much further off as it is longer than a car, looked at as much higher up.
	const FBox Box = DreamCityShotTourPrivate::BoxOf(Actor);
	const double Scale = DreamCityShotTourPrivate::ScaleOf(Box);
	const double Middle = FMath::Max(70.0, Box.Max.Z * 0.38);
	// Beside it on the road's side, the left where the traffic keeps right.
	FVector From = Car + (-Right * 900.0 + Forward * 250.0) * Scale + FVector(0.0, 0.0, 170.0);
	FVector At = Car + FVector(0.0, 0.0, Middle);
	if (Name.StartsWith(TEXT("car_front")) || Name.StartsWith(TEXT("car_stop_front")))
	{
		From = Car + (Forward * 900.0 + Right * 250.0) * Scale + FVector(0.0, 0.0, 170.0);
	}
	else if (Name.StartsWith(TEXT("car_rear")) || Name.StartsWith(TEXT("car_stop_rear")))
	{
		From = Car + (-Forward * 900.0 + Right * 250.0) * Scale + FVector(0.0, 0.0, 170.0);
	}
	else if (Name.StartsWith(TEXT("car_wreck")))
	{
		// Near a wreck, on the side the shot names: its doors, its tailgate and its bumpers where they hang or lie, and in
		// through where they were.
		const FVector Side = Name.StartsWith(TEXT("car_wreck_right")) ? Right * 450.0 : Name.StartsWith(TEXT("car_wreck_front")) ? Forward * 560.0 + Right * 120.0
			: Name.StartsWith(TEXT("car_wreck_rear")) ? -Forward * 560.0 + Right * 120.0 : -Right * 450.0;
		From = Car + (Side + Forward * 40.0) * Scale + FVector(0.0, 0.0, 180.0);
		At = Car + FVector(0.0, 0.0, Middle + 10.0);
	}
	else if (Name.StartsWith(TEXT("car_stop_near")))
	{
		// Near beside it, a little ahead and above: its window band, the panels over its arches and in through its windows.
		From = Car + (-Right * 450.0 + Forward * 120.0) * Scale + FVector(0.0, 0.0, 200.0);
		At = Car + FVector(0.0, 0.0, Middle + 20.0);
	}
	else if (Name.StartsWith(TEXT("car_wheel")))
	{
		// Low, ahead of its front wheel on the road's side: the wheel as it turns and steers.
		From = Car + (Forward * 450.0 - Right * 320.0) * Scale + FVector(0.0, 0.0, 90.0);
		At = Car + (Forward * 140.0 - Right * 80.0) * Scale + FVector(0.0, 0.0, 35.0);
	}
	else if (Name.StartsWith(TEXT("car_sent_")))
	{
		// High behind it, looking on down its way: the lanes either side of it, what it goes by and what comes the other way.
		From = Car + (-Forward * 1500.0) * Scale + FVector(0.0, 0.0, 1100.0);
		At = Car + Forward * 900.0 * Scale;
	}
	else if (Name.StartsWith(TEXT("car_plate")))
	{
		// Straight before its front, or behind its back, 2.4 m off at a plate's height: which way round its plate reads.
		const bool bBack = Name.StartsWith(TEXT("car_plate_rear"));
		const double Reach = bBack ? -Box.Min.X : Box.Max.X;
		const FVector Face = Car + Forward * (bBack ? -Reach : Reach);
		From = Face + Forward * (bBack ? -240.0 : 240.0) + FVector(0.0, 0.0, 45.0);
		At = Face + FVector(0.0, 0.0, 40.0);
	}
	// Never behind a wall: in front of whatever is between it and the car.
	// Following one sent through traffic: from over the roofs of the vehicles about it, so none of them pulls it in.
	FHitResult Between;
	const FCollisionQueryParams Query(TEXT("DreamCityShotCar"), false, Actor);
	const bool bSent = Name.StartsWith(TEXT("car_sent_"));
	if (World.LineTraceSingleByChannel(Between, bSent ? At + FVector(0.0, 0.0, 400.0) : At, From, ECC_Visibility, Query))
	{
		From = Between.ImpactPoint + (At - From).GetSafeNormal() * 60.0;
	}
	Camera->SetActorLocationAndRotation(From, (At - From).Rotation());
}

void UDreamCityShotTour::MarkWheels(AActor* Actor)
{
	AWheeledVehiclePawn* Pawn = Cast<AWheeledVehiclePawn>(Actor);
	const UChaosWheeledVehicleMovementComponent* Movement = Pawn ? Cast<UChaosWheeledVehicleMovementComponent>(Pawn->GetVehicleMovementComponent()) : nullptr;
	if (!Movement || !WheelMarks.IsEmpty())
	{
		return;
	}
	// A red bar across each wheel, 50 cm along the car and a little wider than the wheel, on the wheel's bone: it turns
	// and steers as the bone does, as the wheel is drawn.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	UMaterialInstanceDynamic* Red = UMaterialInstanceDynamic::Create(LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial")), Pawn);
	if (Red)
	{
		Red->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.8f, 0.02f, 0.02f));
	}
	for (const FChaosWheelSetup& Setup : Movement->WheelSetups)
	{
		UStaticMeshComponent* Mark = NewObject<UStaticMeshComponent>(Pawn);
		Mark->SetStaticMesh(Cube);
		Mark->SetMaterial(0, Red);
		Mark->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mark->SetWorldRotation(Pawn->GetActorRotation());
		Mark->SetWorldScale3D(FVector(0.5, 0.26, 0.06));
		Mark->RegisterComponent();
		Mark->AttachToComponent(Pawn->GetMesh(), FAttachmentTransformRules(EAttachmentRule::SnapToTarget, EAttachmentRule::KeepWorld, EAttachmentRule::KeepWorld, false), Setup.BoneName);
		WheelMarks.Add(Mark);
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: bars on %d wheels of %s"), WheelMarks.Num(), *Pawn->GetName());
}

void UDreamCityShotTour::Crash(UWorld& World, const FTransform& Them, AActor* Actor)
{
	// car_crash_side_*: a block 4 m long and 1.2 m high beside it on the road's side, the car pushed at it sideways at
	// 54 km/h as it goes on; car_crash_kerb_*: the same on its other side, the kerb's where the traffic keeps right -- a
	// van's sliding door; car_crash_rear_*: a wall 3 m wide and 2 m high 5 m behind it, the car pushed back at it at
	// 25 km/h, as one reversing into it; car_crash_*: a wall 3 m wide and 2 m high 7 m ahead of it, the car pushed at it at
	// 54 km/h.
	const FVector Forward = Them.GetRotation().GetForwardVector().GetSafeNormal2D();
	const FVector Right(-Forward.Y, Forward.X, 0.0);
	const FVector Car = Them.GetLocation();
	const bool bKerb = Shots[Current].Name.StartsWith(TEXT("car_crash_kerb"));
	const bool bSide = bKerb || Shots[Current].Name.StartsWith(TEXT("car_crash_side"));
	const bool bRear = Shots[Current].Name.StartsWith(TEXT("car_crash_rear"));
	// Which of its sides a side hit is on: its left, the road's, or its right, the kerb's.
	const double Away = bKerb ? 1.0 : -1.0;
	const FVector Toward = bSide ? Right * Away : bRear ? -Forward : Forward;
	// As far from its front, its back or its side as from a car's: a lorry's back is where a car's wall would stand.
	const FBox Box = DreamCityShotTourPrivate::BoxOf(Actor);
	const double Scale = DreamCityShotTourPrivate::ScaleOf(Box);
	// On the kerb's side nearer, 60 cm off, before the kerb that would stop it, and along its middle: a van's sliding door.
	const double Off = bKerb ? Box.Max.Y + 60.0 : bSide ? Box.Max.Y + 160.0 : bRear ? 290.0 - Box.Min.X : Box.Max.X + 480.0;
	const double Along = bKerb ? (Box.Min.X + Box.Max.X) * 0.5 : bSide ? 100.0 : 0.0;
	const FVector Place = Car + Toward * Off + Forward * Along;
	FHitResult Ground;
	const bool bGround = World.LineTraceSingleByChannel(Ground, Place + FVector(0.0, 0.0, 1000.0), Place - FVector(0.0, 0.0, 1000.0), ECC_Visibility);
	const FVector Foot(Place.X, Place.Y, bGround ? Ground.ImpactPoint.Z : Car.Z);
	const FVector Size = bSide ? FVector(0.5, 4.0, 1.2) : FVector(0.5, 3.0, 2.0);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Block = World.SpawnActor<AStaticMeshActor>(Foot + FVector(0.0, 0.0, Size.Z * 50.0), Toward.Rotation(), Spawn);
	// Made in play, it takes a mesh only movable.
	Block->SetMobility(EComponentMobility::Movable);
	Block->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Block->SetActorScale3D(Size);
	const AWheeledVehiclePawn* Pawn = Cast<AWheeledVehiclePawn>(Actor);
	const bool bPushed = Pawn && Pawn->GetMesh()->IsSimulatingPhysics();
	if (bPushed)
	{
		// car_crash_rear_fast_*: pushed back at it at 54 km/h, as the others are.
		const bool bSlow = bRear && !Shots[Current].Name.StartsWith(TEXT("car_crash_rear_fast"));
		Pawn->GetMesh()->SetAllPhysicsLinearVelocity(Toward * (bSlow ? 700.0 : 1500.0), /*bAddToCurrent*/ bSide);
		// Told of its hits, a vehicle of no panels too, which nothing wrecks and which tells of none of its own.
		Pawn->GetMesh()->SetNotifyRigidBodyCollision(true);
		Pawn->GetMesh()->OnComponentHit.AddUniqueDynamic(this, &UDreamCityShotTour::OnCrashHit);
	}
	// From the road's side, never behind a wall: for a side hit ahead of them, down between the car and the block.
	FVector From = bSide ? Car + (Forward * 650.0 + Right * (200.0 * Away)) * Scale + FVector(0.0, 0.0, 260.0) : Foot + (-Right * 1100.0 - Toward * 500.0) * Scale + FVector(0.0, 0.0, 350.0);
	const FVector At = bSide ? Car + Right * (Box.Max.Y + 50.0) * Away - Forward * 50.0 + FVector(0.0, 0.0, 40.0) : Foot - Toward * 150.0 + FVector(0.0, 0.0, 60.0);
	FHitResult Between;
	FCollisionQueryParams Query(TEXT("DreamCityShotCar"), false, Actor);
	Query.AddIgnoredActor(Block);
	if (World.LineTraceSingleByChannel(Between, At, From, ECC_Visibility, Query))
	{
		From = Between.ImpactPoint + (At - From).GetSafeNormal() * 60.0;
	}
	Camera->SetActorLocationAndRotation(From, (At - From).Rotation());
	UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s, a block at %s, the car %s"), *Shots[Current].Name, *Foot.ToString(), bPushed ? TEXT("pushed at it") : TEXT("not a body, not pushed"));
}

void UDreamCityShotTour::OnCrashHit(UPrimitiveComponent* HitComponent, AActor* OtherActor, UPrimitiveComponent* OtherComponent, const FVector NormalImpulse, const FHitResult& Hit)
{
	const USkeletalMeshComponent* Mesh = Cast<USkeletalMeshComponent>(HitComponent);
	const float Mass = Mesh ? Mesh->GetMass() : 0.0f;
	const double Change = Mass > 0.0f ? NormalImpulse.Size() / Mass : 0.0;
	if (Change < 300.0)
	{
		return;
	}
	// The bones of what is not the frame or a wheel, each by how far it is from the hit.
	FString Bones;
	for (int32 Bone = 0; Bone < Mesh->GetNumBones(); ++Bone)
	{
		const FName Name = Mesh->GetBoneName(Bone);
		const FString Text = Name.ToString();
		if (Bone > 1 && !Text.StartsWith(TEXT("wheel")))
		{
			Bones += FString::Printf(TEXT(" %s %.0f"), *Text, FVector::Dist(Mesh->GetBoneLocation(Name), Hit.ImpactPoint));
		}
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCity shot tour: %s hit %s, its speed changed %.1f m/s; its bones from the hit, cm:%s"), *Shots[Current].Name,
		OtherActor ? *OtherActor->GetName() : TEXT("nothing"), Change / 100.0, *Bones);
}

TStatId UDreamCityShotTour::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UDreamCityShotTour, STATGROUP_Tickables);
}
