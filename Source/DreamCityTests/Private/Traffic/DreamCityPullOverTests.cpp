// Copyright DreamMoon. All Rights Reserved.

// Pulling over on an avenue (Traffic.md, Pulling over): one told to pulls in to its place by the kerb, signalling, stands there
// as long as it was told and goes back into its lane, signalling, once there is room behind it; one coming up behind passes it
// beside it, slowly, where the lane is wide enough, and else follows it -- the two never overlapping.

#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPullOverTests
{
	constexpr double Step = 1.0 / 30.0;

	FDreamCityTrafficSettings Settings()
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

	/** The avenue's eastbound lane by the kerb, west of the junction. */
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

	/** What two vehicles in a lane did: whether the one behind ever came beside the one pulled over or past it, whether they
	 *  ever overlapped, how hard the one behind braked at most, cm/s², and what the one pulling over did. */
	struct FRun
	{
		bool bPassed = false;
		bool bOverlapped = false;
		double HardestBraking = 0.0;
		bool bStood = false;
		double StoodFor = 0.0;
		double SideAtMost = 0.0;
		bool bSignalledIn = false;
		bool bSignalledOut = false;
		bool bBackIn = false;
		double StoodShort = 0.0;
	};

	FRun Run(FAutomationTestBase& Test, const float LaneWidth)
	{
		FRun Out;
		const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(Test);
		FDreamCityTraffic Traffic = Layout.Traffic;
		for (FDreamCityLane& Lane : Traffic.Lanes)
		{
			Lane.Width = LaneWidth;
		}
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Traffic), {}, {}, Settings(), 5);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		const int32 Kerb = KerbLane(Graph);
		if (!Test.TestTrue(TEXT("the avenue has a lane by the kerb"), Kerb != INDEX_NONE))
		{
			return Out;
		}
		const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
		// One to pull over 60 m in for 20 s, and one behind it that keeps to its lane.
		const double Place = 6000.0;
		const FDreamCityAgentHandle Puller = Sim.Add(Kerb, 1500.0, 800.0, 0);
		const FDreamCityAgentHandle Follower = Sim.Add(Kerb, 0.0, 800.0, 0);
		FDreamCityVehicleOrders Pull;
		Pull.PullOver.Track = Kerb;
		Pull.PullOver.Distance = Place;
		Pull.PullOver.Dwell = 20.0;
		Sim.SetOrders(Puller, Pull);
		FDreamCityVehicleOrders Keep;
		Keep.ChangeLanes = -1;
		Sim.SetOrders(Follower, Keep);
		const double Width = Sim.GetKinds()[0].Width;
		const double Length = Sim.GetKinds()[0].Length;
		namespace Bit = DreamCity::Traffic::VehicleFlags;
		const uint16 ToKerb = Settings().bKeepRight ? Bit::TurnRight : Bit::TurnLeft;
		const uint16 FromKerb = Settings().bKeepRight ? Bit::TurnLeft : Bit::TurnRight;
		for (int32 Round = 0; Round < 30 * 60; ++Round)
		{
			Sim.Step(Step, { Viewer });
			const FDreamCityVehicle* A = Sim.GetVehicles().Find(Puller);
			const FDreamCityVehicle* B = Sim.GetVehicles().Find(Follower);
			if (!A || !B)
			{
				break;
			}
			const bool bStanding = A->PullStage == EDreamCityPullStage::Standing;
			Out.bStood |= bStanding;
			Out.StoodFor += bStanding ? Step : 0.0;
			Out.SideAtMost = FMath::Max(Out.SideAtMost, A->Side);
			Out.bSignalledIn |= A->PullStage == EDreamCityPullStage::Pulling && (A->Lamps & ToKerb) != 0;
			Out.bSignalledOut |= A->PullStage == EDreamCityPullStage::Merging && (A->Lamps & FromKerb) != 0;
			Out.bBackIn |= A->bPullDone && FMath::Abs(A->Side) < 1.0;
			if (bStanding)
			{
				Out.StoodShort = FMath::Max(Out.StoodShort, FMath::Abs(A->Place.Distance - Place));
			}
			// On the same lane: overlapping along it, and across.
			if (A->Place.Track == B->Place.Track)
			{
				const bool bAlong = B->Place.Distance > A->Place.Distance - Length && B->Place.Distance - Length < A->Place.Distance;
				const bool bAcross = FMath::Abs(A->Side - B->Side) < Width;
				Out.bOverlapped |= bAlong && bAcross;
				Out.bPassed |= bStanding && B->Place.Distance > A->Place.Distance;
			}
			Out.HardestBraking = FMath::Max(Out.HardestBraking, -B->Acceleration);
		}
		return Out;
	}
}

