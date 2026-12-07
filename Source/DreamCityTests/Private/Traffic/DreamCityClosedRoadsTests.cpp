// Copyright DreamMoon. All Rights Reserved.

// Roads closed to the traffic (Traffic.md, Roads closed): no way is found into them; a vehicle whose way went into them as
// they close finds another, one that can get there no more goes nowhere in particular, one on them drives off; vehicles
// going nowhere in particular turn onto none, and none comes on one; the traffic closes what each source says, together,
// and the lanes a closed blockade crosses.

#include "Algo/AnyOf.h"
#include "DreamCityData.h"
#include "DreamCityId.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityRegions.h"
#include "DreamCityRegionState.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityClosedRoadsTests
{
	constexpr double Step = 1.0 / 30.0;

	/** The lane by Point running Way, of those near it: the one whose middle is nearest. */
	int32 LaneAt(const FDreamCityLaneGraph& Lanes, const FVector& Point, const FVector& Way)
	{
		int32 Best = INDEX_NONE;
		double Least = TNumericLimits<double>::Max();
		for (const int32 Track : Lanes.TracksNear(Point, 800.0))
		{
			const FDreamCityTrack& Each = Lanes.GetTrack(Track);
			if (!Each.IsLane() || Each.Length <= 0.0)
			{
				continue;
			}
			FVector Along;
			const FVector Middle = Lanes.PointAt(Track, Each.Length * 0.5, &Along);
			const double Away = FVector::Dist2D(Middle, Point);
			if (FVector::DotProduct(Along.GetSafeNormal2D(), Way) > 0.9 && Away < Least)
			{
				Least = Away;
				Best = Track;
			}
		}
		return Best;
	}

	/**
	 * The test grid (DreamCityTests::AgentGridCity) and its south street closed between the west and east streets: the lanes a
	 * line across it at x = 0 crosses. From, on the south street west of the west street, eastwards; Goal on it east of the east
	 * street, eastwards: the shortest way between straight along it, through what is closed.
	 */
	struct FTown
	{
		FDreamCityLayout Layout;
		TSharedPtr<const FDreamCityLaneGraph> Lanes;
		TBitArray<> Line;
		int32 From = INDEX_NONE;
		int32 Goal = INDEX_NONE;
		int32 MiddleEast = INDEX_NONE;
		int32 MiddleWest = INDEX_NONE;
		double Z = 0.0;

		explicit FTown(FAutomationTestBase& Test)
			: Layout(DreamCityTests::LayAgentGrid(Test))
		{
			Lanes = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
			From = LaneAt(*Lanes, FVector(-15500.0, -6000.0, 0.0), FVector::ForwardVector);
			Goal = LaneAt(*Lanes, FVector(15500.0, -6000.0, 0.0), FVector::ForwardVector);
			MiddleEast = LaneAt(*Lanes, FVector(0.0, -6000.0, 0.0), FVector::ForwardVector);
			MiddleWest = LaneAt(*Lanes, FVector(0.0, -6000.0, 0.0), -FVector::ForwardVector);
			Z = From != INDEX_NONE && !Lanes->GetTrack(From).Points.IsEmpty() ? Lanes->GetTrack(From).Points[0].Z : 0.0;
			Line.Init(false, Lanes->GetTracks().Num());
			for (const int32 Track : Lanes->TracksAcross(FVector(0.0, -6000.0, Z), FVector::ForwardVector, 2000.0, Z - 500.0, Z + 500.0))
			{
				Line[Track] = true;
			}
		}

		bool IsValid(FAutomationTestBase& Test) const
		{
			return Test.TestTrue(TEXT("the lanes by the south street are found"), From != INDEX_NONE && Goal != INDEX_NONE && MiddleEast != INDEX_NONE
				&& MiddleWest != INDEX_NONE && From != Goal)
				&& Test.TestTrue(TEXT("the line closes both its lanes between the west and east streets"), Line[MiddleEast] && Line[MiddleWest]);
		}

		bool GoesInto(const TConstArrayView<int32> Route, const TBitArray<>& Closed) const
		{
			for (int32 Index = 1; Index < Route.Num(); ++Index)
			{
				if (Closed[Route[Index]])
				{
					return true;
				}
			}
			return false;
		}
	};

	FDreamCityTrafficSettings Settings()
	{
		FDreamCityTrafficSettings Settings;
		Settings.Density = 40.0;
		Settings.MaxVehicles = 120;
		Settings.SpawnRadius = 30000.0;
		Settings.DespawnRadius = 1.0e6;
		return Settings;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClosedRouteTest, "DreamCity.Traffic.Closed.NoWayIsFoundIntoWhatIsClosedButFromIt",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityClosedRouteTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		if (!Town.IsValid(*this))
		{
			return true;
		}
		const TArray<int32> Open = Town.Lanes->FindRoute(Town.From, Town.Goal);
		const TArray<int32> Round = Town.Lanes->FindRoute(Town.From, Town.Goal, &Town.Line);
		TestTrue(TEXT("with nothing closed, the shortest way goes straight through"), Open.Contains(Town.MiddleEast));
		TestTrue(FString::Printf(TEXT("closed, a way round is found (%d tracks, %d straight)"), Round.Num(), Open.Num()),
			Round.Num() > Open.Num() && Round[0] == Town.From && Round.Last() == Town.Goal);
		TestFalse(TEXT("and it goes into nothing closed"), Town.GoesInto(Round, Town.Line));
		const TArray<int32> Off = Town.Lanes->FindRoute(Town.MiddleEast, Town.Goal, &Town.Line);
		TestTrue(TEXT("from a track closed, a way off it"), Off.Num() >= 2 && Off[0] == Town.MiddleEast && Off.Last() == Town.Goal);
		TestTrue(TEXT("to a track closed, none"), Town.Lanes->FindRoute(Town.From, Town.MiddleWest, &Town.Line).IsEmpty());
		TestTrue(TEXT("nothing given closed, the same way as ever"), Town.Lanes->FindRoute(Town.From, Town.Goal, nullptr) == Open);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClosedRoundTest, "DreamCity.Traffic.Closed.AVehicleWhoseWayGoesIntoARoadClosedDrivesRoundAndOneOnItDrivesOff",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityClosedRoundTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		if (!Town.IsValid(*this))
		{
			return true;
		}
		FDreamCityVehicleSim Traffic(Town.Lanes.ToSharedRef(), {}, {}, Settings(), 7);
		const FDreamCityAgentHandle Sent = Traffic.Add(Town.From, 0.0, 0.0);
		const FDreamCityAgentHandle On = Traffic.Add(Town.MiddleEast, 500.0, 0.0);
		if (!TestTrue(TEXT("sent past the south street's middle"), Traffic.SetGoal(Sent, Town.Goal, Town.Lanes->GetTrack(Town.Goal).Length * 0.5)))
		{
			return true;
		}
		TestTrue(TEXT("by the way straight through it"), Town.GoesInto(Traffic.GetVehicles().Find(Sent)->Route, Town.Line));
		Traffic.SetClosed(Town.Line);
		const FDreamCityVehicle* Vehicle = Traffic.GetVehicles().Find(Sent);
		if (!TestTrue(TEXT("closed: still going there"), Vehicle && Vehicle->GoalTrack == Town.Goal))
		{
			return true;
		}
		TestFalse(TEXT("by a way into nothing closed"), Traffic.GetClosed() && Town.GoesInto(Vehicle->Route, *Traffic.GetClosed()));
		TestTrue(TEXT("every track closed as given"), Traffic.IsClosed(Town.MiddleEast) && Traffic.IsClosed(Town.MiddleWest) && !Traffic.IsClosed(Town.From));
		TArray<int32> Driven = { Town.From };
		bool bOff = false;
		double Seconds = 0.0;
		while (Vehicle && !Vehicle->bArrived && Seconds < 900.0)
		{
			Traffic.Step(Step, {});
			Seconds += Step;
			Vehicle = Traffic.GetVehicles().Find(Sent);
			if (Vehicle && Driven.Last() != Vehicle->Place.Track)
			{
				Driven.Add(Vehicle->Place.Track);
			}
			const FDreamCityVehicle* Other = Traffic.GetVehicles().Find(On);
			bOff |= !Other || Other->Place.Track != Town.MiddleEast;
		}
		TestTrue(FString::Printf(TEXT("it comes there: %.0f s"), Seconds), Vehicle && Vehicle->bArrived);
		int32 IntoClosed = 0;
		for (int32 Index = 1; Index < Driven.Num(); ++Index)
		{
			IntoClosed += Traffic.IsClosed(Driven[Index]);
		}
		TestEqual(FString::Printf(TEXT("driving into nothing closed (%d tracks driven)"), Driven.Num()), IntoClosed, 0);
		TestTrue(TEXT("the one on the road closed drives off it"), bOff);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClosedNowhereTest, "DreamCity.Traffic.Closed.OneThatCanGetThereNoMoreGoesNowhereInParticularAndKeepsOff",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityClosedNowhereTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		if (!Town.IsValid(*this))
		{
			return true;
		}
		FDreamCityVehicleSim Traffic(Town.Lanes.ToSharedRef(), {}, {}, Settings(), 9);
		const FDreamCityAgentHandle Sent = Traffic.Add(Town.From, 0.0, 0.0);
		if (!TestTrue(TEXT("sent onto the south street's middle"), Traffic.SetGoal(Sent, Town.MiddleWest, 100.0)))
		{
			return true;
		}
		Traffic.SetClosed(Town.Line);
		const FDreamCityVehicle* Vehicle = Traffic.GetVehicles().Find(Sent);
		TestTrue(TEXT("closed: going nowhere in particular"), Vehicle && Vehicle->GoalTrack == INDEX_NONE && Vehicle->Route.IsEmpty());
		TestFalse(TEXT("nor turning onto it at the junction ahead"), Vehicle && Traffic.IsClosed(Vehicle->NextMovement));
		int32 Last = Town.From;
		int32 IntoClosed = 0;
		for (int32 Round = 0; Round < 60 * 30 && Traffic.GetVehicles().Find(Sent); ++Round)
		{
			Traffic.Step(Step, {});
			const int32 Now = Traffic.GetVehicles().Find(Sent) ? Traffic.GetVehicles().Find(Sent)->Place.Track : Last;
			IntoClosed += Now != Last && Traffic.IsClosed(Now) && !Traffic.IsClosed(Last);
			Last = Now;
		}
		TestEqual(TEXT("it drives into nothing closed"), IntoClosed, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClosedWanderTest, "DreamCity.Traffic.Closed.VehiclesGoingNowhereInParticularTurnOntoNoRoadClosedNorComeOnOne",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityClosedWanderTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		if (!Town.IsValid(*this))
		{
			return true;
		}
		FDreamCityVehicleSim Traffic(Town.Lanes.ToSharedRef(), {}, {}, Settings(), 13);
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(-3000.0, 0.0, Town.Z + 200.0);
		const TArray<FDreamCityViewer> Viewers = { Viewer };
		// Each vehicle's track a step ago, by its number: what it came onto, from where; one new, where it came.
		TMap<uint32, int32> Was;
		const auto Run = [&](const int32 Seconds, const double Grace, int32& OutInto, int32& OutMadeOn, int32& OutOntoLine)
		{
			OutInto = 0;
			OutMadeOn = 0;
			OutOntoLine = 0;
			for (int32 Round = 0; Round < Seconds * 30; ++Round)
			{
				Traffic.Step(Step, Viewers);
				const bool bCounting = Round * Step >= Grace;
				TMap<uint32, int32> Now;
				Traffic.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
				{
					Now.Add(Vehicle.Number, Vehicle.Place.Track);
					const int32* Before = Was.Find(Vehicle.Number);
					if (!Before)
					{
						OutMadeOn += Traffic.IsClosed(Vehicle.Place.Track);
					}
					else if (*Before != Vehicle.Place.Track)
					{
						OutInto += bCounting && Traffic.IsClosed(Vehicle.Place.Track) && !Traffic.IsClosed(*Before);
						OutOntoLine += Town.Line[Vehicle.Place.Track] && !Town.Line[*Before];
					}
				});
				Was = MoveTemp(Now);
			}
		};
		int32 Into = 0;
		int32 MadeOn = 0;
		int32 OntoLine = 0;
		Run(40, 0.0, Into, MadeOn, OntoLine);
		TestTrue(FString::Printf(TEXT("with nothing closed, vehicles drive the south street's middle (%d came onto it)"), OntoLine), OntoLine > 0);
		// Closed: those through a junction onto it already given a few seconds to.
		Traffic.SetClosed(Town.Line);
		Run(90, 5.0, Into, MadeOn, OntoLine);
		TestEqual(TEXT("closed: none turns onto it"), Into, 0);
		TestEqual(TEXT("and none comes on it"), MadeOn, 0);
		TestTrue(FString::Printf(TEXT("the traffic drives on (%d vehicles)"), Traffic.GetVehicles().Num()), Traffic.GetVehicles().Num() > 5);
		Traffic.SetClosed(TBitArray<>());
		TestTrue(TEXT("opened: nothing closed"), Traffic.GetClosed() == nullptr);
		Run(120, 0.0, Into, MadeOn, OntoLine);
		TestTrue(FString::Printf(TEXT("they drive it again once it opens (%d came onto it)"), OntoLine), OntoLine > 0);
		return true;
	}

	/** A region state keeping closed the blockades it is told, every region open. */
	class FShut final : public IDreamCityRegionState
	{
	public:
		TSet<FDreamCityId> Closed;
		uint32 Version = 0;

		virtual bool IsRegionOpen(FName Region) const override
		{
			return true;
		}

		virtual uint32 GetRegionsVersion() const override
		{
			return Version;
		}

		virtual bool IsBlockadeClosed(const FDreamCityId& Blockade) const override
		{
			return Closed.Contains(Blockade);
		}
	};

	/** The grid baked, and a traffic of it in a world of its own, made. */
	struct FWorldTraffic
	{
		TStrongObjectPtr<UDreamCityData> City;
		UWorld* World = nullptr;
		AActor* Holder = nullptr;
		UDreamCityTrafficComponent* Traffic = nullptr;

		explicit FWorldTraffic(FAutomationTestBase& Test, TFunctionRef<void(UDreamCityData&, UWorld&, UDreamCityTrafficComponent&)> Before)
			: City(DreamCityTests::BakeAgentGrid(Test))
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			Holder = World->SpawnActor<AActor>();
			Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
			Traffic->City = City.Get();
			Traffic->bActors = false;
			Traffic->MaxVehicles = 20;
			Traffic->SpawnRadius = 15000.0f;
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(0.0, 0.0, 1000.0);
			Traffic->SetViewers({ Viewer });
			Before(*City, *World, *Traffic);
			Holder->SetRootComponent(Traffic);
			Traffic->RegisterComponent();
			Tick(10);
		}

		~FWorldTraffic()
		{
			Traffic->DestroyComponent();
			World->DestroyWorld(false);
		}

		void Tick(const int32 Frames) const
		{
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				Traffic->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
			}
		}

		/** Whether every lane of the road Road is closed to the vehicles, and the movements onto each. */
		bool IsRoadClosed(const FDreamCityId& Road) const
		{
			const FDreamCityVehicleSim* Sim = Traffic->GetSim();
			bool bAny = false;
			for (int32 Lane = 0; Sim && Lane < City->Traffic.Lanes.Num(); ++Lane)
			{
				if (City->Traffic.Lanes[Lane].SubEdge != Road)
				{
					continue;
				}
				bAny = true;
				if (!Sim->IsClosed(Lane) || Algo::AnyOf(Sim->GetGraph().PreviousOf(Lane), [Sim](const int32 Movement) { return !Sim->IsClosed(Movement); }))
				{
					return false;
				}
			}
			return bAny;
		}

		/** The road (sub-edge) of the lane by Point running Way. */
		FDreamCityId RoadAt(const FVector& Point, const FVector& Way) const
		{
			const int32 Lane = Traffic->GetSim() ? LaneAt(Traffic->GetSim()->GetGraph(), Point, Way) : INDEX_NONE;
			return City->Traffic.Lanes.IsValidIndex(Lane) ? City->Traffic.Lanes[Lane].SubEdge : FDreamCityId();
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClosedSourcesTest, "DreamCity.Traffic.Closed.TheTrafficClosesTheRoadsEverySourceSaysTogether",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityClosedSourcesTest::RunTest(const FString& Parameters)
	{
		const FWorldTraffic Made(*this, [](UDreamCityData&, UWorld&, UDreamCityTrafficComponent&) {});
		UDreamCityTrafficComponent& Traffic = *Made.Traffic;
		const FDreamCityId South = Made.RoadAt(FVector(0.0, -6000.0, 0.0), FVector::ForwardVector);
		const FDreamCityId North = Made.RoadAt(FVector(0.0, 6000.0, 0.0), FVector::ForwardVector);
		if (!TestNotNull(TEXT("the traffic is made"), Traffic.GetSim()) || !TestTrue(TEXT("the south and north streets' middles"), South.IsValid() && North.IsValid() && South != North))
		{
			return true;
		}
		const UObject* const First = Made.Holder;
		const UObject* const Second = Made.World;
		Traffic.SetClosedRoads(First, { South });
		TestTrue(TEXT("one closes the south street: its lanes both ways and the movements onto them"), Made.IsRoadClosed(South));
		TestFalse(TEXT("not the north"), Made.IsRoadClosed(North));
		Traffic.SetClosedRoads(Second, { North, South });
		TestTrue(TEXT("another the north and the south: both"), Made.IsRoadClosed(South) && Made.IsRoadClosed(North) && Traffic.GetClosedRoads().Num() == 2);
		Traffic.SetClosedRoads(Second, {});
		TestTrue(TEXT("that one clears its: the first's still closed"), Made.IsRoadClosed(South) && !Made.IsRoadClosed(North));
		Traffic.Restart();
		Made.Tick(2);
		TestTrue(TEXT("the traffic made again closes it still"), Made.IsRoadClosed(South));
		Traffic.SetClosedRoads(First, {});
		TestTrue(TEXT("every one cleared: nothing closed"), Traffic.GetSim()->GetClosed() == nullptr && Traffic.GetClosedRoads().IsEmpty());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityClosedBlockadeTest, "DreamCity.Traffic.Closed.AClosedBlockadeClosesTheLanesItCrossesToTheVehiclesWays",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityClosedBlockadeTest::RunTest(const FString& Parameters)
	{
		FDreamCityBlockade Blockade;
		Blockade.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("south")).Build();
		Blockade.Kind = EDreamCityBlockadeKind::Road;
		Blockade.Location = FVector(0.0, -6000.0, 0.0);
		Blockade.Across = FVector2D(1.0, 0.0);
		Blockade.Width = 1200.0f;
		Blockade.MinZ = -DreamCity::Regions::BlockadeBelow;
		Blockade.MaxZ = DreamCity::Regions::BlockadeAbove;
		for (const bool bRound : { true, false })
		{
			FShut Shut;
			Shut.Closed.Add(Blockade.Id);
			const FWorldTraffic Made(*this, [&](UDreamCityData& City, UWorld& World, UDreamCityTrafficComponent& Traffic)
			{
				City.Blockades.Add(Blockade);
				DreamCity::Regions::SetState(World, &Shut);
				Traffic.bRouteRoundBlockades = bRound;
			});
			const FDreamCityVehicleSim* Sim = Made.Traffic->GetSim();
			if (!TestNotNull(TEXT("the traffic is made"), Sim))
			{
				DreamCity::Regions::SetState(*Made.World, nullptr);
				return true;
			}
			const int32 East = LaneAt(Sim->GetGraph(), FVector(0.0, -6000.0, 0.0), FVector::ForwardVector);
			const int32 West = LaneAt(Sim->GetGraph(), FVector(0.0, -6000.0, 0.0), -FVector::ForwardVector);
			if (bRound)
			{
				TestTrue(TEXT("closed: the lanes it crosses closed to the vehicles' ways"), Sim->IsClosed(East) && Sim->IsClosed(West));
				// Opened: none.
				Shut.Closed.Reset();
				++Shut.Version;
				Made.Tick(1);
				TestTrue(TEXT("opened: nothing closed"), Sim->GetClosed() == nullptr);
			}
			else
			{
				TestTrue(TEXT("not routed round: nothing closed, they drive through it"), Sim->GetClosed() == nullptr);
			}
			DreamCity::Regions::SetState(*Made.World, nullptr);
		}
		return true;
	}
}

#endif
