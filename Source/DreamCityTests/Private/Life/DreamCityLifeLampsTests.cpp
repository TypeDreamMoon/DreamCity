// Copyright DreamMoon. All Rights Reserved.

// A vehicle's lamps, as the traffic lights them: its brake lights as it brakes and while it stands, kept on a little after a
// touch of the brakes; its turn signals for the way it turns at the junction ahead, and before and while it moves over to the
// lane beside -- kept over a save, and the same for the same seed.

#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialFunction.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeLampsTests
{
	namespace Bit = DreamCity::Traffic::VehicleFlags;

	constexpr double Step = 1.0 / 30.0;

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

	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}

	bool Braking(const FDreamCityVehicle& Vehicle)
	{
		return (Vehicle.Lamps & Bit::Brake) != 0u;
	}

	/** The avenue's eastbound lane by the kerb, west of the junction: the one with a lane on its left and none on its right. */
	int32 KerbLane(const FDreamCityLaneGraph& Graph)
	{
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			const FDreamCityTrack& Lane = Graph.GetTrack(Track);
			FVector Along;
			const FVector Middle = Graph.PointAt(Track, Lane.Length * 0.5, &Along);
			if (Lane.Left != INDEX_NONE && Lane.Right == INDEX_NONE && Along.X > 0.9 && Middle.X < -2000.0)
			{
				return Track;
			}
		}
		return INDEX_NONE;
	}

	/** Something standing in the kerb lane 60 m in, and a vehicle coming up behind it that will want to pass. */
	FDreamCityObstacle StandingIn(const int32 Kerb)
	{
		FDreamCityObstacle Standing;
		Standing.Track = Kerb;
		Standing.Distance = 6450.0;
		Standing.Length = 450.0;
		return Standing;
	}

	const FDreamCityVehicle* VehicleNumbered(const FDreamCityVehicleSim& Sim, const uint32 Number)
	{
		const FDreamCityVehicle* Found = nullptr;
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle) { Found = Vehicle.Number == Number ? &Vehicle : Found; });
		return Found;
	}
}

