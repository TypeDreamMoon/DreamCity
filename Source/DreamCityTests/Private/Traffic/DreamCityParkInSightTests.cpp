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

	/** Traffic on the avenue, a few vehicles -- none, with a Density of 0 -- seen from over its middle: a player near every
	 *  spot. */
	UDreamCityTrafficComponent* TrafficIn(UWorld& World, UDreamCityData& City, const float Density = 20.0f)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		Traffic->bActors = false;
		Traffic->MaxVehicles = 8;
		Traffic->Density = Density;
		Traffic->TripShare = 0.0f;
		Traffic->EmergencyEvery = 0.0f;
		Traffic->ParkedShare = 0.5f;
		Traffic->bLifeParking = false;
		FDreamCityVehicleType Car;
		Car.Mesh = DreamCityTests::MakeCarMesh();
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
	TestEqual(TEXT("as long as a car"), Sim->GetKinds()[0].Length, 500.0);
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
	for (int32 Round = 0; Round < 30 * 10 && !Traffic->IsSliding(Spot); ++Round)
	{
		Tick(*Traffic, 1);
	}
	TestTrue(TEXT("it slides out once its lane has room"), Traffic->IsSliding(Spot));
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeaveIntoTrafficTest, "DreamCity.Life.Traffic.ACarLeavingASpotByABusyLaneWaitsForRoomAndTheLaneStopsForIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeaveIntoTrafficTest::RunTest(const FString& Parameters)
{
	// A parked car told to leave as one comes up its lane at 40 km/h 12 m behind where it comes out -- too near to stop gently
	// -- and another 55 m behind: it goes out only once the first has gone by, before the second, who would be there before
	// it is out and stops for it; nobody in the lane drives into where it comes out while it slides, and it is back in the
	// lane in the end.
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	UDreamCityTrafficComponent* Traffic = TrafficIn(*World, *City, 0.0f);
	Traffic->SlideTime = 5.0f;
	Tick(*Traffic, 60);
	FDreamCityVehicleSim* Sim = const_cast<FDreamCityVehicleSim*>(Traffic->GetSim());
	if (!TestNotNull(TEXT("the traffic is made"), Sim))
	{
		return true;
	}
	const double Half = Sim->GetKinds()[0].Length * 0.5;
	// A parked car by a lane, far enough along it for the two to come up behind, and far enough before its line that none waits
	// at it beside the car, with nobody near on the lane.
	int32 Spot = INDEX_NONE;
	for (int32 Each = 0; Each < City->Traffic.Parking.Num() && Spot == INDEX_NONE; ++Each)
	{
		const int32 Lane = Traffic->GetSpotLane(Each);
		const double At = Traffic->GetSpotAlong(Each);
		bool bClear = true;
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle) { bClear &= Vehicle.Place.Track != Lane || FMath::Abs(Vehicle.Place.Distance - At) > 8000.0; });
		Spot = Lane != INDEX_NONE && At > 7000.0 && At < Sim->GetGraph().GetTrack(Lane).Length - 6000.0 && Traffic->IsParked(Each) && !Traffic->IsSliding(Each) && bClear ? Each : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a parked car by a clear stretch of lane"), Spot != INDEX_NONE))
	{
		return true;
	}
	const int32 Lane = Traffic->GetSpotLane(Spot);
	const double Middle = Traffic->GetSpotAlong(Spot);
	FDreamCityVehicleOrders Keep;
	Keep.ChangeLanes = -1;
	const FDreamCityAgentHandle First = Sim->Add(Lane, Middle - Half - 1200.0, 1100.0, 0);
	Sim->SetOrders(First, Keep);
	const FDreamCityAgentHandle Second = Sim->Add(Lane, Middle - Half - 5500.0, 1100.0, 0);
	Sim->SetOrders(Second, Keep);
	// A step, for the two to be among those in its lane.
	Tick(*Traffic, 1);
	TestTrue(TEXT("told to leave"), Traffic->LeaveSpot(Spot));
	bool bSlid = false;
	bool bFirstBy = false;
	bool bBeforeSecond = false;
	bool bIntoIt = false;
	bool bBack = false;
	TSet<uint32> Known;
	Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle) { Known.Add(Vehicle.Number); });
	uint32 Out = 0;
	for (int32 Round = 0; Round < 30 * 60 && !bBack; ++Round)
	{
		Tick(*Traffic, 1);
		const bool bSliding = Traffic->IsSliding(Spot);
		if (bSliding && !bSlid)
		{
			const FDreamCityVehicle* Was = Sim->GetVehicles().Find(First);
			bFirstBy = !Was || Was->Place.Track != Lane || Was->Place.Distance - 2.0 * Half > Middle + Half;
			const FDreamCityVehicle* Comes = Sim->GetVehicles().Find(Second);
			bBeforeSecond = Comes && Comes->Place.Track == Lane && Comes->Place.Distance < Middle - Half;
		}
		bSlid |= bSliding;
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const bool bOver = Vehicle.Place.Track == Lane && Vehicle.Place.Distance > Middle - Half && Vehicle.Place.Distance - Sim->GetKinds()[Vehicle.Kind].Length < Middle + Half;
			bIntoIt |= bSliding && bOver;
			// The car come out: new, beside its spot, waiting to go back in.
			if (bSlid && !bSliding && Out == 0 && !Known.Contains(Vehicle.Number) && bOver && Vehicle.PullStage == EDreamCityPullStage::Merging)
			{
				Out = Vehicle.Number;
			}
			bBack |= Out != 0 && Vehicle.Number == Out && Vehicle.PullStage == EDreamCityPullStage::None;
			Known.Add(Vehicle.Number);
		});
	}
	TestTrue(TEXT("it slides out"), bSlid);
	TestTrue(TEXT("only once the first has gone by"), bFirstBy);
	TestTrue(TEXT("and before the second"), bBeforeSecond);
	TestFalse(TEXT("nobody in its lane drives into where it comes out while it slides"), bIntoIt);
	TestTrue(TEXT("and it is back in its lane"), bBack);
	return true;
}
}

#endif
