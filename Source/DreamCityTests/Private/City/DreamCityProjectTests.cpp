// Copyright DreamMoon. All Rights Reserved.

// A city compiled with what it names: the .dct finds its grammars through its imports and the grammars their kits
// through their Kit, every file is fingerprinted, every lot with a grammar is built, and what cannot be found is
// reported against the file that names it.

#include "DreamCityProject.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityProjectTests
{
	class FFileTable final : public IDreamCityTextFiles
	{
	public:
		TMap<FString, FString> Texts;

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			const FString* Found = Texts.Find(File);
			if (Found)
			{
				OutText = *Found;
			}
			return Found != nullptr;
		}
	};

	const TCHAR* const SmallCity = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Small(Seed = 3)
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
        Grammar = Box;
    }
}
)DCT");

	const TCHAR* const BoxGrammar = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall -> mesh(Kit.Panel, Fit = Stretch)
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");

	const TCHAR* const BoxKit = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    Panel { Size = (3m, 3m, 20cm); }
}
)DCK");

	FFileTable SmallFiles()
	{
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Small.dct"), SmallCity);
		Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), BoxGrammar);
		Files.Texts.Add(TEXT("Lib/kits/Box.dck"), BoxKit);
		return Files;
	}

	FDreamCityProjectSources SmallSources(const FFileTable& Files)
	{
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		Sources.Packages.Roots = { { TEXT("dreamcity"), TEXT("Lib") } };
		return Sources;
	}

	const FDreamCityDiagnostic* FindDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	}
}

using namespace DreamCityProjectTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectCompileTest, "DreamCity.City.Project.ACityIsCompiledWithItsGrammarsAndKits",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectCompileTest::RunTest(const FString& Parameters)
{
	const FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestFalse(TEXT("no errors"), City.HasErrors());
	TestTrue(TEXT("the grammar it imports"), City.Grammars.Contains(TEXT("Box")));
	TestTrue(TEXT("the kit the grammar names"), City.Kits.Contains(TEXT("@dreamcity/kits/Box")));
	TestEqual(TEXT("three files read"), City.Sources.Num(), 3);
	TestEqual(TEXT("each fingerprinted"), City.Sources.FindRef(TEXT("Lib/kits/Box.dck")), DreamCity::Project::Fingerprint(BoxKit));
	if (City.HasErrors())
	{
		return false;
	}

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestFalse(TEXT("it builds"), Built.Layout.HasErrors());
	TestEqual(TEXT("a building per lot"), Built.Buildings.Num(), Built.Layout.Lots.Num());
	int32 Panels = 0;
	int32 Roofs = 0;
	int32 Empty = 0;
	for (const FDreamCityGrammarOutput& Building : Built.Buildings)
	{
		Panels += Building.Instances.Num();
		Roofs += Building.Polygons.Num();
		Empty += Building.Instances.IsEmpty() ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("%d lots built with %d panels and %d roofs, %d empty"), Built.Layout.Lots.Num(), Panels, Roofs, Empty),
		Built.Layout.Lots.Num() > 20 && Empty == 0 && Panels > Built.Layout.Lots.Num() * 4 && Roofs >= Built.Layout.Lots.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectProblemsTest, "DreamCity.City.Project.WhatCannotBeFoundIsReportedAgainstWhatNamesIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Small.dct"), FString(SmallCity).Replace(TEXT("@dreamcity/grammars/Box.dcg"), TEXT("@nowhere/Box.dcg")));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = FindDiagnostic(City.Diagnostics, PackageNotFound);
		TestTrue(TEXT("an import in no package root, against the city"), Found && Found->File == TEXT("Cities/Small.dct"));
		const FDreamCityDiagnostic* Missing = FindDiagnostic(City.Diagnostics, GrammarNotFound);
		TestTrue(TEXT("and its grammar missing, a warning"), Missing && Missing->Severity == EDreamCityDiagnosticSeverity::Warning);
	}
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Remove(TEXT("Lib/kits/Box.dck"));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = FindDiagnostic(City.Diagnostics, FileNotFound);
		TestTrue(TEXT("a kit file that is not there, against the grammar"), Found && Found->File == TEXT("Lib/grammars/Box.dcg"));
	}
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), FString(BoxGrammar).Replace(TEXT("Kit.Panel"), TEXT("Kit.Panel.Size")));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = City.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code.StartsWith(TEXT("DCG")); });
		TestTrue(TEXT("a grammar's own error, in the grammar's file at its line"), Found && Found->File == TEXT("Lib/grammars/Box.dcg") && Found->Line == 5
			&& Found->ToString().StartsWith(TEXT("Lib/grammars/Box.dcg:5:")));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
