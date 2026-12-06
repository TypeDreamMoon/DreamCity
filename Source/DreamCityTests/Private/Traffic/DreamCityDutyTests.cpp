// Copyright DreamMoon. All Rights Reserved.

// Vehicles on duty (Traffic.md, Duties): told to, a vehicle shows its hazard lights and its extra lamps, keeps to the lane by
// the kerb and goes no faster than it is told; one with the way is known to be coming to a crossing until it has gone by. And
// as the library's behaviours drive them: an emergency vehicle sent somewhere goes there with its siren on, pulls over and
// stands as long as it was sent for, its siren off, and goes; a delivery van stands at the door of an open shop, its hazard
// lights on, and none goes to a shop shut for the night; a street sweeper keeps to the kerb's lane, slowly, sweeping lane after
// lane; a patrol keeps round its zone, as many as its type says; and the turn rules that keep within a district or to the
// main roads keep to them in a town that has both.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCity.h"
#include "DreamCityCrossings.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLife.h"
#include "DreamCityProject.h"
#include "DreamCityRandom.h"
#include "DreamCityTraffic.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleBehaviour.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDutyTests
{
	constexpr double Step = 1.0 / 30.0;
	constexpr float Frame = 1.0f / 30.0f;
	namespace Bit = DreamCity::Traffic::VehicleFlags;

	/** A town of an avenue west to east, Priority 3, and two streets across it, Priority 1: its lots shops, but east of the
	 *  eastern street, the district Restricted. */
	const TCHAR* const DutyTown = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Duties(Seed = 21)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Avenue);
        West = line((-100m, -160m), (-100m, 160m), Class = Street);
        East = line((100m, -160m), (100m, 160m), Class = Street);
        class Avenue { Width = 18m; Sidewalk = 3m; Lanes = (2, 2); Crossing = 3m; Priority = 3; }
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; Priority = 1; }
    }

    district Restricted {
        Where = block.x > 100m;
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
    district Market {
        Where = else;
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Height = 9m .. 15m;
        Grammar = Box;
        Use = Shop;
        Shops = Cafe;
    }
}
)DCT");

	FDreamCityTrafficSettings SimSettings()
	{
		FDreamCityTrafficSettings Out;
		Out.MaxVehicles = 10;
		Out.Density = 0.0;
		Out.SpawnRadius = 15000.0;
		Out.MinSpawnDistance = 3000.0;
		Out.DespawnRadius = 60000.0;
		Out.ViewDistance = 60000.0;
		return Out;
	}

	/** The avenue's eastbound lanes west of the junction: by the kerb, and the one beside it. */
	void EastboundLanes(const FDreamCityLaneGraph& Graph, int32& OutKerb, int32& OutInner)
	{
		OutKerb = INDEX_NONE;
		OutInner = INDEX_NONE;
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			const FDreamCityTrack& Lane = Graph.GetTrack(Track);
			FVector Along;
			const FVector Middle = Graph.PointAt(Track, Lane.Length * 0.5, &Along);
			if (Along.X > 0.9 && Middle.X < -2000.0)
			{
				(Lane.Right == INDEX_NONE ? OutKerb : OutInner) = Track;
			}
		}
	}

	const FDreamCityViewer& Viewer()
	{
		static const FDreamCityViewer Made = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
		return Made;
	}

	/** A world with a traffic in Data: no actors, seen from where Viewer stands -- seeing nothing, so that vehicles come and go
	 *  anywhere -- of Types. */
	struct FTown
	{
		UWorld* World = nullptr;
		UDreamCityTrafficComponent* Traffic = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;

		FTown(UDreamCityData& Data, TArray<FDreamCityVehicleType> Types, const int32 MaxVehicles, const float Hour)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			AActor* Holder = World->SpawnActor<AActor>();
			Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
			Traffic->City = &Data;
			Traffic->bActors = false;
			Traffic->Vehicles = MoveTemp(Types);
			Traffic->MaxVehicles = MaxVehicles;
			Traffic->Density = 40.0f;
			Traffic->SpawnRadius = 15000.0f;
			Traffic->MinSpawnDistance = 2000.0f;
			Traffic->DespawnRadius = 30000.0f;
			Traffic->TripShare = 0.0f;
			Traffic->EmergencyEvery = 0.0f;
			FDreamCityViewer Seeing = Viewer();
			Seeing.HalfFieldOfView = 0.0;
			Traffic->SetViewers({ Seeing });
			Holder->SetRootComponent(Traffic);
			Traffic->RegisterComponent();
			Agents = UDreamCityAgentsSubsystem::Get(World);
			if (Agents)
			{
				Agents->HoldHourOfDay(Hour);
			}
		}

		~FTown()
		{
			World->DestroyWorld(false);
		}

		void Tick(const int32 Frames)
		{
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			}
		}
	};

	FDreamCityVehicleType TypeOf(const EDreamCityDuty Duty, const float Weight = 1.0f)
	{
		FDreamCityVehicleType Type;
		Type.Mesh = DreamCityTests::MakeCarMesh();
		Type.Duty = Duty;
		Type.Weight = Weight;
		return Type;
	}

	UDreamCityData* BakeDutyTown(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		// Its fronts each with a door, met to the street: the shops' doors.
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Way
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Way   -> point("door")
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG");
		Files.Texts.Add(TEXT("Cities/Duties.dct"), DutyTown);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Duties.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}
}

