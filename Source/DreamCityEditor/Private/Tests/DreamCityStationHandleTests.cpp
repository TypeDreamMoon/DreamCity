// Copyright DreamMoon. All Rights Reserved.

// Moving a station by hand: dragged anywhere, it stays on its line, where the drag comes nearest it; let go, its share of its
// line is kept in the city's overrides and the city is marked to be made again, once; and one undo puts it back.

#include "DreamCityActor.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityReevaluation.h"
#include "DreamCityStationHandles.h"
#include "DreamCityTransit.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStationHandleTests
{
	/** A loop 150 m round the middle, 12 m up, a station a quarter round it. */
	FDreamCityTransit Transit()
	{
		FDreamCityDefinition Definition;
		Definition.City = TEXT("Handles");
		FDreamCityRailClass& Metro = Definition.RailClasses.AddDefaulted_GetRef();
		Metro.Name = TEXT("Metro");
		FDreamCityRailLine& Loop = Definition.Rails.AddDefaulted_GetRef();
		Loop.Name = TEXT("Loop");
		Loop.Class = TEXT("Metro");
		Loop.Source = FGuid(1, 2, 3, 4);
		Loop.bClosed = true;
		for (int32 Step = 0; Step < 64; ++Step)
		{
			const double Angle = 2.0 * UE_DOUBLE_PI * Step / 64.0;
			Loop.Points.Add(FVector(15000.0 * FMath::Cos(Angle), 15000.0 * FMath::Sin(Angle), 1200.0));
		}
		FDreamCityStationDefinition& North = Definition.Stations.AddDefaulted_GetRef();
		North.Name = TEXT("North");
		North.Line = TEXT("Loop");
		North.Share = 0.25;
		return DreamCity::BuildTransit(Definition, FDreamCityId()).Transit;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationHandleTest, "DreamCity.Editor.Stations.ADraggedStationStaysOnItsLineAndOneUndoPutsItBack",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationHandleTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityStationHandleTests;
	if (!GEditor || !GEditor->Trans)
	{
		AddInfo(TEXT("undoing needs the editor"));
		return true;
	}
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	int32 Remade = 0;
	TFunction<void(ADreamCityActor&)> Previous = DreamCity::Reevaluation::SetHandler([&Remade](ADreamCityActor&) { ++Remade; });
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		DreamCity::Reevaluation::SetHandler(MoveTemp(Previous));
		GEditor->ResetTransaction(FText::FromString(TEXT("DreamCity station handle test")));
		World->DestroyWorld(false);
	};

	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	Data->Transit = Transit();
	if (!TestEqual(TEXT("one station"), Data->Transit.Stations.Num(), 1))
	{
		return false;
	}
	const FDreamCityRail& Line = Data->Transit.Lines[0];
	const double Length = DreamCity::Transit::LengthOf(Line);
	ADreamCityActor* City = World->SpawnActor<ADreamCityActor>();
	City->City = Data;
	City->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);

	// Dragged off the line, out from it and up, the station is where on the line the drag comes nearest.
	const FVector Off = DreamCity::Transit::PointAt(Line, Length * 0.4) * 1.3 + FVector(0.0, 0.0, 5000.0);
	TestNearlyEqual(TEXT("off the line, the share of it nearest"), DreamCityEditor::ShareNearest(Data->Transit, 0, Off), 0.4, 0.005);
	TestFalse(TEXT("no such station, nothing moved"), DreamCityEditor::MoveStation(*City, 3, Off));
	DreamCity::Reevaluation::Flush();
	Remade = 0;

	TestTrue(TEXT("the station is moved"), DreamCityEditor::MoveStation(*City, 0, Off));
	const FDreamCityStationOverride* Moved = City->Overrides->FindStation(Data->Transit.Stations[0].Id);
	TestTrue(TEXT("its share of its line is kept in the overrides"), Moved && FMath::IsNearlyEqual(Moved->Share, 0.4f, 0.005f));
	TestEqual(TEXT("the city is marked to be made again"), DreamCity::Reevaluation::NumDirty(), 1);
	DreamCity::Reevaluation::Flush();
	TestEqual(TEXT("and is made again once"), Remade, 1);

	// One undo puts it back where the city's text has it.
	GEngine->Exec(World, TEXT("TRANSACTION UNDO"));
	TestNull(TEXT("undone, it is not moved"), City->Overrides->FindStation(Data->Transit.Stations[0].Id));
	GEngine->Exec(World, TEXT("TRANSACTION REDO"));
	const FDreamCityStationOverride* Again = City->Overrides->FindStation(Data->Transit.Stations[0].Id);
	TestTrue(TEXT("redone, it is moved again"), Again && FMath::IsNearlyEqual(Again->Share, 0.4f, 0.005f));
	return true;
}

#endif
