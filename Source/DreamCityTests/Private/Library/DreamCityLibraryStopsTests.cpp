// Copyright DreamMoon. All Rights Reserved.

// A bus stop's shelter, settled by New York's table or East Asia's, is not left out for the street's own: it slides along the
// kerb, its seat and screens with it, to where the street's lamps leave it room and leave its way on board -- from its open
// side to the kerb -- clear; and every lamp stands as it would with no stop there, but one in its way where it has no room
// else, whose place it takes, said.

#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "Engine/StaticMesh.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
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

	/** What a city settled by a table stood: its stops dressed, the shelters at them and their screens, and its lamps; the
	 *  shelters' ways on board marked, and the lamps standing on one, from its open side to the kerb and half a metre past it
	 *  where a post stands at its edge; and the lamps a shelter took the place of, said. */
	struct FStood
	{
		int32 Stops = 0;
		int32 Shelters = 0;
		int32 Screens = 0;
		int32 Lamps = 0;
		int32 Ways = 0;
		int32 InTheWay = 0;
		int32 Taken = 0;
		bool bBuilt = false;
	};

	/** What City stands, compiled. */
	FStood Stood(FAutomationTestBase& Test, const FDreamCityCompiledCity& City, const FString& Name)
	{
		FStood Out;
		if (!Test.TestFalse(FString::Printf(TEXT("%s compiles with the library"), *Name), City.HasErrors()))
		{
			for (const FDreamCityDiagnostic& Each : City.Diagnostics)
			{
				Test.AddInfo(Each.Message);
			}
			return Out;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		TArray<FVector> Posts;
		TArray<FTransform> Ways;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			Out.Stops += Street.IsStop() ? 1 : 0;
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				Out.Shelters += Instance.Slot == TEXT("BusShelter") ? 1 : 0;
				Out.Lamps += Instance.Slot == TEXT("Lamp") ? 1 : 0;
				if (Instance.Slot == TEXT("Lamp"))
				{
					Posts.Add(Instance.Transform.GetLocation());
				}
			}
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				Out.Screens += Street.IsStop() && Point.Tags.Contains(DreamCity::PointTags::Screen) ? 1 : 0;
				if (Street.IsStop() && Point.Tags.Contains(TEXT("boarding")))
				{
					Ways.Add(Point.Transform);
				}
			}
		}
		// A post on a shelter's way on board: 4 m along the kerb, the shelter's length, and 157 cm across it, from its open side
		// -- the point marking it turned along the street, its X along the kerb.
		Out.Ways = Ways.Num();
		for (const FTransform& Way : Ways)
		{
			for (const FVector& Post : Posts)
			{
				const FVector Local = Way.InverseTransformPosition(Post);
				Out.InTheWay += FMath::Abs(Local.X) < 200.0 && FMath::Abs(Local.Y) < 78.5 ? 1 : 0;
			}
		}
		for (const FDreamCitySettleLeft& Left : Built.Settled.Left)
		{
			if (Left.Reason == EDreamCitySettleReason::Taken)
			{
				++Out.Taken;
				Test.AddInfo(FString::Printf(TEXT("%s taken by a %s at (%.1f m, %.1f m)"), Left.Tags.IsEmpty() ? TEXT("?") : *Left.Tags[0].ToString(), *Left.What.ToString(),
					Left.At.X / 100.0, Left.At.Y / 100.0));
			}
		}
		Out.bBuilt = true;
		return Out;
	}

	/** What the city in Text stands, written to a file of the tests' to compile with the library. */
	FStood Stood(FAutomationTestBase& Test, const FString& Text, const FString& Name)
	{
		const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityTests"), TEXT("LibraryStops.dct")));
		if (!Test.TestTrue(TEXT("the city written"), FFileHelper::SaveStringToFile(Text, *File)))
		{
			return FStood();
		}
		const FAssetMeshes Meshes;
		FDreamCityProjectSources Sources;
		Sources.Meshes = &Meshes;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
		IFileManager::Get().Delete(*File);
		return Stood(Test, City, Name);
	}

	FStood Build(FAutomationTestBase& Test, const TCHAR* Settle, const TCHAR* Lots, const bool bLines)
	{
		return Stood(Test, FString(StopsCity).Replace(TEXT("{Settle}"), Settle).Replace(TEXT("{Lots}"), Lots).Replace(TEXT("{Lines}"), bLines ? Lines : TEXT("")),
			FString::Printf(TEXT("the stops' town, settled by %s,"), Settle));
	}

	/**
	 * A street whose lamps stand on the kerb, their posts 20 cm out past its line, as a city's own profile may stand them: out
	 * of the reach of what a table keeps a shelter clear of, its way on board theirs to stand on but for that way's own
	 * footprint. {Gap} between each lamp and the next.
	 */
	const TCHAR* const KerbLamps = TEXT(R"DCG(profile KerbLamps(Kit = "@dreamcity/kits/Street")
{
    Section -> split(X) "[RightWalk][Road][LeftWalk]"
    Road(Size = road.width, Scalable) -> nil
    RightWalk(Size = road.sidewalk) -> split(X) "[Path][RightVerge][Edge]"
    LeftWalk(Size = road.sidewalk) -> split(X) "[Edge][LeftVerge][Path]"
    Path(Size = 1m, Scalable) -> nil
    Edge(Size = 30cm) -> nil
    RightVerge(Size = 90cm) -> split(Y) "[Gap, RightLamp]*[Gap]"
    LeftVerge(Size = 90cm) -> split(Y) "[Gap, LeftLamp]*[Gap]"
    Gap(Size = {Gap}, Scalable) -> nil
    RightLamp(Size = 40cm) -> mesh(Kit.Lamp, Fit = None, Place = 1, Offset = (2.1m, 0, 0), Footprint = 40cm)
    LeftLamp(Size = 40cm) -> mesh(Kit.Lamp, Fit = None, Place = 0, Offset = (-2.1m, 0, 0), Mirror = true, Footprint = 40cm)
}
)DCG");

	/** The stops' town settled by East Asia's table, its collector dressed by KerbLamps and the streets either side of it and
	 *  across it by nothing; and, where {Lines} says, its two bus loops. */
	const TCHAR* const KerbCity = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";
