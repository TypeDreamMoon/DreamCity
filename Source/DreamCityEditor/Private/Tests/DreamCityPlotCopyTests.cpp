// Copyright DreamMoon. All Rights Reserved.

// A plot through each way the editor copies it: in a map duplicated or saved under another name it is the same plot, its
// identity and its claim kept, so the city keeps the lot it claims; pasted, duplicated or duplicated by code it is a new
// plot, drawn, that claims nothing.

#include "DreamCityPlotActor.h"
#include "Editor.h"
#include "Editor/UnrealEdEngine.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UnrealEdGlobals.h"
#include "UObject/Package.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlotCopyTests
{
	const FDreamCityId Lot(EDreamCityIdKind::Lot, 0x1234567890abcdefull);

	/** A plot claiming Lot, reshaping it. */
	ADreamCityPlotActor* Claim(UWorld& World)
	{
		ADreamCityPlotActor* Plot = World.SpawnActor<ADreamCityPlotActor>();
		Plot->ClaimedLot = Lot;
		Plot->LotState = EDreamCityLotState::Released;
		Plot->LotOutline = { FVector2D(-500.0, -500.0), FVector2D(500.0, -500.0), FVector2D(500.0, 500.0), FVector2D(-500.0, 500.0) };
		Plot->bReshapes = true;
		return Plot;
	}

	bool ClaimsNothing(const ADreamCityPlotActor& Plot)
	{
		return !Plot.IsClaimed() && Plot.LotOutline.IsEmpty() && !Plot.bReshapes && Plot.LotState == EDreamCityLotState::Claimed;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotCopyTest, "DreamCity.Editor.Plots.ACopyOfTheMapKeepsAPlotsClaimAndACopyOfThePlotDoesNot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotCopyTest::RunTest(const FString& Parameters)
{
	if (!TestNotNull(TEXT("the editor copies and pastes"), GUnrealEd))
	{
		return false;
	}
	UPackage* Package = CreatePackage(TEXT("/Temp/DreamCityPlotCopies/Original_Map"));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Original_Map"), Package);
	ON_SCOPE_EXIT { GEditor->SelectNone(false, true); World->DestroyWorld(false); Package->MarkAsGarbage(); };
	ADreamCityPlotActor* Plot = Claim(*World);
	const FGuid Id = Plot->PlotId;
	if (!TestTrue(TEXT("a plot placed is given an id"), Id.IsValid()))
	{
		return false;
	}

	// Pasted (Ctrl+V), or duplicated (Ctrl+D, an Alt drag), which copy and paste as a "move".
	FString Copied;
	GUnrealEd->CopyActors({ Plot }, World, &Copied);
	for (const bool bDuplicate : { false, true })
	{
		const TCHAR* const How = bDuplicate ? TEXT("duplicated (Ctrl+D, Alt drag)") : TEXT("pasted (Ctrl+V)");
		TArray<AActor*> Pasted;
		GUnrealEd->PasteActors(Pasted, World, FVector(0.0, 2000.0, 0.0), bDuplicate, /*bWarnIfHidden*/ false, &Copied);
		ADreamCityPlotActor* Copy = Pasted.Num() == 1 ? Cast<ADreamCityPlotActor>(Pasted[0]) : nullptr;
		if (!TestNotNull(FString::Printf(TEXT("a plot %s"), How), Copy))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("a plot %s is a new plot"), How), Copy->PlotId.IsValid() && Copy->PlotId != Id);
		TestTrue(FString::Printf(TEXT("that claims nothing, %s"), How), ClaimsNothing(*Copy));
		World->DestroyActor(Copy);
	}

	// Duplicated by code, as a tool might.
	ADreamCityPlotActor* ByCode = Cast<ADreamCityPlotActor>(StaticDuplicateObject(Plot, Plot->GetLevel()));
	if (TestNotNull(TEXT("a plot duplicated by code"), ByCode))
	{
		TestTrue(TEXT("a plot duplicated by code claims nothing"), ClaimsNothing(*ByCode));
		ByCode->MarkAsGarbage();
	}
	TestTrue(TEXT("and the original keeps its id and its claim"), Plot->PlotId == Id && Plot->ClaimedLot == Lot && Plot->bReshapes && Plot->LotOutline.Num() == 4);

	// What the content browser's Duplicate and Save As do: a world duplicate.
	UPackage* CopyPackage = CreatePackage(TEXT("/Temp/DreamCityPlotCopies/Copy_Map"));
	FObjectDuplicationParameters Duplicate = InitStaticDuplicateObjectParams(World, CopyPackage, TEXT("Copy_Map"), RF_AllFlags, nullptr, EDuplicateMode::World);
	UWorld* CopyWorld = Cast<UWorld>(StaticDuplicateObjectEx(Duplicate));
	ON_SCOPE_EXIT { CopyPackage->MarkAsGarbage(); };
	const ADreamCityPlotActor* Kept = nullptr;
	for (const AActor* Actor : CopyWorld ? CopyWorld->PersistentLevel->Actors : TArray<TObjectPtr<AActor>>())
	{
		Kept = Kept ? Kept : Cast<ADreamCityPlotActor>(Actor);
	}
	if (TestNotNull(TEXT("the copy of the map has the plot"), Kept))
	{
		TestEqual(TEXT("the same plot"), Kept->PlotId, Id);
		TestTrue(TEXT("claiming the same lot, as it did"), Kept->ClaimedLot == Lot && Kept->LotState == EDreamCityLotState::Released
			&& Kept->bReshapes && Kept->LotOutline == Plot->LotOutline);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
