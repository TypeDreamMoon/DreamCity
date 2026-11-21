// Copyright DreamMoon. All Rights Reserved.

// A vehicle's lamps, as the traffic lights them: its brake lights as it brakes and while it stands, kept on a little after a
// touch of the brakes.

#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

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
}

#endif
