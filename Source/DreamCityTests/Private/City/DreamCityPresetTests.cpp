// Copyright DreamMoon. All Rights Reserved.

// Presets: a city that takes one is the city that writes by hand what it takes, baked to the byte; what the city says itself
// stands over the preset; a preset's kit palettes paint the city's pieces; a preset no import holds, or one holding what a city
// does not say of itself, is said; and each of the library's four presets compiles the library's wards.

#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityData.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/ObjectWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPresetTests
{
	/** A preset for the small town: a kerb, a field, its road class's lanes and a surface; a class the town has not, and its
	 *  posts painted red. */
	const TCHAR* const Plain = TEXT(R"DCG(
preset Plain
{
    Kerb = 12cm;
    field Upkeep = amount(Default = 0.4);
    class Road { Lanes = 4; Profile = Nowhere; }
    class Avenue { Width = 30m; }
    surfaces { Sidewalk = "/Game/M_Pave"; }
    kit "@dreamcity/kits/Street" { palette Paint = { "/Game/Street/MI_Red" }; }
}
)DCG");

	/** The town's text with Says written where its Boundary is said, before it. */
	FString TownSaying(const FString& Town, const TCHAR* Says)
	{
		return Town.Replace(TEXT("    Boundary ="), *FString::Printf(TEXT("    %s\n    Boundary ="), Says), ESearchCase::CaseSensitive);
	}

	/** The dressed town as the files say, with the preset beside its street profiles; its city text Town. */
	DreamCityTests::FFileTable Files(const FString& Town)
	{
		DreamCityTests::FFileTable Out = DreamCityTests::DressedFiles();
		Out.Texts[TEXT("Cities/Small.dct")] = Town;
		Out.Texts[TEXT("Lib/grammars/Streets.dcg")] += Plain;
		return Out;
	}

	struct FBaked
	{
		FDreamCityCompiledCity City;
		TArray<uint8> Bytes;
		UDreamCityData* Data = nullptr;
	};

	/** The town compiled, built and baked, and its asset written to bytes -- what it was compiled from left out, a text of its
	 *  own. */
	FBaked Bake(const DreamCityTests::FFileTable& Table)
	{
		FBaked Out;
		Out.City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Table));
		if (Out.City.HasErrors())
		{
			return Out;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Out.City);
		Out.Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(Out.City, Built, *Out.Data, [](const FString& Mesh) { return Mesh == DreamCityTests::PostMesh; });
		Out.Data->Sources.Reset();
		FObjectWriter Writer(Out.Data, Out.Bytes);
		return Out;
	}

	bool Says(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; });
	}
}

