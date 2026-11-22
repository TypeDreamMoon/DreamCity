// Copyright DreamMoon. All Rights Reserved.

// The city's traffic as numbers: vehicles keep their distance and never go back, keep near the limit and move; the lights let
// one road into a junction at a time and nobody crosses a stop line on red, and a road's light says what it shows and until
// when; the same seed and viewers make the same traffic,
// another seed other traffic; vehicles come round the viewers where none sees them and go where none does; a vehicle
// driving off the edge of the city is gone; and a policy chooses which way vehicles turn, the traffic's own back once it is
// taken away.

#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityVehicleSimTests
{
	constexpr double Step = 1.0 / 30.0;

	/** Smaller than a game's, for a city 400 m by 300 m. */
	FDreamCityTrafficSettings Settings()
	{
		FDreamCityTrafficSettings Out;
		Out.MaxVehicles = 60;
		Out.Density = 30.0;
		Out.SpawnRadius = 15000.0;
		Out.MinSpawnDistance = 3000.0;
		Out.DespawnRadius = 18000.0;
		Out.ViewDistance = 20000.0;
		return Out;
	}

	/** A viewer at a point, looking along +X, 90 degrees across. */
	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}

	TSharedRef<const FDreamCityLaneGraph> GraphOf(const FDreamCityLayout& Layout)
	{
		return MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	}

	/** Where a vehicle's back is: on its track, or past the end of the one behind it when it is coming off it. */
	double BackOn(const FDreamCityVehicleSim& Sim, const FDreamCityVehicle& Vehicle, const int32 Track)
	{
		const double Back = Vehicle.Place.Distance - Sim.GetKinds()[Vehicle.Kind].Length;
		return Vehicle.Place.Track == Track ? Back : Sim.GetGraph().GetTrack(Track).Length + Back;
	}
}

