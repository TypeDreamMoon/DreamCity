// Copyright DreamMoon. All Rights Reserved.

// Where people's ways meet, as they are laid out by hand: someone let over a crossing and then told of a new way on is let
// over it no more, nor keeps the traffic off it.

#include "DreamCityCrossings.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityLaneGraph.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdMergeTests
{
	constexpr double Step = 1.0 / 30.0;

	/** The agent grid's walkways and crossings, and a crowd on them that brings nobody of its own. */
	struct FScene
	{
		TSharedRef<const FDreamCityWalkGraph> Walks;
		TSharedRef<const FDreamCityLaneGraph> Lanes;
		TSharedPtr<const FDreamCityCrossings> Crossings;
		FDreamCityCrowdSim Crowd;

		static FDreamCityCrowdSettings Settings()
		{
			FDreamCityCrowdSettings Out;
			Out.MaxPeople = 16;
			Out.Density = 0.0;
			Out.SpawnRadius = 15000.0;
			Out.DespawnRadius = 1.0e6;
			Out.ViewDistance = 20000.0;
			return Out;
		}

		explicit FScene(const FDreamCityLayout& Layout)
			: Walks(MakeShared<const FDreamCityWalkGraph>(Layout.Traffic))
			, Lanes(MakeShared<const FDreamCityLaneGraph>(Layout.Traffic))
			, Crossings(MakeShared<const FDreamCityCrossings>(Layout.Traffic, *Lanes, *Walks))
			, Crowd(Walks, Crossings, {}, Settings(), 7)
		{
		}

		const TArray<FDreamCityWalkEdge>& Edges() const
		{
			return Walks->GetEdges();
		}

		TArray<FDreamCityViewer> ViewersAt(const FVector& Where) const
		{
			FDreamCityViewer Viewer;
			Viewer.Location = Where + FVector(0.0, 0.0, 1000.0);
			Viewer.Forward = FVector::ForwardVector;
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
			return { Viewer };
		}

		/** Someone on Edge, Short of its walk node Node, going to it, Side across as they face. */
		FDreamCityPersonPlace Before(const int32 Edge, const int32 Node, const double Short, const double Side) const
		{
			const FDreamCityWalkEdge& Way = Edges()[Edge];
			FDreamCityPersonPlace Place;
			Place.Edge = Edge;
			Place.bForward = Way.End == Node;
			Place.Distance = Place.bForward ? Way.Length - Short : Short;
			Place.Side = Side * (Place.bForward ? 1.0 : -1.0);
			return Place;
		}

		/** A goal on Edge, at the far end from Node, as far along it as it reaches less a metre. */
		bool GoalOver(const FDreamCityAgentHandle& Person, const int32 Edge, const int32 Node)
		{
			const FDreamCityWalkEdge& Way = Edges()[Edge];
			return Crowd.SetGoal(Person, Edge, Way.Start == Node ? Way.Length - 100.0 : 100.0);
		}
	};

	/** A crossing of the grid, the walk node at one of its ends, and there a sidewalk to stand on before it and a walkway --
	 *  not the crossing -- going on from it. */
	bool KerbOf(const FScene& Scene, int32& OutCrossing, int32& OutNode, int32& OutSidewalk, int32& OutOn)
	{
		const TArray<FDreamCityWalkEdge>& Edges = Scene.Edges();
		for (int32 Crossing = 0; Crossing < Edges.Num(); ++Crossing)
		{
			if (Edges[Crossing].Kind != EDreamCityWalkwayKind::Crossing || Edges[Crossing].Length < 600.0)
			{
				continue;
			}
			for (const int32 Node : { Edges[Crossing].Start, Edges[Crossing].End })
			{
				int32 Sidewalk = INDEX_NONE;
				int32 On = INDEX_NONE;
				for (const int32 Edge : Scene.Walks->EdgesAt(Node))
				{
					if (Edge == Crossing)
					{
						continue;
					}
					if (Sidewalk == INDEX_NONE && Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Edge].Length > 1500.0)
					{
						Sidewalk = Edge;
					}
					else if (On == INDEX_NONE && (Edges[Edge].Kind == EDreamCityWalkwayKind::Corner || Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk))
					{
						On = Edge;
					}
				}
				if (Sidewalk != INDEX_NONE && On != INDEX_NONE)
				{
					OutCrossing = Crossing;
					OutNode = Node;
					OutSidewalk = Sidewalk;
					OutOn = On;
					return true;
				}
			}
		}
		return false;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdNewWayTest, "DreamCity.Crowd.Sim.ANewWayOnLetsGoOfBeingLetOverTheOldOne",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdNewWayTest::RunTest(const FString& Parameters)
	{
		const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
		FScene Scene(Layout);
		int32 Crossing = INDEX_NONE;
		int32 Node = INDEX_NONE;
		int32 Sidewalk = INDEX_NONE;
		int32 On = INDEX_NONE;
		if (!TestTrue(TEXT("a crossing's kerb with a sidewalk and a way on"), KerbOf(Scene, Crossing, Node, Sidewalk, On)))
		{
			return false;
		}
		// Coming up to the crossing, to go over it -- no traffic: let over as they come to it.
		const FDreamCityAgentHandle Person = Scene.Crowd.Add(Scene.Before(Sidewalk, Node, 500.0, 0.0));
		TestTrue(TEXT("going over it"), Scene.GoalOver(Person, Crossing, Node));
		const TArray<FDreamCityViewer> Viewers = Scene.ViewersAt(Scene.Crowd.LocationOf(Scene.Before(Sidewalk, Node, 500.0, 0.0)));
		bool bLetOver = false;
		for (int32 Round = 0; Round < 30 * 5 && !bLetOver; ++Round)
		{
			Scene.Crowd.Step(Step, Viewers, nullptr);
			const FDreamCityPerson* Now = Scene.Crowd.GetPeople().Find(Person);
			bLetOver = Now && Now->Place.Edge == Sidewalk && Now->bCleared && Now->NextEdge == Crossing;
		}
		if (!TestTrue(TEXT("let over it, still on the sidewalk"), bLetOver))
		{
			return false;
		}
		TestEqual(TEXT("what they are let over onto"), Scene.Crowd.ClearedOnto(*Scene.Crowd.GetPeople().Find(Person)), Crossing);
		// Told of a new way on, by another way from the same kerb: let over the crossing no more.
		TestTrue(TEXT("a new way on"), Scene.GoalOver(Person, On, Node));
		const FDreamCityPerson* Now = Scene.Crowd.GetPeople().Find(Person);
		TestTrue(TEXT("going on by it"), Now && Now->NextEdge == On);
		TestTrue(TEXT("let over nothing now"), Now && !Now->bCleared && Scene.Crowd.ClearedOnto(*Now) == INDEX_NONE);
		return true;
	}
}

#endif
