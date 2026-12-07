// Copyright DreamMoon. All Rights Reserved.

// Pulling over on an avenue (Traffic.md, Pulling over): one told to pulls in to its place by the kerb, signalling, stands there
// as long as it was told and goes back into its lane, signalling, once there is room behind it; one coming up behind passes it
// beside it, slowly, where the lane is wide enough, and else follows it -- the two never overlapping.

#include "DreamCityCity.h"
#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityProjectFixture.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPullOverBodyHeldTest, "DreamCity.Life.Traffic.OneWhoseBodyIsDrivenHeldShortOfItsPlaceIsNotDrawnOverWhileItStands",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPullOverBodyHeldTest::RunTest(const FString& Parameters)
{
	// A body pulling in to its place, held short of it -- a level crossing shut across its lane -- standing there: a body standing
	// still goes over no further -- held just as it began to ease over, 30 m short --, so where the traffic draws it stays where
	// it stands, not drifting on towards the kerb until the body is so far off it that it is let go of as knocked off its way.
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
	FDreamCityObstacle Shut;
	Shut.Track = Kerb;
	Shut.Distance = 3230.0;
	Shut.Length = 10.0;
	Sim.SetObstacles({ Shut });
	const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
	double Speed = 800.0;
	double StoodSide = -1.0;
	double StoodFor = 0.0;
	double SideThen = 0.0;
	for (int32 Round = 0; Round < 30 * 40 && StoodFor < 10.0; ++Round)
	{
		Sim.Step(Step, { Viewer });
		const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Handle);
		if (!Vehicle)
		{
			break;
		}
		Speed = FMath::Clamp(Vehicle->Command, Speed - 200.0 * Step, Speed + 200.0 * Step);
		Sim.Advance(Handle, Speed * Step, Speed);
		if (Vehicle->Speed < 1.0 && Vehicle->PullStage == EDreamCityPullStage::Pulling)
		{
			StoodSide = StoodSide < 0.0 ? Vehicle->Side : StoodSide;
			StoodFor += Step;
			SideThen = Vehicle->Side;
		}
	}
	AddInfo(FString::Printf(TEXT("stood %.1f s short of its place: drawn %.0f cm over as it stopped, %.0f cm after"), StoodFor, StoodSide, SideThen));
	TestTrue(TEXT("held short of its place, standing"), StoodFor >= 10.0);
	TestTrue(FString::Printf(TEXT("drawn no further over while it stands: %.0f cm to %.0f cm"), StoodSide, SideThen), FMath::Abs(SideThen - StoodSide) < 5.0);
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

	/** How long and wide one to come to stand is: a patrol car, which is what is sent as an ambulance where there is none, and
	 *  an ambulance's own mesh, by its bounds -- as the traffic sizes them. At the ends of where it may stand too, or not. */
	struct FStoppingSize
	{
		const TCHAR* Name;
		double Length;
		double Width;
		bool bEnds;
	};
	const FStoppingSize StoppingSizes[] = { { TEXT("500 by 185 cm"), 500.0, 185.0, false }, { TEXT("570 by 200 cm"), 570.0, 200.0, true } };

	/** One of Size driven to a place by the kerb, its lane's crossings kept clear as Crossings says: whether it comes to stand
	 *  there, after how long, and where its front was in the end, 90 s at most. */
	struct FSettled
	{
		double After = -1.0;
		double Front = 0.0;
		double Speed = 0.0;
		EDreamCityPullStage Stage = EDreamCityPullStage::None;
	};

	TUniquePtr<FDreamCityVehicleSim> ShortStretchSim(const FDreamCityLayout& Layout, const FStoppingSize& Size)
	{
		// The avenue over the street: no lights to wait at.
		const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
		FDreamCityVehicleKind Van;
		Van.Length = Size.Length;
		Van.Width = Size.Width;
		TArray<FDreamCityLaneRule> Rules;
		Rules.SetNum(Graph->NumLanes());
		for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
		{
			FVector Along;
			Graph->PointAt(Track, Graph->GetTrack(Track).Length * 0.5, &Along);
			const bool bAvenue = FMath::Abs(Along.X) > 0.7;
			Rules[Track].Rank = bAvenue ? 3 : 1;
			Rules[Track].Control = bAvenue ? EDreamCityControl::Auto : EDreamCityControl::Stop;
		}
		return MakeUnique<FDreamCityVehicleSim>(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Van }, Settings(), 5, TArray<bool>(), Rules);
	}

	FSettled Settle(const FDreamCityLayout& Layout, const int32 Lane, const double Place, const TArray<FDreamCityTrackSpan>& Crossings, const bool bSiren, const FStoppingSize& Size)
	{
		const TUniquePtr<FDreamCityVehicleSim> Sim = ShortStretchSim(Layout, Size);
		Sim->SetKeepClear(Crossings);
		const FDreamCityAgentHandle Handle = Sim->Add(Lane, Place - 8000.0, 800.0, 0);
		FDreamCityVehicleOrders Orders;
		Orders.ChangeLanes = -1;
		Orders.bPriority = bSiren;
		Orders.PullOver.Track = Lane;
		Orders.PullOver.Distance = Place;
		Orders.PullOver.Side = 1000.0;
		Orders.PullOver.Dwell = 1000.0;
		Sim->SetOrders(Handle, Orders);
		const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
		FSettled Out;
		for (int32 Round = 0; Round < 30 * 90 && Out.After < 0.0; ++Round)
		{
			Sim->Step(Step, { Viewer });
			const FDreamCityVehicle* Vehicle = Sim->GetVehicles().Find(Handle);
			if (!Vehicle)
			{
				break;
			}
			Out.Front = Vehicle->Place.Track == Lane ? Vehicle->Place.Distance : -1.0;
			Out.Speed = Vehicle->Speed;
			Out.Stage = Vehicle->PullStage;
			Out.After = Vehicle->PullStage == EDreamCityPullStage::Standing ? (Round + 1) * Step : -1.0;
		}
		return Out;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPullOverShortStretchTest, "DreamCity.Life.Traffic.SentToAShortStretchBetweenCrossingsOneDrivesThereAndComesToStand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPullOverShortStretchTest::RunTest(const FString& Parameters)
{
	// The stretch as a block of a close grid has it: 15 m between its crossings, its stop line half a metre short of the one
	// ahead, called to 1 m short of the line. No place there as the others leave room; where it must, there is one -- and one
	// sent there drives to it and comes to stand, its siren on or not.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentAvenue(*this);
	for (const FStoppingSize& Size : StoppingSizes)
	{
		const TUniquePtr<FDreamCityVehicleSim> Sim = ShortStretchSim(Layout, Size);
		const int32 Lane = KerbLane(Sim->GetGraph());
		if (!TestTrue(TEXT("the avenue has a lane by the kerb"), Lane != INDEX_NONE) || !TestTrue(TEXT("with a stop line"), Sim->GetGraph().GetTrack(Lane).StopAt > 10000.0))
		{
			return true;
		}
		const double Line = Sim->GetGraph().GetTrack(Lane).StopAt;
		const FDreamCityTrackSpan Behind{ Lane, Line - 1950.0, Line - 1450.0 };
		const FDreamCityTrackSpan Ahead{ Lane, Line + 50.0, Line + 550.0 };
		Sim->SetKeepClear({ Behind, Ahead });
		double Place = 0.0;
		TestFalse(TEXT("no place there as the others leave room"), Sim->FindStoppingPlace(Lane, Line - 100.0, Size.Length, 600.0, Place));
		if (!TestTrue(TEXT("one where it must"), Sim->FindStoppingPlace(Lane, Line - 100.0, Size.Length, 600.0, Place, true)))
		{
			return true;
		}
		struct FCase
		{
			const TCHAR* Name;
			TArray<FDreamCityTrackSpan> Crossings;
		};
		const FCase Cases[] = {
			{ TEXT("both crossings"), { Behind, Ahead } }, { TEXT("only the one ahead"), { Ahead } }, { TEXT("only the one behind"), { Behind } }, { TEXT("no crossing"), {} } };
		for (const bool bSiren : { true, false })
		{
			for (const FCase& Case : Cases)
			{
				const FSettled Got = Settle(Layout, Lane, Place, Case.Crossings, bSiren, Size);
				const FString What = FString::Printf(TEXT("%s: %s, siren %s: stood after %.1f s, its front %.1f cm short of its place (%.1f short of the line, %.1f short of the crossing ahead, its back %.1f past the one behind), %.2f cm/s, stage %d"),
					Size.Name, Case.Name, bSiren ? TEXT("on") : TEXT("off"), Got.After, Place - Got.Front, Line - Got.Front, Ahead.From - Got.Front, Got.Front - Size.Length - Behind.To, Got.Speed, int32(Got.Stage));
				AddInfo(What);
				TestTrue(What, Got.After >= 0.0);
			}
		}
		// Right where a crossing begins, and a hundredth of a centimetre past it, as a float may keep it: it stands there too.
		const FDreamCityTrackSpan Middle{ Lane, Line * 0.8, Line * 0.8 + 400.0 };
		for (const double Past : { 0.0, 0.01 })
		{
			const FSettled Got = Settle(Layout, Lane, Middle.From + Past, { Middle }, true, Size);
			TestTrue(FString::Printf(TEXT("%s: %.2f cm past where a crossing begins: stood after %.1f s, %.1f cm short of it"), Size.Name, Past, Got.After, Middle.From - Got.Front), Got.After >= 0.0);
		}
	}
	return true;
}

	/** An avenue crossed by two streets HALF m either way of its middle: its lanes between them 12 m shorter than they are
	 *  apart, a crossing at either end. */
	const TCHAR* const BlockCity = TEXT(R"DCT(city Block(Seed = 13)
{
    Boundary = rect(Size = (400m, 200m));

    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Avenue);
        West = line((-HALFm, -110m), (-HALFm, 110m), Class = Street);
        East = line((HALFm, -110m), (HALFm, 110m), Class = Street);
        class Avenue { Width = 14m; Sidewalk = 6.5m; Lanes = (2, 2); Corner = 5m; Crossing = 4m; }
        class Street { Width = 7m; Sidewalk = 2m; Lanes = (1, 1); Corner = 2.5m; Crossing = 2.5m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	/**
	 * A block between streets Half m either way, its crossings the city's own: to every half metre along its lane by the kerb
	 * that one of Size finds a place to stop at -- as the others leave room, and with bSent, where there is none, where it
	 * must -- one driving up to it comes to stand there, off both crossings and short of the line, whether nothing, lights or
	 * a stop sign stand at the junction ahead: with those as soon as with nothing, or within a second of it. That second is
	 * only a limit against going back, set once the times were known (34.2 s and 10.3 s before): nothing asks for it. Where it
	 * finds it may stand, centimetre by centimetre, is as the distances have it; with bEnds, to either end of that as well.
	 */
	void StandAllAlongABlock(FAutomationTestBase& Test, const int32 Half, const bool bSent, const FStoppingSize& Size)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Block.dct"), FString(BlockCity).Replace(TEXT("HALF"), *FString::FromInt(Half)));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Block.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
		const FDreamCityWalkGraph Walks(Layout.Traffic);
		const TArray<FDreamCityTrackSpan> Crossings = FDreamCityCrossings(Layout.Traffic, *Graph, Walks).KeepClear(Walks);
		int32 Lane = INDEX_NONE;
		int32 Before = INDEX_NONE;
		for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
		{
			const FDreamCityTrack& Of = Graph->GetTrack(Track);
			FVector Along;
			const FVector Middle = Graph->PointAt(Track, Of.Length * 0.5, &Along);
			if (Along.X > 0.9 && Of.Left != INDEX_NONE && Of.Right == INDEX_NONE)
			{
				Lane = FMath::Abs(Middle.X) < 500.0 ? Track : Lane;
				Before = Middle.X < -Half * 100.0 ? Track : Before;
			}
		}
		if (!Test.TestTrue(TEXT("the block's lane by the kerb, and the one before it"), Lane != INDEX_NONE && Before != INDEX_NONE))
		{
			return;
		}
		const FDreamCityTrack& Block = Graph->GetTrack(Lane);
		FString Spans;
		int32 On = 0;
		for (const FDreamCityTrackSpan& Span : Crossings)
		{
			if (Span.Track == Lane)
			{
				Spans += FString::Printf(TEXT(" [%.1f, %.1f]"), Span.From, Span.To);
				++On;
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%s: the block's lane: %.1f cm long, its line at %.1f, crossings%s"), Size.Name, Block.Length, Block.StopAt, *Spans));
		Test.TestTrue(FString::Printf(TEXT("its junctions take 6 m of either end: %.1f cm"), Block.Length), FMath::Abs(Block.Length - (Half * 200.0 - 1200.0)) < 50.0);
		Test.TestEqual(TEXT("a crossing at either end"), On, 2);

		FDreamCityVehicleKind Van;
		Van.Length = Size.Length;
		Van.Width = Size.Width;
		const FDreamCityViewer Viewer = [] { FDreamCityViewer V; V.Location = FVector(0.0, 0.0, 1000.0); V.Forward = FVector::ForwardVector; return V; }();
		struct FJunctions
		{
			const TCHAR* Name;
			EDreamCityControl Avenue;
			EDreamCityControl Street;
			int32 Rank;
		};
		const FJunctions Ways[] = { { TEXT("nothing"), EDreamCityControl::Auto, EDreamCityControl::Stop, 3 },
			{ TEXT("lights"), EDreamCityControl::Auto, EDreamCityControl::Auto, 1 }, { TEXT("a stop sign"), EDreamCityControl::Stop, EDreamCityControl::Stop, 1 } };
		double SlowestFree = -1.0;
		for (const FJunctions& Way : Ways)
		{
			TArray<FDreamCityLaneRule> Rules;
			Rules.SetNum(Graph->NumLanes());
			for (int32 Track = 0; Track < Graph->NumLanes(); ++Track)
			{
				FVector Along;
				Graph->PointAt(Track, Graph->GetTrack(Track).Length * 0.5, &Along);
				const bool bAvenue = FMath::Abs(Along.X) > 0.7;
				Rules[Track].Rank = bAvenue ? Way.Rank : 1;
				Rules[Track].Control = bAvenue ? Way.Avenue : Way.Street;
			}
			const auto Make = [&]
			{
				TUniquePtr<FDreamCityVehicleSim> Sim = MakeUnique<FDreamCityVehicleSim>(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ Van }, Settings(), 5, TArray<bool>(), Rules);
				Sim->SetKeepClear(Crossings);
				return Sim;
			};
			// Where the calls have one stop, and which of them only where it must.
			TArray<double> Places;
			TArray<bool> Musts;
			const TUniquePtr<FDreamCityVehicleSim> Looked = Make();
			for (double Near = 0.0; Near <= Block.Length; Near += 50.0)
			{
				double At = 0.0;
				const bool bRoom = Looked->FindStoppingPlace(Lane, Near, Van.Length, 3000.0, At);
				if ((bRoom || (bSent && Looked->FindStoppingPlace(Lane, Near, Van.Length, 3000.0, At, true))) && !Places.ContainsByPredicate([At](const double Had) { return FMath::IsNearlyEqual(Had, At, 1.0); }))
				{
					Places.Add(At);
					Musts.Add(!bRoom);
				}
			}
			// Where its front may be, centimetre by centimetre: clear of the crossing behind -- by how far short of its place it
			// may stand, sent there -- and short of the line.
			double FirstFront = -1.0;
			double LastFront = -1.0;
			for (int32 Front = 0; Front <= FMath::FloorToInt32(Block.Length); ++Front)
			{
				double At = 0.0;
				if (Looked->FindStoppingPlace(Lane, Front, Van.Length, 0.0, At, bSent))
				{
					FirstFront = FirstFront < 0.0 ? Front : FirstFront;
					LastFront = Front;
				}
			}
			double Behind = 0.0;
			double AheadFrom = Block.Length;
			for (const FDreamCityTrackSpan& Span : Crossings)
			{
				if (Span.Track == Lane)
				{
					(Span.From < Block.Length * 0.5 ? Behind : AheadFrom) = Span.From < Block.Length * 0.5 ? Span.To : Span.From;
				}
			}
			const double FirstWanted = Behind + (bSent ? 60.0 : 300.0) + Van.Length;
			const double LastWanted = bSent ? Block.StopAt : Block.StopAt - 1000.0;
			const FString Range = FString::Printf(TEXT("%s: with %s ahead: its front may be from %.0f to %.0f, %.0f to %.0f by the distances"), Size.Name, Way.Name, FirstFront, LastFront, FirstWanted, LastWanted);
			Test.AddInfo(Range);
			Test.TestTrue(Range, FMath::IsNearlyEqual(FirstFront, FirstWanted, 0.5) && FMath::IsNearlyEqual(LastFront, LastWanted, 0.5));
			if (Size.bEnds)
			{
				for (const double End : { FirstFront, LastFront })
				{
					if (End >= 0.0 && !Places.ContainsByPredicate([End](const double Had) { return FMath::IsNearlyEqual(Had, End, 1.0); }))
					{
						Places.Add(End);
						Musts.Add(bSent);
					}
				}
			}
			Test.TestTrue(FString::Printf(TEXT("%s: with %s ahead, there are places to stop"), Size.Name, Way.Name), !Places.IsEmpty());
			int32 Stood = 0;
			double Slowest = 0.0;
			FString Tried;
			FString Not;
			FString Over;
			FString AtRest;
			for (int32 Index = 0; Index < Places.Num(); ++Index)
			{
				const double Place = Places[Index];
				const TUniquePtr<FDreamCityVehicleSim> Sim = Make();
				const FDreamCityAgentHandle Handle = Sim->Add(Before, Graph->GetTrack(Before).Length - 5000.0, 800.0, 0);
				FDreamCityVehicleOrders Orders;
				Orders.ChangeLanes = -1;
				Orders.PullOver.Track = Lane;
				Orders.PullOver.Distance = Place;
				Orders.PullOver.Side = 1000.0;
				Orders.PullOver.Dwell = 1000.0;
				Sim->SetOrders(Handle, Orders);
				Sim->SetGoal(Handle, Lane, Place);
				// Counted from when it is on the lane: lights may hold it before.
				double Since = -1.0;
				double After = -1.0;
				double Front = -1.0;
				for (double Time = 0.0; Time < 200.0 && After < 0.0 && (Since < 0.0 || Time - Since < 90.0); Time += Step)
				{
					Sim->Step(Step, { Viewer });
					const FDreamCityVehicle* Vehicle = Sim->GetVehicles().Find(Handle);
					if (!Vehicle)
					{
						break;
					}
					Since = Since < 0.0 && Vehicle->Place.Track == Lane ? Time : Since;
					Front = Vehicle->Place.Track == Lane ? Vehicle->Place.Distance : -1.0;
					After = Vehicle->PullStage == EDreamCityPullStage::Standing ? Time - Since : -1.0;
				}
				Tried += FString::Printf(TEXT(" %.0f%s"), Place, Musts[Index] ? TEXT("!") : TEXT(""));
				if (After < 0.0)
				{
					Not += FString::Printf(TEXT(" [%.0f: front at %.1f]"), Place, Front);
					continue;
				}
				++Stood;
				Slowest = FMath::Max(Slowest, After);
				// A second on, come to rest: how far it is from its place, the line and either crossing.
				for (int32 Round = 0; Round < 30; ++Round)
				{
					Sim->Step(Step, { Viewer });
				}
				const FDreamCityVehicle* Rests = Sim->GetVehicles().Find(Handle);
				const double Rest = Rests && Rests->Place.Track == Lane ? Rests->Place.Distance : -1.0;
				Test.AddInfo(FString::Printf(TEXT("%s: with %s ahead: to %.0f%s: stood %.2f s once on the lane; at rest its front at %.1f, %.1f short of its place, %.1f short of the line, %.1f short of the crossing ahead, its back %.1f past the one behind, %.1f cm/s"),
					Size.Name, Way.Name, Place, Musts[Index] ? TEXT("!") : TEXT(""), After, Rest, Place - Rest, Block.StopAt - Rest, AheadFrom - Rest, Rest - Van.Length - Behind, Rests ? Rests->Speed : -1.0));
				if (Rest > Block.StopAt || Rest > AheadFrom || Rest - Van.Length < Behind || FMath::Abs(Place - Rest) > 60.0 || !Rests || Rests->Speed > 1.0)
				{
					AtRest += FString::Printf(TEXT(" [%.0f: from %.1f to %.1f]"), Place, Rest - Van.Length, Rest);
				}
				bool bOver = Front > Block.StopAt;
				for (const FDreamCityTrackSpan& Span : Crossings)
				{
					bOver |= Span.Track == Lane && Front > Span.From && Front - Van.Length < Span.To;
				}
				if (bOver)
				{
					Over += FString::Printf(TEXT(" [%.0f: from %.1f to %.1f]"), Place, Front - Van.Length, Front);
				}
			}
			Test.AddInfo(FString::Printf(TEXT("%s: with %s ahead: places (! where it must)%s"), Size.Name, Way.Name, *Tried));
			const FString What = FString::Printf(TEXT("%s: with %s ahead: stood at %d of %d places, %.1f s once on the lane at the slowest; never in 90 s:%s"),
				Size.Name, Way.Name, Stood, Places.Num(), Slowest, Not.IsEmpty() ? TEXT(" none") : *Not);
			Test.AddInfo(What);
			Test.TestTrue(What, Not.IsEmpty());
			SlowestFree = SlowestFree < 0.0 ? Slowest : SlowestFree;
			Test.TestTrue(FString::Printf(TEXT("%s: with %s ahead: %.1f s at the slowest, with nothing %.1f s"), Size.Name, Way.Name, Slowest, SlowestFree), Slowest <= SlowestFree + 1.0);
			Test.TestTrue(FString::Printf(TEXT("%s: with %s ahead: none stands on a crossing or past the line:%s"), Size.Name, Way.Name, *Over), Over.IsEmpty());
			Test.TestTrue(FString::Printf(TEXT("%s: with %s ahead: each rests within 60 cm of its place, off both crossings and short of the line:%s"), Size.Name, Way.Name, *AtRest), AtRest.IsEmpty());
		}
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPullOverShortBlockTest, "DreamCity.Life.Traffic.OnABlockTwentyFourMetresLongOneSentThereComesToStandWhereverItMay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPullOverShortBlockTest::RunTest(const FString& Parameters)
{
	// As short as a close grid's: no room anywhere on it as the others leave it.
	for (const FStoppingSize& Size : StoppingSizes)
	{
		StandAllAlongABlock(*this, 18, true, Size);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPullOverBlockTest, "DreamCity.Life.Traffic.OnALongerBlockOneNotSentThereComesToStandWhereverItMay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPullOverBlockTest::RunTest(const FString& Parameters)
{
	// As deliveries and patrols stop: only where the others leave room, 3 m off the crossings and 10 m short of the line.
	for (const FStoppingSize& Size : StoppingSizes)
	{
		StandAllAlongABlock(*this, 30, false, Size);
	}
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
