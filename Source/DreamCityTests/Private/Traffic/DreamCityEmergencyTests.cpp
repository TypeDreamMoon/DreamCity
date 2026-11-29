// Copyright DreamMoon. All Rights Reserved.

// Making way for a vehicle with the way (Traffic.md, Emergency): on an avenue, one ahead of it in its lane moves over to the
// lane by the kerb and slows; in the lane by the kerb with none to move over to, one pulls aside and stops as it comes near,
// and it goes by on the far side -- never overlapping; at a junction, one coming up to a way across its own stops for it
// green or not, and it goes through a red light slowly.

#include "DreamCityLaneGraph.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityEmergencyTests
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

	FDreamCityViewer Viewer()
	{
		FDreamCityViewer Out;
		Out.Location = FVector(0.0, 0.0, 1000.0);
		Out.Forward = FVector::ForwardVector;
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

	/** One with the way coming up behind another, both in Lane, on an avenue of lanes Width wide: whether the other moved to
	 *  the lane by the kerb, how fast it went at most once it had, whether it stopped aside, whether the one with the way got
	 *  past it, and whether the two ever overlapped. */
	struct FBehind
	{
		bool bMovedOver = false;
		double FastestAfter = 0.0;
		bool bStoppedAside = false;
		bool bPassed = false;
		bool bOverlapped = false;
		FString FirstOverlap;
	};

	FBehind Behind(FAutomationTestBase& Test, const float Width, const bool bInKerbLane)
	{
		FBehind Out;
		const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(Test);
		FDreamCityTraffic Traffic = Layout.Traffic;
		for (FDreamCityLane& Lane : Traffic.Lanes)
		{
			Lane.Width = Width;
		}
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Traffic), {}, {}, Settings(), 9);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		const int32 Kerb = KerbLane(Graph);
		if (!Test.TestTrue(TEXT("the avenue's lane by the kerb"), Kerb != INDEX_NONE))
		{
			return Out;
		}
		const int32 Lane = bInKerbLane ? Kerb : Graph.GetTrack(Kerb).Left;
		const FDreamCityAgentHandle Slow = Sim.Add(Lane, 4000.0, 700.0, 0);
		const FDreamCityAgentHandle Ambulance = Sim.Add(Lane, 500.0, 1200.0, 0);
		// By the kerb, kept to its lane: a road of one lane each way, as far as it goes.
		FDreamCityVehicleOrders Siren;
		Siren.bPriority = true;
		Siren.ChangeLanes = bInKerbLane ? int8(-1) : int8(0);
		Sim.SetOrders(Ambulance, Siren);
		FDreamCityVehicleOrders Keep;
		Keep.ChangeLanes = -1;
		Keep.SpeedFactor = 0.6;
		Sim.SetOrders(Slow, Keep);
		const double Width_ = Sim.GetKinds()[0].Width;
		const double Length = Sim.GetKinds()[0].Length;
		for (int32 Round = 0; Round < 30 * 40 && !Out.bPassed; ++Round)
		{
			Sim.Step(Step, { Viewer() });
			const FDreamCityVehicle* A = Sim.GetVehicles().Find(Ambulance);
			const FDreamCityVehicle* B = Sim.GetVehicles().Find(Slow);
			if (!A || !B)
			{
				break;
			}
			Out.bMovedOver |= B->Place.Track == Kerb && Lane != Kerb;
			// While it comes on behind.
			const bool bBehind = A->Place.Distance < B->Place.Distance - Length;
			if (Out.bMovedOver && bBehind)
			{
				Out.FastestAfter = FMath::Max(Out.FastestAfter, B->Speed);
			}
			Out.bStoppedAside |= B->Speed < 200.0 && B->Side > 50.0;
			if (A->Place.Track == B->Place.Track)
			{
				const bool bAlong = A->Place.Distance > B->Place.Distance - Length && A->Place.Distance - Length < B->Place.Distance;
				const bool bOver = bAlong && FMath::Abs(A->Side - B->Side) < Width_;
				if (bOver && !Out.bOverlapped)
				{
					Out.FirstOverlap = FString::Printf(TEXT("at %.1f s on track %d: with the way at %.0f side %.0f offset %.0f, the other at %.0f side %.0f offset %.0f, yield %d"),
						Round * Step, A->Place.Track, A->Place.Distance, A->Side, A->Offset, B->Place.Distance, B->Side, B->Offset, int32(B->Yield));
				}
				Out.bOverlapped |= bOver;
			}
			Out.bPassed |= A->Place.Track == B->Place.Track ? A->Place.Distance - Length > B->Place.Distance : A->Place.Distance > B->Place.Distance + Length;
		}
		return Out;
	}
}

