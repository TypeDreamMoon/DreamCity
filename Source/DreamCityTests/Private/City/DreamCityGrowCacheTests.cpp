// Copyright DreamMoon. All Rights Reserved.

// A city built again with a grow cache takes the buildings of the lots whose grammar, kit and shape are as they were, and
// comes out the same to the bit as built from nothing: unchanged, no grammar is run; with a street nudged, only on the
// lots it reaches; with a lot's height changed by hand, on that lot; with a grammar or a kit changed, on every lot that
// reads it; and a cache used for one city and then another keeps nothing of the first in the second.

#include "DreamCityLayout.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityCacheFixture.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGrowCacheTests
{
	using namespace DreamCityTests;

	/** Everything a build made of a city's lots, as bytes: their buildings, what the grammars said, and the layout. */
	TArray<uint8> BytesOf(const FDreamCityBuiltCity& Built)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		WriteStructs(Writer, Built.Buildings);
		WriteStructs(Writer, Built.Diagnostics);
		FDreamCityLayout Layout = Built.Layout;
		FDreamCityLayout::StaticStruct()->SerializeBin(Writer, &Layout);
		return Bytes;
	}

	/** How many lots the city has a grammar for. */
	int32 GrammarLots(const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built)
	{
		int32 Count = 0;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			Count += City.Grammars.Contains(Lot.Grammar) ? 1 : 0;
		}
		return Count;
	}

	/** A city built through a cache again and again, each time compared with the same build from nothing. */
	struct FBuilds
	{
		explicit FBuilds(FAutomationTestBase& InTest)
			: Test(InTest)
		{
		}

		FAutomationTestBase& Test;
		FDreamCityBuildCache Cache;

		/** Builds City through the cache, and from nothing, and says whether the two are the same to the bit. */
		FDreamCityBuiltCity Build(const FString& What, const FDreamCityCompiledCity& City, const UDreamCityOverrides* Overrides = nullptr)
		{
			FDreamCityBuiltCity Cached = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides, false, &Cache);
			const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides);
			Test.TestTrue(FString::Printf(TEXT("%s: built through the cache, the city is the same to the bit as built from nothing"), *What), BytesOf(Cached) == BytesOf(Plain));
			return Cached;
		}

		/** The lots the last build took from the cache, and grew. */
		int32 Kept() const
		{
			return Cache.Buildings.Kept;
		}

		int32 Grown() const
		{
			return Cache.Buildings.Grown;
		}
	};
}

