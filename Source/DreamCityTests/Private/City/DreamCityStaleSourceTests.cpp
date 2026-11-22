// Copyright DreamMoon. All Rights Reserved.

// A baked city knows the sources it was compiled from, each with the fingerprint of the text compiled: a source edited
// or deleted since is found, and a package is found again wherever its root is now.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStaleSourceTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStaleSourcesTest, "DreamCity.City.Project.SourcesChangedSinceTheBakeAreFound",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStaleSourcesTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	TArray<FString> Recorded;
	Data->Sources.GetKeys(Recorded);
	Recorded.Sort();
	TestEqual(TEXT("the city by its file, its grammar and kit by their packages"), FString::Join(Recorded, TEXT(" ")),
		FString(TEXT("@dreamcity/grammars/Box.dcg @dreamcity/kits/Box.dck Cities/Small.dct")));
	TestTrue(TEXT("nothing changed yet"), DreamCity::Project::ChangedSources(Data->Sources, SmallSources(Files)).IsEmpty());

	// A comment added to the grammar is a change, as the compiler cannot know it changes nothing; the kit deleted is gone.
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] += TEXT("\n// edited\n");
	Files.Texts.Remove(TEXT("Lib/kits/Box.dck"));
	const TArray<FDreamCitySourceChange> Changes = DreamCity::Project::ChangedSources(Data->Sources, SmallSources(Files));
	if (TestEqual(TEXT("two sources fell behind"), Changes.Num(), 2))
	{
		TestTrue(TEXT("the grammar changed"), Changes[0].Source == TEXT("@dreamcity/grammars/Box.dcg") && !Changes[0].bMissing
			&& Changes[0].File == TEXT("Lib/grammars/Box.dcg"));
		TestTrue(TEXT("the kit is gone"), Changes[1].Source == TEXT("@dreamcity/kits/Box.dck") && Changes[1].bMissing);
	}

	// The library moved: its packages are looked for under the root as it is now.
	FFileTable Moved;
	for (const TPair<FString, FString>& Each : SmallFiles().Texts)
	{
		Moved.Texts.Add(Each.Key.StartsWith(TEXT("Lib/")) ? TEXT("Moved/Library/") + Each.Key.Mid(4) : Each.Key, Each.Value);
	}
	FDreamCityProjectSources Elsewhere = SmallSources(Moved);
	Elsewhere.Packages.Roots[TEXT("dreamcity")] = TEXT("Moved/Library");
	TestTrue(TEXT("a moved library is still up to date"), DreamCity::Project::ChangedSources(Data->Sources, Elsewhere).IsEmpty());

	// A root no longer known leaves its packages nowhere to be found.
	FDreamCityProjectSources Rootless = SmallSources(Files);
	Rootless.Packages.Roots.Reset();
	const TArray<FDreamCitySourceChange> Lost = DreamCity::Project::ChangedSources(Data->Sources, Rootless);
	TestTrue(TEXT("packages of a root not known are gone"), Lost.Num() == 2 && Lost[0].bMissing && Lost[1].bMissing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPackageOfTest, "DreamCity.City.Project.AFileIsNamedByThePackageItLiesIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPackageOfTest::RunTest(const FString& Parameters)
{
	FDreamCityPackages Packages;
	Packages.Roots.Add(TEXT("dreamcity"), TEXT("Lib"));
	Packages.Roots.Add(TEXT("Game"), TEXT("Project/DCity"));
	Packages.Roots.Add(TEXT("inner"), TEXT("Project/DCity/vendor"));
	TestEqual(TEXT("under a root"), Packages.PackageOf(TEXT("Lib/kits/Box.dck")), FString(TEXT("@dreamcity/kits/Box.dck")));
	TestEqual(TEXT("under the deepest root that holds it"), Packages.PackageOf(TEXT("Project/DCity/vendor/grammars/A.dcg")), FString(TEXT("@inner/grammars/A.dcg")));
	TestEqual(TEXT("the project's"), Packages.PackageOf(TEXT("Project/DCity/cities/Tokyo.dct")), FString(TEXT("@Game/cities/Tokyo.dct")));
	TestEqual(TEXT("a name that only starts like a root"), Packages.PackageOf(TEXT("Library/kits/Box.dck")), FString());
	TestEqual(TEXT("under no root"), Packages.PackageOf(TEXT("Elsewhere/Island.dct")), FString());
	FString File;
	TestTrue(TEXT("and resolved back to the same file"), Packages.Resolve(Packages.PackageOf(TEXT("Lib/kits/Box.dck")), TEXT(".dck"), File)
		&& FPaths::IsSamePath(File, TEXT("Lib/kits/Box.dck")));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
