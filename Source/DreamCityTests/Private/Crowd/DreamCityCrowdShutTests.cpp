// Copyright DreamMoon. All Rights Reserved.

// Ways shut to people (Crowd.md, Ways shut): a way found round an edge shut, none where only it joins; someone on one leaves it
// away from where it is shut, never past it; someone going somewhere finds the way again round one; and none walks onto one.

#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdShutTests
{
	struct FTown
	{
		FDreamCityLayout Layout;
		TSharedPtr<const FDreamCityWalkGraph> Walks;
		TSharedPtr<const FDreamCityCrossings> Crossings;

		explicit FTown(FAutomationTestBase& Test)
			: Layout(DreamCityTests::LayAgentGrid(Test))
		{
			Walks = MakeShared<const FDreamCityWalkGraph>(Layout.Traffic);
			const FDreamCityLaneGraph Lanes(Layout.Traffic);
			Crossings = MakeShared<const FDreamCityCrossings>(Layout.Traffic, Lanes, *Walks);
		}

		/** The first sidewalk longer than Length. */
		int32 LongSidewalk(const double Length) const
		{
			const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
			return Edges.IndexOfByPredicate([Length](const FDreamCityWalkEdge& Edge) { return Edge.Kind == EDreamCityWalkwayKind::Sidewalk && Edge.Length > Length; });
		}
	};

	FDreamCityCrowdSettings Quiet(const int32 MaxPeople, const double Density)
	{
		FDreamCityCrowdSettings Settings;
		Settings.MaxPeople = MaxPeople;
		Settings.Density = Density;
		Settings.SpawnRadius = 15000.0;
		Settings.DespawnRadius = 1.0e6;
		Settings.ViewDistance = 20000.0;
		return Settings;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkShutRouteTest, "DreamCity.Crowd.Shut.AWayIsFoundRoundAnEdgeShutAndNoneWhereOnlyItJoins",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityWalkShutRouteTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		const FDreamCityWalkGraph& Walks = *Town.Walks;
		const int32 Sidewalk = Town.LongSidewalk(6000.0);
		if (!TestTrue(TEXT("a long sidewalk"), Sidewalk != INDEX_NONE))
		{
			return false;
		}
		const FDreamCityWalkEdge& Edge = Walks.GetEdges()[Sidewalk];
		const TArray<int32> Straight = Walks.FindRoute(Edge.Start, Edge.End);
		TestEqual(TEXT("along it, open"), Straight, TArray<int32>{ Sidewalk });
		TBitArray<> Shut(false, Walks.GetEdges().Num());
		Shut[Sidewalk] = true;
		const TArray<int32> Round = Walks.FindRoute(Edge.Start, Edge.End, &Shut);
		TestTrue(TEXT("shut: a way round it, not along it"), !Round.IsEmpty() && !Round.Contains(Sidewalk));
		// Every edge at its start shut: none at all.
		for (const int32 At : Walks.EdgesAt(Edge.Start))
		{
			Shut[At] = true;
		}
		TestTrue(TEXT("everything from its start shut: none"), Walks.FindRoute(Edge.Start, Edge.End, &Shut).IsEmpty());
		TestFalse(TEXT("an edge past the bits: open"), FDreamCityWalkGraph::IsShut(&Shut, Walks.GetEdges().Num() + 5));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkAcrossTest, "DreamCity.Crowd.Shut.ALineAcrossTheWaysShutsEachEdgeItCrossesWhereItCrossesIt",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityWalkAcrossTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		const FDreamCityWalkGraph& Walks = *Town.Walks;
		const int32 Sidewalk = Town.LongSidewalk(6000.0);
		if (!TestTrue(TEXT("a long sidewalk"), Sidewalk != INDEX_NONE))
		{
			return false;
		}
		FVector Way;
		const FVector At = Walks.PointAt(Sidewalk, 2500.0, &Way);
		const TArray<FDreamCityShutEdge> Shut = Walks.EdgesAcross(At, Way, 300.0, At.Z - 100.0, At.Z + 300.0);
		const FDreamCityShutEdge* Found = Shut.FindByPredicate([Sidewalk](const FDreamCityShutEdge& Each) { return Each.Edge == Sidewalk; });
		TestTrue(TEXT("the sidewalk it crosses, where it crosses it"), Found && FMath::IsNearlyEqual(Found->At, 2500.0, 5.0));
		TSet<int32> Once;
		for (const FDreamCityShutEdge& Each : Shut)
		{
			Once.Add(Each.Edge);
		}
		TestEqual(TEXT("each edge once"), Once.Num(), Shut.Num());
		TestTrue(TEXT("over it, nothing"), Walks.EdgesAcross(At, Way, 300.0, At.Z + 500.0, At.Z + 900.0).IsEmpty());
		TestTrue(TEXT("far off, nothing"), Walks.EdgesAcross(At + FVector(1.0e6, 0.0, 0.0), Way, 300.0, At.Z - 100.0, At.Z + 300.0).IsEmpty());
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdShutOnItTest, "DreamCity.Crowd.Shut.SomeoneOnAWayShutLeavesItAwayFromWhereItIsShutNeverPastIt",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdShutOnItTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		const int32 Sidewalk = Town.LongSidewalk(6000.0);
		if (!TestTrue(TEXT("a long sidewalk"), Sidewalk != INDEX_NONE))
		{
			return false;
		}
		const TArray<FDreamCityWalkEdge>& Edges = Town.Walks->GetEdges();
		FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Quiet(1, 0.0), 7);
		FDreamCityPersonPlace Start;
		Start.Edge = Sidewalk;
		Start.Distance = 1000.0;
		Start.bForward = true;
		const FDreamCityAgentHandle Person = Crowd.Add(Start);
		TestTrue(TEXT("going to its far end"), Crowd.SetGoal(Person, Sidewalk, Edges[Sidewalk].Length - 200.0));
		FDreamCityViewer Viewer;
		Viewer.Location = Crowd.LocationOf(Start) + FVector(0.0, 0.0, 1000.0);
		const TArray<FDreamCityViewer> Viewers = { Viewer };
		for (int32 Round = 0; Round < 30; ++Round)
		{
			Crowd.Step(1.0 / 30.0, Viewers, nullptr);
		}
		// Shut 25 m along, ahead of them: back the way they came, their goal past it given up; never past where it is shut.
		const double At = 2500.0;
		Crowd.SetShut({ { Sidewalk, At } });
		const FDreamCityPerson* Now = Crowd.GetPeople().Find(Person);
		TestTrue(TEXT("turned back"), Now && !Now->Place.bForward);
		TestTrue(TEXT("their goal past it given up"), Now && Now->GoalEdge == INDEX_NONE);
		double Furthest = 0.0;
		bool bLeft = false;
		for (int32 Round = 0; Round < 30 * 30 && Now; ++Round)
		{
			Crowd.Step(1.0 / 30.0, Viewers, nullptr);
			Now = Crowd.GetPeople().Find(Person);
			if (Now && Now->Place.Edge == Sidewalk)
			{
				Furthest = FMath::Max(Furthest, Now->Place.Distance);
			}
			bLeft |= Now && Now->Place.Edge != Sidewalk;
		}
		TestTrue(TEXT("left it"), bLeft);
		TestTrue(FString::Printf(TEXT("never past where it is shut (%.0f cm at the furthest)"), Furthest), Furthest < At);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdShutCrowdTest, "DreamCity.Crowd.Shut.ACrowdFindsItsWaysAgainRoundWaysShutAndWalksOntoNone",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdShutCrowdTest::RunTest(const FString& Parameters)
	{
		const FTown Town(*this);
		const TArray<FDreamCityWalkEdge>& Edges = Town.Walks->GetEdges();
		FDreamCityCrowdSim Crowd(Town.Walks.ToSharedRef(), Town.Crossings, {}, Quiet(120, 40.0), 11);
		FDreamCityViewer Viewer;
		Viewer.Location = Town.Walks->GetNodes()[Edges[Town.LongSidewalk(6000.0)].Start] + FVector(0.0, 0.0, 1000.0);
		const TArray<FDreamCityViewer> Viewers = { Viewer };
		for (int32 Round = 0; Round < 30 * 5; ++Round)
		{
			Crowd.Step(1.0 / 30.0, Viewers, nullptr);
		}
		if (!TestTrue(TEXT("a crowd"), Crowd.GetPeople().Num() > 20))
		{
			return false;
		}
		// Some going somewhere, over the town.
		TArray<FDreamCityAgentHandle> Going;
		int32 Goal = 0;
		Crowd.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			if (Going.Num() < 10)
			{
				Going.Add(Crowd.GetPeople().HandleOf(Slot));
			}
		});
		for (const FDreamCityAgentHandle& Handle : Going)
		{
			for (int32 Tries = 0; Tries < 20; ++Tries, Goal = (Goal + 7) % Edges.Num())
			{
				if (Edges[Goal].Kind == EDreamCityWalkwayKind::Sidewalk && Crowd.SetGoal(Handle, Goal, Edges[Goal].Length * 0.5))
				{
					break;
				}
			}
		}
		// Every other sidewalk near the viewer shut, all along.
		TArray<FDreamCityShutEdge> Shut;
		TArray<int32> Near = Town.Walks->EdgesNear(Viewer.Location, 8000.0);
		for (int32 Index = 0; Index < Near.Num(); Index += 2)
		{
			if (Edges[Near[Index]].Kind == EDreamCityWalkwayKind::Sidewalk)
			{
				Shut.Add({ Near[Index], -1.0 });
			}
		}
		Crowd.SetShut(Shut);
		const TBitArray<>& IsShut = Crowd.GetShut();
		TestEqual(TEXT("shut as told"), IsShut.CountSetBits(), Shut.Num());
		bool bRouteShut = false;
		Crowd.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
		{
			bRouteShut |= Person.Route.ContainsByPredicate([&IsShut](const int32 Edge) { return IsShut[Edge]; });
			bRouteShut |= Person.NextEdge != INDEX_NONE && Person.NextEdge != Person.Place.Edge && IsShut[Person.NextEdge];
		});
		TestFalse(TEXT("no way found over a way shut, nor onto one next"), bRouteShut);
		// Twenty seconds on: none who was off a shut way walked onto one.
		TMap<uint32, int32> WasOn;
		int32 Onto = 0;
		for (int32 Round = 0; Round < 30 * 20; ++Round)
		{
			Crowd.Step(1.0 / 30.0, Viewers, nullptr);
			Crowd.GetPeople().ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
			{
				const int32* Was = WasOn.Find(Person.Number);
				if (Was && *Was != Person.Place.Edge && IsShut.IsValidIndex(Person.Place.Edge) && IsShut[Person.Place.Edge])
				{
					++Onto;
				}
				WasOn.Add(Person.Number, Person.Place.Edge);
			});
		}
		TestEqual(TEXT("none walked onto a way shut"), Onto, 0);
		return true;
	}
}

#endif
