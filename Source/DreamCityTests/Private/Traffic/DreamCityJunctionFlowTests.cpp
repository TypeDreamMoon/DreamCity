// Copyright DreamMoon. All Rights Reserved.

// Getting through a junction (Traffic.md, Junctions): at one with lights each road in goes in its turn; at a four-way stop the
// four that come at once each go in turn; and on a main road one turning across a stream of traffic, and one stopped on the
// side street, are let go once they have waited long enough -- none waits for ever.

#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityJunctionFlowTests
{
	constexpr double Step = 1.0 / 30.0;

	FDreamCityTrafficSettings Settings(const int32 MaxVehicles, const double Density)
	{
		FDreamCityTrafficSettings Out;
		Out.MaxVehicles = MaxVehicles;
		Out.Density = Density;
		Out.SpawnRadius = 15000.0;
		Out.MinSpawnDistance = 3000.0;
		Out.DespawnRadius = 60000.0;
		Out.ViewDistance = 60000.0;
		return Out;
	}

	/** The avenue's lanes going along it, and the street's across it. */
	bool AlongTheAvenue(const FDreamCityLaneGraph& Graph, const int32 Track)
	{
		FVector Way;
		Graph.PointAt(Track, Graph.GetTrack(Track).Length * 0.5, &Way);
		return FMath::Abs(Way.X) > 0.7;
	}

	/** Each lane's rule: the avenue's ranked over the street's, the street told how its traffic comes in. */
	TArray<FDreamCityLaneRule> Rules(const FDreamCityLaneGraph& Graph, const EDreamCityControl Avenue, const EDreamCityControl Street, const int32 AvenueRank)
	{
		TArray<FDreamCityLaneRule> Out;
		Out.SetNum(Graph.NumLanes());
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			const bool bAvenue = AlongTheAvenue(Graph, Track);
			Out[Track].Control = bAvenue ? Avenue : Street;
			Out[Track].Rank = bAvenue ? AvenueRank : 1;
		}
		return Out;
	}

	/** A lane by where its middle is and which way it goes; the one by the kerb or the one beside it. */
	int32 LaneWhere(const FDreamCityLaneGraph& Graph, const TFunctionRef<bool(const FVector&, const FVector&)> Is, const bool bKerb)
	{
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			const FDreamCityTrack& Lane = Graph.GetTrack(Track);
			FVector Way;
			const FVector Middle = Graph.PointAt(Track, Lane.Length * 0.5, &Way);
			const bool bByKerb = Lane.Right == INDEX_NONE;
			if (Is(Middle, Way) && (bByKerb == bKerb || (Lane.Left == INDEX_NONE && Lane.Right == INDEX_NONE)))
			{
				return Track;
			}
		}
		return INDEX_NONE;
	}

	const FDreamCityVehicle* Find(const FDreamCityVehicleSim& Sim, const FDreamCityAgentHandle& Handle)
	{
		return Sim.GetVehicles().Find(Handle);
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLightsFlowTest, "DreamCity.Traffic.Junctions.AtAJunctionWithLightsEveryRoadInGetsThroughInItsTurn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLightsFlowTest::RunTest(const FString& Parameters)
{
	// The avenue and the street ranked alike and told nothing: lights. Busy for four minutes: nobody stands longer than the
	// others' greens and a little more, and traffic keeps going through.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	const FDreamCityTrafficSettings Told = Settings(60, 40.0);
	FDreamCityVehicleSim Sim(Graph, {}, {}, Told, 7, {}, Rules(*Graph, EDreamCityControl::Auto, EDreamCityControl::Auto, 1));
	const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
	Sim.Populate({ Viewer });
	const double Cycle = 4.0 * (Told.Green + Told.Yellow + Told.AllRed);
	double LongestStanding = 0.0;
	TSet<uint32> Through;
	for (int32 Round = 0; Round < 30 * 240; ++Round)
	{
		Sim.Step(Step, { Viewer });
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			LongestStanding = FMath::Max(LongestStanding, Vehicle.Standing);
			if (Round > 30 * 120 && Vehicle.Place.Track >= Graph->NumLanes())
			{
				Through.Add(Vehicle.Number);
			}
		});
	}
	TestTrue(FString::Printf(TEXT("nobody stands longer than a cycle and a half: %.0f s at most, the cycle %.0f s"), LongestStanding, Cycle), LongestStanding < Cycle * 1.5);
	TestTrue(FString::Printf(TEXT("traffic keeps going through: %d in the last two minutes"), Through.Num()), Through.Num() >= 20);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFourWayStopTest, "DreamCity.Traffic.Junctions.AtAFourWayStopFourComingAtOnceEachGoesInTurn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFourWayStopTest::RunTest(const FString& Parameters)
{
	// Every road told to stop: one coming on each, as far from its line and as fast, at once, each going straight over. Each
	// stops, and they go one after another, none waiting on another for ever.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	FDreamCityVehicleSim Sim(Graph, {}, {}, Settings(4, 0.0), 7, {}, Rules(*Graph, EDreamCityControl::Stop, EDreamCityControl::Stop, 1));
	const int32 Ins[] = {
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.X > 0.7 && M.X < 0.0; }, true),
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.X < -0.7 && M.X > 0.0; }, true),
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.Y > 0.7 && M.Y < 0.0; }, true),
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.Y < -0.7 && M.Y > 0.0; }, true) };
	const int32 Outs[] = {
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.X > 0.7 && M.X > 0.0; }, true),
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.X < -0.7 && M.X < 0.0; }, true),
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.Y > 0.7 && M.Y > 0.0; }, true),
		LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.Y < -0.7 && M.Y < 0.0; }, true) };
	TArray<FDreamCityAgentHandle> Four;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		if (!TestTrue(FString::Printf(TEXT("road %d in and out"), Index), Ins[Index] != INDEX_NONE && Outs[Index] != INDEX_NONE))
		{
			return true;
		}
		const FDreamCityTrack& Lane = Graph->GetTrack(Ins[Index]);
		const double Line = Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length;
		const FDreamCityAgentHandle Handle = Sim.Add(Ins[Index], Line - 3000.0, 800.0, 0);
		Sim.SetGoal(Handle, Outs[Index], Graph->GetTrack(Outs[Index]).Length * 0.5);
		Four.Add(Handle);
	}
	const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
	TArray<double> ThroughAt;
	ThroughAt.Init(-1.0, 4);
	for (int32 Round = 0; Round < 30 * 60; ++Round)
	{
		Sim.Step(Step, { Viewer });
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const FDreamCityVehicle* Vehicle = Find(Sim, Four[Index]);
			if (ThroughAt[Index] < 0.0 && Vehicle && Vehicle->Place.Track == Outs[Index])
			{
				ThroughAt[Index] = Round * Step;
			}
		}
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		TestTrue(FString::Printf(TEXT("road %d's gets over: after %.1f s"), Index, ThroughAt[Index]), ThroughAt[Index] >= 0.0 && ThroughAt[Index] < 45.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTurnAcrossStreamTest, "DreamCity.Traffic.Junctions.OneTurningAcrossAStreamAndOneStoppedOnTheSideStreetAreLetThrough",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTurnAcrossStreamTest::RunTest(const FString& Parameters)
{
	// The avenue over the street, the street told to stop. Oncoming on the avenue, a car every 2.5 s -- never the 3 s one turning
	// across it asks for. One on the avenue turning across it into the street, one stopped at the street's line to go over the
	// avenue: each has gone through within a minute, and no car of the stream stands for long.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
	const FDreamCityTrafficSettings Told = Settings(40, 0.0);
	FDreamCityVehicleSim Sim(Graph, {}, {}, Told, 7, {}, Rules(*Graph, EDreamCityControl::Auto, EDreamCityControl::Stop, 3));
	const bool bRight = Told.bKeepRight;
	// Coming east to turn across: by the centre line; the stream from the east, in both its lanes.
	const int32 TurnIn = LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.X > 0.7 && M.X < 0.0; }, false);
	const int32 StreamKerb = LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.X < -0.7 && M.X > 0.0; }, true);
	const int32 StreamInner = LaneWhere(*Graph, [](const FVector& M, const FVector& W) { return W.X < -0.7 && M.X > 0.0; }, false);
	// Turning across from going east is towards -Y keeping right, +Y keeping left: out along the street that way.
	const int32 TurnOut = LaneWhere(*Graph, [bRight](const FVector& M, const FVector& W) { return bRight ? (W.Y < -0.7 && M.Y < 0.0) : (W.Y > 0.7 && M.Y > 0.0); }, true);
	// Stopped on the street, on the side the turn goes into, to go straight over.
	const int32 StreetIn = LaneWhere(*Graph, [bRight](const FVector& M, const FVector& W) { return bRight ? (W.Y > 0.7 && M.Y < 0.0) : (W.Y < -0.7 && M.Y > 0.0); }, true);
	const int32 StreetOut = LaneWhere(*Graph, [bRight](const FVector& M, const FVector& W) { return bRight ? (W.Y > 0.7 && M.Y > 0.0) : (W.Y < -0.7 && M.Y < 0.0); }, true);
	if (!TestTrue(TEXT("the lanes"), TurnIn != INDEX_NONE && StreamKerb != INDEX_NONE && StreamInner != INDEX_NONE && TurnOut != INDEX_NONE && StreetIn != INDEX_NONE && StreetOut != INDEX_NONE))
	{
		return true;
	}
	const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
	const auto LineOf = [&](const int32 Track) { const FDreamCityTrack& Lane = Graph->GetTrack(Track); return Lane.StopAt >= 0.0 ? Lane.StopAt : Lane.Length; };
	FDreamCityVehicleOrders Keep;
	Keep.ChangeLanes = -1;
	// The stream going ten seconds first, then the two come.
	FDreamCityAgentHandle Turner;
	FDreamCityAgentHandle Stopper;
	double TurnedAt = -1.0;
	double CrossedAt = -1.0;
	double NextInStream = 0.0;
	double LongestInStream = 0.0;
	for (int32 Round = 0; Round < 30 * 90; ++Round)
	{
		const double Now = Round * Step;
		if (Now >= NextInStream && Now < 75.0)
		{
			for (const int32 Lane : { StreamKerb, StreamInner })
			{
				Sim.SetOrders(Sim.Add(Lane, 100.0, 1100.0, 0), Keep);
			}
			NextInStream = Now + 2.5;
		}
		if (Round == 30 * 10)
		{
			Turner = Sim.Add(TurnIn, LineOf(TurnIn) - 4000.0, 800.0, 0);
			Sim.SetGoal(Turner, TurnOut, Graph->GetTrack(TurnOut).Length * 0.5);
			Sim.SetOrders(Turner, Keep);
			Stopper = Sim.Add(StreetIn, LineOf(StreetIn) - 2000.0, 500.0, 0);
			Sim.SetGoal(Stopper, StreetOut, Graph->GetTrack(StreetOut).Length * 0.5);
			Sim.SetOrders(Stopper, Keep);
		}
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* A = Find(Sim, Turner);
		const FDreamCityVehicle* B = Find(Sim, Stopper);
		TurnedAt = TurnedAt < 0.0 && A && A->Place.Track == TurnOut ? Now - 10.0 : TurnedAt;
		CrossedAt = CrossedAt < 0.0 && B && B->Place.Track == StreetOut ? Now - 10.0 : CrossedAt;
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			if (Vehicle.Place.Track == StreamKerb || Vehicle.Place.Track == StreamInner)
			{
				LongestInStream = FMath::Max(LongestInStream, Vehicle.Standing);
			}
		});
	}
	TestTrue(FString::Printf(TEXT("the one turning across has turned: %.1f s after it came"), TurnedAt), TurnedAt >= 0.0 && TurnedAt < 40.0);
	TestTrue(FString::Printf(TEXT("the one stopped on the street has gone over: %.1f s after it came"), CrossedAt), CrossedAt >= 0.0 && CrossedAt < 50.0);
	TestTrue(FString::Printf(TEXT("none of the stream stands long: %.1f s at most"), LongestInStream), LongestInStream < 20.0);
	return true;
}
}

#endif
