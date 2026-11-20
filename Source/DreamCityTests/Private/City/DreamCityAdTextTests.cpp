// Copyright DreamMoon. All Rights Reserved.

// An ad's texts (Grammar.md, Adverts tables; City.md, Adverts): read and their mistakes said; laid in their boxes at one size,
// standing as they say, along a line or upright, with a rule; printed from the atlas.
// A face that says the one shape it shows.
// A face's form for upright text believed only of the same shape.
// The words a city writes, listed for a localization.

#include "DreamCityAdverts.h"
#include "DreamCityBrands.h"
#include "DreamCityBuildings.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityLettering.h"
#include "DreamCityLoc.h"
#include "DreamCityWords.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAdTextTests
{
	/** A copy of the engine's Roboto as a file face of the project's own. */
	FString LatinFace()
	{
		const FString Face = TEXT("@game/Saved/DreamCityTests/Fonts/Latin.ttf");
		const FString To = DreamCity::Lettering::FontFileOf(Face);
		if (!FPaths::FileExists(To))
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), /*Tree=*/true);
			IFileManager::Get().Copy(*To, *FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts/Roboto-Regular.ttf")));
		}
		return Face;
	}

	int32 Count(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; }).Num();
	}

	/** A table of Grid (8, 4) holding Ads. */
	FString With(const TCHAR* Ads)
	{
		return FString::Printf(TEXT("adverts T { Brands = Town; Atlas = \"/Game/T\"; Grid = (8, 4); %s }"), Ads);
	}

	/** An ad's face Size big at the origin facing +X, of the identity given. */
	FDreamCityGrammarPoint Face(const FVector2D& Size, const uint64 Identity, const EDreamCityAdLit Lit = EDreamCityAdLit::None)
	{
		FDreamCityGrammarPoint Point;
		Point.Tags = { DreamCity::Grammar::AdTag };
		Point.Transform = FTransform(FQuat::Identity, FVector::ZeroVector);
		Point.Size = Size;
		Point.Instance = FDreamCityId(EDreamCityIdKind::Instance, Identity);
		Point.Lit = Lit;
		return Point;
	}

	/** One brand whose face is the file Face. */
	TArray<FDreamCityBrand> BrandsIn(const FString& Font)
	{
		FDreamCityBrand Lumen;
		Lumen.Name = TEXT("Lumen");
		Lumen.Word = TEXT("Lumen");
		Lumen.Category = TEXT("Cafe");
		Lumen.FontPath = Font;
		return { Lumen };
	}

	/** A face's flat box of a drawn quad: where its corners stand across (Y, the face looking along +X: right is -Y) and up. */
	FBox2D FlatOf(const FDreamCityLetters& Letters)
	{
		FBox2D Out(ForceInit);
		for (const FVector& Corner : Letters.Corners)
		{
			Out += FVector2D(-Corner.Y, Corner.Z);
		}
		return Out;
	}
}

