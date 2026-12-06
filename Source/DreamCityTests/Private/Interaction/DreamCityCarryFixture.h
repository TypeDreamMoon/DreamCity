// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityProject.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

/** The test town's sidewalks set with what may be carried: what the carrying tests bake. */
namespace DreamCityTests::Carry
{
	/** A carton in both hands, pushed along or sent flying; a crate sat on, carried and never thrown; a cone in one hand by its
	 *  top, knocked flying; a post leant on, never carried. Boxes all, as what a test draws must be. */
	inline const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Street"
{
    Carton { Size = (50cm, 50cm, 40cm); Pivot = (25cm, 25cm, 0);
             carry { Hands = 2; Mass = 4kg; }
             react { Knock = Fly; Kick = Slide; Mass = 4kg; Speed = 1.5m/s; } }
    Crate  { Size = (60cm, 60cm, 45cm); Pivot = (30cm, 30cm, 0);
             point Seat { At = (30cm, 30cm, 45cm); Facing = X; }
             carry { Hands = 2; Mass = 8kg; Throw = false; } }
    Cone   { Size = (40cm, 40cm, 70cm); Pivot = (20cm, 20cm, 0);
             carry { Hands = 1; Mass = 3kg; Grip = (20cm, 20cm, 65cm); }
             react { Knock = Fly; Kick = Tip; Mass = 3kg; Speed = 1.5m/s; } }
    Post   { Size = (30cm, 30cm, 100cm);
             point Lean { At = (-5cm, 15cm, 90cm); Facing = -X; } }
}
)DCK");

	/** Along each sidewalk, again and again: a carton, two stacked, a crate, a cone and a post, a metre apart. */
	inline const TCHAR* const Profiles = TEXT(R"DCG(profile Used(Kit = "@dreamcity/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Things]*[Gap]"
    Gap(Size = 6m, Scalable) -> nil
    Things(Size = 6m) -> split(Y) "[Carton][Stack][Crate][Cone][Post][Rest]"
    Carton(Size = 1m) -> mesh(Kit.Carton, Fit = None, Place = 0.5)
    Stack(Size = 1m) -> StackLow StackHigh
    StackLow -> mesh(Kit.Carton, Fit = None, Place = 0.5)
    StackHigh -> translate(0, 0, 40cm) mesh(Kit.Carton, Fit = None, Place = 0.5)
    Crate(Size = 1m) -> mesh(Kit.Crate, Fit = None, Place = 0.5)
    Cone(Size = 1m) -> mesh(Kit.Cone, Fit = None, Place = 0.5)
    Post(Size = 1m) -> mesh(Kit.Post, Fit = Center)
    Rest(Size = 1m, Scalable) -> nil
}
)DCG");

	/** The test town so set, baked; null, said, where it does not compile. */
	inline UDreamCityData* BakeCarryTown(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::DressedFiles();
		FString& Text = Files.Texts[TEXT("Cities/Small.dct")];
		Text = Text.Replace(TEXT("Profile = Walks;"), TEXT("Profile = Used;"));
		Files.Texts[TEXT("Lib/grammars/Streets.dcg")] = Profiles;
		Files.Texts[TEXT("Lib/kits/Street.dck")] = Kit;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	/** City's items of its kit's slot Slot, lowest first where two stand one on the other. */
	inline TArray<int32> ItemsOf(const UDreamCityData& City, const FName Slot)
	{
		const FDreamCityInteractionData& Used = City.Interaction;
		TArray<int32> Out;
		for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
		{
			if (Used.Templates.IsValidIndex(Used.Items.Templates[Item]) && Used.Templates[Used.Items.Templates[Item]].Slot == Slot)
			{
				Out.Add(Item);
			}
		}
		Out.Sort([&Used](const int32 A, const int32 B) { return Used.Items.Locations[A].Z < Used.Items.Locations[B].Z; });
		return Out;
	}

	/** Of City's cartons, one with another on top of it, and that other: the lower first. */
	inline bool StackOf(const UDreamCityData& City, int32& OutLow, int32& OutHigh)
	{
		const FDreamCityInteractionItems& Items = City.Interaction.Items;
		const TArray<int32> Cartons = ItemsOf(City, TEXT("Carton"));
		for (const int32 High : Cartons)
		{
			for (const int32 Low : Cartons)
			{
				const FVector3f Apart = Items.Locations[High] - Items.Locations[Low];
				if (FVector2f(Apart.X, Apart.Y).Size() < 1.0f && FMath::IsNearlyEqual(Apart.Z, 40.0f, 1.0f))
				{
					OutLow = Low;
					OutHigh = High;
					return true;
				}
			}
		}
		return false;
	}

	/** City's cartons that stand alone, none on or under another. */
	inline TArray<int32> LoneCartons(const UDreamCityData& City)
	{
		const FDreamCityInteractionItems& Items = City.Interaction.Items;
		const TArray<int32> Cartons = ItemsOf(City, TEXT("Carton"));
		return Cartons.FilterByPredicate([&](const int32 Carton)
		{
			return !Cartons.ContainsByPredicate([&](const int32 Other)
			{
				const FVector3f Apart = Items.Locations[Other] - Items.Locations[Carton];
				return Other != Carton && FVector2f(Apart.X, Apart.Y).Size() < 1.0f;
			});
		});
	}

	/** Something to carry in: an actor of World whose root is a hand, at At. */
	inline USceneComponent* MakeHand(UWorld& World, const FVector& At)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		USceneComponent* Hand = NewObject<USceneComponent>(Holder, TEXT("Hand"));
		Holder->SetRootComponent(Hand);
		Hand->RegisterComponent();
		Holder->SetActorLocation(At);
		return Hand;
	}

	/** A world with the town drawn by a preview, its pieces as boxes on a floor, and what is told among its agents' events. */
	struct FTown
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;
		ADreamCityActor* CityActor = nullptr;
		/** The pieces' events told, and of each whether it said the piece was put away. */
		TArray<FGameplayTag> Told;
		TArray<bool> PutAway;
		FDelegateHandle Hearing;

		explicit FTown(UDreamCityData& Data)
		{
			Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
			CityActor = World.Get().SpawnActor<ADreamCityActor>();
			CityActor->City = &Data;
			CityActor->Redraw();
			if (Agents)
			{
				Hearing = Agents->OnAgentEvent.AddLambda([this](const FDreamCityAgentEvent& Event)
				{
					if (const FDreamCityPieceEvent* Piece = Event.Payload.GetPtr<FDreamCityPieceEvent>())
					{
						Told.Add(Event.Tag);
						PutAway.Add(Piece->bStowed);
					}
				});
			}
			Tick(0.1);
		}

		~FTown()
		{
			if (Agents)
			{
				Agents->OnAgentEvent.Remove(Hearing);
			}
		}

		void Tick(const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 1.0 / 60.0)
			{
				World.Tick(1.0f / 60.0f);
			}
		}

		int32 CountOf(const FGameplayTag& Tag) const
		{
			return Told.FilterByPredicate([&Tag](const FGameplayTag& Each) { return Each == Tag; }).Num();
		}

		/** Whether the piece's own instance, as its cell draws it, draws nothing. */
		bool IsHidden(const UDreamCityData& City, const FDreamCityId& Piece) const
		{
			UInstancedStaticMeshComponent* Component = nullptr;
			int32 Instance = INDEX_NONE;
			FTransform Drawn;
			return Interaction->FindDrawn(City, Piece, Component, Instance) && Component->GetInstanceTransform(Instance, Drawn, true) && Drawn.GetScale3D().IsNearlyZero();
		}
	};
}

#endif
