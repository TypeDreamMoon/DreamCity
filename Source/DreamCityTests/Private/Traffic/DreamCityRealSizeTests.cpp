// Copyright DreamMoon. All Rights Reserved.

// The traffic's rules with vehicles as large as a game's are (Traffic.md, Making way; Pulling over; Junctions), not the boxes the
// other tests mostly drive. Making way for one with the way, on a straight road of one lane each way, 3.5 m wide: the one ahead
// stops aside for it where there is room beside it to go by -- the lane's width and the two gutters, less both their widths,
// 30 cm at least -- and else keeps going, slowly, and is followed; neither ever in the other. The same with their bodies near a
// player, played here by the test as the bodies' tests play them: the one ahead's body pulled aside short of its kerb, off the
// gutter, the one with the way going over the centre by as much more. And the long ones: a lorry or one a bus's size goes into a
// junction only with room for its length past the crossing on its way out; a street sweeper or a lorry sent to a short stretch
// between crossings comes to stand there.

#include "DreamCityCity.h"
#include "DreamCityCrossings.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRealSizeTests
{
	constexpr double Step = 1.0 / 30.0;

	/** How long a run of two goes on at most, by the traffic's clock, s; and how long after the one with the way has gone by, or
	 *  is made way for no more. */
	constexpr double Longest = 180.0;
	constexpr double After = 2.0;

	/** Room to begin going by one, cm; how near behind one the traffic takes it to touch; how far past its lane's edge a vehicle
	 *  may be, over a gutter -- as the traffic's own. */
	constexpr double PassRoom = 30.0;
	constexpr double Contact = 30.0;
	constexpr double Overhang = 40.0;

	/** How far short of its lane's edge a body keeps, its kerb there, cm -- as the traffic's own. */
	constexpr double KerbClear = 10.0;

	/** The lane's width, cm: a street's of a lane each way, or an avenue's of two, 7 m and 14 m wide. */
	constexpr double LaneWidth = 350.0;

	/** A body steered over, as the bodies' tests play one: how far across it goes for each cm it drives on, at most; how fast it
	 *  changes speed, cm/s². */
	constexpr double Turn = 0.05;
	constexpr double BodyAcceleration = 300.0;

	/** Making way is stood for at most this long by one with the way, s; going by, from when the bodies have room and the one
	 *  ahead has been told to stop, whichever is later, it is past within this, s. */
	constexpr double WayLasts = 10.0;
	constexpr double GoneByWithin = 5.0;

	const TCHAR* const StraightCity = TEXT(R"DCT(city RealSizes(Seed = 17)
{
    Boundary = rect(Size = (500m, 300m));

    network {
        Main = line((-260m, 0m), (260m, 0m), Class = Road);
        class Road { Width = 7m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	/** The straight road's traffic; its errors are the test's. */
	FDreamCityTraffic LayStraight(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/RealSizes.dct"), StraightCity);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/RealSizes.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::BuildCity(City.Definition).Traffic;
	}

	FDreamCityTrafficSettings Settings()
	{
		FDreamCityTrafficSettings Out;
		Out.MaxVehicles = 10;
		Out.Density = 0.0;
		Out.SpawnRadius = 15000.0;
		Out.MinSpawnDistance = 3000.0;
		Out.DespawnRadius = 60000.0;
		Out.ViewDistance = 60000.0;
		Out.SpeedSpread = 0.0;
		return Out;
	}

	FDreamCityVehicleKind KindOf(const DreamCityTests::FVehicleSize& Size)
	{
		FDreamCityVehicleKind Kind;
		Kind.Length = Size.Length;
		Kind.Width = Size.Width;
		return Kind;
	}

	/** Room beside the one ahead for the one with the way to go by, both as far over as the lane lets them, cm. */
	double RoomBeside(const DreamCityTests::FVehicleSize& Ahead, const DreamCityTests::FVehicleSize& Priority)
	{
		return LaneWidth + 2.0 * Overhang - Ahead.Width - Priority.Width;
	}

	/** One with the way behind a car in one lane, nowhere to stand at; with bodies or without. */
	struct FCase
	{
		DreamCityTests::FVehicleSize Car;
		DreamCityTests::FVehicleSize Priority;
		bool bBodies = false;

		/** How long it is followed after it is made way for no more, s, to see it go on behind the car. */
		double Following = 0.0;

		FString Name() const
		{
			return FString::Printf(TEXT("%s behind %s, %s"), Priority.Name, Car.Name, bBodies ? TEXT("bodies") : TEXT("no bodies"));
		}
	};

	/** A body as the test plays it: how fast it goes, and how far over towards the kerb its middle is, cm. */
	struct FBody
	{
		double Speed = 0.0;
		double Side = 0.0;
	};

	/** What came of it. */
	struct FRun
	{
		bool bRan = false;
		bool bLost = false;
		bool bAtEnd = false;

		/** Steps the car was told to stop, and to go on slowly, for it. */
		int32 StopSteps = 0;
		int32 SlowSteps = 0;

		/** Steps the one with the way came beside the car with less than PassRoom between them -- the bodies, where they are --
		 *  and steps they were beside each other overlapping, by how much at most, cm. */
		int32 BeganBesideTight = 0;
		int32 OverlapSteps = 0;
		double DeepestOverlap = 0.0;

		/** How far over towards the kerb the car was drawn at most, and the one with the way over towards the centre, cm. */
		double CarKerbMost = 0.0;
		double ItsCentreMost = 0.0;

		/** Whether its back came past the car's front, and when; when they first had PassRoom between them, when the car was
		 *  first told to stop and when its front first came past the car's, s. */
		bool bPassed = false;
		double PassedAt = -1.0;
		double RoomAt = -1.0;
		double StopAt = -1.0;
		double FrontPastAt = -1.0;

		/** The car's body, when first told to stop: how far from as far over as it may go, cm. And the one with the way: steps it
		 *  was asked to go on though right behind the car -- the two overlapping across -- and within Contact of its back, still
		 *  behind it; how long it stood at most; whether the car was made way for no more once it had stood WayLasts, and when, s;
		 *  how far it went on after, cm; and, after, when the car was first told to stop again, s, and how long the one with the
		 *  way stood at most from then, s. */
		double OffWhenStopped = 0.0;
		int32 PushSteps = 0;
		double StoodLongest = 0.0;
		bool bLapsed = false;
		double LapsedAt = -1.0;
		double LapsedPlace = 0.0;
		double OnAfterLapse = 0.0;
		double StopAgainAt = -1.0;
		double StoodAgainLongest = 0.0;
	};

	FRun Run(FAutomationTestBase& Test, const FDreamCityTraffic& Straight, const FCase& Case)
	{
		FRun Out;
		const FString Name = Case.Name();
		FDreamCityTraffic Traffic = Straight;
		for (FDreamCityLane& Lane : Traffic.Lanes)
		{
			Lane.Width = float(LaneWidth);
		}
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Traffic), {}, { KindOf(Case.Car), KindOf(Case.Priority) }, Settings(), 5);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		int32 Lane = INDEX_NONE;
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			FVector Along;
			Graph.PointAt(Track, Graph.GetTrack(Track).Length * 0.5, &Along);
			Lane = Along.X > 0.9 ? Track : Lane;
		}
		if (!Test.TestTrue(FString::Printf(TEXT("%s: the lane east"), *Name), Lane != INDEX_NONE))
		{
			return Out;
		}
		const FDreamCityTrack& On = Graph.GetTrack(Lane);
		const double Middle = On.Length * 0.5;
		if (!Test.TestTrue(FString::Printf(TEXT("%s: one lane, nothing at its end for 100 m: %.0f long, line %.0f, left %d, right %d"), *Name, On.Length, On.StopAt, On.Left, On.Right),
			On.Left == INDEX_NONE && On.Right == INDEX_NONE && On.StopAt < 0.0 && On.Length - Middle > 10000.0))
		{
			return Out;
		}
		// As the bodies' scene had them: the car 18 m ahead at 2 m/s, slow; the one with the way at 8 m/s, its siren on, nowhere to
		// stand at.
		const FDreamCityAgentHandle Front = Sim.Add(Lane, Middle - 8200.0, 200.0, 0);
		FDreamCityVehicleOrders Slow;
		Slow.ChangeLanes = -1;
		Slow.SpeedFactor = 0.3;
		Sim.SetOrders(Front, Slow);
		const FDreamCityAgentHandle Its = Sim.Add(Lane, Middle - 10000.0, 800.0, 1);
		FDreamCityVehicleOrders Siren;
		Siren.bPriority = true;
		Siren.ChangeLanes = -1;
		Sim.SetOrders(Its, Siren);
		FDreamCityViewer Viewer;
		Viewer.Location = Graph.PointAt(Lane, Middle - 6000.0) + FVector(0.0, 0.0, 1000.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = 1.0;

		// The bodies: where each is told to the traffic -- its middle, as far over as it has got.
		FBody CarBody{ 200.0, 0.0 };
		FBody ItsBody{ 800.0, 0.0 };
		const auto Tell = [&](const FDreamCityAgentHandle Handle, const double Length, const FBody& Body)
		{
			const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Handle);
			if (!Vehicle)
			{
				return;
			}
			FVector Along;
			const FVector At = Graph.PointAt(Vehicle->Place.Track, Vehicle->Place.Distance - Length * 0.5, &Along);
			const FVector Right = FVector(-Along.Y, Along.X, 0.0).GetSafeNormal();
			Sim.TellBody(Handle, At + Right * Body.Side);
		};
		if (Case.bBodies)
		{
			Sim.SetExternal(Front, true);
			Sim.SetExternal(Its, true);
			Tell(Front, Case.Car.Length, CarBody);
			Tell(Its, Case.Priority.Length, ItsBody);
		}
		// A body on a step: towards the speed asked of it; over towards the side drawn, as far as it drove on lets it.
		const auto Drive = [&](const FDreamCityAgentHandle Handle, const double Length, FBody& Body)
		{
			const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Handle);
			if (!Vehicle)
			{
				return;
			}
			const double Was = Body.Speed;
			Body.Speed = FMath::Clamp(Vehicle->Command, Was - BodyAcceleration * Step, Was + BodyAcceleration * Step);
			const double Travel = (Was + Body.Speed) * 0.5 * Step;
			Body.Side += FMath::Clamp(Vehicle->Side - Body.Side, -Turn * Travel, Turn * Travel);
			Sim.Advance(Handle, Travel, Body.Speed);
			Tell(Handle, Length, Body);
		};

		Out.bRan = true;
		const double CarMost = LaneWidth * 0.5 - Case.Car.Width * 0.5 + Overhang;
		const double HalfWidths = 0.5 * (Case.Car.Width + Case.Priority.Width);
		bool bWasBeside = false;
		double Done = -1.0;
		int32 Steps = 0;
		while (Sim.GetTime() < Longest)
		{
			++Steps;
			// How near behind the car's back the one with the way is as the step begins, and how far apart across they are then --
			// the bodies, where they are: what the traffic asks of it goes by that.
			double GapBefore = TNumericLimits<double>::Max();
			double RoomBefore = 0.0;
			if (const FDreamCityVehicle* It = Sim.GetVehicles().Find(Its))
			{
				if (const FDreamCityVehicle* Other = Sim.GetVehicles().Find(Front))
				{
					GapBefore = Other->Place.Distance - Case.Car.Length - It->Place.Distance;
					RoomBefore = FMath::Abs((Case.bBodies ? CarBody.Side : Other->Side) - (Case.bBodies ? ItsBody.Side : It->Side)) - HalfWidths;
				}
			}
			Sim.Step(Step, { Viewer });
			if (Case.bBodies)
			{
				Drive(Front, Case.Car.Length, CarBody);
				Drive(Its, Case.Priority.Length, ItsBody);
			}
			const double Now = Sim.GetTime();
			const FDreamCityVehicle* It = Sim.GetVehicles().Find(Its);
			const FDreamCityVehicle* Other = Sim.GetVehicles().Find(Front);
			if (!It || !Other || It->Place.Track != Lane || Other->Place.Track != Lane)
			{
				Out.bLost = true;
				break;
			}
			const double ItsSide = Case.bBodies ? ItsBody.Side : It->Side;
			const double CarSide = Case.bBodies ? CarBody.Side : Other->Side;
			const double Room = FMath::Abs(CarSide - ItsSide) - HalfWidths;
			const double CarsBack = Other->Place.Distance - Case.Car.Length;
			const double ItsBack = It->Place.Distance - Case.Priority.Length;
			const bool bBeside = It->Place.Distance > CarsBack && ItsBack < Other->Place.Distance;
			Out.BeganBesideTight += bBeside && !bWasBeside && Room < PassRoom ? 1 : 0;
			bWasBeside = bBeside;
			if (bBeside && Room < 0.0)
			{
				++Out.OverlapSteps;
				Out.DeepestOverlap = FMath::Max(Out.DeepestOverlap, -Room);
			}
			Out.CarKerbMost = FMath::Max(Out.CarKerbMost, Other->Side);
			Out.ItsCentreMost = FMath::Max(Out.ItsCentreMost, -It->Side);
			if (!Out.bPassed && ItsBack > Other->Place.Distance)
			{
				Out.bPassed = true;
				Out.PassedAt = Now;
			}
			if (Out.RoomAt < 0.0 && Room >= PassRoom)
			{
				Out.RoomAt = Now;
			}
			if (Out.FrontPastAt < 0.0 && It->Place.Distance > Other->Place.Distance)
			{
				Out.FrontPastAt = Now;
			}
			Out.StopSteps += Other->Yield == EDreamCityYield::Stop ? 1 : 0;
			Out.SlowSteps += Other->Yield == EDreamCityYield::Slow ? 1 : 0;
			if (Out.StopAt < 0.0 && Other->Yield == EDreamCityYield::Stop)
			{
				Out.StopAt = Now;
				Out.OffWhenStopped = FMath::Abs(CarSide - CarMost);
			}
			if (!bBeside && GapBefore >= 0.0 && GapBefore <= Contact && RoomBefore < 0.0 && It->Command > 0.0)
			{
				++Out.PushSteps;
			}
			Out.StoodLongest = FMath::Max(Out.StoodLongest, It->Standing);
			if (!Out.bLapsed && It->Standing >= WayLasts && Other->Yield == EDreamCityYield::None)
			{
				Out.bLapsed = true;
				Out.LapsedAt = Now;
				Out.LapsedPlace = It->Place.Distance;
			}
			Out.OnAfterLapse = Out.bLapsed ? It->Place.Distance - Out.LapsedPlace : 0.0;
			if (Out.bLapsed && Now > Out.LapsedAt && Out.StopAgainAt < 0.0 && Other->Yield == EDreamCityYield::Stop)
			{
				Out.StopAgainAt = Now;
			}
			if (Out.StopAgainAt >= 0.0)
			{
				Out.StoodAgainLongest = FMath::Max(Out.StoodAgainLongest, It->Standing);
			}

			if (Done < 0.0 && (Out.bPassed || Out.bLapsed))
			{
				Done = Now;
			}
			if (Done >= 0.0 && Now - Done >= After + (Out.bLapsed ? Case.Following : 0.0) - 0.5 * Step)
			{
				break;
			}
			// The end of the road, where the traffic lets one go: neither counted as lost nor followed there.
			if (FMath::Max(It->Place.Distance, Other->Place.Distance) > On.Length - 3000.0)
			{
				Out.bAtEnd = true;
				break;
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%s: room beside it %.1f cm; %d steps to %.3f s%s%s; told to stop %d steps, to go on slowly %d; passed %d at %.3f s; ")
			TEXT("came beside it tight %d times, overlapping %d steps, %.1f cm at most; room first at %.3f s, the car first told to stop at %.3f s, its side %.1f off then, ")
			TEXT("its front past the car's at %.3f s; pushing %d steps, stood %.2f s at most, made way for no more %d at %.3f s, on %.1f cm after, the car told to stop again at %.3f s, stood %.2f s at most from then; ")
			TEXT("the car drawn %.1f cm over towards the kerb at most, the one with the way %.1f cm towards the centre"), *Name,
			RoomBeside(Case.Car, Case.Priority), Steps, Sim.GetTime(), Out.bLost ? TEXT(", one lost") : TEXT(""), Out.bAtEnd ? TEXT(", at the road's end") : TEXT(""), Out.StopSteps,
			Out.SlowSteps, Out.bPassed, Out.PassedAt, Out.BeganBesideTight, Out.OverlapSteps, Out.DeepestOverlap, Out.RoomAt, Out.StopAt, Out.OffWhenStopped, Out.FrontPastAt,
			Out.PushSteps, Out.StoodLongest, Out.bLapsed, Out.LapsedAt, Out.OnAfterLapse, Out.StopAgainAt, Out.StoodAgainLongest, Out.CarKerbMost, Out.ItsCentreMost));
		return Out;
	}

	/** Run, both still there, never in each other. */
	void TestApart(FAutomationTestBase& Test, const FCase& Case, const FRun& Out)
	{
		const FString Name = Case.Name();
		Test.TestTrue(FString::Printf(TEXT("%s: run"), *Name), Out.bRan);
		Test.TestFalse(FString::Printf(TEXT("%s: neither lost"), *Name), Out.bLost);
		Test.TestEqual(FString::Printf(TEXT("%s: steps the two overlapped"), *Name), Out.OverlapSteps, 0);
	}

	/** The ones ahead, smallest to largest, and those with the way. */
	const DreamCityTests::FVehicleSize Aheads[] = { DreamCityTests::PodSize, DreamCityTests::FamilyCarSize, DreamCityTests::DeliveryVanSize,
		DreamCityTests::PatrolCarSize, DreamCityTests::SweeperSize, DreamCityTests::LorrySize };
	const DreamCityTests::FVehicleSize WithTheWay[] = { DreamCityTests::PatrolCarSize, DreamCityTests::AmbulanceSize };

	/** A lane to a junction with lights, a way through it, and the lane it leads out onto, 40 m long at least. */
	bool WayThrough(const FDreamCityLaneGraph& Graph, int32& OutLane, int32& OutMovement, int32& OutOnto)
	{
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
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
					OutLane = Track;
					OutMovement = Through;
					OutOnto = Onto[0];
					return true;
				}
			}
		}
		return false;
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

	/** The avenue city's traffic of one kind, Size, the avenue over the street: no lights to wait at. */
	TUniquePtr<FDreamCityVehicleSim> ShortStretchSim(const FDreamCityLayout& Layout, const DreamCityTests::FVehicleSize& Size)
	{
		const TSharedRef<const FDreamCityLaneGraph> Graph = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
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
		return MakeUnique<FDreamCityVehicleSim>(Graph, TArray<double>(), TArray<FDreamCityVehicleKind>{ KindOf(Size) }, Settings(), 5, TArray<bool>(), Rules);
	}

	/** One of Size driven to a place by the kerb, the crossings kept clear: after how long it came to stand, -1 for not within 90
	 *  s, and where its front was in the end. */
	struct FSettled
	{
		double After = -1.0;
		double Front = 0.0;
		double Speed = 0.0;
		EDreamCityPullStage Stage = EDreamCityPullStage::None;
	};

	FSettled Settle(const FDreamCityLayout& Layout, const int32 Lane, const double Place, const TArray<FDreamCityTrackSpan>& Crossings, const bool bSiren,
		const DreamCityTests::FVehicleSize& Size)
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
}

