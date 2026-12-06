// Copyright DreamMoon. All Rights Reserved.

// Making way for one with the way that pulls over near by (Traffic.md, Making way): whether it can go by the one ahead goes by
// the side it is really to be on -- its place's, within 30 m of it, else the centre's. Where it cannot, the one ahead keeps
// going, slowly, and it comes to its place behind it; where it can, the one ahead stops aside and it goes by. On a straight
// road of one lane each way, no junction, line, light or crossing on it: the two alone.

#include "DreamCityCity.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityTraffic.h"
#include "DreamCityVehicleSim.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityYieldSideTests
{
	constexpr double Step = 1.0 / 30.0;

	/** How long a run goes on at most, by the traffic's clock, and how long after the one with the way stands, or is past
	 *  where it has no place to stand at, s. */
	constexpr double Longest = 120.0;
	constexpr double After = 2.0;

	/** Within this of its place it goes over to its side there, cm; and how far from it, at most, it may stand. */
	constexpr double NearPlace = 3000.0;
	constexpr double StandsWithin = 60.0;

	/** How far past its lane's edge a vehicle may be, over a gutter, cm. */
	constexpr double Overhang = 40.0;

	/** The sizes of one with the way, length by width, cm; and an ordinary car's. */
	const FVector2D Sizes[] = { FVector2D(500.0, 185.0), FVector2D(570.0, 200.0) };
	const FVector2D CarSize(430.0, 180.0);

	const TCHAR* const StraightCity = TEXT(R"DCT(city Straight(Seed = 17)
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
		Files.Texts.Add(TEXT("Cities/Straight.dct"), StraightCity);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Straight.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return DreamCity::BuildCity(City.Definition).Traffic;
	}

	/** One with the way behind a car, both in one lane: their sizes, the lane's width, the side it is told to stand at, whether
	 *  its siren is on and whether it has a place to stand at, and how far short of that place each one's front is, cm. */
	struct FCase
	{
		FString Name;
		FVector2D Priority = Sizes[0];
		FVector2D Car = CarSize;
		double Width = 350.0;
		double Side = 1000.0;
		bool bSiren = true;
		bool bPlace = true;
		double From = 2990.0;
		double CarFrom = 1200.0;

		/** Whether the car is never to be told to stop, not even before the one with the way pulls over. */
		bool bNeverStop = false;
	};

	/** Steps one after another the car was told to stop in, the first step counted 1, each with the one with the way's stage as
	 *  it began and as it ended. */
	struct FToldToStop
	{
		int32 First = 0;
		int32 Last = 0;
		EDreamCityPullStage Began = EDreamCityPullStage::None;
		EDreamCityPullStage Ended = EDreamCityPullStage::None;
	};

	/** What came of it. */
	struct FRun
	{
		bool bRan = false;

		/** One of the two went out of the traffic, or came to the end of the lane, before the run was over. */
		bool bLost = false;
		bool bAtEnd = false;

		/** When the one with the way stood, by the traffic's clock, -1 for never; how far past its place, and its side there,
		 *  then and After later, where the run went on so long. */
		double Stood = -1.0;
		double StoodAt = 0.0;
		double StoodSide = 0.0;
		bool bLater = false;
		double LaterAt = 0.0;
		double LaterSide = 0.0;

		/** Whether its back came past the car's front, and whether it had by the first step it was near its place. */
		bool bPassed = false;
		bool bNear = false;
		bool bPassedWhenNear = false;

		/** Whether the two were side by side along the lane then, the car nearer the kerb. */
		bool bAbreastWhenNear = false;

		/** How often the car came to a stop, how often it was told to stop for it then, how often it set off again, and for
		 *  how many steps it was told to stop, or to pull aside. */
		int32 Stops = 0;
		int32 StopsForWay = 0;
		int32 Starts = 0;
		int32 StopSteps = 0;
		int32 AsideSteps = 0;

		/** Every step it was told to stop in. How many of them began with the one with the way pulling over; and how many did
		 *  not, but for one in which it began to: who makes way is told first in a step, its stage after. */
		TArray<FToldToStop> Told;
		int32 StopStepsPulling = 0;
		int32 StopStepsElse = 0;

		/** How many steps the two overlapped, when first, and by how much across at most, cm. */
		int32 OverlapSteps = 0;
		double FirstOverlap = -1.0;
		double DeepestOverlap = 0.0;
	};

	/** The side it stands at, as far over as the lane has room for, cm: worked out here, not asked of the traffic. */
	double StandingSide(const FCase& Case)
	{
		const double Most = Case.Width * 0.5 - Case.Priority.Y * 0.5 + Overhang;
		return FMath::Clamp(Case.Side, -Most, Most);
	}

	FRun Run(FAutomationTestBase& Test, const FDreamCityTraffic& Straight, const FCase& Case)
	{
		FRun Out;
		FDreamCityTraffic Traffic = Straight;
		for (FDreamCityLane& Lane : Traffic.Lanes)
		{
			Lane.Width = float(Case.Width);
		}
		FDreamCityVehicleKind Car;
		Car.Length = Case.Car.X;
		Car.Width = Case.Car.Y;
		FDreamCityVehicleKind Priority;
		Priority.Length = Case.Priority.X;
		Priority.Width = Case.Priority.Y;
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
		const double Place = On.Length * 0.5;
		if (!Test.TestTrue(FString::Printf(TEXT("%s: one lane, nothing at its end for 100 m: %.0f long, line %.0f, left %d, right %d"), *Case.Name, On.Length, On.StopAt, On.Left, On.Right),
			On.Left == INDEX_NONE && On.Right == INDEX_NONE && On.StopAt < 0.0 && On.Length - Place > 10000.0))
		{
			return Out;
		}
		const FDreamCityAgentHandle Front = Sim.Add(Lane, Place - Case.CarFrom, 200.0, 0);
		FDreamCityVehicleOrders Slow;
		Slow.ChangeLanes = -1;
		Slow.SpeedFactor = 0.3;
		Sim.SetOrders(Front, Slow);
		const FDreamCityAgentHandle Its = Sim.Add(Lane, Place - Case.From, 800.0, 1);
		FDreamCityVehicleOrders Orders;
		Orders.bPriority = Case.bSiren;
		Orders.ChangeLanes = -1;
		if (Case.bPlace)
		{
			Orders.PullOver.Track = Lane;
			Orders.PullOver.Distance = Place;
			Orders.PullOver.Side = Case.Side;
			Orders.PullOver.Dwell = 1000.0;
		}
		Sim.SetOrders(Its, Orders);
		if (Case.bPlace)
		{
			Sim.SetGoal(Its, Lane, Place);
		}
		// Seen, the car: one stuck so long where nobody sees it would be put away.
		FDreamCityViewer Viewer;
		Viewer.Location = Graph.PointAt(Lane, Place - 6000.0) + FVector(0.0, 0.0, 1000.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = 1.0;

		Out.bRan = true;
		double Done = -1.0;
		double WasCar = 200.0;
		int32 Steps = 0;
		while (Sim.GetTime() < Longest)
		{
			const FDreamCityVehicle* Was = Sim.GetVehicles().Find(Its);
			const EDreamCityPullStage Began = Was ? Was->PullStage : EDreamCityPullStage::None;
			++Steps;
			Sim.Step(Step, { Viewer });
			const double Now = Sim.GetTime();
			const FDreamCityVehicle* It = Sim.GetVehicles().Find(Its);
			const FDreamCityVehicle* Other = Sim.GetVehicles().Find(Front);
			if (!It || !Other || It->Place.Track != Lane || Other->Place.Track != Lane)
			{
				Out.bLost = true;
				break;
			}

			const double ItsBack = It->Place.Distance - Case.Priority.X;
			const double CarsBack = Other->Place.Distance - Case.Car.X;
			const bool bAbreast = It->Place.Distance > CarsBack && ItsBack < Other->Place.Distance;
			const double Over = 0.5 * (Case.Priority.Y + Case.Car.Y) - FMath::Abs(Other->Side - It->Side);
			if (bAbreast && Over > 0.0)
			{
				++Out.OverlapSteps;
				Out.FirstOverlap = Out.FirstOverlap < 0.0 ? Now : Out.FirstOverlap;
				Out.DeepestOverlap = FMath::Max(Out.DeepestOverlap, Over);
			}
			Out.bPassed |= ItsBack > Other->Place.Distance;
			if (Case.bPlace && !Out.bNear && Place - It->Place.Distance < NearPlace)
			{
				Out.bNear = true;
				Out.bPassedWhenNear = Out.bPassed;
				Out.bAbreastWhenNear = bAbreast && Other->Side > It->Side;
			}

			Out.StopSteps += Other->Yield == EDreamCityYield::Stop ? 1 : 0;
			if (Other->Yield == EDreamCityYield::Stop)
			{
				const EDreamCityPullStage Ended = It->PullStage;
				if (Out.Told.IsEmpty() || Out.Told.Last().Last != Steps - 1 || Out.Told.Last().Began != Began || Out.Told.Last().Ended != Ended)
				{
					Out.Told.Add({ Steps, Steps, Began, Ended });
				}
				Out.Told.Last().Last = Steps;
				Out.StopStepsPulling += Began == EDreamCityPullStage::Pulling ? 1 : 0;
				Out.StopStepsElse += Began != EDreamCityPullStage::Pulling && Ended != EDreamCityPullStage::Pulling ? 1 : 0;
			}
			Out.AsideSteps += Other->Yield == EDreamCityYield::Aside ? 1 : 0;
			if (WasCar >= 1.0 && Other->Speed < 1.0)
			{
				++Out.Stops;
				Out.StopsForWay += Other->Yield == EDreamCityYield::Stop ? 1 : 0;
			}
			Out.Starts += WasCar < 1.0 && Other->Speed >= 1.0 ? 1 : 0;
			WasCar = Other->Speed;

			if (Out.Stood < 0.0 && It->PullStage == EDreamCityPullStage::Standing)
			{
				Out.Stood = Now;
				Out.StoodAt = It->Place.Distance - Place;
				Out.StoodSide = It->Side;
			}
			if (Done < 0.0 && (Case.bPlace ? Out.Stood >= 0.0 : Out.bPassed))
			{
				Done = Now;
			}
			if (Done >= 0.0 && Now - Done >= After - 0.5 * Step)
			{
				Out.bLater = true;
				Out.LaterAt = It->Place.Distance - Place;
				Out.LaterSide = It->Side;
				break;
			}
			// The end of the road, where the traffic lets one go: neither counted as lost nor followed there.
			if (FMath::Max(It->Place.Distance, Other->Place.Distance) > On.Length - 3000.0)
			{
				Out.bAtEnd = true;
				break;
			}
		}

		Test.AddInfo(FString::Printf(TEXT("%s: %s; passed %d; the car stopped %d times, %d of them told to for it, set off %d times, told to stop for %d steps, aside for %d; ")
			TEXT("near its place %d, past the car then %d, beside it and it nearer the kerb %d; overlap %d steps, first at %.3f s, %.1f cm at most; run to %.3f s%s%s"), *Case.Name,
			Out.Stood >= 0.0 ? *FString::Printf(TEXT("stood at %.3f s, %.1f cm past its place, side %.1f, later %.1f and %.1f"), Out.Stood, Out.StoodAt, Out.StoodSide, Out.LaterAt, Out.LaterSide) : TEXT("did not stand"),
			Out.bPassed, Out.Stops, Out.StopsForWay, Out.Starts, Out.StopSteps, Out.AsideSteps, Out.bNear, Out.bPassedWhenNear, Out.bAbreastWhenNear, Out.OverlapSteps, Out.FirstOverlap,
			Out.DeepestOverlap, Sim.GetTime(), Out.bLost ? TEXT(", one lost") : TEXT(""), Out.bAtEnd ? TEXT(", at the road's end") : TEXT("")));
		const TCHAR* const Stages[] = { TEXT("None"), TEXT("Pulling"), TEXT("Standing"), TEXT("Merging") };
		FString Each;
		for (const FToldToStop& Told : Out.Told)
		{
			Each += FString::Printf(TEXT(" [%d-%d %s>%s]"), Told.First, Told.Last, Stages[int32(Told.Began)], Stages[int32(Told.Ended)]);
		}
		Test.AddInfo(FString::Printf(TEXT("%s: steps told to stop, of %d, with its stage as each began and ended:%s; %d begun pulling over, %d neither begun so nor ended so"),
			*Case.Name, Steps, Each.IsEmpty() ? TEXT(" none") : *Each, Out.StopStepsPulling, Out.StopStepsElse));
		return Out;
	}

	/** Both still there, and never in each other. */
	void TestApart(FAutomationTestBase& Test, const FCase& Case, const FRun& Out)
	{
		Test.TestTrue(FString::Printf(TEXT("%s: run"), *Case.Name), Out.bRan);
		Test.TestFalse(FString::Printf(TEXT("%s: neither lost"), *Case.Name), Out.bLost);
		Test.TestEqual(FString::Printf(TEXT("%s: steps the two overlapped"), *Case.Name), Out.OverlapSteps, 0);
	}

	/** It stands at its place, at the side it was told to, and is there still a little later. */
	void TestStands(FAutomationTestBase& Test, const FCase& Case, const FRun& Out)
	{
		const double Side = StandingSide(Case);
		if (Test.TestTrue(FString::Printf(TEXT("%s: it stands within %.0f s"), *Case.Name, Longest), Out.Stood >= 0.0))
		{
			Test.TestTrue(FString::Printf(TEXT("%s: at its place, %.1f cm past it"), *Case.Name, Out.StoodAt), FMath::Abs(Out.StoodAt) <= StandsWithin);
			Test.TestTrue(FString::Printf(TEXT("%s: at its side there, %.1f cm of %.1f"), *Case.Name, Out.StoodSide, Side), FMath::Abs(Out.StoodSide - Side) < 1.0);
			Test.TestTrue(FString::Printf(TEXT("%s: followed for a little longer"), *Case.Name), Out.bLater);
			Test.TestTrue(FString::Printf(TEXT("%s: there still, %.1f cm past it, side %.1f"), *Case.Name, Out.LaterAt, Out.LaterSide),
				FMath::Abs(Out.LaterAt) <= StandsWithin && FMath::Abs(Out.LaterSide - Side) < 1.0);
		}
	}

	/** The car was not told to stop in any step begun with the one with the way pulling over, nor in any other but one it began
	 *  to pull over in. */
	void TestNotToldToStop(FAutomationTestBase& Test, const FCase& Case, const FRun& Out)
	{
		Test.TestEqual(FString::Printf(TEXT("%s: steps the car was told to stop, begun with it pulling over"), *Case.Name), Out.StopStepsPulling, 0);
		Test.TestEqual(FString::Printf(TEXT("%s: steps the car was told to stop, neither begun nor ended with it pulling over"), *Case.Name), Out.StopStepsElse, 0);
	}

	FString Named(const TCHAR* const What, const FVector2D& Size)
	{
		return FString::Printf(TEXT("%s, one with the way %.0f by %.0f"), What, Size.X, Size.Y);
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYieldSideKerbTest, "DreamCity.Life.Traffic.OneWithTheWayGoesToTheKerbBehindOneThatKeepsGoing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityYieldSideKerbTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	TArray<FCase> Behind;
	TArray<FCase> Past;
	for (const FVector2D& Size : Sizes)
	{
		FCase Case;
		Case.Priority = Size;
		Case.Name = Named(TEXT("to the kerb"), Size);
		Behind.Add(Case);
		FCase Quiet = Case;
		Quiet.Name = Named(TEXT("no siren"), Size);
		Quiet.bSiren = false;
		Quiet.bNeverStop = true;
		Behind.Add(Quiet);
		FCase Middle = Case;
		Middle.Name = Named(TEXT("told the lane's middle"), Size);
		Middle.Side = 0.0;
		Behind.Add(Middle);
		FCase Narrow = Case;
		Narrow.Name = Named(TEXT("a lane 3 m wide"), Size);
		Narrow.Width = 300.0;
		Narrow.bNeverStop = true;
		Behind.Add(Narrow);
		FCase Larger = Case;
		Larger.Name = Named(TEXT("a car 5 m by 1.85 m"), Size);
		Larger.Car = FVector2D(500.0, 185.0);
		Behind.Add(Larger);
		FCase Centre = Case;
		Centre.Name = Named(TEXT("told the centre's side"), Size);
		Centre.Side = -1000.0;
		Past.Add(Centre);
	}
	FCase Alike;
	Alike.Name = TEXT("one with the way the car's size");
	Alike.Priority = CarSize;
	Behind.Add(Alike);

	for (const FCase& Case : Behind)
	{
		const FRun Out = Run(*this, Straight, Case);
		TestApart(*this, Case, Out);
		TestStands(*this, Case, Out);
		if (Case.bNeverStop)
		{
			TestEqual(FString::Printf(TEXT("%s: steps the car was told to stop"), *Case.Name), Out.StopSteps, 0);
		}
		else
		{
			TestNotToldToStop(*this, Case, Out);
		}
		TestEqual(FString::Printf(TEXT("%s: times the car stopped"), *Case.Name), Out.Stops, 0);
	}
	// On the centre's side it goes by, the car stopped aside for it.
	for (const FCase& Case : Past)
	{
		const FRun Out = Run(*this, Straight, Case);
		TestApart(*this, Case, Out);
		TestStands(*this, Case, Out);
		TestTrue(FString::Printf(TEXT("%s: the car told to stop"), *Case.Name), Out.StopSteps > 0);
		TestTrue(FString::Printf(TEXT("%s: gone by"), *Case.Name), Out.bPassed);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYieldSideCentreTest, "DreamCity.Life.Traffic.OneNotGoingToTheKerbIsStillGivenWayWhereItCanGoBy",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityYieldSideCentreTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	for (const FVector2D& Size : Sizes)
	{
		FCase Nowhere;
		Nowhere.Priority = Size;
		Nowhere.Name = Named(TEXT("no place to stand at"), Size);
		Nowhere.bPlace = false;
		FCase Further;
		Further.Priority = Size;
		Further.Name = Named(TEXT("a place further on"), Size);
		Further.From = 8000.0;
		Further.CarFrom = 4500.0;
		for (const FCase& Case : { Nowhere, Further })
		{
			const FRun Out = Run(*this, Straight, Case);
			TestApart(*this, Case, Out);
			TestTrue(FString::Printf(TEXT("%s: the car told to stop"), *Case.Name), Out.StopSteps > 0);
			TestTrue(FString::Printf(TEXT("%s: gone by"), *Case.Name), Out.bPassed);
			if (Case.bPlace)
			{
				// Else this is not what it is here for.
				TestTrue(FString::Printf(TEXT("%s: past the car before it is near its place"), *Case.Name), Out.bNear && Out.bPassedWhenNear);
				TestStands(*this, Case, Out);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYieldSideWidthTest, "DreamCity.Life.Traffic.OneAheadMakesWayByTheWidthItCanJustBeGoneByIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityYieldSideWidthTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	// With the car's width Wo, its own Wp and 30 cm between them: on the centre's side it goes by in a lane no narrower than
	// Wo + Wp - 50; pulling over with its side kept at 0, than 2 Wo + Wp - 20; over as far as it can be, in none. The car is
	// told to stop in a lane a centimetre wider than that, and not in one a centimetre narrower.
	for (const FVector2D& Size : Sizes)
	{
		const double ByCentre = CarSize.Y + Size.Y - 50.0;
		const double ByMiddle = 2.0 * CarSize.Y + Size.Y - 20.0;
		for (const double Beside : { -1.0, 1.0 })
		{
			const bool bWide = Beside > 0.0;
			FCase Centre;
			Centre.Priority = Size;
			Centre.Width = ByCentre + Beside;
			Centre.Name = Named(*FString::Printf(TEXT("no place to stand at, a lane %.0f wide"), Centre.Width), Size);
			Centre.bPlace = false;
			const FRun Going = Run(*this, Straight, Centre);
			TestApart(*this, Centre, Going);
			TestTrue(FString::Printf(TEXT("%s: the car told to stop: %d"), *Centre.Name, bWide), (Going.StopSteps > 0) == bWide);
			TestTrue(FString::Printf(TEXT("%s: gone by where it can be"), *Centre.Name), !bWide || Going.bPassed);

			FCase Middle;
			Middle.Priority = Size;
			Middle.Width = ByMiddle + Beside;
			Middle.Name = Named(*FString::Printf(TEXT("told the lane's middle, a lane %.0f wide"), Middle.Width), Size);
			Middle.Side = 0.0;
			const FRun Pulling = Run(*this, Straight, Middle);
			TestApart(*this, Middle, Pulling);
			TestStands(*this, Middle, Pulling);
			if (bWide)
			{
				TestTrue(FString::Printf(TEXT("%s: the car told to stop: %d"), *Middle.Name, bWide), Pulling.StopSteps > 0);
			}
			else
			{
				TestNotToldToStop(*this, Middle, Pulling);
			}
			TestTrue(FString::Printf(TEXT("%s: gone by where it can be"), *Middle.Name), !bWide || Pulling.bPassed);
		}

		FCase Kerb;
		Kerb.Priority = Size;
		Kerb.Width = 600.0;
		Kerb.Name = Named(TEXT("to the kerb, a lane 6 m wide"), Size);
		const FRun Out = Run(*this, Straight, Kerb);
		TestApart(*this, Kerb, Out);
		TestStands(*this, Kerb, Out);
		TestNotToldToStop(*this, Kerb, Out);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYieldSideBesideTest, "DreamCity.Life.Traffic.OneWithTheWayIsNeverDrivenIntoBesideOneAsItsPlaceComesNear",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityYieldSideBesideTest::RunTest(const FString& Parameters)
{
	const FDreamCityTraffic Straight = LayStraight(*this);
	for (const FVector2D& Size : Sizes)
	{
		int32 Beside = 0;
		for (int32 Metres = 25; Metres <= 40; ++Metres)
		{
			FCase Case;
			Case.Priority = Size;
			Case.From = 5000.0;
			Case.CarFrom = Metres * 100.0;
			Case.Name = Named(*FString::Printf(TEXT("the car %d m short of its place"), Metres), Size);
			const FRun Out = Run(*this, Straight, Case);
			TestApart(*this, Case, Out);
			TestStands(*this, Case, Out);
			Beside += Out.bAbreastWhenNear ? 1 : 0;
		}
		// Else this is not what it is here for.
		TestTrue(FString::Printf(TEXT("%s: %d times of 16"), *Named(TEXT("beside the car, it nearer the kerb, as its place comes near"), Size), Beside), Beside > 0);
	}
	return true;
}
}

#endif
