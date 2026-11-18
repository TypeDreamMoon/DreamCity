// Copyright DreamMoon. All Rights Reserved.

// A city's advertisements (City.md, Adverts): an adverts table read and its mistakes said.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "Misc/AutomationTest.h"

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

#endif