namespace DreamCityEmergencyTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEmergencyAvenueTest, "DreamCity.Life.Traffic.OnesAheadMakeWayForOneWithTheWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEmergencyAvenueTest::RunTest(const FString& Parameters)
{
	// Test 17: two lanes -- the one ahead moves over to the kerb and slows; the lane by the kerb -- it pulls aside, stops, and is
	// passed on the far side.
	const FBehind Over = Behind(*this, 350.0f, false);
	AddInfo(FString::Printf(TEXT("two lanes: moved over %d, fastest after %.0f cm/s, passed %d; %s"), Over.bMovedOver, Over.FastestAfter, Over.bPassed, *Over.FirstOverlap));
	TestTrue(TEXT("in its lane, the one ahead moves over to the lane by the kerb"), Over.bMovedOver);
	TestTrue(TEXT("and goes no faster than 30 km/h"), Over.FastestAfter <= 30.0 / 3.6 * 100.0 + 10.0);
	TestTrue(TEXT("and is passed"), Over.bPassed);
	TestFalse(TEXT("never overlapping"), Over.bOverlapped);
	const FBehind Aside = Behind(*this, 350.0f, true);
	AddInfo(FString::Printf(TEXT("by the kerb: slowed aside %d, passed %d; %s"), Aside.bStoppedAside, Aside.bPassed, *Aside.FirstOverlap));
	TestTrue(TEXT("by the kerb, it pulls aside and all but stops"), Aside.bStoppedAside);
	TestTrue(TEXT("and is passed on the far side"), Aside.bPassed);
	TestFalse(TEXT("never overlapping"), Aside.bOverlapped);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEmergencyJunctionTest, "DreamCity.Life.Traffic.AtAJunctionOneWithTheWayIsStoppedForAndGoesThroughRed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEmergencyJunctionTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, {}, Settings(), 3);
	const FDreamCityLaneGraph& Graph = Sim.GetGraph();
	// A lane into a junction with lights whose movement is red now, and another lane whose movement is green and crosses it: as
	// the lights come round to such a pair.
	int32 RedLane = INDEX_NONE;
	int32 RedMove = INDEX_NONE;
	int32 GreenLane = INDEX_NONE;
	int32 GreenMove = INDEX_NONE;
	for (int32 Wait = 0; Wait < 30 * 120 && RedLane == INDEX_NONE; ++Wait)
	{
	Sim.Step(Step, { Viewer() });
	for (int32 Lane = 0; Lane < Graph.NumLanes() && RedLane == INDEX_NONE; ++Lane)
	{
		for (const int32 Move : Graph.NextOf(Lane))
		{
			if (Sim.SignalOf(Move) != EDreamCitySignal::Red || Graph.GetTrack(Lane).StopAt < 1200.0)
			{
				continue;
			}
			for (const int32 Across : Sim.ConflictsOf(Move))
			{
				if (Sim.SignalOf(Across) == EDreamCitySignal::Green && !Graph.PreviousOf(Across).IsEmpty() && Graph.GetTrack(Graph.PreviousOf(Across)[0]).StopAt > 1200.0)
				{
					RedLane = Lane;
					RedMove = Move;
					GreenMove = Across;
					GreenLane = Graph.PreviousOf(Across)[0];
					break;
				}
			}
			if (RedLane != INDEX_NONE)
			{
				break;
			}
		}
	}
	}
	if (!TestTrue(TEXT("a red way and a green one across it"), RedLane != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityTrack& Red = Graph.GetTrack(RedLane);
	const FDreamCityTrack& Green = Graph.GetTrack(GreenLane);
	// With the way, 10 m short of its red light; another 10 m short of its green one, across it.
	const FDreamCityAgentHandle Ambulance = Sim.Add(RedLane, Red.StopAt - 1000.0, 600.0, 0);
	const FDreamCityAgentHandle Other = Sim.Add(GreenLane, Green.StopAt - 1000.0, 600.0, 0);
	const TConstArrayView<int32> RedOnto = Graph.NextOf(RedMove);
	const TConstArrayView<int32> GreenOnto = Graph.NextOf(GreenMove);
	if (!TestTrue(TEXT("both ways lead on"), !RedOnto.IsEmpty() && !GreenOnto.IsEmpty()))
	{
		return true;
	}
	Sim.SetWay(Ambulance, { RedLane, RedMove, RedOnto[0] }, 1000.0);
	Sim.SetWay(Other, { GreenLane, GreenMove, GreenOnto[0] }, 1000.0);
	FDreamCityVehicleOrders Siren;
	Siren.bPriority = true;
	Sim.SetOrders(Ambulance, Siren);
	bool bThrough = false;
	bool bOtherStoppedShort = false;
	bool bOtherInFirst = false;
	double FastestThroughRed = 0.0;
	for (int32 Round = 0; Round < 30 * 20 && !bThrough; ++Round)
	{
		Sim.Step(Step, { Viewer() });
		const FDreamCityVehicle* A = Sim.GetVehicles().Find(Ambulance);
		const FDreamCityVehicle* B = Sim.GetVehicles().Find(Other);
		if (!A || !B)
		{
			break;
		}
		bOtherInFirst |= B->Place.Track == GreenMove && A->Place.Track == RedLane;
		bOtherStoppedShort |= B->Place.Track == GreenLane && B->Speed < 10.0 && Green.StopAt - B->Place.Distance < 800.0;
		if (A->Place.Track == RedMove && Sim.SignalOf(RedMove) == EDreamCitySignal::Red)
		{
			FastestThroughRed = FMath::Max(FastestThroughRed, A->Speed);
		}
		bThrough |= A->Place.Track == RedOnto[0];
	}
	AddInfo(FString::Printf(TEXT("through %d, the other stopped short %d, in first %d, fastest through red %.0f cm/s"), bThrough, bOtherStoppedShort, bOtherInFirst,
		FastestThroughRed));
	TestTrue(TEXT("with the way, it goes through its red light"), bThrough);
	TestTrue(TEXT("slowly"), FastestThroughRed <= 15.0 / 3.6 * 100.0 + 50.0);
	TestTrue(TEXT("the one across, on green, stops short for it"), bOtherStoppedShort && !bOtherInFirst);
	return true;
}
}

#endif
