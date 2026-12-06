// Copyright DreamMoon. All Rights Reserved.

// Behaviours of the city's agents, as StateTrees built in code and compiled as the editor compiles them: rules a vehicle's
// behaviour sets turn it and drive it, with no run of its tree to ask; a rule that asks has the behaviour answer at once, and
// it goes on as it was; people told never to cross never step onto a road, at a crossing or away from one; a rule says how
// often people cross away from the crossings, over the crowd's own say; the same seed and players make the same traffic
// with behaviours drawing at random; an event sent to every vehicle has their behaviours stop them; trains' behaviours hear
// them come to stations, are asked at each how long to stand there, and hold them until they are late; a person takes a
// reaction step by step; people and vehicles sent somewhere come there; and what a behaviour of the city's may not do does
// not compile.

#include "DreamCityAgentNodes.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBehaviourChecks.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPerson.h"
#include "DreamCityLife.h"
#include "DreamCityPersonBehaviour.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrainBehaviour.h"
#include "DreamCityTrainsComponent.h"
#include "DreamCityVehicleBehaviour.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "StateTree.h"
#include "StateTreeCompiler.h"
#include "StateTreeCompilerLog.h"
#include "StateTreeEditorData.h"
#include "StateTreeEditorNode.h"
#include "StateTreeState.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBehaviourTests
{
	/** Text sources by file name. */
	class FTable final : public IDreamCityTextFiles
	{
	public:
		TMap<FString, FString> Texts;

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			const FString* Found = Texts.Find(File);
			if (Found)
			{
				OutText = *Found;
			}
			return Found != nullptr;
		}
	};

	/** Two streets north to south and two west to east through a city 400 m by 300 m, one of them one way: the traffic's
	 *  and the crowd's tests' grid. */
	const TCHAR* const GridText = TEXT(R"DCT(city Grid(Seed = 11)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        West  = line((-100m, -160m), (-100m, 160m), Class = Street);
        East  = line((100m, -160m), (100m, 160m), Class = Street);
        South = line((-210m, -60m), (210m, -60m), Class = Street);
        North = line((-210m, 60m), (210m, 60m), Class = Oneway);
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
        class Oneway { Width = 6m; Sidewalk = 2m; Lanes = (1, 0); Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	/** A raised line across a city, its stations 150 m apart. */
	const TCHAR* const RailText = TEXT(R"DCT(city Rail(Seed = 5)
{
    Boundary = rect(Size = (600m, 300m));

    network {
        Across = line((-310m, 0m), (310m, 0m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }

        transit {
            class Metro { Tracks = 2; Spacing = 4m; Width = 9m; Piers = 30m; Platform = 90m; PlatformWidth = 3.5m; Speed = 70; }
            Spur = line((-280m, -100m, 10m), (280m, -100m, 10m), Class = Metro, Level = 1);
            station West   { Line = Spur; At = 25%; }
            station Middle { Line = Spur; At = 50%; }
            station East   { Line = Spur; At = 75%; }
        }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	/** A town of homes, shops and offices round four streets, a share of its blocks parks, cars parked along them. */
	const TCHAR* const UsesText = TEXT(R"DCT(city Uses(Seed = 9)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        West  = line((-100m, -160m), (-100m, 160m), Class = Street);
        East  = line((100m, -160m), (100m, 160m), Class = Street);
        South = line((-210m, -60m), (210m, -60m), Class = Street);
        North = line((-210m, 60m), (210m, 60m), Class = Street);
        class Street { Width = 12m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; Parking = 2.5m; }
    }

    district Town {
        Fill    = none;
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Use     = { Home: 3, Shop: 1, Office: 1 };
        Reserve = { Park: 15% };
    }
}
)DCT");

	UDreamCityData* Bake(FAutomationTestBase& Test, const TCHAR* Text)
	{
		FTable Files;
		Files.Texts.Add(TEXT("Cities/City.dct"), Text);
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/City.dct"), Sources);
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}

	/** A behaviour of Schema's, its states made by Build under Root, compiled as the editor compiles it. Whether it compiled,
	 *  and what the compiler said. */
	struct FMade
	{
		TStrongObjectPtr<UStateTree> Tree;
		bool bCompiled = false;
		FString Said;
	};

	FMade Make(const TSubclassOf<UDreamCityAgentSchema> Schema, const TFunctionRef<void(UStateTreeEditorData&, UStateTreeState&)> Build)
	{
		FMade Made;
		UStateTree* Tree = NewObject<UStateTree>(GetTransientPackage(), NAME_None, RF_Transient);
		Made.Tree.Reset(Tree);
		UStateTreeEditorData* EditorData = NewObject<UStateTreeEditorData>(Tree);
		Tree->EditorData = EditorData;
		EditorData->Schema = NewObject<UStateTreeSchema>(EditorData, Schema.Get());
		EditorData->EditorSchema = NewObject<UDreamCityAgentEditorSchema>(EditorData);
		UStateTreeState& Root = EditorData->AddSubTree(TEXT("Root"));
		Build(*EditorData, Root);
		FStateTreeCompilerLog Log;
		FStateTreeCompiler Compiler(Log);
		Made.bCompiled = Compiler.Compile(*Tree);
		for (const TSharedRef<FTokenizedMessage>& Message : Log.ToTokenizedMessages())
		{
			Made.Said += Message->ToText().ToString() + TEXT("\n");
		}
		return Made;
	}

	/** A node of a struct known by its path, added to Nodes. */
	FStateTreeEditorNode& AddNode(UStateTreeState& State, TArray<FStateTreeEditorNode>& Nodes, const TCHAR* Path)
	{
		FStateTreeEditorNode& Node = Nodes.AddDefaulted_GetRef();
		Node.InitializeAs(&State, FindObject<UScriptStruct>(nullptr, Path));
		Node.ID = FGuid::NewGuid();
		return Node;
	}

	FDreamCityViewer ViewerAt(const FVector& Where)
	{
		FDreamCityViewer Viewer;
		Viewer.Location = Where;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Viewer;
	}

	/** A world with a traffic of the city's in it, its behaviour Behaviour, round a viewer above the middle of the city. */
	struct FTrafficWorld
	{
		UWorld* World = nullptr;
		UDreamCityTrafficComponent* Traffic = nullptr;

		FTrafficWorld(UDreamCityData& City, UStateTree* Behaviour)
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			AActor* Holder = World->SpawnActor<AActor>();
			Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
			Traffic->City = &City;
			Traffic->bActors = false;
			Traffic->MaxVehicles = 40;
			Traffic->Density = 30.0f;
			Traffic->SpawnRadius = 15000.0f;
			Traffic->MinSpawnDistance = 3000.0f;
			Traffic->DespawnRadius = 18000.0f;
			if (Behaviour)
			{
				Traffic->Behaviour.SetStateTree(Behaviour);
			}
			Traffic->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
			Holder->SetRootComponent(Traffic);
			Traffic->RegisterComponent();
		}

		~FTrafficWorld()
		{
			World->DestroyWorld(false);
		}

		void Run(const int32 Frames, const float Frame = 1.0f / 30.0f) const
		{
			for (int32 Each = 0; Each < Frames; ++Each)
			{
				Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
			}
		}
	};

	/** How many vehicles are on a lane with a way through the junction ahead that turns as Turn, and how many of them take it. */
	void CountTurning(const FDreamCityVehicleSim& Sim, const EDreamCityTurn Turn, int32& OutCould, int32& OutDo)
	{
		const FDreamCityLaneGraph& Graph = Sim.GetGraph();
		OutCould = 0;
		OutDo = 0;
		Sim.GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
		{
			if (!Graph.GetTrack(Vehicle.Place.Track).IsLane() || Vehicle.NextMovement == INDEX_NONE)
			{
				return;
			}
			const TConstArrayView<int32> Ways = Graph.NextOf(Vehicle.Place.Track);
			if (!Ways.ContainsByPredicate([&](const int32 Way) { return Graph.GetTrack(Way).Turn == Turn; }))
			{
				return;
			}
			++OutCould;
			OutDo += Graph.GetTrack(Vehicle.NextMovement).Turn == Turn ? 1 : 0;
		});
	}
}

namespace DreamCityBehaviourTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourRulesTest, "DreamCity.Behaviour.Traffic.RulesTurnAndDriveEveryVehicleWithNoRunToAsk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourRulesTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, GridText));
	const FMade Made = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddTask<FDreamCityTurnRuleTask>().GetInstanceData().Mode = EDreamCityTurnMode::Right;
		Root.AddTask<FDreamCityDriveTask>().GetInstanceData().SpeedFactor = 0.5f;
	});
	if (!TestTrue(FString::Printf(TEXT("the behaviour compiles: %s"), *Made.Said), Made.bCompiled))
	{
		return true;
	}
	const FTrafficWorld Run(*City, Made.Tree.Get());
	Run.Run(90);
	const FDreamCityVehicleSim* Sim = Run.Traffic->GetSim();
	if (!TestNotNull(TEXT("the traffic is made"), Sim) || !TestTrue(TEXT("with vehicles"), Run.Traffic->NumVehicles() > 10))
	{
		return true;
	}
	TestEqual(TEXT("every vehicle runs the behaviour"), Run.Traffic->GetBrains()->Num(), Run.Traffic->NumVehicles());
	int32 Could = 0;
	int32 Do = 0;
	CountTurning(*Sim, EDreamCityTurn::Right, Could, Do);
	TestTrue(TEXT("some vehicles come to a junction they can turn right at"), Could > 0);
	TestEqual(TEXT("and every one of them turns right"), Do, Could);
	int32 Halved = 0;
	Sim->GetVehicles().ForEach([&Halved](const int32, const FDreamCityVehicle& Vehicle) { Halved += Vehicle.Orders.SpeedFactor == 0.5 ? 1 : 0; });
	TestEqual(TEXT("every vehicle drives at half the speed it would"), Halved, Run.Traffic->NumVehicles());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourAskTest, "DreamCity.Behaviour.Traffic.ARuleThatAsksHasTheBehaviourAnswerAtOnce",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourAskTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, GridText));
	const FMade Made = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddTask<FDreamCityTurnRuleTask>().GetInstanceData().Mode = EDreamCityTurnMode::Ask;
		UStateTreeState& Idle = Root.AddChildState(TEXT("Idle"));
		Idle.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		UStateTreeState& Answer = Root.AddChildState(TEXT("Answer"));
		Answer.bHasRequiredEventToEnter = true;
		Answer.RequiredEventToEnter.Tag = DreamCity::Tags::DecideTurn;
		Answer.AddTask<FDreamCityAnswerTurnTask>().GetInstanceData().Turn = EDreamCityTurn::Left;
		Answer.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Idle);
		Root.AddTransition(EStateTreeTransitionTrigger::OnEvent, DreamCity::Tags::DecideTurn, EStateTreeTransitionType::GotoState, &Answer);
	});
	if (!TestTrue(FString::Printf(TEXT("the behaviour compiles: %s"), *Made.Said), Made.bCompiled))
	{
		return true;
	}
	const FTrafficWorld Run(*City, Made.Tree.Get());
	Run.Run(90);
	const FDreamCityVehicleSim* Sim = Run.Traffic->GetSim();
	if (!TestNotNull(TEXT("the traffic is made"), Sim))
	{
		return true;
	}
	int32 Could = 0;
	int32 Do = 0;
	CountTurning(*Sim, EDreamCityTurn::Left, Could, Do);
	TestTrue(TEXT("some vehicles come to a junction they can turn left at"), Could > 0);
	TestEqual(TEXT("and every one of them turns left, as its behaviour answered"), Do, Could);
	// Answered, each is back where it was: its rule still set, its question gone.
	int32 Ruled = 0;
	int32 Asking = 0;
	Run.Traffic->GetBrains()->ForEach([&](const FDreamCityBrain& Brain)
	{
		Ruled += Brain.Mind.FindRule<FDreamCityTurnRule>() ? 1 : 0;
		Asking += Brain.Mind.Question.IsValid() ? 1 : 0;
	});
	TestEqual(TEXT("every behaviour still sets its rule"), Ruled, Run.Traffic->GetBrains()->Num());
	TestEqual(TEXT("and none is left with a question"), Asking, 0);
	return true;
}
}

