// Copyright DreamMoon. All Rights Reserved.

// A player's pawn in the road (Traffic.md, A player's car): the traffic stops behind it in its lane, or goes round it, and
// none drives through it; one that collides with nothing -- hidden, a spectator's, a camera's stand-in -- it drives through
// as if it were not there.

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

	/** What the traffic did on the lane the pawn stands in the middle of, over forty seconds: whether one came up within 30 m
	 *  behind it, and whether one went along the lane past where it stands. */
	struct FRun
	{
		bool bCameUp = false;
		bool bWentPast = false;
	};

	FRun Run(FAutomationTestBase& Test, UDreamCityData& City, const bool bCollides)
	{
		FRun Out;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		AActor* Holder = World->SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		Traffic->PhysicsRadius = 0.0f;
		Traffic->MaxBodies = 0;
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
		// A world not begun play: the player's controller told it is one, and that it is local.
		APawn* Pawn = World->SpawnActor<ADefaultPawn>(Graph.PointAt(Lane, Middle) + FVector(0.0, 0.0, 90.0), FRotator::ZeroRotator);
		APlayerController* Player = World->SpawnActor<APlayerController>();
		if (!Test.TestTrue(TEXT("a player's pawn"), Pawn && Player))
		{
			return Out;
		}
		World->AddController(Player);
		Player->SetAsLocalPlayerController();
		Player->Possess(Pawn);
		Pawn->SetActorEnableCollision(bCollides);
		TMap<uint32, FVector2D> Along;
		for (int32 Round = 0; Round < 30 * 40; ++Round)
		{
			Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
			{
				if (Vehicle.Place.Track != Lane)
				{
					return;
				}
				FVector2D& Span = Along.FindOrAdd(Vehicle.Number, FVector2D(Vehicle.Place.Distance, Vehicle.Place.Distance));
				Span.X = FMath::Min(Span.X, Vehicle.Place.Distance);
				Span.Y = FMath::Max(Span.Y, Vehicle.Place.Distance);
				Out.bCameUp |= Vehicle.Place.Distance < Middle && Vehicle.Place.Distance > Middle - 3000.0;
			});
		}
		for (const TPair<uint32, FVector2D>& Span : Along)
		{
			Out.bWentPast |= Span.Value.X < Middle - 1000.0 && Span.Value.Y > Middle + 1000.0;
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
	TestTrue(TEXT("traffic comes up behind a pawn that collides"), Solid.bCameUp);
	TestFalse(TEXT("and none goes along the lane past it"), Solid.bWentPast);
	TestTrue(TEXT("one that collides with nothing the traffic goes past along the lane"), Ghost.bWentPast);
	return true;
}
}

#endif
