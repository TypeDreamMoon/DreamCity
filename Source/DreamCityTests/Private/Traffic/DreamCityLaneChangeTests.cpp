// Copyright DreamMoon. All Rights Reserved.

// Lane changes on an avenue with two lanes each way: a vehicle held up by something standing in its lane moves over and
// passes it; on a busy avenue vehicles move over only into room, never into one another, easing across as they go, and keep
// mostly to the lane by the kerb; and the same seed makes the same changes. One with a body moves over as any, once its body is
// where it is drawn, and the move waits for a body left behind.

#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLaneChangeTests
{
	constexpr double Step = 1.0 / 30.0;

	FDreamCityTrafficSettings Settings()
	{
		FDreamCityTrafficSettings Out;
		Out.MaxVehicles = 60;
		Out.Density = 40.0;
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

	/** The avenue's eastbound lane by the kerb, west of the junction: the one with a lane on its left and none on its right. */
	int32 EastboundKerbLane(const FDreamCityLaneGraph& Graph)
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
}

namespace DreamCityLaneChangeTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLaneChangePassTest, "DreamCity.Traffic.Lanes.AVehicleHeldUpInItsLaneMovesOverAndPasses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLaneChangePassTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityTrafficSettings Rules = Settings();
	Rules.Density = 0.0;
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Rules, 4);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	const int32 Kerb = EastboundKerbLane(Graph);
	if (!TestTrue(TEXT("the avenue has a lane by the kerb with one beside it"), Kerb != INDEX_NONE))
	{
		return true;
	}
	// Something standing in the kerb lane 60 m in, and a vehicle coming up behind it.
	FDreamCityObstacle Standing;
	Standing.Track = Kerb;
	Standing.Distance = 6450.0;
	Standing.Length = 450.0;
	const FDreamCityAgentHandle Vehicle = Sim.Add(Kerb, 1500.0, 1000.0);
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(Graph.PointAt(Kerb, Standing.Distance) + FVector(0.0, 0.0, 1000.0)) };
	bool bMovedOver = false;
	bool bInto = false;
	bool bPassed = false;
	for (int32 Round = 0; Round < 30 * 30 && Sim.GetVehicles().IsAlive(Vehicle); ++Round)
	{
		Sim.SetObstacles({ Standing });
		Sim.Step(Step, Viewers);
		const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Vehicle);
		if (!Found)
		{
			break;
		}
		bMovedOver |= Found->Place.Track == Graph.GetTrack(Kerb).Left;
		bInto |= Found->Place.Track == Kerb && Found->Place.Distance > Standing.Distance - Standing.Length
			&& Found->Place.Distance - Sim.GetKinds()[Found->Kind].Length < Standing.Distance;
		bPassed |= Found->Place.Track != Kerb && (Found->Place.Track != Graph.GetTrack(Kerb).Left || Found->Place.Distance > Standing.Distance + 500.0);
	}
	TestTrue(TEXT("held up, it moves over"), bMovedOver);
	TestFalse(TEXT("never into what stands in its lane"), bInto);
	TestTrue(TEXT("and passes it"), bPassed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLaneChangeBusyTest, "DreamCity.Traffic.Lanes.OnABusyAvenueVehiclesMoveOverOnlyIntoRoom",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLaneChangeBusyTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	const auto Run = [&](const uint64 Seed, int32& OutChanges, int32& OutOverlaps, int32& OutJumps, int32& OutKerb, int32& OutBeside)
	{
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), Seed);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		const TArray<FDreamCityViewer> Viewers = { ViewerAt(FVector(0.0, 0.0, 1000.0)) };
		Sim.Populate(Viewers);
		// Something standing by the kerb on each side, so that there is something to pass.
		TArray<FDreamCityObstacle> Standing;
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			if (Graph.GetTrack(Track).Left != INDEX_NONE && Graph.GetTrack(Track).Right == INDEX_NONE && Graph.GetTrack(Track).Length > 12000.0)
			{
				Standing.Add({ Track, 7000.0, 450.0, 0.0 });
			}
		}
		for (int32 Round = 0; Round < 30 * 120; ++Round)
		{
			Sim.SetObstacles(Standing);
			TMap<uint32, FVector> Was;
			Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle) { Was.Add(Vehicle.Number, Sim.TransformOf(Slot, 1.0).GetLocation()); });
			Sim.Step(Step, Viewers);
			TMap<int32, TArray<const FDreamCityVehicle*>> OnTrack;
			Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
			{
				OutChanges += Vehicle.SinceChange < Step * 1.5 ? 1 : 0;
				OnTrack.FindOrAdd(Vehicle.Place.Track).Add(&Vehicle);
				// Drawn moving smoothly, across as along: never further in a step than it could go.
				if (const FVector* Before = Was.Find(Vehicle.Number))
				{
					OutJumps += FVector::Dist(*Before, Sim.TransformOf(Slot, 1.0).GetLocation()) > Vehicle.Speed * Step + 60.0 ? 1 : 0;
				}
				const FDreamCityTrack& Track = Graph.GetTrack(Vehicle.Place.Track);
				if (Track.IsLane() && (Track.Left != INDEX_NONE || Track.Right != INDEX_NONE))
				{
					++OutBeside;
					OutKerb += Track.Right == INDEX_NONE ? 1 : 0;
				}
			});
			// On every lane, each one's back ahead of the front of the one behind it.
			for (TPair<int32, TArray<const FDreamCityVehicle*>>& On : OnTrack)
			{
				On.Value.Sort([](const FDreamCityVehicle& A, const FDreamCityVehicle& B) { return A.Place.Distance > B.Place.Distance; });
				for (int32 Index = 1; Index < On.Value.Num(); ++Index)
				{
					const FDreamCityVehicle& Ahead = *On.Value[Index - 1];
					OutOverlaps += Ahead.Place.Distance - Sim.GetKinds()[Ahead.Kind].Length < On.Value[Index]->Place.Distance - 1.0 ? 1 : 0;
				}
			}
		}
		return Sim.Digest();
	};
	int32 Changes = 0, Overlaps = 0, Jumps = 0, Kerb = 0, Beside = 0;
	const uint32 First = Run(5, Changes, Overlaps, Jumps, Kerb, Beside);
	TestTrue(FString::Printf(TEXT("vehicles move over: %d times"), Changes), Changes > 10);
	TestEqual(TEXT("never into one another"), Overlaps, 0);
	TestEqual(TEXT("easing across, never jumping"), Jumps, 0);
	TestTrue(FString::Printf(TEXT("keeping mostly to the lane by the kerb: %d of %d"), Kerb, Beside), Beside > 0 && Kerb * 2 > Beside);
	int32 Ignored = 0;
	TestEqual(TEXT("the same seed makes the same changes"), Run(5, Ignored, Ignored, Ignored, Ignored, Ignored), First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLaneChangeBodyTest, "DreamCity.Traffic.Lanes.AVehicleWithABodyMovesOverOnceItsBodyIsWhereItIsDrawn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLaneChangeBodyTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityTrafficSettings Rules = Settings();
	Rules.Density = 0.0;
	const TSharedRef<const FDreamCityLaneGraph> Shared = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	const FDreamCityLaneGraph& Graph = *Shared;
	const int32 Kerb = EastboundKerbLane(Graph);
	if (!TestTrue(TEXT("the avenue has a lane by the kerb with one beside it"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const int32 Inner = Graph.GetTrack(Kerb).Left;
	// A body driven perfectly after the traffic: on as fast as it is told, where it is drawn -- or, Off over from there.
	const auto Drive = [&](FDreamCityVehicleSim& Sim, const FDreamCityAgentHandle& Handle, const double Off)
	{
		const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Handle);
		if (!Found)
		{
			return false;
		}
		const double Speed = FMath::Min(Found->Command, 1000.0);
		Sim.Advance(Handle, Speed * Step, Speed);
		const FTransform Drawn = Sim.TransformOf(Handle.Index, 1.0);
		Sim.TellBody(Handle, Drawn.GetLocation() + Drawn.GetUnitAxis(EAxis::Y) * Off);
		return true;
	};
	const TArray<FDreamCityViewer> Viewers = { ViewerAt(Graph.PointAt(Kerb, 6000.0) + FVector(0.0, 0.0, 1000.0)) };

	// Told to keep to the lane by the kerb, from the lane beside it: a body held 1 m over from where it is drawn does not begin to
	// move over; put back where it is drawn, it does, and eases across with its body after it.
	{
		FDreamCityVehicleSim Sim(Shared, {}, {}, Rules, 4);
		const FDreamCityAgentHandle Handle = Sim.Add(Inner, 1500.0, 800.0);
		Sim.SetExternal(Handle, true);
		FDreamCityVehicleOrders Orders;
		Orders.bKerbLane = true;
		Sim.SetOrders(Handle, Orders);
		bool bOverWhileOff = false;
		for (int32 Round = 0; Round < 3 * 30; ++Round)
		{
			Drive(Sim, Handle, 100.0);
			Sim.Step(Step, Viewers);
			const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Handle);
			bOverWhileOff |= Found && Found->Place.Track != Inner;
		}
		TestFalse(TEXT("a body off where it is drawn does not begin to move over"), bOverWhileOff);
		bool bOver = false;
		for (int32 Round = 0; Round < 10 * 30 && !bOver; ++Round)
		{
			if (!Drive(Sim, Handle, 0.0))
			{
				break;
			}
			Sim.Step(Step, Viewers);
			const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Handle);
			bOver = Found && Found->Place.Track == Kerb;
		}
		TestTrue(TEXT("where it is drawn, a body told to the lane by the kerb moves over"), bOver);
		// Its body left 2 m behind across: the move waits for it, drawn where it was; caught up, it goes on over.
		const FDreamCityVehicle* Moving = Sim.GetVehicles().Find(Handle);
		const double Before = Moving ? Moving->Offset : 0.0;
		for (int32 Round = 0; Round < 30 && Moving; ++Round)
		{
			Drive(Sim, Handle, 200.0);
			Sim.Step(Step, Viewers);
			Moving = Sim.GetVehicles().Find(Handle);
		}
		TestTrue(FString::Printf(TEXT("its body left behind, the move waits: %.1f cm across, then %.1f"), Before, Moving ? Moving->Offset : 0.0),
			Moving && FMath::Abs(Before) > 100.0 && FMath::Abs(Moving->Offset - Before) < 1.0 && Moving->ChangeLeft > 0.0);
		for (int32 Round = 0; Round < 5 * 30 && Moving && Moving->ChangeLeft > 0.0; ++Round)
		{
			Drive(Sim, Handle, 0.0);
			Sim.Step(Step, Viewers);
			Moving = Sim.GetVehicles().Find(Handle);
		}
		TestTrue(TEXT("its body caught up, it goes on over"), Moving && Moving->ChangeLeft <= 0.0 && FMath::Abs(Moving->Offset) < 1.0);
	}

	// Held up by something standing in its lane: a body moves over and passes it, as one without.
	{
		FDreamCityVehicleSim Sim(Shared, {}, {}, Rules, 4);
		FDreamCityObstacle Standing;
		Standing.Track = Kerb;
		Standing.Distance = 6450.0;
		Standing.Length = 450.0;
		const FDreamCityAgentHandle Handle = Sim.Add(Kerb, 1500.0, 800.0);
		Sim.SetExternal(Handle, true);
		bool bMovedOver = false;
		bool bPassed = false;
		for (int32 Round = 0; Round < 30 * 30 && !bPassed; ++Round)
		{
			if (!Drive(Sim, Handle, 0.0))
			{
				break;
			}
			Sim.SetObstacles({ Standing });
			Sim.Step(Step, Viewers);
			const FDreamCityVehicle* Found = Sim.GetVehicles().Find(Handle);
			bMovedOver |= Found && Found->Place.Track == Inner;
			bPassed |= Found && Found->Place.Track == Inner && Found->Place.Distance > Standing.Distance + 500.0;
		}
		TestTrue(TEXT("held up, a body moves over"), bMovedOver);
		TestTrue(TEXT("and passes what stands in its lane"), bPassed);
	}
	return true;
}
}

#endif
