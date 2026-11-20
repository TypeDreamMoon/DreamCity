// Copyright DreamMoon. All Rights Reserved.

// Words in a font file of the project's own (City.md, Words; DreamCity::Lettering::IsFileFace): a brand's face written as a
// path, kept as written; what such a face lacks an error, never the default face's; its words laid in cells as wide as they
// run, the atlas grown to hold them all; and placed from their cells alone, baked and grown, with no glyph of the font read.
// A district's signs in their own face and ink.
// Dense words drawn less bold.

#include "DreamCityBrands.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityWords.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "HAL/FileManager.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFileFaceTests
{
	using namespace DreamCity::Words;

	/** A copy of one of the engine's fonts as a file face of the project's own, "@game/Saved/DreamCityTests/Fonts/<As>". */
	FString FileFace(const TCHAR* EngineFont, const TCHAR* As)
	{
		const FString Face = FString::Printf(TEXT("@game/Saved/DreamCityTests/Fonts/%s"), As);
		const FString To = DreamCity::Lettering::FontFileOf(Face);
		if (!FPaths::FileExists(To))
		{
			IFileManager::Get().MakeDirectory(*FPaths::GetPath(To), /*Tree=*/true);
			IFileManager::Get().Copy(*To, *FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts"), EngineFont));
		}
		return Face;
	}

	/** Roboto, which writes Latin and nothing else; Droid Sans Fallback, which writes Chinese and Japanese too. */
	FString LatinFace()
	{
		return FileFace(TEXT("Roboto-Regular.ttf"), TEXT("Latin.ttf"));
	}

	FString HanFace()
	{
		return FileFace(TEXT("DroidSansFallback.ttf"), TEXT("Han.ttf"));
	}

	/** Characters a word of Count of, starting at a Chinese one. */
	FString Han(const int32 Count, const int32 From = 0)
	{
		FString Out;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Out.AppendChar(static_cast<TCHAR>(0x4E00 + 37 * (From + Index)));
		}
		return Out;
	}

	/** A sign's face Size big at Where, facing +X, writing the first of its lot's words. */
	FDreamCityGrammarPoint Sign(const FVector& Where, const FVector2D& Size, const uint64 Identity = 0x5B00000000000001ull)
	{
		FDreamCityGrammarPoint Point;
		Point.Tags = { DreamCity::Grammar::SignTag };
		Point.Transform = FTransform(FQuat::Identity, Where);
		Point.Size = Size;
		Point.Instance = FDreamCityId(EDreamCityIdKind::Instance, Identity);
		return Point;
	}

	/** Where a point on a quad's plane falls in its cell, by the barycentrics of the quad's first triangle. */
	FVector2D LocalOf(TConstArrayView<FVector> Quad, TConstArrayView<FVector2D> Local, const FVector& At)
	{
		const FVector V0 = Quad[1] - Quad[0];
		const FVector V1 = Quad[2] - Quad[0];
		const FVector V2 = At - Quad[0];
		const double D00 = V0 | V0;
		const double D01 = V0 | V1;
		const double D11 = V1 | V1;
		const double D20 = V2 | V0;
		const double D21 = V2 | V1;
		const double Denominator = D00 * D11 - D01 * D01;
		const double V = (D11 * D20 - D01 * D21) / Denominator;
		const double W = (D00 * D21 - D01 * D20) / Denominator;
		return Local[0] * (1.0 - V - W) + Local[1] * V + Local[2] * W;
	}

	/** The box Triangles take in a quad's cell, by where their corners fall in it, and the box its glyphs take there, as
	 *  ShapeSign writes them in its box: the same where the quad draws what the triangles draw. */
	bool SameGlyphs(TConstArrayView<FVector> Triangles, TConstArrayView<FVector> Quad, TConstArrayView<FVector2D> UVs, const FDreamCityWordCell& Cell, FString& OutSaid)
	{
		if (Quad.Num() != 6 || UVs.Num() != 6 || Triangles.Num() < 3)
		{
			OutSaid = TEXT("no quad or no triangles");
			return false;
		}
		TArray<FVector2D> Local;
		for (const FVector2D& UV : UVs)
		{
			Local.Add(UV * 0.01);
		}
		FBox2D Bounds(ForceInit);
		for (const FVector& Corner : Triangles)
		{
			Bounds += LocalOf(Quad, Local, Corner);
		}
		const FVector2D Box = CellBox(Cell);
		TArray<FVector2D> Glyphs;
		DreamCity::Lettering::ShapeSign(Cell.Text, Cell.Font, Box.X, Box.Y, Glyphs);
		FBox2D Expected(ForceInit);
		for (const FVector2D& At : Glyphs)
		{
			Expected += FVector2D((At.X + 0.5 * Box.X) / Box.X, (0.5 * Box.Y - At.Y) / Box.Y);
		}
		OutSaid = FString::Printf(TEXT("%s to %s, its cell's %s to %s"), *Bounds.Min.ToString(), *Bounds.Max.ToString(), *Expected.Min.ToString(), *Expected.Max.ToString());
		return Bounds.bIsValid && Expected.bIsValid && Bounds.Min.Equals(Expected.Min, 0.003) && Bounds.Max.Equals(Expected.Max, 0.003);
	}
}

