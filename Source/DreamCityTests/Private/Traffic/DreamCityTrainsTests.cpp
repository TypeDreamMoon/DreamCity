// Copyright DreamMoon. All Rights Reserved.

// The trains: by their timetable they go round a loop a way on each track and to an open line's end and back on the other
// track, never faster than their line lets them, never jumping, standing at every station with their middle at its middle;
// no two on a track ever close on each other; in a world, every car is an instance or, near the viewer, an actor standing
// where the timetable says; off their timetables -- held, standing longer at a station or not at all, slowed, stopped --
// trains fall behind it and keep their distance from the one ahead, the same every run; and the plugin's train that makes up
// time passes stations by while it is late.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAgentEvents.h"
#include "DreamCityBehaviour.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityTrains.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityTransit.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "StateTree.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrainsTests
{
	/** A loop 150 m round the middle, 12 m up, with stations a quarter and three quarters round; and a spur 560 m long along the
	 *  south, 10 m up, with a station 50 m in and one at 60%. */
	FDreamCityTransit Transit()
	{
		FDreamCityDefinition Definition;
		Definition.City = TEXT("Trains");
		FDreamCityRailClass& Metro = Definition.RailClasses.AddDefaulted_GetRef();
		Metro.Name = TEXT("Metro");
		FDreamCityRailLine& Loop = Definition.Rails.AddDefaulted_GetRef();
		Loop.Name = TEXT("Loop");
		Loop.Class = TEXT("Metro");
		Loop.Source = FGuid(1, 2, 3, 4);
		Loop.bClosed = true;
		for (int32 Step = 0; Step < 64; ++Step)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Step / 64.0;
			Loop.Points.Add(FVector(15000.0 * FMath::Cos(Angle), 15000.0 * FMath::Sin(Angle), 1200.0));
		}
		FDreamCityRailLine& Spur = Definition.Rails.AddDefaulted_GetRef();
		Spur.Name = TEXT("Spur");
		Spur.Class = TEXT("Metro");
		Spur.Source = FGuid(5, 6, 7, 8);
		Spur.Points = { FVector(-28000.0, -15000.0, 1000.0), FVector(28000.0, -15000.0, 1000.0) };
		const auto Station = [&Definition](const TCHAR* Name, const TCHAR* Line, const double Share, const double Along)
		{
			FDreamCityStationDefinition& Made = Definition.Stations.AddDefaulted_GetRef();
			Made.Name = Name;
			Made.Line = Line;
			Made.Share = Share;
			Made.Along = Along;
		};
		Station(TEXT("North"), TEXT("Loop"), 0.25, INDEX_NONE);
		Station(TEXT("South"), TEXT("Loop"), 0.75, INDEX_NONE);
		Station(TEXT("West"), TEXT("Spur"), INDEX_NONE, 5000.0);
		Station(TEXT("East"), TEXT("Spur"), 0.6, INDEX_NONE);
		return DreamCity::BuildTransit(Definition, FDreamCityId()).Transit;
	}
}