namespace DreamCityGrowCacheTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrowCacheLibraryTest, "DreamCity.City.GrowCache.ACityBuiltAgainTakesWhatItCanAndComesOutTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrowCacheLibraryTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* City;
		const TCHAR* From;
		const TCHAR* To;
	};
	for (const FCase& Case : { FCase{ TEXT("@dreamcity/cities/Island"), TEXT("(235.3m, 27.7m)"), TEXT("(235.3m, 31.7m)") },
		FCase{ TEXT("@dreamcity/cities/Medieval"), TEXT("(190m, -25m)"), TEXT("(190m, -21m)") } })
	{
		const FDreamCityCompiledCity Before = CompileLibrary(*this, Case.City);
		const FDreamCityCompiledCity After = CompileLibrary(*this, Case.City, Case.From, Case.To);
		if (!TestFalse(*FString::Printf(TEXT("%s compiles"), Case.City), Before.HasErrors() || After.HasErrors()))
		{
			continue;
		}
		FBuilds Builds(*this);

		// From nothing every lot with a grammar is grown; unchanged, none is.
		const FDreamCityBuiltCity First = Builds.Build(FString::Printf(TEXT("%s, the first time"), Case.City), Before);
		const int32 Lots = GrammarLots(Before, First);
		TestTrue(*FString::Printf(TEXT("%s: it has lots to grow"), Case.City), Lots > 0);
		TestEqual(*FString::Printf(TEXT("%s: the first build grows every lot"), Case.City), Builds.Grown(), Lots);
		TestEqual(*FString::Printf(TEXT("%s: and takes none"), Case.City), Builds.Kept(), 0);
		Builds.Build(FString::Printf(TEXT("%s, unchanged"), Case.City), Before);
		TestEqual(*FString::Printf(TEXT("%s: unchanged, every building is taken"), Case.City), Builds.Kept(), Lots);
		TestEqual(*FString::Printf(TEXT("%s: and no grammar is run"), Case.City), Builds.Grown(), 0);

		// A point of a road moved: the lots it reaches are grown again, the rest taken.
		Builds.Build(FString::Printf(TEXT("%s, a point moved"), Case.City), After);
		AddInfo(FString::Printf(TEXT("%s with a point moved: %d buildings taken, %d grown"), Case.City, Builds.Kept(), Builds.Grown()));
		TestTrue(*FString::Printf(TEXT("%s: moved, some buildings are taken"), Case.City), Builds.Kept() > 0);
		TestTrue(*FString::Printf(TEXT("%s: moved, some are grown again"), Case.City), Builds.Grown() > 0);

		// And moved back.
		Builds.Build(FString::Printf(TEXT("%s, moved back"), Case.City), Before);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrowCacheSourcesTest, "DreamCity.City.GrowCache.AGrammarAKitOrALotChangedGrowsAgainWhatReadsIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrowCacheSourcesTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	FBuilds Builds(*this);
	FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity First = Builds.Build(TEXT("the first time"), City);
	const int32 Lots = GrammarLots(City, First);
	TestEqual(TEXT("from nothing every lot is grown"), Builds.Grown(), Lots);
	Builds.Build(TEXT("unchanged"), City);
	TestEqual(TEXT("unchanged: every building is taken"), Builds.Kept(), Lots);

	// A lot's height changed by hand: its building is another, and the others are as they were.
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	Overrides->FindOrAddLot(First.Layout.Lots[0].Id).Values.Add(TEXT("height"), 3000.0);
	Builds.Build(TEXT("a lot taller"), City, Overrides);
	TestEqual(TEXT("a lot taller: its building alone is grown again"), Builds.Grown(), 1);
	TestEqual(TEXT("a lot taller: the others are taken"), Builds.Kept(), Lots - 1);
	Overrides->Lots.Reset();
	Builds.Build(TEXT("the lot as it was"), City, Overrides);
	TestEqual(TEXT("the lot as it was: its building alone is grown again"), Builds.Grown(), 1);

	// A kit changed: its slots size the pieces, so every lot that names it reads it.
	Files.Texts[TEXT("Lib/kits/Box.dck")] = Files.Texts[TEXT("Lib/kits/Box.dck")].Replace(TEXT("Size = (3m, 3m, 20cm);"), TEXT("Size = (2m, 3m, 20cm);"));
	City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	Builds.Build(TEXT("a kit changed"), City);
	TestEqual(TEXT("a kit changed: every lot is grown again"), Builds.Grown(), Lots);

	// A grammar changed: the lots it builds are grown by the new one.
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Files.Texts[TEXT("Lib/grammars/Box.dcg")].Replace(TEXT("/Game/M_Roof"), TEXT("/Game/M_Slate"));
	City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	Builds.Build(TEXT("a grammar changed"), City);
	TestEqual(TEXT("a grammar changed: every lot is grown again"), Builds.Grown(), Lots);
	Builds.Build(TEXT("a grammar unchanged"), City);
	TestEqual(TEXT("and then none"), Builds.Grown(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrowCacheLeakTest, "DreamCity.City.GrowCache.ACacheUsedForOneCityLeaksNothingIntoAnother",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrowCacheLeakTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity Island = CompileLibrary(*this, TEXT("@dreamcity/cities/Island"));
	const FDreamCityCompiledCity Medieval = CompileLibrary(*this, TEXT("@dreamcity/cities/Medieval"));
	if (!TestFalse(TEXT("both compile"), Island.HasErrors() || Medieval.HasErrors()))
	{
		return false;
	}
	FBuilds Builds(*this);
	Builds.Build(TEXT("the island"), Island);
	Builds.Build(TEXT("the island again"), Island);
	TestEqual(TEXT("the island again: no grammar is run"), Builds.Grown(), 0);

	// Another city, the same cache: nothing of the island is in it.
	const FDreamCityBuiltCity Town = Builds.Build(TEXT("then the medieval town"), Medieval);
	TestEqual(TEXT("the medieval town takes no building of the island"), Builds.Kept(), 0);
	TestEqual(TEXT("the island is forgotten"), Builds.Cache.Buildings.Lots.Num(), GrammarLots(Medieval, Town));
	Builds.Build(TEXT("and the island once more"), Island);
	TestEqual(TEXT("the island once more takes no building of the medieval town"), Builds.Kept(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGrowCacheFieldsTest, "DreamCity.City.GrowCache.TheFingerprintCoversEveryFieldAGrammarReadsOfALot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGrowCacheFieldsTest::RunTest(const FString& Parameters)
{
	// A lot's fingerprint (DreamCityProject.cpp) puts in the fields of a lot and of its edges one by one. A field added to
	// either is one more to put there: then count it here. Of a lot's 25, its Address is not put: it is written once the lot has
	// grown, its doors met to their streets, and no grammar reads it; nor its Region and FacesRegions, which only its doors
	// read as its region shuts.
	const auto CountFields = [](const UScriptStruct* Type)
	{
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(Type); It; ++It)
		{
			++Count;
		}
		return Count;
	};
	TestEqual(TEXT("the fields of a lot"), CountFields(FDreamCityLot::StaticStruct()), 25);
	TestEqual(TEXT("the fields of an edge of a lot"), CountFields(FDreamCityLotEdge::StaticStruct()), 8);
	return true;
}
}

#endif
