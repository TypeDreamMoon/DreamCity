// Copyright DreamMoon. All Rights Reserved.

// A city's advertisements (City.md, Adverts): an adverts table read and its mistakes said.

#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAdvertsTests
{
	/** Two brands' posters, two versions each, and one's billboard across four cells of the row below. */
	const FString Table = FString(TEXT("adverts TownAds\n{\n"))
		+ TEXT("    Brands = Town;\n")
		+ TEXT("    Atlas  = \"/Game/Ads/T_Ads\";\n")
		+ TEXT("    Grid   = (8, 4);\n")
		+ TEXT("    Pad    = 16;\n")
		+ TEXT("    ad Lumen  { Cells = (0, 1); Shape = (2, 3); Words = (0.08, 0.05, 0.84, 0.2); Ink = \"#5A4433\"; }\n")
		+ TEXT("    ad Hana   { Cells = (2, 3); Shape = (2, 3); Words = (0.08, 0.8, 0.84, 0.15); Ink = \"#F3EFE7\"; }\n")
		+ TEXT("    ad Lumen  { Cells = (8); Span = (4, 1); Shape = (2, 1); Words = (0.05, 0.22, 0.42, 0.56); }\n")
		+ TEXT("}\n");

	int32 Count(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; }).Num();
	}

	/** A table of Grid (8, 4) holding the one ad block Ad. */
	FString With(const TCHAR* Ad)
	{
		return FString::Printf(TEXT("adverts T { Brands = Town; Atlas = \"/Game/T\"; Grid = (8, 4); %s }"), Ad);
	}

	/** The brands the tables' pictures are of. */
	const FString Brands = FString(TEXT("brands Town\n{\n"))
		+ TEXT("    brand Lumen { Category = Cafe; Colour = \"#A88452\"; Font = Bold; }\n")
		+ TEXT("    brand Hana  { Word = \"花ノ灯\"; Category = Florist; Colour = \"#A07A86\"; Font = CJK; }\n")
		+ TEXT("}\n");

	/** TownAds; OtherAds, of another brands table; OddAds, with an ad of a brand Town has not. */
	const FString MoreTables = FString(TEXT("adverts OtherAds { Brands = Elsewhere; Atlas = \"/Game/O\"; Grid = (2, 1); ad Lumen { Cells = (0); } }\n"))
		+ TEXT("adverts OddAds { Brands = Town; Atlas = \"/Game/D\"; Grid = (2, 1); ad Lumen { Cells = (0); } ad Nobody { Cells = (1); } }\n");

	/** The small town, of Town's brands, its city saying CityLines. */
	DreamCityTests::FFileTable AdFiles(const FString& CityLines)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("import \"@dreamcity/grammars/Box.dcg\";"),
			TEXT("import \"@dreamcity/grammars/Box.dcg\";\nimport \"@dreamcity/grammars/Town.dcg\";\nimport \"@dreamcity/grammars/Ads.dcg\";"));
		City = City.Replace(TEXT("    Boundary = rect("), *(CityLines + TEXT("    Boundary = rect(")));
		Files.Texts.Add(TEXT("Lib/grammars/Town.dcg"), Brands);
		Files.Texts.Add(TEXT("Lib/grammars/Ads.dcg"), Table + MoreTables);
		return Files;
	}
}