using namespace DreamCityAdTextTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdTextTableTest, "DreamCity.Adverts.ATextTableIsReadAndItsMistakesSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdTextTableTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	const FString Source = With(TEXT("ad Lumen { Cells = (0); Shape = (2, 3); Ink = \"#5D5369\"; ")
		TEXT("text Head { Box = (0.1, 0.07, 0.8, 0.19); Say = \"One line\\nAnother\"; Align = Left; Rule = Below; RuleInk = \"#C19EC9\"; RuleLength = 0.27; Leading = 1.5; } ")
		TEXT("text Name { Box = (0.25, 0.93, 0.5, 0.05); Say = Brand; Font = Bold; Ink = \"#453D51\"; } ")
		TEXT("text Up { Box = (0.8, 0.3, 0.1, 0.6); Say = (\"Down\", \"Again\"); Upright = true; Align = End; Rule = After; RuleWeight = 0.1; RuleGap = 0.2; } } ")
		TEXT("ad Lumen { Id = LumenBoard; Cells = (8); Span = (4, 1); Shape = (2, 1); text Head { Box = (0.05, 0.2, 0.4, 0.5); Say = \"Wide\"; } }"));
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Source, TEXT("T.dcg"));
	TestEqual(TEXT("read without a word said"), Read.Diagnostics.Num(), 0);
	const FDreamCityAdverts Adverts = Read.Grammars.IsEmpty() ? FDreamCityAdverts() : Read.Grammars[0].Adverts;
	if (!TestTrue(TEXT("two ads, of three texts and one"), Adverts.Ads.Num() == 2 && Adverts.Ads[0].Texts.Num() == 3 && Adverts.Ads[1].Texts.Num() == 1))
	{
		return false;
	}
	const FDreamCityAdText& Head = Adverts.Ads[0].Texts[0];
	TestTrue(TEXT("its box and its lines apart at each \\n"), Head.Name == TEXT("Head") && Head.Box.Equals(FVector4f(0.1f, 0.07f, 0.8f, 0.19f), 1e-6f)
		&& Head.Lines == TArray<FString>({ TEXT("One line"), TEXT("Another") }) && !Head.bBrand);
	TestTrue(TEXT("left its start; its rule below, its ink and length; its leading"), Head.Align == EDreamCityTextAlign::Start && Head.Rule == EDreamCityTextRule::Below
		&& Head.bRuleInk && Head.RuleInk == FColor(0xC1, 0x9E, 0xC9) && Head.RuleLength == 0.27f && Head.Leading == 1.5f && !Head.bInk);
	const FDreamCityAdText& Name = Adverts.Ads[0].Texts[1];
	TestTrue(TEXT("its brand's word, an engine face's file, its own ink"), Name.bBrand && Name.Lines.IsEmpty() && Name.Font == DreamCity::Brands::FontFile(EDreamCityBrandFont::Bold)
		&& Name.bInk && Name.Ink == FColor(0x45, 0x3D, 0x51));
	const FDreamCityAdText& Up = Adverts.Ads[0].Texts[2];
	TestTrue(TEXT("upright lines as strings, to their end, a rule after them"), Up.bUpright && Up.Lines.Num() == 2 && Up.Align == EDreamCityTextAlign::End
		&& Up.Rule == EDreamCityTextRule::After && Up.RuleWeight == 0.1f && Up.RuleGap == 0.2f);
	TestTrue(TEXT("an ad's id; one with none its brand's key"), Adverts.Ads[1].Id == TEXT("LumenBoard") && DreamCity::Adverts::KeyOf(Adverts.Ads[1]) == TEXT("LumenBoard")
		&& DreamCity::Adverts::KeyOf(Adverts.Ads[0]) == TEXT("Lumen"));

	// Its mistakes.
	const auto Said = [](const FString& Text) { return DreamCity::Dcg::Compile(Text, TEXT("Bad.dcg")).Diagnostics; };
	TestEqual(TEXT("a box outside the picture"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0.5, 0, 0.6, 0.2); Say = \"A\"; } }"))), WrongArgument), 1);
	TestEqual(TEXT("an empty line"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 1, 0.2); Say = (\"A\", \" \"); } }"))), WrongArgument), 1);
	TestEqual(TEXT("its words and texts both"), Count(Said(With(TEXT("ad A { Cells = (0); Words = (0, 0, 1, 0.2); text H { Box = (0, 0, 1, 0.2); Say = \"A\"; } }"))), WrongArgument), 1);
	TestEqual(TEXT("upright, standing left"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 0.2, 1); Say = \"A\"; Upright = true; Align = Left; } }"))), WrongArgument), 1);
	TestEqual(TEXT("along a line, a rule before it"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 1, 0.2); Say = \"A\"; Rule = Before; } }"))), WrongArgument), 1);
	TestEqual(TEXT("a face that is not"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 1, 0.2); Say = \"A\"; Font = \"@game/Nowhere/None.otf\"; } }"))), WrongArgument), 1);
	TestEqual(TEXT("a property a text has not"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 1, 0.2); Say = \"A\"; Glow = 2; } }"))), UnknownArgument), 1);
	TestEqual(TEXT("two texts of one name"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 1, 0.2); Say = \"A\"; } text H { Box = (0, 0, 1, 0.2); Say = \"B\"; } }"))), DuplicateArgument), 1);
	TestEqual(TEXT("a text of no box and nothing said"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Align = Centre; } }"))), MissingArgument), 2);
	TestEqual(TEXT("two ads of a brand with texts and no id"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 1, 0.2); Say = \"A\"; } } ad A { Cells = (1); text H { Box = (0, 0, 1, 0.2); Say = \"B\"; } }"))), AdTextKeyShared), 1);
	TestEqual(TEXT("given an id, none"), Count(Said(With(TEXT("ad A { Cells = (0); text H { Box = (0, 0, 1, 0.2); Say = \"A\"; } } ad A { Id = APoster; Cells = (1); text H { Box = (0, 0, 1, 0.2); Say = \"B\"; } }"))), AdTextKeyShared), 0);
	TestEqual(TEXT("two of a brand, one with texts: none"), Count(Said(With(TEXT("ad A { Cells = (0); } ad A { Cells = (1); text H { Box = (0, 0, 1, 0.2); Say = \"B\"; } }"))), AdTextKeyShared), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdTextLaidTest, "DreamCity.Adverts.AnAdsTextsAreLaidInTheirBoxes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdTextLaidTest::RunTest(const FString& Parameters)
{
	// A 2:3 poster on a face 120 by 180: two lines left in a box, a word upright to its end, the brand's word in the middle.
	const FString Latin = LatinFace();
	FDreamCityAdverts Table;
	Table.Brands = TEXT("Town");
	Table.Atlas = TEXT("/Game/T");
	Table.Grid = FIntPoint(8, 4);
	FDreamCityAd& Ad = Table.Ads.AddDefaulted_GetRef();
	Ad.Brand = TEXT("Lumen");
	Ad.Cells = { 0 };
	Ad.Shape = FVector2f(2.0f, 3.0f);
	Ad.Ink = FColor(0x5D, 0x53, 0x69);
	FDreamCityAdText& Two = Ad.Texts.AddDefaulted_GetRef();
	Two.Name = TEXT("Head");
	Two.Box = FVector4f(0.1f, 0.05f, 0.8f, 0.2f);
	Two.Lines = { TEXT("Happiness"), TEXT("is shared") };
	Two.Align = EDreamCityTextAlign::Start;
	FDreamCityAdText& Down = Ad.Texts.AddDefaulted_GetRef();
	Down.Name = TEXT("Up");
	Down.Box = FVector4f(0.8f, 0.3f, 0.12f, 0.6f);
	Down.Lines = { TEXT("Down") };
	Down.bUpright = true;
	Down.Align = EDreamCityTextAlign::End;
	FDreamCityAdText& Name = Ad.Texts.AddDefaulted_GetRef();
	Name.Name = TEXT("Name");
	Name.Box = FVector4f(0.25f, 0.9f, 0.5f, 0.06f);
	Name.bBrand = true;
	Name.bInk = true;
	Name.Ink = FColor(0x45, 0x3D, 0x51);
	const TArray<FDreamCityBrand> Brands = BrandsIn(Latin);
	const TArray<FDreamCityAdverts> Tables = { Table };
	const TArray<FDreamCityGrammarPoint> Points = { Face(FVector2D(120.0, 180.0), 0xAD00000000000001ull) };
	const TArray<FDreamCityAdPick> Picks = DreamCity::Adverts::Choose(Points, nullptr, Tables, Brands);
	TArray<DreamCity::Words::FWord> Words;
	TArray<FString> Pictures;
	TArray<TPair<DreamCity::Words::FWord, FString>> Texts;
	DreamCity::Adverts::WordsOf(Points, nullptr, Tables, Brands, Words, &Pictures, &Texts);
	TestTrue(TEXT("its lines and its brand's word the words its atlas is drawn of, each printed"), Words.Num() == 4 && Texts.Num() == 4
		&& Texts[0].Value == DreamCity::Words::PrintMaterial);
	const DreamCity::Words::FAtlas Atlas = DreamCity::Words::MakeAtlas(Words);
	FDreamCityAdvert Drawn;
	if (!TestTrue(TEXT("drawn"), Picks.Num() == 1 && DreamCity::Adverts::Draw(Points[0], Picks[0], Tables, Brands, Drawn, nullptr, Atlas.Cells)))
	{
		return false;
	}
	TestTrue(TEXT("no word of its brand's in the picture's material"), Drawn.Words.Corners.IsEmpty() && Drawn.WordCell.Z == 0.0f);
	if (!TestEqual(TEXT("a quad for each of its four lines"), Drawn.Texts.Num(), 4))
	{
		return false;
	}
	for (const FDreamCityLetters& Text : Drawn.Texts)
	{
		const FBox2D Flat = FlatOf(Text);
		TestTrue(TEXT("each printed, a quad of its cell, within the face, in front of the picture"), Text.Material == DreamCity::Words::PrintMaterial && Text.Cell.IsSet()
			&& Text.Corners.Num() == 6 && Flat.Min.X >= -60.01 && Flat.Max.X <= 60.01 && Flat.Min.Y >= -90.01 && Flat.Max.Y <= 90.01
			&& FMath::IsNearlyEqual(Text.Corners[0].X, DreamCity::Adverts::WordsLift, 1e-6));
	}
	// The two lines at one size: as big against their cells; the first above the second; both from the box's left.
	const auto ScaleOf = [&Atlas](const FDreamCityLetters& Text)
	{
		const FDreamCityWordCell* Cell = Atlas.Cells.FindByPredicate([&Text](const FDreamCityWordCell& Each) { return FVector4f(Each.Origin.X, Each.Origin.Y, Each.Size.X, Each.Size.Y) == Text.Cell.GetValue(); });
		if (!Cell)
		{
			return 0.0;
		}
		const FVector2D Box = DreamCity::Words::CellBox(*Cell);
		const FVector2D Run = FVector2D(FlatOf(Text).GetSize()) / Box;
		return FMath::Max(Run.X, Run.Y);
	};
	const FBox2D First = FlatOf(Drawn.Texts[0]);
	const FBox2D Second = FlatOf(Drawn.Texts[1]);
	TestTrue(FString::Printf(TEXT("the two lines at one size (%g, %g)"), ScaleOf(Drawn.Texts[0]), ScaleOf(Drawn.Texts[1])), FMath::IsNearlyEqual(ScaleOf(Drawn.Texts[0]), ScaleOf(Drawn.Texts[1]), 1e-6));
	TestTrue(TEXT("the first above the second"), First.GetCenter().Y > Second.GetCenter().Y);
	// Their quads' middles and their runs: the box's left is 0.1 of the picture, -48 cm from the middle; a line's run starts
	// there, its quad's middle half its run on.
	const double Left = -60.0 + 0.1 * 120.0;
	TestTrue(FString::Printf(TEXT("each line from the box's left (%g, %g; the box at %g)"), First.Min.X, Second.Min.X, Left), First.Min.X < Left + 1.0 && Second.Min.X < Left + 1.0
		&& FMath::Abs(First.GetCenter().X - Second.GetCenter().X) > 1.0);
	// Upright, its column within its box and to its end: its quad's foot near the box's foot.
	const FBox2D Column = FlatOf(Drawn.Texts[2]);
	const double Foot = 90.0 - (0.3 + 0.6) * 180.0;
	TestTrue(FString::Printf(TEXT("the upright word to its box's end (%g, the box's foot %g), at its right"), Column.Min.Y, Foot), Column.Min.Y < Foot + 4.0 && Column.GetCenter().X > 0.8 * 120.0 - 60.0);
	TestTrue(TEXT("the brand's word in its own ink, in the middle"), Drawn.Texts[3].Colour.IsSet() && Drawn.Texts[3].Colour->R == 0x45 && FMath::Abs(FlatOf(Drawn.Texts[3]).GetCenter().X) < 0.5);
	// On a lightbox, printed lit; on a face narrower than the picture, the box cut to what it shows and the words smaller.
	const TArray<FDreamCityGrammarPoint> Lit = { Face(FVector2D(120.0, 180.0), 0xAD00000000000001ull, EDreamCityAdLit::Back) };
	FDreamCityAdvert Lightbox;
	DreamCity::Adverts::Draw(Lit[0], Picks[0], Tables, Brands, Lightbox, nullptr, Atlas.Cells);
	TestTrue(TEXT("on a lightbox, printed lit"), Lightbox.Texts.Num() == 4 && Lightbox.Texts[0].Material == DreamCity::Words::PrintLitMaterial);
	const TArray<FDreamCityGrammarPoint> Narrow = { Face(FVector2D(82.0, 198.0), 0xAD00000000000001ull) };
	FDreamCityAdvert End;
	DreamCity::Adverts::Draw(Narrow[0], Picks[0], Tables, Brands, End, nullptr, Atlas.Cells);
	TestTrue(TEXT("narrower, its words smaller, within the face"), End.Texts.Num() >= 3 && FlatOf(End.Texts[0]).GetSize().X < First.GetSize().X && FlatOf(End.Texts[0]).Min.X >= -41.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdTextRuleTest, "DreamCity.Adverts.AnAdsRuleStandsBelowItsWords",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdTextRuleTest::RunTest(const FString& Parameters)
{
	// A line in the middle of its box, a rule below it as long as 0.27 of the picture, in its own ink; a cell of no size.
	const FString Latin = LatinFace();
	FDreamCityAdverts Table;
	Table.Brands = TEXT("Town");
	Table.Atlas = TEXT("/Game/T");
	Table.Grid = FIntPoint(8, 4);
	FDreamCityAd& Ad = Table.Ads.AddDefaulted_GetRef();
	Ad.Brand = TEXT("Lumen");
	Ad.Cells = { 0 };
	Ad.Shape = FVector2f(2.0f, 3.0f);
	FDreamCityAdText& Head = Ad.Texts.AddDefaulted_GetRef();
	Head.Name = TEXT("Head");
	Head.Box = FVector4f(0.1f, 0.1f, 0.8f, 0.1f);
	Head.Lines = { TEXT("Happiness") };
	Head.Rule = EDreamCityTextRule::Below;
	Head.bRuleInk = true;
	Head.RuleInk = FColor(0xC1, 0x9E, 0xC9);
	Head.RuleLength = 0.27f;
	const TArray<FDreamCityBrand> Brands = BrandsIn(Latin);
	const TArray<FDreamCityAdverts> Tables = { Table };
	const TArray<FDreamCityGrammarPoint> Points = { Face(FVector2D(120.0, 180.0), 0xAD00000000000002ull) };
	const TArray<FDreamCityAdPick> Picks = DreamCity::Adverts::Choose(Points, nullptr, Tables, Brands);
	const DreamCity::Words::FAtlas Atlas = DreamCity::Words::MakeAtlas({ DreamCity::Words::FWord{ TEXT("Happiness"), Latin, false } });
	FDreamCityAdvert Drawn;
	if (!TestTrue(TEXT("drawn, a line and its rule"), DreamCity::Adverts::Draw(Points[0], Picks[0], Tables, Brands, Drawn, nullptr, Atlas.Cells) && Drawn.Texts.Num() == 2))
	{
		return false;
	}
	const FDreamCityLetters& Rule = Drawn.Texts[1];
	const FBox2D Line = FlatOf(Drawn.Texts[0]);
	const FBox2D Bar = FlatOf(Rule);
	TestTrue(TEXT("solid, in its own ink"), Rule.Cell.IsSet() && Rule.Cell.GetValue() == FVector4f(0.0f, 0.0f, 0.0f, 0.0f) && Rule.Colour.IsSet() && Rule.Colour->R == 0xC1);
	TestTrue(FString::Printf(TEXT("as long as 0.27 of the picture (%g)"), Bar.GetSize().X), FMath::IsNearlyEqual(Bar.GetSize().X, 0.27 * 120.0, 0.01));
	TestTrue(TEXT("thin, below its line, in the middle as its line stands"), Bar.GetSize().Y < 2.0 && Bar.Max.Y < Line.GetCenter().Y && FMath::Abs(Bar.GetCenter().X) < 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAdShapeTest, "DreamCity.Adverts.AFaceOfAShapeTakesOnlyPicturesOfIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAdShapeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	// A 2:1 board and a 3:1 one of one brand: a 2:1 face takes either; told its shape, that one alone.
	FDreamCityAdverts Table;
	Table.Brands = TEXT("Town");
	Table.Atlas = TEXT("/Game/T");
	Table.Grid = FIntPoint(8, 4);
	FDreamCityAd& Two = Table.Ads.AddDefaulted_GetRef();
	Two.Brand = TEXT("Lumen");
	Two.Cells = { 0 };
	Two.Span = FIntPoint(4, 1);
	Two.Shape = FVector2f(2.0f, 1.0f);
	FDreamCityAd& Three = Table.Ads.AddDefaulted_GetRef();
	Three.Brand = TEXT("Lumen");
	Three.Cells = { 8 };
	Three.Span = FIntPoint(4, 1);
	Three.Shape = FVector2f(3.0f, 1.0f);
	const TArray<FDreamCityBrand> Brands = BrandsIn(LatinFace());
	const TArray<FDreamCityAdverts> Tables = { Table };
	TSet<int32> Plain;
	TSet<int32> Told;
	TSet<int32> ToldThree;
	for (uint64 Identity = 1; Identity <= 64; ++Identity)
	{
		FDreamCityGrammarPoint Point = Face(FVector2D(610.0, 305.0), 0xAD10000000000000ull + Identity);
		Plain.Add(DreamCity::Adverts::Choose({ Point }, nullptr, Tables, Brands)[0].Ad);
		Point.AdShape = FVector2f(2.0f, 1.0f);
		Told.Add(DreamCity::Adverts::Choose({ Point }, nullptr, Tables, Brands)[0].Ad);
		Point.AdShape = FVector2f(3.0f, 1.0f);
		ToldThree.Add(DreamCity::Adverts::Choose({ Point }, nullptr, Tables, Brands)[0].Ad);
	}
	TestTrue(TEXT("a 2:1 face, told nothing, takes the 3:1 too, cut"), Plain.Contains(0) && Plain.Contains(1));
	TestTrue(TEXT("told 2:1, that alone"), Told.Num() == 1 && Told.Contains(0));
	TestTrue(TEXT("told 3:1, that alone, whatever its face"), ToldThree.Num() == 1 && ToldThree.Contains(1));
	// Read from a point, kept with the face it marks; and said where it is no ad's or no shape.
	{
		using namespace DreamCityTests::Grammar;
		const FString Source = TEXT("grammar Boards(Kit = \"@dreamcity/kits/Box\")\n{\n    Lot -> extrude(6m) Mass\n    Mass -> comp(Faces) { Front: Board  Side: Wall  Back: Wall  Top: Wall }\n")
			TEXT("    Board -> point(\"ad\", Size = (9.15m, 3.05m), Offset = (0, 3m, 2cm), Shape = (3, 1))\n    Wall -> nil\n}\n");
		FDreamCityGrammarIR Grammar;
		if (CompileGrammar(*this, Source, TEXT("Boards"), Grammar))
		{
			const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Boards"), FVector2D::ZeroVector, 0.0, 1200.0, 1000.0, 600.0), Grammar, FDreamCityKit());
			TestTrue(TEXT("read, and kept with its face"), Output.Points.ContainsByPredicate([](const FDreamCityGrammarPoint& Each) { return Each.AdShape == FVector2f(3.0f, 1.0f); }));
		}
	}
	const auto Read = [](const TCHAR* Point)
	{
		return DreamCity::Dcg::Compile(FString::Printf(TEXT("grammar G(Kit = \"@dreamcity/kits/Box\")\n{\n    Lot -> %s\n}\n"), Point), TEXT("G.dcg"));
	};
	TestEqual(TEXT("on a point that is no ad"), Count(Read(TEXT("point(\"door\", Shape = (3, 1))")).Diagnostics, WrongArgument), 1);
	TestEqual(TEXT("of no shape"), Count(Read(TEXT("point(\"ad\", Size = (2m, 1m), Shape = (0, 1))")).Diagnostics, WrongArgument), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUprightFormTest, "DreamCity.Signs.AnUprightFormMustBeOfTheSameShape",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUprightFormTest::RunTest(const FString& Parameters)
{
	// DroidSansFallback's table of forms for upright text gives a comma for a full stop, as big as one: not believed, the full
	// stop written as it stands, a ring.
	const FString Droid = DreamCity::Lettering::DefaultFont();
	const FString Stops = FString() + TCHAR(0x3002) + TCHAR(0x3002);
	TArray<TArray<FVector2D>> Rings;
	DreamCity::Lettering::ShapeSignOutline(Stops, Droid, 60.0, 200.0, Rings);
	TestEqual(FString::Printf(TEXT("two full stops upright, each a ring of two contours (%d)"), Rings.Num()), Rings.Num(), 4);
	// For a closing bracket it gives the opening one's form, of the same box and outline but turned the other way: not believed,
	// the bracket turned a quarter clockwise as one running along a line is -- its bulge down, the middle of its bottom filled.
	TArray<TArray<FVector2D>> Closing;
	DreamCity::Lettering::ShapeSignOutline(FString() + TCHAR(0x4E00) + TCHAR(0xFF09), Droid, 60.0, 200.0, Closing);
	if (TestEqual(TEXT("one ring for each, the bracket's last"), Closing.Num(), 2))
	{
		FBox2D Bracket(ForceInit);
		for (const FVector2D& At : Closing.Last())
		{
			Bracket += At;
		}
		const TArray<TArray<FVector2D>> Its = { Closing.Last() };
		const FVector2D Bottom(Bracket.GetCenter().X, Bracket.Min.Y + 0.1 * Bracket.GetSize().Y);
		const FVector2D Top(Bracket.GetCenter().X, Bracket.Max.Y - 0.1 * Bracket.GetSize().Y);
		TestTrue(FString::Printf(TEXT("the closing bracket's bulge down (%s)"), *Bracket.ToString()), DreamCity::Lettering::Fills(Its, Bottom)
			&& !DreamCity::Lettering::Fills(Its, Top));
	}
	// A face whose forms are its own, moved: its full stop upright in the top right of its square, along a line at the bottom left.
	const FString Noto = TEXT("C:/Windows/Fonts/NotoSansSC-VF.ttf");
	if (FPaths::FileExists(Noto))
	{
		TArray<TArray<FVector2D>> Up;
		DreamCity::Lettering::ShapeSignOutline(FString() + TCHAR(0x4E00) + TCHAR(0x3002), Noto, 60.0, 200.0, Up);
		FBox2D Stop(ForceInit);
		for (const FVector2D& At : Up.IsEmpty() ? TArray<FVector2D>() : Up.Last())
		{
			Stop += At;
		}
		// Two characters a line each, an em of 50.4: the second's square from the middle down, its own middle at -25.2.
		TestTrue(FString::Printf(TEXT("Noto's full stop upright at the top right of its square (%s)"), *Stop.GetCenter().ToString()), Stop.bIsValid && Stop.GetCenter().X > 0.0
			&& Stop.GetCenter().Y > -25.2);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLocListTest, "DreamCity.Loc.ACitysBrandsAndAdTextsAreWrittenForDreamLoc",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLocListTest::RunTest(const FString& Parameters)
{
	const FString Source = FString(TEXT("brands Town { brand Lumen { Word = \"Lumen\"; Category = Cafe; } }\n"))
		+ With(TEXT("ad Lumen { Cells = (0); text Head { Box = (0, 0, 1, 0.2); Say = \"One \\\"line\\\"\\nTwo\"; } text Name { Box = (0, 0.9, 1, 0.1); Say = Brand; } }"));
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Source, TEXT("Ads.dcg"));
	TArray<const FDreamCityGrammarIR*> Tables;
	for (const FDreamCityGrammarIR& Each : Read.Grammars)
	{
		Tables.Add(&Each);
	}
	const TArray<DreamCity::Loc::FEntry> Entries = DreamCity::Loc::EntriesOf(Tables);
	if (!TestEqual(TEXT("its brand's word and its one text of lines of its own"), Entries.Num(), 2))
	{
		return false;
	}
	TestTrue(TEXT("the brand's, by table and brand"), Entries[0].Key == TEXT("brand.Town.Lumen") && Entries[0].Source == TEXT("Lumen") && Entries[0].Kind == TEXT("brand"));
	TestTrue(TEXT("the text's, by table, ad and text, its lines one string"), Entries[1].Key == TEXT("T.Lumen.Head") && Entries[1].Source == TEXT("One \"line\"\nTwo")
		&& Entries[1].Kind == TEXT("ad") && Entries[1].Context.ContainsByPredicate([](const TPair<FString, FString>& Each) { return Each.Key == TEXT("brand") && Each.Value == TEXT("Lumen"); }));
	const FString List = DreamCity::Loc::ListOf(TEXT("DCity/grammars/Ads.dcg"), /*bPlugin=*/true, Entries);
	TestTrue(TEXT("a list as DreamLoc reads it: escaped, its namespace, its root"), List.Contains(TEXT("\"provider\": \"DreamCity\"")) && List.Contains(TEXT("\"namespace\": \"DCity/Ads\""))
		&& List.Contains(TEXT("\"root\": \"Plugin.DreamCity\"")) && List.Contains(TEXT("\"src\": \"One \\\"line\\\"\\nTwo\"")));
	// Written beside the project's sources once, and not again while it says the same; none for a file under neither.
	const FString File = FPaths::Combine(FPaths::ProjectDir(), TEXT("Saved/DreamCityTests/Loc/Ads.dcg"));
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Intermediate/DLoc/extract/DreamCity/Saved/DreamCityTests/Loc/Ads.dcg.json"));
	IFileManager::Get().Delete(*Path);
	bool bFirst = false;
	bool bSecond = true;
	TestTrue(TEXT("written"), DreamCity::Loc::WriteList(File, Tables, &bFirst) && bFirst && FPaths::FileExists(Path));
	TestTrue(TEXT("not again"), DreamCity::Loc::WriteList(File, Tables, &bSecond) && !bSecond);
	FString Written;
	TestTrue(TEXT("of the project, no root, its source under it"), FFileHelper::LoadFileToString(Written, *Path) && !Written.Contains(TEXT("\"root\""))
		&& Written.Contains(TEXT("\"source\": \"Saved/DreamCityTests/Loc/Ads.dcg\"")));
	IFileManager::Get().Delete(*Path);
	TestFalse(TEXT("none for a file under neither"), DreamCity::Loc::WriteList(TEXT("Z:/Elsewhere/Ads.dcg"), Tables));
	return true;
}

#endif
