// Copyright DreamMoon. All Rights Reserved.

// The library's streets as its tables settle them: a Street's benches and bins by the stops and the crossings, read with
// near.*, and none along the rest of it; and the island settled by EastAsia, its boulevards' footpaths walked clear.

#include "DreamCityGrammarCodes.h"
#include "DreamCityNodes.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibrarySettleTests
{
	/** A square of avenues dressed by the library's Street, crossings at its junctions, a bus round it with a stop on each side
	 *  dressed by its BusStop. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";

city Gather(Seed = 12)
{
    Boundary = rect(Size = (330m, 330m), Center = (100m, 100m));
    network {
        South = line((-70m, 0m), (270m, 0m), Class = Avenue);
        North = line((-70m, 200m), (270m, 200m), Class = Avenue);
        West = line((0m, -70m), (0m, 270m), Class = Avenue);
        East = line((200m, -70m), (200m, 270m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; Profile = Street; }
        transit {
            bus Loop {
                Stop = BusStop;
                Vehicles = 2;
                stop Westside = (8m, 100m);
                stop Southside = (100m, 8m);
                stop Eastside = (192m, 100m);
                stop Northside = (100m, 192m);
            }
        }
    }
    district Market {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

using namespace DreamCityLibrarySettleTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryGatherTest, "DreamCity.Library.Settle.BinsAndBenchesGatherByStopsAndCrossings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryGatherTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files;
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
	{
		FString Read;
		TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
		Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
	}
	Files.Texts.Add(TEXT("Cities/Gather.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Gather.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityNodes Nodes(Built.Layout, City.Definition.bKeepRight);
	int32 Benches = 0;
	int32 Bins = 0;
	int32 Astray = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.Source != EDreamCityDressingSource::Street)
		{
			continue;
		}
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			const bool bBench = Instance.Slot == TEXT("Bench");
			const bool bBin = Instance.Slot == TEXT("Bin");
			if (!bBench && !bBin)
			{
				continue;
			}
			(bBench ? Benches : Bins) += 1;
			const FVector At = Instance.Transform.GetLocation();
			const double Stop = Nodes.Near(EDreamCityNear::Stop, At, 0);
			const double Crossing = Nodes.Near(EDreamCityNear::Crossing, At, 0);
			// The profile reads where its cell's middle is; the piece stands in its cell, a bench's length of it at the most.
			Astray += (bBench && (Stop < 800.0 + 200.0 || Crossing < 600.0 + 200.0)) || (bBin && Crossing < 400.0 + 100.0) ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the streets have benches and bins (%d, %d)"), Benches, Bins), Benches > 0 && Bins > 0);
	TestEqual(TEXT("a bench by a stop or a crossing, a bin by a crossing"), Astray, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryIslandSettledTest, "DreamCity.Library.Settle.TheIslandIsSettledByEastAsiaItsWalksClear",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryIslandSettledTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")));
	if (!TestFalse(TEXT("the island compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	AddInfo(Built.Settled.Summary());
	TestEqual(TEXT("settled by EastAsia"), Built.Settled.Table, FName(TEXT("EastAsia")));
	TestTrue(FString::Printf(TEXT("all of its dressing (%d pieces)"), Built.Settled.Pieces), Built.Settled.Pieces > 0);
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		if (Diagnostic.Code == DreamCity::GrammarCodes::InTheWalk || Diagnostic.Code == DreamCity::GrammarCodes::WalkTooNarrow)
		{
			AddError(FString::Printf(TEXT("a boulevard's footpath is walked clear: %s"), *Diagnostic.ToString()));
		}
	}
	return true;
}

#endif