using namespace DreamCityFileFaceTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFileFaceReadTest, "DreamCity.Signs.Brands.AFaceMayBeAFileOfTheProjects",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFileFaceReadTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	const FString Latin = LatinFace();
	TestTrue(TEXT("a face under the project or the plugin is a file face; an engine face's file is not"), DreamCity::Lettering::IsFileFace(Latin)
		&& DreamCity::Lettering::IsFileFace(TEXT("@dreamcity/Fonts/A.otf")) && !DreamCity::Lettering::IsFileFace(DreamCity::Brands::FontFile(EDreamCityBrandFont::Bold)));
	TestTrue(TEXT("read from under the project"), FPaths::IsSamePath(DreamCity::Lettering::FontFileOf(Latin), FPaths::Combine(FPaths::ProjectDir(), TEXT("Saved/DreamCityTests/Fonts/Latin.ttf")))
		&& DreamCity::Lettering::CanRead(Latin));
	FString Why;
	TestTrue(TEXT("a file face there that holds a font"), DreamCity::Lettering::CheckFileFace(Latin, Why));
	TestTrue(TEXT("none where there is no file"), !DreamCity::Lettering::CheckFileFace(TEXT("@game/Nowhere/None.otf"), Why) && Why.Contains(TEXT("there is no file")));
	TestTrue(TEXT("none of a file that is no font's"), !DreamCity::Lettering::CheckFileFace(TEXT("@game/Saved/DreamCityTests/Fonts/Latin.txt"), Why) && Why.Contains(TEXT(".ttf")));
	TestTrue(TEXT("none of a path of a machine's"), !DreamCity::Lettering::CheckFileFace(DreamCity::Lettering::FontFileOf(Latin), Why) && Why.Contains(TEXT("@game/")));

	// A brands table names it as a path: kept as written; a path to nothing said.
	const FString Table = FString::Printf(TEXT("brands T\n{\n    brand Lumen { Category = Cafe; Font = \"%s\"; }\n    brand Gone { Category = Cafe; Font = \"@game/Nowhere/None.otf\"; }\n    brand Plain { Category = Cafe; Font = Bold; }\n}\n"), *Latin);
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Table, TEXT("T.dcg"));
	TestEqual(TEXT("the path to nothing said, once"), Read.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == WrongArgument; }).Num(), 1);
	const TArray<FDreamCityBrand> Brands = Read.Grammars.IsEmpty() ? TArray<FDreamCityBrand>() : Read.Grammars[0].Brands;
	if (TestEqual(TEXT("three brands"), Brands.Num(), 3))
	{
		TestTrue(TEXT("its face the file as written"), Brands[0].FontPath == Latin && DreamCity::Brands::FaceOf(Brands[0]) == Latin);
		TestTrue(TEXT("an engine face's as it was"), Brands[2].FontPath.IsEmpty() && DreamCity::Brands::FaceOf(Brands[2]) == DreamCity::Brands::FontFile(EDreamCityBrandFont::Bold));
	}
	// Never read to choose another for what it lacks: its words in it, whatever they are.
	TestEqual(TEXT("a file face writes its brand's word, whatever it is"), DreamCity::Lettering::FaceFor(Han(3), TEXT("@game/Nowhere/None.otf")), FString(TEXT("@game/Nowhere/None.otf")));
	TestEqual(TEXT("what it lacks, each once"), DreamCity::Lettering::MissingOf(TEXT("Inn ") + Han(2) + Han(1), Latin), Han(2));

	// Its word's cell keeps the face as written, and its advance; shaped by the engine in it, its line names it so.
	const FAtlas Atlas = MakeAtlas({ FWord{ TEXT("Inn"), Latin, false } });
	TestTrue(TEXT("its cell keeps the face as written, and how far it runs"), Atlas.Cells.Num() == 1 && Atlas.Cells[0].Font == Latin && Atlas.Cells[0].Advance > 1.0f
		&& Atlas.Cells[0].Advance < 2.0f);
