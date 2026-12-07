// Copyright DreamMoon. All Rights Reserved.

// People out of the active areas (Agents.md, Active areas): none is an actor, none takes a stimulus, and their behaviours run
// as many times less often again as they walk; with the areas cleared, all as before.

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBehaviour.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityPerson.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "StateTree.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrowdOutsideTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** Where the viewer stands: by the grid's south street, halfway between the two north-south ones, 5 m up. */
	const FVector Standing(0.0, -6000.0, 500.0);

	/** An active area far from anyone: everyone out of it. */
	const FVector Away(100000.0, 100000.0, 0.0);

	/** The grid's people round a viewer by its south street, its agents', ticked by hand. */
	struct FStreets
	{
		DreamCityTests::FPhysicsWorld World;
		AActor* Holder = nullptr;
		UDreamCityCrowdComponent* Crowd = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;

		FStreets(UDreamCityData& City, const bool bActors, const TFunctionRef<void(UDreamCityCrowdComponent&)> Setup)
		{
			FDreamCityViewer Viewer;
			Viewer.Location = Standing;
			Viewer.Forward = FVector::ForwardVector;
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
			Holder = World.Get().SpawnActor<AActor>();
			Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
			Crowd->City = &City;
			Crowd->bActors = bActors;
			Crowd->MaxPeople = 120;
			Crowd->Density = 120.0f;
			Crowd->SpawnRadius = 15000.0f;
			Crowd->MinSpawnDistance = 3000.0f;
			Crowd->DespawnRadius = 18000.0f;
			Crowd->ActorRadius = 3000.0f;
			Crowd->MaxActors = 15;
			Crowd->SetViewers({ Viewer });
			Setup(*Crowd);
			Holder->SetRootComponent(Crowd);
			Crowd->RegisterComponent();
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
		}

		/** Frames of the world's: its agents, the crowd, the people's actors shown. */
		void Tick(const int32 Frames)
		{
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				if (Agents)
				{
					Agents->Tick(Frame);
				}
				Crowd->TickComponent(Frame, LEVELTICK_All, nullptr);
				for (TActorIterator<ADreamCityPerson> It(&World.Get()); It; ++It)
				{
					if (!It->IsHidden())
					{
						It->Tick(Frame);
					}
				}
			}
		}

		int32 Actors() const
		{
			return Crowd->NumActors(EDreamCityPersonMode::Walking) + Crowd->NumActors(EDreamCityPersonMode::Reacting);
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdOutsideActorsTest, "DreamCity.Crowd.Outside.NoneOutOfTheActiveAreasIsAnActor",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdOutsideActorsTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
		FStreets Streets(*City, /*bActors*/ true, [](UDreamCityCrowdComponent&) {});
		if (!TestNotNull(TEXT("the world's agents"), Streets.Agents))
		{
			return true;
		}
		int32 Most = 0;
		for (int32 Second = 0; Second < 5; ++Second)
		{
			Streets.Tick(60);
			Most = FMath::Max(Most, Streets.Actors());
		}
		TestTrue(FString::Printf(TEXT("with no area, those near the viewer are actors (%d at the most)"), Most), Most > 0);
		// An area far off: everyone out of it, none an actor.
		Streets.Agents->SetActiveArea(Streets.Holder, Away, 1000.0f, 4);
		int32 Outside = 0;
		for (int32 Second = 0; Second < 3; ++Second)
		{
			Streets.Tick(60);
			Outside = FMath::Max(Outside, Streets.Actors());
		}
		TestEqual(TEXT("out of the active area, none an actor"), Streets.Actors(), 0);
		AddInfo(FString::Printf(TEXT("actors once out of the area: %d at the most in the first seconds"), Outside));
		// An area about the viewer: actors again.
		Streets.Agents->SetActiveArea(Streets.Holder, Standing, 10000.0f, 4);
		Most = 0;
		for (int32 Second = 0; Second < 3; ++Second)
		{
			Streets.Tick(60);
			Most = FMath::Max(Most, Streets.Actors());
		}
		TestTrue(FString::Printf(TEXT("in an area about the viewer, actors again (%d at the most)"), Most), Most > 0);
		Streets.Agents->ClearActiveArea(Streets.Holder);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdOutsideStimuliTest, "DreamCity.Crowd.Outside.NoneOutOfTheActiveAreasTakesAStimulus",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdOutsideStimuliTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
		FStreets Streets(*City, /*bActors*/ false, [](UDreamCityCrowdComponent&) {});
		if (!TestNotNull(TEXT("the world's agents"), Streets.Agents))
		{
			return true;
		}
		Streets.Agents->SetActiveArea(Streets.Holder, Away, 1000.0f, 4);
		Streets.Tick(180);
		const FVector Shot(Standing.X, Standing.Y, 0.0);
		int32 Near = 0;
		Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			Near += FVector::Dist2D(Streets.Crowd->GetSim()->LocationOf(Person.Place), Shot) < 5000.0 ? 1 : 0;
		});
		if (!TestTrue(FString::Printf(TEXT("people about where it is heard (%d within 50 m)"), Near), Near > 5))
		{
			return true;
		}
		Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Shot);
		Streets.Tick(60);
		TestEqual(TEXT("out of the active area, none reacts to a gunshot"), Streets.Crowd->NumReacting(), 0);
		// The area cleared: everyone as before.
		Streets.Agents->ClearActiveArea(Streets.Holder);
		Streets.Tick(10);
		Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Shot + FVector(300.0, 0.0, 0.0));
		Streets.Tick(60);
		TestTrue(FString::Printf(TEXT("with none, those about it react (%d)"), Streets.Crowd->NumReacting()), Streets.Crowd->NumReacting() > 3);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrowdOutsideBrainsTest, "DreamCity.Crowd.Outside.TheBehavioursOutOfTheActiveAreasRunAsManyTimesLessOftenAgain",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityCrowdOutsideBrainsTest::RunTest(const FString& Parameters)
	{
		UStateTree* Behaviour = LoadObject<UStateTree>(nullptr, TEXT("/DreamCity/Behaviours/ST_PersonReactions.ST_PersonReactions"));
		if (!TestTrue(TEXT("the plugin's reactions behaviour is there, compiled"), Behaviour && Behaviour->IsReadyToRun()))
		{
			return true;
		}
		const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
		FStreets Streets(*City, /*bActors*/ false, [Behaviour](UDreamCityCrowdComponent& Crowd)
		{
			Crowd.Behaviour.SetStateTree(Behaviour);
			Crowd.FarThinkRate = 2.0f;
		});
		Streets.Tick(120);
		if (!TestTrue(TEXT("everyone runs the behaviour"), Streets.Crowd->GetBrains() && Streets.Crowd->GetBrains()->Num() > 10))
		{
			return true;
		}
		// How many times each far off ran in Seconds, on the mean; of those there throughout.
		const auto Runs = [&Streets](const int32 Seconds)
		{
			TMap<int32, TPair<double, int32>> Counted;
			Streets.Crowd->GetBrains()->ForEach([&Counted](const FDreamCityBrain& Brain)
			{
				Counted.Add(Brain.Agent.Number, { Brain.Thought, 0 });
			});
			for (int32 Index = 0; Index < Seconds * 60; ++Index)
			{
				Streets.Tick(1);
				Streets.Crowd->GetBrains()->ForEach([&Counted](const FDreamCityBrain& Brain)
				{
					TPair<double, int32>* Each = Counted.Find(Brain.Agent.Number);
					if (Each && Brain.Agent.Tier == EDreamCityTier::Far && Brain.Thought != Each->Key)
					{
						Each->Key = Brain.Thought;
						++Each->Value;
					}
				});
			}
			int32 Total = 0;
			for (const TPair<int32, TPair<double, int32>>& Each : Counted)
			{
				Total += Each.Value.Value;
			}
			return Counted.IsEmpty() ? 0.0 : double(Total) / Counted.Num();
		};
		const double Everywhere = Runs(6);
		Streets.Agents->SetActiveArea(Streets.Holder, Away, 1000.0f, 4);
		Streets.Tick(30);
		const double Outside = Runs(6);
		AddInfo(FString::Printf(TEXT("each ran %.2f times in 6 s with no area, %.2f out of one walking once in 4 steps"), Everywhere, Outside));
		TestTrue(TEXT("with no area, about twice a second"), Everywhere > 8.0);
		TestTrue(TEXT("out of it, about four times less often"), Outside < Everywhere * 0.4 && Outside > Everywhere * 0.1);
		Streets.Agents->ClearActiveArea(Streets.Holder);
		return true;
	}
}

#endif
