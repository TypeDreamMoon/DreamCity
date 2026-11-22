// Copyright DreamMoon. All Rights Reserved.

// A city's words drawn once each into an atlas of signed distances (DreamCity::Words): each in a cell of its own, along a
// line or upright as a sign writes it, its glyphs where its triangles would draw them; the same atlas whatever order its
// words come in; grown when the first height holds too few, and the words even the most has no room for said.

#include "Algo/Reverse.h"
#include "DreamCityAdverts.h"
#include "DreamCityBrands.h"
#include "DreamCityBuildings.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityWords.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Engine/Texture2D.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWordsTests
{
	using namespace DreamCity::Words;

	FWord Word(const TCHAR* Text, const EDreamCityBrandFont Font, const bool bUpright = false)
	{
		return FWord{ Text, DreamCity::Brands::FontFile(Font), bUpright };
	}

	/** Where a point on a quad's plane falls in its word's cell: by the barycentrics of the quad's first triangle, its corners'
	 *  Local -- affine across the whole quad -- weighed by them. */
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

	/** The atlas's distance at a point of a cell, between its texels. */
	double Sample(const FAtlas& Atlas, const FDreamCityWordCell& Cell, const FVector2D& Local)
	{
		const FVector2D UV = FVector2D(Cell.Origin) + Local * FVector2D(Cell.Size);
		const double X = UV.X * Atlas.Width - 0.5;
		const double Y = UV.Y * Atlas.Height - 0.5;
		const int32 X0 = FMath::FloorToInt32(X);
		const int32 Y0 = FMath::FloorToInt32(Y);
		const auto At = [&Atlas](const int32 TX, const int32 TY) { return static_cast<double>(Atlas.Texels[FMath::Clamp(TY, 0, Atlas.Height - 1) * Atlas.Width + FMath::Clamp(TX, 0, Atlas.Width - 1)]); };
		const double FX = X - X0;
		const double FY = Y - Y0;
		return FMath::Lerp(FMath::Lerp(At(X0, Y0), At(X0 + 1, Y0), FX), FMath::Lerp(At(X0, Y0 + 1), At(X0 + 1, Y0 + 1), FX), FY);
	}

	/** Whether a quad draws from Atlas the word Triangles draw: their corners where its cell says its glyphs stand, the middles
	 *  of nearly all of them inside its glyphs, and its own corners outside. */
	void Compare(FAutomationTestBase& Test, const FString& What, TConstArrayView<FVector> Triangles, TConstArrayView<FVector> Quad, TConstArrayView<FVector2D> Local,
		const FAtlas& Atlas, const FDreamCityWordCell& Cell)
	{
		if (!Test.TestTrue(What + TEXT(": a quad and triangles"), Quad.Num() == 6 && Local.Num() == 6 && Triangles.Num() >= 3))
		{
			return;
		}
		FBox2D Bounds(ForceInit);
		for (const FVector& Corner : Triangles)
		{
			Bounds += LocalOf(Quad, Local, Corner);
		}
		// Where the cell's glyphs stand in it, down from its top, as ShapeSign writes them in its box.
		const FVector2D Box = CellBox(Cell.bUpright, Cell.Text);
		TArray<FVector2D> Glyphs;
		DreamCity::Lettering::ShapeSign(Cell.Text, Cell.Font, Box.X, Box.Y, Glyphs);
		FBox2D Expected(ForceInit);
		for (const FVector2D& At : Glyphs)
		{
			Expected += FVector2D((At.X + 0.5 * Box.X) / Box.X, (0.5 * Box.Y - At.Y) / Box.Y);
		}
		Test.TestTrue(FString::Printf(TEXT("%s: its glyphs where its cell has them (%s to %s, not %s to %s)"), *What, *Bounds.Min.ToString(), *Bounds.Max.ToString(),
			*Expected.Min.ToString(), *Expected.Max.ToString()), Bounds.Min.Equals(Expected.Min, 0.002) && Bounds.Max.Equals(Expected.Max, 0.002));
		int32 Inside = 0;
		const int32 Total = Triangles.Num() / 3;
		for (int32 Index = 0; Index + 2 < Triangles.Num(); Index += 3)
		{
			const FVector Middle = (Triangles[Index] + Triangles[Index + 1] + Triangles[Index + 2]) / 3.0;
			Inside += Sample(Atlas, Cell, LocalOf(Quad, Local, Middle)) >= 127.5 ? 1 : 0;
		}
		Test.TestTrue(FString::Printf(TEXT("%s: its triangles' middles inside its glyphs (%d of %d)"), *What, Inside, Total), Inside * 10 >= Total * 9);
		int32 Out = 0;
		for (const int32 Corner : { 0, 1, 2, 5 })
		{
			Out += Sample(Atlas, Cell, Local[Corner]) < 127.5 ? 1 : 0;
		}
		Test.TestEqual(What + TEXT(": its corners outside its glyphs"), Out, 4);
	}

	/** A sign's face Size big at Where, facing +X, writing the first of its lot's words. */
	FDreamCityGrammarPoint Sign(const FVector& Where, const FVector2D& Size)
	{
		FDreamCityGrammarPoint Point;
		Point.Tags = { DreamCity::Grammar::SignTag };
		Point.Transform = FTransform(FQuat::Identity, Where);
		Point.Size = Size;
		return Point;
	}

	TArray<FVector2D> Scaled(TConstArrayView<FVector2D> UVs, const double By)
	{
		TArray<FVector2D> Out;
		for (const FVector2D& UV : UVs)
		{
			Out.Add(UV * By);
		}
		return Out;
	}
}