#if WITH_EDITOR
	const TArray<FDreamCityShapedLine> Shaped = DreamCity::Lettering::ShapeWithEngine({ { TEXT("Inn"), Latin } });
	TestTrue(TEXT("shaped by the engine, its line naming the face as written"), Shaped.Num() == 1 && Shaped[0].Font == Latin && !Shaped[0].Glyphs.IsEmpty());
#endif
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFileFaceLackingTest, "DreamCity.Signs.Brands.AFileFaceLackingACharacterIsAnError",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFileFaceLackingTest::RunTest(const FString& Parameters)
{
	// A town whose signs of no brand are in a face of Latin, writing a Chinese word among others: said, an error, naming it and
	// what it lacks; nothing of it in the default face. The words it has laid from their cells.
	const FString Latin = LatinFace();
	const FString Word = Han(2);
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	FString& City = Files.Texts[TEXT("Cities/Small.dct")];
	City = City.Replace(TEXT("    Boundary = rect("), *FString::Printf(TEXT("    SignWords = (\"Inn\", \"%s\");\n    SignFont = \"%s\";\n    Boundary = rect("), *Word, *Latin));
	FString Rules;
	FString Signs;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		Signs += FString::Printf(TEXT(" S%d"), Index);
		Rules += FString::Printf(TEXT("    S%d -> point(\"sign\", Size = (2m, 50cm), Offset = (0, %dcm, 5cm), Word = %d)\n"), Index, 100 + 60 * Index, Index);
	}
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = FString::Printf(TEXT("grammar Box(Kit = \"@dreamcity/kits/Box\")\n{\n")
		TEXT("    Lot   -> extrude(lot.height) Mass\n")
		TEXT("    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }\n")
		TEXT("    Front -> Wall%s\n")
		TEXT("    Wall  -> mesh(Kit.Panel, Fit = Stretch)\n")
		TEXT("    Roof  -> poly(Material = \"/Game/M_Roof\")\n%s}\n"), *Signs, *Rules);
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), Compiled.HasErrors()) || !TestEqual(TEXT("its signs' face the file as written"), Compiled.Definition.SignFont, Latin))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const FDreamCityDiagnostic* Said = Built.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::WordsUnwritten; });
	TestTrue(FString::Printf(TEXT("said, an error, naming the word and what its face lacks: %s"), Said ? *Said->Message : TEXT("nothing")),
		Said && Said->Severity == EDreamCityDiagnosticSeverity::Error && Said->Count == 1 && Said->Message.Contains(FString::Printf(TEXT("\"%s\""), *Word))
		&& Said->Message.Contains(TEXT("no glyph for")));
	TestFalse(TEXT("not said as words written as triangles"), Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::WordsLeft; }));
	const FDreamCityWordCell* Inn = Built.Words.Cells.FindByPredicate([&Latin](const FDreamCityWordCell& Cell) { return Cell.Text == TEXT("Inn") && Cell.Font == Latin; });
	TestTrue(TEXT("the word it has laid in its face, how far it runs kept"), Inn && Inn->Advance > 0.0f);

	// Baked, its signs are quads of their cells; the word it lacks drawn as nothing at all, no triangles of any face.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return false; });
	const bool bTriangles = Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.bLetters && Surface.ExtraUVChannels == 0; });
	const bool bQuads = Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.bLetters && Surface.ExtraUVChannels == 2; });
	TestTrue(TEXT("its words quads, none triangles"), bQuads && !bTriangles);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignStyleTest, "DreamCity.Signs.ADistrictWritesItsSignsInItsOwnFaceAndInk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignStyleTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	// The city's face and ink, and a district's own over them; a district of words alone takes the city's face.
	const FString Latin = LatinFace();
	const FDreamCityId Old(EDreamCityIdKind::District, 0x0D00000000000001ull);
	const FDreamCityId Plain(EDreamCityIdKind::District, 0x0D00000000000002ull);
	TArray<FDreamCitySignWords> SignWords;
	FDreamCitySignWords& City = SignWords.AddDefaulted_GetRef();
	City.Words = { TEXT("Inn") };
	City.Font = DreamCity::Brands::FontFile(EDreamCityBrandFont::Bold);
	City.bInk = true;
	City.Ink = FColor(0x30, 0x30, 0x30);
	FDreamCitySignWords& Own = SignWords.AddDefaulted_GetRef();
	Own.District = Old;
	Own.Font = Latin;
	Own.bInk = true;
	Own.Ink = FColor(0x3F, 0x3A, 0x36);
	FDreamCitySignWords& WordsAlone = SignWords.AddDefaulted_GetRef();
	WordsAlone.District = Plain;
	WordsAlone.Words = { TEXT("Tea") };
	FDreamCityLot InOld;
	InOld.District = Old;
	InOld.Seed = 3;
	FDreamCityLot InPlain;
	InPlain.District = Plain;
	FDreamCityLot Elsewhere;
	TestTrue(TEXT("a district's own face and ink"), DreamCity::SignFontFor(SignWords, InOld) == Latin && DreamCity::SignInkFor(SignWords, InOld) == TOptional<FColor>(Own.Ink));
	TestTrue(TEXT("a district of words alone, the city's face and ink, its own words"), DreamCity::SignFontFor(SignWords, InPlain) == City.Font
		&& DreamCity::SignInkFor(SignWords, InPlain) == TOptional<FColor>(City.Ink) && DreamCity::SignWordsFor(SignWords, InPlain)[0] == TEXT("Tea"));
	TestTrue(TEXT("a district of none, the city's; and with nothing said, the default face and no ink"), DreamCity::SignFontFor(SignWords, Elsewhere) == City.Font
		&& DreamCity::SignFontFor({}, Elsewhere) == DreamCity::Lettering::DefaultFont() && !DreamCity::SignInkFor({}, Elsewhere).IsSet());

	// A sign of no brand in the style's face and ink; a brand's in its own.
	const TArray<FDreamCityGrammarPoint> Points = { Sign(FVector(100.0, 0.0, 300.0), FVector2D(200.0, 50.0)) };
	const DreamCity::FDreamCitySignStyle Style{ DreamCity::SignFontFor(SignWords, InOld), DreamCity::SignInkFor(SignWords, InOld) };
	TArray<DreamCity::Words::FWord> Wanted;
	DreamCity::SignWordsOf(InOld, Points, DreamCity::SignWordsFor(SignWords, InOld), {}, Wanted, nullptr, Style);
	TestTrue(TEXT("its word in the district's face"), Wanted.Num() == 1 && Wanted[0].Font == Latin);
	const FAtlas Atlas = MakeAtlas(Wanted);
	const TArray<FDreamCityLetters> Letters = DreamCity::LetterSigns(InOld, Points, DreamCity::SignWordsFor(SignWords, InOld), {}, nullptr, Atlas.Cells, {}, Style);
	TestTrue(TEXT("painted in the district's ink, a random of the sign's own its alpha"), Letters.Num() == 1 && Letters[0].Colour.IsSet()
		&& Letters[0].Colour->R == Own.Ink.R && Letters[0].Colour->G == Own.Ink.G && Letters[0].Colour->B == Own.Ink.B);
	const TArray<FDreamCityLetters> Unstyled = DreamCity::LetterSigns(InOld, Points, DreamCity::SignWordsFor(SignWords, InOld), {});
	TestTrue(TEXT("with no style, as it was: no ink of its own"), Unstyled.Num() == 1 && !Unstyled[0].Colour.IsSet());

	// Read from a city and its districts, and kept in its asset.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	FString& Dct = Files.Texts[TEXT("Cities/Small.dct")];
	Dct = Dct.Replace(TEXT("    Boundary = rect("), *FString::Printf(TEXT("    SignWords = (\"Inn\");\n    SignFont = Bold;\n    SignInk = \"#303030\";\n    Boundary = rect(")));
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	TestTrue(TEXT("read: an engine face by name, its file; the ink"), !Compiled.HasErrors() && Compiled.Definition.SignFont == City.Font
		&& Compiled.Definition.SignInk == TOptional<FColor>(City.Ink));
	const TArray<FDreamCitySignWords> Kept = DreamCity::Project::SignWordsOf(Compiled, FDreamCityLayout());
	TestTrue(TEXT("kept as the city's"), Kept.Num() == 1 && Kept[0].Font == City.Font && Kept[0].bInk && Kept[0].Ink == City.Ink);
	FString& Bad = Files.Texts[TEXT("Cities/Small.dct")];
	Bad = Bad.Replace(TEXT("SignFont = Bold;"), TEXT("SignFont = \"@game/Nowhere/None.otf\";")).Replace(TEXT("SignInk = \"#303030\";"), TEXT("SignInk = \"#3030\";"));
	const FDreamCityCompiledCity Wrong = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	TestEqual(TEXT("a face that is not and an ink not #RRGGBB said"), Wrong.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error; }).Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFileFaceCellTest, "DreamCity.Words.AFileFacesWordIsPlacedFromItsCellAlone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFileFaceCellTest::RunTest(const FString& Parameters)
{
	// A word in a copy of an engine face, from its cell alone, where the engine face's own triangles draw the same glyphs: along
	// a line on faces wider and narrower than its cell, and upright.
	struct FCase
	{
		const TCHAR* What;
		FString Text;
		FString Face;
		FString Engine;
		FVector2D Size;
	};
	const FCase Cases[] = {
		{ TEXT("a word along a fascia"), TEXT("Kettle & Moss"), LatinFace(), DreamCity::Brands::FontFile(EDreamCityBrandFont::Sans), FVector2D(240.0, 60.0) },
		{ TEXT("a short word, its face wide"), TEXT("Inn"), LatinFace(), DreamCity::Brands::FontFile(EDreamCityBrandFont::Sans), FVector2D(300.0, 60.0) },
		{ TEXT("a long Chinese line"), Han(13), HanFace(), DreamCity::Lettering::DefaultFont(), FVector2D(420.0, 40.0) },
		{ TEXT("an upright blade"), Han(4, 20), HanFace(), DreamCity::Lettering::DefaultFont(), FVector2D(50.0, 180.0) },
	};
	FDreamCityLot Lot;
	Lot.Seed = 11;
	for (const FCase& Case : Cases)
	{
		const TArray<FString> Words = { Case.Text };
		const TArray<FDreamCityGrammarPoint> Points = { Sign(FVector(100.0, -40.0, 320.0), Case.Size) };
		const DreamCity::FDreamCitySignStyle InFile{ Case.Face, {} };
		TArray<FWord> Wanted;
		DreamCity::SignWordsOf(Lot, Points, Words, {}, Wanted, nullptr, InFile);
		if (!TestTrue(FString::Printf(TEXT("%s: its word gathered in its face"), Case.What), Wanted.Num() == 1 && Wanted[0].Font == Case.Face))
		{
			continue;
		}
		const FAtlas Atlas = MakeAtlas(Wanted);
		const TArray<FDreamCityLetters> Quads = DreamCity::LetterSigns(Lot, Points, Words, {}, nullptr, Atlas.Cells, {}, InFile);
		const TArray<FDreamCityLetters> Triangles = DreamCity::LetterSigns(Lot, Points, Words, {}, nullptr, {}, {}, DreamCity::FDreamCitySignStyle{ Case.Engine, {} });
		if (!TestTrue(FString::Printf(TEXT("%s: a quad, and the engine face's triangles"), Case.What), Atlas.Cells.Num() == 1 && Quads.Num() == 1 && Quads[0].Cell.IsSet()
			&& Triangles.Num() == 1 && !Triangles[0].Cell.IsSet()))
		{
			continue;
		}
		FString Said;
		TestTrue(FString::Printf(TEXT("%s: the glyphs the triangles draw where its cell has them (%s)"), Case.What, *Said),
			SameGlyphs(Triangles[0].Corners, Quads[0].Corners, Quads[0].UVs, Atlas.Cells[0], Said));
		TestTrue(FString::Printf(TEXT("%s: %s"), Case.What, *Said), true);
	}
	// A file face's word its atlas has not: nothing written, not triangles.
	const TArray<FDreamCityGrammarPoint> Points = { Sign(FVector(0.0, 0.0, 300.0), FVector2D(200.0, 50.0)) };
	TestEqual(TEXT("a file face's word the atlas has not, not written"), DreamCity::LetterSigns(Lot, Points, { TEXT("Inn") }, {}, nullptr, {}, {}, DreamCity::FDreamCitySignStyle{ LatinFace(), {} }).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFileFaceGrownTest, "DreamCity.Words.AGrownLotWritesFileFacesWithNoFontToRead",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFileFaceGrownTest::RunTest(const FString& Parameters)
{
	// Its cells laid in the face, then the face gone: a sign writes what it wrote, corner for corner.
	const FString Latin = LatinFace();
	const FString Gone = TEXT("@game/Saved/DreamCityTests/Fonts/Gone.ttf");
	TestFalse(TEXT("the gone face cannot be read"), DreamCity::Lettering::CanRead(Gone));
	FDreamCityLot Lot;
	Lot.Seed = 5;
	const TArray<FDreamCityGrammarPoint> Points = { Sign(FVector(50.0, 0.0, 300.0), FVector2D(220.0, 55.0)), Sign(FVector(0.0, 50.0, 400.0), FVector2D(60.0, 200.0), 0x5B00000000000002ull) };
	const TArray<FString> Words = { TEXT("Kettle & Moss") };
	TArray<FWord> Wanted;
	DreamCity::SignWordsOf(Lot, Points, Words, {}, Wanted, nullptr, DreamCity::FDreamCitySignStyle{ Latin, {} });
	const FAtlas Atlas = MakeAtlas(Wanted);
	TArray<FDreamCityWordCell> Moved = Atlas.Cells;
	for (FDreamCityWordCell& Cell : Moved)
	{
		Cell.Font = Gone;
	}
	const TArray<FDreamCityLetters> Read = DreamCity::LetterSigns(Lot, Points, Words, {}, nullptr, Atlas.Cells, {}, DreamCity::FDreamCitySignStyle{ Latin, {} });
	const TArray<FDreamCityLetters> Unread = DreamCity::LetterSigns(Lot, Points, Words, {}, nullptr, Moved, {}, DreamCity::FDreamCitySignStyle{ Gone, {} });
	bool bSame = Read.Num() == 2 && Unread.Num() == 2;
	for (int32 Index = 0; bSame && Index < 2; ++Index)
	{
		bSame = Read[Index].Corners == Unread[Index].Corners && Read[Index].UVs == Unread[Index].UVs && Read[Index].Cell == Unread[Index].Cell;
	}
	TestTrue(TEXT("along a line and upright, written the same with its face gone"), bSame);
	TestEqual(TEXT("and no glyph of it asked for: still none to read"), DreamCity::Lettering::CanRead(Gone), false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFileFaceWideTest, "DreamCity.Words.ALongLineOfAFileFaceTakesAWiderCell",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFileFaceWideTest::RunTest(const FString& Parameters)
{
	// An em LineTexels wide and its margins, in steps of Short, from Long to MostWide; Latin, half an em a letter, stays Long.
	const FString HanFile = HanFace();
	const FAtlas Atlas = MakeAtlas({ FWord{ Han(13), HanFile, false }, FWord{ Han(4), HanFile, false }, FWord{ Han(7, 30), HanFile, false },
		FWord{ TEXT("Kettle & Moss"), LatinFace(), false }, FWord{ Han(13, 50), DreamCity::Lettering::DefaultFont(), false } });
	const auto WidthOf = [&Atlas](const FString& Text)
	{
		const FDreamCityWordCell* Cell = Atlas.Cells.FindByPredicate([&Text](const FDreamCityWordCell& Each) { return Each.Text == Text; });
		return Cell ? FMath::RoundToInt32(Cell->Size.X * Atlas.Width) : 0;
	};
	TestEqual(TEXT("thirteen Chinese characters, the widest"), WidthOf(Han(13)), MostWide);
	TestEqual(TEXT("four, the narrowest"), WidthOf(Han(4)), Long);
	TestEqual(TEXT("seven, 64 an em and its margins"), WidthOf(Han(7, 30)), FMath::DivideAndRoundUp(FMath::CeilToInt32(7 * LineTexels / 0.84), Short) * Short);
	TestEqual(TEXT("thirteen Latin letters, half an em each"), WidthOf(TEXT("Kettle & Moss")), Long);
	TestEqual(TEXT("an engine face's, as it was"), WidthOf(Han(13, 50)), Long);
	// Each drawn in its whole cell: something inked at both ends of the widest.
	const FDreamCityWordCell* Wide = Atlas.Cells.FindByPredicate([](const FDreamCityWordCell& Each) { return Each.Text == Han(13); });
	if (TestNotNull(TEXT("the widest laid"), Wide))
	{
		const int32 X0 = FMath::RoundToInt32(Wide->Origin.X * Atlas.Width);
		const int32 Y0 = FMath::RoundToInt32(Wide->Origin.Y * Atlas.Height);
		const auto Inked = [&](const int32 From, const int32 To)
		{
			for (int32 X = X0 + From; X < X0 + To; ++X)
			{
				for (int32 Y = Y0; Y < Y0 + Short; ++Y)
				{
					if (Atlas.Texels[Y * Atlas.Width + X] > 128)
					{
						return true;
					}
				}
			}
			return false;
		};
		TestTrue(TEXT("inked at its start and its end"), Inked(60, 160) && Inked(MostWide - 160, MostWide - 60));
		// On a face, written as its em there is to its em in its cell.
		const FVector2D Face(840.0, 60.0);
		const double Expected = DreamCity::Lettering::SignEm(false, 13, Wide->Advance, Face.X, Face.Y) / DreamCity::Lettering::SignEm(false, 13, Wide->Advance, MostWide, Short);
		TestTrue(TEXT("its scale on a face, from its cell"), FMath::IsNearlyEqual(ScaleOnFace(*Wide, Face), Expected, 1e-9));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFileFaceBoldTest, "DreamCity.Words.ADenseWordIsDrawnLessBold",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFileFaceBoldTest::RunTest(const FString& Parameters)
{
	// A file face's Chinese word under BoldEm texels an em, Bolden times its share of that, in quarters; any other, as its material.
	const FString HanFile = HanFace();
	const FAtlas Atlas = MakeAtlas({ FWord{ Han(20), HanFile, false }, FWord{ Han(4), HanFile, false }, FWord{ Han(12, 40), HanFile, true },
		FWord{ TEXT("A long line of Latin letters here"), LatinFace(), false }, FWord{ Han(20, 60), DreamCity::Lettering::DefaultFont(), false } });
	const auto BoldOf = [&Atlas](const FString& Text)
	{
		const FDreamCityWordCell* Cell = Atlas.Cells.FindByPredicate([&Text](const FDreamCityWordCell& Each) { return Each.Text == Text; });
		return Cell ? BoldenOf(*Cell) : -2.0f;
	};
	TestEqual(TEXT("twenty Chinese characters along a line, an em of 43 texels: half as bold"), BoldOf(Han(20)), Bolden * 0.5f);
	TestEqual(TEXT("four, an em of 86: as bold as its material"), BoldOf(Han(4)), -1.0f);
	TestEqual(TEXT("twelve upright, an em of 54: half as bold"), BoldOf(Han(12, 40)), Bolden * 0.5f);
	TestEqual(TEXT("Latin, however fine: as its material"), BoldOf(TEXT("A long line of Latin letters here")), -1.0f);
	TestEqual(TEXT("an engine face's: as it was"), BoldOf(Han(20, 60)), -1.0f);
	// A city's own children: one less bold, named so, found by its boldness.
	const TArray<FDreamCityWordMaterial> Made = MaterialsOf(TEXT("/Game/DreamCity/Town"), TArray<FDreamCityWordMaterial>{
		FDreamCityWordMaterial{ PrintMaterial, FString(), -1.0f }, FDreamCityWordMaterial{ PrintMaterial, FString(), 0.25f } });
	TestTrue(TEXT("a child of each boldness, the less bold named for it"), Made.Num() == 2 && Made[0].Words == TEXT("/Game/DreamCity/Town_Words_MI_SignPrint")
		&& Made[1].Words == TEXT("/Game/DreamCity/Town_Words_MI_SignPrint_B250") && Made[1].Bolden == 0.25f);
	TestTrue(TEXT("found by its boldness"), MaterialFor(Made, PrintMaterial, 0.25f) == Made[1].Words && MaterialFor(Made, PrintMaterial) == Made[0].Words
		&& MaterialFor(Made, PrintMaterial, 0.125f) == FString(PrintMaterial));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFileFaceAtlasTest, "DreamCity.Words.AFileFacesWordsGrowTheAtlasTo4096",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFileFaceAtlasTest::RunTest(const FString& Parameters)
{
	// A hundred words of four characters: in a file face all laid, 4096 high; in the engine's, 2048 high, the rest left.
	TArray<FWord> InFile;
	TArray<FWord> InEngine;
	for (int32 Index = 0; Index < 100; ++Index)
	{
		InFile.Add(FWord{ Han(4, 4 * Index), HanFace(), false });
		InEngine.Add(FWord{ Han(4, 4 * Index), DreamCity::Lettering::DefaultFont(), false });
	}
	const FAtlas File = Lay(InFile);
	const FAtlas Engine = Lay(InEngine);
	TestTrue(FString::Printf(TEXT("a file face's all laid, %d high"), File.Height), File.Height == MostFileHeight && File.Cells.Num() == 100 && File.Left.IsEmpty());
	TestTrue(FString::Printf(TEXT("the engine's as they were, %d high, %d left"), Engine.Height, Engine.Left.Num()), Engine.Height == MostHeight && Engine.Cells.Num() == 64 && Engine.Left.Num() == 36);
	// An upright word of seventeen in a file face: left, to be said (DCT2106), as no cell holds it.
	const FWord Seventeen{ Han(17), HanFace(), true };
	const FAtlas Tall = Lay({ Seventeen });
	TestTrue(TEXT("seventeen upright left"), Tall.Cells.IsEmpty() && Tall.Left.Num() == 1 && Tall.Left[0] == Seventeen);
	return true;
}

#endif
