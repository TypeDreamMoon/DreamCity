// Copyright DreamMoon. All Rights Reserved.

// The editor's compile of a city whose anchor moved farther than its Tolerance from where the bake before put it
// (DreamCity::Project::AnchorsStopTheBake): it stops, the city's asset left as it was, unless the city actor accepts the move,
// when it is baked where it stands now.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityOverrides.h"
#include "DreamCityWorldCompile.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAnchorGateTests
{
	const TCHAR* const TownText = TEXT(R"DCT(city Town(Seed = 3)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 15m;
    }

    anchor HOME { At = (40m, 20m); }
}
)DCT");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAnchorGateTest, "DreamCity.Editor.Anchors.ACompileWhoseAnchorMovedTooFarWritesNothingUnlessTheMoveIsAccepted",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityAnchorGateTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/AnchorGate") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		DreamCityEditorTests::DeleteFixtureDirectory(Directory);
	};
	const FString File = Directory / TEXT("Town.dct");
	if (!TestTrue(TEXT("wrote the city"), FFileHelper::SaveStringToFile(FString(TownText), *File)))
	{
		return false;
	}
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->Source = File;
	Town->City = NewObject<UDreamCityData>(GetTransientPackage());
	Town->Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage(), NAME_None, RF_Transactional);
	if (!TestTrue(TEXT("the town compiles"), DreamCityEditor::CompileActor(*Town, true)) || !TestEqual(TEXT("its anchor baked"), Town->City->Anchors.Num(), 1))
	{
		return false;
	}
	const FVector Where = Town->City->Anchors[0].World.GetLocation();

	// The bake before had it 50 m away: compiled again, it would stand 50 m from there, past its 2 m. Nothing is written.
	const FVector Elsewhere = Where + FVector(5000.0, 0.0, 0.0);
	Town->City->Anchors[0].World.SetLocation(Elsewhere);
	const int32 Revision = Town->City->Revision;
	AddExpectedError(TEXT("DCT6102"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("past its Tolerance, the compile stops"), DreamCityEditor::CompileActor(*Town, true));
	TestTrue(TEXT("and the asset is as it was: the anchor where the bake before put it"), Town->City->Anchors[0].World.GetLocation().Equals(Elsewhere, 0.01));
	TestEqual(TEXT("and not baked again"), Town->City->Revision, Revision);

	// The move accepted: baked, the anchor where it stands now.
	Town->bAcceptAnchorMoves = true;
	TestTrue(TEXT("accepted, the compile bakes"), DreamCityEditor::CompileActor(*Town, true));
	TestTrue(TEXT("the anchor where it stands now"), Town->City->Anchors[0].World.GetLocation().Equals(Where, 1.0));
	TestTrue(TEXT("baked again"), Town->City->Revision != Revision);
	return true;
}
}

#endif
