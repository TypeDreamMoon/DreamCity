// Copyright DreamMoon. All Rights Reserved.

// Step 6 of v3's "a city's day" demo, headless: a game's NPC walks from A to B on the engine's navigation mesh, round a lamp
// knocked down across its way; and a quest's script asks the city for the nearest empty seat and for the door of an address.
// On TokyoDay (DREAMCITY_CITYDAY_CITY names another), by the lamp of its demo route. A city's map has its mesh built into it
// (Navigation.md, The map); a city alone has none, so the test builds one over the ground round the lamp as the map would, its
// tiles and voxels as the map's, made again as the game runs where what is marked on it changes. Not run where the city is not
// in the host.

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAddresses.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityNight.h"
#include "DreamCitySpots.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/PlatformMisc.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavMesh/RecastNavMesh.h"
#include "Navigation/PathFollowingComponent.h"

#if WITH_EDITOR
#include "ActorFactories/ActorFactory.h"
#include "Builders/CubeBuilder.h"
#endif

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

namespace DreamCityCityDayNavTest
{
	const TCHAR* const TokyoDay = TEXT("/Game/DreamCity/TokyoDay.TokyoDay");

	/** The lamp of TokyoDay's demo route (DreamCityCityDayTest.cpp), cm: the nearest lamp to it, within 3 m, is knocked down. */
	TOptional<FVector> LampOf(const FString& City)
	{
		return City == TokyoDay ? TOptional<FVector>(FVector(762.0, -2250.0, 15.0)) : TOptional<FVector>();
	}

	/** A city map's mesh (Navigation.md, The map): tiles of 8 m, voxels of 20 cm, the engine's agent. */
	constexpr float TileSize = 800.0f;
	constexpr float VoxelSize = 20.0f;
	constexpr float VoxelHeight = 10.0f;

	/** How far round the lamp the mesh is built, and below and above it, cm. */
	constexpr double MeshReach = 3000.0;
	constexpr double MeshBelow = 500.0;
	constexpr double MeshAbove = 1500.0;

	void SetRuntimeGeneration(ANavigationData& Data, const ERuntimeGenerationType Type)
	{
		const FProperty* Property = ANavigationData::StaticClass()->FindPropertyByName(TEXT("RuntimeGeneration"));
		if (Property && Property->GetElementSize() == sizeof(ERuntimeGenerationType))
		{
			*Property->ContainerPtrToValuePtr<ERuntimeGenerationType>(&Data) = Type;
		}
	}

	/** A world played as a game's, its navigation system a game's, a floor at 0 under Area -- the ground a map has. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		explicit FPlayed(const FBox& Area)
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true)
				.EnableTraceCollision(true).CreateNavigation(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			FNavigationSystem::AddNavigationSystemToWorld(*World, FNavigationSystemRunMode::GameMode);
			const FVector Middle = Area.IsValid ? Area.GetCenter() : FVector::ZeroVector;
			const FVector Size = Area.IsValid ? Area.GetSize() + FVector(20000.0) : FVector(40000.0);
			AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(Middle.X, Middle.Y, -50.0), FRotator::ZeroRotator);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->SetActorScale3D(FVector(Size.X / 100.0, Size.Y / 100.0, 1.0));
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (!World->HasBegunPlay() && World->GetWorldSettings())
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}
		}

		~FPlayed()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}

		void Tick(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds; Done += 1.0 / 60.0)
			{
				World->Tick(LEVELTICK_All, 1.0f / 60.0f);
				++GFrameCounter;
			}
		}
	};

	/** The navigation mesh over Bounds, made again as the game runs where what is marked on it changes, built now. */
	ARecastNavMesh* BuildMesh(UWorld& World, const FBox& Bounds)
	{
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		if (!Navigation)
		{
			return nullptr;
		}
		ANavMeshBoundsVolume* Volume = World.SpawnActor<ANavMeshBoundsVolume>(Bounds.GetCenter(), FRotator::ZeroRotator);
		UCubeBuilder* Cube = NewObject<UCubeBuilder>();
		Cube->X = Bounds.GetSize().X;
		Cube->Y = Bounds.GetSize().Y;
		Cube->Z = Bounds.GetSize().Z;
		UActorFactory::CreateBrushForVolumeActor(Volume, Cube);
		Navigation->OnNavigationBoundsUpdated(Volume);

		FActorSpawnParameters Spawn;
		Spawn.bDeferConstruction = true;
		ARecastNavMesh* Mesh = World.SpawnActor<ARecastNavMesh>(Spawn);
		SetRuntimeGeneration(*Mesh, ERuntimeGenerationType::Dynamic);
		Mesh->TileSizeUU = TileSize;
		for (FNavMeshResolutionParam& Resolution : Mesh->NavMeshResolutionParams)
		{
			Resolution.CellSize = VoxelSize;
			Resolution.CellHeight = VoxelHeight;
		}
		Mesh->FinishSpawning(FTransform::Identity);
		Navigation->Build();
		Mesh->EnsureBuildCompletion();
		return Mesh;
	}

