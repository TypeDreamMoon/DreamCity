// Copyright DreamMoon. All Rights Reserved.

// The library's cities' words (DreamCity::Words): every word each one's signs and ads write, in its face, along a line or
// upright, has a cell of its atlas of words -- none written as triangles, nothing said -- and how many there are is said.

#include "DreamCityDctCodes.h"
#include "DreamCityProject.h"
#include "DreamCityWords.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryWordsTest, "DreamCity.Library.Words.EachCitysWordsHaveRoomInItsAtlas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryWordsTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Name : { TEXT("Island"), TEXT("Medieval"), TEXT("Night"), TEXT("Wards") })
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(FString::Printf(TEXT("@dreamcity/cities/%s"), Name)));
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Name), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		int32 Upright = 0;
		TSet<FString> Faces;
		for (const FDreamCityWordCell& Cell : Built.Words.Cells)
		{
			Upright += Cell.bUpright ? 1 : 0;
			Faces.Add(FPaths::GetCleanFilename(Cell.Font));
		}
		TArray<FString> Named = Faces.Array();
		Named.Sort();
		AddInfo(FString::Printf(TEXT("%s: %d words (%d along a line, %d upright) in %d faces (%s), its atlas %d by %d, %d left"), Name, Built.Words.Cells.Num(),
			Built.Words.Cells.Num() - Upright, Upright, Faces.Num(), *FString::Join(Named, TEXT(", ")), Built.Words.Width, Built.Words.Height, Built.Words.Left.Num()));
		TestTrue(FString::Printf(TEXT("%s: every word with room, nothing said"), Name), Built.Words.Left.IsEmpty()
			&& !Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::WordsLeft; }));
	}
	return true;
}

#endif
