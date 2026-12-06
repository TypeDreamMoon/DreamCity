// Copyright DreamMoon. All Rights Reserved.

// What draws a city gone, its cells are gone from the world's interaction: a city actor destroyed tells them so as its play
// ends; and a drawer gone without a word has its cells forgotten as the interaction next ticks, nothing of it held on to.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionGoneTests
{
	void Tick(DreamCityTests::FPhysicsWorld& World, const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 1.0 / 60.0)
		{
			World.Tick(1.0f / 60.0f);
		}
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractActorGoneTest, "DreamCity.Interact.Drawn.ACityActorDestroyedHasItsCellsGone",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractActorGoneTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
		if (!TestNotNull(TEXT("the town"), Data.Get()))
		{
			return false;
		}
		// Played, as a game's world is: an actor destroyed in it has its play ended.
		DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Redraw();
		Tick(World, 0.1);
		if (!TestTrue(TEXT("its cells drawn, told"), Interaction && Interaction->NumDrawnCells() > 0))
		{
			return false;
		}
		// Destroyed: its play ended, its cells told gone at once.
		CityActor->Destroy();
		TestEqual(TEXT("none of its cells drawn now"), Interaction->NumDrawnCells(), 0);
		Tick(World, 0.1);
		TestEqual(TEXT("nor after"), Interaction->NumDrawnCells(), 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDrawerGoneTest, "DreamCity.Interact.Drawn.ADrawerGoneWithoutAWordHasItsCellsForgotten",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractDrawerGoneTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
		if (!TestNotNull(TEXT("the town"), Data.Get()))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		// A drawer of the world's that tells a cell drawn and is then destroyed, never saying it is gone.
		AActor* Drawer = World.Get().SpawnActor<AActor>();
		FDreamCityDrawnCell Cell;
		Cell.City = Data.Get();
		Cell.Owner = Drawer;
		Cell.Cell = FIntPoint(3, 4);
		DreamCity::Drawn::TellDrawn(Cell);
		const int32 Drawn = Interaction ? Interaction->NumDrawnCells() : 0;
		if (!TestTrue(TEXT("its cell drawn, told"), Drawn > 0))
		{
			return false;
		}
		// Told gone by the key its drawer had, taken while it was there.
		const FObjectKey DrawerKey(Drawer);
		TArray<TPair<FObjectKey, FIntPoint>> Told;
		const FDelegateHandle Hearing = Interaction->OnCellGone.AddLambda([&Told](const FObjectKey Owner, const FIntPoint& Gone) { Told.Emplace(Owner, Gone); });
		Drawer->Destroy();
		Tick(World, 0.1);
		Interaction->OnCellGone.Remove(Hearing);
		TestEqual(TEXT("its cell forgotten as the interaction ticks"), Interaction->NumDrawnCells(), Drawn - 1);
		TestTrue(TEXT("told gone once, by its drawer's key"), Told.Num() == 1 && Told[0].Key == DrawerKey && Told[0].Value == FIntPoint(3, 4));
		return true;
	}
}

#endif