using namespace DreamCityTrainsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrainsTimetableTest, "DreamCity.Traffic.Trains.TrainsGoByTheirTimetableAndStandAtEveryStation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrainsTimetableTest::RunTest(const FString& Parameters)
{
	const FDreamCityTransit Lines = Transit();
	if (!TestEqual(TEXT("two lines"), Lines.Lines.Num(), 2))
	{
		return true;
	}
	const FDreamCityTrainSettings Settings;
	const double Train = Settings.TrainLength();
	for (int32 LineIndex = 0; LineIndex < 2; ++LineIndex)
	{
		const FDreamCityTrainLine Trains(Lines, LineIndex, Settings, 3);
		const FDreamCityRail& Line = Lines.Lines[LineIndex];
		const double Length = DreamCity::Transit::LengthOf(Line);
		const FString Name = Line.Name.ToString();
		if (!TestTrue(FString::Printf(TEXT("%s has trains: %d"), *Name, Trains.NumTrains()), Trains.NumTrains() >= (Line.bLoop ? 2 : 1)))
		{
			continue;
		}
		int32 Speeding = 0;
		int32 Jumps = 0;
		int32 Misplaced = 0;
		int32 Close = 0;
		TSet<int32> Tracks;
		TMap<int32, TSet<int32>> Stood;
		const double Step = 0.1;
		const double Cycle = Trains.CycleOf(0);
		TArray<FDreamCityTrainPlace> Was;
		for (double Time = 0.0; Time < Cycle * 1.5; Time += Step)
		{
			TArray<FDreamCityTrainPlace> Now;
			for (int32 Index = 0; Index < Trains.NumTrains(); ++Index)
			{
				const FDreamCityTrainPlace Place = Trains.PlaceOf(Index, Time);
				Now.Add(Place);
				Tracks.Add(Place.Track);
				Speeding += Place.Speed > Line.Speed + 1.0 ? 1 : 0;
				if (Place.Station != INDEX_NONE)
				{
					Stood.FindOrAdd(Index).Add(Place.Station);
					// Its middle at the station's, but where an open line's end holds it back.
					const double Middle = Place.Along - Place.Direction * Train * 0.5;
					const double Off = Line.bLoop ? FMath::Min(FMath::Abs(Middle - Lines.Stations[Place.Station].Along), Length - FMath::Abs(Middle - Lines.Stations[Place.Station].Along))
						: FMath::Abs(Middle - Lines.Stations[Place.Station].Along);
					Misplaced += Off > 1.0 && (Line.bLoop || (Middle > Train && Middle < Length - Train)) ? 1 : 0;
				}
				if (Was.IsValidIndex(Index) && Was[Index].Direction == Place.Direction)
				{
					double Moved = FMath::Abs(Place.Along - Was[Index].Along);
					Moved = Line.bLoop ? FMath::Min(Moved, Length - Moved) : Moved;
					Jumps += Moved > Line.Speed * Step + 1.0 ? 1 : 0;
				}
			}
			// No two trains on a track nearer than a train's length.
			for (int32 A = 0; A < Now.Num(); ++A)
			{
				for (int32 B = A + 1; B < Now.Num(); ++B)
				{
					if (Now[A].Track != Now[B].Track)
					{
						continue;
					}
					double Apart = FMath::Abs(Now[A].Along - Now[B].Along);
					Apart = Line.bLoop ? FMath::Min(Apart, Length - Apart) : Apart;
					Close += Apart < Train ? 1 : 0;
				}
			}
			Was = MoveTemp(Now);
		}
		TestEqual(FString::Printf(TEXT("%s: never faster than the line lets them"), *Name), Speeding, 0);
		TestEqual(FString::Printf(TEXT("%s: never jumping"), *Name), Jumps, 0);
		TestEqual(FString::Printf(TEXT("%s: standing with their middle at the station's"), *Name), Misplaced, 0);
		TestEqual(FString::Printf(TEXT("%s: never closing on each other"), *Name), Close, 0);
		TestTrue(FString::Printf(TEXT("%s: on both tracks"), *Name), Tracks.Num() == 2);
		for (int32 Index = 0; Index < Trains.NumTrains(); ++Index)
		{
			TestEqual(FString::Printf(TEXT("%s: train %d stands at every station of its line"), *Name, Index), Stood.FindRef(Index).Num(), 2);
		}
	}

	// The same seed puts them in the same places; another, elsewhere.
	const FDreamCityTrainLine First(Lines, 0, Settings, 3);
	const FDreamCityTrainLine Again(Lines, 0, Settings, 3);
	const FDreamCityTrainLine Other(Lines, 0, Settings, 4);
	TestEqual(TEXT("the same seed, the same places"), First.PlaceOf(0, 33.0).Along, Again.PlaceOf(0, 33.0).Along);
	TestNotEqual(TEXT("another seed, other places"), First.PlaceOf(0, 33.0).Along, Other.PlaceOf(0, 33.0).Along);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrainsComponentTest, "DreamCity.Traffic.Trains.EveryCarIsAnInstanceOrNearTheViewerAnActor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrainsComponentTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	City->Transit = Transit();
	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder);
	Trains->City = City.Get();
	Trains->ActorRadius = 8000.0f;
	Trains->MaxActors = 6;
	FDreamCityViewer Viewer;
	Viewer.Location = FVector(15000.0, 0.0, 2000.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	Trains->SetViewers({ Viewer });
	Holder->SetRootComponent(Trains);
	Trains->RegisterComponent();

	int32 MostActors = 0;
	for (int32 Frame = 0; Frame < 60 * 60; ++Frame)
	{
		Trains->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		World.Tick(1.0f / 60.0f);
		MostActors = FMath::Max(MostActors, Trains->NumCarActors());
	}
	if (!TestTrue(TEXT("the trains are made"), Trains->NumTrains() > 0 && Trains->GetMesh()))
	{
		return true;
	}
	int32 Cars = 0;
	for (const FDreamCityTrainLine& Line : Trains->GetLines())
	{
		Cars += Line.NumTrains() * Line.GetSettings().Cars;
	}
	TestEqual(TEXT("an instance for every car"), Trains->GetMesh()->GetInstanceCount(), Cars);
	TestTrue(FString::Printf(TEXT("the nearest are actors, at most 6: %d"), MostActors), MostActors > 0 && MostActors <= 6);
	int32 Showing = 0;
	for (int32 Index = 0; Index < Trains->GetMesh()->GetInstanceCount(); ++Index)
	{
		FTransform Instance;
		Trains->GetMesh()->GetInstanceTransform(Index, Instance, true);
		Showing += Instance.GetScale3D().X > 0.01 ? 1 : 0;
	}
	TestEqual(TEXT("a car is an instance or an actor, not both"), Showing + Trains->NumCarActors(), Cars);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrainsRunsTest, "DreamCity.Traffic.Trains.TrainsToldOffTheirTimetableFallBehindItAndKeepTheirDistance",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrainsRunsTest::RunTest(const FString& Parameters)
{
	const FDreamCityTransit Network = DreamCityTrainsTests::Transit();
	FDreamCityTrainSettings Settings;
	Settings.Headway = 45.0;
	Settings.Dwell = 10.0;
	TArray<FDreamCityTrainLine> Lines;
	for (int32 Line = 0; Line < Network.Lines.Num(); ++Line)
	{
		Lines.Emplace(Network, Line, Settings, 3);
	}
	constexpr double Step = 1.0 / 30.0;
	const double TrainLength = Settings.TrainLength();
	FDreamCityTrainRuns Runs;
	Runs.Reset(Lines, 100.0);
	// Trains 0 and 1 go round the loop one way, 2 and 3 the other; 4 on are on the open line.
	if (!TestTrue(TEXT("trains on both lines"), Runs.Num() > 4 && Runs[0].Line == 0 && Runs[3].Line == 0 && Runs[4].Line == 1))
	{
		return true;
	}
	const auto PlaceOf = [&](const int32 Number)
	{
		return Lines[Runs[Number].Line].PlaceOf(Runs[Number].Train, Runs.TimetableOf(Number, Runs.GetStepTime()));
	};
	// The gap to a train from the one behind it on its round, cm.
	const auto GapBehind = [&](const int32 Number)
	{
		int32 Round = INDEX_NONE;
		double Length = 0.0;
		const FDreamCityTrainLine& Line = Lines[Runs[Number].Line];
		const double Here = Line.RouteAt(Runs[Number].Train, Runs.TimetableOf(Number, Runs.GetStepTime()), &Round, &Length);
		double Gap = TNumericLimits<double>::Max();
		for (int32 Other = 0; Other < Runs.Num(); ++Other)
		{
			int32 OtherRound = INDEX_NONE;
			if (Other == Number || Runs[Other].Line != Runs[Number].Line)
			{
				continue;
			}
			const double There = Line.RouteAt(Runs[Other].Train, Runs.TimetableOf(Other, Runs.GetStepTime()), &OtherRound);
			if (OtherRound == Round && Length > 0.0)
			{
				Gap = FMath::Min(Gap, FMath::Fmod(Here - There + Length, Length) - TrainLength);
			}
		}
		return Gap;
	};
	TMap<int32, FDreamCityStationStop> Stops;
	TArray<int32> Arrivals;
	// Runs the trains Seconds on; and the least gap behind Watched meanwhile, if asked.
	const auto Run = [&](const double Seconds, const int32 Watched = INDEX_NONE, double* OutLeastGap = nullptr)
	{
		for (double Done = 0.0; Done < Seconds; Done += Step)
		{
			Runs.Step(Lines, Step, [&](const int32 Number, const int32 Station)
			{
				Arrivals.Add(Number);
				return Stops.FindRef(Number);
			});
			if (OutLeastGap)
			{
				*OutLeastGap = FMath::Min(*OutLeastGap, GapBehind(Watched));
			}
		}
	};
	// Each told something on its own: every train on its timetable again, and nothing at the stations.
	const auto Afresh = [&]()
	{
		Runs.Reset(Lines, 100.0);
		Stops.Reset();
		Arrivals.Reset();
	};
	const auto UntilAtStation = [&](const int32 Number)
	{
		for (int32 Wait = 0; Wait < 30 * 300 && PlaceOf(Number).Station == INDEX_NONE; ++Wait)
		{
			Run(Step);
		}
		return PlaceOf(Number).Station;
	};
	const auto UntilGone = [&](const int32 Number)
	{
		double Standing = 0.0;
		while (PlaceOf(Number).Station != INDEX_NONE && Standing < 300.0)
		{
			Run(Step);
			Standing += Step;
		}
		return Standing;
	};

	// Told nothing, every train is on its timetable to the instant.
	Run(120.0);
	bool bOnTime = true;
	for (int32 Number = 0; Number < Runs.Num(); ++Number)
	{
		bOnTime &= Runs.TimetableOf(Number, Runs.GetStepTime() + 0.01) == Runs.GetStepTime() + 0.01 && Runs[Number].Delay == 0.0;
	}
	TestTrue(TEXT("told nothing, every train is on its timetable"), bOnTime);

	// Held at the station it comes to: it stands there, later and later, and the one behind comes up and stands back from it.
	Afresh();
	const int32 Held = 0;
	const int32 HeldAt = UntilAtStation(Held);
	if (!TestTrue(TEXT("the train comes to a station"), HeldAt != INDEX_NONE))
	{
		return true;
	}
	FDreamCityTrainOrders Hold;
	Hold.bHold = true;
	Runs.SetOrders(Held, Hold);
	double Least = TNumericLimits<double>::Max();
	Run(150.0, Held, &Least);
	TestEqual(TEXT("held, it stands at the station"), PlaceOf(Held).Station, HeldAt);
	TestTrue(FString::Printf(TEXT("later and later: %.1f s late"), Runs.DelayOf(Held, Runs.GetStepTime())), Runs.DelayOf(Held, Runs.GetStepTime()) > 130.0);
	TestTrue(FString::Printf(TEXT("and the one behind comes up and keeps its distance: %.0f cm at the least"), Least),
		Least >= FDreamCityTrainRuns::MinGap - 50.0 && Least < FDreamCityTrainRuns::MinGap + 1000.0);
	Runs.SetOrders(Held, FDreamCityTrainOrders());
	Run(60.0, Held, &Least);
	TestTrue(TEXT("let go, it leaves"), PlaceOf(Held).Station != HeldAt);
	TestTrue(TEXT("never closer than they keep"), Least >= FDreamCityTrainRuns::MinGap - 50.0);

	// At the stations they come to next: one on the open line stands 20 s longer, one on the loop does not stand at all.
	Afresh();
	const int32 Longer = 4;
	const int32 Skipping = 2;
	Stops.Add(Longer, FDreamCityStationStop{ 20.0, false });
	const auto StandingAtNext = [&](const int32 Number)
	{
		Arrivals.Reset();
		for (int32 Wait = 0; Wait < 30 * 300 && !Arrivals.Contains(Number); ++Wait)
		{
			Run(Step);
		}
		return UntilGone(Number);
	};
	const double Stood = StandingAtNext(Longer);
	TestTrue(FString::Printf(TEXT("told to, a train stands 20 s longer: %.1f s"), Stood), FMath::Abs(Stood - Settings.Dwell - 20.0) < 1.0);
	TestTrue(TEXT("and is as late"), FMath::Abs(Runs.DelayOf(Longer, Runs.GetStepTime()) - 20.0) < 0.1);
	Stops.Add(Skipping, FDreamCityStationStop{ 0.0, true });
	const double Passed = StandingAtNext(Skipping);
	TestTrue(FString::Printf(TEXT("told to, a train does not stand: %.1f s"), Passed), Passed <= Step * 2.0);
	TestTrue(TEXT("and is ahead of its timetable"), FMath::Abs(Runs.DelayOf(Skipping, Runs.GetStepTime()) + Settings.Dwell) < 0.1);

	// Slowed: it falls behind while it goes.
	Afresh();
	const int32 Slowed = 3;
	UntilAtStation(Slowed);
	UntilGone(Slowed);
	FDreamCityTrainOrders Slow;
	Slow.SlowFactor = 0.5;
	Runs.SetOrders(Slowed, Slow);
	Run(20.0);
	TestTrue(FString::Printf(TEXT("slowed, it falls behind: %.1f s"), Runs.DelayOf(Slowed, Runs.GetStepTime())), Runs.DelayOf(Slowed, Runs.GetStepTime()) > 5.0);

	// Stopped where it is, between stations: it comes to a stand, and stands, and the one behind comes up and stands back
	// from it.
	Afresh();
	const int32 Halted = 2;
	UntilAtStation(Halted);
	UntilGone(Halted);
	FDreamCityTrainOrders Halt;
	Halt.bHalt = true;
	Runs.SetOrders(Halted, Halt);
	Least = TNumericLimits<double>::Max();
	Run(FDreamCityTrainRuns::RampTime + 1.0, Halted, &Least);
	const FDreamCityTrainPlace StoppedAt = PlaceOf(Halted);
	TestEqual(TEXT("stopped, it comes to a stand"), Runs[Halted].Rate, 0.0);
	TestEqual(TEXT("between stations"), StoppedAt.Station, int32(INDEX_NONE));
	Run(90.0, Halted, &Least);
	TestTrue(TEXT("and stands where it stopped"), FMath::Abs(PlaceOf(Halted).Along - StoppedAt.Along) < 1.0);
	TestTrue(FString::Printf(TEXT("and the one behind comes up and keeps its distance: %.0f cm at the least"), Least),
		Least >= FDreamCityTrainRuns::MinGap - 50.0 && Least < FDreamCityTrainRuns::MinGap + 1000.0);

	// The same orders at the same steps make the same trains.
	const auto Replay = [&]()
	{
		FDreamCityTrainRuns Again;
		Again.Reset(Lines, 100.0);
		for (int32 Index = 0; Index < 30 * 200; ++Index)
		{
			if (Index == 30 * 20)
			{
				Again.SetOrders(0, Hold);
				Again.SetOrders(3, Slow);
			}
			if (Index == 30 * 90)
			{
				Again.SetOrders(0, FDreamCityTrainOrders());
				Again.SetOrders(5, Halt);
			}
			Again.Step(Lines, Step, [](const int32 Number, const int32) { return FDreamCityStationStop{ Number == 1 ? 15.0 : 0.0, Number == 2 }; });
		}
		TArray<double> Delays;
		for (int32 Number = 0; Number < Again.Num(); ++Number)
		{
			Delays.Add(Again[Number].Delay);
		}
		return Delays;
	};
	TestTrue(TEXT("the same orders make the same trains"), Replay() == Replay());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrainsCatchingUpTest, "DreamCity.Traffic.Trains.TheTrainThatMakesUpTimePassesStationsByWhileItIsLate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrainsCatchingUpTest::RunTest(const FString& Parameters)
{
	UStateTree* CatchingUp = LoadObject<UStateTree>(nullptr, TEXT("/DreamCity/Behaviours/Examples/ST_CatchingUpTrain.ST_CatchingUpTrain"));
	if (!TestTrue(TEXT("the plugin's train that makes up time is there, compiled"), CatchingUp && CatchingUp->IsReadyToRun()))
	{
		return true;
	}
	const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	City->Transit = Transit();
	// The trains of the city run 2 min, late for the behaviour after Late s; how long, all told, they stand at stations, s.
	const auto Standing = [&](const float Late)
	{
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder);
		Trains->City = City.Get();
		Trains->bActors = false;
		Trains->Behaviour.SetStateTree(CatchingUp);
		FInstancedPropertyBag& Bag = Trains->Behaviour.GetMutableParameters();
		const FPropertyBagPropertyDesc* Desc = Bag.FindPropertyDescByName(TEXT("Late"));
		if (!TestNotNull(TEXT("it says how late is late"), Desc))
		{
			return 0.0;
		}
		Bag.SetValueFloat(TEXT("Late"), Late);
		Trains->Behaviour.SetPropertyOverridden(Desc->ID, true);
		FDreamCityViewer Viewer;
		Viewer.Location = FVector(0.0, 0.0, 2000.0);
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Trains->SetViewers({ Viewer });
		Holder->SetRootComponent(Trains);
		Trains->RegisterComponent();
		double Stood = 0.0;
		for (int32 Frame = 0; Frame < 10 * 120; ++Frame)
		{
			Trains->TickComponent(0.1f, LEVELTICK_All, nullptr);
			for (int32 Number = 0; Number < Trains->NumTrains(); ++Number)
			{
				FDreamCityTrainPlace Place;
				int32 Line = INDEX_NONE;
				int32 Train = INDEX_NONE;
				Stood += Trains->PlaceOfTrain(Number, Place, Line, Train) && Place.Station != INDEX_NONE ? 0.1 : 0.0;
			}
		}
		int32 Answered = 0;
		Trains->GetBrains()->ForEach([&Answered](const FDreamCityBrain& Brain)
		{
			Answered += Brain.Mind.Asked == DreamCity::Tags::DecideStop && Brain.Mind.bAnswered ? 1 : 0;
		});
		TestTrue(TEXT("its behaviours are asked at the stations, and answer"), Answered > 0);
		return Stood;
	};
	// Late after -1000 s, every train is late however far ahead it gets, and passes every station by; after 1000 s, none is,
	// and stands at every one.
	const double Passing = Standing(-1000.0f);
	const double Stopping = Standing(1000.0f);
	TestTrue(FString::Printf(TEXT("late, they pass the stations by: %.0f s at stations, against %.0f s on time"), Passing, Stopping),
		Stopping > 50.0 && Passing < Stopping * 0.1);
	return true;
}

#endif
