// Copyright DreamMoon. All Rights Reserved.

// The crowd in a world: near the viewer people are actors, within their budget, standing where the crowd says, and the rest
// instances, each telling how far it walked and how fast; the traffic on the same actor never drives onto a crossing
// someone is on; someone hit staggers, or is knocked down, by how fast what hit them came, gets up and walks back to the
// walkways, and does the same running the reactions behaviour; someone far off the walkways comes back by a way found, and
// with none stays; someone a vehicle comes at gets out of its way; and a careful
// pedestrian's behaviour is asked at the crossings and lets them over only with time to spare.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBehaviour.h"
#include "DreamCityCrossings.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPerson.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "StateTree.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdComponentTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** Where the viewer stands: by the south street, halfway between the two north-south ones, 5 m up. */
	const FVector Standing(0.0, -6000.0, 500.0);

	FDreamCityViewer Viewer()
	{
		FDreamCityViewer Out;
		Out.Location = Standing;
		Out.Forward = FVector::ForwardVector;
		Out.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Out;
	}

	/** People on the grid, and its traffic where bTraffic, on one actor, kept round a viewer by its south street. */
	struct FStreets
	{
		UDreamCityCrowdComponent* Crowd = nullptr;
		UDreamCityTrafficComponent* Traffic = nullptr;
	};

	FStreets StreetsIn(UWorld& World, UDreamCityData& City, const bool bTraffic)
	{
		FStreets Out;
		AActor* Holder = World.SpawnActor<AActor>();
		Out.Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
		Out.Crowd->City = &City;
		Out.Crowd->MaxPeople = 120;
		Out.Crowd->Density = 120.0f;
		Out.Crowd->SpawnRadius = 15000.0f;
		Out.Crowd->MinSpawnDistance = 3000.0f;
		Out.Crowd->DespawnRadius = 18000.0f;
		Out.Crowd->ActorRadius = 3000.0f;
		Out.Crowd->MaxActors = 15;
		Out.Crowd->SetViewers({ Viewer() });
		Holder->SetRootComponent(Out.Crowd);
		Out.Crowd->RegisterComponent();
		if (bTraffic)
		{
			Out.Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
			Out.Traffic->City = &City;
			Out.Traffic->MaxVehicles = 40;
			Out.Traffic->Density = 30.0f;
			Out.Traffic->SpawnRadius = 15000.0f;
			Out.Traffic->MinSpawnDistance = 3000.0f;
			Out.Traffic->DespawnRadius = 18000.0f;
			Out.Traffic->bActors = false;
			Out.Traffic->SetViewers({ Viewer() });
			Out.Traffic->SetupAttachment(Out.Crowd);
			Out.Traffic->RegisterComponent();
		}
		return Out;
	}

	/** A frame: the crowd, the traffic, the people's own reactions -- actors tick only once play has begun -- and the world. */
	void Tick(DreamCityTests::FPhysicsWorld& World, const FStreets& Streets, const int32 Frames)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Streets.Crowd->TickComponent(Frame, LEVELTICK_All, nullptr);
			if (Streets.Traffic)
			{
				Streets.Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			}
			for (TActorIterator<ADreamCityPerson> It(&World.Get()); It; ++It)
			{
				if (!It->IsHidden())
				{
					It->Tick(Frame);
				}
			}
			World.Tick(Frame);
		}
	}

	/** Someone near the viewer walking a sidewalk, as an actor, by their slot; INDEX_NONE when there is none. */
	int32 WalkerOnASidewalk(const UDreamCityCrowdComponent& Crowd)
	{
		const FDreamCityCrowdSim& Sim = *Crowd.GetSim();
		int32 Found = INDEX_NONE;
		Sim.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			const ADreamCityPerson* Actor = Cast<ADreamCityPerson>(Crowd.GetPersonActor(Slot));
			const FDreamCityWalkEdge& Edge = Sim.GetWalks().GetEdges()[Person.Place.Edge];
			const double Left = Person.Place.bForward ? Edge.Length - Person.Place.Distance : Person.Place.Distance;
			if (Found == INDEX_NONE && Actor && !Person.bExternal && Person.Speed > 50.0 && Edge.Kind == EDreamCityWalkwayKind::Sidewalk && Left > 800.0)
			{
				Found = Slot;
			}
		});
		return Found;
	}

	/** Something the size of a car, moved where a test puts it, that the crowd keeps out of the way of. */
	AActor* MoverIn(UWorld& World, UDreamCityCrowdComponent& Crowd, const FVector& HalfSize)
	{
		AActor* Mover = World.SpawnActor<AActor>();
		USceneComponent* Root = NewObject<USceneComponent>(Mover);
		Root->SetMobility(EComponentMobility::Movable);
		Mover->SetRootComponent(Root);
		Root->RegisterComponent();
		Crowd.AddMover(Mover, HalfSize);
		return Mover;
	}
}

namespace DreamCityCrowdComponentTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentTiersTest, "DreamCity.Crowd.Component.NearTheViewerPeopleAreActorsAndFarOffInstances",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentTiersTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ false);
	UDreamCityCrowdComponent* Crowd = Streets.Crowd;
	int32 MostActors = 0;
	int32 Far = 0;
	int32 Misplaced = 0;
	for (int32 Second = 0; Second < 10; ++Second)
	{
		Tick(World, Streets, 60);
		const FDreamCityCrowdSim& Sim = *Crowd->GetSim();
		MostActors = FMath::Max(MostActors, Crowd->NumActors(EDreamCityPersonMode::Walking) + Crowd->NumActors(EDreamCityPersonMode::Reacting));
		Sim.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			const ADreamCityPerson* Actor = Cast<ADreamCityPerson>(Crowd->GetPersonActor(Slot));
			if (!Actor)
			{
				return;
			}
			const FVector Feet = Actor->GetCrowdFeet().GetLocation();
			Far += FVector::Dist2D(Feet, Standing) > Crowd->ActorRadius * 1.15 + 300.0 ? 1 : 0;
			// Where the crowd says, but for how far into the next step it is drawn.
			Misplaced += FVector::Dist(Feet, Sim.TransformOf(Slot, 1.0).GetLocation()) > Person.Speed / 30.0 + 5.0 ? 1 : 0;
		});
	}
	if (!TestNotNull(TEXT("the crowd is made"), Crowd->GetSim()))
	{
		return true;
	}
	TestTrue(FString::Printf(TEXT("people near the viewer are actors: at most %d of 15"), MostActors), MostActors > 0 && MostActors <= 15);
	TestEqual(TEXT("no actor far from the viewer"), Far, 0);
	TestEqual(TEXT("actors stand where the crowd says"), Misplaced, 0);

	// Drawn as instances: everyone who is no actor, each with how far they walked and how fast, none fading nor dropping
	// frames -- walking, but for a few standing a moment to let someone by.
	UInstancedStaticMeshComponent* Mesh = Crowd->GetMeshes()[0];
	int32 Showing = 0;
	int32 Moving = 0;
	bool bTold = Mesh->NumCustomDataFloats == 6;
	for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
	{
		FTransform Instance;
		Mesh->GetInstanceTransform(Index, Instance, true);
		if (Instance.GetScale3D().X > 0.001 * 2.0)
		{
			++Showing;
			bTold &= Mesh->PerInstanceSMCustomData.IsValidIndex(Index * 6 + 2) && Mesh->PerInstanceSMCustomData[Index * 6 + 1] >= 0.0f && Mesh->PerInstanceSMCustomData[Index * 6 + 2] == 0.0f
				&& Mesh->PerInstanceSMCustomData[Index * 6 + 3] == 0.0f && Mesh->PerInstanceSMCustomData[Index * 6 + 4] == 0.0f && Mesh->PerInstanceSMCustomData[Index * 6 + 5] == 0.0f;
			Moving += Mesh->PerInstanceSMCustomData.IsValidIndex(Index * 6 + 1) && Mesh->PerInstanceSMCustomData[Index * 6 + 1] > 0.0f ? 1 : 0;
		}
	}
	const int32 Actors = Crowd->NumActors(EDreamCityPersonMode::Walking) + Crowd->NumActors(EDreamCityPersonMode::Reacting);
	TestEqual(TEXT("everyone else is drawn by an instance"), Showing, Crowd->NumPeople() - Actors);
	TestTrue(TEXT("telling how far they walked, how fast, and that they walk"), bTold);
	TestTrue(FString::Printf(TEXT("all but a few of them walking: %d of %d"), Moving, Showing), Moving * 10 >= Showing * 8);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentTrafficTest, "DreamCity.Crowd.Component.TheTrafficOnTheSameActorNeverDrivesOntoSomeoneCrossing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentTrafficTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ true);
	Streets.Crowd->bActors = false;
	Tick(World, Streets, 1);
	if (!TestTrue(TEXT("both are made"), Streets.Crowd->GetSim() && Streets.Traffic->GetSim()))
	{
		return true;
	}
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
	const TArray<FDreamCityWalkEdge>& Edges = Graphs.Walks->GetEdges();
	int32 Crossed = 0;
	int32 DroveOn = 0;
	for (int32 Round = 0; Round < 60 * 120; ++Round)
	{
		TSet<int32> Taken;
		Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			Taken.Add(Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing ? Person.Place.Edge : INDEX_NONE);
		});
		Taken.Remove(INDEX_NONE);
		Tick(World, Streets, 1);
		Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			Crossed += Person.Previous.Edge != Person.Place.Edge && Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing ? 1 : 0;
		});
		for (const int32 Edge : Taken)
		{
			const double Half = Edges[Edge].Width * 0.5 + 50.0;
			for (const FDreamCityConflict& Conflict : Graphs.Crossings->Find(Edge)->Conflicts)
			{
				Streets.Traffic->GetSim()->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
				{
					const double ZoneStart = Conflict.AlongTrack - Half;
					const bool bWasShort = Vehicle.Previous.Track != Conflict.Track || Vehicle.Previous.Distance <= ZoneStart + 0.01;
					DroveOn += Vehicle.Place.Track == Conflict.Track && bWasShort && Vehicle.Place.Distance > ZoneStart + 0.01 ? 1 : 0;
				});
			}
		}
	}
	TestTrue(FString::Printf(TEXT("people cross the roads: %d times"), Crossed), Crossed > 10);
	TestEqual(TEXT("and the traffic never drives onto a crossing someone is on"), DroveOn, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentHitTest, "DreamCity.Crowd.Component.SomeoneHitReactsByHowFastAndWalksBackToTheWalkways",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentHitTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ false);
	UDreamCityCrowdComponent* Crowd = Streets.Crowd;
	const FVector HalfSize(225.0, 90.0, 75.0);
	AActor* Mover = MoverIn(World.Get(), *Crowd, HalfSize);
	Mover->SetActorLocation(FVector(0.0, 0.0, -10000.0));
	Tick(World, Streets, 120);

	// Hit from the side at Speed: the state they are in once hit.
	const auto HitAt = [&](const double Speed, int32& OutSlot) -> EDreamCityPersonState
	{
		OutSlot = WalkerOnASidewalk(*Crowd);
		ADreamCityPerson* Person = Cast<ADreamCityPerson>(Crowd->GetPersonActor(OutSlot));
		if (!Person)
		{
			return EDreamCityPersonState::Walking;
		}
		const double Radius = Crowd->GetSim()->GetKinds()[0].Radius;
		const FVector Across = Person->GetCrowdFeet().GetUnitAxis(EAxis::Y);
		const FVector Feet = Person->GetCrowdFeet().GetLocation();
		// Coming at them from the side in a straight line, two frames' travel short of touching them, then on at Speed a
		// frame at a time, to touch them and on a frame's travel into them: a step of the crowd's, every other frame, sees
		// it touch.
		for (int32 Step = 0; Step < 4; ++Step)
		{
			const FVector Middle = Feet - Across * (HalfSize.X + Radius + (2 - Step) * Speed * Frame);
			Mover->SetActorLocationAndRotation(Middle + FVector(0.0, 0.0, HalfSize.Z), Across.Rotation());
			Tick(World, Streets, 1);
		}
		Mover->SetActorLocation(FVector(0.0, 0.0, -10000.0));
		Tick(World, Streets, 1);
		return Person->GetState();
	};
	// And whether they are back walking the walkways, the crowd's again, within Seconds.
	const auto BackWithin = [&](const int32 Slot, const double Seconds)
	{
		const uint32 Number = Crowd->GetSim()->GetPeople()[Slot].Number;
		for (int32 Round = 0; Round < Seconds * 60.0; ++Round)
		{
			Tick(World, Streets, 1);
			const FDreamCityPerson* Person = Crowd->GetSim()->GetPeople().IsAlive(Slot) ? &Crowd->GetSim()->GetPeople()[Slot] : nullptr;
			if (!Person || Person->Number != Number)
			{
				return false;
			}
			if (!Person->bExternal)
			{
				const ADreamCityPerson* Actor = Cast<ADreamCityPerson>(Crowd->GetPersonActor(Slot));
				return Actor && FVector::Dist(Actor->GetCrowdFeet().GetLocation(), Crowd->GetSim()->TransformOf(Slot, 1.0).GetLocation()) < 50.0;
			}
		}
		return false;
	};

	int32 Slot = INDEX_NONE;
	TestEqual(TEXT("brushed at 2 m/s, they stagger"), HitAt(200.0, Slot), EDreamCityPersonState::Staggering);
	TestTrue(TEXT("and walk on"), Slot != INDEX_NONE && BackWithin(Slot, 6.0));
	TestEqual(TEXT("hit at 6 m/s, they are knocked down"), HitAt(600.0, Slot), EDreamCityPersonState::Down);
	TestTrue(TEXT("and get up, and walk on"), Slot != INDEX_NONE && BackWithin(Slot, 10.0));
	TestEqual(TEXT("nudged at 0.5 m/s, they walk on"), HitAt(50.0, Slot), EDreamCityPersonState::Walking);
	const UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	const auto Told = [Agents](const FGameplayTag& Tag)
	{
		return Agents && Agents->GetRecentEvents().ContainsByPredicate([&Tag](const FDreamCityAgentEvent& Event) { return Event.Tag == Tag; });
	};
	// Each told as it was taken, by how fast it came at them: the harder one knocks them down or throws them.
	TestTrue(TEXT("each hit told, as it was taken"), Told(DreamCity::Tags::PersonHitStagger)
		&& (Told(DreamCity::Tags::PersonHitKnockDown) || Told(DreamCity::Tags::PersonHitThrown)));

	// A policy takes the hit for them: every hit only a stagger; then none noticed at all.
	struct FOnlyStagger final : FDreamCityCrowdPolicy
	{
		bool bNotice = true;
		virtual TOptional<EDreamCityHit> TakeHit(const FDreamCityHitChoice& Choice) override
		{
			return bNotice ? TOptional<EDreamCityHit>(EDreamCityHit::Stagger) : TOptional<EDreamCityHit>();
		}
	};
	const TSharedRef<FOnlyStagger> Policy = MakeShared<FOnlyStagger>();
	Crowd->SetPolicy(Policy);
	Tick(World, Streets, 300);
	TestEqual(TEXT("told to, hit at 6 m/s they only stagger"), HitAt(600.0, Slot), EDreamCityPersonState::Staggering);
	TestTrue(TEXT("and walk on"), Slot != INDEX_NONE && BackWithin(Slot, 6.0));
	Policy->bNotice = false;
	TestEqual(TEXT("told to take no notice, hit at 6 m/s they walk on"), HitAt(600.0, Slot), EDreamCityPersonState::Walking);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentWayBackTest, "DreamCity.Crowd.Component.SomeoneFarOffTheWalkwaysComesBackByAWayFound",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentWayBackTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ false);
	UDreamCityCrowdComponent* Crowd = Streets.Crowd;
	const FVector HalfSize(225.0, 90.0, 75.0);
	AActor* Mover = MoverIn(World.Get(), *Crowd, HalfSize);
	Mover->SetActorLocation(FVector(0.0, 0.0, -10000.0));
	Tick(World, Streets, 120);

	// Someone knocked down, then put in the middle of the block north of the viewer, 50 m and more from any walkway: the
	// slot they are, and whether they are back walking the walkways within Seconds, and how near Detour they came.
	const auto KnockedFar = [&]() -> int32
	{
		const int32 Slot = WalkerOnASidewalk(*Crowd);
		ADreamCityPerson* Person = Cast<ADreamCityPerson>(Crowd->GetPersonActor(Slot));
		if (!Person)
		{
			return INDEX_NONE;
		}
		const double Radius = Crowd->GetSim()->GetKinds()[0].Radius;
		const FVector Across = Person->GetCrowdFeet().GetUnitAxis(EAxis::Y);
		const FVector Feet = Person->GetCrowdFeet().GetLocation();
		for (int32 Step = 0; Step < 4; ++Step)
		{
			const FVector Middle = Feet - Across * (HalfSize.X + Radius + (2 - Step) * 600.0 * Frame);
			Mover->SetActorLocationAndRotation(Middle + FVector(0.0, 0.0, HalfSize.Z), Across.Rotation());
			Tick(World, Streets, 1);
		}
		Mover->SetActorLocation(FVector(0.0, 0.0, -10000.0));
		// Up again: put where they stand, before the crowd's next step takes them back from where they are.
		for (int32 Round = 0; Round < 60 * 15 && Person->GetState() != EDreamCityPersonState::Walking; ++Round)
		{
			Tick(World, Streets, 1);
		}
		Person->SetActorLocation(FVector(0.0, 0.0, Person->GetActorLocation().Z - Person->GetCrowdFeet().GetLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
		Tick(World, Streets, 1);
		return Slot;
	};
	const auto BackWithin = [&](const int32 Slot, const double Seconds, const FVector& Detour, double& OutNearest)
	{
		OutNearest = TNumericLimits<double>::Max();
		const uint32 Number = Crowd->GetSim()->GetPeople()[Slot].Number;
		for (int32 Round = 0; Round < Seconds * 60.0; ++Round)
		{
			Tick(World, Streets, 1);
			const FDreamCityPerson* Person = Crowd->GetSim()->GetPeople().IsAlive(Slot) ? &Crowd->GetSim()->GetPeople()[Slot] : nullptr;
			const ADreamCityPerson* Actor = Cast<ADreamCityPerson>(Crowd->GetPersonActor(Slot));
			if (!Person || Person->Number != Number || !Actor)
			{
				return false;
			}
			OutNearest = FMath::Min(OutNearest, FVector::Dist2D(Actor->GetCrowdFeet().GetLocation(), Detour));
			if (!Person->bExternal)
			{
				return true;
			}
		}
		return false;
	};

	// With no way to be found -- no navigation mesh, nothing of the game's -- they stay where they are.
	double Nearest = 0.0;
	int32 Slot = KnockedFar();
	if (!TestTrue(TEXT("someone knocked far off the walkways"), Slot != INDEX_NONE))
	{
		return true;
	}
	TestFalse(TEXT("with no way back, they do not walk back"), BackWithin(Slot, 20.0, FVector::ZeroVector, Nearest));

	// A way of the game's own, the same however often asked, as a navigation mesh's is: from where they were put, round by a
	// point 10 m to one side of the straight way; once past it, straight on. Each asked for kept, by where from.
	TArray<TPair<FVector, FVector>> Detours;
	TOptional<FVector> Turn;
	Crowd->FindWayBack = [&Detours, &Turn](const FVector& From, const FVector& To, TArray<FVector>& OutWay)
	{
		if (!Turn && FVector::Dist2D(From, FVector::ZeroVector) < 300.0)
		{
			const FVector Straight = To - From;
			Turn = (From + To) * 0.5 + FVector(-Straight.Y, Straight.X, 0.0).GetSafeNormal() * 1000.0;
		}
		const bool bAhead = Turn && FVector::Dist2D(From, To) > FVector::Dist2D(*Turn, To) + 50.0;
		Detours.Emplace(From, bAhead ? *Turn : To);
		OutWay = bAhead ? TArray<FVector>{ From, *Turn, To } : TArray<FVector>{ From, To };
		return true;
	};
	Tick(World, Streets, 300);
	Slot = KnockedFar();
	if (!TestTrue(TEXT("someone else knocked far off"), Slot != INDEX_NONE))
	{
		return true;
	}
	// The way they ask for from where they were put, at the crowd's next steps, is the one to see them round.
	const auto AskedHere = [](const TPair<FVector, FVector>& Each) { return FVector::Dist2D(Each.Key, FVector::ZeroVector) < 300.0; };
	for (int32 Round = 0; Round < 60 && !Detours.ContainsByPredicate(AskedHere); ++Round)
	{
		Tick(World, Streets, 1);
	}
	const TPair<FVector, FVector>* Asked = Detours.FindByPredicate(AskedHere);
	const FVector Detour = Asked ? Asked->Value : FVector::ZeroVector;
	const bool bBack = BackWithin(Slot, 90.0, Detour, Nearest);
	TestNotNull(TEXT("asked for the way back from where they were put"), Asked);
	TestTrue(TEXT("by a way found, they walk back to the walkways"), bBack);
	TestTrue(FString::Printf(TEXT("round by it: %.0f cm from its turn at the nearest"), Nearest), Nearest < 150.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentDodgeTest, "DreamCity.Crowd.Component.SomeoneAVehicleComesAtGetsOutOfItsWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentDodgeTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ false);
	UDreamCityCrowdComponent* Crowd = Streets.Crowd;
	const FVector HalfSize(225.0, 90.0, 75.0);
	AActor* Mover = MoverIn(World.Get(), *Crowd, HalfSize);
	Mover->SetActorLocation(FVector(0.0, 0.0, -10000.0));
	Tick(World, Streets, 120);

	const int32 Slot = WalkerOnASidewalk(*Crowd);
	ADreamCityPerson* Person = Cast<ADreamCityPerson>(Crowd->GetPersonActor(Slot));
	if (!TestNotNull(TEXT("someone walking near the viewer"), Person))
	{
		return true;
	}
	// A car coming straight at them, along the way they walk, at 8 m/s from 15 m off.
	const FTransform Feet = Person->GetCrowdFeet();
	const FVector Towards = -Feet.GetUnitAxis(EAxis::X);
	const FVector Start = Feet.GetLocation() - Towards * 1500.0 + FVector(0.0, 0.0, HalfSize.Z);
	bool bDodged = false;
	bool bHit = false;
	for (int32 Round = 0; Round < 150; ++Round)
	{
		Mover->SetActorLocationAndRotation(Start + Towards * 800.0 * Frame * Round, Towards.Rotation());
		Tick(World, Streets, 1);
		bDodged |= Crowd->GetSim()->GetPeople()[Slot].bExternal && !Person->IsReacting();
		bHit |= Person->IsReacting();
	}
	TestTrue(TEXT("they get out of its way"), bDodged);
	TestFalse(TEXT("and are not hit"), bHit);
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentTuneTest, "DreamCity.Crowd.Component.HowPeopleWalkIsTunedWhileTheyWalk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentTuneTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ false);
	UDreamCityCrowdComponent* Crowd = Streets.Crowd;
	Tick(World, Streets, 30);
	const FDreamCityCrowdSim* Before = Crowd->GetSim();
	if (!TestNotNull(TEXT("the crowd is made"), Before) || !TestTrue(TEXT("and filled"), Crowd->NumPeople() > 5))
	{
		return true;
	}
	const int32 People = Crowd->NumPeople();
	const auto Change = [Crowd](const FName Property)
	{
		FPropertyChangedEvent Event(FindFProperty<FProperty>(UDreamCityCrowdComponent::StaticClass(), Property));
		Crowd->PostEditChangeProperty(Event);
	};

	// How people walk and choose their way is taken on at once: the same people walk on by it.
	Crowd->Gap = 80.0f;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Gap));
	Crowd->CrossingWeight = 0.0f;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, CrossingWeight));
	Crowd->DodgeFromSpeed = 600.0f;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, DodgeFromSpeed));
	const FDreamCityCrowdSim* After = Crowd->GetSim();
	TestTrue(TEXT("the same crowd"), After == Before && Crowd->NumPeople() == People);
	TestTrue(TEXT("walking by the new gap, crossing no road where there is another way"), After && FMath::IsNearlyEqual(After->GetSettings().Gap, 80.0)
		&& FMath::IsNearlyEqual(After->GetSettings().CrossingWeight, 0.0));

	// Who they are is not: changing their seed makes the crowd again.
	Crowd->Seed = 7;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityCrowdComponent, Seed));
	TestNull(TEXT("a new seed throws the crowd away, to be made again"), Crowd->GetSim());
	Tick(World, Streets, 2);
	TestTrue(TEXT("made again, keeping how they walk"), Crowd->GetSim() && FMath::IsNearlyEqual(Crowd->GetSim()->GetSettings().Gap, 80.0));
	return true;
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentReactionsTest, "DreamCity.Crowd.Component.SomeoneRunningTheReactionsBehaviourTakesAHitAsTheyWouldOfTheirOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentReactionsTest::RunTest(const FString& Parameters)
{
	UStateTree* Reactions = LoadObject<UStateTree>(nullptr, TEXT("/DreamCity/Behaviours/ST_PersonReactions.ST_PersonReactions"));
	if (!TestTrue(TEXT("the plugin's reactions behaviour is there, compiled"), Reactions && Reactions->IsReadyToRun()))
	{
		return true;
	}
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ false);
	UDreamCityCrowdComponent* Crowd = Streets.Crowd;
	Crowd->Behaviour.SetStateTree(Reactions);
	const FVector HalfSize(225.0, 90.0, 75.0);
	AActor* Mover = MoverIn(World.Get(), *Crowd, HalfSize);
	Mover->SetActorLocation(FVector(0.0, 0.0, -10000.0));
	Tick(World, Streets, 120);
	TestEqual(TEXT("everyone runs the behaviour"), Crowd->GetBrains()->Num(), Crowd->NumPeople());

	// Hit from the side at Speed, as of their own; the state they are in once their behaviour has had them react.
	const auto HitAt = [&](const double Speed, int32& OutSlot) -> EDreamCityPersonState
	{
		OutSlot = WalkerOnASidewalk(*Crowd);
		ADreamCityPerson* Person = Cast<ADreamCityPerson>(Crowd->GetPersonActor(OutSlot));
		if (!Person)
		{
			return EDreamCityPersonState::Walking;
		}
		const double Radius = Crowd->GetSim()->GetKinds()[0].Radius;
		const FVector Across = Person->GetCrowdFeet().GetUnitAxis(EAxis::Y);
		const FVector Feet = Person->GetCrowdFeet().GetLocation();
		// As the other: from the side in a straight line, on into them, a step of the crowd's seeing it touch.
		for (int32 Step = 0; Step < 4; ++Step)
		{
			const FVector Middle = Feet - Across * (HalfSize.X + Radius + (2 - Step) * Speed * Frame);
			Mover->SetActorLocationAndRotation(Middle + FVector(0.0, 0.0, HalfSize.Z), Across.Rotation());
			Tick(World, Streets, 1);
		}
		Mover->SetActorLocation(FVector(0.0, 0.0, -10000.0));
		// Held where they stand until their behaviour runs next, a step on.
		Tick(World, Streets, 4);
		return Person->GetState();
	};
	const auto BackWithin = [&](const int32 Slot, const double Seconds)
	{
		const uint32 Number = Crowd->GetSim()->GetPeople()[Slot].Number;
		for (int32 Round = 0; Round < Seconds * 60.0; ++Round)
		{
			Tick(World, Streets, 1);
			const FDreamCityPerson* Person = Crowd->GetSim()->GetPeople().IsAlive(Slot) ? &Crowd->GetSim()->GetPeople()[Slot] : nullptr;
			if (!Person || Person->Number != Number)
			{
				return false;
			}
			if (!Person->bExternal)
			{
				return true;
			}
		}
		return false;
	};
	int32 Slot = INDEX_NONE;
	TestEqual(TEXT("brushed at 2 m/s, they stagger"), HitAt(200.0, Slot), EDreamCityPersonState::Staggering);
	const FDreamCityBrain* Brain = Slot != INDEX_NONE ? Crowd->GetBrains()->Find(int32(Crowd->GetSim()->GetPeople()[Slot].Number)) : nullptr;
	TestTrue(TEXT("as their behaviour heard it"), Brain && Brain->Mind.Heard.Tag == DreamCity::Tags::PersonHitStagger);
	TestTrue(TEXT("and walk on"), Slot != INDEX_NONE && BackWithin(Slot, 6.0));
	TestEqual(TEXT("hit at 6 m/s, they are knocked down"), HitAt(600.0, Slot), EDreamCityPersonState::Down);
	TestTrue(TEXT("and get up, and walk on"), Slot != INDEX_NONE && BackWithin(Slot, 10.0));
	TestEqual(TEXT("nudged at 0.5 m/s, they walk on"), HitAt(50.0, Slot), EDreamCityPersonState::Walking);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentCarefulTest, "DreamCity.Crowd.Component.ACarefulPedestriansBehaviourIsAskedAtTheCrossingsAndKeepsTimeToSpare",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentCarefulTest::RunTest(const FString& Parameters)
{
	UStateTree* Careful = LoadObject<UStateTree>(nullptr, TEXT("/DreamCity/Behaviours/Examples/ST_CarefulPedestrian.ST_CarefulPedestrian"));
	if (!TestTrue(TEXT("the plugin's careful pedestrian is there, compiled"), Careful && Careful->IsReadyToRun()))
	{
		return true;
	}
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
	const TArray<FDreamCityWalkEdge>& Edges = Graphs.Walks->GetEdges();
	// Over three seeds: anyone let over at lights with less to spare than they want, summed -- none at all; how often they are
	// asked, cross and are let over at lights, the three together. Let over the road away from its crossings is no light's to
	// say: what gap they go into is the jaywalk tests' (DreamCity.Crowd.Sim).
	int32 Answered = 0;
	int32 Crossed = 0;
	int32 LetOver = 0;
	int32 Jaywalked = 0;
	int32 Short = 0;
	for (const int32 Seed : { 0, 1, 2 })
	{
		DreamCityTests::FPhysicsWorld World;
		const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ true);
		Streets.Crowd->bActors = false;
		Streets.Crowd->Seed = Seed;
		Streets.Traffic->Seed = Seed;
		Streets.Crowd->Behaviour.SetStateTree(Careful);
		Tick(World, Streets, 1);
		if (!TestTrue(TEXT("both are made"), Streets.Crowd->GetSim() && Streets.Traffic->GetSim()))
		{
			return true;
		}
		const FDreamCityCrowdSim& Sim = *Streets.Crowd->GetSim();
		const int32 CrossedWas = Crossed;
		const int32 LetOverWas = LetOver;
		const int32 JaywalkedWas = Jaywalked;
		const int32 ShortWas = Short;
		TSet<uint32> Cleared;
		for (int32 Round = 0; Round < 60 * 90; ++Round)
		{
			Tick(World, Streets, 1);
			TSet<uint32> Now;
			Sim.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				Crossed += Person.Previous.Edge != Person.Place.Edge && Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing ? 1 : 0;
				// What they are let over onto, as the crowd keeps the traffic off it for them.
				const int32 Onto = Sim.ClearedOnto(Person);
				if (Onto == INDEX_NONE)
				{
					return;
				}
				Now.Add(Person.Number);
				if (Cleared.Contains(Person.Number))
				{
					return;
				}
				if (Edges[Onto].Kind == EDreamCityWalkwayKind::Jaywalk)
				{
					++Jaywalked;
					return;
				}
				// Let over at lights as they were asked, a step ago at most: red for the road, with longer left than crossing
				// takes them and the 6 s they want to spare.
				const FDreamCityCrossing* Crossing = Graphs.Crossings->Find(Onto);
				EDreamCitySignal Signal = EDreamCitySignal::None;
				double For = 0.0;
				if (!Crossing || !Streets.Traffic->GetSim()->LightOf(Crossing->Node, Crossing->Road, Signal, For))
				{
					return;
				}
				++LetOver;
				const double Takes = Edges[Onto].Length / FMath::Max(Person.Pace * FMath::Max(Person.Orders.PaceFactor, 0.01) * Sim.GetSettings().CrossingHurry, 1.0);
				Short += Signal != EDreamCitySignal::Red || For < Takes + 6.0 - 0.1 ? 1 : 0;
			});
			Cleared = MoveTemp(Now);
		}
		int32 SeedAnswered = 0;
		Streets.Crowd->GetBrains()->ForEach([&](const FDreamCityBrain& Brain)
		{
			SeedAnswered += Brain.Mind.Asked == DreamCity::Tags::DecideCross && Brain.Mind.bAnswered ? 1 : 0;
		});
		Answered += SeedAnswered;
		AddInfo(FString::Printf(TEXT("seed %d: answered %d, crossed %d, let over at lights %d (short %d), over the road away from them %d"),
			Seed, SeedAnswered, Crossed - CrossedWas, LetOver - LetOverWas, Short - ShortWas, Jaywalked - JaywalkedWas));
	}
	TestTrue(TEXT("their behaviours are asked at the crossings, and answer"), Answered > 0);
	TestTrue(FString::Printf(TEXT("they cross: %d times, let over at lights %d times"), Crossed, LetOver), Crossed > 0 && LetOver > 0);
	TestEqual(TEXT("and never let over at lights with less to spare than they want"), Short, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdComponentStretchedBoundsTest, "DreamCity.Crowd.Component.AFarMeshWhoseBoundsAreStretchedStillStandsOnItsFeet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdComponentStretchedBoundsTest::RunTest(const FString& Parameters)
{
	// A far mesh's bounds stretched 175 cm every way, as a baked walk's are for its poses to be drawn wherever they reach: a
	// metre cube all the same, stood on its feet -- its middle half a metre up -- and taking half a metre's room.
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the engine's cube"), Cube))
	{
		return true;
	}
	const FVector WasPositive = Cube->GetPositiveBoundsExtension();
	const FVector WasNegative = Cube->GetNegativeBoundsExtension();
	ON_SCOPE_EXIT
	{
		Cube->SetPositiveBoundsExtension(WasPositive);
		Cube->SetNegativeBoundsExtension(WasNegative);
		Cube->CalculateExtendedBounds();
	};
	// Stretched as an asset loaded so is: its extended bounds worked out again, as they are as it loads.
	Cube->SetPositiveBoundsExtension(FVector(175.0));
	Cube->SetNegativeBoundsExtension(FVector(175.0));
	Cube->CalculateExtendedBounds();
	if (!TestEqual(TEXT("its bounds stretched"), Cube->GetBoundingBox().Min.Z, -225.0, 0.5))
	{
		return true;
	}
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	DreamCityTests::FPhysicsWorld World;
	const FStreets Streets = StreetsIn(World.Get(), *City, /*bTraffic*/ false);
	UDreamCityCrowdComponent* Crowd = Streets.Crowd;
	Crowd->bActors = false;
	FDreamCityPersonType Type;
	Type.Mesh = Cube;
	Crowd->People = { Type };
	Crowd->Restart();
	Tick(World, Streets, 60);
	const FDreamCityCrowdSim* Sim = Crowd->GetSim();
	if (!TestTrue(TEXT("the crowd is made, of the cube"), Sim && Sim->GetKinds().Num() == 1 && !Crowd->GetMeshes().IsEmpty()))
	{
		return true;
	}
	TestEqual(TEXT("taking half a metre's room"), Sim->GetKinds()[0].Radius, 50.0, 0.5);
	// Each drawn half a metre over where the crowd has its nearest person.
	UInstancedStaticMeshComponent* Mesh = Crowd->GetMeshes()[0];
	int32 Showing = 0;
	int32 Off = 0;
	for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
	{
		FTransform Instance;
		Mesh->GetInstanceTransform(Index, Instance, true);
		if (Instance.GetScale3D().X <= 0.001 * 2.0)
		{
			continue;
		}
		++Showing;
		double Nearest = TNumericLimits<double>::Max();
		double Ground = 0.0;
		Sim->GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson&)
		{
			const FVector At = Sim->TransformOf(Slot, 1.0).GetLocation();
			if (const double Distance = FVector::Dist2D(At, Instance.GetLocation()); Distance < Nearest)
			{
				Nearest = Distance;
				Ground = At.Z;
			}
		});
		Off += FMath::Abs(Instance.GetLocation().Z - (Ground + 50.0)) > 2.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("people drawn: %d"), Showing), Showing > 0);
	TestEqual(TEXT("each stood on its feet, not lifted by its stretched bounds"), Off, 0);
	return true;
}
}

#endif
