// Copyright DreamMoon. All Rights Reserved.

// Where people's ways meet, as they are laid out by hand: someone let over a crossing and then told of a new way on is let
// over it no more, nor keeps the traffic off it; someone beside another on their walkway never steps sideways into them;
// two coming off a crossing at a kerb where someone stands waiting, with another stuck behind them going on round the
// corner, come off first -- not all four waiting on each other for good; and nobody is let over a crossing with its far
// kerb full.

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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdBesideTest, "DreamCity.Crowd.Sim.SomeoneBesideAnotherNeverStepsSidewaysIntoThem",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdBesideTest::RunTest(const FString& Parameters)
	{
		const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
		FScene Scene(Layout);
		const TArray<FDreamCityWalkEdge>& Edges = Scene.Edges();
		// The widest of the long sidewalks: room across it for two side by side.
		int32 Sidewalk = INDEX_NONE;
		for (int32 Edge = 0; Edge < Edges.Num(); ++Edge)
		{
			if (Edges[Edge].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Edge].Length > 6000.0 && (Sidewalk == INDEX_NONE || Edges[Edge].Width > Edges[Sidewalk].Width))
			{
				Sidewalk = Edge;
			}
		}
		if (!TestTrue(TEXT("a long sidewalk"), Sidewalk != INDEX_NONE))
		{
			return false;
		}
		// One walking along it on the line the other keeps to; the other beside them, 35 cm in from that line -- nearer than the
		// room both take -- going the same way at the same pace. Kept to their line, they would step into them.
		FDreamCityPersonPlace Start;
		Start.Edge = Sidewalk;
		Start.Distance = 1000.0;
		Start.bForward = true;
		const FDreamCityAgentHandle Stepper = Scene.Crowd.Add(Start);
		const FDreamCityPerson* Placed = Scene.Crowd.GetPeople().Find(Stepper);
		if (!TestNotNull(TEXT("the one who keeps a line"), Placed))
		{
			return false;
		}
		const double Radius = Scene.Crowd.GetKinds()[Placed->Kind].Radius;
		const double Room = Edges[Sidewalk].Width * 0.5 - Radius;
		const double Line = (Scene.Crowd.GetSettings().bKeepRight ? 1.0 : -1.0) * Placed->Keep * Room;
		const double In = Line > 0.0 ? -35.0 : 35.0;
		FDreamCityPersonPlace Beside = Start;
		Beside.Side = Line;
		const FDreamCityAgentHandle Other = Scene.Crowd.Add(Beside);
		Start.Side = Line + In;
		Scene.Crowd.SetPlace(Stepper, Start, 0.0);
		for (const FDreamCityAgentHandle& Each : { Stepper, Other })
		{
			Scene.Crowd.SetGoal(Each, Sidewalk, Edges[Sidewalk].Length - 200.0);
		}
		FDreamCityPersonOrders Same;
		Same.PaceFactor = 1.0;
		Scene.Crowd.SetOrders(Stepper, Same);
		Scene.Crowd.SetOrders(Other, Same);
		const TArray<FDreamCityViewer> Viewers = Scene.ViewersAt(Scene.Crowd.LocationOf(Start));
		const double Both = Radius + Scene.Crowd.GetKinds()[Scene.Crowd.GetPeople().Find(Other)->Kind].Radius;
		const double Was = FVector::Dist2D(Scene.Crowd.LocationOf(Start), Scene.Crowd.LocationOf(Beside));
		double Closest = Was;
		for (int32 Round = 0; Round < 30 * 4; ++Round)
		{
			Scene.Crowd.Step(Step, Viewers, nullptr);
			const FDreamCityPerson* A = Scene.Crowd.GetPeople().Find(Stepper);
			const FDreamCityPerson* B = Scene.Crowd.GetPeople().Find(Other);
			if (!A || !B || A->Place.Edge != Sidewalk || B->Place.Edge != Sidewalk)
			{
				break;
			}
			// Beside each other still -- not one gone ahead by the room both take.
			if (FMath::Abs(A->Place.Distance - B->Place.Distance) < Both)
			{
				Closest = FMath::Min(Closest, FVector::Dist2D(Scene.Crowd.LocationOf(A->Place), Scene.Crowd.LocationOf(B->Place)));
			}
		}
		TestTrue(FString::Printf(TEXT("never nearer than they were beside them: %.1f cm at the closest, %.1f at first"), Closest, Was), Closest >= Was - 1.0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdOffFirstTest, "DreamCity.Crowd.Sim.ThoseOnACrossingComeOffPastThoseStuckAtItsKerb",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdOffFirstTest::RunTest(const FString& Parameters)
	{
		// As a busy crowd and traffic once had it: two on a crossing near its kerb, going on round the corner there; at the kerb
		// someone standing who waits; behind them, in their line, nearer the corner than those on the crossing, someone going
		// on round it too. Those on the crossing once waited for the one nearer the corner, who waited behind the one who stood,
		// who waited for those on the crossing to come off -- for good, the crossing taken.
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
		const FDreamCityAgentHandle Waits = Scene.Crowd.Add(Scene.Before(Sidewalk, Node, 30.0, -49.0));
		const FDreamCityAgentHandle Stuck = Scene.Crowd.Add(Scene.Before(Sidewalk, Node, 120.0, -21.0));
		const FDreamCityAgentHandle Near = Scene.Crowd.Add(Scene.Before(Crossing, Node, 134.0, -110.0 + 60.0));
		const FDreamCityAgentHandle Far = Scene.Crowd.Add(Scene.Before(Crossing, Node, 224.0, -110.0 + 60.0));
		FDreamCityPersonOrders Stand;
		Stand.bStand = true;
		Scene.Crowd.SetOrders(Waits, Stand);
		for (const FDreamCityAgentHandle& Each : { Stuck, Near, Far })
		{
			Scene.GoalOver(Each, On, Node);
		}
		const TArray<FDreamCityViewer> Viewers = Scene.ViewersAt(Scene.Walks->GetNodes()[Node]);
		double Off = -1.0;
		for (int32 Round = 0; Round < 30 * 15 && Off < 0.0; ++Round)
		{
			Scene.Crowd.Step(Step, Viewers, nullptr);
			const FDreamCityPerson* A = Scene.Crowd.GetPeople().Find(Near);
			const FDreamCityPerson* B = Scene.Crowd.GetPeople().Find(Far);
			if (A && B && A->Place.Edge != Crossing && B->Place.Edge != Crossing)
			{
				Off = (Round + 1) * Step;
			}
		}
		TestTrue(FString::Printf(TEXT("both off the crossing past them, in %.1f s"), Off), Off >= 0.0 && Off < 15.0);
		const FDreamCityPerson* Stood = Scene.Crowd.GetPeople().Find(Waits);
		TestTrue(TEXT("the one who stands there still"), Stood && Stood->Place.Edge == Sidewalk);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdRoomOffTest, "DreamCity.Crowd.Sim.NobodyIsLetOverACrossingWithoutRoomToStepOffItAtTheFarSide",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdRoomOffTest::RunTest(const FString& Parameters)
	{
		const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
		FScene Scene(Layout);
		const TArray<FDreamCityWalkEdge>& Edges = Scene.Edges();
		int32 Crossing = INDEX_NONE;
		int32 Node = INDEX_NONE;
		int32 Sidewalk = INDEX_NONE;
		int32 On = INDEX_NONE;
		if (!TestTrue(TEXT("a crossing's kerb with a sidewalk and a way on"), KerbOf(Scene, Crossing, Node, Sidewalk, On)))
		{
			return false;
		}
		// The far kerb full: on each walkway there off the road, as many standing abreast near it as it has room for, going
		// away from it -- no one waiting to cross back.
		const int32 Far = Scene.Walks->OtherEnd(Crossing, Node);
		TArray<FDreamCityAgentHandle> Standing;
		FDreamCityPersonOrders Stand;
		Stand.bStand = true;
		for (const int32 Edge : Scene.Walks->EdgesAt(Far))
		{
			const FDreamCityWalkEdge& Way = Edges[Edge];
			if (Edge == Crossing || Way.Kind == EDreamCityWalkwayKind::Crossing || Way.Kind == EDreamCityWalkwayKind::Jaywalk)
			{
				continue;
			}
			const int32 Abreast = FMath::Max(FMath::FloorToInt32(Way.Width / 60.0), 1);
			for (int32 Index = 0; Index < Abreast; ++Index)
			{
				FDreamCityPersonPlace Place;
				Place.Edge = Edge;
				Place.bForward = Way.Start == Far;
				Place.Distance = Place.bForward ? 60.0 : Way.Length - 60.0;
				Place.Side = (Index - (Abreast - 1) * 0.5) * 60.0;
				Standing.Add(Scene.Crowd.Add(Place));
				Scene.Crowd.SetOrders(Standing.Last(), Stand);
			}
		}
		// Someone coming up to the near kerb to go over: no traffic, nothing else to keep them.
		const FDreamCityAgentHandle Person = Scene.Crowd.Add(Scene.Before(Sidewalk, Node, 500.0, 0.0));
		TestTrue(TEXT("going over it"), Scene.GoalOver(Person, Crossing, Node));
		const TArray<FDreamCityViewer> Viewers = Scene.ViewersAt(Scene.Walks->GetNodes()[Node]);
		for (int32 Round = 0; Round < 30 * 8; ++Round)
		{
			Scene.Crowd.Step(Step, Viewers, nullptr);
		}
		const FDreamCityPerson* Kept = Scene.Crowd.GetPeople().Find(Person);
		TestTrue(TEXT("kept at the near kerb while the far one is full"), Kept && Kept->Place.Edge == Sidewalk && !Kept->bCleared);
		// The far kerb cleared: let over, and over.
		for (const FDreamCityAgentHandle& Each : Standing)
		{
			Scene.Crowd.Remove(Each);
		}
		bool bOver = false;
		for (int32 Round = 0; Round < 30 * 5 && !bOver; ++Round)
		{
			Scene.Crowd.Step(Step, Viewers, nullptr);
			const FDreamCityPerson* Now = Scene.Crowd.GetPeople().Find(Person);
			bOver = Now && Now->Place.Edge == Crossing;
		}
		TestTrue(TEXT("and over once there is room"), bOver);
		return true;
	}
}

#endif
