// Copyright DreamMoon. All Rights Reserved.

// Parking where a player sees it (Traffic.md, Parking): a vehicle sent to park in a spot by its lane signals to the kerb, pulls
// over beside it and slides in, a parked car from then on and gone from the road; a car leaving a spot slides out beside its
// lane, signalling away from the kerb, and is on the road again, going back into its lane once there is room.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityParkInSightTests
{
	constexpr float Frame = 1.0f / 30.0f;
	namespace Bit = DreamCity::Traffic::VehicleFlags;

	/** Traffic on the avenue, a few vehicles, seen from over its middle -- a player near every spot. */
	UDreamCityTrafficComponent* TrafficIn(UWorld& World, UDreamCityData& City)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		Traffic->bActors = false;
		Traffic->MaxVehicles = 8;
		Traffic->Density = 20.0f;
		Traffic->TripShare = 0.0f;
		Traffic->EmergencyEvery = 0.0f;
		Traffic->ParkedShare = 0.5f;
		Traffic->bLifeParking = false;
		FDreamCityVehicleType Car;
		Car.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Traffic->Vehicles = { Car };
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(0.0, 0.0, 2000.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(80.0);
		Traffic->SetViewers({ Viewer });
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		return Traffic;
	}

	void Tick(UDreamCityTrafficComponent& Traffic, const int32 Frames)
	{
		for (int32 Index = 0; Index < Frames; ++Index)
		{
			Traffic.TickComponent(Frame, LEVELTICK_All, nullptr);
		}
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityParkInSightTest, "DreamCity.Life.Traffic.AVehicleParksAndLeavesWhereAPlayerSeesItSlidingInAndOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityParkInSightTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	UDreamCityTrafficComponent* Traffic = TrafficIn(*World, *City);
	Tick(*Traffic, 60);
	const FDreamCityVehicleSim* Sim = Traffic->GetSim();
	if (!TestNotNull(TEXT("the traffic is made"), Sim) || !TestTrue(TEXT("the avenue's spots"), City->Traffic.Parking.Num() > 4))
	{
		return true;
	}
	int32 ByLanes = 0;
	for (int32 Spot = 0; Spot < City->Traffic.Parking.Num(); ++Spot)
	{
		ByLanes += Traffic->GetSpotLane(Spot) != INDEX_NONE ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("its spots by their lanes: %d of %d"), ByLanes, City->Traffic.Parking.Num()), ByLanes * 10 >= City->Traffic.Parking.Num() * 9);

	// A vehicle with a free spot by its lane well ahead of it: sent to park there.
	int32 Number = INDEX_NONE;
	int32 Spot = INDEX_NONE;
	for (int32 Round = 0; Round < 30 * 30 && Number == INDEX_NONE; ++Round)
	{
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			for (int32 Each = 0; Each < City->Traffic.Parking.Num() && Number == INDEX_NONE; ++Each)
			{
				const double Ahead = Traffic->GetSpotAlong(Each) - Vehicle.Place.Distance;
				if (Traffic->GetSpotLane(Each) == Vehicle.Place.Track && !Traffic->IsParked(Each) && Ahead > 4000.0 && Ahead < 9000.0)
				{
					Number = int32(Vehicle.Number);
					Spot = Each;
				}
			}
		});
		if (Number == INDEX_NONE)
		{
			Tick(*Traffic, 1);
		}
	}
	if (!TestTrue(TEXT("a vehicle with a free spot ahead by its lane"), Number != INDEX_NONE))
	{
		return true;
	}
	TestTrue(TEXT("sent to park there"), Traffic->ParkVehicle(Number, Traffic->ParkedFrameOf(Spot).GetLocation()));
	const uint16 ToKerb = Sim->GetSettings().bKeepRight ? Bit::TurnRight : Bit::TurnLeft;
	const uint16 FromKerb = Sim->GetSettings().bKeepRight ? Bit::TurnLeft : Bit::TurnRight;
	bool bSignalledIn = false;
	bool bSlid = false;
	bool bGone = false;
	for (int32 Round = 0; Round < 30 * 60 && !(bGone && !Traffic->IsSliding(Spot)); ++Round)
	{
		Tick(*Traffic, 1);
		const FDreamCityVehicle* Vehicle = nullptr;
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each) { Vehicle = int32(Each.Number) == Number ? &Each : Vehicle; });
		bSignalledIn |= Vehicle && (Vehicle->Lamps & ToKerb) != 0 && Vehicle->PullStage == EDreamCityPullStage::Pulling;
		bSlid |= Traffic->IsSliding(Spot);
		bGone = !Vehicle;
	}
	TestTrue(TEXT("it signals to the kerb as it pulls in"), bSignalledIn);
	TestTrue(TEXT("it slides into the spot"), bSlid);
	TestTrue(TEXT("and is gone from the road"), bGone);
	TestTrue(TEXT("a car parked in the spot"), Traffic->IsParked(Spot) && !Traffic->IsSliding(Spot));
	TestTrue(TEXT("standing where the spot is"), FVector::Dist2D(Traffic->ParkedFrameOf(Spot).GetLocation(), City->Traffic.Parking[Spot].Location) < 1.0);

	// The same car leaves: slides out, signalling away from the kerb, and is on the road, back into its lane once it may.
	const int32 Made = Sim->GetVehicles().Num();
	TestTrue(TEXT("told to leave"), Traffic->LeaveSpot(Spot));
	TestTrue(TEXT("it slides out"), Traffic->IsSliding(Spot));
	Tick(*Traffic, FMath::CeilToInt32(Traffic->SlideTime * 30.0f) + 2);
	TestFalse(TEXT("slid out, the spot stands empty"), Traffic->IsParked(Spot) || Traffic->IsSliding(Spot));
	const FDreamCityVehicle* Out = nullptr;
	Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each)
	{
		if (Each.Place.Track == Traffic->GetSpotLane(Spot) && FMath::Abs(Each.Place.Distance - Traffic->GetSpotAlong(Spot)) < 600.0 && Each.PullStage == EDreamCityPullStage::Merging)
		{
			Out = &Each;
		}
	});
	if (TestNotNull(FString::Printf(TEXT("on the road beside its spot, about to go back into its lane (%d vehicles, %d before)"), Sim->GetVehicles().Num(), Made), Out))
	{
		TestTrue(TEXT("signalling away from the kerb"), (Out->Lamps & FromKerb) != 0);
		const uint32 OutNumber = Out->Number;
		bool bBack = false;
		for (int32 Round = 0; Round < 30 * 30 && !bBack; ++Round)
		{
			Tick(*Traffic, 1);
			const FDreamCityVehicle* Vehicle = nullptr;
			Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Each) { Vehicle = Each.Number == OutNumber ? &Each : Vehicle; });
			bBack = Vehicle && Vehicle->PullStage == EDreamCityPullStage::None && FMath::Abs(Vehicle->Side) < 5.0;
		}
		TestTrue(TEXT("back in its lane"), bBack);
	}
	return true;
}
}

#endif