using namespace DreamCityAdvertsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdvertsTableTest, "DreamCity.Adverts.ATableIsReadAndItsMistakesSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdvertsTableTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Table, TEXT("TownAds.dcg"));
	TestEqual(TEXT("read without a word said"), Read.Diagnostics.Num(), 0);
	const FDreamCityGrammarIR* Ads = Read.Grammars.FindByPredicate([](const FDreamCityGrammarIR& Each) { return Each.Name == TEXT("TownAds"); });
	if (!TestTrue(TEXT("an adverts table"), Ads && Ads->bAdverts && Ads->Adverts.Ads.Num() == 3))
	{
		return false;
	}
	const FDreamCityAdverts& Adverts = Ads->Adverts;
	TestTrue(TEXT("whose brands, its atlas, its grid and its padding"), Adverts.Brands == TEXT("Town") && Adverts.Atlas == TEXT("/Game/Ads/T_Ads")
		&& Adverts.Grid == FIntPoint(8, 4) && Adverts.Pad == 16);
	const FDreamCityAd& Poster = Adverts.Ads[0];
	TestTrue(TEXT("a brand's versions, each in its cell"), Poster.Brand == TEXT("Lumen") && Poster.Cells == TArray<int32>({ 0, 1 }) && Poster.Span == FIntPoint(1, 1));
	TestTrue(TEXT("its shape, where its words go and their ink"), Poster.Shape == FVector2f(2.0f, 3.0f)
		&& Poster.Words.Equals(FVector4f(0.08f, 0.05f, 0.84f, 0.2f), 1e-6f) && Poster.Ink == FColor(0x5A, 0x44, 0x33));
	const FDreamCityAd& Billboard = Adverts.Ads[2];
	TestTrue(TEXT("the same brand again, a billboard across four cells"), Billboard.Brand == TEXT("Lumen") && Billboard.Cells == TArray<int32>({ 8 })
		&& Billboard.Span == FIntPoint(4, 1) && Billboard.Shape == FVector2f(2.0f, 1.0f));
	TestTrue(TEXT("ink black where it says none"), Billboard.Ink == FColor::Black);

	// Its mistakes.
	const auto Said = [](const FString& Source) { return DreamCity::Dcg::Compile(Source, TEXT("Bad.dcg")).Diagnostics; };
	TestEqual(TEXT("a property a table has not"), Count(Said(With(TEXT("Glow = 2;"))), UnknownArgument), 1);
	TestEqual(TEXT("a property an ad has not"), Count(Said(With(TEXT("ad A { Cells = (0); Glow = 2; }"))), UnknownArgument), 1);
	TestEqual(TEXT("anything but an ad"), Count(Said(With(TEXT("poster A { Cells = (0); }"))), UnknownArgument), 1);
	TestEqual(TEXT("ink not #RRGGBB"), Count(Said(With(TEXT("ad A { Cells = (0); Ink = \"#12\"; }"))), WrongArgument), 1);
	TestEqual(TEXT("words outside the picture"), Count(Said(With(TEXT("ad A { Cells = (0); Words = (0.5, 0, 0.6, 0.2); }"))), WrongArgument), 1);
	TestEqual(TEXT("a shape of nothing"), Count(Said(With(TEXT("ad A { Cells = (0); Shape = (0, 3); }"))), WrongArgument), 1);
	TestEqual(TEXT("a cell that is no whole number"), Count(Said(With(TEXT("ad A { Cells = (1.5); }"))), WrongArgument), 1);
	TestEqual(TEXT("a cell past the grid"), Count(Said(With(TEXT("ad A { Cells = (32); }"))), WrongArgument), 1);
	TestEqual(TEXT("a span off its multiple"), Count(Said(With(TEXT("ad A { Cells = (2); Span = (4, 1); }"))), WrongArgument), 1);
	TestEqual(TEXT("a span past the grid"), Count(Said(With(TEXT("ad A { Cells = (24); Span = (1, 2); }"))), WrongArgument), 1);
	TestEqual(TEXT("one cell taken twice"), Count(Said(With(TEXT("ad A { Cells = (0, 1); } ad B { Cells = (8); Span = (4, 1); } ad C { Cells = (9); }"))), DuplicateName), 1);
	TestEqual(TEXT("an ad drawn in no cell"), Count(Said(With(TEXT("ad A { Shape = (2, 3); }"))), MissingArgument), 1);
	TestEqual(TEXT("a property given twice"), Count(Said(With(TEXT("ad A { Cells = (0); Cells = (1); }"))), DuplicateArgument), 1);
	TestEqual(TEXT("no brands, no atlas, no grid"), Count(Said(TEXT("adverts T { ad A { Cells = (0); } }")), MissingArgument), 3);
	TestEqual(TEXT("a table with no name"), Count(Said(TEXT("adverts { Brands = Town; Atlas = \"/Game/T\"; Grid = (1, 1); }")), MissingArgument), 1);
	TestEqual(TEXT("a name a brands table has"), Count(Said(FString(TEXT("brands Town { brand A { Category = Cafe; } }\n")) + TEXT("adverts Town { Brands = Town; Atlas = \"/Game/T\"; Grid = (1, 1); }")), DuplicateName), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdvertsCityTest, "DreamCity.Adverts.ACityNamesItsTablesAndTheirBrandsMustBeItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdvertsCityTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const auto Compiled = [](const DreamCityTests::FFileTable& Files) { return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files)); };
	const auto Said = [&Compiled](const FString& CityLines, const TCHAR* Code) { return Count(Compiled(AdFiles(CityLines)).Diagnostics, Code); };

	const FDreamCityCompiledCity City = Compiled(AdFiles(TEXT("    Brands = Town;\n    Adverts = (TownAds, OtherAds);\n")));
	TestEqual(TEXT("a table of its brands, nothing said of it"), Count(City.Diagnostics, AdvertsNotFound), 0);
	TestEqual(TEXT("a table of another brands table said"), Count(City.Diagnostics, AdvertOfNoBrand), 1);
	TestTrue(TEXT("the tables in the order named"), City.Definition.Adverts == TArray<FName>({ TEXT("TownAds"), TEXT("OtherAds") }));
	if (TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		TestTrue(TEXT("the asset keeps its own brands' table alone"), Data->Expansion.Adverts.Num() == 1 && Data->Expansion.Adverts[0].Atlas == TEXT("/Game/Ads/T_Ads")
			&& Data->Expansion.Adverts[0].Ads.Num() == 3);
	}

	TestEqual(TEXT("a table no import holds"), Said(TEXT("    Brands = Town;\n    Adverts = Nowhere;\n"), AdvertsNotFound), 1);
	TestEqual(TEXT("a brands table named as one"), Said(TEXT("    Brands = Town;\n    Adverts = Town;\n"), AdvertsNotFound), 1);
	TestEqual(TEXT("a city of no brands"), Said(TEXT("    Adverts = TownAds;\n"), AdvertOfNoBrand), 1);
	TestEqual(TEXT("an ad of a brand the city has not"), Said(TEXT("    Brands = Town;\n    Adverts = OddAds;\n"), AdvertOfNoBrand), 1);
	TestEqual(TEXT("anything but names"), Count(Compiled(AdFiles(TEXT("    Adverts = 3;\n"))).Diagnostics, TEXT("DCT2006")), 1);
	DreamCityTests::FFileTable Built = AdFiles(TEXT("    Brands = Town;\n"));
	Built.Texts[TEXT("Cities/Small.dct")] = Built.Texts[TEXT("Cities/Small.dct")].Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = TownAds;"));
	TestTrue(TEXT("a table named for a grammar"), Compiled(Built).Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == AdvertsNotFound && Each.Severity == EDreamCityDiagnosticSeverity::Error;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdvertsFaceTest, "DreamCity.Adverts.AnAdsFaceSaysWhatItShowsAndIsNoPlace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdvertsFaceTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	const FString Source = TEXT(R"DCG(grammar Ads(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(6m) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Shop Any Lumen
    Shop  -> point("ad", Size = (1.2m, 1.8m), Offset = (0, 2m, 2cm), Ad = Shop, Lit = Back)
    Any   -> point("ad", Size = (6.1m, 3.05m), Offset = (0, 4m, 2cm))
    Lumen -> point(("ad", "screen"), Size = (1.2m, 1.8m), Offset = (0, 2m, 2cm), Ad = Lumen, Lit = Front)
    Wall  -> nil
    Roof  -> nil
}
)DCG");
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Source, TEXT("Ads"), Grammar))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeRectLot(TEXT("Ads"), FVector2D::ZeroVector, 0.0, 1200.0, 1000.0, 600.0);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	const auto Find = [&Output](const FName Rule) { return Output.Points.FindByPredicate([Rule](const FDreamCityGrammarPoint& Point) { return Point.Rule == Rule; }); };
	const FDreamCityGrammarPoint* Shop = Find(TEXT("Shop"));
	const FDreamCityGrammarPoint* Any = Find(TEXT("Any"));
	const FDreamCityGrammarPoint* Lumen = Find(TEXT("Lumen"));
	if (!TestTrue(TEXT("three faces marked"), Shop && Any && Lumen))
	{
		return false;
	}
	TestTrue(TEXT("a shop's own brand's, lit from behind, as big as it says"), Shop->Ad == EDreamCityAdChoice::Shop && Shop->Lit == EDreamCityAdLit::Back
		&& Shop->Size.Equals(FVector2D(120.0, 180.0)));
	TestTrue(TEXT("any picture, unlit, where it says neither"), Any->Ad == EDreamCityAdChoice::Any && Any->Lit == EDreamCityAdLit::None && Any->AdBrand.IsNone());
	TestTrue(TEXT("one brand's, lit from the front, a screen's face as well"), Lumen->Ad == EDreamCityAdChoice::Brand && Lumen->AdBrand == TEXT("Lumen")
		&& Lumen->Lit == EDreamCityAdLit::Front && Lumen->Tags.Contains(DreamCity::PointTags::Screen));

	// Its mistakes.
	using namespace DreamCity::GrammarCodes;
	const auto Said = [](const TCHAR* Terminal, const TCHAR* Code)
	{
		const FString Text = FString::Printf(TEXT("grammar G(Kit = \"@dreamcity/kits/Box\")\n{\n    Lot -> %s\n}\n"), Terminal);
		return Count(DreamCity::Dcg::Compile(Text, TEXT("G.dcg")).Diagnostics, Code);
	};
	TestEqual(TEXT("an ad with no size"), Said(TEXT("point(\"ad\")"), MissingArgument), 1);
	TestEqual(TEXT("Ad on a point no ad"), Said(TEXT("point(\"door\", Ad = Shop)"), WrongArgument), 1);
	TestEqual(TEXT("Lit on a point no ad"), Said(TEXT("point(\"door\", Lit = Back)"), WrongArgument), 1);
	TestEqual(TEXT("a brand by no name"), Said(TEXT("point(\"ad\", Size = (1m, 1m), Ad = \"Lumen\")"), WrongArgument), 1);
	TestEqual(TEXT("lit no way there is"), Said(TEXT("point(\"ad\", Size = (1m, 1m), Lit = Bright)"), WrongArgument), 1);

	// No place for people and vehicles to go to.
	FDreamCityPoint Face;
	Face.Tags = { DreamCity::PointTags::Ad };
	TestFalse(TEXT("an ad's face is no place"), DreamCity::Places::IsPlace(Face));
	return true;
}

#endif
