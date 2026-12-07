// Copyright DreamMoon. All Rights Reserved.

// A zone the city's compile leaves out says so where it is drawn: its name reads "left out" and why, and it keeps what the
// compile said for its details. A compile that takes it again clears it -- the quiet ones that follow an edit as well.

#include "Components/TextRenderComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityReevaluation.h"
#include "DreamCityWorldCompile.h"
#include "DreamCityZoneActor.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityZoneLeftOutTests
{
	/** A town with one district, All, and no grammar: nothing to build, only lots. */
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
}
)DCT");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneLeftOutTest, "DreamCity.Editor.Zones.AZoneTheCityLeavesOutSaysSoWhereItIsDrawn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneLeftOutTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityZoneLeftOutTests;
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("an editor world"), World))
	{
		return false;
	}
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/ZoneLeftOut") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT
	{
		DreamCity::Reevaluation::Flush();
		World->DestroyWorld(false);
		DreamCityEditorTests::DeleteFixtureDirectory(Directory);
	};
	const FString File = Directory / TEXT("Town.dct");
	if (!TestTrue(TEXT("wrote the city"), FFileHelper::SaveStringToFile(TownText, *File)))
	{
		return false;
	}
	ADreamCityActor* Town = World->SpawnActor<ADreamCityActor>();
	Town->Source = File;
	Town->City = NewObject<UDreamCityData>(GetTransientPackage());
	ADreamCityZoneActor* Zone = World->SpawnActor<ADreamCityZoneActor>();
	Zone->SetActorLabel(TEXT("Docks"));
	Zone->SetActorLocation(FVector(10000.0, 7500.0, 0.0));
	Zone->Rules.bDistrict = true;
	Zone->Rules.District = TEXT("Docks");

	// Left out: its name says so, and why; its details have what the compile said.
	if (!TestTrue(TEXT("the town compiles"), DreamCityEditor::CompileActor(*Town, true)))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("the zone knows why it was left out (%s)"), *Zone->GetLeftOutWhy()), Zone->GetLeftOutWhy().Contains(TEXT("no district Docks")));
	TestTrue(TEXT("and what was said"), Zone->GetLeftOutMessage().Contains(TEXT("names district Docks")));
	const FString Said = Zone->Label->Text.ToString();
	TestTrue(FString::Printf(TEXT("its name says it, in place of what it says (%s)"), *Said), Said.StartsWith(TEXT("Docks\nleft out: ")) && !Said.Contains(TEXT("Docks, ")));

	// Named a district the city has, the next compile takes it, and it says so no more.
	Zone->Rules.District = TEXT("All");
	TestTrue(TEXT("the town compiles again"), DreamCityEditor::CompileActor(*Town, true));
	TestTrue(TEXT("taken, the zone was not left out"), Zone->GetLeftOutWhy().IsEmpty() && Zone->GetLeftOutMessage().IsEmpty());
	TestEqual(TEXT("and its name says what it says"), Zone->Label->Text.ToString(), FString(TEXT("Docks\nAll")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