namespace DreamCityWordsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsDrawTest, "DreamCity.Words.AnAtlasDrawsEachWordsDistanceFromItsOutlineWhereItsTrianglesDrawIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsDrawTest::RunTest(const FString& Parameters)
{
	const TArray<FWord> Words = {
		Word(TEXT("Brindlo"), EDreamCityBrandFont::Condensed),
		Word(TEXT("\u30F2\u30C8\u30EA\u66F8\u623F"), EDreamCityBrandFont::CJK),
		Word(TEXT("\u82B1\u30DF\u30CC\u30A8"), EDreamCityBrandFont::CJK, true),
		Word(TEXT("Kettle & Moss"), EDreamCityBrandFont::Light),
		Word(TEXT("Brindlo"), EDreamCityBrandFont::Condensed),
	};
	const FAtlas Atlas = MakeAtlas(Words);
	if (!TestTrue(FString::Printf(TEXT("each word once, all with room (%d cells, %d left)"), Atlas.Cells.Num(), Atlas.Left.Num()), Atlas.Cells.Num() == 4 && Atlas.Left.IsEmpty()))
	{
		return false;
	}
	TestTrue(TEXT("as wide as an atlas, its first height"), Atlas.Width == Width && Atlas.Height == FirstHeight && Atlas.Texels.Num() == Width * FirstHeight);

	// Each cell where it says, the atlas's own, no two over each other; its texels where its triangles draw its glyphs.
	TArray<FBox2D> Taken;
	for (const FDreamCityWordCell& Cell : Atlas.Cells)
	{
		const FVector2D Box = CellBox(Cell.bUpright, Cell.Text);
		const FIntPoint Corner(FMath::RoundToInt32(Cell.Origin.X * Atlas.Width), FMath::RoundToInt32(Cell.Origin.Y * Atlas.Height));
		const FIntPoint Size(FMath::RoundToInt32(Cell.Size.X * Atlas.Width), FMath::RoundToInt32(Cell.Size.Y * Atlas.Height));
		TestTrue(FString::Printf(TEXT("%s's cell as big as its box (%d by %d)"), *Cell.Text, Size.X, Size.Y), Size == FIntPoint(FMath::RoundToInt32(Box.X), FMath::RoundToInt32(Box.Y)));
		const FBox2D Here(FVector2D(Corner), FVector2D(Corner + Size));
		TestTrue(FString::Printf(TEXT("%s's cell in the atlas, apart from the others"), *Cell.Text), Corner.X >= 0 && Corner.Y >= 0 && Corner.X + Size.X <= Atlas.Width
			&& Corner.Y + Size.Y <= Atlas.Height && !Taken.ContainsByPredicate([&Here](const FBox2D& Other) { return Other.Intersect(Here); }));
		Taken.Add(FBox2D(Here.Min + FVector2D(0.5), Here.Max - FVector2D(0.5)));

		TArray<FVector2D> Glyphs;
		DreamCity::Lettering::ShapeSign(Cell.Text, Cell.Font, Box.X, Box.Y, Glyphs);
		FBox2D Bounds(ForceInit);
		for (const FVector2D& At : Glyphs)
		{
			Bounds += At;
		}
		TestTrue(FString::Printf(TEXT("%s's extent its glyphs' triangles'"), *Cell.Text), FVector2f(Bounds.GetSize()).Equals(Cell.Extent, 0.01f));
		// Its outline where its triangles are, its curves cut finer: within a texel of them all round.
		TArray<TArray<FVector2D>> Rings;
		DreamCity::Lettering::ShapeSignOutline(Cell.Text, Cell.Font, Box.X, Box.Y, Rings);
		FBox2D Outline(ForceInit);
		for (const TArray<FVector2D>& Ring : Rings)
		{
			for (const FVector2D& At : Ring)
			{
				Outline += At;
			}
		}
		TestTrue(FString::Printf(TEXT("%s's outline where its triangles are (%s to %s, the triangles %s to %s)"), *Cell.Text, *Outline.Min.ToString(), *Outline.Max.ToString(),
			*Bounds.Min.ToString(), *Bounds.Max.ToString()), Outline.bIsValid && Outline.Min.Equals(Bounds.Min, 1.0) && Outline.Max.Equals(Bounds.Max, 1.0));
		int32 Inside = 0;
		int32 Wrong = 0;
		int32 FarWrong = 0;
		uint8 Most = 0;
		for (int32 Y = 0; Y < Size.Y; ++Y)
		{
			for (int32 X = 0; X < Size.X; ++X)
			{
				const uint8 Texel = Atlas.Texels[(Corner.Y + Y) * Atlas.Width + Corner.X + X];
				const bool bFilled = DreamCity::Lettering::Fills(Rings, FVector2D(X + 0.5 - Box.X * 0.5, Box.Y * 0.5 - (Y + 0.5)));
				Inside += bFilled ? 1 : 0;
				Wrong += bFilled != (Texel >= 128) ? 1 : 0;
				// Wrong by more than four tenths of a texel's distance: not at its outline's edge, as drawn from its curves.
				FarWrong += bFilled != (Texel >= 128) && FMath::Abs(Texel - 127.5) > 0.4 * 255.0 / (2.0 * Spread) ? 1 : 0;
				Most = FMath::Max(Most, Texel);
			}
		}
		TestTrue(FString::Printf(TEXT("%s drawn where its outline is (%d texels, %d not, %d of them more than 0.4 texel from its edges)"), *Cell.Text, Inside, Wrong, FarWrong),
			Inside > 500 && Wrong * 20 <= Inside && FarWrong == 0);
		// Its ink the share of its cell its outline fills, as drawn.
		const double Drawn = static_cast<double>(Inside) / (Size.X * Size.Y);
		TestTrue(FString::Printf(TEXT("%s's ink its outline's share of its cell (%.4f, drawn %.4f)"), *Cell.Text, Cell.Ink, Drawn), Cell.Ink > 0.0f && FMath::IsNearlyEqual(Cell.Ink, Drawn, 0.002));
		// A texel past 144 is more than a texel inside; 0 is Spread or more outside.
		TestTrue(FString::Printf(TEXT("%s's middle of a stroke well inside (%d), its cell's corner well out"), *Cell.Text, Most),
			Most > 144 && Atlas.Texels[Corner.Y * Atlas.Width + Corner.X] == 0);
	}
	const FDreamCityWordCell* Upright = Find(Atlas.Cells, Words[2]);
	TestTrue(TEXT("an upright word an upright cell"), Upright && Upright->Size.X < Upright->Size.Y);
	// An upright word of many letters a cell as high as they need, 64 texels a line, up to 1024.
	const FVector2D Short4 = CellBox(true, TEXT("Inns"));
	const FVector2D Thirteen = CellBox(true, TEXT(" Kettle & Moss "));
	const FVector2D Forty = CellBox(true, TEXT("Forty letters long, and longer than that."));
	TestTrue(FString::Printf(TEXT("upright cells as high as their letters (%.0f, %.0f, %.0f)"), Short4.Y, Thirteen.Y, Forty.Y),
		Short4 == FVector2D(Short, Long) && Thirteen == FVector2D(Short, 896.0) && Forty == FVector2D(Short, MostLong) && CellBox(false, TEXT("Inns")) == FVector2D(Long, Short));
	const FAtlas Tall = MakeAtlas({ Word(TEXT("Kettle & Moss"), EDreamCityBrandFont::Light, true), Word(TEXT("Inn"), EDreamCityBrandFont::Sans) });
	const FDreamCityWordCell* Kettle = Find(Tall.Cells, Word(TEXT("Kettle & Moss"), EDreamCityBrandFont::Light, true));
	TestTrue(TEXT("laid in a cell 128 by 896, each of its letters near 58 texels high"), Kettle && FMath::RoundToInt32(Kettle->Size.Y * Tall.Height) == 896
		&& FMath::RoundToInt32(Kettle->Size.X * Tall.Width) == Short && Kettle->Extent.Y > 13 * 50.0f);

