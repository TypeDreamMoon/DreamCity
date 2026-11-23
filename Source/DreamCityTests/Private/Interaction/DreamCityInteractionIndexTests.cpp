// Copyright DreamMoon. All Rights Reserved.

// Which of a drawn cell's pieces is where, found a cell a frame as the world's interaction ticks, before anything looks for a
// piece in it: the first piece changed -- a shop's window as its room is shown -- not looked for through every cell drawn,
// each found then.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionIndexTests
{
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractIndexAheadTest, "DreamCity.Interact.Drawn.EachCellDrawnIsIndexedAheadACellAFrame",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractIndexAheadTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
		if (!TestNotNull(TEXT("the town"), Data.Get()))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Redraw();
		const int32 Drawn = Interaction ? Interaction->NumDrawnCells() : 0;
		if (!TestTrue(TEXT("a few cells drawn"), Drawn > 1))
		{
			return false;
		}
		// Nothing looked for: a cell a frame found all the same.
		TestEqual(TEXT("none found as they are drawn"), Interaction->NumIndexedCells(), 0);
		World.Tick(1.0f / 60.0f);
		TestEqual(TEXT("one the first frame"), Interaction->NumIndexedCells(), 1);
		World.Tick(1.0f / 60.0f);
		TestEqual(TEXT("two the next"), Interaction->NumIndexedCells(), FMath::Min(2, Drawn));
		for (int32 Frame = 0; Frame < Drawn; ++Frame)
		{
			World.Tick(1.0f / 60.0f);
		}
		TestEqual(TEXT("every one, a frame each"), Interaction->NumIndexedCells(), Drawn);
		return true;
	}
}

#endif