	/** How far a point is outside a box's plan, cm: below 0 within it, by as much as it is in. */
	double OutsideOf(const FBox& Box, const FVector& Point)
	{
		const double DX = FMath::Max(Box.Min.X - Point.X, Point.X - Box.Max.X);
		const double DY = FMath::Max(Box.Min.Y - Point.Y, Point.Y - Box.Max.Y);
		return DX > 0.0 || DY > 0.0 ? FVector2D(FMath::Max(DX, 0.0), FMath::Max(DY, 0.0)).Size() : FMath::Max(DX, DY);
	}

	/** How far a point is outside the nearest of Boxes' plans, cm: below 0 within one. */
	double OutsideOf(TConstArrayView<FBox> Boxes, const FVector& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (const FBox& Box : Boxes)
		{
			Nearest = FMath::Min(Nearest, OutsideOf(Box, Point));
		}
		return Nearest;
	}

	/** How near a way of points comes to Boxes' plans, cm, sampled every 5 cm along it: below 0 where it goes into one. */
	double NearestTo(TConstArrayView<FBox> Boxes, TConstArrayView<FVector> Way)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
		{
			const double Length = FVector::Dist2D(Way[Index], Way[Index + 1]);
			const int32 Steps = FMath::Max(1, FMath::CeilToInt32(Length / 5.0));
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				Nearest = FMath::Min(Nearest, OutsideOf(Boxes, FMath::Lerp(Way[Index], Way[Index + 1], static_cast<double>(Step) / Steps)));
			}
		}
		return Nearest;
	}

	double LengthOf(TConstArrayView<FVector> Way)
	{
		double Length = 0.0;
		for (int32 Index = 0; Index + 1 < Way.Num(); ++Index)
		{
			Length += FVector::Dist2D(Way[Index], Way[Index + 1]);
		}
		return Length;
	}

	/** A way found on the mesh from From to To: its points, and whether it reaches To. */
	TArray<FVector> WayOf(UWorld& World, const FVector& From, const FVector& To, bool& bOutWhole)
	{
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		const UNavigationPath* Path = Navigation ? Navigation->FindPathToLocationSynchronously(&World, From, To) : nullptr;
		bOutWhole = Path && Path->IsValid() && !Path->IsPartial();
		return Path ? Path->PathPoints : TArray<FVector>();
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHostCityDayNavTest, "DreamCityHost.CityDay.AnNpcWalksRoundALampKnockedDownAndAQuestFindsASeatAndADoor",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityHostCityDayNavTest::RunTest(const FString& Parameters)
	{
		const FString Named = FPlatformMisc::GetEnvironmentVariable(TEXT("DREAMCITY_CITYDAY_CITY"));
		const FString Path = Named.IsEmpty() ? FString(TokyoDay) : (Named.Contains(TEXT(".")) ? Named : Named + TEXT(".") + FPaths::GetBaseFilename(Named));
		UDreamCityData* City = LoadObject<UDreamCityData>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!City)
		{
			AddInfo(FString::Printf(TEXT("no %s in this host: not run"), *Path));
			return true;
		}
		const auto Say = [this](const FString& Line)
		{
			AddInfo(Line);
			UE_LOG(LogTemp, Display, TEXT("CityDayNav: %s"), *Line);
		};
		const FDreamCityInteractionItems& Items = City->Interaction.Items;
		FBox Area(ForceInit);
		for (const FVector3f& Each : Items.Locations)
		{
			Area += FVector(Each);
		}
		FPlayed Played(Area);
		ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
		Actor->City = City;
		Actor->Redraw();
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(Played.World);
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Played.World);
		if (!TestTrue(TEXT("the world's interaction and agents"), Interaction && Agents))
		{
			return false;
		}
		Agents->HoldHourOfDay(12.0f);
		Played.Tick(0.5);

		// The lamp: the nearest of the route's, else the first lamp of the city.
		using namespace DreamCity::Interaction::ItemFlags;
		const TOptional<FVector> Near = LampOf(Path);
		int32 Lamp = INDEX_NONE;
		double LampOff = TNumericLimits<double>::Max();
		for (int32 Item = 0; Item < Items.Num(); ++Item)
		{
			if (!(Items.Flags[Item] & Reacts) || !Actor->Night)
			{
				continue;
			}
			bool bLit = false;
			for (int32 Link = Items.FirstLinks[Item]; Items.FirstLinks[Item] != INDEX_NONE && Link < Items.FirstLinks[Item] + Items.LinkCounts[Item]; ++Link)
			{
				const FDreamCityPoint* Point = City->Points.FindByPredicate([&](const FDreamCityPoint& Each) { return Each.Id == Items.Links[Link]; });
				bLit |= Point && Point->HasTag(DreamCity::PointTags::Light);
			}
			const double Off = Near.IsSet() ? FVector::Dist2D(FVector(Items.Locations[Item]), Near.GetValue()) : 0.0;
			if (bLit && Off < LampOff && (!Near.IsSet() || Off <= 300.0))
			{
				Lamp = Item;
				LampOff = Off;
				if (!Near.IsSet())
				{
					break;
				}
			}
		}
		if (!TestTrue(TEXT("a lamp to knock down"), Lamp != INDEX_NONE))
		{
			return false;
		}
		const FVector Base = FVector(Items.Locations[Lamp]);
		const FDreamCityId LampPiece = Items.Pieces[Lamp];
		const auto LampBox = [&]()
		{
			FBox Box(ForceInit);
			Interaction->ForEachObstacle(*City, FBox(Base - FVector(3000.0), Base + FVector(3000.0)), [&](const FDreamCityId& Piece, const FBox& Each)
			{
				if (Piece == LampPiece)
				{
					Box = Each;
				}
			});
			return Box;
		};

		// The mesh over the ground round the lamp, as the map's is.
		ARecastNavMesh* Mesh = BuildMesh(*Played.World, FBox(Base - FVector(MeshReach, MeshReach, MeshBelow), Base + FVector(MeshReach, MeshReach, MeshAbove)));
		if (!TestTrue(TEXT("a navigation mesh round the lamp"), Mesh && Mesh->GetNumActiveTiles() > 0))
		{
			return false;
		}
		Say(FString::Printf(TEXT("lamp %d at %s; the mesh %d tiles"), Lamp, *Base.ToCompactString(), Mesh->GetNumActiveTiles()));

		// Knocked down by something going 15 m/s, across the sidewalk: come to rest, its light out.
		TestTrue(TEXT("the lamp knocked"), Interaction->Knock(*City, LampPiece, FVector(0.0, -1500.0, 0.0)));
		for (int32 Second = 0; Second < 20 && Interaction->NumPromoted() > 0; ++Second)
		{
			Played.Tick(1.0);
		}
		Played.Tick(0.5);
		Mesh->EnsureBuildCompletion();
		const FBox Down = LampBox();
		if (!TestTrue(TEXT("the lamp lies in the way, a box of its own"), Down.IsValid && FMath::Max(Down.GetSize().X, Down.GetSize().Y) > 300.0))
		{
			return false;
		}
		// What of it lies on the ground, as the navigation marks it (UDreamCityInteractionSubsystem::GroundOf): the lamp itself, not
		// the corners of its box it does not reach into.
		TArray<FBox> Lies;
		Interaction->GroundOf(*City, LampPiece, Down, DreamCity::Navigation::ObstacleHeadroom, Lies);
		// A and B 2.5 m past either end of it along its length, on the mesh where it stands at their height: of the places across
		// it, the first where the way straight from A to B over the mesh is stopped by the lamp and by nothing before it.
		UNavigationSystemV1* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Played.World);
		const bool bAlongX = Down.GetSize().X >= Down.GetSize().Y;
		const FVector Along = bAlongX ? FVector(1.0, 0.0, 0.0) : FVector(0.0, 1.0, 0.0);
		const FVector Across = bAlongX ? FVector(0.0, 1.0, 0.0) : FVector(1.0, 0.0, 0.0);
		const double HalfAlong = (bAlongX ? Down.GetSize().X : Down.GetSize().Y) * 0.5 + 250.0;
		const double Width = bAlongX ? Down.GetSize().Y : Down.GetSize().X;
		FNavLocation A;
		FNavLocation B;
		bool bEnds = false;
		FVector Stopped = FVector::ZeroVector;
		for (int32 Step = 1; Step < 10 && !bEnds; ++Step)
		{
			const FVector Middle = FVector(Down.GetCenter().X, Down.GetCenter().Y, Base.Z) + Across * (Width * (Step / 10.0 - 0.5));
			const FVector WantA = Middle - Along * HalfAlong;
			const FVector WantB = Middle + Along * HalfAlong;
			bEnds = Navigation->ProjectPointToNavigation(WantA, A, FVector(30.0, 30.0, 300.0)) && Navigation->ProjectPointToNavigation(WantB, B, FVector(30.0, 30.0, 300.0))
				&& ARecastNavMesh::NavMeshRaycast(Mesh, A.Location, B.Location, Stopped, Mesh->GetDefaultQueryFilter(), nullptr) && OutsideOf(Lies, Stopped) < 60.0;
		}
		if (!TestTrue(TEXT("A and B past either end of it, on the mesh, the way straight between them stopped by it"), bEnds))
		{
			return false;
		}
		const double Straight = FVector::Dist2D(A.Location, B.Location);
		bool bWhole = false;
		const TArray<FVector> Round = WayOf(*Played.World, A.Location, B.Location, bWhole);
		const double RoundNearest = NearestTo(Lies, Round);
		const double RoundLength = LengthOf(Round);
		TestTrue(TEXT("a way from A to B, whole"), bWhole && Round.Num() >= 3);
		TestTrue(FString::Printf(TEXT("round the lamp, never over it (%.0f cm off it at the nearest)"), RoundNearest), RoundNearest >= 0.0);
		TestTrue(FString::Printf(TEXT("and longer than straight over it (%.0f cm, %.0f straight)"), RoundLength, Straight), RoundLength > Straight + 10.0);
		Say(FString::Printf(TEXT("lamp down %s, %d parts of it on the ground; A %s, B %s, %.0f cm apart, the way straight stopped at %s; the way round %d points, %.0f cm, %.0f cm off the lamp at the nearest, %s"),
			*Down.ToString(), Lies.Num(), *A.Location.ToCompactString(), *B.Location.ToCompactString(), Straight, *Stopped.ToCompactString(), Round.Num(), RoundLength,
			RoundNearest, bWhole ? TEXT("whole") : TEXT("partial")));

		// An NPC of the game's walks it, on the engine's path following, and comes to B never standing in the lamp.
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
		ACharacter* Npc = Played.World->SpawnActor<ACharacter>(ACharacter::StaticClass(), A.Location + FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, Spawn);
		if (Npc && !Npc->GetController())
		{
			Npc->AIControllerClass = AAIController::StaticClass();
			Npc->SpawnDefaultController();
		}
		AAIController* Controller = Npc ? Cast<AAIController>(Npc->GetController()) : nullptr;
		if (!TestTrue(TEXT("an NPC with a controller of the game's"), Controller != nullptr))
		{
			return false;
		}
		Played.Tick(0.5);
		const EPathFollowingRequestResult::Type Asked = Controller->MoveToLocation(B.Location, 50.0f, false, true, true, false);
		double Inside = TNumericLimits<double>::Max();
		double Seconds = 0.0;
		for (; Seconds < 60.0 && Controller->GetMoveStatus() != EPathFollowingStatus::Idle; Seconds += 0.1)
		{
			Played.Tick(0.1);
			const double Radius = Npc->GetCapsuleComponent()->GetScaledCapsuleRadius();
			Inside = FMath::Min(Inside, OutsideOf(Lies, Npc->GetActorLocation()) - Radius);
		}
		const double Left = FVector::Dist2D(Npc->GetActorLocation(), B.Location);
		TestTrue(TEXT("asked to walk there"), Asked == EPathFollowingRequestResult::RequestSuccessful);
		TestTrue(FString::Printf(TEXT("walked to B (%.0f cm from it, in %.1f s)"), Left, Seconds), Left < 100.0 && Seconds < 60.0);
		TestTrue(FString::Printf(TEXT("never standing in the lamp (%.0f cm clear at the nearest)"), Inside), Inside >= -5.0);
		Say(FString::Printf(TEXT("the NPC walked from A to B in %.1f s, %.0f cm from B; its body %.0f cm clear of the lamp at the nearest"), Seconds, Left, Inside));

		// A new round, the lamp stood up again at its foot: where it lay clear again -- nothing marks it -- and the way from A to B
		// straight over it, under its arm.
		Interaction->RestoreAll();
		Played.Tick(1.0);
		Mesh->EnsureBuildCompletion();
		int32 Over = 0;
		for (const UDreamCityRuntimeNavComponent* Component : TObjectRange<UDreamCityRuntimeNavComponent>())
		{
			if (Component->GetWorld() != Played.World)
			{
				continue;
			}
			for (const FDreamCityRuntimeNavMark& Mark : Component->Marks)
			{
				FBox2D Plan(ForceInit);
				for (const FVector2D& Point : Mark.Points)
				{
					Plan += Point;
				}
				for (const FBox& Part : Lies)
				{
					Over += Plan.IsInside(FVector2D(Part.GetCenter())) ? 1 : 0;
				}
			}
		}
		FVector Again = B.Location;
		const bool bStoppedAgain = ARecastNavMesh::NavMeshRaycast(Mesh, A.Location, B.Location, Again, Mesh->GetDefaultQueryFilter(), nullptr);
		bool bWholeAgain = false;
		const double AgainLength = LengthOf(WayOf(*Played.World, A.Location, B.Location, bWholeAgain));
		TestEqual(TEXT("the lamp up again: nothing marks where it lay"), Over, 0);
		TestTrue(FString::Printf(TEXT("the way straight from A to B clear, under its arm (stopped at %s)"), *Again.ToCompactString()), !bStoppedAgain);
		TestTrue(FString::Printf(TEXT("and the way found straight (%.0f cm, %.0f straight)"), AgainLength, Straight), bWholeAgain && AgainLength < Straight + 10.0);
		Say(FString::Printf(TEXT("the lamp up again: marks over where it lay %d; the way straight from A %s; the way found %.0f cm"), Over,
			bStoppedAgain ? TEXT("stopped") : TEXT("clear"), AgainLength));

		// A quest's script: the nearest empty seat to B -- the nearest of all taken first by someone else, so the next is it.
		FDreamCitySpotSearch All;
		All.Query.Location = B.Location;
		All.Query.Radius = 1.0e7;
		All.Query.Kinds = { TEXT("seat") };
		All.City = City;
		All.bTaken = true;
		TArray<FDreamCityFoundSpot> Seats;
		Interaction->FindSpots(All, Seats);
		if (!TestTrue(FString::Printf(TEXT("the city's seats (%d)"), Seats.Num()), Seats.Num() >= 2))
		{
			return false;
		}
		Seats.Sort([](const FDreamCityFoundSpot& X, const FDreamCityFoundSpot& Y) { return X.Distance < Y.Distance; });
		const FDreamCitySpotUser Sitter = FDreamCitySpotUser::OfNpc(TEXT("CityDaySitter"));
		const bool bTakenFirst = Interaction->Occupy(Seats[0].Ref, Sitter);
		FDreamCitySpotSearch Empty;
		Empty.Query = All.Query;
		Empty.Query.Max = 1;
		Empty.City = City;
		Empty.User = FDreamCitySpotUser::OfNpc(TEXT("CityDayQuest"), Npc);
		TArray<FDreamCityFoundSpot> Found;
		Interaction->FindSpots(Empty, Found);
		const FDreamCityFoundSpot* Seat = Found.IsEmpty() ? nullptr : &Found[0];
		int32 Nearer = 0;
		for (const FDreamCityFoundSpot& Each : Seats)
		{
			Nearer += Seat && Each.Distance < Seat->Distance - 1.0 && Interaction->StateOf(Each.Ref) == EDreamCitySpotState::Free ? 1 : 0;
		}
		TestTrue(TEXT("the nearest seat taken by someone else"), bTakenFirst && Interaction->StateOf(Seats[0].Ref) != EDreamCitySpotState::Free);
		TestTrue(TEXT("an empty seat found"), Seat && Interaction->StateOf(Seat->Ref) == EDreamCitySpotState::Free && !(Seat->Ref == Seats[0].Ref));
		TestEqual(TEXT("no empty seat nearer than it"), Nearer, 0);
		Say(FString::Printf(TEXT("seats %d; the nearest %.0f cm off, taken; the nearest empty %s %.0f cm off; empty ones nearer: %d"), Seats.Num(), Seats[0].Distance,
			Seat ? *Seat->Ref.ToString() : TEXT("none"), Seat ? Seat->Distance : 0.0, Nearer));

		// And the door of an address: the first door with an address of its own, asked for by its street's name and its number.
		int32 Wanted = INDEX_NONE;
		for (int32 Address = 0; Address < City->Addresses.Num() && Wanted == INDEX_NONE; ++Address)
		{
			const FDreamCityAddress& Each = City->Addresses[Address];
			Wanted = Each.Connection != INDEX_NONE && City->Streets.IsValidIndex(Each.Street) && !City->Streets[Each.Street].Name.IsEmpty() ? Address : INDEX_NONE;
		}
		if (!TestTrue(TEXT("an address with a door"), Wanted != INDEX_NONE))
		{
			return false;
		}
		const FDreamCityAddress& Asked2 = City->Addresses[Wanted];
		const FString StreetName = City->Streets[Asked2.Street].Name;
		const int32 Street = DreamCity::Address::FindStreet(*City, StreetName);
		const int32 Address = DreamCity::Address::FindAddress(*City, Street, Asked2.Number, Asked2.Sub);
		const int32 Connection = DreamCity::Address::DoorOf(*City, Address);
		const FDreamCityId DoorPoint = City->Connections.IsValidIndex(Connection) ? City->Connections[Connection].Source : FDreamCityId();
		const FDreamCityPoint* Point = City->Points.FindByPredicate([&](const FDreamCityPoint& Each) { return Each.Id == DoorPoint; });
		const int32 DoorItem = Point ? Interaction->DoorOfPoint(*City, DoorPoint) : INDEX_NONE;
		const double DoorOff = Point && DoorItem != INDEX_NONE ? FVector::Dist2D(Point->Location, FVector(Items.Locations[DoorItem])) : -1.0;
		const FDreamCityDoorPlate* Plate = DreamCity::Addresses::FindPlate(City->Expansion.Plates, DoorPoint);
		const FString Written = DreamCity::Address::FormatAddress(*City, Address).ToString();
		TestTrue(TEXT("the address found by its street and number"), Street == Asked2.Street && Address == Wanted);
		TestTrue(TEXT("its door, a point of the city's"), Connection == Asked2.Connection && Point != nullptr);
		TestTrue(TEXT("its plate there, its number on it"), Plate && Plate->Text.Contains(FString::FromInt(Asked2.Number)));
		TestTrue(FString::Printf(TEXT("the piece of its door, by its point (%.0f cm off)"), DoorOff), DoorItem != INDEX_NONE && DoorOff >= 0.0 && DoorOff < 200.0);
		Say(FString::Printf(TEXT("address \"%s\" (street %d \"%s\", number %d): door %d, its point at %s, plate \"%s\"; its door's piece %d, %.0f cm from the point"),
			*Written, Street, *StreetName, Asked2.Number, Connection, Point ? *Point->Location.ToCompactString() : TEXT("none"), Plate ? *Plate->Text : TEXT("none"),
			DoorItem, DoorOff));
		return true;
	}
}

#endif