	// The same whatever order its words come in, and again; a face that cannot be read neither drawn nor said.
	TArray<FWord> Reversed = Words;
	Algo::Reverse(Reversed);
	Reversed.Add(FWord{ TEXT("Nowhere"), TEXT("Nowhere/None.ttf"), false });
	const FAtlas Again = MakeAtlas(Reversed);
	TestTrue(TEXT("the same atlas whatever their order"), Again.Texels == Atlas.Texels && Again.Cells.Num() == Atlas.Cells.Num() && Again.Left.IsEmpty());
	TestEqual(TEXT("and the same fingerprint"), Fingerprint(Again.Cells), Fingerprint(Atlas.Cells));
	TArray<FWord> Other = Words;
	Other[0].Text = TEXT("Brindle");
	TestNotEqual(TEXT("another word, another fingerprint"), Fingerprint(MakeAtlas(Other).Cells), Fingerprint(Atlas.Cells));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsShapedTest, "DreamCity.Words.AnAtlasDrawsAWordAlongALineAsTheEngineShapedIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsShapedTest::RunTest(const FString& Parameters)
{
	const FWord Along = Word(TEXT("AVATAR"), EDreamCityBrandFont::Bold);
	const FWord Up = Word(TEXT("AVATAR"), EDreamCityBrandFont::Bold, true);
	const TArray<TPair<FString, FString>> Asked = { { Along.Text, Along.Font } };
	const TArray<FDreamCityShapedLine> Lines = DreamCity::Lettering::ShapeWithEngine(Asked);
	if (!TestEqual(TEXT("its line shaped"), Lines.Num(), 1))
	{
		return false;
	}
	const FAtlas Own = MakeAtlas({ Along, Up });
	const FAtlas Shaped = MakeAtlas({ Along, Up }, Lines);
	const FDreamCityWordCell* OwnCell = Find(Own.Cells, Along);
	const FDreamCityWordCell* Cell = Find(Shaped.Cells, Along);
	if (!TestTrue(TEXT("laid both ways, upright too"), OwnCell && Cell && Find(Own.Cells, Up) && Find(Shaped.Cells, Up)))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("along a line, as narrow as kerned (%.1f, its glyphs' own advances %.1f)"), Cell->Extent.X, OwnCell->Extent.X), Cell->Extent.X < OwnCell->Extent.X - 2.0f);
	TestTrue(TEXT("upright, as it was"), Find(Shaped.Cells, Up)->Extent == Find(Own.Cells, Up)->Extent);
	TestTrue(TEXT("the atlas keeps the lines it was laid by"), Shaped.Shaped.Num() == 1 && Own.Shaped.IsEmpty());

	// Its texels where its shaped outline is, not where its glyphs' own advances put it.
	const FVector2D Box = CellBox(false, Along.Text);
	TArray<TArray<FVector2D>> ShapedRings;
	TArray<TArray<FVector2D>> OwnRings;
	DreamCity::Lettering::ShapeSignOutline(Along.Text, Along.Font, Box.X, Box.Y, ShapedRings, nullptr, &Lines[0]);
	DreamCity::Lettering::ShapeSignOutline(Along.Text, Along.Font, Box.X, Box.Y, OwnRings);
	const FIntPoint Corner(FMath::RoundToInt32(Cell->Origin.X * Shaped.Width), FMath::RoundToInt32(Cell->Origin.Y * Shaped.Height));
	int32 Inside = 0;
	int32 Wrong = 0;
	int32 WrongOwn = 0;
	for (int32 Y = 0; Y < FMath::RoundToInt32(Box.Y); ++Y)
	{
		for (int32 X = 0; X < FMath::RoundToInt32(Box.X); ++X)
		{
			const bool bInk = Shaped.Texels[(Corner.Y + Y) * Shaped.Width + Corner.X + X] >= 128;
			const FVector2D At(X + 0.5 - Box.X * 0.5, Box.Y * 0.5 - (Y + 0.5));
			const bool bFilled = DreamCity::Lettering::Fills(ShapedRings, At);
			Inside += bFilled ? 1 : 0;
			Wrong += bFilled != bInk ? 1 : 0;
			WrongOwn += DreamCity::Lettering::Fills(OwnRings, At) != bInk ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("drawn where its shaped outline is (%d texels, %d not; %d not by its own advances)"), Inside, Wrong, WrongOwn),
		Inside > 500 && Wrong * 20 <= Inside && WrongOwn > Wrong * 4);

	// Its line in its fingerprint; a line its atlas lays no word along a line by, not.
	TestNotEqual(TEXT("its line in its fingerprint"), Fingerprint(Shaped.Cells, Lines), Fingerprint(Shaped.Cells));
	const FAtlas Upright = MakeAtlas({ Up }, Lines);
	TestEqual(TEXT("not an upright word's"), Fingerprint(Upright.Cells, Lines), Fingerprint(Upright.Cells));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsRoomTest, "DreamCity.Words.AnAtlasGrowsAndSaysTheWordsItHasNoRoomFor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsRoomTest::RunTest(const FString& Parameters)
{
	TArray<FWord> Words;
	for (int32 Index = 0; Index < 70; ++Index)
	{
		Words.Add(Word(*FString::Printf(TEXT("W%02d"), Index), EDreamCityBrandFont::Sans));
	}
	const FAtlas Some = MakeAtlas(TArrayView<const FWord>(Words).Left(32));
	TestTrue(TEXT("32 along a line in the first height"), Some.Height == FirstHeight && Some.Cells.Num() == 32 && Some.Left.IsEmpty());
	const FAtlas More = MakeAtlas(TArrayView<const FWord>(Words).Left(33));
	TestTrue(TEXT("a 33rd grows it"), More.Height == MostHeight && More.Cells.Num() == 33 && More.Left.IsEmpty());
	const FAtlas Too = MakeAtlas(Words);
	TestTrue(FString::Printf(TEXT("64 at most, the rest said in order (%d, %d left)"), Too.Cells.Num(), Too.Left.Num()), Too.Height == MostHeight && Too.Cells.Num() == 64
		&& Too.Left.Num() == 6 && Too.Left[0].Text == TEXT("W64") && Too.Left.Last().Text == TEXT("W69"));
	// An upright word takes a column a square wide and four high: sixteen of them where four along a line would stand.
	TArray<FWord> Mixed(TArrayView<const FWord>(Words).Left(16));
	for (int32 Index = 0; Index < 17; ++Index)
	{
		Mixed.Add(Word(*FString::Printf(TEXT("U%02d\u53E3"), Index), EDreamCityBrandFont::CJK, true));
	}
	const FAtlas Upright = MakeAtlas(TArrayView<const FWord>(Mixed).LeftChop(1));
	TestTrue(FString::Printf(TEXT("16 along a line and 16 upright in the first height (%d high, %d cells)"), Upright.Height, Upright.Cells.Num()),
		Upright.Height == FirstHeight && Upright.Cells.Num() == 32 && Upright.Left.IsEmpty());
	const FDreamCityWordCell* Last = Upright.Cells.FindByPredicate([](const FDreamCityWordCell& Cell) { return Cell.Text == TEXT("U15\u53E3"); });
	TestTrue(TEXT("the last upright under the words along a line, at the right"), Last && Last->bUpright && FMath::IsNearlyEqual(Last->Origin.X + Last->Size.X, 1.0f)
		&& FMath::IsNearlyEqual(Last->Origin.Y, 0.5f));
	const FAtlas Grown = MakeAtlas(Mixed);
	TestTrue(TEXT("a 17th upright grows it"), Grown.Height == MostHeight && Grown.Cells.Num() == 33);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsQuadTest, "DreamCity.Words.AQuadDrawsItsWordWhereItsTrianglesDrawIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsQuadTest::RunTest(const FString& Parameters)
{
	// Signs along a line -- the cell as big as the face, smaller, cut to it -- and upright, each written with its lot's one word.
	struct FCase
	{
		const TCHAR* What;
		const TCHAR* Text;
		FVector2D Size;
		bool bUpright;
	};
	const FCase Cases[] = {
		{ TEXT("a long word along a fascia"), TEXT("Kettle & Moss"), FVector2D(240.0, 60.0), false },
		{ TEXT("a short word, its cell wider than its face"), TEXT("Inn"), FVector2D(200.0, 60.0), false },
		{ TEXT("a short word, its cell narrower"), TEXT("Inn"), FVector2D(300.0, 60.0), false },
		{ TEXT("an upright blade"), TEXT("\u82B1\u30DF\u30CC\u30A8"), FVector2D(50.0, 160.0), true },
	};
	FDreamCityLot Lot;
	Lot.Seed = 7;
	for (const FCase& Case : Cases)
	{
		const TArray<FString> Words = { Case.Text };
		TArray<FDreamCityGrammarPoint> Points = { Sign(FVector(100.0, -40.0, 320.0), Case.Size) };
		Points[0].Instance = FDreamCityId(EDreamCityIdKind::Instance, 0x5A00000000000000ull + static_cast<uint64>(Case.Size.X));
		TArray<FWord> Wanted;
		DreamCity::SignWordsOf(Lot, Points, Words, {}, Wanted);
		if (!TestTrue(FString::Printf(TEXT("%s: its word gathered"), Case.What), Wanted.Num() == 1 && Wanted[0].Text == Case.Text && Wanted[0].bUpright == Case.bUpright))
		{
			continue;
		}
		const FAtlas Atlas = MakeAtlas(Wanted);
		const TArray<FDreamCityLetters> Triangles = DreamCity::LetterSigns(Lot, Points, Words, {});
		const TArray<FDreamCityLetters> Quads = DreamCity::LetterSigns(Lot, Points, Words, {}, nullptr, Atlas.Cells);
		if (TestTrue(FString::Printf(TEXT("%s: written both ways"), Case.What), Triangles.Num() == 1 && Quads.Num() == 1 && !Triangles[0].Cell.IsSet() && Quads[0].Cell.IsSet()))
		{
			const FDreamCityWordCell& Cell = Atlas.Cells[0];
			TestTrue(FString::Printf(TEXT("%s: its cell's corner and size every corner's"), Case.What),
				Quads[0].Cell.GetValue() == FVector4f(Cell.Origin.X, Cell.Origin.Y, Cell.Size.X, Cell.Size.Y));
			FBox Face(ForceInit);
			for (const FVector& Corner : Quads[0].Corners)
			{
				Face += Corner;
			}
			TestTrue(FString::Printf(TEXT("%s: the quad no bigger than its face"), Case.What), Face.GetSize().Y <= Case.Size.X + 0.01 && Face.GetSize().Z <= Case.Size.Y + 0.01);
			Compare(*this, Case.What, Triangles[0].Corners, Quads[0].Corners, Scaled(Quads[0].UVs, 0.01), Atlas, Cell);
			TestTrue(FString::Printf(TEXT("%s: one random of the sign's own its corners'"), Case.What), Quads[0].Colour.IsSet()
				&& Quads[0].Colour->A == static_cast<uint8>((Points[0].Instance.Value >> 24) & 0xFF) && !Triangles[0].Colour.IsSet());
		}
	}

	// A blade's two faces back to back, each written for whoever stands before it: across its cell to that one's right, the
	// way its face's forward crossed with up runs.
	{
		const TArray<FString> Words = { TEXT("Kettle & Moss") };
		TArray<FDreamCityGrammarPoint> Faces = { Sign(FVector(0.0, 0.0, 400.0), FVector2D(100.0, 220.0)), Sign(FVector(0.0, 0.0, 400.0), FVector2D(100.0, 220.0)) };
		Faces[1].Transform = FTransform(FRotator(0.0, 180.0, 0.0), FVector(0.0, 0.0, 400.0));
		TArray<FWord> Wanted;
		DreamCity::SignWordsOf(Lot, Faces, Words, {}, Wanted);
		const FAtlas Blade = MakeAtlas(Wanted);
		const TArray<FDreamCityLetters> Both = DreamCity::LetterSigns(Lot, Faces, Words, {}, nullptr, Blade.Cells);
		bool bEachRight = Both.Num() == 2 && Wanted.Num() == 1 && Wanted[0].bUpright;
		for (int32 Face = 0; bEachRight && Face < 2; ++Face)
		{
			const FVector Right = FVector::CrossProduct(Faces[Face].Transform.GetUnitAxis(EAxis::X), FVector::UpVector);
			// Its first two corners the quad's foot, one end and the other.
			const double Across = Both[Face].UVs[1].X - Both[Face].UVs[0].X;
			bEachRight = Both[Face].Cell.IsSet() && FMath::Abs(Across) > 1.0 && ((Both[Face].Corners[1] - Both[Face].Corners[0]) | Right) * Across > 0.0;
		}
		TestTrue(TEXT("a blade's two faces, each across its cell to its reader's right"), bEachRight);
	}

	// An ad's face: its brand's word over its picture, drawn by the picture's material from the atlas where it has the word.
	const FString Brands = TEXT("brands Town { brand Hana { Word = \"\u82B1\u30CE\u706F\"; Category = Florist; Colour = \"#A07A86\"; Font = CJK; }")
		TEXT(" brand Lumen { Category = Cafe; Colour = \"#A88452\"; Font = Bold; } }");
	const FString Table = TEXT("adverts TownAds { Brands = Town; Atlas = \"/Game/Ads/T_Ads\"; Grid = (8, 4);")
		TEXT(" ad Hana { Cells = (2, 3); Shape = (2, 3); Words = (0.08, 0.8, 0.84, 0.15); Ink = \"#F3EFE7\"; }")
		TEXT(" ad Lumen { Cells = (0, 1); Shape = (2, 3); Words = (0.08, 0.05, 0.84, 0.2); } }");
	const FDreamCityDcgResult ReadBrands = DreamCity::Dcg::Compile(Brands, TEXT("Town.dcg"));
	const FDreamCityDcgResult ReadTable = DreamCity::Dcg::Compile(Table, TEXT("TownAds.dcg"));
	if (!TestTrue(TEXT("the brands and the table read"), !ReadBrands.Grammars.IsEmpty() && !ReadTable.Grammars.IsEmpty()))
	{
		return false;
	}
	const TArray<FDreamCityBrand>& Town = ReadBrands.Grammars[0].Brands;
	const TArray<FDreamCityAdverts> Tables = { ReadTable.Grammars[0].Adverts };
	FDreamCityGrammarPoint Poster;
	Poster.Tags = { DreamCity::Grammar::AdTag };
	Poster.Transform = FTransform(FQuat::Identity, FVector(0.0, 0.0, 200.0));
	Poster.Size = FVector2D(120.0, 180.0);
	Poster.Lit = EDreamCityAdLit::Back;
	for (const int32 Ad : { 0, 1 })
	{
		FDreamCityAdPick Pick;
		Pick.Table = 0;
		Pick.Ad = Ad;
		Pick.Version = 0;
		const FString What = Ad == 0 ? TEXT("a Japanese word at a poster's foot") : TEXT("a word at a poster's head");
		FWord Wanted;
		if (!TestTrue(What + TEXT(": its word"), DreamCity::Adverts::WordOf(Poster, Pick, Tables, Town, Wanted) && !Wanted.bUpright))
		{
			continue;
		}
		const FAtlas Atlas = MakeAtlas({ Wanted });
		FDreamCityAdvert Written;
		FDreamCityAdvert Drawn;
		DreamCity::Adverts::Draw(Poster, Pick, Tables, Town, Written);
		DreamCity::Adverts::Draw(Poster, Pick, Tables, Town, Drawn, nullptr, Atlas.Cells);
		TestTrue(What + TEXT(": written over it without an atlas, not with one"), !Written.bWordsLaid && !Written.Words.Corners.IsEmpty() && Drawn.bWordsLaid && Drawn.Words.Corners.IsEmpty()
			&& Drawn.WordCell.Z > 0.0f && Drawn.Corners == Written.Corners && Drawn.UVs == Written.UVs);
		TArray<FVector2D> Local;
		for (const FVector2f& Each : Drawn.WordUVs)
		{
			Local.Add(FVector2D(Each));
		}
		Compare(*this, What, Written.Words.Corners, Drawn.Corners, Local, Atlas, Atlas.Cells[0]);
	}

	// A word the atlas has not: written over it still, its corners in no cell.
	FDreamCityAdPick Hana;
	Hana.Table = 0;
	Hana.Ad = 0;
	Hana.Version = 0;
	const FAtlas Other = MakeAtlas({ Word(TEXT("Elsewhere"), EDreamCityBrandFont::Sans) });
	FDreamCityAdvert Left;
	DreamCity::Adverts::Draw(Poster, Hana, Tables, Town, Left, nullptr, Other.Cells);
	TestTrue(TEXT("a word not in the atlas written over its picture, its corners in no cell"), Left.bWordsLaid && !Left.Words.Corners.IsEmpty() && Left.WordCell.Z == 0.0f
		&& !Left.WordUVs.ContainsByPredicate([](const FVector2f& Each) { return Each != FVector2f(-1.0f, -1.0f); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsLeftTest, "DreamCity.Words.ACityWithMoreWordsThanItsAtlasHoldsSaysWhichAndWritesThemAsTriangles",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsLeftTest::RunTest(const FString& Parameters)
{
	// The small town's fronts each sixteen signs, its words seventy: more than the most an atlas holds.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	TArray<FString> Quoted;
	for (int32 Index = 0; Index < 70; ++Index)
	{
		Quoted.Add(FString::Printf(TEXT("\"Word%02d\""), Index));
	}
	FString& City = Files.Texts[TEXT("Cities/Small.dct")];
	City = City.Replace(TEXT("    Boundary = rect("), *FString::Printf(TEXT("    SignWords = (%s);\n    Boundary = rect("), *FString::Join(Quoted, TEXT(", "))));
	FString Signs;
	FString Rules;
	for (int32 Index = 0; Index < 16; ++Index)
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
	if (!TestFalse(TEXT("compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const int32 Written = Built.Words.Cells.Num() + Built.Words.Left.Num();
	TestTrue(FString::Printf(TEXT("its atlas full (%d words, %d high), the rest left (%d of %d)"), Built.Words.Cells.Num(), Built.Words.Height, Built.Words.Left.Num(), Written),
		Written > 64 && Built.Words.Cells.Num() == 64 && Built.Words.Height == MostHeight && Built.Words.Left.Num() == Written - 64);
	const TArray<FDreamCityDiagnostic> Said = Built.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::WordsLeft; });
	const bool bNamed = Said.Num() == 1 && !Built.Words.Left.ContainsByPredicate([&Said](const FWord& Word)
	{
		return !Said[0].Message.Contains(FString::Printf(TEXT("\"%s\""), *Word.Text), ESearchCase::CaseSensitive);
	});
	TestTrue(FString::Printf(TEXT("said once, a warning, naming every word left: %s"), Said.IsEmpty() ? TEXT("nothing") : *Said[0].Message),
		bNamed && Said[0].Severity == EDreamCityDiagnosticSeverity::Warning && Said[0].Count == Built.Words.Left.Num());

	// The words it has written as quads of their cells, in its own child of their neon beside it, the rest as triangles in the
	// neon itself; what grows again the same.
	const FString Asset = TEXT("/Temp/DreamCityWords/Small_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*Asset), *FPackageName::GetShortName(Asset), RF_Public | RF_Standalone));
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return false; });
	TestEqual(TEXT("its asset keeps the atlas's words"), Data->Expansion.Words.Num(), 64);
	const FString Child = Asset + TEXT("_Words_MI_NeonWhite");
	TestTrue(TEXT("its quads' neon its own child's"), Data->Expansion.WordMaterials.Num() == 1 && Data->Expansion.WordMaterials[0].Material == DreamCity::SignLettersMaterial
		&& Data->Expansion.WordMaterials[0].Words == Child);
#if WITH_EDITOR
	const UMaterialInstanceConstant* Made = FindObject<UMaterialInstanceConstant>(nullptr, *(Child + TEXT(".") + FPackageName::GetShortName(Child)));
	UTexture* Reads = nullptr;
	TestTrue(TEXT("made beside it, of the neon, reading its atlas"), Made && Made->Parent && Made->Parent->GetPathName().StartsWith(DreamCity::SignLettersMaterial)
		&& Made->GetTextureParameterValue(FHashedMaterialParameterInfo(DreamCity::Words::AtlasParameter), Reads, true) && Reads && Reads == Data->WordAtlas.Get());
#endif
	const FDreamCitySurfaceMesh* Quads = Data->Surfaces.FindByPredicate([&Child](const FDreamCitySurfaceMesh& Surface)
	{
		return Surface.Material == Child && Surface.ExtraUVChannels == 2;
	});
	const FDreamCitySurfaceMesh* Triangles = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface)
	{
		return Surface.Material == DreamCity::SignLettersMaterial && Surface.ExtraUVChannels == 0;
	});
	TestTrue(FString::Printf(TEXT("its quads four corners each (%d corners, %d indices), the words left triangles (%d)"), Quads ? Quads->Positions.Num() : 0,
		Quads ? Quads->Indices.Num() : 0, Triangles ? Triangles->Positions.Num() : 0),
		Quads && Quads->Positions.Num() % 4 == 0 && Quads->Indices.Num() * 2 == Quads->Positions.Num() * 3 && Quads->ExtraUVs.Num() == Quads->Positions.Num() * 2
		&& Triangles && Triangles->Positions.Num() > 0);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Instances;
	FDreamCityBuildingTarget Whole(Surfaces, Instances);
	for (const FDreamCityLot& Lot : Data->Lots)
	{
		Whole.Add(DreamCity::GrowBuilding(Lot, Data->Expansion));
	}
	const TArray<FDreamCitySurfaceMesh> Baked = Data->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; });
	TestTrue(TEXT("grown again, the bake's"), DreamCityTests::SameSurfaces(Surfaces, Baked));

	// With DreamCity.WordAtlas false, its words all triangles, as a city baked before atlases.
	IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.WordAtlas"));
	if (TestNotNull(TEXT("the switch"), Switch))
	{
		Switch->Set(false);
		const FDreamCityBuiltCity Glyphs = DreamCity::Project::BuildCity(Compiled);
		Switch->Set(true);
		TestTrue(TEXT("switched off, no atlas"), Glyphs.Words.Cells.IsEmpty() && Glyphs.Words.Left.IsEmpty() && Glyphs.WordMaterials.IsEmpty()
			&& !Glyphs.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::WordsLeft; }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsTooLongTest, "DreamCity.Words.AnUprightWordTooLongForACellIsWrittenAsTrianglesAndSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsTooLongTest::RunTest(const FString& Parameters)
{
	// A cell no higher than 1024 texels holds an upright word of sixteen characters, 64 a line; one of seventeen none, whatever
	// room the atlas has. Along a line, any.
	const FWord Sixteen = Word(TEXT("Sixteen letters!"), EDreamCityBrandFont::Sans, true);
	const FWord Seventeen = Word(TEXT("Seventeen letters"), EDreamCityBrandFont::Sans, true);
	TestTrue(TEXT("sixteen upright a cell, seventeen none, any along a line"), FitsACell(Sixteen) && !FitsACell(Seventeen)
		&& FitsACell(Word(TEXT("Seventeen letters"), EDreamCityBrandFont::Sans)) && CellBox(true, Sixteen.Text) == FVector2D(Short, MostLong));
	const FAtlas Laid = Lay({ Seventeen, Sixteen, Word(TEXT("Inn"), EDreamCityBrandFont::Sans) });
	TestTrue(FString::Printf(TEXT("seventeen left, the rest laid in the first height (%d cells, %d left)"), Laid.Cells.Num(), Laid.Left.Num()),
		Laid.Height == FirstHeight && Laid.Cells.Num() == 2 && Laid.Left.Num() == 1 && Laid.Left[0] == Seventeen && Find(Laid.Cells, Sixteen) != nullptr);

	// A town whose blades write a word too long for a cell, and a short one: the long one said, by name and why, and written as
	// triangles; the short one a quad.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	FString& City = Files.Texts[TEXT("Cities/Small.dct")];
	City = City.Replace(TEXT("    Boundary = rect("), TEXT("    SignWords = (\"Seventeen letters\", \"Inn\");\n    Boundary = rect("));
	FString Blades;
	FString Rules;
	for (int32 Index = 0; Index < 8; ++Index)
	{
		Blades += FString::Printf(TEXT(" B%d"), Index);
		Rules += FString::Printf(TEXT("    B%d -> point(\"sign\", Size = (60cm, 3m), Offset = (%dcm, 4m, 60cm), Facing = (1, 0, 0), Word = %d)\n"), Index, -140 + 40 * Index, Index);
	}
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = FString::Printf(TEXT("grammar Box(Kit = \"@dreamcity/kits/Box\")\n{\n")
		TEXT("    Lot   -> extrude(lot.height) Mass\n")
		TEXT("    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }\n")
		TEXT("    Front -> Wall%s\n")
		TEXT("    Wall  -> mesh(Kit.Panel, Fit = Stretch)\n")
		TEXT("    Roof  -> poly(Material = \"/Game/M_Roof\")\n%s}\n"), *Blades, *Rules);
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const FDreamCityDiagnostic* Said = Built.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::WordsLeft; });
	TestTrue(FString::Printf(TEXT("said, a warning, by name and why: %s"), Said ? *Said->Message : TEXT("nothing")), Said && Said->Severity == EDreamCityDiagnosticSeverity::Warning
		&& Said->Count == 1 && Said->Message.Contains(TEXT("\"Seventeen letters\" (upright, too long for a cell")));
	TestTrue(TEXT("the short one laid upright"), Built.Words.Cells.ContainsByPredicate([](const FDreamCityWordCell& Cell) { return Cell.bUpright && Cell.Text == TEXT("Inn"); }));
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return false; });
	const bool bQuads = Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == DreamCity::SignLettersMaterial && Surface.ExtraUVChannels == 2; });
	const bool bTriangles = Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == DreamCity::SignLettersMaterial && Surface.ExtraUVChannels == 0; });
	TestTrue(TEXT("the short one quads, the long one triangles"), bQuads && bTriangles);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsMaterialsTest, "DreamCity.Words.ACitysOwnMaterialsForItsWordsAreNamedBesideIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsMaterialsTest::RunTest(const FString& Parameters)
{
	// Each material once, sorted, its child beside the city named for it; two of one name told apart; none for no city.
	const TArray<FDreamCityWordMaterial> Made = MaterialsOf(TEXT("/Game/DreamCity/Island"),
		{ TEXT("/Game/Ads/MI_Ads_Back"), TEXT("/DreamCity/Kits/Materials/MI_NeonBrand"), TEXT("/DreamCity/Ads/MI_Ads_Back"), TEXT("/Game/Ads/MI_Ads_Back") });
	const TArray<FString> Children = { TEXT("/Game/DreamCity/Island_Words_MI_Ads_Back"), TEXT("/Game/DreamCity/Island_Words_MI_NeonBrand"),
		TEXT("/Game/DreamCity/Island_Words_MI_Ads_Back_2") };
	TestTrue(TEXT("each once, sorted, beside the city, a second of a name its _2"), Made.Num() == 3 && Made[0].Material == TEXT("/DreamCity/Ads/MI_Ads_Back")
		&& Made[0].Words == Children[0] && Made[1].Words == Children[1] && Made[2].Material == TEXT("/Game/Ads/MI_Ads_Back") && Made[2].Words == Children[2]);
	TestEqual(TEXT("a material's own child"), MaterialFor(Made, TEXT("/Game/Ads/MI_Ads_Back")), Children[2]);
	TestEqual(TEXT("one it has none of, itself"), MaterialFor(Made, TEXT("/Game/M_Other")), FString(TEXT("/Game/M_Other")));
	TestTrue(TEXT("no city, none"), MaterialsOf(FString(), { TEXT("/Game/Ads/MI_Ads_Back") }).IsEmpty());
	return true;
}