namespace DreamCityVehicleSimTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimTurnSpeedTest, "DreamCity.Traffic.Sim.ATurnIsTakenNoFasterThanItsTightestBendAllows",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimTurnSpeedTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const FDreamCityTrafficSettings Rules = Settings();
	const FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Rules, 7);
	int32 Turns = 0;
	int32 Slowed = 0;
	int32 Faster = 0;
	for (int32 Track = 0; Track < Sim.GetGraph().GetTracks().Num(); ++Track)
	{
		const FDreamCityTrack& Way = Sim.GetGraph().GetTrack(Track);
		if (Way.IsLane() || Way.Turn == EDreamCityTurn::Straight || Way.Turn == EDreamCityTurn::UTurn)
		{
			continue;
		}
		++Turns;
		double Tightest = TNumericLimits<double>::Max();
		for (int32 Index = 1; Index + 1 < Way.Points.Num(); ++Index)
		{
			const FVector2D A(Way.Points[Index - 1]);
			const FVector2D B(Way.Points[Index]);
			const FVector2D C(Way.Points[Index + 1]);
			const double Twice = FMath::Abs(FVector2D::CrossProduct(B - A, C - A));
			if (Twice > UE_KINDA_SMALL_NUMBER)
			{
				Tightest = FMath::Min(Tightest, FVector2D::Distance(A, B) * FVector2D::Distance(B, C) * FVector2D::Distance(C, A) / (2.0 * Twice));
			}
		}
		const double Allowed = FMath::Sqrt(Rules.TurnLateral * Tightest);
		Slowed += Sim.LimitOf(Track) < Rules.TurnSpeed - 1.0 ? 1 : 0;
		Faster += Sim.LimitOf(Track) > Allowed + 1.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("turns through the grid's junctions (%d)"), Turns), Turns > 10);
	TestEqual(TEXT("none taken faster than its tightest bend allows"), Faster, 0);
	TestTrue(FString::Printf(TEXT("the tight ones slower than a turn's speed (%d)"), Slowed), Slowed > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimDistanceTest, "DreamCity.Traffic.Sim.VehiclesKeepTheirDistanceAndNeverGoBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimDistanceTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 7);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Sim.Populate(Viewers);
	if (!TestTrue(TEXT("the lanes round the viewer fill with traffic"), Sim.GetVehicles().Num() > 10))
	{
		return true;
	}

	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	int32 Overlaps = 0;
	int32 Backwards = 0;
	int32 Speeding = 0;
	int32 Jumps = 0;
	double Travelled = 0.0;
	for (int32 Round = 0; Round < 3600; ++Round)
	{
		Sim.Step(Step, Viewers);
		// Every vehicle's back ahead of the front of the one behind it, on every track its back or front is on.
		TMap<int32, TArray<TPair<double, double>>> Spans;
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			Spans.FindOrAdd(Vehicle.Place.Track).Emplace(BackOn(Sim, Vehicle, Vehicle.Place.Track), Vehicle.Place.Distance);
			if (Vehicle.Place.Behind != INDEX_NONE && Vehicle.Place.Distance < Sim.GetKinds()[Vehicle.Kind].Length)
			{
				Spans.FindOrAdd(Vehicle.Place.Behind).Emplace(BackOn(Sim, Vehicle, Vehicle.Place.Behind), Graph.GetTrack(Vehicle.Place.Behind).Length + Vehicle.Place.Distance);
			}
		});
		for (TPair<int32, TArray<TPair<double, double>>>& Track : Spans)
		{
			Track.Value.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Value < B.Value; });
			for (int32 Index = 1; Index < Track.Value.Num(); ++Index)
			{
				Overlaps += Track.Value[Index].Key < Track.Value[Index - 1].Value - 1.0 ? 1 : 0;
			}
		}
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			if (Vehicle.Previous.Track == Vehicle.Place.Track)
			{
				Backwards += Vehicle.Place.Distance < Vehicle.Previous.Distance - 0.001 ? 1 : 0;
				Travelled += Vehicle.Place.Distance - Vehicle.Previous.Distance;
			}
			else
			{
				// Only ever on to a track that follows, or the one after that.
				bool bFollows = Graph.NextOf(Vehicle.Previous.Track).Contains(Vehicle.Place.Track);
				for (const int32 Between : Graph.NextOf(Vehicle.Previous.Track))
				{
					bFollows |= Graph.NextOf(Between).Contains(Vehicle.Place.Track);
				}
				Jumps += bFollows ? 0 : 1;
			}
			Speeding += Vehicle.Speed > 50.0 / 3.6 * 100.0 * 1.15 ? 1 : 0;
		});
	}
	TestEqual(TEXT("no vehicle ever runs into the one ahead"), Overlaps, 0);
	TestEqual(TEXT("none goes back"), Backwards, 0);
	TestEqual(TEXT("each goes on only to what follows its track"), Jumps, 0);
	TestEqual(TEXT("none goes much faster than the limit"), Speeding, 0);
	TestTrue(FString::Printf(TEXT("and the traffic moves: %.0f m in two minutes"), Travelled / 100.0), Travelled > 100000.0 * 10);
	TestTrue(TEXT("no more vehicles than allowed"), Sim.GetVehicles().Num() <= Settings().MaxVehicles);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimLightsTest, "DreamCity.Traffic.Sim.LightsLetOneRoadInAtATimeAndRedIsNotCrossed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimLightsTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 3);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	TestEqual(TEXT("the grid's four crossings are run by lights"), Sim.GetSignalled().Num(), 4);

	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Sim.Populate(Viewers);
	int32 TwoOpen = 0;
	int32 RunRed = 0;
	int32 Entered = 0;
	TSet<int32> Seen;
	for (int32 Round = 0; Round < 3600; ++Round)
	{
		// The lights as they are at the step's start, by movement track.
		TMap<int32, EDreamCitySignal> Before;
		for (int32 Track = Graph.NumLanes(); Track < Graph.GetTracks().Num(); ++Track)
		{
			Before.Add(Track, Sim.SignalOf(Track));
		}
		for (const TPair<int32, TArray<int32>>& Junction : Sim.GetSignalled())
		{
			TSet<int32> Open;
			for (int32 Track = Graph.NumLanes(); Track < Graph.GetTracks().Num(); ++Track)
			{
				const EDreamCitySignal Signal = Before[Track];
				if (Graph.GetTrack(Track).Node == Junction.Key && (Signal == EDreamCitySignal::Green || Signal == EDreamCitySignal::Yellow))
				{
					Open.Add(Graph.GetTrack(Graph.PreviousOf(Track)[0]).FromNode);
				}
				Seen.Add(int32(Signal));
			}
			TwoOpen += Open.Num() > 1 ? 1 : 0;
		}
		TArray<FDreamCityVehiclePlace> Was;
		Sim.GetVehicles().ForEach([&Was](const int32, const FDreamCityVehicle& Vehicle) { Was.Add(Vehicle.Place); });
		Sim.Step(Step, Viewers);
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			// Over a stop line at lights, from short of it: only on green or yellow for the way it goes.
			const FDreamCityTrack& From = Graph.GetTrack(Vehicle.Previous.Track);
			const bool bCrossed = From.IsLane() && From.StopAt >= 0.0 && Vehicle.Previous.Distance < From.StopAt
				&& (Vehicle.Place.Track != Vehicle.Previous.Track || Vehicle.Place.Distance >= From.StopAt);
			const int32 Way = Vehicle.Place.Track == Vehicle.Previous.Track ? Vehicle.NextMovement : Vehicle.Place.Track;
			if (bCrossed && Way != INDEX_NONE && Before.FindRef(Way) != EDreamCitySignal::None)
			{
				++Entered;
				RunRed += Before.FindRef(Way) == EDreamCitySignal::Red ? 1 : 0;
			}
		});
	}
	TestEqual(TEXT("never two roads into a junction open at once"), TwoOpen, 0);
	TestTrue(TEXT("every light shows green, yellow and red in turn"), Seen.Contains(int32(EDreamCitySignal::Green)) && Seen.Contains(int32(EDreamCitySignal::Yellow)) && Seen.Contains(int32(EDreamCitySignal::Red)));
	TestTrue(FString::Printf(TEXT("traffic goes through the lights: %d times"), Entered), Entered > 20);
	TestEqual(TEXT("and never from short of the line on red"), RunRed, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimRoadLightTest, "DreamCity.Traffic.Sim.ARoadsLightSaysWhatItShowsAndUntilWhen",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimRoadLightTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 3);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	EDreamCitySignal Signal = EDreamCitySignal::None;
	double For = 0.0;
	TestFalse(TEXT("no light for a road that does not come in"), Sim.LightOf(Sim.GetSignalled().CreateConstIterator().Key(), INDEX_NONE, Signal, For));

	struct FRoad
	{
		int32 Node = INDEX_NONE;
		int32 From = INDEX_NONE;
		EDreamCitySignal Shown = EDreamCitySignal::None;
		double Until = 0.0;
	};
	TArray<FRoad> Roads;
	for (const TPair<int32, TArray<int32>>& Junction : Sim.GetSignalled())
	{
		for (const int32 From : Junction.Value)
		{
			Roads.Add({ Junction.Key, From });
		}
	}
	int32 Disagree = 0;
	int32 Changes = 0;
	int32 Untimely = 0;
	for (int32 Round = 0; Round < 30 * 120; ++Round)
	{
		for (FRoad& Road : Roads)
		{
			if (!Sim.LightOf(Road.Node, Road.From, Signal, For))
			{
				++Disagree;
				continue;
			}
			// What every movement from the road shows.
			for (int32 Track = Graph.NumLanes(); Track < Graph.GetTracks().Num(); ++Track)
			{
				if (Graph.GetTrack(Track).Node == Road.Node && Graph.GetTrack(Graph.PreviousOf(Track)[0]).FromNode == Road.From && Sim.SignalOf(Track) != Signal)
				{
					++Disagree;
				}
			}
			if (Round > 0 && Signal != Road.Shown)
			{
				++Changes;
				Untimely += FMath::Abs(Sim.GetTime() - Road.Until) > Step + 1e-6 ? 1 : 0;
			}
			if (Round == 0 || Signal != Road.Shown)
			{
				Road.Shown = Signal;
				Road.Until = Sim.GetTime() + For;
			}
		}
		Sim.Step(Step, {});
	}
	TestEqual(TEXT("a road's light is what its movements show"), Disagree, 0);
	TestTrue(FString::Printf(TEXT("the lights change: %d times"), Changes), Changes > Roads.Num() * 4);
	TestEqual(TEXT("each when it said it would"), Untimely, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimSameTest, "DreamCity.Traffic.Sim.TheSameSeedAndViewersMakeTheSameTraffic",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimSameTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const TSharedRef<const FDreamCityLaneGraph> Graph = GraphOf(Layout);
	const auto Run = [&](const uint64 Seed)
	{
		FDreamCityVehicleSim Sim(Graph, {}, {}, Settings(), Seed);
		TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(-15000.0, 0.0, 1000.0)) };
		Sim.Populate(Viewers);
		for (int32 Round = 0; Round < 1800; ++Round)
		{
			// A viewer walking east across the city, turning to look about as it goes.
			Viewers[0].Location.X += 30000.0 / 1800.0;
			Viewers[0].Forward = FRotator(0.0, Round * 0.5, 0.0).Vector();
			Sim.Step(Step, Viewers);
		}
		return Sim.Digest();
	};
	const uint32 First = Run(5);
	TestEqual(TEXT("two runs with the same seed and viewers end the same"), Run(5), First);
	TestNotEqual(TEXT("another seed, other traffic"), Run(6), First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimPopulationTest, "DreamCity.Traffic.Sim.TrafficComesAndGoesWhereNoViewerSeesIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimPopulationTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const FDreamCityTrafficSettings Rules = Settings();
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Rules, 9);
	TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };

	Sim.Step(Step, {});
	TestEqual(TEXT("with no viewer nothing comes"), Sim.GetVehicles().Num(), 0);

	Sim.Populate(Viewers);
	TestTrue(FString::Printf(TEXT("filled at once round a viewer: %d of %d asked for"), Sim.GetVehicles().Num(), Sim.GetTarget()),
		Sim.GetTarget() > 0 && Sim.GetVehicles().Num() >= Sim.GetTarget() * 3 / 4 && Sim.GetVehicles().Num() <= Sim.GetTarget());
	bool bWithin = true;
	Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle&)
	{
		bWithin &= FVector::Dist(Sim.TransformOf(Slot, 1.0).GetLocation(), Viewers[0].Location) <= Rules.SpawnRadius + 100.0;
	});
	TestTrue(TEXT("within the spawn radius"), bWithin);

	// The viewer goes far off: everything it no longer sees, out of reach, goes.
	Viewers[0].Location = FVector(200000.0, 0.0, 1000.0);
	for (int32 Round = 0; Round < 30; ++Round)
	{
		Sim.Step(Step, Viewers);
	}
	TestEqual(TEXT("with the viewer far off, the traffic goes"), Sim.GetVehicles().Num(), 0);

	// And back: new vehicles come, a few a step, never where it looks nor right by it.
	Viewers[0].Location = FVector(0.0, 0.0, 1000.0);
	int32 SeenComing = 0;
	int32 Near = 0;
	uint32 Known = 0;
	for (int32 Round = 0; Round < 300; ++Round)
	{
		Sim.Step(Step, Viewers);
		Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
		{
			if (Vehicle.Number >= Known)
			{
				const FVector Where = Sim.TransformOf(Slot, 1.0).GetLocation();
				SeenComing += DreamCity::Agents::IsSeen(Where, 0.0, Viewers, Rules.ViewDistance) ? 1 : 0;
				Near += FVector::Dist(Where, Viewers[0].Location) < Rules.MinSpawnDistance - 500.0 ? 1 : 0;
			}
		});
		Sim.GetVehicles().ForEach([&Known](const int32, const FDreamCityVehicle& Vehicle) { Known = FMath::Max(Known, Vehicle.Number + 1); });
	}
	TestTrue(FString::Printf(TEXT("traffic comes back round the viewer: %d"), Sim.GetVehicles().Num()), Sim.GetVehicles().Num() > 10);
	TestEqual(TEXT("none comes where the viewer looks"), SeenComing, 0);
	TestEqual(TEXT("nor right by it"), Near, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimObstacleTest, "DreamCity.Traffic.Sim.TrafficStopsBehindWhatIsInItsLane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimObstacleTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 2);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	// The longest lane, a vehicle at its start and a car stood across it halfway along.
	int32 Lane = 0;
	for (int32 Track = 1; Track < Graph.NumLanes(); ++Track)
	{
		Lane = Graph.GetTrack(Track).Length > Graph.GetTrack(Lane).Length ? Track : Lane;
	}
	const double Halfway = Graph.GetTrack(Lane).Length * 0.5;
	const FDreamCityAgentHandle Vehicle = Sim.Add(Lane, 500.0, 0.0);
	Sim.SetObstacles({ { Lane, Halfway + 225.0, 450.0, 0.0 } });
	for (int32 Round = 0; Round < 900; ++Round)
	{
		Sim.Step(Step, {});
	}
	const FDreamCityVehicle* Stopped = Sim.GetVehicles().Find(Vehicle);
	if (!TestNotNull(TEXT("the vehicle is there"), Stopped))
	{
		return true;
	}
	TestTrue(FString::Printf(TEXT("it stopped behind what is in its lane: %.0f cm short of it"), Halfway - 225.0 - Stopped->Place.Distance),
		Stopped->Place.Track == Lane && Stopped->Place.Distance < Halfway - 225.0 && Stopped->Place.Distance > Halfway - 225.0 - 600.0);
	TestTrue(TEXT("and stands"), Stopped->Speed < 10.0);

	Sim.SetObstacles({});
	for (int32 Round = 0; Round < 150; ++Round)
	{
		Sim.Step(Step, {});
	}
	const FDreamCityVehicle* Going = Sim.GetVehicles().Find(Vehicle);
	TestTrue(TEXT("once it is gone, the vehicle goes on"), Going && (Going->Place.Track != Lane || Going->Place.Distance > Halfway));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimKeepClearTest, "DreamCity.Traffic.Sim.AVehicleWaitsShortOfACrossingRatherThanStandOnIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimKeepClearTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 5);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	int32 Lane = 0;
	for (int32 Track = 1; Track < Graph.NumLanes(); ++Track)
	{
		Lane = Graph.GetTrack(Track).Length > Graph.GetTrack(Lane).Length ? Track : Lane;
	}
	// A crossing over the longest lane 50 m along it, and a vehicle standing just past it: too near past it for one coming up
	// behind to stand behind it and clear the crossing.
	const TArray<FDreamCityTrackSpan> Crossing = { { Lane, 5000.0, 5400.0 } };
	Sim.SetKeepClear(Crossing);
	const FDreamCityAgentHandle Stood = Sim.Add(Lane, 6000.0, 0.0);
	Sim.SetExternal(Stood, true);
	const FDreamCityAgentHandle Behind = Sim.Add(Lane, 800.0, 0.0);
	const double Length = Sim.GetKinds()[0].Length;
	bool bOnIt = false;
	for (int32 Round = 0; Round < 30 * 30; ++Round)
	{
		Sim.Step(Step, {});
		const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Behind);
		bOnIt |= Vehicle && Vehicle->Speed < 10.0 && Vehicle->Place.Distance > 5000.0 && Vehicle->Place.Distance - Length < 5400.0;
	}
	const FDreamCityVehicle* Waiting = Sim.GetVehicles().Find(Behind);
	if (!TestNotNull(TEXT("the vehicle behind"), Waiting))
	{
		return true;
	}
	TestTrue(FString::Printf(TEXT("it waits short of the crossing: its front %.0f cm short of it"), 5000.0 - Waiting->Place.Distance),
		Waiting->Place.Track == Lane && Waiting->Place.Distance <= 5000.0 && Waiting->Place.Distance > 5000.0 - 1000.0 && Waiting->Speed < 10.0);
	TestFalse(TEXT("and never stood on it"), bOnIt);

	// The one in front gone on: it goes over the crossing, to stand behind it past it.
	Sim.Advance(Stood, 3000.0, 0.0);
	for (int32 Round = 0; Round < 30 * 20; ++Round)
	{
		Sim.Step(Step, {});
	}
	const FDreamCityVehicle* Over = Sim.GetVehicles().Find(Behind);
	TestTrue(TEXT("with room past it, it goes over"), Over && Over->Place.Track == Lane && Over->Place.Distance - Length > 5400.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimKeepClearOutTest, "DreamCity.Traffic.Sim.AVehicleGoesIntoAJunctionOnlyWithRoomPastTheCrossingOnItsWayOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimKeepClearOutTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 6);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	// A lane to a junction with lights, a way through it, and the long lane it leads out onto.
	int32 Lane = INDEX_NONE;
	int32 Movement = INDEX_NONE;
	int32 Out = INDEX_NONE;
	for (int32 Track = 0; Track < Graph.NumLanes() && Lane == INDEX_NONE; ++Track)
	{
		const FDreamCityTrack& In = Graph.GetTrack(Track);
		if (In.bLeaves || In.StopAt < 0.0 || In.Length < 3000.0)
		{
			continue;
		}
		for (const int32 Through : Graph.NextOf(Track))
		{
			const TConstArrayView<int32> Onto = Graph.NextOf(Through);
			if (!Onto.IsEmpty() && !Graph.GetTrack(Onto[0]).bLeaves && Graph.GetTrack(Onto[0]).Length > 4000.0 && Graph.GetTrack(Onto[0]).Node != In.Node)
			{
				Lane = Track;
				Movement = Through;
				Out = Onto[0];
				break;
			}
		}
	}
	if (!TestTrue(TEXT("a lane, a way through a junction with lights, and the lane out"), Lane != INDEX_NONE))
	{
		return true;
	}
	// The crossing where the way out begins, and a vehicle standing on the way out with room behind it for one more, but not
	// past the crossing.
	const TArray<FDreamCityTrackSpan> Crossing = { { Out, -50.0, 350.0 } };
	Sim.SetKeepClear(Crossing);
	const double Length = Sim.GetKinds()[0].Length;
	const FDreamCityAgentHandle Stood = Sim.Add(Out, 800.0 + Length, 0.0);
	Sim.SetExternal(Stood, true);
	const double Line = Graph.GetTrack(Lane).StopAt;
	const FDreamCityAgentHandle Coming = Sim.Add(Lane, Line - 300.0, 0.0);
	TestTrue(TEXT("sent through the junction onto the way out"), Sim.SetWay(Coming, { Lane, Movement, Out }, 6000.0));
	bool bGreen = false;
	bool bInto = false;
	for (int32 Round = 0; Round < 30 * 120; ++Round)
	{
		Sim.Step(Step, {});
		const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Coming);
		bGreen |= Vehicle && Vehicle->Place.Track == Lane && Sim.SignalOf(Movement) == EDreamCitySignal::Green;
		bInto |= Vehicle && Vehicle->Place.Track != Lane;
	}
	TestTrue(TEXT("its light went green while it waited"), bGreen);
	TestFalse(TEXT("but it never went into the junction: past the crossing on the way out there was no room for it"), bInto);

	// The one on the way out gone on: on its next green, it goes.
	Sim.Advance(Stood, 3000.0, 0.0);
	bool bWent = false;
	for (int32 Round = 0; Round < 30 * 120 && !bWent; ++Round)
	{
		Sim.Step(Step, {});
		const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Coming);
		bWent = Vehicle && Vehicle->Place.Track != Lane;
	}
	TestTrue(TEXT("with room past the crossing, it goes"), bWent);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimExternalTest, "DreamCity.Traffic.Sim.AVehicleToldFromOutsideIsFollowedAndGivenItsSpeed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimExternalTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 4);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	int32 Lane = 0;
	for (int32 Track = 1; Track < Graph.NumLanes(); ++Track)
	{
		Lane = Graph.GetTrack(Track).Length > Graph.GetTrack(Lane).Length ? Track : Lane;
	}
	// A vehicle whose body is somewhere else holds still where it was last told, and one behind it stops behind it.
	const FDreamCityAgentHandle Body = Sim.Add(Lane, 6000.0, 0.0);
	const FDreamCityAgentHandle Behind = Sim.Add(Lane, 800.0, 0.0);
	TestTrue(TEXT("a vehicle's place can be told from outside"), Sim.SetExternal(Body, true));
	for (int32 Round = 0; Round < 600; ++Round)
	{
		Sim.Step(Step, {});
	}
	const FDreamCityVehicle* Told = Sim.GetVehicles().Find(Body);
	const FDreamCityVehicle* Follower = Sim.GetVehicles().Find(Behind);
	if (!TestTrue(TEXT("both are there"), Told && Follower))
	{
		return true;
	}
	TestEqual(TEXT("the traffic moves it no further itself"), Told->Place.Distance, 6000.0);
	TestTrue(TEXT("but says it should go, nothing being ahead of it"), Told->Command > 100.0);
	TestTrue(TEXT("and the one behind stops behind it"), Follower->Place.Distance < 6000.0 - 450.0 && Follower->Speed < 10.0);

	// Told where its body is: how far along its way, how far off it, and moved on that far.
	FVector Along;
	const FVector Ahead = Graph.PointAt(Lane, 6500.0, &Along);
	const FVector Aside = Ahead + FVector::CrossProduct(FVector::UpVector, Along).GetSafeNormal() * 80.0;
	double Measured = 0.0;
	double Off = 0.0;
	TestTrue(TEXT("a point by its way is measured"), Sim.Measure(Body, Aside, 300.0, 2000.0, Measured, Off));
	TestTrue(FString::Printf(TEXT("5 m on and 80 cm off: %.0f, %.0f"), Measured, Off), FMath::IsNearlyEqual(Measured, 500.0, 2.0) && FMath::IsNearlyEqual(Off, 80.0, 2.0));
	TestTrue(TEXT("and it is moved on as far"), Sim.Advance(Body, Measured, 700.0) && FMath::IsNearlyEqual(Sim.GetVehicles().Find(Body)->Place.Distance, 6500.0, 0.01));

	// The way ahead it steers by, a metre apart, on over the junction it will cross.
	TArray<FVector> Way;
	Sim.WayAhead(Body, 30000.0, 100.0, Way);
	TestTrue(TEXT("the way ahead starts at its front"), !Way.IsEmpty() && Way[0].Equals(Graph.PointAt(Lane, 6500.0), 0.1));
	bool bEven = Way.Num() > 2;
	for (int32 Index = 1; Index < Way.Num(); ++Index)
	{
		bEven &= FVector::Dist(Way[Index - 1], Way[Index]) <= 100.5;
	}
	TestTrue(TEXT("a metre apart at most"), bEven);
	TestTrue(TEXT("and goes past the end of its lane"), Way.Num() * 100.0 > Graph.GetTrack(Lane).Length - 6500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimEdgeTest, "DreamCity.Traffic.Sim.AVehicleDrivingOffTheEdgeOfTheCityIsGone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimEdgeTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 1);
	int32 Leaving = INDEX_NONE;
	for (int32 Track = 0; Track < Sim.GetGraph().NumLanes(); ++Track)
	{
		if (Sim.GetGraph().GetTrack(Track).bLeaves)
		{
			Leaving = Track;
			break;
		}
	}
	if (!TestTrue(TEXT("the grid has a lane out of the city"), Leaving != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityAgentHandle Vehicle = Sim.Add(Leaving, Sim.GetGraph().GetTrack(Leaving).Length - 600.0, 1000.0);
	TestTrue(TEXT("a vehicle is put near its end"), Sim.GetVehicles().IsAlive(Vehicle));
	for (int32 Round = 0; Round < 60; ++Round)
	{
		Sim.Step(Step, {});
	}
	TestFalse(TEXT("and has driven off the edge of the city"), Sim.GetVehicles().IsAlive(Vehicle));
	return true;
}
}

namespace DreamCityVehicleSimTests
{
	/** Always the last way out of a lane, asked of every vehicle by its own. */
	class FLastWay final : public IDreamCityTrafficPolicy
	{
	public:
		int32 Asked = 0;
		int32 Unknown = 0;

		virtual int32 ChooseTurn(const FDreamCityVehicleSim& Traffic, const FDreamCityTurnChoice& Choice, FDreamCityRandom& Random) override
		{
			++Asked;
			Unknown += !Choice.Vehicle || Choice.Movements.Num() != Choice.Weights.Num() || Choice.Movements.IsEmpty() ? 1 : 0;
			return Choice.Movements.Num() - 1;
		}
	};

	/** Of the vehicles on lanes with a choice ahead, how many take the last way out. */
	TPair<int32, int32> TakingTheLastWay(const FDreamCityVehicleSim& Sim)
	{
		int32 Choosing = 0;
		int32 Last = 0;
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const TConstArrayView<int32> Ways = Sim.GetGraph().NextOf(Vehicle.Place.Track);
			if (Sim.GetGraph().GetTrack(Vehicle.Place.Track).IsLane() && Ways.Num() > 1 && Vehicle.NextMovement != INDEX_NONE)
			{
				++Choosing;
				Last += Vehicle.NextMovement == Ways.Last() ? 1 : 0;
			}
		});
		return { Choosing, Last };
	}
}

