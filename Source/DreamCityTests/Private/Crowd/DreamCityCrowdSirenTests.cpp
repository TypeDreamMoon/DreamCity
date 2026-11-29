// Copyright DreamMoon. All Rights Reserved.

// People and a siren (Traffic.md, Duties): with a vehicle with its siren on coming over their crossing within the crowd's
// SirenLead, nobody steps onto it, though their light lets them over; once it has gone by, they go over.

#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdSirenTests
{
	constexpr double Step = 1.0 / 30.0;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdSirenTest, "DreamCity.Life.Traffic.NobodyStepsOntoACrossingASirenComesOver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrowdSirenTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const TSharedRef<const FDreamCityLaneGraph> Lanes = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	const TSharedRef<const FDreamCityWalkGraph> Walks = MakeShared<const FDreamCityWalkGraph>(Layout.Traffic);
	const TSharedRef<const FDreamCityCrossings> Crossings = MakeShared<const FDreamCityCrossings>(Layout.Traffic, *Lanes, *Walks);
	// Nobody about but who the test puts there.
	FDreamCityCrowdSettings People;
	People.MaxPeople = 0;
	FDreamCityTrafficSettings Cars;
	Cars.MaxVehicles = 0;
	Cars.Density = 0.0;
	FDreamCityCrowdSim Crowd(Walks, Crossings, {}, People, 7);
	FDreamCityVehicleSim Traffic(Lanes, TArray<double>(), TArray<FDreamCityVehicleKind>(), Cars, 7);
	Traffic.SetKeepClear(Crossings->KeepClear(*Walks));
	const FDreamCityLaneGraph& Graph = Traffic.GetGraph();
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();

	// A crossing at lights over a lane coming into the junction near its end, the lane long enough to come up it from far
	// off; with a long sidewalk coming to its start.
	const FDreamCityCrossing* Over = nullptr;
	int32 Lane = INDEX_NONE;
	double Along = 0.0;
	int32 From = INDEX_NONE;
	int32 On = INDEX_NONE;
	for (const FDreamCityCrossing& Crossing : Crossings->GetCrossings())
	{
		for (const FDreamCityConflict& Conflict : Crossing.Conflicts)
		{
			const FDreamCityTrack& Track = Graph.GetTrack(Conflict.Track);
			if (Over || Crossing.Node == INDEX_NONE || !Track.IsLane() || Conflict.AlongTrack < 8000.0 || Track.Length - Conflict.AlongTrack > 1500.0)
			{
				continue;
			}
			int32 Coming = INDEX_NONE;
			int32 Going = INDEX_NONE;
			for (const int32 Edge : Walks->EdgesAt(Edges[Crossing.Edge].Start))
			{
				Coming = Edge != Crossing.Edge && Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Edge].Length > 2000.0 ? Edge : Coming;
			}
			for (const int32 Edge : Walks->EdgesAt(Edges[Crossing.Edge].End))
			{
				Going = Edge != Crossing.Edge && Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Edge].Length > 1000.0 ? Edge : Going;
			}
			if (Coming != INDEX_NONE && Going != INDEX_NONE)
			{
				Over = &Crossing;
				Lane = Conflict.Track;
				Along = Conflict.AlongTrack;
				From = Coming;
				On = Going;
			}
		}
	}
	if (!TestNotNull(TEXT("a crossing at lights over a long lane into a junction"), Over))
	{
		return false;
	}
	const TArray<FDreamCityViewer> Viewers = { [&] { FDreamCityViewer V; V.Location = Edges[Over->Edge].Points[0] + FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }() };
	const auto StepBoth = [&]()
	{
		Crowd.Step(Step, Viewers, &Traffic);
		TArray<FDreamCityObstacle> Obstacles;
		Crowd.GatherObstacles(Obstacles);
		Traffic.SetObstacles(MoveTemp(Obstacles));
		Traffic.Step(Step, Viewers);
	};
	// Once its light lets people over it for a good while: red for its road, 25 s of it or more left.
	for (int32 Round = 0; Round < 30 * 120; ++Round)
	{
		EDreamCitySignal Signal = EDreamCitySignal::None;
		double Left = 0.0;
		if (!Traffic.LightOf(Over->Node, Over->Road, Signal, Left) || (Signal == EDreamCitySignal::Red && Left > 25.0))
		{
			break;
		}
		StepBoth();
	}

	// An ambulance with its siren on 70 m short of the crossing, coming at 50 km/h; and a line of people coming to the
	// crossing along the sidewalk, going on over it.
	const FDreamCityAgentHandle Ambulance = Traffic.Add(Lane, FMath::Max(Along - 7000.0, 600.0), 1390.0);
	FDreamCityVehicleOrders Siren;
	Siren.bPriority = true;
	Traffic.SetOrders(Ambulance, Siren);
	// The traffic knows where it comes, as of its next step, before anyone asks.
	Traffic.Step(Step, Viewers);
	const FDreamCityWalkEdge& Onward = Edges[On];
	const double Goal = Onward.Start == Edges[Over->Edge].End ? 600.0 : Onward.Length - 600.0;
	const FDreamCityWalkEdge& Sidewalk = Edges[From];
	const bool bToEnd = Sidewalk.End == Edges[Over->Edge].Start;
	int32 Line = 0;
	for (double Back = 150.0; Back + 150.0 < Sidewalk.Length && Line < 8; Back += 150.0)
	{
		FDreamCityPersonPlace Place;
		Place.Edge = From;
		Place.bForward = bToEnd;
		Place.Distance = bToEnd ? Sidewalk.Length - Back : Back;
		Crowd.SetGoal(Crowd.Add(Place), On, Goal);
		++Line;
	}
	const double Half = Edges[Over->Edge].Width * 0.5 + 50.0;
	int32 SteppedOnComing = 0;
	int32 WentOverAfter = 0;
	bool bWasComing = false;
	bool bGone = false;
	for (int32 Round = 0; Round < 30 * 30; ++Round)
	{
		StepBoth();
		bool bComing = false;
		for (const FDreamCityConflict& Conflict : Over->Conflicts)
		{
			bComing |= Traffic.PriorityComing(Conflict.Track, Conflict.AlongTrack - Half, Conflict.AlongTrack + Half, People.SirenLead);
		}
		bWasComing |= bComing;
		bGone |= bWasComing && !bComing;
		Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			if (Person.Previous.Edge != Person.Place.Edge && Person.Place.Edge == Over->Edge)
			{
				SteppedOnComing += bComing ? 1 : 0;
				WentOverAfter += bGone ? 1 : 0;
			}
		});
	}
	TestTrue(TEXT("the siren comes over the crossing within the lead, and goes by"), bWasComing && bGone);
	TestEqual(TEXT("nobody steps onto it while it comes"), SteppedOnComing, 0);
	TestTrue(FString::Printf(TEXT("once it has gone by they go over: %d of %d"), WentOverAfter, Line), WentOverAfter >= Line / 2);
	return true;
}
}

#endif
