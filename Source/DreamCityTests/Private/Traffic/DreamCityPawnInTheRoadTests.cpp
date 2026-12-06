// Copyright DreamMoon. All Rights Reserved.

// A player's pawn in the road (Traffic.md, A player's car): the traffic stops behind it in its lane, or goes round it, and
// none drives through it; one standing in the row of parking beside the lane it goes by; one that collides with nothing --
// hidden, a spectator's, a camera's stand-in -- it drives through as if it were not there.

#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "GameFramework/DefaultPawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPawnInTheRoadTests
{
	constexpr float Frame = 1.0f / 30.0f;

	/** What the traffic did on the lane the pawn stands by the middle of, over forty seconds: whether one came up within 30 m
	 *  behind where it stands, and whether one drove along the lane through there. */
	struct FRun
	{
		bool bCameUp = false;
		bool bWentPast = false;
	};

	FRun Run(FAutomationTestBase& Test, UDreamCityData& City, const bool bCollides, const bool bInTheRow = false)
	{
		FRun Out;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		AActor* Holder = World->SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		// No bodies: no physics scene steps here -- not even of those a player stands beside.
		Traffic->PhysicsRadius = 0.0f;
		Traffic->MaxBodies = 0;
		Traffic->SideReach = 0.0f;
		Traffic->MaxVehicles = 30;
		Traffic->Density = 60.0f;
		Traffic->SpawnRadius = 15000.0f;
		Traffic->MinSpawnDistance = 2000.0f;
		Traffic->TripShare = 0.0f;
		Traffic->EmergencyEvery = 0.0f;
		Traffic->ParkedShare = 0.0f;
		Traffic->bLifeParking = false;
		FDreamCityVehicleType Car;
		Car.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Traffic->Vehicles = { Car };
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(0.0, 0.0, 1000.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = 0.0;
		Traffic->SetViewers({ Viewer });
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
		const FDreamCityVehicleSim* Sim = Traffic->GetSim();
		if (!Test.TestNotNull(TEXT("the traffic is made"), Sim))
		{
			return Out;
		}
		// The avenue's eastbound lane by the kerb, west of the junction; the pawn in its middle, a player's.
		const FDreamCityLaneGraph& Graph = Sim->GetGraph();
		int32 Lane = INDEX_NONE;
		for (int32 Track = 0; Track < Graph.NumLanes() && Lane == INDEX_NONE; ++Track)
		{
			FVector Way;
			const FVector Middle = Graph.PointAt(Track, Graph.GetTrack(Track).Length * 0.5, &Way);
			Lane = Way.X > 0.9 && Middle.X < -2000.0 && Graph.GetTrack(Track).Right == INDEX_NONE ? Track : INDEX_NONE;
		}
		if (!Test.TestTrue(TEXT("the avenue's lane by the kerb"), Lane != INDEX_NONE))
		{
			return Out;
		}
		const double Middle = Graph.GetTrack(Lane).Length * 0.5;
		// In the lane; or in the row of parking beside it, at the spot nearest its middle.
		FVector Where = Graph.PointAt(Lane, Middle);
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Spot = 0; Spot < City.Traffic.Parking.Num() && bInTheRow; ++Spot)
		{
			if (Traffic->GetSpotLane(Spot) == Lane && FMath::Abs(Traffic->GetSpotAlong(Spot) - Middle) < Nearest)
			{
				Nearest = FMath::Abs(Traffic->GetSpotAlong(Spot) - Middle);
				Where = City.Traffic.Parking[Spot].Location;
			}
		}
		// A world not begun play: the player's controller told it is one, and that it is local.
		APawn* Pawn = World->SpawnActor<ADefaultPawn>(Where + FVector(0.0, 0.0, 90.0), FRotator::ZeroRotator);
		APlayerController* Player = World->SpawnActor<APlayerController>();
		if (!Test.TestTrue(TEXT("a player's pawn"), Pawn && Player))
		{
			return Out;
		}
		World->AddController(Player);
		Player->SetAsLocalPlayerController();
		Player->Possess(Pawn);
		Pawn->SetActorEnableCollision(bCollides);
		// Driven through where it stands: on the lane one step short of it and the next past it, never off the lane between --
		// not gone round it in the lane beside.
		TMap<uint32, double> WasAt;
		for (int32 Round = 0; Round < 30 * 40; ++Round)
		{
			Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			TMap<uint32, double> Now;
			Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
			{
				if (Vehicle.Place.Track != Lane)
				{
					return;
				}
				Now.Add(Vehicle.Number, Vehicle.Place.Distance);
				Out.bCameUp |= Vehicle.Place.Distance < Middle && Vehicle.Place.Distance > Middle - 3000.0;
				if (const double* Was = WasAt.Find(Vehicle.Number))
				{
					Out.bWentPast |= *Was < Middle && Vehicle.Place.Distance >= Middle;
				}
			});
			WasAt = MoveTemp(Now);
		}
		return Out;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPawnInTheRoadTest, "DreamCity.Traffic.Near.APlayersPawnInTheRoadStopsTheTrafficOneCollidingWithNothingDoesNot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPawnInTheRoadTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	const FRun Solid = Run(*this, *City, true);
	const FRun Ghost = Run(*this, *City, false);
	const FRun Beside = Run(*this, *City, true, true);
	TestTrue(TEXT("traffic comes up behind a pawn that collides"), Solid.bCameUp);
	TestFalse(TEXT("and none drives through it"), Solid.bWentPast);
	TestTrue(TEXT("one that collides with nothing the traffic drives through"), Ghost.bWentPast);
	TestTrue(TEXT("one standing in the row of parking beside the lane the traffic drives by"), Beside.bWentPast);
	return true;
}
}

#endif
