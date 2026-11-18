// Copyright DreamMoon. All Rights Reserved.

// A bus stop's shelter, settled by New York's table or East Asia's, is not left out for the street's own: it slides along the
// kerb, its seat and screens with it, to where the street's lamps leave it room, and every lamp stands as it would with no
// stop there.

#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryStopsTests
{
	/** Mesh bounds from the assets, as a bake has them: what the settle keeps apart is what the pieces take. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	/**
	 * A collector with a street either side of it 50 m off and two across it, its sidewalks 4.5 m wide and lamps along them as
	 * the library's Street stands them; {Lots} on its blocks; settled by {Settle}; and, where {Lines} says, two bus loops round
	 * the blocks either side of it, each stopping four times along it, wherever along its lamps that falls.
	 */
	const TCHAR* const StopsCity = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";
import "@dreamcity/grammars/NY_Tower.dcg";

city LibraryStops(Seed = 5)
{
    Settle = {Settle};
    Boundary = rect(Size = (260m, 180m), Center = (0m, 0m));
    network {
        High  = line((-120m, 0m), (120m, 0m), Class = Main);
        North = line((-120m, 50m), (120m, 50m), Class = Main);
        South = line((-120m, -50m), (120m, -50m), Class = Main);
        West  = line((-100m, -50m), (-100m, 50m), Class = Main);
        East  = line((100m, -50m), (100m, 50m), Class = Main);
        class Main { Width = 12m; Sidewalk = 4.5m; Priority = 2; Corner = 6m; Crossing = 3m; Profile = Street; Corners = StreetCorner; }
{Lines}
    }
    district Town { Fill = none; {Lots} }
}
)DCT");

	const TCHAR* const Lines = TEXT(R"DCT(        transit {
            bus Up   { Title = "U"; Vehicles = 1; Stop = BusStop; stop A = (-60m, 9m); stop B = (-21m, 9m); stop C = (17m, 9m); stop D = (58m, 9m); }
            bus Down { Title = "D"; Vehicles = 1; Stop = BusStop; stop E = (63m, -9m); stop F = (24m, -9m); stop G = (-14m, -9m); stop H = (-55m, -9m); }
        })DCT");

	/** What a city settled by a table stood: its stops dressed, the shelters at them and their screens, and its lamps. */
	struct FStood
	{
		int32 Stops = 0;
		int32 Shelters = 0;
		int32 Screens = 0;
		int32 Lamps = 0;
		bool bBuilt = false;
	};

	FStood Build(FAutomationTestBase& Test, const TCHAR* Settle, const TCHAR* Lots, const bool bLines)
	{
		FStood Out;
		const FString Text = FString(StopsCity).Replace(TEXT("{Settle}"), Settle).Replace(TEXT("{Lots}"), Lots).Replace(TEXT("{Lines}"), bLines ? Lines : TEXT(""));
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityTests"), TEXT("LibraryStops.dct")));
		if (!Test.TestTrue(TEXT("the city written"), FFileHelper::SaveStringToFile(Text, *File)))
		{
			return Out;
		}
		const FAssetMeshes Meshes;
		FDreamCityProjectSources Sources;
		Sources.Meshes = &Meshes;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
		IFileManager::Get().Delete(*File);
		if (!Test.TestFalse(FString::Printf(TEXT("compiles with the library, settled by %s"), Settle), City.HasErrors()))
		{
			for (const FDreamCityDiagnostic& Each : City.Diagnostics)
			{
				Test.AddInfo(Each.Message);
			}
			return Out;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			Out.Stops += Street.IsStop() ? 1 : 0;
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				Out.Shelters += Instance.Slot == TEXT("BusShelter") ? 1 : 0;
				Out.Lamps += Instance.Slot == TEXT("Lamp") ? 1 : 0;
			}
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				Out.Screens += Street.IsStop() && Point.Tags.Contains(DreamCity::PointTags::Screen) ? 1 : 0;
			}
		}
		Out.bBuilt = true;
		return Out;
	}
}

using namespace DreamCityLibraryStopsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryStopsLampsTest, "DreamCity.Library.Stops.AShelterStandsBetweenTheStreetsLampsUnderEitherTable",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryStopsLampsTest::RunTest(const FString& Parameters)
{
	// No buildings: nothing but the street's own dressing in a shelter's way.
	for (const TCHAR* Settle : { TEXT("NYC"), TEXT("EastAsia") })
	{
		const FStood With = Build(*this, Settle, TEXT("Lots = whole;"), true);
		const FStood Without = Build(*this, Settle, TEXT("Lots = whole;"), false);
		if (!With.bBuilt || !Without.bBuilt)
		{
			continue;
		}
		AddInfo(FString::Printf(TEXT("%s: %d stops, %d shelters, %d screens; %d lamps, %d with no stops"), Settle, With.Stops, With.Shelters, With.Screens, With.Lamps, Without.Lamps));
		TestEqual(FString::Printf(TEXT("%s: every stop dressed"), Settle), With.Stops, 8);
		TestEqual(FString::Printf(TEXT("%s: a shelter at every stop"), Settle), With.Shelters, With.Stops);
		TestEqual(FString::Printf(TEXT("%s: each shelter's four screens with it"), Settle), With.Screens, 4 * With.Shelters);
		TestEqual(FString::Printf(TEXT("%s: every lamp standing as with no stops"), Settle), With.Lamps, Without.Lamps);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryStopsDoorsTest, "DreamCity.Library.Stops.AShelterStandsBeforeTheShopsDoorsUnderEitherTable",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryStopsDoorsTest::RunTest(const FString& Parameters)
{
	// Shops along the collector, a door onto it every 12 to 16 m: what keeps a door's way clear reaches across the sidewalk no
	// farther than the walk, the shelters by the kerb beyond it.
	const TCHAR* const Shops = TEXT("Lots = subdivide(Frontage = 12m .. 16m, MaxDepth = 20m, MinArea = 80m2); Height = 12m .. 20m; Grammar = NY_Tower; Use = Office;");
	for (const TCHAR* Settle : { TEXT("NYC"), TEXT("EastAsia") })
	{
		const FStood With = Build(*this, Settle, Shops, true);
		const FStood Without = Build(*this, Settle, Shops, false);
		if (!With.bBuilt || !Without.bBuilt)
		{
			continue;
		}
		AddInfo(FString::Printf(TEXT("%s: %d stops, %d shelters, %d screens; %d lamps, %d with no stops"), Settle, With.Stops, With.Shelters, With.Screens, With.Lamps, Without.Lamps));
		TestEqual(FString::Printf(TEXT("%s: every stop dressed"), Settle), With.Stops, 8);
		TestEqual(FString::Printf(TEXT("%s: a shelter at every stop, before the shops' doors"), Settle), With.Shelters, With.Stops);
		TestEqual(FString::Printf(TEXT("%s: each shelter's four screens with it"), Settle), With.Screens, 4 * With.Shelters);
		TestEqual(FString::Printf(TEXT("%s: every lamp standing as with no stops"), Settle), With.Lamps, Without.Lamps);
	}
	return true;
}

#endif