import "@dreamcity/grammars/Kerb.dcg";

city KerbStops(Seed = 5)
{
    Settle = EastAsia;
    Boundary = rect(Size = (260m, 180m), Center = (0m, 0m));
    network {
        High  = line((-120m, 0m), (120m, 0m), Class = Kerb);
        North = line((-120m, 50m), (120m, 50m), Class = Main);
        South = line((-120m, -50m), (120m, -50m), Class = Main);
        West  = line((-100m, -50m), (-100m, 50m), Class = Main);
        East  = line((100m, -50m), (100m, 50m), Class = Main);
        class Main { Width = 12m; Sidewalk = 4.5m; Priority = 2; Corner = 6m; Crossing = 3m; }
        class Kerb { Width = 12m; Sidewalk = 4.5m; Priority = 2; Corner = 6m; Crossing = 3m; Profile = KerbLamps; }
{Lines}
    }
    district Town { Fill = none; Lots = whole; }
}
)DCT");

	/** What the kerb's town stands, its lamps Gap apart, its library read as it is. */
	FStood AtTheKerb(FAutomationTestBase& Test, const TCHAR* Gap, const bool bLines)
	{
		DreamCityTests::FFileTable Files;
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
		{
			FString Read;
			if (!Test.TestTrue(FString::Printf(TEXT("the library's %s read"), Library),
				Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library))))
			{
				return FStood();
			}
			Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
		}
		Files.Texts.Add(TEXT("Lib/grammars/Kerb.dcg"), FString(KerbLamps).Replace(TEXT("{Gap}"), Gap));
		Files.Texts.Add(TEXT("Cities/Kerb.dct"), FString(KerbCity).Replace(TEXT("{Lines}"), bLines ? Lines : TEXT("")));
		const FAssetMeshes Meshes;
		FDreamCityProjectSources Sources = DreamCityTests::SmallSources(Files);
		Sources.Meshes = &Meshes;
		return Stood(Test, DreamCity::Project::CompileCity(TEXT("Cities/Kerb.dct"), Sources),
			FString::Printf(TEXT("the kerb's town, %s between its lamps,%s"), Gap, bLines ? TEXT("") : TEXT(" with no stops,")));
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
		AddInfo(FString::Printf(TEXT("%s: %d stops, %d shelters, %d screens; %d lamps, %d with no stops, %d taken by a shelter"), Settle, With.Stops, With.Shelters, With.Screens,
			With.Lamps, Without.Lamps, With.Taken));
		TestEqual(FString::Printf(TEXT("%s: every stop dressed"), Settle), With.Stops, 8);
		TestEqual(FString::Printf(TEXT("%s: a shelter at every stop"), Settle), With.Shelters, With.Stops);
		TestEqual(FString::Printf(TEXT("%s: each shelter's four screens with it"), Settle), With.Screens, 4 * With.Shelters);
		TestEqual(FString::Printf(TEXT("%s: each shelter's way on board marked"), Settle), With.Ways, With.Shelters);
		TestEqual(FString::Printf(TEXT("%s: no lamp's post on a shelter's way on board"), Settle), With.InTheWay, 0);
		TestEqual(FString::Printf(TEXT("%s: every lamp standing as with no stops, but those a shelter took the place of, said"), Settle), With.Lamps + With.Taken, Without.Lamps);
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
		AddInfo(FString::Printf(TEXT("%s: %d stops, %d shelters, %d screens; %d lamps, %d with no stops, %d taken by a shelter"), Settle, With.Stops, With.Shelters, With.Screens,
			With.Lamps, Without.Lamps, With.Taken));
		TestEqual(FString::Printf(TEXT("%s: every stop dressed"), Settle), With.Stops, 8);
		TestEqual(FString::Printf(TEXT("%s: a shelter at every stop, before the shops' doors"), Settle), With.Shelters, With.Stops);
		TestEqual(FString::Printf(TEXT("%s: each shelter's four screens with it"), Settle), With.Screens, 4 * With.Shelters);
		TestEqual(FString::Printf(TEXT("%s: each shelter's way on board marked"), Settle), With.Ways, With.Shelters);
		TestEqual(FString::Printf(TEXT("%s: no lamp's post on a shelter's way on board"), Settle), With.InTheWay, 0);
		TestEqual(FString::Printf(TEXT("%s: every lamp standing as with no stops, but those a shelter took the place of, said"), Settle), With.Lamps + With.Taken, Without.Lamps);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryStopsNightTest, "DreamCity.Library.Stops.TheNightTownsSheltersWaysOnBoardAreClear",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryStopsNightTest::RunTest(const FString& Parameters)
{
	// The night town's main street, its lamps close by each other under East Asia's table, a stop's shelter by each of its six
	// stops: no lamp's post stands on a shelter's way on board -- the shelter slides clear where it can, and where it cannot
	// stands where one lamp alone is in its way and takes that lamp's place, said -- and every other lamp stands as it does
	// with the stops undressed.
	FString Text;
	const FString File = DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Night"));
	if (!TestTrue(TEXT("the night town read"), FFileHelper::LoadFileToString(Text, *File)))
	{
		return false;
	}
	const FStood With = Stood(*this, Text, TEXT("the night town"));
	const FStood Without = Stood(*this, Text.Replace(TEXT("Stop = BusStop;"), TEXT("")), TEXT("the night town, its stops undressed,"));
	if (!With.bBuilt || !Without.bBuilt)
	{
		return false;
	}
	AddInfo(FString::Printf(TEXT("the night town: %d stops, %d shelters; %d lamps, %d with its stops undressed, %d taken by a shelter"), With.Stops, With.Shelters, With.Lamps,
		Without.Lamps, With.Taken));
	TestEqual(TEXT("a shelter at each of its six stops"), With.Shelters, 6);
	TestEqual(TEXT("each shelter's way on board marked"), With.Ways, With.Shelters);
	TestEqual(TEXT("no lamp's post on a shelter's way on board"), With.InTheWay, 0);
	TestTrue(TEXT("a shelter takes one lamp's place at most"), With.Taken <= With.Shelters);
	TestEqual(TEXT("every lamp standing as with the stops undressed, but those a shelter took the place of, said"), With.Lamps + With.Taken, Without.Lamps);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryStopsKerbTest, "DreamCity.Library.Stops.AShelterSlidesClearOfTheLampsOnTheKerbOrTakesTheOneInItsWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryStopsKerbTest::RunTest(const FString& Parameters)
{
	// Lamps on the kerb, clear of a shelter 1.07 m back from it as East Asia's table keeps them, but on its way on board. Ten
	// metres apart, a shelter slides along the kerb to where none stands on that way, and takes no lamp's place; 2.6 m apart,
	// no 4 m it may slide leaves it a way clear of them, and it stands where one alone is in it, the nearest such place, and
	// takes that one's place, said: one lamp the fewer at each stop, and every other as with no stops.
	struct FCase
	{
		const TCHAR* Gap;
		bool bTakes;
	};
	for (const FCase& Case : { FCase{ TEXT("10m"), false }, FCase{ TEXT("2.6m"), true } })
	{
		const FStood With = AtTheKerb(*this, Case.Gap, true);
		const FStood Without = AtTheKerb(*this, Case.Gap, false);
		if (!With.bBuilt || !Without.bBuilt)
		{
			continue;
		}
		AddInfo(FString::Printf(TEXT("%s between lamps: %d stops, %d shelters, %d ways on board; %d lamps, %d with no stops, %d taken by a shelter"), Case.Gap, With.Stops,
			With.Shelters, With.Ways, With.Lamps, Without.Lamps, With.Taken));
		TestEqual(FString::Printf(TEXT("%s between lamps: every stop dressed"), Case.Gap), With.Stops, 8);
		TestEqual(FString::Printf(TEXT("%s between lamps: a shelter at every stop"), Case.Gap), With.Shelters, With.Stops);
		TestEqual(FString::Printf(TEXT("%s between lamps: each shelter's way on board marked"), Case.Gap), With.Ways, With.Shelters);
		TestEqual(FString::Printf(TEXT("%s between lamps: no lamp's post on a shelter's way on board"), Case.Gap), With.InTheWay, 0);
		TestEqual(FString::Printf(TEXT("%s between lamps: %s"), Case.Gap, Case.bTakes ? TEXT("each shelter takes one lamp's place") : TEXT("no shelter takes a lamp's place")),
			With.Taken, Case.bTakes ? With.Shelters : 0);
		TestEqual(FString::Printf(TEXT("%s between lamps: every other lamp standing as with no stops"), Case.Gap), With.Lamps + With.Taken, Without.Lamps);
	}
	return true;
}

#endif