namespace DreamCityBehaviourTests
{
	/** Steps onto a road -- someone over it who was on a walkway that is not the frame before -- of the crowd of a city for
	 *  twenty seconds, each of them running Behaviour, where there is one: at crossings, and away from them. */
	struct FRoadSteps
	{
		int32 People = 0;
		int32 Crossings = 0;
		int32 Jaywalks = 0;
	};

	FRoadSteps CountRoadSteps(UDreamCityData* City, UStateTree* Behaviour, const float JaywalkShare = 0.1f)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		AActor* Holder = World->SpawnActor<AActor>();
		UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
		Crowd->City = City;
		Crowd->bActors = false;
		Crowd->MaxPeople = 120;
		Crowd->Density = 120.0f;
		Crowd->JaywalkShare = JaywalkShare;
		if (Behaviour)
		{
			Crowd->Behaviour.SetStateTree(Behaviour);
		}
		Crowd->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
		Holder->SetRootComponent(Crowd);
		Crowd->RegisterComponent();
		TMap<uint32, int32> Was;
		FRoadSteps Out;
		for (int32 Frame = 0; Frame < 600; ++Frame)
		{
			Crowd->TickComponent(1.0f / 30.0f, LEVELTICK_All, nullptr);
			const FDreamCityCrowdSim* Sim = Crowd->GetSim();
			if (!Sim)
			{
				continue;
			}
			const TArray<FDreamCityWalkEdge>& Edges = Sim->GetWalks().GetEdges();
			TMap<uint32, int32> Now;
			Sim->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				Now.Add(Person.Number, Person.Place.Edge);
				const int32* Before = Was.Find(Person.Number);
				if (!Before || Edges[*Before].Kind == Edges[Person.Place.Edge].Kind)
				{
					return;
				}
				Out.Crossings += Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Crossing ? 1 : 0;
				Out.Jaywalks += Edges[Person.Place.Edge].Kind == EDreamCityWalkwayKind::Jaywalk ? 1 : 0;
			});
			Was = MoveTemp(Now);
		}
		Out.People = Crowd->NumPeople();
		return Out;
	}
}