namespace DreamCityPullOverTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPullOverTest, "DreamCity.Life.Traffic.AVehiclePullsOverStandsAndGoesBackIntoItsLane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPullOverTest::RunTest(const FString& Parameters)
{
	// Test 16.
	const FRun Narrow = Run(*this, 330.0f);
	AddInfo(FString::Printf(TEXT("stood %.1f s, %.0f cm short or past, %.0f cm over; hardest braking behind %.0f cm/s2"), Narrow.StoodFor, Narrow.StoodShort,
		Narrow.SideAtMost, Narrow.HardestBraking));
	TestTrue(TEXT("it pulls in to its place and stands"), Narrow.bStood && Narrow.StoodShort <= 100.0);
	TestTrue(TEXT("as long as it was told"), FMath::IsNearlyEqual(Narrow.StoodFor, 20.0, 0.5));
	TestTrue(TEXT("over to the kerb as far as the lane has room"), Narrow.SideAtMost > 100.0);
	TestTrue(TEXT("signalling to the kerb as it pulls in"), Narrow.bSignalledIn);
	TestTrue(TEXT("and away from it before it goes back"), Narrow.bSignalledOut);
	TestTrue(TEXT("back in its lane after"), Narrow.bBackIn);
	TestTrue(TEXT("the one behind braking no harder than is comfortable"), Narrow.HardestBraking <= FDreamCityTrafficSettings().MaxBraking);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPassPulledOverTest, "DreamCity.Life.Traffic.OneBehindPassesOnePulledOverWhereTheLaneIsWideAndElseWaits",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPassPulledOverTest::RunTest(const FString& Parameters)
{
	// Test 15: a wide lane, passed beside it; a narrow one, waited behind -- never overlapping.
	const FRun Wide = Run(*this, 540.0f);
	const FRun Narrow = Run(*this, 330.0f);
	TestTrue(TEXT("in a wide lane the one behind passes it as it stands"), Wide.bPassed);
	TestFalse(TEXT("in a narrow one it does not"), Narrow.bPassed);
	TestFalse(TEXT("never overlapping, wide"), Wide.bOverlapped);
	TestFalse(TEXT("nor narrow"), Narrow.bOverlapped);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeAheadOfStandingTest, "DreamCity.Life.Traffic.OneWaitingToGoBackIntoItsLaneGoesAheadOfOneStandingCloseBehindIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeAheadOfStandingTest::RunTest(const FString& Parameters)
{
	// Pulled over, about to go back into its lane, one standing 2 m behind it -- come to pull in behind it, waiting on it: it
	// goes, rather than wait for room the other will never leave.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 5);
	const int32 Kerb = KerbLane(Sim.GetGraph());
	if (!TestTrue(TEXT("the avenue has a lane by the kerb"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const double Length = Sim.GetKinds()[0].Length;
	const FDreamCityAgentHandle Out = Sim.AddPulledOver(Kerb, 6000.0, 0);
	const FDreamCityAgentHandle Standing = Sim.Add(Kerb, 6000.0 - Length - 200.0, 0.0, 0);
	FDreamCityVehicleOrders Hold;
	Hold.bHold = true;
	Sim.SetOrders(Standing, Hold);
	const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
	bool bBack = false;
	for (int32 Round = 0; Round < 30 * 10 && !bBack; ++Round)
	{
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Out);
		bBack = Vehicle && Vehicle->PullStage == EDreamCityPullStage::None && FMath::Abs(Vehicle->Side) < 1.0;
	}
	TestTrue(TEXT("back in its lane within 10 s"), bBack);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPullOverBodyTest, "DreamCity.Life.Traffic.OneWhoseBodyIsDrivenPullsOverStandsAndGoesBackIntoItsLane",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPullOverBodyTest::RunTest(const FString& Parameters)
{
	// Its place told from outside -- a body in the physics scene near a player, driven after what the traffic asks of it: told to
	// pull over, it comes to stand by the kerb, stands as long as it was told, and goes back into its lane, as any does.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 5);
	const int32 Kerb = KerbLane(Sim.GetGraph());
	if (!TestTrue(TEXT("the avenue has a lane by the kerb"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityAgentHandle Handle = Sim.Add(Kerb, 1500.0, 800.0, 0);
	FDreamCityVehicleOrders Pull;
	Pull.PullOver.Track = Kerb;
	Pull.PullOver.Distance = 6000.0;
	Pull.PullOver.Dwell = 5.0;
	Sim.SetOrders(Handle, Pull);
	Sim.SetExternal(Handle, true);
	const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
	// Its body: towards the speed asked of it, 2 m/s² either way, along its lane.
	double Speed = 800.0;
	bool bStood = false;
	bool bMerging = false;
	bool bBack = false;
	double SideAtMost = 0.0;
	for (int32 Round = 0; Round < 30 * 40 && !bBack; ++Round)
	{
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Handle);
		if (!Vehicle)
		{
			break;
		}
		Speed = FMath::Clamp(Vehicle->Command, Speed - 200.0 * Step, Speed + 200.0 * Step);
		Sim.Advance(Handle, Speed * Step, Speed);
		bStood |= Vehicle->PullStage == EDreamCityPullStage::Standing;
		bMerging |= Vehicle->PullStage == EDreamCityPullStage::Merging;
		SideAtMost = FMath::Max(SideAtMost, Vehicle->Side);
		bBack |= bStood && Vehicle->bPullDone && Vehicle->PullStage == EDreamCityPullStage::None;
	}
	TestTrue(FString::Printf(TEXT("over to the kerb: %.0f cm at most"), SideAtMost), SideAtMost > 50.0);
	TestTrue(TEXT("it comes to stand"), bStood);
	TestTrue(TEXT("then waits to go back"), bMerging);
	TestTrue(TEXT("and is back in its lane"), bBack);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKerbRoomTest, "DreamCity.Life.Traffic.BesideARowOfParkingOnePulledOverKeepsClearOfTheParkedCars",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKerbRoomTest::RunTest(const FString& Parameters)
{
	// Told the lane by the kerb has a row of parking 2 m from its middle: one pulled over there goes no nearer it than 15 cm,
	// however far into the gutter it would go elsewhere; the lane beside it is as it was.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 5);
	const int32 Kerb = KerbLane(Sim.GetGraph());
	if (!TestTrue(TEXT("the avenue has a lane by the kerb"), Kerb != INDEX_NONE))
	{
		return true;
	}
	const int32 Beside = Sim.GetGraph().GetTrack(Kerb).Left;
	const double Width = Sim.GetKinds()[0].Width;
	const double Free = Sim.MaxSideOf(Kerb, 0);
	const double BesideFree = Sim.MaxSideOf(Beside, 0);
	TMap<int32, double> Rooms;
	Rooms.Add(Kerb, 200.0);
	Sim.SetKerbRooms(Rooms);
	TestEqual(TEXT("clear of the row by 15 cm"), Sim.MaxSideOf(Kerb, 0), FMath::Min(Free, 200.0 - Width * 0.5 - 15.0), 0.5);
	TestEqual(TEXT("the lane beside it as it was"), Sim.MaxSideOf(Beside, 0), BesideFree, 0.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStoppingPlaceTest, "DreamCity.Life.Traffic.APlaceToPullOverIsClearOfCrossingsStopsAndTheLine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStoppingPlaceTest::RunTest(const FString& Parameters)
{
	// Test 16: a crossing kept clear 50 m in, a stop's box 80 m in; asked for a place by each, and by the stop line.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 5);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	const int32 Kerb = KerbLane(Graph);
	if (!TestTrue(TEXT("the avenue has a lane by the kerb"), Kerb != INDEX_NONE))
	{
		return true;
	}
	TestEqual(TEXT("the lane by the kerb beside the one beside it"), Sim.KerbLaneOf(Graph.GetTrack(Kerb).Left), Kerb);
	const FDreamCityTrackSpan Crossing{ Kerb, 5000.0, 5400.0 };
	const FDreamCityTrackSpan Box{ Kerb, 8000.0, 9200.0 };
	Sim.SetKeepClear({ Crossing });
	Sim.SetNoStopping({ Box });
	const double Length = Sim.GetKinds()[0].Length;
	const auto Clear = [&](const double Front, const FDreamCityTrackSpan& Of, const double Margin)
	{
		return Front - Length >= Of.To + Margin - 1.0 || Front <= Of.From - Margin + 1.0;
	};
	double At = 0.0;
	TestTrue(TEXT("a place by the crossing"), Sim.FindStoppingPlace(Kerb, 5200.0, Length, 3000.0, At));
	AddInfo(FString::Printf(TEXT("by the crossing at %.0f"), At));
	TestTrue(TEXT("3 m clear of it"), Clear(At, Crossing, 300.0));
	TestTrue(TEXT("a place by the stop"), Sim.FindStoppingPlace(Kerb, 8600.0, Length, 3000.0, At));
	TestTrue(TEXT("off its box"), Clear(At, Box, 0.0));
	const FDreamCityTrack& Lane = Graph.GetTrack(Kerb);
	const double Line = Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length;
	if (TestTrue(TEXT("a place near the line"), Sim.FindStoppingPlace(Kerb, Line, Length, 3000.0, At)))
	{
		TestTrue(TEXT("10 m short of it at least"), At <= Line - 1000.0 + 1.0);
	}
	TestFalse(TEXT("none within a metre of the middle of the crossing"), Sim.FindStoppingPlace(Kerb, 5200.0, Length, 100.0, At));
	// Between two crossings 10 m apart: no room as the others leave it; one that has to stands there all the same, off both.
	const FDreamCityTrackSpan Next{ Kerb, 6400.0, 6800.0 };
	Sim.SetKeepClear({ Crossing, Next });
	TestFalse(TEXT("no place between crossings 10 m apart"), Sim.FindStoppingPlace(Kerb, 5900.0, Length, 300.0, At));
	if (TestTrue(TEXT("but where it must"), Sim.FindStoppingPlace(Kerb, 5900.0, Length, 300.0, At, true)))
	{
		TestTrue(FString::Printf(TEXT("off both crossings: %.0f"), At), Clear(At, Crossing, 0.0) && Clear(At, Next, 0.0));
	}
	return true;
}
}

#endif
