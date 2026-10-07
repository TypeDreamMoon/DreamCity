// Copyright DreamMoon. All Rights Reserved.

// Overrides are what hands keep, and a city follows them: an edit that lands, an undo, a redo only mark the cities that
// keep their overrides there, and the end of the frame makes each marked city again once -- one Ctrl+Z, one remake.

#include "DreamCityActor.h"
#include "DreamCityOverrides.h"
#include "DreamCityReevaluation.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReevaluationTest, "DreamCity.City.Overrides.OneUndoRemakesTheCityOnce",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityReevaluationTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Reevaluation;
	if (!GIsEditor || !GEngine)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	ADreamCityActor* Twin = World->SpawnActor<ADreamCityActor>();
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);
	City->Overrides = Overrides;
	Twin->Overrides = Overrides;
	Twin->bRemakeWhenOverridesChange = false;

	TArray<ADreamCityActor*> Made;
	TFunction<void(ADreamCityActor&)> Kept = SetHandler([&Made](ADreamCityActor& Remade) { Made.Add(&Remade); });
	ON_SCOPE_EXIT { SetHandler(MoveTemp(Kept)); };
	Flush();
	Made.Reset();

	// Three edits in one frame: one remake, of the city that keeps its overrides there and wants to be made with them.
	FPropertyChangedEvent Landed(nullptr, EPropertyChangeType::ValueSet);
	for (int32 Edit = 0; Edit < 3; ++Edit)
	{
		Overrides->PostEditChangeProperty(Landed);
	}
	TestEqual(TEXT("one city marked for three edits"), NumDirty(), 1);
	TestEqual(TEXT("made again once at the end of the frame"), Flush(), 1);
	TestTrue(TEXT("the city, not its twin that does not follow"), Made.Num() == 1 && Made[0] == City);
	TestEqual(TEXT("and nothing waits after"), Flush(), 0);

	// A value still being dragged marks nothing; the drag's end does.
	Made.Reset();
	FPropertyChangedEvent Dragged(nullptr, EPropertyChangeType::Interactive);
	Overrides->PostEditChangeProperty(Dragged);
	TestEqual(TEXT("a drag marks nothing"), NumDirty(), 0);

	// One transaction; one undo, one remake; one redo, one more.
	const FDreamCityId Lot(EDreamCityIdKind::Lot, 7);
	GEngine->BeginTransaction(TEXT("DreamCityTests"), FText::FromString(TEXT("Raise a lot")), nullptr);
	Overrides->Modify();
	Overrides->FindOrAddLot(Lot).Values.Add(TEXT("height"), 3000.0);
	MarkDirty(*Overrides);
	GEngine->EndTransaction();
	TestEqual(TEXT("the edit is made once"), Flush(), 1);
	Made.Reset();

	GEngine->Exec(World, TEXT("TRANSACTION UNDO"));
	TestTrue(TEXT("the undo takes the override back"), Overrides->Lots.IsEmpty());
	TestEqual(TEXT("one undo marks the city once"), NumDirty(), 1);
	TestEqual(TEXT("and it is made again once"), Flush(), 1);

	GEngine->Exec(World, TEXT("TRANSACTION REDO"));
	TestTrue(TEXT("the redo puts it back"), Overrides->Lots.Num() == 1 && Overrides->Lots[0].Values.FindRef(TEXT("height")) == 3000.0);
	TestEqual(TEXT("one redo, one remake"), Flush(), 1);
	TestEqual(TEXT("two remakes in all, both of the city"), Made.Num(), 2);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
