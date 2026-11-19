// Copyright DreamMoon. All Rights Reserved.

// The library's cities say no more about their junctions than they do today: junctions overlapping on a road between
// them (DCT5201), roads cut off their centrelines (DCT5206) and overlaps that may not be merged (DCT5207), each at
// most as often as below. What they still say, and why, is in Docs/Roads.md; lower a count when a change takes one
// away, and never raise one to let a change through.

#include "DreamCityCity.h"
#include "DreamCityProject.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryJunctionTests
{
	struct FMost
	{
		const TCHAR* City;
		int32 Overlaps;  // DCT5201
		int32 CutOff;    // DCT5206
		int32 Unmerged;  // DCT5207
	};

	const FMost Library[] = {
		{ TEXT("@dreamcity/cities/Island"), 0, 0, 0 },
		{ TEXT("@dreamcity/cities/Medieval"), 0, 0, 0 },
	};

	/** At most how many pairs of roads that do not meet each city lays on each other (DCT5209), as Docs/Roads.md says why. */
	const TPair<const TCHAR*, int32> LyingOnEachOther[] = {
		{ TEXT("@dreamcity/cities/Island"), 1 },
		{ TEXT("@dreamcity/cities/Medieval"), 0 },
		{ TEXT("@dreamcity/cities/Night"), 0 },
		{ TEXT("@dreamcity/cities/Wards"), 0 },
	};
}

using namespace DreamCityLibraryJunctionTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryJunctionWarningsTest, "DreamCity.Library.TheCitiesJunctionWarningsOnlyGoDown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryJunctionWarningsTest::RunTest(const FString& Parameters)
{
	for (const FMost& Most : Library)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Most.City));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Most.City), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		TestFalse(FString::Printf(TEXT("%s is laid out"), Most.City), Layout.HasErrors());
		TMap<FString, int32> Said;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5201") || Diagnostic.Code == TEXT("DCT5206") || Diagnostic.Code == TEXT("DCT5207"))
			{
				++Said.FindOrAdd(Diagnostic.Code);
				AddInfo(FString::Printf(TEXT("%s: %s"), Most.City, *Diagnostic.ToString()));
			}
		}
		const int32 Overlaps = Said.FindRef(TEXT("DCT5201"));
		const int32 CutOff = Said.FindRef(TEXT("DCT5206"));
		const int32 Unmerged = Said.FindRef(TEXT("DCT5207"));
		TestTrue(FString::Printf(TEXT("%s: %d junctions overlapping on a road (DCT5201), at most %d"), Most.City, Overlaps, Most.Overlaps), Overlaps <= Most.Overlaps);
		TestTrue(FString::Printf(TEXT("%s: %d roads cut off their centrelines (DCT5206), at most %d"), Most.City, CutOff, Most.CutOff), CutOff <= Most.CutOff);
		TestTrue(FString::Printf(TEXT("%s: %d overlaps that may not be merged (DCT5207), at most %d"), Most.City, Unmerged, Most.Unmerged), Unmerged <= Most.Unmerged);
		if (Overlaps < Most.Overlaps || CutOff < Most.CutOff || Unmerged < Most.Unmerged)
		{
			AddInfo(FString::Printf(TEXT("%s says fewer than it may: lower its counts here to %d, %d and %d."), Most.City, Overlaps, CutOff, Unmerged));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryRoadsOverlapTest, "DreamCity.Library.TheCitiesRoadsLyingOnEachOtherOnlyGoDown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryRoadsOverlapTest::RunTest(const FString& Parameters)
{
	// Each pair of roads that do not meet yet lie on each other is said (DCT5209); a city says no more of them than below.
	for (const TPair<const TCHAR*, int32>& Most : LyingOnEachOther)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Most.Key));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Most.Key), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
		int32 Said = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Code == TEXT("DCT5209"))
			{
				++Said;
				AddInfo(FString::Printf(TEXT("%s: %s"), Most.Key, *Diagnostic.ToString()));
			}
		}
		TestTrue(FString::Printf(TEXT("%s: %d pairs of roads lying on each other (DCT5209), at most %d"), Most.Key, Said, Most.Value), Said <= Most.Value);
		if (Said < Most.Value)
		{
			AddInfo(FString::Printf(TEXT("%s says fewer than it may: lower its count here to %d."), Most.Key, Said));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