namespace DreamCityRealSizeTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRealSizeMakeWayTest, "DreamCity.Life.Traffic.RealSizes.OneAheadStopsAsideWhereThereIsRoomBesideItAndElseGoesOnSlowly",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRealSizeMakeWayTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	for (const DreamCityTests::FVehicleSize& Priority : WithTheWay)
	{
		for (const DreamCityTests::FVehicleSize& Car : Aheads)
		{
			const FCase Case{ Car, Priority, false };
			const FString Name = Case.Name();
			const FRun Out = Run(*this, Straight, Case);
			TestApart(*this, Case, Out);
			const double Room = RoomBeside(Car, Priority);
			if (Room >= PassRoom)
			{
				TestTrue(FString::Printf(TEXT("%s: %.1f cm beside it, the car told to stop"), *Name, Room), Out.StopSteps > 0);
				TestTrue(FString::Printf(TEXT("%s: %.1f cm beside it, gone by within %.0f s"), *Name, Room, Longest), Out.bPassed);
			}
			else
			{
				TestEqual(FString::Printf(TEXT("%s: %.1f cm beside it, steps the car was told to stop"), *Name, Room), Out.StopSteps, 0);
				TestTrue(FString::Printf(TEXT("%s: %.1f cm beside it, the car told to go on slowly"), *Name, Room), Out.SlowSteps > 0);
				TestFalse(FString::Printf(TEXT("%s: %.1f cm beside it, not gone by"), *Name, Room), Out.bPassed);
				TestTrue(FString::Printf(TEXT("%s: %.1f cm beside it, the two going on to the road's end"), *Name, Room), Out.bAtEnd);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRealSizeBodiesTest, "DreamCity.Life.Traffic.RealSizes.AnAmbulanceGoesByABodyOnlyOnceTheBodyIsAsideAndSoon",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRealSizeBodiesTest::RunTest(const FString& Parameters)
{
	// As the bodies' test of a patrol car behind a family car, 65 cm beside it: with less room, as the bodies leave it -- 50 and
	// 40 cm. (With 30, behind a street sweeper, it does not: see the test after.)
	using namespace DreamCityTests;
	const FDreamCityTraffic Straight = LayStraight(*this);
	const FCase Cases[] = { { FamilyCarSize, PatrolCarSize, true }, { FamilyCarSize, AmbulanceSize, true }, { DeliveryVanSize, AmbulanceSize, true } };
	for (const FCase& Case : Cases)
	{
		const FString Name = Case.Name();
		const FRun Out = Run(*this, Straight, Case);
		TestApart(*this, Case, Out);
		TestFalse(FString::Printf(TEXT("%s: not at the road's end"), *Name), Out.bAtEnd);
		TestEqual(FString::Printf(TEXT("%s: never come beside the car with less than 30 cm between the bodies"), *Name), Out.BeganBesideTight, 0);
		TestEqual(FString::Printf(TEXT("%s: never asked to go on up against it"), *Name), Out.PushSteps, 0);
		const double From = FMath::Max(Out.RoomAt, Out.StopAt);
		TestTrue(FString::Printf(TEXT("%s: %.1f cm beside it, its front past the car's within %.0f s of the bodies having 30 cm between them and the car told to stop, the later: room at %.3f s, told at %.3f s, past at %.3f s"),
			*Name, RoomBeside(Case.Car, Case.Priority), GoneByWithin, Out.RoomAt, Out.StopAt, Out.FrontPastAt),
			Out.RoomAt >= 0.0 && Out.StopAt >= 0.0 && Out.FrontPastAt >= 0.0 && Out.FrontPastAt - From <= GoneByWithin);
		TestTrue(FString::Printf(TEXT("%s: gone by"), *Name), Out.bPassed);
		// The car's body pulled aside short of its lane's edge, its kerb there, never over the gutter; the room it leaves there
		// the one with the way takes over the centre, no more.
		const double KerbMost = LaneWidth * 0.5 - Case.Car.Width * 0.5 - KerbClear;
		const double CentreMost = LaneWidth * 0.5 - Case.Priority.Width * 0.5 + Overhang + Overhang + KerbClear;
		TestTrue(FString::Printf(TEXT("%s: the car drawn %.1f cm over towards the kerb at most, its lane's edge less %.0f cm %.1f"), *Name, Out.CarKerbMost, KerbClear, KerbMost),
			Out.CarKerbMost <= KerbMost + 0.5);
		TestTrue(FString::Printf(TEXT("%s: the one with the way drawn %.1f cm over towards the centre at most, %.1f at most"), *Name, Out.ItsCentreMost, CentreMost),
			Out.ItsCentreMost <= CentreMost + 0.5);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRealSizeBodiesTightTest, "DreamCity.Life.Traffic.RealSizes.WithJustThirtyCentimetresBesideASweepersBodyTheSweeperGoesOnAndTheAmbulanceFollows",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRealSizeBodiesTightTest::RunTest(const FString& Parameters)
{
	// An ambulance behind a street sweeper, both with bodies, has 30 cm beside it only with both exactly as far over as they may
	// be: bodies never quite are, so they would never have 30 cm between them. Stopped, the sweeper would only be waited on --
	// till the way lapsed, and again once the two moved on. So it is told to go on, slowly, and the ambulance follows it, as
	// with no room at all: never told to stop, never in it nor pushing it, never standing behind it, to the road's end.
	using namespace DreamCityTests;
	const FDreamCityTraffic Straight = LayStraight(*this);
	const FCase Case{ SweeperSize, AmbulanceSize, true };
	const FString Name = Case.Name();
	const FRun Out = Run(*this, Straight, Case);
	TestApart(*this, Case, Out);
	TestEqual(FString::Printf(TEXT("%s: %.1f cm beside it, steps the car was told to stop"), *Name, RoomBeside(Case.Car, Case.Priority)), Out.StopSteps, 0);
	TestTrue(FString::Printf(TEXT("%s: the car told to go on slowly"), *Name), Out.SlowSteps > 0);
	TestEqual(FString::Printf(TEXT("%s: never asked to go on up against it"), *Name), Out.PushSteps, 0);
	TestFalse(FString::Printf(TEXT("%s: not gone by"), *Name), Out.bPassed);
	TestTrue(FString::Printf(TEXT("%s: following it, never standing a second behind it: stood %.2f s at most"), *Name, Out.StoodLongest), Out.StoodLongest < 1.0 && !Out.bLapsed);
	TestTrue(FString::Printf(TEXT("%s: the two going on to the road's end"), *Name), Out.bAtEnd);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRealSizeKeepClearTest, "DreamCity.Life.Traffic.RealSizes.ALongVehicleGoesIntoAJunctionOnlyWithRoomForItsLengthOnItsWayOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRealSizeKeepClearTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const FDreamCityLayout Layout = LayAgentGrid(*this);
	for (const FVehicleSize& Size : { LorrySize, BusSize })
	{
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic), {}, { KindOf(Size) }, Settings(), 6);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		int32 Lane = INDEX_NONE;
		int32 Movement = INDEX_NONE;
		int32 Onto = INDEX_NONE;
		if (!TestTrue(FString::Printf(TEXT("%s: a lane, a way through a junction with lights, and the lane out"), Size.Name), WayThrough(Graph, Lane, Movement, Onto)))
		{
			return true;
		}
		// The crossing where the way out begins, and one standing on the way out with room behind it for a car, not for this one.
		const TArray<FDreamCityTrackSpan> Crossing = { { Onto, -50.0, 350.0 } };
		Sim.SetKeepClear(Crossing);
		const FDreamCityAgentHandle Stood = Sim.Add(Onto, 800.0 + Size.Length, 0.0, 0);
		Sim.SetExternal(Stood, true);
		const double Line = Graph.GetTrack(Lane).StopAt;
		const FDreamCityAgentHandle Coming = Sim.Add(Lane, Line - 300.0, 0.0, 0);
		TestTrue(FString::Printf(TEXT("%s: sent through the junction onto the way out"), Size.Name), Sim.SetWay(Coming, { Lane, Movement, Onto }, 6000.0));
		bool bGreen = false;
		bool bInto = false;
		for (int32 Round = 0; Round < 30 * 120; ++Round)
		{
			Sim.Step(Step, {});
			const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Coming);
			bGreen |= Vehicle && Vehicle->Place.Track == Lane && Sim.SignalOf(Movement) == EDreamCitySignal::Green;
			bInto |= Vehicle && Vehicle->Place.Track != Lane;
		}
		TestTrue(FString::Printf(TEXT("%s: its light went green while it waited"), Size.Name), bGreen);
		TestFalse(FString::Printf(TEXT("%s: but it never went into the junction"), Size.Name), bInto);

		// The one on the way out gone on, its back 28 m past the way out's start: on its next green, it goes.
		Sim.Advance(Stood, 2000.0, 0.0);
		bool bWent = false;
		for (int32 Round = 0; Round < 30 * 120 && !bWent; ++Round)
		{
			Sim.Step(Step, {});
			const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Coming);
			bWent = Vehicle && Vehicle->Place.Track != Lane;
		}
		TestTrue(FString::Printf(TEXT("%s: with room past the crossing for it, it goes"), Size.Name), bWent);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRealSizeShortStretchTest, "DreamCity.Life.Traffic.RealSizes.ASweeperOrALorrySentToAShortStretchBetweenCrossingsComesToStand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRealSizeShortStretchTest::RunTest(const FString& Parameters)
{
	// As the stretch of a close grid: 15 m between its crossings, its stop line half a metre short of the one ahead, called to 1 m
	// short of the line -- with the long ones.
	using namespace DreamCityTests;
	const FDreamCityLayout Layout = LayAgentAvenue(*this);
	for (const FVehicleSize& Size : { SweeperSize, LorrySize })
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
		TestFalse(FString::Printf(TEXT("%s: no place there as the others leave room"), Size.Name), Sim->FindStoppingPlace(Lane, Line - 100.0, Size.Length, 600.0, Place));
		if (!TestTrue(FString::Printf(TEXT("%s: one where it must"), Size.Name), Sim->FindStoppingPlace(Lane, Line - 100.0, Size.Length, 600.0, Place, true)))
		{
			continue;
		}
		struct FStretch
		{
			const TCHAR* Name;
			TArray<FDreamCityTrackSpan> Crossings;
		};
		const FStretch Stretches[] = {
			{ TEXT("both crossings"), { Behind, Ahead } }, { TEXT("only the one ahead"), { Ahead } }, { TEXT("only the one behind"), { Behind } }, { TEXT("no crossing"), {} } };
		for (const bool bSiren : { true, false })
		{
			for (const FStretch& Stretch : Stretches)
			{
				const FSettled Got = Settle(Layout, Lane, Place, Stretch.Crossings, bSiren, Size);
				const FString What = FString::Printf(TEXT("%s: %s, siren %s: stood after %.1f s, its front %.1f cm short of its place (%.1f short of the line, %.1f short of the crossing ahead, its back %.1f past the one behind), %.2f cm/s, stage %d"),
					Size.Name, Stretch.Name, bSiren ? TEXT("on") : TEXT("off"), Got.After, Place - Got.Front, Line - Got.Front, Ahead.From - Got.Front, Got.Front - Size.Length - Behind.To, Got.Speed, int32(Got.Stage));
				AddInfo(What);
				TestTrue(What, Got.After >= 0.0);
			}
		}
	}
	return true;
}
}

#endif
