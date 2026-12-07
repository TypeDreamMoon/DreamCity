// Copyright DreamMoon. All Rights Reserved.

// Making way where the bodies are (Traffic.md, Making way; Near the players): one with the way behind a car, both with bodies in
// the physics scene near a player, played here by the test -- each goes at the speed the traffic asks of it, and over towards
// the side the traffic draws it at only as it drives on, as a body steered does. The one with the way goes by only once the
// bodies are apart, never pushing the car along; the car pulls aside short of its lane's edge, off the gutter, and is told to
// stop only once the body of the one with the way is over too, that one going over the centre no further than its gutter while
// one comes the other way; the car told to stop keeps going aside, slowly, till its body is over; a car
// whose body cannot go over is not gone by, and the one with the way, standing behind it, is made way for no more after ten
// seconds. Without bodies, as it was. On a straight road of one lane each way, no junction, line, light or crossing on it.

#include "DreamCityCity.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBodyPassTests
{
	constexpr double Step = 1.0 / 30.0;

	/** How long a run goes on at most, by the traffic's clock, s; and how long after the one with the way has gone by. */
	constexpr double Longest = 60.0;
	constexpr double After = 2.0;

	/** Room to begin going by one, cm, and how near behind one the traffic takes it to touch -- as the traffic's own. */
	constexpr double PassRoom = 30.0;
	constexpr double Contact = 30.0;

	/** How far past its lane's edge a vehicle may be, over a gutter, cm. */
	constexpr double Overhang = 40.0;

	/** A body steered over: how far across it goes for each cm it drives on, at most; and how fast it changes speed, cm/s². */
	constexpr double Turn = 0.05;
	constexpr double BodyAcceleration = 300.0;

	/** One with the way and a car, length by width, cm; the lane's width. */
	const FVector2D PrioritySize(500.0, 185.0);
	const FVector2D CarSize(430.0, 180.0);
	constexpr double LaneWidth = 350.0;

	/** Making way is stood for at most this long by one with the way, s; a body standing still this long goes no further. */
	constexpr double WayLasts = 10.0;
	constexpr double BodyWait = 3.0;

	/** Going by, from when the bodies have room and the car has been told to stop, whichever is later, it is past within this, s.
	 *  How slow the car is, cm/s, for its slowing to be printed: 15 km/h, as fast as one is gone by; and standing. */
	constexpr double GoneByWithin = 5.0;
	constexpr double SlowSpeed = 15.0 / 3.6 * 100.0;
	constexpr double StoppedSpeed = 10.0;

	const TCHAR* const StraightCity = TEXT(R"DCT(city BodyPass(Seed = 17)
{
    Boundary = rect(Size = (500m, 300m));

    network {
        Main = line((-260m, 0m), (260m, 0m), Class = Road);
        class Road { Width = 6m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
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
		Files.Texts.Add(TEXT("Cities/BodyPass.dct"), StraightCity);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/BodyPass.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::BuildCity(City.Definition).Traffic;
	}

	/** Both with bodies, or neither; and whether the car's body is held where it is -- going nowhere, over nowhere. */
	struct FCase
	{
		FString Name;
		bool bBodies = true;
		bool bHeld = false;
		/** And whether one comes the other way, without a body, meeting the one with the way about as it would go by. */
		bool bOncoming = false;
	};

	/** The one coming the other way: how far ahead of the car's front it starts, cm, and how fast it goes, cm/s. */
	constexpr double OncomingAhead = 6000.0;
	constexpr double OncomingSpeed = 600.0;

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

		/** Steps the one with the way came beside the car -- its front past the car's back -- with less than PassRoom between
		 *  the bodies, or with their sides; and steps they were beside each other overlapping. */
		int32 BeganBesideTight = 0;
		int32 OverlapSteps = 0;
		double DeepestOverlap = 0.0;

		/** Whether its back came past the car's front, and when, s. */
		bool bPassed = false;
		double PassedAt = -1.0;

		/** When the bodies first had PassRoom between them, s, and when its front first came past the car's front; when the car
		 *  was first told to stop, and, after that, first went slower than 15 km/h and than StoppedSpeed. */
		double RoomAt = -1.0;
		double FrontPastAt = -1.0;
		double StopAt = -1.0;
		double SlowAt = -1.0;
		double StillAt = -1.0;

		/** The car: steps told to pull aside before it was first told to stop, the least speed it was asked then, the step it
		 *  was first told to stop, and its body then -- how far from the side it goes for, how long standing. */
		int32 AsideBeforeStop = 0;
		double LeastAskedAside = TNumericLimits<double>::Max();
		int32 FirstStop = 0;
		double OffWhenStopped = 0.0;
		double StandingWhenStopped = 0.0;

		/** The one with the way: steps it was asked to go on though within Contact of the car's back; how long it stood at most;
		 *  and whether the car was made way for no longer once it had stood WayLasts, and when, s. */
		int32 PushSteps = 0;
		double StoodLongest = 0.0;
		bool bLapsed = false;
		double LapsedAt = -1.0;

		/** The one coming the other way: steps it was side by side with the one with the way, and the least room between them
		 *  then, cm; how far over the centre the one with the way went at most while it came on ahead of it, cm. */
		int32 OncomingSteps = 0;
		double OncomingRoom = TNumericLimits<double>::Max();
		double CentreMostOncoming = 0.0;

		/** Every step's places, sides, speeds and what the car was told, both of them, as a checksum. */
		uint32 Digest = 0;
	};

	/** How far short of its lane's edge a body pulled aside is kept, off the gutter, cm -- as the traffic's own. */
	constexpr double KerbClear = 10.0;

	/** As far over as a body Width wide pulls aside: its lane's edge, KerbClear short of it, cm. */
	double MostOf(const double Width)
	{
		return LaneWidth * 0.5 - Width * 0.5 - KerbClear;
	}

	FRun Run(FAutomationTestBase& Test, const FDreamCityTraffic& Straight, const FCase& Case)
	{
		FRun Out;
		FDreamCityTraffic Traffic = Straight;
		for (FDreamCityLane& Lane : Traffic.Lanes)
		{
			Lane.Width = float(LaneWidth);
		}
		FDreamCityVehicleKind Car;
		Car.Length = CarSize.X;
		Car.Width = CarSize.Y;
		FDreamCityVehicleKind Priority;
		Priority.Length = PrioritySize.X;
		Priority.Width = PrioritySize.Y;
		FDreamCityTrafficSettings Settings;
		Settings.MaxVehicles = 10;
		Settings.Density = 0.0;
		Settings.SpawnRadius = 15000.0;
		Settings.DespawnRadius = 60000.0;
		Settings.ViewDistance = 60000.0;
		Settings.SpeedSpread = 0.0;
		FDreamCityVehicleSim Sim(MakeShared<const FDreamCityLaneGraph>(Traffic), {}, { Car, Priority }, Settings, 5);
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		int32 Lane = INDEX_NONE;
		for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
		{
			FVector Along;
			Graph.PointAt(Track, Graph.GetTrack(Track).Length * 0.5, &Along);
			Lane = Along.X > 0.9 ? Track : Lane;
		}
		if (!Test.TestTrue(FString::Printf(TEXT("%s: the lane east"), *Case.Name), Lane != INDEX_NONE))
		{
			return Out;
		}
		const FDreamCityTrack& On = Graph.GetTrack(Lane);
		const double Middle = On.Length * 0.5;
		if (!Test.TestTrue(FString::Printf(TEXT("%s: one lane, nothing at its end for 100 m: %.0f long, line %.0f, left %d, right %d"), *Case.Name, On.Length, On.StopAt, On.Left, On.Right),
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
		// The one coming the other way: in the lane west, OncomingAhead ahead of the car's front.
		FDreamCityAgentHandle Coming;
		int32 West = INDEX_NONE;
		if (Case.bOncoming)
		{
			for (int32 Track = 0; Track < Graph.NumLanes(); ++Track)
			{
				FVector Along;
				Graph.PointAt(Track, Graph.GetTrack(Track).Length * 0.5, &Along);
				West = Along.X < -0.9 ? Track : West;
			}
			if (!Test.TestTrue(FString::Printf(TEXT("%s: the lane west"), *Case.Name), West != INDEX_NONE))
			{
				return Out;
			}
			const double StartsAt = Graph.PointAt(West, 0.0).X - Graph.PointAt(Lane, Middle - 8200.0 + OncomingAhead).X;
			Coming = Sim.Add(West, StartsAt, OncomingSpeed, 0);
			FDreamCityVehicleOrders Steady;
			Steady.ChangeLanes = -1;
			Sim.SetOrders(Coming, Steady);
		}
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
			Tell(Front, CarSize.X, CarBody);
			Tell(Its, PrioritySize.X, ItsBody);
		}
		// A body on a step: towards the speed asked of it; over towards the side drawn, as far as it drove on lets it.
		const auto Drive = [&](const FDreamCityAgentHandle Handle, const double Length, FBody& Body, const bool bHeld)
		{
			const FDreamCityVehicle* Vehicle = Sim.GetVehicles().Find(Handle);
			if (!Vehicle)
			{
				return;
			}
			if (bHeld)
			{
				Body.Speed = 0.0;
				Sim.Advance(Handle, 0.0, 0.0);
				Tell(Handle, Length, Body);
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
		const double CarMost = MostOf(CarSize.Y);
		bool bWasBeside = false;
		bool bOncomingBy = false;
		double Done = -1.0;
		int32 Steps = 0;
		while (Sim.GetTime() < Longest)
		{
			++Steps;
			// How near behind the car's back the one with the way is as the step begins: what the traffic asks of it goes by that.
			double GapBefore = TNumericLimits<double>::Max();
			if (const FDreamCityVehicle* It = Sim.GetVehicles().Find(Its))
			{
				if (const FDreamCityVehicle* Other = Sim.GetVehicles().Find(Front))
				{
					GapBefore = Other->Place.Distance - CarSize.X - It->Place.Distance;
				}
			}
			Sim.Step(Step, { Viewer });
			if (Case.bBodies)
			{
				Drive(Front, CarSize.X, CarBody, Case.bHeld);
				Drive(Its, PrioritySize.X, ItsBody, false);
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
			const double Room = FMath::Abs(CarSide - ItsSide) - 0.5 * (PrioritySize.Y + CarSize.Y);
			// Till it is by: at the road's end it is put back at the other, coming on again.
			const FDreamCityVehicle* Oncoming = Case.bOncoming && !bOncomingBy ? Sim.GetVehicles().Find(Coming) : nullptr;
			if (Oncoming && Oncoming->Place.Track == West)
			{
				// Both bodies' middles on the ground: the one with the way's as its body is over, the other's as the traffic draws it.
				FVector Along;
				const FVector ItsMiddle = Graph.PointAt(Lane, It->Place.Distance - PrioritySize.X * 0.5, &Along) + FVector(-Along.Y, Along.X, 0.0).GetSafeNormal() * ItsSide;
				const FVector OncomingMiddle = Graph.PointAt(West, Oncoming->Place.Distance - CarSize.X * 0.5) + Sim.AcrossAt(Coming);
				const double Apart = FMath::Abs(ItsMiddle.X - OncomingMiddle.X);
				if (Apart < 0.5 * (PrioritySize.X + CarSize.X))
				{
					++Out.OncomingSteps;
					Out.OncomingRoom = FMath::Min(Out.OncomingRoom, FMath::Abs(ItsMiddle.Y - OncomingMiddle.Y) - 0.5 * (PrioritySize.Y + CarSize.Y));
				}
				bOncomingBy = OncomingMiddle.X < ItsMiddle.X - 0.5 * (PrioritySize.X + CarSize.X);
				if (!bOncomingBy)
				{
					Out.CentreMostOncoming = FMath::Max(Out.CentreMostOncoming, -ItsSide);
				}
			}
			const double CarsBack = Other->Place.Distance - CarSize.X;
			const double ItsBack = It->Place.Distance - PrioritySize.X;
			const bool bBeside = It->Place.Distance > CarsBack && ItsBack < Other->Place.Distance;
			Out.BeganBesideTight += bBeside && !bWasBeside && Room < PassRoom ? 1 : 0;
			bWasBeside = bBeside;
			if (bBeside && Room < 0.0)
			{
				++Out.OverlapSteps;
				Out.DeepestOverlap = FMath::Max(Out.DeepestOverlap, -Room);
			}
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
			const double CarSpeed = Case.bBodies ? CarBody.Speed : Other->Speed;
			if (Out.StopAt >= 0.0 && Out.SlowAt < 0.0 && CarSpeed < SlowSpeed)
			{
				Out.SlowAt = Now;
			}
			if (Out.StopAt >= 0.0 && Out.StillAt < 0.0 && CarSpeed < StoppedSpeed)
			{
				Out.StillAt = Now;
			}

			if (Out.FirstStop == 0 && Other->Yield == EDreamCityYield::Aside)
			{
				++Out.AsideBeforeStop;
				Out.LeastAskedAside = FMath::Min(Out.LeastAskedAside, Case.bBodies ? Other->Command : Other->Speed);
			}
			if (Out.FirstStop == 0 && Other->Yield == EDreamCityYield::Stop)
			{
				Out.FirstStop = Steps;
				Out.StopAt = Now;
				Out.OffWhenStopped = FMath::Abs(CarSide - CarMost);
				Out.StandingWhenStopped = Other->Standing;
			}
			if (Case.bBodies && !bBeside && GapBefore <= Contact && It->Command > 0.0)
			{
				++Out.PushSteps;
			}
			Out.StoodLongest = FMath::Max(Out.StoodLongest, It->Standing);
			if (!Out.bLapsed && It->Standing >= WayLasts && Other->Yield == EDreamCityYield::None)
			{
				Out.bLapsed = true;
				Out.LapsedAt = Now;
			}

			const double Each[] = { It->Place.Distance, It->Side, It->Speed, Other->Place.Distance, Other->Side, Other->Speed, double(uint8(Other->Yield)) };
			Out.Digest = FCrc::MemCrc32(Each, int32(sizeof(Each)), Out.Digest);

			if (Done < 0.0 && (Out.bPassed || Out.bLapsed))
			{
				Done = Now;
			}
			if (Done >= 0.0 && Now - Done >= After - 0.5 * Step)
			{
				break;
			}
			if (FMath::Max(It->Place.Distance, Other->Place.Distance) > On.Length - 3000.0)
			{
				Out.bAtEnd = true;
				break;
			}
		}
		Test.AddInfo(FString::Printf(TEXT("%s: %d steps to %.3f s%s%s; passed %d at %.3f s; came beside it tight %d times, overlapping %d steps, %.1f cm at most; ")
			TEXT("the car aside %d steps before it was told to stop (asked %.1f cm/s at least), first told to stop at step %d, its side %.1f off then, standing %.2f s; ")
			TEXT("pushing %d steps, stood %.2f s at most, made way for no more %d at %.3f s; room first at %.3f s, the car first told to stop at %.3f s, slower than 15 km/h ")
			TEXT("after at %.3f s, standing at %.3f s, its front past the car's at %.3f s; side by side with the one coming the other way %d steps, %.1f cm between them at least, ")
			TEXT("over the centre %.1f cm at most while it came on; digest %08x"), *Case.Name, Steps, Sim.GetTime(), Out.bLost ? TEXT(", one lost") : TEXT(""),
			Out.bAtEnd ? TEXT(", at the road's end") : TEXT(""), Out.bPassed, Out.PassedAt, Out.BeganBesideTight, Out.OverlapSteps, Out.DeepestOverlap, Out.AsideBeforeStop,
			Out.AsideBeforeStop > 0 ? Out.LeastAskedAside : 0.0, Out.FirstStop, Out.OffWhenStopped, Out.StandingWhenStopped, Out.PushSteps, Out.StoodLongest, Out.bLapsed,
			Out.LapsedAt, Out.RoomAt, Out.StopAt, Out.SlowAt, Out.StillAt, Out.FrontPastAt, Out.OncomingSteps, Out.OncomingSteps > 0 ? Out.OncomingRoom : 0.0,
			Out.CentreMostOncoming, Out.Digest));
		return Out;
	}

	/** Run, both still there, never at the road's end. */
	void TestRan(FAutomationTestBase& Test, const FCase& Case, const FRun& Out)
	{
		Test.TestTrue(FString::Printf(TEXT("%s: run"), *Case.Name), Out.bRan);
		Test.TestFalse(FString::Printf(TEXT("%s: neither lost"), *Case.Name), Out.bLost);
		Test.TestFalse(FString::Printf(TEXT("%s: not at the road's end"), *Case.Name), Out.bAtEnd);
	}
}

namespace DreamCityBodyPassTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBodyPassGoesByTest, "DreamCity.Life.Traffic.OneWithTheWayGoesByABodyOnlyOnceTheBodyIsAside",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBodyPassGoesByTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	const FCase Case{ TEXT("bodies") };
	const FRun Out = Run(*this, Straight, Case);
	TestRan(*this, Case, Out);
	TestEqual(TEXT("never come beside the car with less than 30 cm between the bodies"), Out.BeganBesideTight, 0);
	TestEqual(TEXT("never overlapping it"), Out.OverlapSteps, 0);
	const double From = FMath::Max(Out.RoomAt, Out.StopAt);
	TestTrue(FString::Printf(TEXT("its front past the car's within %.0f s of the bodies having 30 cm between them and the car told to stop, the later: room at %.3f s, told at %.3f s, past at %.3f s"),
		GoneByWithin, Out.RoomAt, Out.StopAt, Out.FrontPastAt), Out.RoomAt >= 0.0 && Out.StopAt >= 0.0 && Out.FrontPastAt >= 0.0 && Out.FrontPastAt - From <= GoneByWithin);
	TestTrue(FString::Printf(TEXT("gone by within %.0f s"), Longest), Out.bPassed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBodyPassAsideTest, "DreamCity.Life.Traffic.OneToldToStopWithItsBodyNotAsideGoesOnSlowlyTillItIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBodyPassAsideTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	const FCase Case{ TEXT("bodies") };
	const FRun Out = Run(*this, Straight, Case);
	TestRan(*this, Case, Out);
	TestTrue(TEXT("told to pull aside before it is told to stop"), Out.AsideBeforeStop > 0);
	TestTrue(FString::Printf(TEXT("going on then: asked %.1f cm/s at least"), Out.LeastAskedAside), Out.AsideBeforeStop > 0 && Out.LeastAskedAside > 10.0);
	TestTrue(TEXT("told to stop at last"), Out.FirstStop > 0);
	TestTrue(FString::Printf(TEXT("told to stop only once its body is within 15 cm of its side, or has stood 3 s: %.1f cm off, %.2f s"), Out.OffWhenStopped, Out.StandingWhenStopped),
		Out.FirstStop > 0 && (Out.OffWhenStopped <= 0.5 * PassRoom || Out.StandingWhenStopped >= BodyWait));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBodyPassHeldTest, "DreamCity.Life.Traffic.OneWithTheWayHeldByABodyThatCannotGoAsideStandsAndTheWayLapses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBodyPassHeldTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	const FCase Case{ TEXT("held"), true, true };
	const FRun Out = Run(*this, Straight, Case);
	TestRan(*this, Case, Out);
	TestEqual(TEXT("never come beside the car whose body stays in the middle"), Out.BeganBesideTight, 0);
	TestEqual(TEXT("never overlapping it"), Out.OverlapSteps, 0);
	TestEqual(TEXT("never asked to go on up against it"), Out.PushSteps, 0);
	TestTrue(FString::Printf(TEXT("standing behind it, made way for no more after %.0f s: stood %.2f s at most"), WayLasts, Out.StoodLongest), Out.bLapsed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBodyPassOncomingTest, "DreamCity.Life.Traffic.OneWithTheWayGoesNoFurtherOverTheCentreWhileOneComesTheOtherWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBodyPassOncomingTest::RunTest(const FString& Parameters)
{
	// One coming the other way as the one with the way would go by the car: it goes no further over the centre than its gutter
	// till that one is by, the car going on, slowly, ahead of it; then it goes by as without.
	const FDreamCityTraffic Straight = LayStraight(*this);
	FCase Case{ TEXT("bodies, one coming the other way") };
	Case.bOncoming = true;
	const FRun Out = Run(*this, Straight, Case);
	TestRan(*this, Case, Out);
	const double CentreMost = LaneWidth * 0.5 - PrioritySize.Y * 0.5 + Overhang;
	TestTrue(FString::Printf(TEXT("side by side with the one coming the other way: %d steps"), Out.OncomingSteps), Out.OncomingSteps > 0);
	TestTrue(FString::Printf(TEXT("over the centre no further than its gutter while it came on: %.1f cm, %.1f at most"), Out.CentreMostOncoming, CentreMost),
		Out.CentreMostOncoming <= CentreMost + 0.5);
	TestTrue(FString::Printf(TEXT("at least %.0f cm between them side by side: %.1f"), PassRoom, Out.OncomingRoom), Out.OncomingSteps > 0 && Out.OncomingRoom >= PassRoom);
	TestEqual(TEXT("never come beside the car with less than 30 cm between the bodies"), Out.BeganBesideTight, 0);
	TestEqual(TEXT("never overlapping it"), Out.OverlapSteps, 0);
	TestTrue(FString::Printf(TEXT("gone by within %.0f s"), Longest), Out.bPassed);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBodyPassNoneTest,"DreamCity.Life.Traffic.NoneWithoutABodyIsChangedByWhereBodiesAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBodyPassNoneTest::RunTest(const FString& Parameters)
{
	// Without bodies, as it was: the car stops aside, the one with the way goes by beside it. Its digest, printed, is the same
	// before and after the traffic goes by bodies.
	const FDreamCityTraffic Straight = LayStraight(*this);
	const FCase Case{ TEXT("no bodies"), false, false };
	const FRun Out = Run(*this, Straight, Case);
	TestRan(*this, Case, Out);
	TestEqual(TEXT("never overlapping it"), Out.OverlapSteps, 0);
	TestTrue(TEXT("the car told to stop"), Out.FirstStop > 0);
	TestTrue(FString::Printf(TEXT("gone by within %.0f s"), Longest), Out.bPassed);
	return true;
}
}

#endif
