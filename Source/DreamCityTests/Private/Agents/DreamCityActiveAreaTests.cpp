// Copyright DreamMoon. All Rights Reserved.

// Active areas (Agents.md, Active areas): out of every one, people and vehicles step once in a few steps, by turns, as far as
// those steps take them; in them, or with none set, every step as ever.

#include "DreamCityAgents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityActiveAreaTests
{
	constexpr double Step = 1.0 / 30.0;
	constexpr int32 Every = 4;

	/** The test grid, and a viewer by its south street. */
	struct FTown
	{
		FDreamCityLayout Layout;
		TSharedPtr<const FDreamCityWalkGraph> Walks;
		TSharedPtr<const FDreamCityCrossings> Crossings;
		TSharedPtr<const FDreamCityLaneGraph> Lanes;
		double Z = 0.0;

		explicit FTown(FAutomationTestBase& Test)
			: Layout(DreamCityTests::LayAgentGrid(Test))
		{
			Walks = MakeShared<const FDreamCityWalkGraph>(Layout.Traffic);
			Lanes = MakeShared<const FDreamCityLaneGraph>(Layout.Traffic);
			Crossings = MakeShared<const FDreamCityCrossings>(Layout.Traffic, *Lanes, *Walks);
			Z = Walks->GetNodes().IsEmpty() ? 0.0 : Walks->GetNodes()[0].Z;
		}

		TArray<FDreamCityViewer> Viewers() const
		{
			FDreamCityViewer Viewer;
			Viewer.Location = FVector(-3000.0, -6000.0, Z + 200.0);
			return { Viewer };
		}

		/** An area about the viewer: Radius across. */
		TArray<FDreamCityActiveArea> Areas(const double Radius) const
		{
			FDreamCityActiveArea Area;
			Area.Center = FVector(-3000.0, -6000.0, Z);
			Area.Radius = Radius;
			Area.OutsideEvery = Every;
			return { Area };
		}
	};

	FDreamCityCrowdSettings CrowdSettings()
	{
		FDreamCityCrowdSettings Settings;
		Settings.MaxPeople = 300;
		Settings.Density = 40.0;
		Settings.SpawnRadius = 20000.0;
		Settings.DespawnRadius = 1.0e6;
		Settings.SpawnsPerStep = 8;
		return Settings;
	}

	FDreamCityTrafficSettings TrafficSettings()
	{
		FDreamCityTrafficSettings Settings;
		Settings.Density = 40.0;
		Settings.MaxVehicles = 150;
		Settings.SpawnRadius = 30000.0;
		Settings.DespawnRadius = 1.0e6;
		return Settings;
	}

	/** How a crowd went over some steps: the cm walked a second, by those out of the area and in it; and those out of it
	 *  that moved on a step not theirs. */
	struct FWent
	{
		double OutWalked = 0.0;
		double OutSeconds = 0.0;
		double InWalked = 0.0;
		double InSeconds = 0.0;
		int32 OutOfTurn = 0;
		int32 OutSteps = 0;
		int32 OutTurns = 0;

		double OutPace() const
		{
			return OutSeconds > 0.0 ? OutWalked / OutSeconds : 0.0;
		}
	};

	/** Steps the crowd Steps times, measuring from the steps From on what those Inside of Area (or not) walk. */
	void RunCrowd(FDreamCityCrowdSim& Crowd, const TArray<FDreamCityViewer>& Viewers, const FDreamCityActiveArea& Area, const int32 Steps, const int32 From,
		FWent& Went)
	{
		TMap<uint32, TPair<double, FDreamCityPersonPlace>> Was;
		for (int32 Index = 0; Index < Steps; ++Index)
		{
			const uint32 Turn = Crowd.GetSteps();
			Was.Reset();
			Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person) { Was.Add(Person.Number, { Person.Walked, Person.Place }); });
			Crowd.Step(Step, Viewers, nullptr);
			if (Index < From)
			{
				continue;
			}
			Crowd.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				const TPair<double, FDreamCityPersonPlace>* Before = Was.Find(Person.Number);
				if (!Before || Person.bExternal || Person.AtSpot.Stage != EDreamCityAtSpot::None || Crowd.IsRiding(Person))
				{
					return;
				}
				const bool bOut = FVector::Dist2D(Crowd.LocationOf(Person.Place), Area.Center) > Area.Radius;
				const double Walked = Person.Walked - Before->Key;
				if (bOut)
				{
					Went.OutWalked += Walked;
					Went.OutSeconds += Step;
					++Went.OutSteps;
					const bool bTurn = DreamCity::Agents::StepsOn(Turn, Person.Number, Person.Every);
					Went.OutTurns += bTurn;
					const bool bMoved = Before->Value.Edge != Person.Place.Edge || Before->Value.Distance != Person.Place.Distance;
					Went.OutOfTurn += Person.Every > 1 && !bTurn && bMoved;
				}
				else
				{
					Went.InWalked += Walked;
					Went.InSeconds += Step;
				}
			});
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityActiveAreaStepsTest, "DreamCity.Agents.ActiveAreas.StepsOnTurnsAndDrawnBetween",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityActiveAreaStepsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityActiveAreaTests;
	using namespace DreamCity::Agents;
	// Each steps once in Every, by turns: of any Every in a row, one each.
	for (uint32 Number = 0; Number < 9; ++Number)
	{
		int32 Turns = 0;
		for (uint32 Steps = 0; Steps < 4 * Every; ++Steps)
		{
			Turns += StepsOn(Steps, Number, Every);
		}
		TestEqual(FString::Printf(TEXT("number %u steps once in %d"), Number, Every), Turns, 4);
		TestTrue(TEXT("with one, every step"), StepsOn(Number * 7, Number, 1));
	}
	// Drawn over the steps till it steps again: a quarter of the way after its turn, the whole way the step before the next.
	const uint32 Number = 3;
	uint32 Turn = 0;
	while (!StepsOn(Turn, Number, Every))
	{
		++Turn;
	}
	TestEqual(TEXT("just stepped, drawn a quarter of the way at a step's end"), AlphaOf(Turn + 1, Number, Every, 1.0), 0.25, 1.0e-9);
	TestEqual(TEXT("next, half way at a step's middle-and-a-quarter"), AlphaOf(Turn + 2, Number, Every, 0.0), 0.25, 1.0e-9);
	TestEqual(TEXT("till its turn comes, all the way"), AlphaOf(Turn + Every, Number, Every, 1.0), 1.0, 1.0e-9);
	TestEqual(TEXT("with one, as given"), AlphaOf(17, Number, 1, 0.4), 0.4, 1.0e-9);
	// Where: in any area every step; out of all, the fewest of theirs.
	TArray<FDreamCityActiveArea> Areas;
	Areas.Add({ FVector::ZeroVector, 1000.0, 4 });
	Areas.Add({ FVector(5000.0, 0.0, 0.0), 1000.0, 3 });
	TestEqual(TEXT("none set: every step"), StepEveryAt(TArray<FDreamCityActiveArea>(), FVector(9.0e5, 0.0, 0.0)), 1);
	TestEqual(TEXT("in one: every step"), StepEveryAt(Areas, FVector(4500.0, 0.0, 800.0)), 1);
	TestEqual(TEXT("out of all: the fewest"), StepEveryAt(Areas, FVector(0.0, 9000.0, 0.0)), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityActiveAreaCrowdTest, "DreamCity.Agents.ActiveAreas.PeopleOutOfThemWalkByTurnsAsFarAsEver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityActiveAreaCrowdTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityActiveAreaTests;
	const FTown Town(*this);
	const FDreamCityActiveArea Area = Town.Areas(4000.0)[0];
	// The same crowd all every step, and stepped by turns out of the area.
	FWent Every1;
	{
		FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, CrowdSettings(), 41);
		RunCrowd(Crowd, Town.Viewers(), Area, 60 * 30, 20 * 30, Every1);
	}
	FWent ByTurns;
	{
		FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, CrowdSettings(), 41);
		Crowd.SetActiveAreas(Town.Areas(4000.0));
		RunCrowd(Crowd, Town.Viewers(), Area, 60 * 30, 20 * 30, ByTurns);
	}
	if (!TestTrue(FString::Printf(TEXT("people out of the area (%.0f person-seconds)"), ByTurns.OutSeconds), ByTurns.OutSeconds > 1000.0))
	{
		return false;
	}
	TestEqual(TEXT("none out of the area moves on a step not theirs"), ByTurns.OutOfTurn, 0);
	const double Share = double(ByTurns.OutTurns) / FMath::Max(ByTurns.OutSteps, 1);
	TestTrue(FString::Printf(TEXT("out of it, they step on a quarter of the steps (%.3f)"), Share), FMath::Abs(Share - 0.25) < 0.02);
	const double Ratio = ByTurns.OutPace() / FMath::Max(Every1.OutPace(), 1.0);
	AddInfo(FString::Printf(TEXT("out of the area: %.1f cm/s every step, %.1f by turns (%.3f)"), Every1.OutPace(), ByTurns.OutPace(), Ratio));
	TestTrue(FString::Printf(TEXT("by turns, they walk as far a second as every step (%.3f)"), Ratio), FMath::Abs(Ratio - 1.0) < 0.05);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityActiveAreaSameTest, "DreamCity.Agents.ActiveAreas.AnAreaOverAllStepsAllAsNoneAndTheSameAreasTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityActiveAreaSameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityActiveAreaTests;
	const FTown Town(*this);
	const TArray<FDreamCityViewer> Viewers = Town.Viewers();
	const auto Crowd = [&](const double Radius)
	{
		FDreamCityCrowdSim Sim(Town.Walks.ToSharedRef(), Town.Crossings, {}, CrowdSettings(), 43);
		if (Radius > 0.0)
		{
			Sim.SetActiveAreas(Town.Areas(Radius));
		}
		for (int32 Index = 0; Index < 30 * 30; ++Index)
		{
			Sim.Step(Step, Viewers, nullptr);
		}
		return Sim.Digest();
	};
	const auto Traffic = [&](const double Radius)
	{
		FDreamCityVehicleSim Sim(Town.Lanes.ToSharedRef(), {}, {}, TrafficSettings(), 47);
		if (Radius > 0.0)
		{
			Sim.SetActiveAreas(Town.Areas(Radius));
		}
		for (int32 Index = 0; Index < 30 * 30; ++Index)
		{
			Sim.Step(Step, Viewers);
		}
		return Sim.Digest();
	};
	TestEqual(TEXT("a crowd with an area over all of it walks as with none"), Crowd(1.0e7), Crowd(0.0));
	TestEqual(TEXT("traffic with an area over all of it drives as with none"), Traffic(1.0e7), Traffic(0.0));
	TestEqual(TEXT("the same areas, the same crowd"), Crowd(4000.0), Crowd(4000.0));
	TestEqual(TEXT("the same areas, the same traffic"), Traffic(4000.0), Traffic(4000.0));
	TestNotEqual(TEXT("a small area changes how the crowd went"), Crowd(4000.0), Crowd(0.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityActiveAreaTrafficTest, "DreamCity.Agents.ActiveAreas.VehiclesOutOfThemDriveByTurnsAsFarAsEverIntoNothing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityActiveAreaTrafficTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityActiveAreaTests;
	const FTown Town(*this);
	const TArray<FDreamCityViewer> Viewers = Town.Viewers();
	const FDreamCityActiveArea Area = Town.Areas(4000.0)[0];
	struct FDrove
	{
		double OutTravelled = 0.0;
		double OutSeconds = 0.0;
		int32 OutOfTurn = 0;
		int32 Overlaps = 0;
		int32 OutCount = 0;
	};
	const auto Run = [&](const bool bByTurns, FDrove& Drove)
	{
		FDreamCityVehicleSim Sim(Town.Lanes.ToSharedRef(), {}, {}, TrafficSettings(), 53);
		if (bByTurns)
		{
			Sim.SetActiveAreas(Town.Areas(4000.0));
		}
		TMap<uint32, TPair<FVector, FDreamCityVehiclePlace>> Was;
		for (int32 Index = 0; Index < 60 * 30; ++Index)
		{
			const uint32 Turn = Sim.GetSteps();
			Was.Reset();
			Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle) { Was.Add(Vehicle.Number, { Sim.TransformOf(Slot, 1.0).GetLocation(), Vehicle.Place }); });
			Sim.Step(Step, Viewers);
			if (Index < 20 * 30)
			{
				continue;
			}
			// Where each is now, on its lane: none within another's length on the same.
			TMap<int32, TArray<TPair<double, double>>> OnTrack;
			Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
			{
				OnTrack.FindOrAdd(Vehicle.Place.Track).Add({ Vehicle.Place.Distance, Sim.GetKinds()[Vehicle.Kind].Length });
				const TPair<FVector, FDreamCityVehiclePlace>* Before = Was.Find(Vehicle.Number);
				if (!Before || Vehicle.bExternal || FVector::Dist2D(Before->Key, Area.Center) <= Area.Radius)
				{
					return;
				}
				Drove.OutTravelled += FVector::Dist2D(Sim.TransformOf(Slot, 1.0).GetLocation(), Before->Key);
				Drove.OutSeconds += Step;
				++Drove.OutCount;
				const bool bMoved = Before->Value.Track != Vehicle.Place.Track || Before->Value.Distance != Vehicle.Place.Distance;
				Drove.OutOfTurn += Vehicle.Every > 1 && !DreamCity::Agents::StepsOn(Turn, Vehicle.Number, Vehicle.Every) && bMoved;
			});
			for (TPair<int32, TArray<TPair<double, double>>>& Each : OnTrack)
			{
				Each.Value.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
				for (int32 Behind = 0; Behind + 1 < Each.Value.Num(); ++Behind)
				{
					const TPair<double, double>& Back = Each.Value[Behind];
					const TPair<double, double>& Front = Each.Value[Behind + 1];
					Drove.Overlaps += Front.Key - Front.Value < Back.Key - 1.0;
				}
			}
		}
	};
	FDrove Every1;
	Run(false, Every1);
	FDrove ByTurns;
	Run(true, ByTurns);
	if (!TestTrue(FString::Printf(TEXT("vehicles out of the area (%.0f vehicle-seconds)"), ByTurns.OutSeconds), ByTurns.OutSeconds > 300.0))
	{
		return false;
	}
	TestEqual(TEXT("none out of the area moves on a step not its own"), ByTurns.OutOfTurn, 0);
	TestTrue(FString::Printf(TEXT("driving by turns, none runs into the one ahead (%d, %d every step)"), ByTurns.Overlaps, Every1.Overlaps), ByTurns.Overlaps <= Every1.Overlaps);
	const double PaceEvery = Every1.OutTravelled / FMath::Max(Every1.OutSeconds, Step);
	const double PaceTurns = ByTurns.OutTravelled / FMath::Max(ByTurns.OutSeconds, Step);
	const double Ratio = PaceTurns / FMath::Max(PaceEvery, 1.0);
	AddInfo(FString::Printf(TEXT("out of the area, as drawn: %.1f cm/s every step, %.1f by turns (%.3f)"), PaceEvery, PaceTurns, Ratio));
	TestTrue(FString::Printf(TEXT("by turns, drawn going as far a second as every step (%.3f)"), Ratio), FMath::Abs(Ratio - 1.0) < 0.08);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityActiveAreaSubsystemTest, "DreamCity.Agents.ActiveAreas.EachSourceSetsItsOwnAndItGoesWithIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityActiveAreaSubsystemTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the agents subsystem"), Agents))
	{
		return false;
	}
	AActor* Sweep = World.Get().SpawnActor<AActor>();
	AActor* Other = World.Get().SpawnActor<AActor>();
	Agents->SetActiveArea(Sweep, FVector(100.0, 0.0, 0.0), 5000.0f, 4);
	Agents->SetActiveArea(Other, FVector(0.0, 9000.0, 0.0), 2000.0f, 0);
	TestEqual(TEXT("two sources, two areas"), Agents->GetActiveAreas().Num(), 2);
	TestEqual(TEXT("steps once in at least one"), Agents->GetActiveAreas().Last().OutsideEvery, 1);
	Agents->SetActiveArea(Sweep, FVector(200.0, 0.0, 0.0), 3000.0f, 4);
	TestEqual(TEXT("a source setting again, in place of what it said"), Agents->GetActiveAreas().Num(), 2);
	TestEqual(TEXT("its area where it says now"), Agents->GetActiveAreas()[0].Radius, 3000.0, 1.0e-6);
	TestEqual(TEXT("in it, every step"), DreamCity::Agents::StepEveryAt(World.Get(), FVector(1000.0, 0.0, 0.0)), 1);
	Agents->ClearActiveArea(Other);
	TestEqual(TEXT("cleared, one left"), Agents->GetActiveAreas().Num(), 1);
	TestEqual(TEXT("out of it, once in four"), DreamCity::Agents::StepEveryAt(World.Get(), FVector(0.0, 9000.0, 0.0)), 4);
	Sweep->Destroy();
	World.Tick(1.0f / 30.0f);
	TestEqual(TEXT("its source gone, its area too"), Agents->GetActiveAreas().Num(), 0);
	TestEqual(TEXT("none left: every step"), DreamCity::Agents::StepEveryAt(World.Get(), FVector(0.0, 9000.0, 0.0)), 1);
	return true;
}

#endif