namespace DreamCityDutyTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDutyOrdersTest, "DreamCity.Life.Traffic.Duties.ToldSoAVehicleShowsItsLampsKeepsToTheKerbAndGoesNoFaster",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDutyOrdersTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, SimSettings(), 5);
	int32 Kerb = INDEX_NONE;
	int32 Inner = INDEX_NONE;
	EastboundLanes(Sim.GetGraph(), Kerb, Inner);
	if (!TestTrue(TEXT("the avenue's two lanes eastbound"), Kerb != INDEX_NONE && Inner != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityAgentHandle Sweeper = Sim.Add(Inner, 1500.0, 200.0, 0);
	FDreamCityVehicleOrders Orders;
	Orders.bKerbLane = true;
	Orders.MaxSpeed = 10.0 / 3.6 * 100.0;
	Orders.bBeacon = true;
	Orders.bHazards = true;
	Sim.SetOrders(Sweeper, Orders);
	double Fastest = 0.0;
	bool bLamps = true;
	bool bLeftKerb = false;
	bool bOnKerb = false;
	for (int32 Round = 0; Round < 30 * 40; ++Round)
	{
		Sim.Step(Step, { Viewer() });
		const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Sweeper);
		if (!Vehicle)
		{
			break;
		}
		Fastest = FMath::Max(Fastest, Vehicle->Speed);
		bLamps &= (Vehicle->Lamps & (Bit::TurnLeft | Bit::TurnRight | Bit::Extra)) == (Bit::TurnLeft | Bit::TurnRight | Bit::Extra);
		const bool bKerbNow = Vehicle->Place.Track == Kerb;
		bLeftKerb |= bOnKerb && !bKerbNow && Vehicle->Place.Track < Sim.GetGraph().NumLanes() && Vehicle->Place.Track == Inner;
		bOnKerb |= bKerbNow;
	}
	TestTrue(TEXT("told to keep to the kerb's lane, it moves over to it"), bOnKerb);
	TestFalse(TEXT("and never back out of it"), bLeftKerb);
	TestTrue(FString::Printf(TEXT("no faster than told: %.0f cm/s at most"), Fastest), Fastest <= 10.0 / 3.6 * 100.0 + 5.0);
	TestTrue(TEXT("its hazard lights and its extra lamps on all along"), bLamps);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPriorityComingTest, "DreamCity.Life.Traffic.Duties.OneWithTheWayIsComingToACrossingUntilItHasGoneBy",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPriorityComingTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, SimSettings(), 5);
	int32 Kerb = INDEX_NONE;
	int32 Inner = INDEX_NONE;
	EastboundLanes(Sim.GetGraph(), Kerb, Inner);
	if (!TestTrue(TEXT("the avenue's lane by the kerb eastbound"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const double Length = Sim.GetGraph().GetTrack(Kerb).Length;
	const double From = Length - 1500.0;
	const double To = Length - 1200.0;
	TestFalse(TEXT("with none with the way, none comes"), Sim.PriorityComing(Kerb, From, To, 8.0));
	const FDreamCityAgentHandle Ambulance = Sim.Add(Kerb, 1000.0, 800.0, 0);
	FDreamCityVehicleOrders Siren;
	Siren.bPriority = true;
	Sim.SetOrders(Ambulance, Siren);
	Sim.Step(Step, { Viewer() });
	const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Ambulance);
	if (!TestNotNull(TEXT("the ambulance"), Vehicle))
	{
		return true;
	}
	const double Ahead = From - Vehicle->Place.Distance;
	const double Soon = Ahead / FMath::Max(Vehicle->Speed, 300.0);
	AddInfo(FString::Printf(TEXT("%.0f cm short of the span, there in %.1f s"), Ahead, Soon));
	TestTrue(TEXT("coming within its time there"), Sim.PriorityComing(Kerb, From, To, Soon + 1.0));
	TestFalse(TEXT("not coming sooner than it can"), Sim.PriorityComing(Kerb, From, To, Soon * 0.5));
	TestFalse(TEXT("not on another lane"), Inner != INDEX_NONE && Sim.PriorityComing(Inner, From, To, 60.0));
	// Gone by, its back past the span: coming no more.
	for (int32 Round = 0; Round < 30 * 60; ++Round)
	{
		Sim.Step(Step, { Viewer() });
		const FDreamCityVehicle* Now = Sim.GetVehicles().Find(Ambulance);
		if (!Now || Now->Place.Track != Kerb)
		{
			break;
		}
	}
	TestFalse(TEXT("gone by, it comes there no more"), Sim.PriorityComing(Kerb, From, To, 60.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDispatchTest, "DreamCity.Life.Traffic.Duties.AnEmergencyVehicleSentGoesThereWithItsSirenOnStandsAndGoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDispatchTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	// Twice, the same: what is sent and how it goes, the same every run.
	TArray<uint32> Digests[2];
	for (int32 Run = 0; Run < 2; ++Run)
	{
		FTown Town(*City, { TypeOf(EDreamCityDuty::None), TypeOf(EDreamCityDuty::Emergency) }, 12, 12.0f);
		Town.Tick(60);
		TestEqual(TEXT("as long as a car"), Town.Traffic->GetSim()->GetKinds()[0].Length, 500.0);
		int32 SirenOn = 0;
		int32 SirenOff = 0;
		const FDelegateHandle Hearing = Town.Agents->OnAgentEvent.AddLambda([&](const FDreamCityAgentEvent& Event)
		{
			const FDreamCityDutyEvent* Told = Event.Payload.GetPtr<FDreamCityDutyEvent>();
			if (Event.Tag == DreamCity::Tags::VehicleSiren && Told)
			{
				(Told->bEnd ? SirenOff : SirenOn) += 1;
			}
		});
		const FVector To(6000.0, -400.0, 0.0);
		const int32 Number = Town.Traffic->Dispatch(EDreamCityDuty::Emergency, To, 20.0f);
		if (!TestTrue(TEXT("one is sent"), Number != INDEX_NONE))
		{
			Town.Agents->OnAgentEvent.Remove(Hearing);
			return true;
		}
		bool bStood = false;
		bool bSirenWhileStanding = false;
		bool bLampsWhileStanding = true;
		double Nearest = TNumericLimits<double>::Max();
		double StoodFor = 0.0;
		bool bDone = false;
		for (int32 Second = 0; Second < 180 && !bDone; ++Second)
		{
			Town.Tick(30);
			Digests[Run].Add(Town.Traffic->GetSim()->Digest());
			const FDreamCityVehicle* Vehicle = Town.Traffic->FindVehicle(Number);
			if (!Vehicle)
			{
				bDone = true;
				break;
			}
			if (Vehicle->PullStage == EDreamCityPullStage::Standing)
			{
				bStood = true;
				StoodFor += 1.0;
				bSirenWhileStanding |= Vehicle->HasWay();
				bLampsWhileStanding &= (Vehicle->Lamps & Bit::Extra) != 0;
				const FDreamCityLaneGraph& Graph = Town.Traffic->GetSim()->GetGraph();
				Nearest = FMath::Min(Nearest, FVector::Dist2D(Graph.PointAt(Vehicle->Place.Track, Vehicle->Place.Distance), To));
			}
			bDone = bStood && !Town.Traffic->HasCall(Number) && Vehicle->Leaves();
		}
		Town.Agents->OnAgentEvent.Remove(Hearing);
		if (Run == 0)
		{
			TestTrue(TEXT("it pulls over and stands where it was sent"), bStood);
			TestTrue(FString::Printf(TEXT("near it: %.0f cm"), Nearest), Nearest < 4500.0);
			TestTrue(FString::Printf(TEXT("as long as it was sent for, or near: %.0f s"), StoodFor), StoodFor >= 18.0 && StoodFor <= 24.0);
			TestFalse(TEXT("its siren off while it stands"), bSirenWhileStanding);
			TestTrue(TEXT("its lamps on while it stands"), bLampsWhileStanding);
			TestTrue(FString::Printf(TEXT("its siren told on and off: %d on, %d off"), SirenOn, SirenOff), SirenOn >= 1 && SirenOff >= 1);
			TestTrue(TEXT("then done there, and going"), bDone);
		}
	}
	TestTrue(TEXT("the same every run"), Digests[0] == Digests[1]);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDispatchStreetsTest, "DreamCity.Life.Traffic.Duties.AnEmergencyVehicleSentUpASideStreetGetsThereThroughItsJunctions",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDispatchStreetsTest::RunTest(const FString& Parameters)
{
	// Up a street off the avenue, through junctions where its way meets others, traffic about: never waiting on those making
	// way for it, it gets there and stands.
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	FTown Town(*City, { TypeOf(EDreamCityDuty::None), TypeOf(EDreamCityDuty::Emergency, 0.0f) }, 16, 12.0f);
	Town.Tick(60);
	const FVector To(-10000.0, 9000.0, 0.0);
	const int32 Number = Town.Traffic->Dispatch(EDreamCityDuty::Emergency, To, 10.0f);
	if (!TestTrue(TEXT("one is sent"), Number != INDEX_NONE))
	{
		return true;
	}
	double StoodAfter = -1.0;
	double LongestStill = 0.0;
	double Still = 0.0;
	for (int32 Second = 0; Second < 150 && StoodAfter < 0.0; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicle* Vehicle = Town.Traffic->FindVehicle(Number);
		if (!Vehicle)
		{
			break;
		}
		Still = Vehicle->Speed < 30.0 && Vehicle->PullStage == EDreamCityPullStage::None ? Still + 1.0 : 0.0;
		LongestStill = FMath::Max(LongestStill, Still);
		StoodAfter = Vehicle->PullStage == EDreamCityPullStage::Standing ? double(Second) : -1.0;
	}
	TestTrue(FString::Printf(TEXT("it gets there and stands: after %.0f s"), StoodAfter), StoodAfter >= 0.0);
	TestTrue(FString::Printf(TEXT("never standing long on its way: %.0f s at most"), LongestStill), LongestStill <= 8.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDispatchNoRoomTest, "DreamCity.Life.Traffic.Duties.AnEmergencyVehicleSentWhereItsLaneHasNoRoomStandsAcrossTheJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDispatchNoRoomTest::RunTest(const FString& Parameters)
{
	// Sent just past a junction, to a kerb lane with nowhere it may stop -- as a short stretch between a crossing and a junction
	// is: it stands on the kerb lane across the junction going the same way, within reach, and does not go off.
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	FTown Town(*City, { TypeOf(EDreamCityDuty::None), TypeOf(EDreamCityDuty::Emergency, 0.0f) }, 12, 12.0f);
	Town.Tick(60);
	FDreamCityVehicleSim* Sim = const_cast<FDreamCityVehicleSim*>(Town.Traffic->GetSim());
	const FVector To(1500.0, -400.0, 0.0);
	const FDreamCityTrackPoint There = Sim->GetGraph().FindNearest(To, 5000.0, true, true);
	const int32 Kerb = There.Track != INDEX_NONE ? Sim->KerbLaneOf(There.Track) : INDEX_NONE;
	if (!TestTrue(TEXT("the kerb lane there"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityTrackSpan Whole{ Kerb, 0.0, Sim->GetGraph().GetTrack(Kerb).Length };
	Sim->SetNoStopping({ Whole });
	const int32 Number = Town.Traffic->Dispatch(EDreamCityDuty::Emergency, To, 20.0f);
	if (!TestTrue(TEXT("one is sent"), Number != INDEX_NONE))
	{
		return true;
	}
	int32 StoodOn = INDEX_NONE;
	double StoodAway = 0.0;
	bool bWent = false;
	for (int32 Second = 0; Second < 180 && StoodOn == INDEX_NONE && !bWent; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicle* Vehicle = Town.Traffic->FindVehicle(Number);
		bWent = !Vehicle || Vehicle->Leaves();
		if (Vehicle && Vehicle->PullStage == EDreamCityPullStage::Standing)
		{
			StoodOn = Vehicle->Place.Track;
			StoodAway = FVector::Dist2D(Sim->GetGraph().PointAt(Vehicle->Place.Track, Vehicle->Place.Distance), To);
		}
	}
	TestFalse(TEXT("it does not go off"), bWent);
	TestTrue(TEXT("it stands"), StoodOn != INDEX_NONE);
	TestTrue(FString::Printf(TEXT("on another lane than the one with no room: %d, not %d"), StoodOn, Kerb), StoodOn != Kerb);
	TestTrue(FString::Printf(TEXT("near where it was sent: %.1f m"), StoodAway / 100.0), StoodAway < 6500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeliveryTest, "DreamCity.Life.Traffic.Duties.ADeliveryVanStandsAtAnOpenShopsDoorItsHazardLightsOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeliveryTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	for (const float Hour : { 10.0f, 3.0f })
	{
		FTown Town(*City, { TypeOf(EDreamCityDuty::Delivery) }, 6, Hour);
		int32 Began = 0;
		int32 Ended = 0;
		int32 AtShops = 0;
		const FDelegateHandle Hearing = Town.Agents->OnAgentEvent.AddLambda([&](const FDreamCityAgentEvent& Event)
		{
			const FDreamCityDutyEvent* Told = Event.Payload.GetPtr<FDreamCityDutyEvent>();
			if (Event.Tag == DreamCity::Tags::VehicleDelivering && Told)
			{
				(Told->bEnd ? Ended : Began) += 1;
				AtShops += !Told->bEnd && DreamCity::Life::ShopOf(*City, Told->Lot) ? 1 : 0;
			}
		});
		bool bHazards = true;
		int32 Standing = 0;
		// Long enough for a van to drive to a shop, stand there as long as it does and go.
		for (int32 Second = 0; Second < 480; ++Second)
		{
			Town.Tick(30);
			Town.Traffic->GetSim()->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
			{
				if (Vehicle.PullStage == EDreamCityPullStage::Standing)
				{
					++Standing;
					bHazards &= (Vehicle.Lamps & (Bit::TurnLeft | Bit::TurnRight)) == (Bit::TurnLeft | Bit::TurnRight);
				}
			});
		}
		Town.Agents->OnAgentEvent.Remove(Hearing);
		if (Hour > 5.0f)
		{
			TestTrue(FString::Printf(TEXT("by day, vans stand at shops' doors: %d stood, %d of them at a shop, %d gone again"), Began, AtShops, Ended), Began > 0 && AtShops == Began && Ended > 0);
			TestTrue(TEXT("their hazard lights on while they stand"), Standing > 0 && bHazards);
		}
		else
		{
			TestEqual(TEXT("at night, with every cafe shut and none opening within the hour, none stands at one"), Began, 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySweeperTest, "DreamCity.Life.Traffic.Duties.AStreetSweeperKeepsToTheKerbsLaneSlowlySweepingLaneAfterLane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySweeperTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	FTown Town(*City, { TypeOf(EDreamCityDuty::Sweeper) }, 3, 5.0f);
	int32 Swept = 0;
	TSet<int32> Lanes;
	const FDelegateHandle Hearing = Town.Agents->OnAgentEvent.AddLambda([&](const FDreamCityAgentEvent& Event)
	{
		if (const FDreamCityDutyEvent* Told = Event.Payload.GetPtr<FDreamCityDutyEvent>(); Told && Event.Tag == DreamCity::Tags::VehicleSwept)
		{
			++Swept;
			Lanes.Add(Told->Track);
		}
	});
	double Fastest = 0.0;
	int32 OffKerb = 0;
	int32 OnLanes = 0;
	for (int32 Second = 0; Second < 300; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicleSim* Sim = Town.Traffic->GetSim();
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const FDreamCityTrack& Track = Sim->GetGraph().GetTrack(Vehicle.Place.Track);
			// Once it has had a while to move over: in the kerb's lane, or moving over to it.
			if (Second > 60 && Track.IsLane() && Vehicle.ChangeLeft <= 0.0 && Vehicle.Place.Distance > 3000.0)
			{
				++OnLanes;
				OffKerb += Sim->KerbLaneOf(Vehicle.Place.Track) == Vehicle.Place.Track ? 0 : 1;
				Fastest = FMath::Max(Fastest, Vehicle.Speed);
			}
		});
	}
	Town.Agents->OnAgentEvent.Remove(Hearing);
	TestTrue(FString::Printf(TEXT("slowly: %.0f cm/s at most"), Fastest), OnLanes > 0 && Fastest <= 10.0 / 3.6 * 100.0 + 5.0);
	TestTrue(FString::Printf(TEXT("in the kerb's lane: %d of %d times off it"), OffKerb, OnLanes), OnLanes > 0 && OffKerb * 20 <= OnLanes);
	TestTrue(FString::Printf(TEXT("sweeping lane after lane: %d swept, %d lanes"), Swept, Lanes.Num()), Swept >= 3 && Lanes.Num() >= 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPatrolTest, "DreamCity.Life.Traffic.Duties.APatrolKeepsRoundItsZoneAsManyAsItsTypeSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPatrolTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	FDreamCityVehicleType Patrol = TypeOf(EDreamCityDuty::Patrol, 0.0f);
	Patrol.Zone = TEXT("Restricted");
	Patrol.Stay = 2;
	FTown Town(*City, { TypeOf(EDreamCityDuty::None), Patrol }, 12, 12.0f);
	int32 Most = 0;
	int32 Least = TNumericLimits<int32>::Max();
	int32 Out = 0;
	int32 Seen = 0;
	for (int32 Second = 0; Second < 240; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicleSim* Sim = Town.Traffic->GetSim();
		// Within the zone, or 200 m of it, and a little for the movement through the junction it is turning in.
		const TBitArray<>& Allowed = Town.Traffic->GetLanesWithin(TEXT("Restricted"), 20000.0f);
		int32 Patrols = 0;
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			if (Town.Traffic->GetDuty(Vehicle.Kind) != EDreamCityDuty::Patrol)
			{
				return;
			}
			++Patrols;
			if (Sim->GetGraph().GetTrack(Vehicle.Place.Track).IsLane())
			{
				++Seen;
				Out += Allowed.IsValidIndex(Vehicle.Place.Track) && Allowed[Vehicle.Place.Track] ? 0 : 1;
			}
		});
		if (Second >= 10)
		{
			Most = FMath::Max(Most, Patrols);
			Least = FMath::Min(Least, Patrols);
		}
	}
	TestTrue(FString::Printf(TEXT("as many as its type says: %d to %d"), Least, Most), Least == 2 && Most == 2);
	TestTrue(FString::Printf(TEXT("round its zone: %d of %d times out of it"), Out, Seen), Seen > 0 && Out == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDutyStandsTest, "DreamCity.Life.Traffic.Duties.DeliveriesAndPatrolsPullingOverAreNotHeldShortOfTheirPlaces",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDutyStandsTest::RunTest(const FString& Parameters)
{
	// Delivery vans stopping at the shops, and patrols at gates -- the shops' doors, here: one within 10 m of its place, on its
	// lane, with nobody between, comes to stand there, never still short of it. How long one waits on its way there, at a red
	// light or behind another standing at its delivery, this does not look at and says nothing of.
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	for (FDreamCityPoint& Point : City->Points)
	{
		Point.Tags.AddUnique(TEXT("gate"));
	}
	FDreamCityVehicleType Patrol = TypeOf(EDreamCityDuty::Patrol, 0.0f);
	Patrol.Zone = TEXT("Restricted");
	Patrol.Stay = 2;
	for (const bool bPatrols : { false, true })
	{
		FTown Town(*City, bPatrols ? TArray<FDreamCityVehicleType>{ TypeOf(EDreamCityDuty::None), Patrol } : TArray<FDreamCityVehicleType>{ TypeOf(EDreamCityDuty::Delivery) }, 6, 10.0f);
		TMap<uint32, double> Still;
		TSet<uint32> Standing;
		int32 Stood = 0;
		double Longest = 0.0;
		for (int32 Round = 0; Round < 30 * 900; ++Round)
		{
			Town.Tick(1);
			Town.Traffic->GetSim()->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
			{
				const FDreamCityPullOver& Told = Vehicle.Orders.PullOver;
				bool bThere = Vehicle.PullStage == EDreamCityPullStage::Pulling && Vehicle.Speed < 10.0 && Told.Track == Vehicle.Place.Track
					&& Told.Distance - Vehicle.Place.Distance < 1000.0;
				Town.Traffic->GetSim()->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Other)
				{
					bThere &= Other.Number == Vehicle.Number || Other.Place.Track != Vehicle.Place.Track || Other.Place.Distance <= Vehicle.Place.Distance
						|| Other.Place.Distance - Town.Traffic->GetSim()->GetKinds()[Other.Kind].Length > Told.Distance + Town.Traffic->GetSim()->GetSettings().MinGap;
				});
				double& Its = Still.FindOrAdd(Vehicle.Number);
				Its = bThere ? Its + Frame : 0.0;
				Longest = FMath::Max(Longest, Its);
				if (Vehicle.PullStage != EDreamCityPullStage::Standing)
				{
					Standing.Remove(Vehicle.Number);
				}
				else if (!Standing.Contains(Vehicle.Number))
				{
					Standing.Add(Vehicle.Number);
					++Stood;
				}
			});
		}
		const TCHAR* const What = bPatrols ? TEXT("patrols") : TEXT("delivery vans");
		AddInfo(FString::Printf(TEXT("%s: stood %d times, still %.1f s at the longest before standing"), What, Stood, Longest));
		TestTrue(FString::Printf(TEXT("%s stand: %d times"), What, Stood), Stood > 0);
		TestTrue(FString::Printf(TEXT("%s: none held short of its place, still %.1f s at the longest"), What, Longest), Longest <= 8.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnRuleTownTest, "DreamCity.Life.Traffic.Duties.WithinAndMinRankKeepToTheirRoadsInATownWithBoth",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnRuleTownTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	FTown Town(*City, {}, 0, 12.0f);
	Town.Tick(1);
	const FDreamCityVehicleSim* Sim = Town.Traffic->GetSim();
	if (!TestNotNull(TEXT("the traffic is made"), Sim))
	{
		return true;
	}
	const FDreamCityLaneGraph& Graph = Sim->GetGraph();
	const auto Onto = [&Graph](const int32 Movement) { return Graph.NextOf(Movement).IsEmpty() ? INDEX_NONE : Graph.NextOf(Movement)[0]; };
	const TBitArray<>& Inside = Town.Traffic->GetLanesWithin(TEXT("Restricted"), 0.0f);
	TestTrue(TEXT("lanes along the zone"), Inside.Contains(true));
	FDreamCityRandom Random(9);
	int32 MainChoices = 0;
	int32 OffMain = 0;
	int32 ZoneChoices = 0;
	int32 OutOfZone = 0;
	for (int32 Lane = 0; Lane < Graph.NumLanes(); ++Lane)
	{
		const TConstArrayView<int32> Ways = Graph.NextOf(Lane);
		if (Ways.Num() < 2)
		{
			continue;
		}
		TArray<double> Weights;
		Weights.Init(1.0, Ways.Num());
		FDreamCityTurnChoice Choice;
		Choice.Lane = Lane;
		Choice.Movements = Ways;
		Choice.Weights = Weights;
		bool bMainWay = false;
		bool bSmallWay = false;
		bool bInWay = false;
		bool bOutWay = false;
		for (const int32 Way : Ways)
		{
			const int32 To = Onto(Way);
			bMainWay |= To != INDEX_NONE && Town.Traffic->GetRoadRank(To) >= 3;
			bSmallWay |= To != INDEX_NONE && Town.Traffic->GetRoadRank(To) < 3;
			bInWay |= To != INDEX_NONE && Inside[To];
			bOutWay |= To != INDEX_NONE && !Inside[To];
		}
		for (int32 Round = 0; Round < 12; ++Round)
		{
			if (bMainWay && bSmallWay)
			{
				FDreamCityTurnRule Main;
				Main.Mode = EDreamCityTurnMode::MinRank;
				Main.Rank = 3;
				const int32 Index = Town.Traffic->ChooseTurnByRule(Choice, Random, Main);
				++MainChoices;
				OffMain += Ways.IsValidIndex(Index) && Town.Traffic->GetRoadRank(Onto(Ways[Index])) < 3 ? 1 : 0;
			}
			if (bInWay && bOutWay && Inside[Lane])
			{
				FDreamCityTurnRule Beat;
				Beat.Mode = EDreamCityTurnMode::Within;
				Beat.District = TEXT("Restricted");
				Beat.Margin = 0.0f;
				const int32 Index = Town.Traffic->ChooseTurnByRule(Choice, Random, Beat);
				++ZoneChoices;
				OutOfZone += Ways.IsValidIndex(Index) && !Inside[Onto(Ways[Index])] ? 1 : 0;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("MinRank onto the avenue: %d of %d choices onto a street"), OffMain, MainChoices), MainChoices > 0 && OffMain == 0);
	TestTrue(FString::Printf(TEXT("Within the zone: %d of %d choices out of it"), OutOfZone, ZoneChoices), ZoneChoices > 0 && OutOfZone == 0);
	return true;
}
}

// The same duties driven by vehicles as large as a game's are, not one 5 m by 1.85 m for all: an ambulance among family cars,
// a street sweeper and delivery vans by their own sizes.
namespace DreamCityDutyTests
{
	FDreamCityVehicleType TypeSized(const EDreamCityDuty Duty, const DreamCityTests::FVehicleSize& Size, const float Weight = 1.0f)
	{
		FDreamCityVehicleType Type;
		Type.Mesh = DreamCityTests::MakeCarMesh(Size.Length, Size.Width);
		Type.Duty = Duty;
		Type.Weight = Weight;
		return Type;
	}

	/** Each kind of the traffic as long and wide as its mesh was made, within a millimetre. */
	void TestSized(FAutomationTestBase& Test, const UDreamCityTrafficComponent& Traffic, const TArray<DreamCityTests::FVehicleSize>& Sizes)
	{
		const TConstArrayView<FDreamCityVehicleKind> Kinds = Traffic.GetSim()->GetKinds();
		for (int32 Kind = 0; Kind < Sizes.Num(); ++Kind)
		{
			Test.TestTrue(FString::Printf(TEXT("%s: sized %.1f by %.1f"), Sizes[Kind].Name, Kinds.IsValidIndex(Kind) ? Kinds[Kind].Length : 0.0, Kinds.IsValidIndex(Kind) ? Kinds[Kind].Width : 0.0),
				Kinds.IsValidIndex(Kind) && FMath::Abs(Kinds[Kind].Length - Sizes[Kind].Length) < 0.1 && FMath::Abs(Kinds[Kind].Width - Sizes[Kind].Width) < 0.1);
		}
	}
}

namespace DreamCityDutyTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDispatchSizedTest, "DreamCity.Life.Traffic.RealSizes.AnAmbulanceSentAmongFamilyCarsGoesThereStandsAndGoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDispatchSizedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const TStrongObjectPtr<UDreamCityData> City(BakeAgentAvenue(*this));
	FTown Town(*City, { TypeSized(EDreamCityDuty::None, FamilyCarSize), TypeSized(EDreamCityDuty::Emergency, AmbulanceSize) }, 12, 12.0f);
	Town.Tick(60);
	TestSized(*this, *Town.Traffic, { FamilyCarSize, AmbulanceSize });
	int32 SirenOn = 0;
	int32 SirenOff = 0;
	const FDelegateHandle Hearing = Town.Agents->OnAgentEvent.AddLambda([&](const FDreamCityAgentEvent& Event)
	{
		const FDreamCityDutyEvent* Told = Event.Payload.GetPtr<FDreamCityDutyEvent>();
		if (Event.Tag == DreamCity::Tags::VehicleSiren && Told)
		{
			(Told->bEnd ? SirenOff : SirenOn) += 1;
		}
	});
	const FVector To(6000.0, -400.0, 0.0);
	const int32 Number = Town.Traffic->Dispatch(EDreamCityDuty::Emergency, To, 20.0f);
	if (!TestTrue(TEXT("one is sent"), Number != INDEX_NONE))
	{
		Town.Agents->OnAgentEvent.Remove(Hearing);
		return true;
	}
	bool bStood = false;
	bool bSirenWhileStanding = false;
	double Nearest = TNumericLimits<double>::Max();
	double StoodFor = 0.0;
	bool bDone = false;
	for (int32 Second = 0; Second < 180 && !bDone; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicle* Vehicle = Town.Traffic->FindVehicle(Number);
		if (!Vehicle)
		{
			bDone = true;
			break;
		}
		if (Vehicle->PullStage == EDreamCityPullStage::Standing)
		{
			bStood = true;
			StoodFor += 1.0;
			bSirenWhileStanding |= Vehicle->HasWay();
			const FDreamCityLaneGraph& Graph = Town.Traffic->GetSim()->GetGraph();
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Graph.PointAt(Vehicle->Place.Track, Vehicle->Place.Distance), To));
		}
		bDone = bStood && !Town.Traffic->HasCall(Number) && Vehicle->Leaves();
	}
	Town.Agents->OnAgentEvent.Remove(Hearing);
	TestTrue(TEXT("it pulls over and stands where it was sent"), bStood);
	TestTrue(FString::Printf(TEXT("near it: %.0f cm"), Nearest), Nearest < 4500.0);
	TestTrue(FString::Printf(TEXT("as long as it was sent for, or near: %.0f s"), StoodFor), StoodFor >= 18.0 && StoodFor <= 24.0);
	TestFalse(TEXT("its siren off while it stands"), bSirenWhileStanding);
	TestTrue(FString::Printf(TEXT("its siren told on and off: %d on, %d off"), SirenOn, SirenOff), SirenOn >= 1 && SirenOff >= 1);
	TestTrue(TEXT("then done there, and going"), bDone);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDispatchStreetsSizedTest, "DreamCity.Life.Traffic.RealSizes.AnAmbulanceSentUpASideStreetAmongFamilyCarsGetsThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDispatchStreetsSizedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	FTown Town(*City, { TypeSized(EDreamCityDuty::None, FamilyCarSize), TypeSized(EDreamCityDuty::Emergency, AmbulanceSize, 0.0f) }, 16, 12.0f);
	Town.Tick(60);
	TestSized(*this, *Town.Traffic, { FamilyCarSize, AmbulanceSize });
	const FVector To(-10000.0, 9000.0, 0.0);
	const int32 Number = Town.Traffic->Dispatch(EDreamCityDuty::Emergency, To, 10.0f);
	if (!TestTrue(TEXT("one is sent"), Number != INDEX_NONE))
	{
		return true;
	}
	double StoodAfter = -1.0;
	double LongestStill = 0.0;
	double Still = 0.0;
	for (int32 Second = 0; Second < 150 && StoodAfter < 0.0; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicle* Vehicle = Town.Traffic->FindVehicle(Number);
		if (!Vehicle)
		{
			break;
		}
		Still = Vehicle->Speed < 30.0 && Vehicle->PullStage == EDreamCityPullStage::None ? Still + 1.0 : 0.0;
		LongestStill = FMath::Max(LongestStill, Still);
		StoodAfter = Vehicle->PullStage == EDreamCityPullStage::Standing ? double(Second) : -1.0;
	}
	TestTrue(FString::Printf(TEXT("it gets there and stands: after %.0f s"), StoodAfter), StoodAfter >= 0.0);
	TestTrue(FString::Printf(TEXT("never standing long on its way: %.0f s at most"), LongestStill), LongestStill <= 8.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDispatchNoRoomSizedTest, "DreamCity.Life.Traffic.RealSizes.AnAmbulanceSentWhereItsLaneHasNoRoomStandsAcrossTheJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDispatchNoRoomSizedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const TStrongObjectPtr<UDreamCityData> City(BakeAgentAvenue(*this));
	FTown Town(*City, { TypeSized(EDreamCityDuty::None, FamilyCarSize), TypeSized(EDreamCityDuty::Emergency, AmbulanceSize, 0.0f) }, 12, 12.0f);
	Town.Tick(60);
	TestSized(*this, *Town.Traffic, { FamilyCarSize, AmbulanceSize });
	FDreamCityVehicleSim* Sim = const_cast<FDreamCityVehicleSim*>(Town.Traffic->GetSim());
	const FVector To(1500.0, -400.0, 0.0);
	const FDreamCityTrackPoint There = Sim->GetGraph().FindNearest(To, 5000.0, true, true);
	const int32 Kerb = There.Track != INDEX_NONE ? Sim->KerbLaneOf(There.Track) : INDEX_NONE;
	if (!TestTrue(TEXT("the kerb lane there"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityTrackSpan Whole{ Kerb, 0.0, Sim->GetGraph().GetTrack(Kerb).Length };
	Sim->SetNoStopping({ Whole });
	const int32 Number = Town.Traffic->Dispatch(EDreamCityDuty::Emergency, To, 20.0f);
	if (!TestTrue(TEXT("one is sent"), Number != INDEX_NONE))
	{
		return true;
	}
	int32 StoodOn = INDEX_NONE;
	double StoodAway = 0.0;
	bool bWent = false;
	for (int32 Second = 0; Second < 180 && StoodOn == INDEX_NONE && !bWent; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicle* Vehicle = Town.Traffic->FindVehicle(Number);
		bWent = !Vehicle || Vehicle->Leaves();
		if (Vehicle && Vehicle->PullStage == EDreamCityPullStage::Standing)
		{
			StoodOn = Vehicle->Place.Track;
			StoodAway = FVector::Dist2D(Sim->GetGraph().PointAt(Vehicle->Place.Track, Vehicle->Place.Distance), To);
		}
	}
	TestFalse(TEXT("it does not go off"), bWent);
	TestTrue(TEXT("it stands"), StoodOn != INDEX_NONE);
	TestTrue(FString::Printf(TEXT("on another lane than the one with no room: %d, not %d"), StoodOn, Kerb), StoodOn != Kerb);
	TestTrue(FString::Printf(TEXT("near where it was sent: %.1f m"), StoodAway / 100.0), StoodAway < 6500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySweeperSizedTest, "DreamCity.Life.Traffic.RealSizes.AStreetSweeperItsOwnSizeKeepsToTheKerbsLaneSweepingLaneAfterLane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySweeperSizedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	FTown Town(*City, { TypeSized(EDreamCityDuty::Sweeper, SweeperSize) }, 3, 5.0f);
	Town.Tick(1);
	TestSized(*this, *Town.Traffic, { SweeperSize });
	int32 Swept = 0;
	TSet<int32> Lanes;
	const FDelegateHandle Hearing = Town.Agents->OnAgentEvent.AddLambda([&](const FDreamCityAgentEvent& Event)
	{
		if (const FDreamCityDutyEvent* Told = Event.Payload.GetPtr<FDreamCityDutyEvent>(); Told && Event.Tag == DreamCity::Tags::VehicleSwept)
		{
			++Swept;
			Lanes.Add(Told->Track);
		}
	});
	double Fastest = 0.0;
	int32 OffKerb = 0;
	int32 OnLanes = 0;
	for (int32 Second = 0; Second < 300; ++Second)
	{
		Town.Tick(30);
		const FDreamCityVehicleSim* Sim = Town.Traffic->GetSim();
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const FDreamCityTrack& Track = Sim->GetGraph().GetTrack(Vehicle.Place.Track);
			if (Second > 60 && Track.IsLane() && Vehicle.ChangeLeft <= 0.0 && Vehicle.Place.Distance > 3000.0)
			{
				++OnLanes;
				OffKerb += Sim->KerbLaneOf(Vehicle.Place.Track) == Vehicle.Place.Track ? 0 : 1;
				Fastest = FMath::Max(Fastest, Vehicle.Speed);
			}
		});
	}
	Town.Agents->OnAgentEvent.Remove(Hearing);
	TestTrue(FString::Printf(TEXT("slowly: %.0f cm/s at most"), Fastest), OnLanes > 0 && Fastest <= 10.0 / 3.6 * 100.0 + 5.0);
	TestTrue(FString::Printf(TEXT("in the kerb's lane: %d of %d times off it"), OffKerb, OnLanes), OnLanes > 0 && OffKerb * 20 <= OnLanes);
	TestTrue(FString::Printf(TEXT("sweeping lane after lane: %d swept, %d lanes"), Swept, Lanes.Num()), Swept >= 3 && Lanes.Num() >= 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeliverySizedTest, "DreamCity.Life.Traffic.RealSizes.DeliveryVansTheirOwnSizePullingOverAreNotHeldShortOfTheirPlaces",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeliverySizedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const TStrongObjectPtr<UDreamCityData> City(BakeDutyTown(*this));
	FTown Town(*City, { TypeSized(EDreamCityDuty::Delivery, DeliveryVanSize) }, 6, 10.0f);
	Town.Tick(1);
	TestSized(*this, *Town.Traffic, { DeliveryVanSize });
	TMap<uint32, double> Still;
	TSet<uint32> Standing;
	int32 Stood = 0;
	double Longest = 0.0;
	for (int32 Round = 0; Round < 30 * 900; ++Round)
	{
		Town.Tick(1);
		const FDreamCityVehicleSim* Sim = Town.Traffic->GetSim();
		Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const FDreamCityPullOver& Told = Vehicle.Orders.PullOver;
			bool bThere = Vehicle.PullStage == EDreamCityPullStage::Pulling && Vehicle.Speed < 10.0 && Told.Track == Vehicle.Place.Track
				&& Told.Distance - Vehicle.Place.Distance < 1000.0;
			Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Other)
			{
				bThere &= Other.Number == Vehicle.Number || Other.Place.Track != Vehicle.Place.Track || Other.Place.Distance <= Vehicle.Place.Distance
					|| Other.Place.Distance - Sim->GetKinds()[Other.Kind].Length > Told.Distance + Sim->GetSettings().MinGap;
			});
			double& Its = Still.FindOrAdd(Vehicle.Number);
			Its = bThere ? Its + Frame : 0.0;
			Longest = FMath::Max(Longest, Its);
			if (Vehicle.PullStage != EDreamCityPullStage::Standing)
			{
				Standing.Remove(Vehicle.Number);
			}
			else if (!Standing.Contains(Vehicle.Number))
			{
				Standing.Add(Vehicle.Number);
				++Stood;
			}
		});
	}
	AddInfo(FString::Printf(TEXT("delivery vans: stood %d times, still %.1f s at the longest before standing"), Stood, Longest));
	TestTrue(FString::Printf(TEXT("delivery vans stand: %d times"), Stood), Stood > 0);
	TestTrue(FString::Printf(TEXT("delivery vans: none held short of its place, still %.1f s at the longest"), Longest), Longest <= 8.0);
	return true;
}
}

#endif
