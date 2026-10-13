// Copyright DreamMoon. All Rights Reserved.

// A city built again with a lot cache takes the blocks whose cutting reads what it read before, and comes out the same
// to the bit as built afresh: unchanged, every block is taken; with a point of a road moved, the blocks along it are cut
// again and the rest taken.

#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityLots.h"
#include "DreamCityProject.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotCacheTests
{
	/** The disk, but one file with a piece of its text changed. */
	class FNudged final : public IDreamCityTextFiles
	{
	public:
		FString File;
		FString From;
		FString To;

		virtual bool Read(const FString& Path, FString& OutText) const override
		{
			if (!FFileHelper::LoadFileToString(OutText, *Path))
			{
				return false;
			}
			if (!From.IsEmpty() && FPaths::IsSamePath(Path, File))
			{
				OutText.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
			}
			return true;
		}
	};

	TArray<uint8> BytesOf(FDreamCityLayout& Layout)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		FDreamCityLayout::StaticStruct()->SerializeBin(Writer, &Layout);
		return Bytes;
	}

	FDreamCityDefinition Definition(FAutomationTestBase& Test, const FString& File, const FString& From = FString(), const FString& To = FString())
	{
		FNudged Nudged;
		Nudged.File = File;
		Nudged.From = From;
		Nudged.To = To;
		FDreamCityProjectSources Sources;
		Sources.Files = &Nudged;
		FString Text;
		Test.TestTrue(TEXT("the nudge is in the city's text"), From.IsEmpty() || (FFileHelper::LoadFileToString(Text, *File) && Text.Contains(From, ESearchCase::CaseSensitive)));
		return DreamCity::Project::CompileCity(File, Sources).Definition;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotCacheTest, "DreamCity.City.LotCache.ACityBuiltAgainTakesWhatItCanAndComesOutTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotCacheTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLotCacheTests;
	struct FCase
	{
		const TCHAR* City;
		const TCHAR* From;
		const TCHAR* To;
	};
	for (const FCase& Case : { FCase{ TEXT("@dreamcity/cities/Island"), TEXT("(235.3m, 27.7m)"), TEXT("(235.3m, 31.7m)") },
		FCase{ TEXT("@dreamcity/cities/Medieval"), TEXT("(190m, -25m)"), TEXT("(190m, -21m)") } })
	{
		const FString File = DreamCity::Project::ResolveCity(Case.City);
		const FDreamCityDefinition Before = Definition(*this, File);
		const FDreamCityDefinition After = Definition(*this, File, Case.From, Case.To);

		FDreamCityLotCache Cache;
		DreamCity::BuildCity(Before, nullptr, nullptr, nullptr, &Cache);
		// The layout's later rounds, after dead ends are dropped, take the blocks the first round cut as they were.
		TestTrue(*FString::Printf(TEXT("%s: the first build cuts its blocks"), Case.City), Cache.Cut > 0);

		// Built again unchanged: every block is taken.
		FDreamCityLayout Again = DreamCity::BuildCity(Before, nullptr, nullptr, nullptr, &Cache);
		FDreamCityLayout Fresh = DreamCity::BuildCity(Before);
		TestEqual(*FString::Printf(TEXT("%s: unchanged, no block is cut again"), Case.City), Cache.Cut, 0);
		TestTrue(*FString::Printf(TEXT("%s: unchanged, the city is the same to the bit"), Case.City), BytesOf(Again) == BytesOf(Fresh));

		// A point of a road moved: the blocks it reaches are cut again, the rest taken, and the city is what it is built
		// afresh.
		FDreamCityLayout Moved = DreamCity::BuildCity(After, nullptr, nullptr, nullptr, &Cache);
		FDreamCityLayout MovedFresh = DreamCity::BuildCity(After);
		AddInfo(FString::Printf(TEXT("%s with a point moved: %d blocks taken, %d cut"), Case.City, Cache.Kept, Cache.Cut));
		TestTrue(*FString::Printf(TEXT("%s: moved, some blocks are taken"), Case.City), Cache.Kept > 0);
		TestTrue(*FString::Printf(TEXT("%s: moved, some blocks are cut again"), Case.City), Cache.Cut > 0);
		TestTrue(*FString::Printf(TEXT("%s: moved, the city is the same to the bit as built afresh"), Case.City), BytesOf(Moved) == BytesOf(MovedFresh));
		TestTrue(*FString::Printf(TEXT("%s: and the move changed it"), Case.City), BytesOf(Moved) != BytesOf(Again));
	}
	return true;
}

#endif
