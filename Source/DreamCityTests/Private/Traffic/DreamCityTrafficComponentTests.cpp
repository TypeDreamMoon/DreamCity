// Copyright DreamMoon. All Rights Reserved.

// The traffic in a world: a city's traffic component fills its lanes round the players at once and draws every vehicle with an
// instance standing on its lane, the way it drives; vehicles that go hand their instances on; a city baked again makes its
// traffic again; roads of a higher class are driven faster; and nobody pulls over by an unbroken yellow line but one sent
// there.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityRoadSurface.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrafficComponentTests
{
	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}
}

namespace DreamCityTrafficComponentTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficComponentDrawTest, "DreamCity.Traffic.Component.EveryVehicleIsDrawnOnItsLaneTheWayItDrives",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficComponentDrawTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	if (!TestTrue(TEXT("the grid is baked with its lanes"), City->Traffic.Lanes.Num() > 0))
	{
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = City.Get();
	// Every vehicle drawn: none an actor.
	Traffic->bActors = false;
	Traffic->MaxVehicles = 40;
	Traffic->Density = 30.0f;
	Traffic->SpawnRadius = 15000.0f;
	Traffic->MinSpawnDistance = 3000.0f;
	Traffic->DespawnRadius = 18000.0f;
	Traffic->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();

	for (int32 Frame = 0; Frame < 120; ++Frame)
	{
		Traffic->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	const FDreamCityVehicleSim* Sim = Traffic->GetSim();
	if (!TestNotNull(TEXT("the traffic is made"), Sim) || !TestTrue(TEXT("and filled round the player at once"), Traffic->NumVehicles() > 10))
	{
		return true;
	}
	if (!TestEqual(TEXT("with no vehicles named, one kind: a box"), Traffic->GetMeshes().Num(), 1))
	{
		return true;
	}
	UInstancedStaticMeshComponent* Mesh = Traffic->GetMeshes()[0];
	TestTrue(TEXT("an instance for every vehicle"), Mesh->GetInstanceCount() >= Traffic->NumVehicles());

	// Every vehicle's instance stands on a lane, the way it drives, and nothing is left showing where no vehicle is.
	int32 OnLane = 0;
	int32 Facing = 0;
	int32 Showing = 0;
	for (int32 Index = 0; Index < Mesh->GetInstanceCount(); ++Index)
	{
		FTransform Instance;
		Mesh->GetInstanceTransform(Index, Instance, /*bWorldSpace*/ true);
		if (Instance.GetScale3D().X < 0.01)
		{
			continue;
		}
		++Showing;
		// The box stands on the road, its middle half its height up.
		const FVector Ground = Instance.GetLocation() - FVector(0.0, 0.0, 75.0);
		const FDreamCityTrackPoint Found = Sim->GetGraph().FindNearest(Ground, 300.0, false);
		if (Found.IsValid())
		{
			++OnLane;
			FVector Along;
			Sim->GetGraph().PointAt(Found.Track, Found.Distance, &Along);
			Facing += FVector::DotProduct(Instance.GetRotation().GetForwardVector(), Along) > 0.7 ? 1 : 0;
		}
	}
	TestEqual(TEXT("as many showing as there are vehicles"), Showing, Traffic->NumVehicles());
	TestEqual(TEXT("each on a lane or a way through a junction"), OnLane, Showing);
	TestTrue(FString::Printf(TEXT("and facing the way it runs: %d of %d"), Facing, Showing), Facing >= Showing * 9 / 10);

	// A city baked again makes its traffic again.
	const int32 Before = Traffic->GetTimesMade();
	++City->Revision;
	Traffic->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("a new bake makes the traffic again"), Traffic->GetTimesMade() == Before + 1 && Traffic->NumVehicles() > 10);
	TestEqual(TEXT("drawn with as many kinds as before"), Traffic->GetMeshes().Num(), 1);

	Traffic->DestroyComponent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficComponentLimitTest, "DreamCity.Traffic.Component.RoadsOfAHigherClassAreDrivenFaster",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficComponentLimitTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	// The grid's streets and its one-way street are classes of their own: give the one-way street a higher rank.
	FDreamCityBakedRoadClass* Street = City->RoadClasses.FindByPredicate([](const FDreamCityBakedRoadClass& Class) { return Class.Name == TEXT("Street"); });
	FDreamCityBakedRoadClass* Oneway = City->RoadClasses.FindByPredicate([](const FDreamCityBakedRoadClass& Class) { return Class.Name == TEXT("Oneway"); });
	if (!TestTrue(TEXT("the asset keeps its classes"), Street && Oneway))
	{
		return true;
	}
	Street->Rank = 1;
	Oneway->Rank = 4;

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = City.Get();
	Traffic->MaxVehicles = 30;
	Traffic->Density = 20.0f;
	Traffic->SpawnRadius = 15000.0f;
	Traffic->MinSpawnDistance = 3000.0f;
	Traffic->DespawnRadius = 18000.0f;
	Traffic->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();

	// The fastest each kind of road sees over a minute.
	double StreetTop = 0.0;
	double OnewayTop = 0.0;
	for (int32 Frame = 0; Frame < 1800; ++Frame)
	{
		Traffic->TickComponent(1.0f / 30.0f, LEVELTICK_All, nullptr);
		const FDreamCityVehicleSim* Sim = Traffic->GetSim();
		if (!Sim)
		{
			continue;
		}
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const FDreamCityTrack& Track = Sim->GetGraph().GetTrack(Vehicle.Place.Track);
			if (Track.IsLane())
			{
				const int32 SubEdge = City->Network.FindSubEdge(City->Traffic.Lanes[Track.Lane].SubEdge);
				const bool bOneway = SubEdge != INDEX_NONE && City->Network.SubEdges[SubEdge].Class == TEXT("Oneway");
				(bOneway ? OnewayTop : StreetTop) = FMath::Max(bOneway ? OnewayTop : StreetTop, Vehicle.Speed);
			}
		});
	}
	TestTrue(FString::Printf(TEXT("the street is driven at about its 30 km/h: %.1f"), StreetTop * 0.036), StreetTop * 0.036 < 36.0 && StreetTop * 0.036 > 20.0);
	TestTrue(FString::Printf(TEXT("the one-way street of rank 4 faster, up to 60 km/h: %.1f"), OnewayTop * 0.036), OnewayTop > StreetTop * 1.3);
	Traffic->DestroyComponent();
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficComponentNoParkingTest, "DreamCity.Traffic.Component.NobodyPullsOverByAnUnbrokenYellowLineButOneSentThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficComponentNoParkingTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	// The grid's streets with an unbroken yellow line by their kerbs, its one-way street with a broken one.
	FDreamCityBakedRoadClass* Street = City->RoadClasses.FindByPredicate([](const FDreamCityBakedRoadClass& Class) { return Class.Name == TEXT("Street"); });
	FDreamCityBakedRoadClass* Oneway = City->RoadClasses.FindByPredicate([](const FDreamCityBakedRoadClass& Class) { return Class.Name == TEXT("Oneway"); });
	if (!TestTrue(TEXT("the asset keeps its classes"), Street && Oneway))
	{
		return true;
	}
	Street->NoParking = uint8(EDreamCityNoParking::Solid);
	Oneway->NoParking = uint8(EDreamCityNoParking::Dashed);

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = City.Get();
	Traffic->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	Traffic->TickComponent(1.0f / 30.0f, LEVELTICK_All, nullptr);
	const FDreamCityVehicleSim* Sim = Traffic->GetSim();
	if (!TestNotNull(TEXT("the traffic is made"), Sim))
	{
		Traffic->DestroyComponent();
		return true;
	}
	// On each lane long enough, a place to stand halfway along it, for a car 4.5 m long.
	int32 StreetLanes = 0, StreetPlaces = 0, StreetSent = 0, OnewayLanes = 0, OnewayPlaces = 0;
	for (int32 Track = 0; Track < Sim->GetGraph().NumLanes(); ++Track)
	{
		const FDreamCityTrack& Lane = Sim->GetGraph().GetTrack(Track);
		const int32 SubEdge = City->Network.FindSubEdge(City->Traffic.Lanes[Track].SubEdge);
		if (SubEdge == INDEX_NONE || Lane.Length < 3000.0)
		{
			continue;
		}
		const bool bOneway = City->Network.SubEdges[SubEdge].Class == TEXT("Oneway");
		double At = 0.0;
		const bool bPlace = Sim->FindStoppingPlace(Track, Lane.Length * 0.5, 450.0, Lane.Length, At);
		const bool bSent = Sim->FindStoppingPlace(Track, Lane.Length * 0.5, 450.0, Lane.Length, At, /*bWhereItMust*/ true);
		(bOneway ? OnewayLanes : StreetLanes) += 1;
		(bOneway ? OnewayPlaces : StreetPlaces) += bPlace ? 1 : 0;
		StreetSent += !bOneway && bSent ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("by the streets' unbroken line nobody pulls over: %d places on %d lanes"), StreetPlaces, StreetLanes), StreetLanes > 0 && StreetPlaces == 0);
	TestTrue(FString::Printf(TEXT("but one sent there stands there: on %d of them"), StreetSent), StreetSent > 0);
	TestTrue(FString::Printf(TEXT("by the one-way street's broken line people stop: %d places on %d lanes"), OnewayPlaces, OnewayLanes), OnewayLanes > 0 && OnewayPlaces > 0);
	Traffic->DestroyComponent();
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrafficComponentTuneTest, "DreamCity.Traffic.Component.HowItDrivesIsTunedWhileItRuns",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrafficComponentTuneTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = City.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 30;
	Traffic->Density = 20.0f;
	Traffic->SpawnRadius = 15000.0f;
	Traffic->MinSpawnDistance = 3000.0f;
	Traffic->DespawnRadius = 18000.0f;
	Traffic->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	for (int32 Frame = 0; Frame < 30; ++Frame)
	{
		Traffic->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	if (!TestNotNull(TEXT("the traffic is made"), Traffic->GetSim()) || !TestTrue(TEXT("and filled"), Traffic->NumVehicles() > 5))
	{
		return true;
	}
	const int32 Made = Traffic->GetTimesMade();
	const auto Change = [Traffic](const FName Property)
	{
		FPropertyChangedEvent Event(FindFProperty<FProperty>(UDreamCityTrafficComponent::StaticClass(), Property));
		Traffic->PostEditChangeProperty(Event);
	};

	// How its vehicles drive and change lanes, and how many there are, is taken on at once: the same traffic drives on by it.
	Traffic->Headway = 2.5f;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, Headway));
	Traffic->bChangeLanes = false;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, bChangeLanes));
	Traffic->Density = 25.0f;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, Density));
	Traffic->Green = 30.0f;
	Traffic->MaxBraking = 100.0f;
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, MaxBraking));
	const FDreamCityVehicleSim* Sim = Traffic->GetSim();
	if (!TestNotNull(TEXT("still running after the changes"), Sim))
	{
		return true;
	}
	const FDreamCityTrafficSettings& Now = Sim->GetSettings();
	TestTrue(TEXT("driving by the new headway and density, changing lanes no more"), FMath::IsNearlyEqual(Now.Headway, 2.5) && FMath::IsNearlyEqual(Now.Density, 25.0) && !Now.bChangeLanes);
	TestTrue(TEXT("braking at most no less than it means to"), Now.MaxBraking >= Now.ComfortableBraking);
	TestTrue(TEXT("its lights as it was made with"), FMath::IsNearlyEqual(Now.Green, 15.0));
	Traffic->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("and not made again"), Traffic->GetTimesMade(), Made);

	// The lights' times are the junctions' from when the traffic was made: changing them makes it again.
	Change(GET_MEMBER_NAME_CHECKED(UDreamCityTrafficComponent, Green));
	Traffic->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("made again for its lights"), Traffic->GetTimesMade(), Made + 1);
	TestTrue(TEXT("and runs them as they now are, keeping the rest"), Traffic->GetSim() && FMath::IsNearlyEqual(Traffic->GetSim()->GetSettings().Green, 30.0)
		&& FMath::IsNearlyEqual(Traffic->GetSim()->GetSettings().Headway, 2.5));
	Traffic->DestroyComponent();
	return true;
}
#endif
}

#endif