using namespace DreamCityPresetTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPresetHandTest, "DreamCity.Preset.ACityThatTakesAPresetIsTheCityThatWritesItByHand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPresetHandTest::RunTest(const FString& Parameters)
{
	const FString Town = DreamCityTests::DressedFiles().Texts[TEXT("Cities/Small.dct")];
	// By hand: what the preset gives that the town does not say -- its road class's Profile it says itself, a class it has not
	// it does not make -- and the paint the preset gives the street kit, which no city's text can say, left to the kit.
	FString ByHand = TownSaying(Town, TEXT("Kerb = 12cm;\n    field Upkeep = amount(Default = 0.4);\n    surfaces { Sidewalk = \"/Game/M_Pave\"; }"));
	ByHand = ByHand.Replace(TEXT("Profile = Walks; }"), TEXT("Profile = Walks; Lanes = 4; }"), ESearchCase::CaseSensitive);
	DreamCityTests::FFileTable HandFiles = Files(ByHand);
	HandFiles.Texts[TEXT("Lib/kits/Street.dck")].ReplaceInline(TEXT("palette Paint = { \"/Game/Street/MI_Green\", \"/Game/Street/MI_Black\" };"),
		TEXT("palette Paint = { \"/Game/Street/MI_Red\" };"), ESearchCase::CaseSensitive);
	const FBaked Hand = Bake(HandFiles);
	const FBaked Taken = Bake(Files(TownSaying(Town, TEXT("Preset = Plain;"))));
	for (const FBaked* Each : { &Hand, &Taken })
	{
		for (const FDreamCityDiagnostic& Diagnostic : Each->City.Diagnostics)
		{
			if (Diagnostic.Severity != EDreamCityDiagnosticSeverity::Info)
			{
				AddInfo(Diagnostic.ToString());
			}
		}
		if (!TestFalse(TEXT("the town compiles"), Each->City.HasErrors()) || !TestNotNull(TEXT("and is baked"), Each->Data))
		{
			return false;
		}
	}
	const FDreamCityDefinition& City = Taken.City.Definition;
	TestEqual(TEXT("the preset's kerb"), City.Kerb, 12.0);
	TestTrue(TEXT("its field"), City.Fields.ContainsByPredicate([](const FDreamCityFieldDefinition& Field) { return Field.Name == TEXT("Upkeep") && Field.Default == 0.4; }));
	const FDreamCityRoadClass* Road = City.Classes.FindByPredicate([](const FDreamCityRoadClass& Class) { return Class.Name == TEXT("Road"); });
	TestTrue(TEXT("its lanes on the town's class, the town's own profile standing"), Road && Road->Street.ForwardLanes + Road->Street.BackwardLanes == 4 && Road->Profile == TEXT("Walks"));
	TestFalse(TEXT("and no class the town has not"), City.Classes.ContainsByPredicate([](const FDreamCityRoadClass& Class) { return Class.Name == TEXT("Avenue"); }));
	TestTrue(TEXT("baked, the bytes of the town written by hand"), Hand.Bytes.Num() > 0 && Hand.Bytes == Taken.Bytes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPresetSaysTest, "DreamCity.Preset.WhatACitySaysStandsAndWhatAPresetCannotGiveIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPresetSaysTest::RunTest(const FString& Parameters)
{
	const FString Town = DreamCityTests::DressedFiles().Texts[TEXT("Cities/Small.dct")];
	// The town's own kerb over the preset's.
	const FDreamCityCompiledCity Own = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"),
		DreamCityTests::SmallSources(Files(TownSaying(Town, TEXT("Preset = Plain;\n    Kerb = 20cm;")))));
	TestFalse(TEXT("the town compiles"), Own.HasErrors());
	TestEqual(TEXT("its own kerb stands"), Own.Definition.Kerb, 20.0);
	const FDreamCityKit* Street = Own.Kits.Find(TEXT("@dreamcity/kits/Street"));
	const int32 Paint = Street ? Street->FindPalette(TEXT("Paint")) : INDEX_NONE;
	TestTrue(TEXT("the preset paints the street kit's posts"), Paint != INDEX_NONE && Street->Palettes[Paint].Materials == TArray<FString>({ TEXT("/Game/Street/MI_Red") }));

	// A preset no import holds; a grammar named as one.
	const FDreamCityCompiledCity Missing = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files(TownSaying(Town, TEXT("Preset = Kyoto;")))));
	TestTrue(TEXT("a preset no import holds is said"), Says(Missing.Diagnostics, DreamCity::DctCodes::PresetNotFound) && !Missing.HasErrors());
	const FDreamCityCompiledCity Grammar = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files(TownSaying(Town, TEXT("Preset = Walks;")))));
	TestTrue(TEXT("and a profile named as one"), Says(Grammar.Diagnostics, DreamCity::DctCodes::PresetNotFound));

	// What a preset cannot hold: what the city has of its own, not of itself.
	const FDreamCityDcgResult Holding = DreamCity::Dcg::Compile(TEXT("preset P { district D { Fill = grid(Cell = (50m, 50m), Class = Road); } Kerb = 10cm; }"));
	TestTrue(TEXT("a district in a preset is said"), Says(Holding.Diagnostics, DreamCity::GrammarCodes::UnknownArgument));
	TestTrue(TEXT("and the preset kept for what it can give"), Holding.Presets.Num() == 1 && Holding.Presets[0].Text.Contains(TEXT("Kerb = 10cm;")));
	// A preset's name is its own: a grammar of that name beside it is another thing, each where it is written; two presets of
	// one name are one too many.
	const FDreamCityDcgResult Both = DreamCity::Dcg::Compile(TEXT("grammar P { Lot -> nil }\npreset P { Kerb = 10cm; }\n"));
	TestFalse(TEXT("a grammar and a preset may share a name"), Says(Both.Diagnostics, DreamCity::GrammarCodes::DuplicateName));
	TestTrue(TEXT("both kept"), Both.Find(TEXT("P")) && Both.Presets.Num() == 1 && Both.Presets[0].Name == TEXT("P"));
	TestTrue(TEXT("the grammar where it is written"), Both.GrammarPositions.FindRef(TEXT("P")).Line == 1);
	TestTrue(TEXT("and the preset where it is"), Both.PresetPositions.FindRef(TEXT("P")).Line == 2);
	const FDreamCityDcgResult Twice = DreamCity::Dcg::Compile(TEXT("preset P { Kerb = 10cm; }\npreset P { Kerb = 12cm; }\n"));
	TestTrue(TEXT("two presets of one name are said"), Says(Twice.Diagnostics, DreamCity::GrammarCodes::DuplicateName));

	// What the preset wrote that is wrong is said at its own line.
	DreamCityTests::FFileTable Wrong = Files(TownSaying(Town, TEXT("Preset = Bad;")));
	Wrong.Texts[TEXT("Lib/grammars/Streets.dcg")] += TEXT("\npreset Bad\n{\n    Kerb = 2m;\n}\n");
	const FDreamCityCompiledCity Bad = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Wrong));
	const FDreamCityDiagnostic* Said = Bad.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error; });
	int32 Lines = 0;
	for (const TCHAR Char : Wrong.Texts[TEXT("Lib/grammars/Streets.dcg")])
	{
		Lines += Char == TEXT('\n') ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("a kerb too high, said in the preset's file at its line (%s)"), Said ? *Said->ToString() : TEXT("nothing")),
		Said && Said->File.EndsWith(TEXT("Streets.dcg")) && Said->Line == Lines - 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPresetGrammarNameTest, "DreamCity.Preset.AGrammarMayBeNamedAsAPresetIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPresetGrammarNameTest::RunTest(const FString& Parameters)
{
	// The town grows its lots by a grammar of its own called Tokyo, and imports the library's street profiles, which hold a
	// preset Tokyo: the two are two things, whichever the town imports first. Its lots are grown by its own Tokyo; taking the
	// preset, it takes the library's, its lots still grown by its own.
	const FString Own = TEXT("import \"@game/grammars/Tokyo.dcg\";\n");
	const FString Library = TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n");
	for (const bool bOwnFirst : { true, false })
	{
		for (const bool bTaking : { false, true })
		{
			DreamCityTests::FFileTable Table = DreamCityTests::DressedFiles();
			FString& Town = Table.Texts[TEXT("Cities/Small.dct")];
			Town = Town.Replace(*Library, TEXT(""), ESearchCase::CaseSensitive);
			Town = (bOwnFirst ? Own + Library : Library + Own) + Town;
			Town = Town.Replace(TEXT("Grammar = Box;"), TEXT("Grammar = Tokyo;"), ESearchCase::CaseSensitive);
			if (bTaking)
			{
				Town = TownSaying(Town, TEXT("Preset = Tokyo;"));
			}
			Table.Texts[TEXT("Lib/grammars/Streets.dcg")] += TEXT("\npreset Tokyo\n{\n    Kerb = 12cm;\n}\n");
			Table.Texts.Add(TEXT("Game/grammars/Tokyo.dcg"), Table.Texts[TEXT("Lib/grammars/Box.dcg")].Replace(TEXT("grammar Box"), TEXT("grammar Tokyo"), ESearchCase::CaseSensitive));
			FDreamCityProjectSources Sources = DreamCityTests::SmallSources(Table);
			Sources.Packages.Roots.Add(TEXT("game"), TEXT("Game"));
			const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), Sources);
			const FString What = FString::Printf(TEXT("%s first%s"), bOwnFirst ? TEXT("its own") : TEXT("the library's"), bTaking ? TEXT(", taking the preset") : TEXT(""));
			const FDreamCityDiagnostic* Error = City.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error; });
			TestNull(FString::Printf(TEXT("%s: compiles (%s)"), *What, Error ? *Error->ToString() : TEXT("")), Error);
			const FDreamCityGrammarIR* Grammar = City.Grammars.Find(TEXT("Tokyo"));
			TestTrue(FString::Printf(TEXT("%s: Tokyo the grammar is its own"), *What), Grammar && Grammar->SourceFile.EndsWith(TEXT("Game/grammars/Tokyo.dcg")) && !Grammar->bSettle && !Grammar->bBrands);
			TestTrue(FString::Printf(TEXT("%s: its lots grown by it"), *What), City.Definition.Districts.ContainsByPredicate([](const FDreamCityDistrictRules& District)
			{
				return District.Grammars.ContainsByPredicate([](const TPair<FName, double>& Each) { return Each.Key == TEXT("Tokyo"); });
			}));
			if (bTaking)
			{
				TestEqual(FString::Printf(TEXT("%s: the library's preset taken"), *What), City.Definition.Kerb, 12.0);
				TestFalse(FString::Printf(TEXT("%s: and nothing said of it"), *What), Says(City.Diagnostics, DreamCity::DctCodes::PresetNotFound));
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPresetOwnTest, "DreamCity.Preset.ACitysOwnPresetHidesTheLibrarysOfItsName",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPresetOwnTest::RunTest(const FString& Parameters)
{
	// The town writes a preset Tokyo of its own, as the library's is written, and imports the library's street profiles, which
	// hold one: whichever it imports first, Preset = Tokyo takes its own, and that is said once, naming the library's. Two of the
	// town's own files each holding one are one too many, as before.
	const FString Own = TEXT("import \"@game/grammars/Presets.dcg\";\n");
	const FString Library = TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n");
	const auto Compile = [&Own, &Library](const bool bOwnFirst, const bool bTwiceOwn)
	{
		DreamCityTests::FFileTable Table = DreamCityTests::DressedFiles();
		FString& Town = Table.Texts[TEXT("Cities/Small.dct")];
		Town = Town.Replace(*Library, TEXT(""), ESearchCase::CaseSensitive);
		const FString Second = bTwiceOwn ? FString(TEXT("import \"@game/grammars/More.dcg\";\n")) : FString();
		Town = (bOwnFirst ? Own + Second + Library : Library + Own + Second) + TownSaying(Town, TEXT("Preset = Tokyo;"));
		Table.Texts[TEXT("Lib/grammars/Streets.dcg")] += TEXT("\npreset Tokyo\n{\n    Kerb = 12cm;\n}\n");
		Table.Texts.Add(TEXT("Game/grammars/Presets.dcg"), TEXT("// The town's own.\npreset Tokyo\n{\n    Kerb = 18cm;\n}\n"));
		Table.Texts.Add(TEXT("Game/grammars/More.dcg"), TEXT("preset Tokyo\n{\n    Kerb = 9cm;\n}\n"));
		FDreamCityProjectSources Sources = DreamCityTests::SmallSources(Table);
		Sources.Packages.Roots.Add(TEXT("game"), TEXT("Game"));
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), Sources);
	};
	for (const bool bOwnFirst : { true, false })
	{
		const FDreamCityCompiledCity City = Compile(bOwnFirst, false);
		const TCHAR* What = bOwnFirst ? TEXT("its own first") : TEXT("the library's first");
		TestFalse(FString::Printf(TEXT("%s: compiles"), What), City.HasErrors());
		TestEqual(FString::Printf(TEXT("%s: its own preset taken"), What), City.Definition.Kerb, 18.0);
		TArray<const FDreamCityDiagnostic*> Hidden;
		for (const FDreamCityDiagnostic& Each : City.Diagnostics)
		{
			if (Each.Code == DreamCity::DctCodes::PresetHidden)
			{
				Hidden.Add(&Each);
			}
		}
		if (TestEqual(FString::Printf(TEXT("%s: said once"), What), Hidden.Num(), 1))
		{
			const FDreamCityDiagnostic& Said = *Hidden[0];
			TestEqual(FString::Printf(TEXT("%s: as a note"), What), static_cast<int32>(Said.Severity), static_cast<int32>(EDreamCityDiagnosticSeverity::Info));
			TestTrue(FString::Printf(TEXT("%s: at its own, line 2 of its file (%s)"), What, *Said.ToString()), Said.File.EndsWith(TEXT("Game/grammars/Presets.dcg")) && Said.Line == 2);
			TestTrue(FString::Printf(TEXT("%s: naming the library's it hides"), What), Said.Message.Contains(TEXT("Streets.dcg")));
		}
	}
	for (const bool bOwnFirst : { true, false })
	{
		const FDreamCityCompiledCity Twice = Compile(bOwnFirst, true);
		TestTrue(FString::Printf(TEXT("two of its own, %s: one too many"), bOwnFirst ? TEXT("before the library's") : TEXT("after it")),
			Twice.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::DuplicateName && Each.Severity == EDreamCityDiagnosticSeverity::Error; }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPresetLibraryTest, "DreamCity.Preset.TheLibrarysFourPresetsEachDressTheWards",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPresetLibraryTest::RunTest(const FString& Parameters)
{
	FString File;
	FDreamCityPackages::Default().Resolve(TEXT("@dreamcity/cities/Wards"), TEXT(".dct"), File);
	FString Wards;
	if (!TestTrue(TEXT("the wards are there"), FFileHelper::LoadFileToString(Wards, *File)))
	{
		return false;
	}
	struct FExpected
	{
		const TCHAR* Preset;
		const TCHAR* Settle;
		bool bKeepRight;
		double Advertising;
	};
	for (const FExpected& Each : { FExpected{ TEXT("Tokyo"), TEXT("EastAsia"), false, 2.0 }, FExpected{ TEXT("NewYork"), TEXT("NYC"), true, 2.0 },
		FExpected{ TEXT("Beijing"), TEXT("EastAsia"), true, 1.0 }, FExpected{ TEXT("Shanghai"), TEXT("EastAsia"), true, 1.0 } })
	{
		DreamCityTests::FFileTable Table;
		Table.Texts.Add(File, TownSaying(Wards, *FString::Printf(TEXT("Preset = %s;"), Each.Preset)));
		FDreamCityProjectSources Sources;
		// The library's own files read from disk; the wards' from the table.
		struct FBoth final : IDreamCityTextFiles
		{
			const DreamCityTests::FFileTable* Table = nullptr;
			virtual bool Read(const FString& Path, FString& OutText) const override
			{
				return Table->Read(Path, OutText) || FFileHelper::LoadFileToString(OutText, *Path);
			}
		} Both;
		Both.Table = &Table;
		Sources.Files = &Both;
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error || Diagnostic.Code == DreamCity::DctCodes::PresetNotFound)
			{
				AddError(FString::Printf(TEXT("%s: %s"), Each.Preset, *Diagnostic.ToString()));
			}
		}
		TestEqual(FString::Printf(TEXT("%s settles the wards by its table"), Each.Preset), City.Definition.Settle, FName(Each.Settle));
		TestEqual(FString::Printf(TEXT("%s drives on its side"), Each.Preset), City.Definition.bKeepRight, Each.bKeepRight);
		const auto Declares = [&City](const TCHAR* Name, const double Default)
		{
			return City.Definition.Fields.ContainsByPredicate([Name, Default](const FDreamCityFieldDefinition& Field) { return Field.Name == Name && (Default < 0.0 || Field.Default == Default); });
		};
		TestTrue(FString::Printf(TEXT("%s says how busy with trade they are, and the wards their own upkeep"), Each.Preset), Declares(TEXT("Commerce"), -1.0) && Declares(TEXT("Upkeep"), 1.0));
		TestTrue(FString::Printf(TEXT("%s says how much it advertises, Tokyo and New York anywhere the law lets them, Beijing and Shanghai on their shops' signs alone"), Each.Preset),
			Declares(TEXT("Advertising"), Each.Advertising));
	}
	return true;
}

#endif