namespace DreamCityBehaviourTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourCrowdTest, "DreamCity.Behaviour.Crowd.PeopleToldNeverToCrossNeverStepOntoARoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourCrowdTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, GridText));
	const FMade Made = Make(UDreamCityPersonSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddTask<FDreamCityWayRuleTask>().GetInstanceData().Mode = EDreamCityWayMode::StayOnBlock;
		Root.AddTask<FDreamCityCrossRuleTask>().GetInstanceData().When = EDreamCityCrossWhen::Never;
	});
	if (!TestTrue(FString::Printf(TEXT("the behaviour compiles: %s"), *Made.Said), Made.bCompiled))
	{
		return true;
	}
	// The crowd crossing away from the crossings a good deal, to be sure they would.
	const FRoadSteps Free = CountRoadSteps(City.Get(), nullptr, 0.5f);
	TestTrue(FString::Printf(TEXT("people of their own cross the roads, at crossings and away from them: %d, %d"), Free.Crossings, Free.Jaywalks),
		Free.Crossings > 0 && Free.Jaywalks > 0);
	const FRoadSteps Told = CountRoadSteps(City.Get(), Made.Tree.Get(), 0.5f);
	TestTrue(TEXT("there are people walking"), Told.People > 20);
	TestEqual(TEXT("people told never to cross never step onto a road"), Told.Crossings + Told.Jaywalks, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourJaywalkTest, "DreamCity.Behaviour.Crowd.ARuleSaysHowOftenPeopleCrossAwayFromTheCrossings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourJaywalkTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, GridText));
	const auto Ruled = [](const float Share)
	{
		return Make(UDreamCityPersonSchema::StaticClass(), [Share](UStateTreeEditorData&, UStateTreeState& Root)
		{
			FDreamCityJaywalkRule& Rule = Root.AddTask<FDreamCityJaywalkRuleTask>().GetInstanceData();
			Rule.Share = Share;
			Rule.Gap = 1.0f;
		});
	};
	const FMade Always = Ruled(1.0f);
	const FMade Never = Ruled(0.0f);
	if (!TestTrue(FString::Printf(TEXT("the behaviours compile: %s %s"), *Always.Said, *Never.Said), Always.bCompiled && Never.bCompiled))
	{
		return true;
	}
	// The crowd's own say: now and then.
	const FRoadSteps Own = CountRoadSteps(City.Get(), nullptr);
	const FRoadSteps Often = CountRoadSteps(City.Get(), Always.Tree.Get());
	const FRoadSteps None = CountRoadSteps(City.Get(), Never.Tree.Get());
	TestTrue(FString::Printf(TEXT("there are people walking: %d"), None.People), None.People > 20);
	TestTrue(FString::Printf(TEXT("told to whenever they can, people cross away from the crossings more than of their own: %d against %d"), Often.Jaywalks, Own.Jaywalks),
		Often.Jaywalks > Own.Jaywalks);
	TestEqual(TEXT("told never to, nobody does"), None.Jaywalks, 0);
	TestTrue(FString::Printf(TEXT("and they cross at the crossings all the same: %d"), None.Crossings), None.Crossings > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourSameSeedTest, "DreamCity.Behaviour.Traffic.TheSameSeedMakesTheSameTrafficWithBehavioursDrawingAtRandom",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourSameSeedTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, GridText));
	// Now one way, now the other, at random, for a while drawn at random.
	const FMade Made = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		UStateTreeState& Left = Root.AddChildState(TEXT("Left"));
		Left.AddEnterCondition<FDreamCityChanceCondition>().GetInstanceData().P = 0.5f;
		Left.AddTask<FDreamCityTurnRuleTask>().GetInstanceData().Mode = EDreamCityTurnMode::Left;
		FDreamCityWaitInstanceData& LeftWait = Left.AddTask<FDreamCityWaitTask>().GetInstanceData();
		LeftWait.Duration = 2.0f;
		LeftWait.Deviation = 1.5f;
		Left.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Root);
		UStateTreeState& Right = Root.AddChildState(TEXT("Right"));
		Right.AddTask<FDreamCityTurnRuleTask>().GetInstanceData().Mode = EDreamCityTurnMode::Right;
		FDreamCityWaitInstanceData& RightWait = Right.AddTask<FDreamCityWaitTask>().GetInstanceData();
		RightWait.Duration = 2.0f;
		RightWait.Deviation = 1.5f;
		Right.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Root);
	});
	if (!TestTrue(FString::Printf(TEXT("the behaviour compiles: %s"), *Made.Said), Made.bCompiled))
	{
		return true;
	}
	const auto Digest = [&](UStateTree* Behaviour)
	{
		const FTrafficWorld Run(*City, Behaviour);
		Run.Run(450);
		return Run.Traffic->GetSim() ? Run.Traffic->GetSim()->Digest() : 0u;
	};
	const uint32 First = Digest(Made.Tree.Get());
	TestEqual(TEXT("the same seed and viewers make the same traffic"), Digest(Made.Tree.Get()), First);
	TestNotEqual(TEXT("and not the traffic that turns as it would of its own"), Digest(nullptr), First);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourSendTest, "DreamCity.Behaviour.Traffic.AnEventSentToEveryVehicleHasItsBehaviourStopIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourSendTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, GridText));
	const FMade Made = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		UStateTreeState& Drive = Root.AddChildState(TEXT("Drive"));
		Drive.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		UStateTreeState& Stop = Root.AddChildState(TEXT("Stop"));
		Stop.AddTask<FDreamCityHoldTask>();
		Stop.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		Root.AddTransition(EStateTreeTransitionTrigger::OnEvent, DreamCity::Tags::VehicleHonk, EStateTreeTransitionType::GotoState, &Stop);
	});
	if (!TestTrue(FString::Printf(TEXT("the behaviour compiles: %s"), *Made.Said), Made.bCompiled))
	{
		return true;
	}
	const FTrafficWorld Run(*City, Made.Tree.Get());
	Run.Run(60);
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Run.Traffic);
	const FDreamCityVehicleSim* Sim = Run.Traffic->GetSim();
	if (!TestNotNull(TEXT("the world has its city agents"), Agents) || !TestNotNull(TEXT("and the traffic is made"), Sim))
	{
		return true;
	}
	TSet<uint32> Sent;
	Sim->GetVehicles().ForEach([&Sent](const int32, const FDreamCityVehicle& Vehicle) { Sent.Add(Vehicle.Number); });
	TestTrue(TEXT("none is stopped before it is told"), Sim->GetVehicles().Num() > 0);
	Agents->SendToAll(City.Get(), { EDreamCityAgentKind::Vehicle }, DreamCity::Tags::VehicleHonk, FInstancedStruct());
	Run.Run(2);
	int32 Held = 0;
	int32 There = 0;
	Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle)
	{
		if (Sent.Contains(Vehicle.Number))
		{
			++There;
			Held += Vehicle.Orders.bHold ? 1 : 0;
		}
	});
	TestTrue(TEXT("the vehicles sent to are there"), There > 0);
	TestEqual(TEXT("and every one of them is told to stop"), Held, There);
	Run.Run(300);
	int32 Moving = 0;
	Sim->GetVehicles().ForEach([&](const int32, const FDreamCityVehicle& Vehicle) { Moving += Sent.Contains(Vehicle.Number) && Vehicle.Speed > 10.0 ? 1 : 0; });
	TestEqual(TEXT("ten seconds on, none of them moves"), Moving, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourTrainsTest, "DreamCity.Behaviour.Trains.ATrainsBehaviourHearsItComeToAStation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourTrainsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, RailText));
	if (!TestTrue(TEXT("the city has its line"), City->Transit.Lines.Num() == 1))
	{
		return true;
	}
	// Told as it hears it: the event every one of the city's is under, with no actor.
	const FMade Made = Make(UDreamCityTrainSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		UStateTreeState& Idle = Root.AddChildState(TEXT("Idle"));
		Idle.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		UStateTreeState& Heard = Root.AddChildState(TEXT("Heard"));
		Heard.AddTask<FDreamCityTellTask>().GetInstanceData().Tag = DreamCity::Tags::Event;
		Heard.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		Root.AddTransition(EStateTreeTransitionTrigger::OnEvent, DreamCity::Tags::TrainArrived, EStateTreeTransitionType::GotoState, &Heard);
	});
	if (!TestTrue(FString::Printf(TEXT("the behaviour compiles: %s"), *Made.Said), Made.bCompiled))
	{
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder);
	Trains->City = City.Get();
	Trains->bActors = false;
	Trains->Headway = 30.0f;
	Trains->Dwell = 5.0f;
	Trains->Behaviour.SetStateTree(Made.Tree.Get());
	Trains->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
	Holder->SetRootComponent(Trains);
	Trains->RegisterComponent();
	for (int32 Frame = 0; Frame < 900; ++Frame)
	{
		Trains->TickComponent(0.1f, LEVELTICK_All, nullptr);
	}
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Trains);
	if (!TestNotNull(TEXT("the world has its city agents"), Agents))
	{
		return true;
	}
	TestTrue(TEXT("every train runs the behaviour"), Trains->GetBrains()->Num() == Trains->NumTrains() && Trains->NumTrains() > 0);
	int32 Told = 0;
	for (const FDreamCityAgentEvent& Event : Agents->GetRecentEvents())
	{
		Told += Event.Tag == DreamCity::Tags::Event ? 1 : 0;
	}
	TestTrue(TEXT("a train's behaviour told the city it heard it come to a station"), Told > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourTrainStopsTest, "DreamCity.Behaviour.Trains.ATrainsBehaviourSaysHowLongItStandsAndHoldsItUntilItIsLate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourTrainStopsTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, RailText));
	// The trains of the city run 90 s with Behaviour; then Check has them.
	const auto RunWith = [&](UStateTree* Behaviour, const TFunctionRef<void(const UDreamCityTrainsComponent&)> Check)
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		AActor* Holder = World->SpawnActor<AActor>();
		UDreamCityTrainsComponent* Trains = NewObject<UDreamCityTrainsComponent>(Holder);
		Trains->City = City.Get();
		Trains->bActors = false;
		Trains->Headway = 30.0f;
		Trains->Dwell = 5.0f;
		Trains->Behaviour.SetStateTree(Behaviour);
		Trains->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
		Holder->SetRootComponent(Trains);
		Trains->RegisterComponent();
		for (int32 Frame = 0; Frame < 900; ++Frame)
		{
			Trains->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
		TestTrue(TEXT("every train runs the behaviour"), Trains->GetBrains()->Num() == Trains->NumTrains() && Trains->NumTrains() > 0);
		Check(*Trains);
	};

	// Asked at every station, it answers: 7 s longer than the timetable says.
	const FMade Asking = Make(UDreamCityTrainSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddTask<FDreamCityStopRuleTask>().GetInstanceData().Mode = EDreamCityStopMode::Ask;
		UStateTreeState& Idle = Root.AddChildState(TEXT("Idle"));
		Idle.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		UStateTreeState& Answer = Root.AddChildState(TEXT("Answer"));
		Answer.bHasRequiredEventToEnter = true;
		Answer.RequiredEventToEnter.Tag = DreamCity::Tags::DecideStop;
		Answer.AddTask<FDreamCityAnswerStopTask>().GetInstanceData().ExtraDwell = 7.0f;
		Answer.AddTransition(EStateTreeTransitionTrigger::OnStateCompleted, EStateTreeTransitionType::GotoState, &Idle);
		Root.AddTransition(EStateTreeTransitionTrigger::OnEvent, DreamCity::Tags::DecideStop, EStateTreeTransitionType::GotoState, &Answer);
	});
	if (!TestTrue(FString::Printf(TEXT("the asking behaviour compiles: %s"), *Asking.Said), Asking.bCompiled))
	{
		return true;
	}
	RunWith(Asking.Tree.Get(), [this](const UDreamCityTrainsComponent& Trains)
	{
		int32 Late = 0;
		int32 Left = 0;
		for (int32 Number = 0; Number < Trains.NumTrains(); ++Number)
		{
			Late += Trains.GetDelay(Number) >= 7.0 - 0.1 ? 1 : 0;
		}
		Trains.GetBrains()->ForEach([&Left](const FDreamCityBrain& Brain) { Left += Brain.Mind.Question.IsValid() ? 1 : 0; });
		TestEqual(TEXT("every train has stood 7 s longer at a station, as its behaviour answered"), Late, Trains.NumTrains());
		TestEqual(TEXT("and none is left with a question"), Left, 0);
	});

	// Held at the station it comes to until it is 12 s late; then it goes on.
	const FMade Holding = Make(UDreamCityTrainSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		UStateTreeState& Held = Root.AddChildState(TEXT("Held"));
		Held.AddTask<FDreamCityTrainHoldTask>();
		Held.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		UStateTreeState& Going = Root.AddChildState(TEXT("Going"));
		Going.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		FStateTreeTransition& Late = Held.AddTransition(EStateTreeTransitionTrigger::OnTick, EStateTreeTransitionType::GotoState, &Going);
		Late.AddConditionWithOuter<FDreamCityDelayAboveCondition>(&Held).GetInstanceData().Seconds = 12.0f;
	});
	if (!TestTrue(FString::Printf(TEXT("the holding behaviour compiles: %s"), *Holding.Said), Holding.bCompiled))
	{
		return true;
	}
	RunWith(Holding.Tree.Get(), [this](const UDreamCityTrainsComponent& Trains)
	{
		int32 Late = 0;
		int32 Held = 0;
		for (int32 Number = 0; Number < Trains.NumTrains(); ++Number)
		{
			Late += Trains.GetDelay(Number) >= 12.0 ? 1 : 0;
			Held += Trains.GetRuns()[Number].Orders.bHold ? 1 : 0;
		}
		TestEqual(TEXT("every train is held until it is 12 s late"), Late, Trains.NumTrains());
		TestEqual(TEXT("and then goes on"), Held, 0);
	});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourGoToTest, "DreamCity.Behaviour.Places.PeopleAndVehiclesSentSomewhereComeThere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourGoToTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, UsesText));
	// Sent to a park, then waiting there; sent to a shop, then driving on.
	const FMade Walking = Make(UDreamCityPersonSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		UStateTreeState& Going = Root.AddChildState(TEXT("Going"));
		Going.AddTask<FDreamCityGoToTask>().GetInstanceData().Goal = TEXT("Park");
		UStateTreeState& There = Root.AddChildState(TEXT("There"));
		There.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		Going.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &There);
		Going.AddTransition(EStateTreeTransitionTrigger::OnStateFailed, EStateTreeTransitionType::GotoState, &There);
	});
	const FMade Driving = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		UStateTreeState& Going = Root.AddChildState(TEXT("Going"));
		Going.AddTask<FDreamCityDriveToTask>().GetInstanceData().Goal = TEXT("Shop");
		UStateTreeState& There = Root.AddChildState(TEXT("There"));
		There.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		Going.AddTransition(EStateTreeTransitionTrigger::OnStateSucceeded, EStateTreeTransitionType::GotoState, &There);
		Going.AddTransition(EStateTreeTransitionTrigger::OnStateFailed, EStateTreeTransitionType::GotoState, &There);
	});
	if (!TestTrue(FString::Printf(TEXT("the behaviours compile: %s%s"), *Walking.Said, *Driving.Said), Walking.bCompiled && Driving.bCompiled))
	{
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Holder = World->SpawnActor<AActor>();
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
	Traffic->City = City.Get();
	Traffic->bActors = false;
	Traffic->MaxVehicles = 20;
	Traffic->Behaviour.SetStateTree(Driving.Tree.Get());
	Traffic->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = City.Get();
	Crowd->bActors = false;
	Crowd->MaxPeople = 60;
	Crowd->Behaviour.SetStateTree(Walking.Tree.Get());
	Crowd->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
	Holder->SetRootComponent(Traffic);
	Traffic->RegisterComponent();
	Crowd->RegisterComponent();
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Crowd);
	if (!TestNotNull(TEXT("the world has its city agents"), Agents))
	{
		return true;
	}
	int32 Came = 0;
	int32 Drove = 0;
	const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&Came, &Drove](const FDreamCityAgentEvent& Event)
	{
		Came += Event.Tag == DreamCity::Tags::PersonArrived ? 1 : 0;
		Drove += Event.Tag == DreamCity::Tags::VehicleArrived ? 1 : 0;
	});
	ON_SCOPE_EXIT { Agents->OnAgentEvent.Remove(Hearing); };
	for (int32 Frame = 0; Frame < 2400; ++Frame)
	{
		Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
		Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
	}
	int32 Waiting = 0;
	Crowd->GetBrains()->ForEach([&Waiting](const FDreamCityBrain& Brain) { Waiting += Brain.Mind.Arrivals > 0 ? 1 : 0; });
	TestTrue(FString::Printf(TEXT("people sent to a park come there, and their behaviours see them come: %d told, %d seen"), Came, Waiting), Came > 0 && Waiting > 0);
	TestTrue(FString::Printf(TEXT("vehicles sent to a shop come there: %d"), Drove), Drove > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourFollowRoutineTest, "DreamCity.Behaviour.Places.SomeoneFollowingTheirRoutineGoesWhereItHasThemNotWhereTheirBehaviourSends",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourFollowRoutineTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(Bake(*this, UsesText));
	// The city's people all out to the shops all day (Life.md, Routines): its only routine, none of the library's.
	FDreamCityLife& Life = City->Life;
	Life.Routines.Reset();
	FDreamCityRoutine& Routine = Life.Routines.AddDefaulted_GetRef();
	Routine.Name = TEXT("Shopper");
	Routine.Share = 1.0f;
	FDreamCityRoutineStep& Step = Routine.Day.AddDefaulted_GetRef();
	Step.Activity = EDreamCityActivity::Errand;
	Step.From = 0.0f;
	Step.To = 24.0f;
	Step.Goals.Add(TEXT("Shop"));
	// Sent to a park by their behaviour; and the same, following their routine as they go.
	const auto Tree = [](const bool bFollow)
	{
		return Make(UDreamCityPersonSchema::StaticClass(), [bFollow](UStateTreeEditorData&, UStateTreeState& Root)
		{
			UStateTreeState& Going = Root.AddChildState(TEXT("Going"));
			Going.AddTask<FDreamCityGoToTask>().GetInstanceData().Goal = TEXT("Park");
			if (bFollow)
			{
				Going.AddTask<FDreamCityFollowRoutineTask>();
			}
		});
	};
	const FMade ToPark = Tree(false);
	const FMade Following = Tree(true);
	if (!TestTrue(FString::Printf(TEXT("the behaviours compile: %s%s"), *ToPark.Said, *Following.Said), ToPark.bCompiled && Following.bCompiled))
	{
		return true;
	}
	struct FCount
	{
		int32 ToPark = 0;
		int32 ToShop = 0;
		int32 People = 0;
	};
	const auto Run = [&City](const UStateTree* Behaviour)
	{
		FCount Out;
		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
		ON_SCOPE_EXIT { World->DestroyWorld(false); };
		AActor* Holder = World->SpawnActor<AActor>();
		UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
		Crowd->City = City.Get();
		Crowd->bActors = false;
		Crowd->MaxPeople = 60;
		Crowd->Behaviour.SetStateTree(const_cast<UStateTree*>(Behaviour));
		Crowd->SetViewers({ ViewerAt(FVector(0.0, 0.0, 1000.0)) });
		Holder->SetRootComponent(Crowd);
		Crowd->RegisterComponent();
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Crowd);
		if (!Agents)
		{
			return Out;
		}
		for (int32 Frame = 0; Frame < 600; ++Frame)
		{
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
		// Where each is on their way to: a park's way in, a shop's.
		const FDreamCityPlaces* Places = Crowd->GetPlaces();
		if (!Places)
		{
			return Out;
		}
		const auto Bound = [Places](const FName Goal, const FDreamCityPerson& Person)
		{
			for (const int32 Place : Places->OfGoal(Goal))
			{
				const FDreamCityPlace& At = Places->GetPlaces()[Place];
				if (At.WalkEdge == Person.GoalEdge && FMath::Abs(At.WalkDistance - Person.GoalDistance) < 1.0)
				{
					return true;
				}
			}
			return false;
		};
		Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			if (Person.GoalEdge != INDEX_NONE)
			{
				Out.ToPark += Bound(TEXT("Park"), Person) ? 1 : 0;
				Out.ToShop += Bound(TEXT("Shop"), Person) ? 1 : 0;
			}
		});
		Out.People = Crowd->NumPeople();
		return Out;
	};
	const FCount Parked = Run(ToPark.Tree.Get());
	TestTrue(FString::Printf(TEXT("sent to a park by their behaviour, on their way there: %d of %d (%d to a shop)"), Parked.ToPark, Parked.People, Parked.ToShop), Parked.People > 20 && Parked.ToPark > Parked.People / 2 && Parked.ToShop == 0);
	const FCount Followed = Run(Following.Tree.Get());
	TestTrue(FString::Printf(TEXT("following their routine, on their way to the shops: %d of %d"), Followed.ToShop, Followed.People), Followed.People > 20 && Followed.ToShop > Followed.People / 2);
	TestEqual(TEXT("and none to the park their behaviour sends them to"), Followed.ToPark, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourReactionTest, "DreamCity.Behaviour.Crowd.APersonTakesAReactionStepByStep",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourReactionTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityPerson* Person = World->SpawnActor<ADreamCityPerson>();
	if (!TestNotNull(TEXT("a person"), Person))
	{
		return true;
	}
	Person->SetCrowdMode(EDreamCityPersonMode::Walking);
	const auto For = [Person](const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 0.1)
		{
			Person->Tick(0.1f);
		}
	};
	FDreamCityReaction Hold;
	Hold.Duration = 0.5f;
	TestTrue(TEXT("held, for a behaviour to say"), Person->React(Hold) && Person->IsReacting() && Person->GetState() == EDreamCityPersonState::Held);
	For(0.7);
	TestFalse(TEXT("and on their own again when nothing more is said"), Person->IsReacting());

	FDreamCityReaction Fall;
	Fall.Step = EDreamCityReaction::Fall;
	Fall.Velocity = FVector(600.0, 0.0, 0.0);
	Fall.Duration = 1.0f;
	TestTrue(TEXT("knocked down"), Person->React(Fall) && Person->GetState() == EDreamCityPersonState::Down);
	FDreamCityReaction Up;
	Up.Step = EDreamCityReaction::GetUp;
	For(0.3);
	TestTrue(TEXT("lying still"), Person->IsReacting());
	Person->React(Up);
	For(0.3);
	TestFalse(TEXT("up when told, before the lie was over"), Person->IsReacting());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourChecksTest, "DreamCity.Behaviour.Checks.WhatABehaviourOfTheCitysMayNotDoDoesNotCompile",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourChecksTest::RunTest(const FString& Parameters)
{
	const auto Codes = [](const FMade& Made)
	{
		TArray<FString> Out;
		const UStateTreeEditorData* EditorData = Cast<UStateTreeEditorData>(Made.Tree->EditorData);
		for (const DreamCityEditor::FBehaviourProblem& Problem : DreamCityEditor::CheckBehaviour(*EditorData))
		{
			Out.Add(Problem.Code);
		}
		return Out;
	};

	const FMade Fine = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddEnterCondition<FDreamCityChanceCondition>();
		Root.AddTask<FDreamCityTurnRuleTask>();
		UStateTreeState& Near = Root.AddChildState(TEXT("Near"));
		Near.AddEnterCondition<FDreamCityTierCondition>();
		Near.AddTask<FDreamCityHonkTask>();
	});
	TestTrue(FString::Printf(TEXT("a behaviour that keeps to what it may compiles: %s"), *Fine.Said), Fine.bCompiled);
	TestEqual(TEXT("and has nothing wrong with it"), Codes(Fine).Num(), 0);

	const FMade Random = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		AddNode(Root, Root.EnterConditions, TEXT("/Script/StateTreeModule.StateTreeRandomCondition"));
		Root.AddTask<FDreamCityTurnRuleTask>();
	});
	TestFalse(TEXT("the engine's Random condition does not compile"), Random.bCompiled);
	TestTrue(TEXT("as DCT0001"), Codes(Random).Contains(TEXT("DCT0001")) && Random.Said.Contains(TEXT("DCT0001")));

	const FMade Foreign = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddTask<FDreamCityWayRuleTask>();
	});
	TestFalse(TEXT("a person's task in a vehicle's behaviour does not compile"), Foreign.bCompiled);
	TestTrue(TEXT("as DCT0001"), Codes(Foreign).Contains(TEXT("DCT0001")));

	const FMade Delay = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		FStateTreeEditorNode& Node = AddNode(Root, Root.Tasks, TEXT("/Script/StateTreeModule.StateTreeDelayTask"));
		if (const FFloatProperty* Deviation = CastField<FFloatProperty>(Node.Instance.GetScriptStruct()->FindPropertyByName(TEXT("RandomDeviation"))))
		{
			Deviation->SetPropertyValue_InContainer(Node.Instance.GetMutableMemory(), 1.0f);
		}
	});
	TestFalse(TEXT("a Delay with a random deviation does not compile"), Delay.bCompiled);
	TestTrue(TEXT("as DCT0002"), Codes(Delay).Contains(TEXT("DCT0002")));

	const FMade Waiting = Make(UDreamCityPersonSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddTask<FDreamCityCrossRuleTask>().GetInstanceData().When = EDreamCityCrossWhen::Ask;
		UStateTreeState& Idle = Root.AddChildState(TEXT("Idle"));
		Idle.AddTask<FDreamCityWaitTask>().GetInstanceData().bForever = true;
		UStateTreeState& Answer = Root.AddChildState(TEXT("Answer"));
		Answer.bHasRequiredEventToEnter = true;
		Answer.RequiredEventToEnter.Tag = DreamCity::Tags::DecideCross;
		UStateTreeState& Slow = Answer.AddChildState(TEXT("Slow"));
		Slow.AddTask<FDreamCityWaitTask>();
		Slow.AddTask<FDreamCityAnswerCrossTask>();
	});
	TestFalse(TEXT("a task that waits under a state that answers a question does not compile"), Waiting.bCompiled);
	TestTrue(TEXT("as DCT0003"), Codes(Waiting).Contains(TEXT("DCT0003")));

	const FMade Far = Make(UDreamCityVehicleSchema::StaticClass(), [](UStateTreeEditorData&, UStateTreeState& Root)
	{
		Root.AddTask<FDreamCityHonkTask>();
	});
	TestTrue(TEXT("a task that needs the actor where there may be none still compiles"), Far.bCompiled);
	TestTrue(TEXT("with a warning, DCT0004"), Codes(Far).Contains(TEXT("DCT0004")));
	return true;
}
}

#endif