#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsKeptTest, "DreamCity.Words.ACitysAtlasIsKeptBesideItAndDrawnAgainOnlyWhenItsWordsChange",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsKeptTest::RunTest(const FString& Parameters)
{
	const FString Path = TEXT("/Temp/DreamCityWords/City_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	UDreamCityData* Data = NewObject<UDreamCityData>(CreatePackage(*Path), *FPackageName::GetShortName(Path), RF_Public | RF_Standalone);
	const TStrongObjectPtr<UDreamCityData> Held(Data);
	const FAtlas Laid = Lay({ Word(TEXT("Brindlo"), EDreamCityBrandFont::Condensed), Word(TEXT("\u82B1\u30DF\u30CC\u30A8"), EDreamCityBrandFont::CJK, true) });
	UTexture2D* Atlas = DreamCity::Project::KeepWordAtlas(*Data, Laid);
	if (!TestTrue(TEXT("drawn beside the city, as big as its words laid out, one channel of distance"), Atlas && Atlas->GetOutermost()->GetName() == Path + TEXT("_Words")
		&& Atlas->Source.GetSizeX() == Laid.Width && Atlas->Source.GetSizeY() == Laid.Height && Atlas->Source.GetFormat() == TSF_G8 && !Atlas->SRGB))
	{
		return false;
	}
	TestTrue(TEXT("and the city keeps it, with what it is drawn from"), Data->WordAtlas.Get() == Atlas && Data->WordAtlasFingerprint == Fingerprint(Laid.Cells));
	TArray64<uint8> Texels;
	Atlas->Source.GetMipData(Texels, 0);
	FAtlas Drawn = Laid;
	Draw(Drawn);
	TestTrue(TEXT("its texels the words' distances"), Texels.Num() == Drawn.Texels.Num() && FMemory::Memcmp(Texels.GetData(), Drawn.Texels.GetData(), Texels.Num()) == 0);

	// The same words again: as it is. Another word: drawn again. None: the city keeps none.
	UPackage* Package = Atlas->GetOutermost();
	TestTrue(TEXT("left for the city's saving to save"), Package->IsDirty());
	Package->SetDirtyFlag(false);
	TestTrue(TEXT("the same words, not drawn again"), DreamCity::Project::KeepWordAtlas(*Data, Laid) == Atlas && !Package->IsDirty());
	const FAtlas Other = Lay({ Word(TEXT("Brindle"), EDreamCityBrandFont::Condensed) });
	TestTrue(TEXT("another word, drawn again in the same asset"), DreamCity::Project::KeepWordAtlas(*Data, Other) == Atlas && Package->IsDirty()
		&& Data->WordAtlasFingerprint == Fingerprint(Other.Cells));
	Package->SetDirtyFlag(false);
	TestTrue(TEXT("no words, none kept"), DreamCity::Project::KeepWordAtlas(*Data, FAtlas()) == nullptr && Data->WordAtlas.IsNull() && Data->WordAtlasFingerprint == 0);
	// An asset of no package of its own draws none.
	const TStrongObjectPtr<UDreamCityData> Loose(NewObject<UDreamCityData>());
	TestTrue(TEXT("an asset in no package of its own, none"), DreamCity::Project::KeepWordAtlas(*Loose, Laid) == nullptr && Loose->WordAtlas.IsNull());
	return true;
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWordsGoneTest, "DreamCity.Words.ACityWhoseAtlasIsGoneGrowsItsWordsAsTriangles",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWordsGoneTest::RunTest(const FString& Parameters)
{
	// The island baked with its atlas of words, then grown again from its asset as a run, a level's PCG or its far cells grow
	// it: its words quads of its atlas where the atlas loads; with none, or one that is gone, triangles, as an older asset's.
	const FDreamCityCompiledCity Island = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")));
	if (!TestFalse(TEXT("the island compiles"), Island.HasErrors()))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(Island, DreamCity::Project::BuildCity(Island), *Data, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); });
	if (!TestFalse(TEXT("its words laid in an atlas"), Data->Expansion.Words.IsEmpty()))
	{
		return false;
	}
	// Its signs' words alone: its door plates, which an atlas of their own writes (City.md, The atlas of plates), aside.
	Data->Expansion.Plates.Reset();
	++Data->Revision;
	// A lot of the island's with a sign, grown by what Data grows by now: how many of its signs' words are quads, how many not.
	const auto Grown = [&Data]()
	{
		const TSharedRef<const FDreamCityExpansion> Expansion = Data->GetExpansionToGrow();
		FIntPoint QuadsAndTriangles(0, 0);
		for (const FDreamCityLot& Lot : Data->Lots)
		{
			for (const FDreamCityLetters& Sign : DreamCity::GrowBuilding(Lot, *Expansion).Letters)
			{
				(Sign.Cell.IsSet() ? QuadsAndTriangles.X : QuadsAndTriangles.Y) += 1;
			}
		}
		return QuadsAndTriangles;
	};
	Data->WordAtlas = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/DreamCity/Materials/T_NoWords.T_NoWords")));
	const FIntPoint Loaded = Grown();
	TestTrue(FString::Printf(TEXT("an atlas that loads: its words quads (%d quads, %d triangles)"), Loaded.X, Loaded.Y), Loaded.X > 0 && Loaded.Y == 0);
	TestTrue(TEXT("and what it grows by its own, as it is"), &*Data->GetExpansionToGrow() == &*Data->GetExpansionSnapshot());
	Data->WordAtlas = TSoftObjectPtr<UTexture2D>(FSoftObjectPath(TEXT("/DreamCity/Nowhere/T_Gone.T_Gone")));
	const FIntPoint Gone = Grown();
	TestTrue(FString::Printf(TEXT("an atlas gone: its words triangles (%d quads, %d triangles)"), Gone.X, Gone.Y), Gone.X == 0 && Gone.Y == Loaded.X);
	Data->WordAtlas.Reset();
	const FIntPoint None = Grown();
	TestTrue(FString::Printf(TEXT("no atlas: its words triangles (%d quads, %d triangles)"), None.X, None.Y), None.X == 0 && None.Y == Loaded.X);
	TestTrue(TEXT("its own expansion as it was"), !Data->GetExpansionSnapshot()->Words.IsEmpty());
	return true;
}
}

#endif