namespace DreamCityLifeLampsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampsBrakeTest, "DreamCity.Life.Lamps.ABrakingVehicleShowsItsBrakeLights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampsBrakeTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 11);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Sim.Populate(Viewers);
	if (!TestTrue(TEXT("the lanes round the viewer fill with traffic"), Sim.GetVehicles().Num() > 10))
	{
		return true;
	}
	int32 Slowing = 0;
	int32 SlowingDark = 0;
	int32 Standing = 0;
	int32 StandingDark = 0;
	int32 AtRed = 0;
	int32 Going = 0;
	int32 GoingLit = 0;
	int32 Touches = 0;
	int32 Short = 0;
	// When each vehicle's brake lights came on, by its number; and whether it was there at the start.
	TMap<uint32, double> LitAt;
	for (int32 Round = 0; Round < 30 * 90; ++Round)
	{
		TMap<uint32, bool> Was;
		Sim.GetVehicles().ForEach([&Was](const int32, const FDreamCityVehicle& Vehicle) { Was.Add(Vehicle.Number, Braking(Vehicle)); });
		Sim.Step(Step, Viewers);
		const double Now = Sim.GetTime();
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const bool* Before = Was.Find(Vehicle.Number);
			if (!Before)
			{
				return;
			}
			const bool bLit = Braking(Vehicle);
			// Slowing hard or standing, lit.
			if (Vehicle.Acceleration < -100.0)
			{
				++Slowing;
				SlowingDark += bLit ? 0 : 1;
			}
			if (Vehicle.Speed < 10.0)
			{
				++Standing;
				StandingDark += bLit ? 0 : 1;
				const FDreamCityTrack& On = Sim.GetGraph().GetTrack(Vehicle.Place.Track);
				const bool bByLine = On.IsLane() && On.StopAt >= 0.0 && Vehicle.Place.Distance > On.StopAt - 600.0;
				AtRed += bByLine && Vehicle.NextMovement != INDEX_NONE && Sim.SignalOf(Vehicle.NextMovement) == EDreamCitySignal::Red && bLit ? 1 : 0;
			}
			// Going on well, no longer slowing and lit long enough: dark again.
			if (Vehicle.Speed > 300.0 && Vehicle.Acceleration > -10.0 && bLit && Now - Vehicle.BrakeSince > 0.4 + Step)
			{
				++GoingLit;
			}
			Going += Vehicle.Speed > 300.0 ? 1 : 0;
			// Every time they come on, they stay on 0.4 s at least.
			if (bLit && !*Before)
			{
				LitAt.Add(Vehicle.Number, Now);
				++Touches;
			}
			else if (!bLit && *Before)
			{
				const double* Since = LitAt.Find(Vehicle.Number);
				Short += Since && Now - *Since < 0.4 - UE_KINDA_SMALL_NUMBER ? 1 : 0;
			}
		});
	}
	TestTrue(FString::Printf(TEXT("vehicles slow hard (%d steps)"), Slowing), Slowing > 100);
	TestEqual(TEXT("and every one slowing hard shows its brake lights"), SlowingDark, 0);
	TestTrue(FString::Printf(TEXT("vehicles stand (%d steps)"), Standing), Standing > 100);
	TestEqual(TEXT("and every one standing shows them"), StandingDark, 0);
	TestTrue(FString::Printf(TEXT("some stand at the line of a red light, lit (%d steps)"), AtRed), AtRed > 30);
	TestTrue(FString::Printf(TEXT("vehicles go on (%d steps)"), Going), Going > 1000);
	TestEqual(TEXT("going on, no longer slowing, their brake lights go out"), GoingLit, 0);
	TestTrue(FString::Printf(TEXT("brake lights come on again and again (%d times)"), Touches), Touches > 20);
	TestEqual(TEXT("and stay on 0.4 s at least each time"), Short, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampsTurnTest, "DreamCity.Life.Lamps.AVehicleSignalsTheWayItTurnsAtTheJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampsTurnTest::RunTest(const FString& Parameters)
{
	using DreamCity::Traffic::TurnSignalOf;
	TestEqual(TEXT("left, the left signal"), int32(TurnSignalOf(EDreamCityTurn::Left, true)), int32(Bit::TurnLeft));
	TestEqual(TEXT("right, the right"), int32(TurnSignalOf(EDreamCityTurn::Right, false)), int32(Bit::TurnRight));
	TestEqual(TEXT("on straight, none"), int32(TurnSignalOf(EDreamCityTurn::Straight, true)), 0);
	TestEqual(TEXT("turning back where traffic keeps right, the left"), int32(TurnSignalOf(EDreamCityTurn::UTurn, true)), int32(Bit::TurnLeft));
	TestEqual(TEXT("and where it keeps left, the right"), int32(TurnSignalOf(EDreamCityTurn::UTurn, false)), int32(Bit::TurnRight));

	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityTrafficSettings Rules = Settings();
	// None moves over, so that what shows is the junction's alone.
	Rules.bChangeLanes = false;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 5);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
	Sim.Populate(Viewers);
	constexpr uint16 Signals = Bit::TurnLeft | Bit::TurnRight;
	int32 Left = 0;
	int32 Right = 0;
	int32 Wrong = 0;
	int32 Straight = 0;
	int32 StraightLit = 0;
	int32 Far = 0;
	int32 FarLit = 0;
	int32 Through = 0;
	int32 ThroughWrong = 0;
	int32 After = 0;
	int32 AfterWrong = 0;
	int32 Past = 0;
	int32 PastLit = 0;
	for (int32 Round = 0; Round < 30 * 90; ++Round)
	{
		Sim.Step(Step, Viewers);
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			const uint16 Shown = Vehicle.Lamps & Signals;
			const FDreamCityTrack& On = Graph.GetTrack(Vehicle.Place.Track);
			if (!On.IsLane())
			{
				// Through the junction: the way it turns, where there was another way to go, and always as it turns back.
				const bool bChoice = On.Turn == EDreamCityTurn::UTurn
					|| (Graph.GetTracks().IsValidIndex(Vehicle.Place.Behind) && Graph.NextOf(Vehicle.Place.Behind).Num() > 1);
				if (bChoice && On.Turn != EDreamCityTurn::Straight)
				{
					++Through;
					ThroughWrong += Shown == TurnSignalOf(On.Turn, Rules.bKeepRight) ? 0 : 1;
				}
				return;
			}
			const double ToLine = (On.StopAt >= 0.0 ? On.StopAt : On.Length) - Vehicle.Place.Distance;
			const double Reach = FMath::Max(3500.0, 3.0 * Vehicle.Speed);
			const bool bAfterTurn = Graph.GetTracks().IsValidIndex(Vehicle.Place.Behind) && !Graph.GetTrack(Vehicle.Place.Behind).IsLane()
				&& Graph.GetTrack(Vehicle.Place.Behind).Turn != EDreamCityTurn::Straight;
			const EDreamCityTurn Next = Vehicle.NextMovement != INDEX_NONE ? Graph.GetTrack(Vehicle.NextMovement).Turn : EDreamCityTurn::Straight;
			// A bend with no other way on shows nothing; a dead end's turning back, its only way on, still does.
			const bool bChoice = Next == EDreamCityTurn::UTurn || Graph.NextOf(Vehicle.Place.Track).Num() > 1;
			if (ToLine < Reach && bChoice && Next != EDreamCityTurn::Straight)
			{
				// Coming up to its turn: the way it turns.
				Left += Next == EDreamCityTurn::Left ? 1 : 0;
				Right += Next == EDreamCityTurn::Right ? 1 : 0;
				Wrong += Shown == TurnSignalOf(Next, Rules.bKeepRight) ? 0 : 1;
			}
			else if (bAfterTurn && Vehicle.Place.Distance < 300.0 - 1.0)
			{
				// Just round a turn: still showing it.
				++After;
				AfterWrong += Shown == TurnSignalOf(Graph.GetTrack(Vehicle.Place.Behind).Turn, Rules.bKeepRight) || Shown == 0 ? 0 : 1;
			}
			else if (Vehicle.Place.Distance > 300.0 + 1.0)
			{
				// Further on: dark, going on straight or still far from its turn.
				if (ToLine < Reach)
				{
					++Straight;
					StraightLit += Shown != 0 ? 1 : 0;
				}
				else if (ToLine > Reach + 100.0)
				{
					++Far;
					FarLit += Shown != 0 ? 1 : 0;
				}
				if (bAfterTurn)
				{
					++Past;
					PastLit += Shown != 0 && (ToLine >= Reach || Next == EDreamCityTurn::Straight || !bChoice) ? 1 : 0;
				}
			}
		});
	}
	TestTrue(FString::Printf(TEXT("vehicles come up to turns left (%d steps) and right (%d)"), Left, Right), Left > 100 && Right > 100);
	TestEqual(TEXT("signalling the way they turn, from 35 m or 3 s before the line"), Wrong, 0);
	TestTrue(FString::Printf(TEXT("they turn through junctions (%d steps)"), Through), Through > 50);
	TestEqual(TEXT("signalling as they go round"), ThroughWrong, 0);
	TestTrue(FString::Printf(TEXT("they come into a lane round a turn (%d steps)"), After), After > 0);
	TestEqual(TEXT("and show no other way while a little into it"), AfterWrong, 0);
	TestTrue(FString::Printf(TEXT("they come up to junctions going on straight (%d steps), and drive far from them (%d)"), Straight, Far), Straight > 100 && Far > 100);
	TestEqual(TEXT("dark going on straight"), StraightLit, 0);
	TestEqual(TEXT("and dark far from a turn"), FarLit, 0);
	TestTrue(FString::Printf(TEXT("they drive on past 3 m into the lane after a turn (%d steps)"), Past), Past > 100);
	TestEqual(TEXT("dark by then, unless the next turn is near"), PastLit, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampsLaneChangeTest, "DreamCity.Life.Lamps.AVehicleSignalsBeforeItMovesOver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampsLaneChangeTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityTrafficSettings Rules = Settings();
	Rules.Density = 0.0;
	{
		FDreamCityVehicleSim Probe(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 4);
		if (!TestTrue(TEXT("the avenue has a lane by the kerb with one beside it"), KerbLane(Probe.GetGraph()) != INDEX_NONE))
		{
			return true;
		}
	}

	// Of its own choosing: held up behind something standing in its lane, it signals to its left a second first, then moves
	// over, signalling all the way across.
	{
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 4);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		const int32 Kerb = KerbLane(Graph);
		const int32 Beside = Graph.GetTrack(Kerb).Left;
		const FDreamCityObstacle Standing = StandingIn(Kerb);
		const FDreamCityAgentHandle Vehicle = Sim.Add(Kerb, 1500.0, 1000.0);
		const TArray<FDreamCityViewer> Viewers = { ViewerAt(Graph.PointAt(Kerb, Standing.Distance) + FVector(0.0, 0.0, 1000.0)) };
		double SignalledAt = -1.0;
		int8 Side = 0;
		double MovedAt = -1.0;
		double AcrossAt = -1.0;
		int8 SignalAcross = 0;
		int32 Dark = 0;
		int32 Wrong = 0;
		for (int32 Round = 0; Round < 30 * 30 && AcrossAt < 0.0; ++Round)
		{
			Sim.SetObstacles({ Standing });
			Sim.Step(Step, Viewers);
			const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Vehicle);
			if (!Found)
			{
				break;
			}
			const double Now = Sim.GetTime();
			if (SignalledAt < 0.0 && Found->Signal != 0)
			{
				SignalledAt = Now;
				Side = Found->Signal;
			}
			if (MovedAt < 0.0 && Found->Place.Track == Beside)
			{
				MovedAt = Now;
			}
			if (MovedAt >= 0.0 && Found->ChangeLeft <= 0.0)
			{
				AcrossAt = Now;
				SignalAcross = Found->Signal;
			}
			else if (SignalledAt >= 0.0)
			{
				Dark += (Found->Lamps & Bit::TurnLeft) != 0u ? 0 : 1;
				Wrong += (Found->Lamps & Bit::TurnRight) != 0u ? 1 : 0;
			}
		}
		TestTrue(TEXT("held up, it signals to its left"), SignalledAt >= 0.0 && Side == -1);
		TestTrue(TEXT("and moves over"), MovedAt >= 0.0);
		TestTrue(FString::Printf(TEXT("a second after it began to signal (%.2f s)"), MovedAt - SignalledAt), MovedAt - SignalledAt > Rules.SignalLead - Step * 0.5);
		TestEqual(TEXT("its left signal on all the while, until it is across"), Dark, 0);
		TestEqual(TEXT("and never its right"), Wrong, 0);
		TestTrue(TEXT("it comes across"), AcrossAt >= 0.0);
		TestEqual(TEXT("and there its signal goes out"), int32(SignalAcross), 0);
	}

	// Its way moving over: it signals at once, and moves over at the first room, without a second's wait.
	{
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 4);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		const int32 Kerb = KerbLane(Graph);
		const int32 Beside = Graph.GetTrack(Kerb).Left;
		const FDreamCityAgentHandle Vehicle = Sim.Add(Kerb, 1500.0, 1000.0);
		const int32 Way[] = { Kerb, Beside };
		TestTrue(TEXT("it is sent on along the lane beside its own"), Sim.SetWay(Vehicle, Way, Graph.GetTrack(Beside).Length * 0.8));
		const TArray<FDreamCityViewer> Viewers = { ViewerAt(Graph.PointAt(Kerb, 1500.0) + FVector(0.0, 0.0, 1000.0)) };
		Sim.Step(Step, Viewers);
		const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Vehicle);
		if (TestNotNull(TEXT("it is there"), Found))
		{
			TestEqual(TEXT("it signals to its left at once"), int32(Found->Signal), -1);
			TestTrue(TEXT("showing it"), (Found->Lamps & Bit::TurnLeft) != 0u);
			TestEqual(TEXT("and with room beside it, it moves over at once"), Found->Place.Track, Beside);
		}
	}

	// Gives up where the room goes: signalling, then something comes up beside it; when its second is up it signals no more,
	// and stays in its lane.
	{
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 4);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		const int32 Kerb = KerbLane(Graph);
		const int32 Beside = Graph.GetTrack(Kerb).Left;
		const FDreamCityObstacle Standing = StandingIn(Kerb);
		const FDreamCityAgentHandle Vehicle = Sim.Add(Kerb, 1500.0, 1000.0);
		const TArray<FDreamCityViewer> Viewers = { ViewerAt(Graph.PointAt(Kerb, Standing.Distance) + FVector(0.0, 0.0, 1000.0)) };
		const FDreamCityVehicle* Found = nullptr;
		for (int32 Round = 0; Round < 30 * 30; ++Round)
		{
			Sim.SetObstacles({ Standing });
			Sim.Step(Step, Viewers);
			Found = Sim.GetVehicles().Find(Vehicle);
			if (!Found || Found->Signal != 0)
			{
				break;
			}
		}
		if (!TestTrue(TEXT("held up, it signals"), Found && Found->Signal != 0))
		{
			return true;
		}
		// Standing beside it, from behind it to well ahead of it.
		FDreamCityObstacle Blocking;
		Blocking.Track = Beside;
		Blocking.Distance = Found->Place.Distance + 1500.0;
		Blocking.Length = 3000.0;
		bool bMoved = false;
		for (int32 Round = 0; Round < 30 * 2; ++Round)
		{
			Sim.SetObstacles({ Standing, Blocking });
			Sim.Step(Step, Viewers);
			Found = Sim.GetVehicles().Find(Vehicle);
			bMoved |= Found && Found->Place.Track == Beside;
		}
		TestFalse(TEXT("with no room beside it, it never moves over"), bMoved);
		TestTrue(TEXT("and once its second is up it signals no more"), Found && Found->Signal == 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampsSaveTest, "DreamCity.Life.Lamps.ALampSignalledIsKeptOverASave",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampsSaveTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityTrafficSettings Rules = Settings();
	Rules.Density = 0.0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 4);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	const int32 Kerb = KerbLane(Graph);
	if (!TestTrue(TEXT("the avenue has a lane by the kerb with one beside it"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityObstacle Standing = StandingIn(Kerb);
	const FDreamCityAgentHandle Vehicle = Sim.Add(Kerb, 1500.0, 1000.0);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(Graph.PointAt(Kerb, Standing.Distance) + FVector(0.0, 0.0, 1000.0)) };
	// Halfway through the second it signals before it moves over.
	int32 Signalling = 0;
	for (int32 Round = 0; Round < 30 * 30 && Signalling < 15; ++Round)
	{
		Sim.SetObstacles({ Standing });
		Sim.Step(Step, Viewers);
		const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Vehicle);
		Signalling += Found && Found->Signal != 0 ? 1 : 0;
	}
	const FDreamCityVehicle* Before = Sim.GetVehicles().Find(Vehicle);
	if (!TestTrue(TEXT("held up, it signals for half a second"), Before && Signalling == 15 && Before->Place.Track == Kerb))
	{
		return true;
	}

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	TestTrue(TEXT("the traffic is saved"), Sim.Serialize(Writer));
	// Another seed: all of how it goes on comes from the save.
	FDreamCityVehicleSim Loaded(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 99);
	FMemoryReader Reader(Bytes);
	if (!TestTrue(TEXT("and loaded again"), Loaded.Serialize(Reader)))
	{
		return true;
	}
	const FDreamCityVehicle* After = VehicleNumbered(Loaded, Before->Number);
	if (!TestNotNull(TEXT("the vehicle is there after the save"), After))
	{
		return true;
	}
	TestEqual(TEXT("its lamps as they were"), int32(After->Lamps), int32(Before->Lamps));
	TestEqual(TEXT("signalling the same way"), int32(After->Signal), int32(Before->Signal));
	TestEqual(TEXT("since the same time"), After->SignalSince, Before->SignalSince);
	TestEqual(TEXT("for the same lane"), After->SignalTrack, Before->SignalTrack);
	TestEqual(TEXT("its brake lights on since the same time"), After->BrakeSince, Before->BrakeSince);
	// And both go on alike: it moves over at the same step, its lamps the same all the way.
	int32 Apart = 0;
	for (int32 Round = 0; Round < 30 * 6; ++Round)
	{
		Sim.SetObstacles({ Standing });
		Loaded.SetObstacles({ Standing });
		Sim.Step(Step, Viewers);
		Loaded.Step(Step, Viewers);
		Apart += Sim.Digest() == Loaded.Digest() ? 0 : 1;
	}
	TestEqual(TEXT("the saved traffic goes on as the one it was saved from"), Apart, 0);
	const FDreamCityVehicle* Later = Sim.GetVehicles().Find(Vehicle);
	TestTrue(TEXT("by then it has moved over"), Later && Later->Place.Track == Graph.GetTrack(Kerb).Left);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampsSeedTest, "DreamCity.Life.Lamps.TheSameSeedSignalsTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampsSeedTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	// A busy avenue with something standing by the kerb on each side: vehicles brake, turn and move over.
	const auto Run = [&](const uint64 Seed, int32& OutBraking, int32& OutTurning, int32& OutMovingOver)
	{
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), Seed);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
		Sim.Populate(Viewers);
		TArray<FDreamCityObstacle> Standing;
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			if (Graph.GetTrack(Track).Left != INDEX_NONE && Graph.GetTrack(Track).Right == INDEX_NONE && Graph.GetTrack(Track).Length > 12000.0)
			{
				Standing.Add({ Track, 7000.0, 450.0, 0.0 });
			}
		}
		uint32 Hash = 0;
		for (int32 Round = 0; Round < 30 * 60; ++Round)
		{
			Sim.SetObstacles(Standing);
			Sim.Step(Step, Viewers);
			Hash = HashCombine(Hash, Sim.Digest());
			Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
			{
				OutBraking += Braking(Vehicle) ? 1 : 0;
				OutMovingOver += Vehicle.Signal != 0 ? 1 : 0;
				OutTurning += Vehicle.Signal == 0 && (Vehicle.Lamps & (Bit::TurnLeft | Bit::TurnRight)) != 0u ? 1 : 0;
			});
		}
		return Hash;
	};
	int32 Braked = 0, Turned = 0, MovedOver = 0;
	const uint32 First = Run(6, Braked, Turned, MovedOver);
	TestTrue(FString::Printf(TEXT("vehicles brake (%d steps), signal turns (%d) and moving over (%d)"), Braked, Turned, MovedOver),
		Braked > 100 && Turned > 100 && MovedOver > 30);
	int32 Ignored = 0;
	TestEqual(TEXT("the same seed lights the same lamps, step by step"), Run(6, Ignored, Ignored, Ignored), First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampsBlinkTest, "DreamCity.Life.Lamps.TurnSignalsBlinkEachInAPhaseOfTheirOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampsBlinkTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Traffic;
	const auto Lit = [](const double Seconds, const double Random)
	{
		const FLinearColor Glow = LampGlow(LampBand::TurnLeft, Bit::TurnLeft, Seconds, FLampIntensities(), FLinearColor::White, false, Random);
		return FMath::Max3(Glow.R, Glow.G, Glow.B) > 0.0f;
	};
	// Over a few blinks, by the 1/60 s: how often two vehicles' signals are on or off together, and how often one is on.
	int32 Together = 0;
	int32 Again = 0;
	int32 On = 0;
	constexpr int32 Frames = 60 * 7;
	for (int32 Frame = 0; Frame < Frames; ++Frame)
	{
		const double Seconds = 100.0 + Frame / 60.0;
		Together += Lit(Seconds, 0.1) == Lit(Seconds, 0.6) ? 1 : 0;
		Again += Lit(Seconds, 0.35) == Lit(Seconds, 0.35) ? 1 : 0;
		On += Lit(Seconds, 0.35) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("a signal is on half the time (%d of %d)"), On, Frames), FMath::Abs(On * 2 - Frames) <= Frames / 20);
	TestTrue(FString::Printf(TEXT("two vehicles half a blink apart blink by turns (together %d of %d)"), Together, Frames), Together < Frames / 10);
	TestEqual(TEXT("the same vehicle blinks the same"), Again, Frames);
	TestTrue(TEXT("a lamp that does not blink shines the same whatever its vehicle's random"),
		LampGlow(LampBand::Tail, Bit::Brake, 100.0, FLampIntensities(), FLinearColor::White, false, 0.3)
			== LampGlow(LampBand::Tail, Bit::Brake, 100.0, FLampIntensities(), FLinearColor::White, false, 0.8));

	// The vehicle function blinks the same: its lamp glow the code LampGlow is given as, fed the vehicle's random.
	const UMaterialFunction* Function = LoadObject<UMaterialFunction>(nullptr, *FString::Printf(TEXT("%s.%s"), VehicleFunctionPath, *FPackageName::GetShortName(VehicleFunctionPath)));
	if (!TestNotNull(TEXT("the library's vehicle function"), Function))
	{
		return true;
	}
	const UMaterialExpressionCustom* Glow = nullptr;
	for (const UMaterialExpression* Expression : Function->GetExpressions())
	{
		const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression);
		Glow = Custom && Custom->Code == LampGlowCode() ? Custom : Glow;
	}
	if (!TestNotNull(TEXT("its lamp glow is LampGlow's code"), Glow))
	{
		return true;
	}
	const FCustomInput* Random = Glow->Inputs.FindByPredicate([](const FCustomInput& Input) { return Input.InputName == TEXT("Random"); });
	TestTrue(TEXT("fed the vehicle's random"), Random && Random->Input.Expression != nullptr);
	return true;
}
}

#endif