namespace DreamCityVehicleSimTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVehicleSimPolicyTest, "DreamCity.Traffic.Sim.APolicyChoosesWhichWayVehiclesTurn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVehicleSimPolicyTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(GraphOf(Layout), {}, {}, Settings(), 7);
	const TSharedRef<FLastWay> Policy = MakeShared<FLastWay>();
	Sim.SetPolicy(Policy);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Sim.Populate(Viewers);
	for (int32 Round = 0; Round < 30 * 60; ++Round)
	{
		Sim.Step(Step, Viewers);
	}
	const TPair<int32, int32> Told = TakingTheLastWay(Sim);
	TestTrue(FString::Printf(TEXT("asked for every vehicle as it came onto a lane: %d times"), Policy->Asked), Policy->Asked > Sim.GetVehicles().Num());
	TestEqual(TEXT("and told who and what the ways are each time"), Policy->Unknown, 0);
	TestTrue(FString::Printf(TEXT("vehicles with a choice ahead, all taking the last way: %d of %d"), Told.Value, Told.Key), Told.Key > 5 && Told.Value == Told.Key);

	// Taken away, the traffic's own choices come back: by how traffic tends to go on, not always the last way.
	Sim.SetPolicy(nullptr);
	for (int32 Round = 0; Round < 30 * 120; ++Round)
	{
		Sim.Step(Step, Viewers);
	}
	const TPair<int32, int32> Own = TakingTheLastWay(Sim);
	TestTrue(FString::Printf(TEXT("its own again: %d of %d take the last way"), Own.Value, Own.Key), Own.Key > 5 && Own.Value < Own.Key);
	return true;
}
}

#endif
