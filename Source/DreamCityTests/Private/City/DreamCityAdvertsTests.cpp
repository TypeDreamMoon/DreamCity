// Copyright DreamMoon. All Rights Reserved.

// A city's advertisements (City.md, Adverts): an adverts table read and its mistakes said.

#include "DreamCityAdverts.h"
#include "DreamCityBrands.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityBakedTown.h"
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

	/** Table read, and the brands, as the city keeps them. */
	FDreamCityAdverts ReadTable()
	{
		const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Table, TEXT("TownAds.dcg"));
		return Read.Grammars.IsEmpty() ? FDreamCityAdverts() : Read.Grammars[0].Adverts;
	}

	TArray<FDreamCityBrand> ReadBrands()
	{
		const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Brands, TEXT("Town.dcg"));
		return Read.Grammars.IsEmpty() ? TArray<FDreamCityBrand>() : Read.Grammars[0].Brands;
	}

	/** An ad's face Size wide and high at Where, facing +X, showing what Ad says. */
	FDreamCityGrammarPoint Face(const FVector& Where, const FVector2D& Size, const uint64 Identity, const EDreamCityAdChoice Ad = EDreamCityAdChoice::Any,
		const FName Brand = NAME_None, const EDreamCityAdLit Lit = EDreamCityAdLit::None)
	{
		FDreamCityGrammarPoint Point;
		Point.Tags = { DreamCity::Grammar::AdTag };
		Point.Transform = FTransform(FQuat::Identity, Where);
		Point.Size = Size;
		Point.Instance = FDreamCityId(EDreamCityIdKind::Instance, Identity);
		Point.Ad = Ad;
		Point.AdBrand = Brand;
		Point.Lit = Lit;
		return Point;
	}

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdvertsChooseTest, "DreamCity.Adverts.AnAdIsChosenFromIdentityItsShapeAndItsBrand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdvertsChooseTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Adverts;
	const TArray<FDreamCityAdverts> Tables = { ReadTable() };
	const TArray<FDreamCityBrand> Town = ReadBrands();
	if (!TestTrue(TEXT("a table and two brands"), Tables[0].Ads.Num() == 3 && Town.Num() == 2))
	{
		return false;
	}
	const FDreamCityBrand* Hana = Town.FindByPredicate([](const FDreamCityBrand& Brand) { return Brand.Name == TEXT("Hana"); });

	// Faces far apart, each of its own: a poster's, a billboard's, a shop's, one brand's, a square one, and a point no ad.
	TArray<FDreamCityGrammarPoint> Points;
	Points.Add(Face(FVector(0, 0, 200), FVector2D(120, 180), 11));
	Points.Add(Face(FVector(5000, 0, 400), FVector2D(610, 305), 12));
	Points.Add(Face(FVector(10000, 0, 200), FVector2D(116, 198), 13, EDreamCityAdChoice::Shop));
	Points.Add(Face(FVector(15000, 0, 200), FVector2D(120, 180), 14, EDreamCityAdChoice::Brand, TEXT("Lumen")));
	Points.Add(Face(FVector(20000, 0, 200), FVector2D(100, 100), 15));
	FDreamCityGrammarPoint Door = Face(FVector(25000, 0, 0), FVector2D(100, 200), 16);
	Door.Tags = { TEXT("door") };
	Points.Add(Door);
	Points.Add(Face(FVector(30000, 0, 200), FVector2D(82, 198), 17));
	const TArray<FDreamCityAdPick> Picks = Choose(Points, Hana, Tables, Town);
	const auto BrandOf = [&Tables](const FDreamCityAdPick& Pick) { return Pick.IsSet() ? Tables[0].Ads[Pick.Ad].Brand : FName(); };
	TestTrue(TEXT("a poster's face a poster"), Picks[0].IsSet() && FMath::IsNearlyEqual(ShapeOf(Tables[0], Tables[0].Ads[Picks[0].Ad]), 2.0 / 3.0));
	TestTrue(TEXT("a billboard's face the billboard"), Picks[1].IsSet() && Picks[1].Ad == 2 && Picks[1].Version == 0);
	TestTrue(TEXT("a shop's its own brand's, a shelter's 1.16 m by 1.98 m near enough a poster"), BrandOf(Picks[2]) == TEXT("Hana"));
	TestTrue(TEXT("one brand's that brand's"), BrandOf(Picks[3]) == TEXT("Lumen") && Picks[3].Ad == 0);
	TestFalse(TEXT("a square face none"), Picks[4].IsSet());
	TestFalse(TEXT("a point no ad none"), Picks[5].IsSet());
	TestTrue(TEXT("a shelter's end, 0.82 m by 1.98 m, narrower, a poster still, its middle"), Picks[6].IsSet()
		&& FMath::IsNearlyEqual(ShapeOf(Tables[0], Tables[0].Ads[Picks[6].Ad]), 2.0 / 3.0));
	TestTrue(TEXT("a version of its ad's"), Picks[0].Version >= 0 && Picks[0].Version < Tables[0].Ads[Picks[0].Ad].Cells.Num());

	// From identity alone: chosen again, the same; a face moved, or another taken away, changes no other.
	const TArray<FDreamCityAdPick> Again = Choose(Points, Hana, Tables, Town);
	bool bSame = true;
	for (int32 Index = 0; Index < Picks.Num(); ++Index)
	{
		bSame &= Picks[Index].Table == Again[Index].Table && Picks[Index].Ad == Again[Index].Ad && Picks[Index].Version == Again[Index].Version;
	}
	TestTrue(TEXT("chosen again, the same"), bSame);
	TArray<FDreamCityGrammarPoint> Fewer = Points;
	Fewer.RemoveAt(1);
	Fewer[0].Transform.SetLocation(FVector(0, 300, 200));
	const TArray<FDreamCityAdPick> Moved = Choose(Fewer, Hana, Tables, Town);
	TestTrue(TEXT("a face moved keeps its picture, the others theirs"), Moved[0].Ad == Picks[0].Ad && Moved[0].Version == Picks[0].Version
		&& Moved[1].Ad == Picks[2].Ad && Moved[2].Ad == Picks[3].Ad);
	const TArray<FDreamCityAdPick> NoShop = Choose(Points, nullptr, Tables, Town);
	TestTrue(TEXT("a shop of no brand shows any"), NoShop[2].IsSet());
	TestTrue(TEXT("no tables, nothing"), !Choose(Points, Hana, {}, Town)[0].IsSet());
	TestTrue(TEXT("no brand with words, nothing"), !Choose(Points, Hana, Tables, {})[0].IsSet());

	// Faces near one another -- a shelter's four -- each of another brand while there is one.
	TArray<FDreamCityGrammarPoint> Shelter;
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Shelter.Add(Face(FVector(0, 100 * Index, 120), FVector2D(116, 198), 100 + Index));
	}
	int32 Twins = 0;
	for (uint64 Seed = 0; Seed < 40; ++Seed)
	{
		Shelter[0].Instance.Value = 1000 + Seed * 7;
		Shelter[1].Instance.Value = 5000 + Seed * 13;
		const TArray<FDreamCityAdPick> Pair = Choose(Shelter, nullptr, Tables, Town);
		Twins += BrandOf(Pair[0]) == BrandOf(Pair[1]) ? 1 : 0;
	}
	TestEqual(TEXT("two faces side by side never one brand"), Twins, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdvertsDrawTest, "DreamCity.Adverts.AFaceShowsThePicturesMiddleAndItsBrandsWords",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdvertsDrawTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Adverts;
	const TArray<FDreamCityAdverts> Tables = { ReadTable() };
	const TArray<FDreamCityBrand> Town = ReadBrands();
	const auto UVRange = [](const FDreamCityAdvert& Advert)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Each : Advert.UVs)
		{
			Box += Each;
		}
		return Box;
	};

	// A shelter's back lightbox, 1.16 m by 1.98 m, showing Lumen's second poster: the picture's middle, all its height.
	const FDreamCityGrammarPoint Back = Face(FVector(100, 200, 125), FVector2D(116, 198), 21, EDreamCityAdChoice::Any, NAME_None, EDreamCityAdLit::Back);
	FDreamCityAdPick Pick;
	Pick.Table = 0;
	Pick.Ad = 0;
	Pick.Version = 1;
	FDreamCityAdvert Advert;
	if (!TestTrue(TEXT("drawn"), Draw(Back, Pick, Tables, Town, Advert)))
	{
		return false;
	}
	const double Part = (116.0 / 198.0) / (2.0 / 3.0);
	const FBox2D Shown = UVRange(Advert);
	TestTrue(FString::Printf(TEXT("the middle of the picture, all of its height (%s)"), *Shown.ToString()),
		Shown.Min.Equals(FVector2D(50.0 - 50.0 * Part, 0.0), 0.01) && Shown.Max.Equals(FVector2D(50.0 + 50.0 * Part, 100.0), 0.01));
	TestEqual(TEXT("two triangles"), Advert.Corners.Num(), 6);
	FBox Corners(ForceInit);
	for (const FVector& Each : Advert.Corners)
	{
		Corners += Each;
	}
	TestTrue(FString::Printf(TEXT("as big as the face, just in front of it (%s)"), *Corners.ToString()), FMath::IsNearlyEqual(Corners.Min.X, 100.0 + PictureLift, 0.01)
		&& FMath::IsNearlyEqual(Corners.Max.X, 100.0 + PictureLift, 0.01) && FMath::IsNearlyEqual(Corners.GetSize().Y, 116.0, 0.01) && FMath::IsNearlyEqual(Corners.GetSize().Z, 198.0, 0.01));
	TestTrue(TEXT("the cell it shows and the next, its span, a random of its own"), Advert.Cells == FVector2f(1.0f, 0.0f) && Advert.Span.X == 1.0f
		&& Advert.Span.Y >= 0.0f && Advert.Span.Y < 1.0f);
	TestEqual(TEXT("in its atlas's material for a lightbox"), Advert.Material, FString(TEXT("/Game/Ads/MI_Ads_Back")));

	// Its words: Lumen's, in its face, the ad's ink, lit as the lightbox is, over the top fifth of the picture, in front of it.
	TestTrue(TEXT("its words, lit, in its ink"), !Advert.Words.Corners.IsEmpty() && Advert.Words.Material == LitWordsMaterial
		&& Advert.Words.Colour.IsSet() && Advert.Words.Colour.GetValue() == FColor(0x5A, 0x44, 0x33));
	FBox Words(ForceInit);
	for (const FVector& Each : Advert.Words.Corners)
	{
		Words += Each;
	}
	TestTrue(FString::Printf(TEXT("over the top of the picture, in front of it (%s)"), *Words.ToString()), FMath::IsNearlyEqual(Words.Min.X, 100.0 + WordsLift, 0.01)
		&& Words.Min.Z > 125.0 + 99.0 - 0.25 * 198.0 && Words.Max.Z < 125.0 + 99.0 && Words.GetSize().Y < 116.0);

	// The shelter's end, 0.82 m by 1.98 m: a narrower middle. A billboard's face its picture whole. A poster, printed.
	FDreamCityAdvert End;
	Draw(Face(FVector(0, 0, 125), FVector2D(82, 198), 22), Pick, Tables, Town, End);
	const FBox2D EndShown = UVRange(End);
	TestTrue(FString::Printf(TEXT("a narrower face, a narrower middle (%s)"), *EndShown.ToString()), FMath::IsNearlyEqual(EndShown.Min.X, 50.0 - 50.0 * (82.0 / 198.0) / (2.0 / 3.0), 0.01));
	TestEqual(TEXT("printed words where it is unlit"), FString(End.Words.Material), FString(WordsMaterial));
	FDreamCityAdvert Board;
	FDreamCityAdPick Billboard;
	Billboard.Table = 0;
	Billboard.Ad = 2;
	Billboard.Version = 0;
	Draw(Face(FVector(0, 0, 500), FVector2D(610, 305), 23, EDreamCityAdChoice::Any, NAME_None, EDreamCityAdLit::Front), Billboard, Tables, Town, Board);
	TestTrue(TEXT("a billboard's face its picture whole, across four cells"), UVRange(Board).Min.Equals(FVector2D::ZeroVector, 0.01) && UVRange(Board).Max.Equals(FVector2D(100.0, 100.0), 0.01)
		&& Board.Span.X == 4.0f && Board.Cells == FVector2f(8.0f, 8.0f) && Board.Material == TEXT("/Game/Ads/MI_Ads_Front"));

	// A brand whose face cannot write its word writes it in the face that writes every script; no pick, nothing.
	FDreamCityAdPick Kana;
	Kana.Table = 0;
	Kana.Ad = 1;
	Kana.Version = 0;
	FString Missing;
	FDreamCityAdvert Florist;
	TestTrue(TEXT("Japanese written, nothing missing"), Draw(Back, Kana, Tables, Town, Florist, &Missing) && !Florist.Words.Corners.IsEmpty() && Missing.IsEmpty());
	FDreamCityAdvert None;
	TestFalse(TEXT("no pick, nothing drawn"), Draw(Back, FDreamCityAdPick(), Tables, Town, None));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdvertsBakeTest, "DreamCity.Adverts.AGrownBuildingShowsTheAdsTheBakeShowed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdvertsBakeTest::RunTest(const FString& Parameters)
{
	// The small town's fronts each a poster of its shop's brand and a square face no picture fits.
	DreamCityTests::FFileTable Files = AdFiles(TEXT("    Brands = Town;\n    Adverts = TownAds;\n"));
	FString& City = Files.Texts[TEXT("Cities/Small.dct")];
	City = City.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1, Florist: 1 };"));
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot    -> extrude(lot.height) Mass
    Mass   -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front  -> Wall Poster Square
    Wall   -> mesh(Kit.Panel, Fit = Stretch)
    Poster -> point("ad", Size = (1.2m, 1.8m), Offset = (0, 1.5m, 5cm), Ad = Shop, Lit = Back)
    Square -> point("ad", Size = (1m, 1m), Offset = (0, 4m, 5cm))
    Roof   -> poly(Material = "/Game/M_Roof")
}
)DCG");
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const FDreamCityDiagnostic* Unshown = Built.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::NoAdvert; });
	TestTrue(TEXT("the square faces said, once, with how many"), Unshown && Unshown->Severity == EDreamCityDiagnosticSeverity::Warning && Unshown->Count > 0);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return false; });

	// Each poster's face keeps its picture: of its shop's brand where its shop is one's, else any; the square ones none.
	int32 Posters = 0;
	int32 Pictured = 0;
	int32 Branded = 0;
	int32 OwnBrand = 0;
	int32 Squares = 0;
	for (const FDreamCityPoint& Point : Data->Points)
	{
		if (!Point.HasTag(DreamCity::PointTags::Ad))
		{
			continue;
		}
		if (Point.Size.X == Point.Size.Y)
		{
			Squares += Point.AdTable == INDEX_NONE && !DreamCity::Adverts::BrandOf(Data->Expansion.Adverts, Data->Expansion.Brands, Point.AdTable, Point.Ad) ? 1 : 0;
			continue;
		}
		++Posters;
		Pictured += Point.AdTable == 0 ? 1 : 0;
		const FDreamCityLot* Lot = Data->Lots.FindByPredicate([&Point](const FDreamCityLot& Each) { return Each.Id == Point.Lot; });
		const FDreamCityBrand* Shop = Lot ? DreamCity::Brands::BrandOf(*Lot, Data->Expansion.Brands) : nullptr;
		if (Shop)
		{
			++Branded;
			// What else stands on the face -- a live page over a screen -- shows the brand the asset says it shows.
			const FDreamCityBrand* Shown = DreamCity::Adverts::BrandOf(Data->Expansion.Adverts, Data->Expansion.Brands, Point.AdTable, Point.Ad);
			OwnBrand += Point.AdTable == 0 && Shown && Shown->Name == Shop->Name && Data->Expansion.Adverts[0].Ads[Point.Ad].Brand == Shop->Name ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("posters (%d), each a picture (%d)"), Posters, Pictured), Posters > 2 && Pictured == Posters);
	TestTrue(FString::Printf(TEXT("a branded shop's (%d) of its brand (%d)"), Branded, OwnBrand), Branded > 0 && OwnBrand == Branded);
	TestTrue(TEXT("square faces none"), Squares > 2);
	// Their brands' words in the city's atlas of words: drawn by the pictures' material, each corner where it falls in its
	// word's cell, the cell, and the ink; none written over them.
	TestTrue(FString::Printf(TEXT("the brands' words in the city's atlas (%d)"), Data->Expansion.Words.Num()), Data->Expansion.Words.Num() >= 2);
	const FDreamCitySurfaceMesh* Pictures = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == TEXT("/Game/Ads/MI_Ads_Back"); });
	TestTrue(TEXT("their pictures in their atlas's material, five more texture coordinates and a colour a corner"), Pictures && Pictures->ExtraUVChannels == 5
		&& Pictures->ExtraUVs.Num() == Pictures->Positions.Num() * 5 && Pictures->Colors.Num() == Pictures->Positions.Num());
	int32 InCell = 0;
	for (int32 Vertex = 0; Pictures && Vertex < Pictures->Positions.Num(); ++Vertex)
	{
		// A cell of some size: a word drawn from the atlas.
		InCell += Pictures->ExtraUVs[Vertex * 5 + 4].X > 0.0f && Pictures->ExtraUVs[Vertex * 5 + 4].Y > 0.0f ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("their corners each in their word's cell (%d)"), InCell), Pictures && InCell == Pictures->Positions.Num());
	TestFalse(TEXT("no words written over them"), Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface)
	{
		return Surface.Material == DreamCity::Adverts::LitWordsMaterial || Surface.Material == DreamCity::Adverts::WordsMaterial;
	}));

	// Its atlas holding none of them -- baked before there were atlases, or with no room -- its words are written over them.
	FDreamCityBuiltCity Wordless = Built;
	Wordless.Words = DreamCity::Words::FAtlas();
	const TStrongObjectPtr<UDreamCityData> Written(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(Compiled, Wordless, *Written, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Plain = Written->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == TEXT("/Game/Ads/MI_Ads_Back"); });
	TestTrue(TEXT("without an atlas, two more texture coordinates a corner"), Plain && Plain->ExtraUVChannels == 2 && Plain->ExtraUVs.Num() == Plain->Positions.Num() * 2
		&& Plain->Colors.IsEmpty());
	TestTrue(TEXT("without an atlas, their words lit with them"), Written->Expansion.Words.IsEmpty()
		&& Written->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == DreamCity::Adverts::LitWordsMaterial; }));

	// Grown again from the asset, lot by lot: the bake's, triangle for triangle, with an atlas and without.
	for (const UDreamCityData* Each : { Data.Get(), Written.Get() })
	{
		TArray<FDreamCitySurfaceMesh> Surfaces;
		TArray<FDreamCityInstanceGroup> Instances;
		FDreamCityBuildingTarget Whole(Surfaces, Instances);
		for (const FDreamCityLot& Lot : Each->Lots)
		{
			Whole.Add(DreamCity::GrowBuilding(Lot, Each->Expansion));
		}
		const TArray<FDreamCitySurfaceMesh> Baked = Each->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; });
		TestTrue(FString::Printf(TEXT("grown again, the bake's (%s)"), Each == Data.Get() ? TEXT("an atlas") : TEXT("none")), DreamCityTests::SameSurfaces(Surfaces, Baked));
	}
	return true;
}

#endif
