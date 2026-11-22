// Copyright DreamMoon. All Rights Reserved.

// Signs: a grammar marks a sign's face with point("sign", Size = ...), and the city's words are written there -- upright
// on a tall face, along a line on a wide one -- by the bake and by every lot grown again from the asset alike; the signs of
// a building that give one Word say one word, and a district may give words of its own.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "DreamCityWords.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"
#include "Async/Async.h"
#include "HAL/IConsoleManager.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySignTests
{
	FBox2D Bounds(TConstArrayView<FVector2D> Corners)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& Corner : Corners)
		{
			Box += Corner;
		}
		return Box;
	}

	/** The small town, its lots' fronts each with a sign 2 m wide and 60 cm high 3 m up and one 50 cm wide and 2.4 m high
	 *  standing out at its end, and a third with another Word; the city's words, and a district's own where Own says. */
	DreamCityTests::FFileTable SignedFiles(const FString& CityWords, const FString& DistrictWords = FString())
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("    Boundary = rect("), *FString::Printf(TEXT("    SignWords = %s;\n    Boundary = rect("), *CityWords));
		if (!DistrictWords.IsEmpty())
		{
			City = City.Replace(TEXT("        Grammar = Box;"), *FString::Printf(TEXT("        Grammar = Box;\n        SignWords = %s;"), *DistrictWords));
		}
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Fascia Blade Other Screen
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Fascia -> point("sign", Size = (2m, 60cm), Offset = (0, 3m, 5cm))
    Blade  -> point("sign", Size = (50cm, 2.4m), Offset = (0, 5m, 5cm), Material = "Neon")
    Other  -> point("sign", Size = (2m, 60cm), Offset = (0, 7m, 5cm), Word = 1)
    Screen -> point("screen", Size = (1.2m, 1.8m), Offset = (0, 1.5m, 5cm))
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG");
		Files.Texts[TEXT("Lib/kits/Box.dck")] = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    palette Neon = { "/Game/Signs/MI_Red", "/Game/Signs/MI_Teal" };

    Panel { Size = (3m, 3m, 20cm); }
}
)DCK");
		return Files;
	}
}

namespace DreamCitySignTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignShapeTest, "DreamCity.Grammar.Signs.ASignsWordsFillItsFace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignShapeTest::RunTest(const FString& Parameters)
{
	const FString Font = DreamCity::Lettering::DefaultFont();
	TArray<FVector2D> Tall;
	if (!TestTrue(TEXT("the font reads"), DreamCity::Lettering::ShapeSign(TEXT("拉面馆"), Font, 60.0, 240.0, Tall)))
	{
		return false;
	}
	const FBox2D Up = Bounds(Tall);
	TestTrue(FString::Printf(TEXT("on a tall face, a character a line: %s"), *Up.ToString()), !Tall.IsEmpty() && Up.GetSize().Y > 2.0 * Up.GetSize().X);
	TestTrue(TEXT("within the face, clear of its edges"), Up.Min.X >= -30.0 * (1.0 - DreamCity::Lettering::SignMargin) - 0.5 && Up.Max.X <= 30.0 && Up.Min.Y >= -120.0 && Up.Max.Y <= 120.0);
	TestTrue(TEXT("filling it down"), Up.GetSize().Y > 240.0 * 0.6);

	TArray<FVector2D> Wide;
	DreamCity::Lettering::ShapeSign(TEXT("CAFE"), Font, 300.0, 60.0, Wide);
	const FBox2D Along = Bounds(Wide);
	TestTrue(FString::Printf(TEXT("on a wide face, along a line: %s"), *Along.ToString()), !Wide.IsEmpty() && Along.GetSize().X > 2.0 * Along.GetSize().Y);
	TestTrue(TEXT("within it"), Along.Min.X >= -150.0 && Along.Max.X <= 150.0 && Along.Min.Y >= -30.0 && Along.Max.Y <= 30.0);

	TArray<FVector2D> Long;
	DreamCity::Lettering::ShapeSign(TEXT("A VERY LONG NAME INDEED"), Font, 100.0, 40.0, Long);
	TestTrue(TEXT("words too long for it drawn smaller"), Bounds(Long).GetSize().X <= 100.0 * (1.0 - 2.0 * DreamCity::Lettering::SignMargin) + 0.5);
	TArray<FVector2D> None;
	TestTrue(TEXT("nothing written for no words"), DreamCity::Lettering::ShapeSign(TEXT("  "), Font, 100.0, 40.0, None) && None.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignUprightFormsTest, "DreamCity.Grammar.Signs.AnUprightSignWritesEachCharacterInItsUprightForm",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignUprightFormsTest::RunTest(const FString& Parameters)
{
	const FString Cjk = DreamCity::Lettering::DefaultFont();
	const FString Latin = FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts/Roboto-Regular.ttf"));
	const auto Of = [](const std::initializer_list<uint32> Codes)
	{
		FString Text;
		for (const uint32 Code : Codes)
		{
			Text.AppendChar(static_cast<TCHAR>(Code));
		}
		return Text;
	};
	// The second of two characters down a face 60 wide and 240 high: what is written below its middle; its line's middle 50.4 x
	// 0.5 below it, the em the face's width less its margins.
	const auto Second = [](TConstArrayView<FVector2D> Points)
	{
		FBox2D Box(ForceInit);
		for (const FVector2D& At : Points)
		{
			if (At.Y < 0.0)
			{
				Box += At;
			}
		}
		return Box;
	};
	const double LineMiddle = -0.5 * 60.0 * (1.0 - 2.0 * DreamCity::Lettering::SignMargin);

	// The long vowel mark down an upright sign: a stroke running down it, where along a line it runs across; its outline alike.
	TArray<FVector2D> Up;
	TArray<FVector2D> Along;
	TArray<TArray<FVector2D>> Rings;
	DreamCity::Lettering::ShapeSign(Of({ 0x30E9, 0x30FC }), Cjk, 60.0, 240.0, Up);
	DreamCity::Lettering::ShapeSign(Of({ 0x30FC }), Cjk, 240.0, 60.0, Along);
	DreamCity::Lettering::ShapeSignOutline(Of({ 0x30E9, 0x30FC }), Cjk, 60.0, 240.0, Rings);
	TArray<FVector2D> Outline;
	for (const TArray<FVector2D>& Ring : Rings)
	{
		Outline.Append(Ring);
	}
	const FBox2D Mark = Second(Up);
	const FBox2D Across = Bounds(Along);
	const FBox2D Drawn = Second(Outline);
	TestTrue(FString::Printf(TEXT("the long vowel mark runs down an upright sign (%s), across a line along one (%s)"), *Mark.ToString(), *Across.ToString()),
		Mark.bIsValid && Mark.GetSize().Y > 2.0 * Mark.GetSize().X && Across.GetSize().X > 2.0 * Across.GetSize().Y);
	TestTrue(FString::Printf(TEXT("its outline the same (%s)"), *Drawn.ToString()), Drawn.bIsValid && Drawn.GetSize().Y > 2.0 * Drawn.GetSize().X);

	// A comma, along a line at the bottom left of its square. DroidSansFallback's table of forms for upright text names other
	// glyphs -- a ring for the long vowel mark, two bars for the comma -- and is not believed: its comma stands upright as it is,
	// and its long vowel mark above is turned. A face whose table holds -- Windows' NotoSansSC-VF, where the machine has it --
	// writes its own form: the comma at the top right.
	const auto CommaAt = [&Of, &Second, LineMiddle](const FString& Face, const bool bUpright)
	{
		TArray<FVector2D> Corners;
		if (bUpright)
		{
			DreamCity::Lettering::ShapeSign(Of({ 0x3042, 0x3001 }), Face, 60.0, 240.0, Corners);
			return Second(Corners).GetCenter() - FVector2D(0.0, LineMiddle);
		}
		DreamCity::Lettering::ShapeSign(Of({ 0x3001 }), Face, 240.0, 60.0, Corners);
		return Bounds(Corners).GetCenter();
	};
	const FVector2D DroidUp = CommaAt(Cjk, true);
	const FVector2D DroidAlong = CommaAt(Cjk, false);
	TestTrue(FString::Printf(TEXT("DroidSansFallback's comma as it stands upright (%s), as along a line (%s)"), *DroidUp.ToString(), *DroidAlong.ToString()),
		DroidUp.X < 0.0 && DroidUp.Y < 0.0 && DroidAlong.X < 0.0 && DroidAlong.Y < 0.0);
	const FString Noto = TEXT("C:/Windows/Fonts/NotoSansSC-VF.ttf");
	if (FPaths::FileExists(Noto))
	{
		const FVector2D NotoUp = CommaAt(Noto, true);
		const FVector2D NotoAlong = CommaAt(Noto, false);
		TestTrue(FString::Printf(TEXT("NotoSansSC-VF's comma at the top right upright, its own form (%s), the bottom left along a line (%s)"), *NotoUp.ToString(),
			*NotoAlong.ToString()), NotoUp.X > 0.0 && NotoUp.Y > 0.0 && NotoAlong.X < 0.0 && NotoAlong.Y < 0.0);
		TArray<FVector2D> NotoMark;
		DreamCity::Lettering::ShapeSign(Of({ 0x30E9, 0x30FC }), Noto, 60.0, 240.0, NotoMark);
		const FBox2D Down = Second(NotoMark);
		TestTrue(FString::Printf(TEXT("NotoSansSC-VF's long vowel mark runs down, its own form (%s)"), *Down.ToString()), Down.bIsValid && Down.GetSize().Y > 2.0 * Down.GetSize().X);
	}
	else
	{
		AddInfo(TEXT("no NotoSansSC-VF here: a face's own forms for upright text not tried"));
	}

	// A face with no forms for upright text: a hyphen down an upright sign turned to run down it; a letter as it stands.
	TArray<FVector2D> Hyphen;
	TArray<FVector2D> HyphenAlong;
	DreamCity::Lettering::ShapeSign(TEXT("A-"), Latin, 60.0, 240.0, Hyphen);
	DreamCity::Lettering::ShapeSign(TEXT("-"), Latin, 240.0, 60.0, HyphenAlong);
	const FBox2D Dash = Second(Hyphen);
	const FBox2D DashAlong = Bounds(HyphenAlong);
	TestTrue(FString::Printf(TEXT("a hyphen turned to run down an upright sign (%s), across along a line (%s)"), *Dash.ToString(), *DashAlong.ToString()),
		Dash.bIsValid && Dash.GetSize().Y > 2.0 * Dash.GetSize().X && DashAlong.GetSize().X > 2.0 * DashAlong.GetSize().Y);
	TArray<FVector2D> Letters;
	DreamCity::Lettering::ShapeSign(TEXT("AB"), Latin, 60.0, 240.0, Letters);
	const FBox2D B = Second(Letters);
	TestTrue(FString::Printf(TEXT("a letter upright as it stands, taller than wide (%s)"), *B.ToString()), B.bIsValid && B.GetSize().Y > B.GetSize().X);
	return true;
}
}

namespace DreamCitySignTests
{
	/**
	 * Of each character of Text in Face, alone on a face 200 square: the points of a grid over it where its triangles
	 * (ShapeSign) fill otherwise than its outline does (ShapeSignOutline, Fills: wherever it winds round a point, as a font
	 * fills), more than a thirtieth of the em from the outline's edges -- the triangles' curves cut coarser stand off it less
	 * than that -- and where two triangles lie over one point. "X 12" for each character with any, none where the face
	 * cannot be read.
	 */
	void FillsOf(const FString& Face, const FString& Text, TArray<FString>& OutWrong, TArray<FString>& OutTwice)
	{
		for (const TCHAR Character : Text)
		{
			const FString One(1, &Character);
			TArray<FVector2D> Corners;
			TArray<TArray<FVector2D>> Rings;
			if (!DreamCity::Lettering::ShapeSign(One, Face, 200.0, 200.0, Corners) || !DreamCity::Lettering::ShapeSignOutline(One, Face, 200.0, 200.0, Rings) || Rings.IsEmpty())
			{
				continue;
			}
			FBox2D Box(ForceInit);
			for (const TArray<FVector2D>& Ring : Rings)
			{
				for (const FVector2D& At : Ring)
				{
					Box += At;
				}
			}
			const double Near = 200.0 * (1.0 - 2.0 * DreamCity::Lettering::SignMargin) * DreamCity::Lettering::SignLine / 30.0;
			int32 Wrong = 0;
			int32 Twice = 0;
			constexpr int32 N = 64;
			for (int32 Y = 0; Y < N; ++Y)
			{
				for (int32 X = 0; X < N; ++X)
				{
					const FVector2D At(FMath::Lerp(Box.Min.X, Box.Max.X, (X + 0.5) / N), FMath::Lerp(Box.Min.Y, Box.Max.Y, (Y + 0.5) / N));
					double Edge = TNumericLimits<double>::Max();
					for (const TArray<FVector2D>& Ring : Rings)
					{
						for (int32 Index = 0; Index < Ring.Num(); ++Index)
						{
							const FVector2D A = Ring[Index];
							const FVector2D AB = Ring[(Index + 1) % Ring.Num()] - A;
							const double T = FMath::Clamp(FVector2D::DotProduct(At - A, AB) / FMath::Max(AB.SizeSquared(), UE_DOUBLE_SMALL_NUMBER), 0.0, 1.0);
							Edge = FMath::Min(Edge, FVector2D::Distance(At, A + AB * T));
						}
					}
					if (Edge < Near)
					{
						continue;
					}
					// Covered on a triangle's edge or in it; inside two, not on an edge they share.
					int32 Covering = 0;
					int32 Within = 0;
					for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
					{
						const FVector2D& A = Corners[Index];
						const FVector2D& B = Corners[Index + 1];
						const FVector2D& C = Corners[Index + 2];
						const double S = FVector2D::CrossProduct(B - A, C - A) >= 0.0 ? 1.0 : -1.0;
						const double Least = FMath::Min3(FVector2D::CrossProduct(B - A, At - A) * S, FVector2D::CrossProduct(C - B, At - B) * S, FVector2D::CrossProduct(A - C, At - C) * S);
						Covering += Least >= 0.0 ? 1 : 0;
						Within += Least > 1e-6 ? 1 : 0;
					}
					Wrong += (Covering > 0) != DreamCity::Lettering::Fills(Rings, At) ? 1 : 0;
					Twice += Within > 1 ? 1 : 0;
				}
			}
			if (Wrong > 0)
			{
				OutWrong.Add(FString::Printf(TEXT("%s %d"), *One, Wrong));
			}
			if (Twice > 0)
			{
				OutTwice.Add(FString::Printf(TEXT("%s %d"), *One, Twice));
			}
		}
	}
}

namespace DreamCitySignTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignFillTest, "DreamCity.Grammar.Signs.ASignsTrianglesFillItsGlyphsAsTheirFaceDoesThoughTheirContoursOverlap",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignFillTest::RunTest(const FString& Parameters)
{
	// The library's faces, and Windows' Bahnschrift where the machine has it: a variable face whose e, M and 6 are of contours
	// that overlap, which sorted into outers and holes filled them otherwise than the face does.
	const FString Fonts = FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts"));
	const FString Latin = TEXT("eM6aBgKettle&Moss0123456789");
	struct FFace
	{
		FString File;
		FString Text;
	};
	TArray<FFace> Faces = { { FPaths::Combine(Fonts, TEXT("Roboto-Regular.ttf")), Latin }, { FPaths::Combine(Fonts, TEXT("Roboto-Black.ttf")), Latin },
		{ DreamCity::Lettering::DefaultFont(), FString() + TCHAR(0x82B1) + TCHAR(0x66F8) + TCHAR(0x623F) + TCHAR(0x9EBA) + TCHAR(0x9152) + TCHAR(0x5834) } };
	const FString Bahnschrift = TEXT("C:/Windows/Fonts/bahnschrift.ttf");
	if (FPaths::FileExists(Bahnschrift))
	{
		Faces.Add({ Bahnschrift, Latin });
	}
	else
	{
		AddInfo(TEXT("no Bahnschrift here: a face whose contours overlap not tried"));
	}
	for (const FFace& Face : Faces)
	{
		TArray<FString> Wrong;
		TArray<FString> Twice;
		FillsOf(Face.File, Face.Text, Wrong, Twice);
		TestTrue(FString::Printf(TEXT("%s's glyphs filled as their outlines (otherwise: %s)"), *FPaths::GetCleanFilename(Face.File), *FString::Join(Wrong, TEXT(", "))), Wrong.IsEmpty());
		TestTrue(FString::Printf(TEXT("%s's triangles over none of each other (%s)"), *FPaths::GetCleanFilename(Face.File), *FString::Join(Twice, TEXT(", "))), Twice.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignOutlineTest, "DreamCity.Grammar.Signs.ASignsOutlineStandsWhereItsTrianglesDoItsCurvesCutFiner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignOutlineTest::RunTest(const FString& Parameters)
{
	// Round letters along a wide face and down a tall one: their outline in the same places at the same size as their
	// triangles, filled where they are, its curves cut into many more pieces than the triangles' few.
	const FString Font = DreamCity::Lettering::DefaultFont();
	struct FFace
	{
		const TCHAR* Text;
		FVector2D Size;
	};
	for (const FFace& Face : { FFace{ TEXT("Oo&"), FVector2D(300.0, 60.0) }, FFace{ TEXT("OBO"), FVector2D(60.0, 240.0) } })
	{
		TArray<FVector2D> Corners;
		TArray<TArray<FVector2D>> Rings;
		if (!TestTrue(FString::Printf(TEXT("%s: written both ways"), Face.Text), DreamCity::Lettering::ShapeSign(Face.Text, Font, Face.Size.X, Face.Size.Y, Corners)
			&& DreamCity::Lettering::ShapeSignOutline(Face.Text, Font, Face.Size.X, Face.Size.Y, Rings) && !Corners.IsEmpty() && !Rings.IsEmpty()))
		{
			continue;
		}
		FBox2D Outline(ForceInit);
		int32 Points = 0;
		for (const TArray<FVector2D>& Ring : Rings)
		{
			for (const FVector2D& At : Ring)
			{
				Outline += At;
			}
			Points += Ring.Num();
		}
		const FBox2D Triangles = Bounds(Corners);
		// The triangles' curves stand off the outline's by no more than a fortieth of the em, a little of the face.
		const double Near = FMath::Min(Face.Size.X, Face.Size.Y) * 0.03;
		TestTrue(FString::Printf(TEXT("%s: the outline where the triangles are (%s, %s)"), Face.Text, *Outline.ToString(), *Triangles.ToString()),
			Outline.Min.Equals(Triangles.Min, Near) && Outline.Max.Equals(Triangles.Max, Near));
		int32 Filled = 0;
		const int32 Total = Corners.Num() / 3;
		for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
		{
			Filled += DreamCity::Lettering::Fills(Rings, (Corners[Index] + Corners[Index + 1] + Corners[Index + 2]) / 3.0) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("%s: the triangles' middles filled by the outline (%d of %d)"), Face.Text, Filled, Total), Filled * 20 >= Total * 19);
		TSet<FVector2D> Distinct(Corners);
		TestTrue(FString::Printf(TEXT("%s: its curves cut finer (%d points, the triangles %d)"), Face.Text, Points, Distinct.Num()), Points >= 2 * Distinct.Num());
		TestFalse(FString::Printf(TEXT("%s: nothing filled off its face"), Face.Text), DreamCity::Lettering::Fills(Rings, Face.Size));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTimetableShapeTest, "DreamCity.Grammar.Signs.ATimetableListsItsLinesStops",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTimetableShapeTest::RunTest(const FString& Parameters)
{
	const FString Font = DreamCity::Lettering::DefaultFont();
	const TArray<FString> Stops = { TEXT("东门"), TEXT("商业区南"), TEXT("Southbank"), TEXT("西门") };
	TArray<FVector2D> Here;
	FString Missing;
	if (!TestTrue(TEXT("the font reads"), DreamCity::Lettering::ShapeTimetable(TEXT("环01"), Stops, 1, Font, 36.0, 79.0, Here, &Missing)))
	{
		return false;
	}
	TestEqual(TEXT("the font has every character, the mark's too"), Missing, FString());
	const FBox2D Whole = Bounds(Here);
	const double Across = 18.0 * (1.0 - 2.0 * DreamCity::Lettering::SignMargin) + 0.5;
	const double Up = 39.5 * (1.0 - 2.0 * DreamCity::Lettering::SignMargin) + 0.5;
	TestTrue(FString::Printf(TEXT("within the face, clear of its edges: %s"), *Whole.ToString()), !Here.IsEmpty() && Whole.Min.X >= -Across && Whole.Max.X <= Across && Whole.Min.Y >= -Up && Whole.Max.Y <= Up);
	TestTrue(FString::Printf(TEXT("its widest line across it: %s"), *Whole.ToString()), Whole.GetSize().X > 2.0 * Across * 0.85);
	// Many short names fill it down.
	TArray<FVector2D> Many;
	DreamCity::Lettering::ShapeTimetable(TEXT("环01"), { TEXT("东门"), TEXT("南岸"), TEXT("西门"), TEXT("北站"), TEXT("港口"), TEXT("钟塔"), TEXT("新桥"), TEXT("旧城") }, 3, Font, 36.0, 79.0, Many);
	TestTrue(FString::Printf(TEXT("eight short names filling it down: %s"), *Bounds(Many).ToString()), Bounds(Many).GetSize().Y > 79.0 * 0.7 && Bounds(Many).Max.Y <= Up && Bounds(Many).Min.Y >= -Up);

	// The title across the top, a line each stop under it from the left, the stop it stands at marked.
	TArray<FVector2D> Title;
	DreamCity::Lettering::ShapeTimetable(TEXT("环01"), {}, INDEX_NONE, Font, 36.0, 79.0, Title);
	TestTrue(TEXT("the title at the top"), !Title.IsEmpty() && Bounds(Title).Min.Y > Up - 79.0 * 0.25);
	TArray<FVector2D> Unmarked;
	DreamCity::Lettering::ShapeTimetable(TEXT("环01"), Stops, INDEX_NONE, Font, 36.0, 79.0, Unmarked);
	TestTrue(TEXT("the stop it stands at marked"), Here.Num() > Unmarked.Num());
	TestTrue(FString::Printf(TEXT("its stops from the left: %s"), *Bounds(Unmarked).ToString()), Bounds(Unmarked).Min.X < -Across / 3.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignWordsTest, "DreamCity.City.Signs.ABuildingsSignsAreWrittenWithItsCitysWords",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignWordsTest::RunTest(const FString& Parameters)
{
	// A sign says how big its face is.
	{
		DreamCityTests::FFileTable Files = SignedFiles(TEXT("(\"Ramen\", \"Cafe\")"));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Files.Texts[TEXT("Lib/grammars/Box.dcg")].Replace(TEXT("point(\"sign\", Size = (2m, 60cm), Offset = (0, 3m, 5cm))"), TEXT("point(\"sign\", Offset = (0, 3m, 5cm))"));
		const FDreamCityCompiledCity Unsized = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		TestTrue(TEXT("a sign without a Size is an error"), Unsized.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
		{
			return Each.Severity == EDreamCityDiagnosticSeverity::Error && Each.Message.Contains(TEXT("a sign says how big its face is"));
		}));
	}
	{
		const DreamCityTests::FFileTable Files = SignedFiles(TEXT("(\"Ramen\", 3)"));
		const FDreamCityCompiledCity Empty = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		TestTrue(TEXT("SignWords that are not words is an error"), Empty.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Message.Contains(TEXT("SignWords are the words")); }));
	}

	const DreamCityTests::FFileTable Files = SignedFiles(TEXT("(\"拉面\", \"咖啡\", \"書店\", \"薬局\")"), TEXT("(\"BAR\")"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : City.Diagnostics)
		{
			AddInfo(Each.Message);
		}
		return false;
	}
	TestEqual(TEXT("the city's words"), City.Definition.SignWords.Num(), 4);
	TestTrue(TEXT("and the district's"), City.Definition.Districts.Num() == 1 && City.Definition.Districts[0].SignWords == TArray<FString>({ TEXT("BAR") }));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);

	// Each front marks its three signs: their sizes, their words' numbers and what they are drawn in, a palette drawn for the
	// building.
	const FDreamCityGrammarOutput* Front = Built.Buildings.FindByPredicate([](const FDreamCityGrammarOutput& Building)
	{
		return Building.Points.FilterByPredicate([](const FDreamCityGrammarPoint& Point) { return Point.Tags.Contains(DreamCity::Grammar::SignTag); }).Num() == 3;
	});
	if (!TestNotNull(TEXT("a building with its three signs"), Front))
	{
		return false;
	}
	const TArray<FDreamCityGrammarPoint> Signs = Front->Points.FilterByPredicate([](const FDreamCityGrammarPoint& Point) { return Point.Tags.Contains(DreamCity::Grammar::SignTag); });
	TestTrue(TEXT("the fascia's size and word"), Signs[0].Size.Equals(FVector2D(200.0, 60.0)) && Signs[0].Word == 0 && Signs[0].Material.IsNone());
	TestTrue(TEXT("the blade's, in a colour of the palette"), Signs[1].Size.Equals(FVector2D(50.0, 240.0))
		&& (Signs[1].Material == TEXT("/Game/Signs/MI_Red") || Signs[1].Material == TEXT("/Game/Signs/MI_Teal")));
	TestEqual(TEXT("the third's word"), Signs[2].Word, 1);

	// One number, one word, on one building; a district's words over the city's.
	const FDreamCityLot& Lot = Built.Layout.Lots[0];
	const TArray<FString> Words = { TEXT("A"), TEXT("B"), TEXT("C"), TEXT("D"), TEXT("E"), TEXT("F"), TEXT("G") };
	TestEqual(TEXT("the same number, the same word"), DreamCity::SignWord(Lot, 3, Words), DreamCity::SignWord(Lot, 3, Words));
	TSet<FString> Drawn;
	for (int32 Word = 0; Word < 16; ++Word)
	{
		Drawn.Add(DreamCity::SignWord(Lot, Word, Words));
	}
	TestTrue(TEXT("numbers draw different words"), Drawn.Num() > 2);
	TArray<FDreamCitySignWords> ByDistrict = { { FDreamCityId(), { TEXT("City") } }, { Lot.District, { TEXT("Own") } } };
	TestEqual(TEXT("the district's own"), DreamCity::SignWordsFor(ByDistrict, Lot)[0], FString(TEXT("Own")));
	ByDistrict.RemoveAt(1);
	TestEqual(TEXT("else the city's"), DreamCity::SignWordsFor(ByDistrict, Lot)[0], FString(TEXT("City")));

	// Baked: the words on every sign -- the district's, BAR -- and no place to go to at any of them.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const auto TrianglesIn = [](TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const FString& Material)
	{
		int32 Count = 0;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			Count += Surface.Kind == EDreamCitySurfaceKind::Building && Surface.Material == Material ? Surface.Indices.Num() / 3 : 0;
		}
		return Count;
	};
	TestTrue(TEXT("the fascias' words, in the plugin's neon"), TrianglesIn(Data->Surfaces, DreamCity::SignLettersMaterial) > 0);
	TestTrue(TEXT("the blades', in the palette's"), TrianglesIn(Data->Surfaces, TEXT("/Game/Signs/MI_Red")) + TrianglesIn(Data->Surfaces, TEXT("/Game/Signs/MI_Teal")) > 0);
	// Each a surface of words, which a cell bakes out of distance fields and traced rays; no other surface said to be words.
	const auto IsSign = [](const FString& Material) { return Material == DreamCity::SignLettersMaterial || Material == TEXT("/Game/Signs/MI_Red") || Material == TEXT("/Game/Signs/MI_Teal"); };
	TestTrue(TEXT("the signs' words surfaces of words, nothing else"), !Data->Surfaces.ContainsByPredicate([&IsSign](const FDreamCitySurfaceMesh& Surface)
	{
		return Surface.bLetters != (Surface.Kind == EDreamCitySurfaceKind::Building && IsSign(Surface.Material));
	}));
	TestFalse(TEXT("no sign is a place"), Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.Tags.Contains(DreamCity::Grammar::SignTag); }));
	// A screen's face is kept, as big as it said, for what draws over it.
	const FDreamCityPoint* Screen = Data->Points.FindByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::PointTags::Screen); });
	TestTrue(TEXT("a screen kept with its size"), Screen && Screen->Size.Equals(FVector2D(120.0, 180.0)) && Screen->Lot.IsValid());
	TestTrue(TEXT("and no other point has a size"), !Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return !Point.HasTag(DreamCity::PointTags::Screen) && !Point.Size.IsZero(); }));
	TestTrue(TEXT("the asset keeps the words"), DreamCity::SignWordsFor(Data->Expansion.SignWords, Lot).Num() == 1);
	TestTrue(TEXT("and what they are drawn in, to cook"), Data->RuntimeAssets.ContainsByPredicate([](const FSoftObjectPath& Path) { return Path.ToString().StartsWith(DreamCity::SignLettersMaterial); }));

	// Grown again from the asset, lot by lot: the bake's words, triangle for triangle.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Instances;
	FDreamCityBuildingTarget Whole(Surfaces, Instances);
	int32 Lettered = 0;
	for (const FDreamCityLot& Each : Data->Lots)
	{
		const FDreamCityBuilding Building = DreamCity::GrowBuilding(Each, Data->Expansion);
		Lettered += Building.Letters.IsEmpty() ? 0 : 1;
		Whole.Add(Building);
	}
	TestTrue(TEXT("lots grown again have their words"), Lettered > 0);
	const TArray<FDreamCitySurfaceMesh> Baked = Data->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; });
	TestTrue(TEXT("the bake's, triangle for triangle"), DreamCityTests::SameSurfaces(Surfaces, Baked));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySignShapedTest, "DreamCity.Grammar.Signs.ALineTheEngineShapesIsKernedItsLigaturesOneGlyphAndElseAsItsGlyphsAdvance",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySignShapedTest::RunTest(const FString& Parameters)
{
	using DreamCity::Lettering::ShapeSign;
	const FString Bold = FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts/Roboto-Bold.ttf"));
	const FString Light = FPaths::Combine(FPaths::EngineContentDir(), TEXT("Slate/Fonts/Roboto-Light.ttf"));
	const FString Cjk = DreamCity::Lettering::DefaultFont();
	// Latin and a Chinese character its face lacks; a character no face has (one for private use) amid Latin.
	const FString Flower = FString(TEXT("Hana ")) + TCHAR(0x82B1);
	const FString Shop = FString() + TCHAR(0x82B1) + TCHAR(0x5E97);
	const FString Unwritten = FString(TEXT("HI")) + TCHAR(0xE000) + TEXT("H");
	const TArray<TPair<FString, FString>> Asked = {
		{ TEXT("AVATAR"), Bold }, { TEXT("HIH"), Bold }, { TEXT("fifty"), Bold }, { Flower, Bold }, { Unwritten, Bold }, { TEXT("AVATAR"), Light },
		{ TEXT("  AVATAR "), Bold }, { TEXT("AVATAR"), TEXT("Nowhere/None.ttf") }, { TEXT("   "), Bold } };
	const TArray<FDreamCityShapedLine> Lines = DreamCity::Lettering::ShapeWithEngine(Asked);
	TestEqual(TEXT("each line once, trimmed; none of a face that cannot be read, nor of none"), Lines.Num(), 6);
	const auto LineOf = [&Lines](const FString& Text, const FString& Font) { return DreamCity::Words::FindShaped(Lines, Text, Font); };
	// Written along a line on a face wide enough for any of them, at one size.
	const auto Written = [](const FString& Text, const FString& Font, const FDreamCityShapedLine* Line, FString* Missing = nullptr)
	{
		TArray<FVector2D> Corners;
		ShapeSign(Text, Font, 4000.0, 100.0, Corners, Missing, Line);
		return Corners;
	};

	// Kerned: its pairs drawn closer, the same glyphs.
	const FDreamCityShapedLine* Avatar = LineOf(TEXT("AVATAR"), Bold);
	if (!TestTrue(TEXT("AVATAR shaped in bold, its own glyphs"), Avatar && Avatar->Glyphs.Num() == 6 && !Avatar->Glyphs.ContainsByPredicate([](const FDreamCityShapedGlyph& Each) { return Each.bFallback; })))
	{
		return false;
	}
	const TArray<FVector2D> Kerned = Written(TEXT("AVATAR"), Bold, Avatar);
	const TArray<FVector2D> Unkerned = Written(TEXT("AVATAR"), Bold, nullptr);
	TestTrue(FString::Printf(TEXT("kerned narrower (%.2f, by its glyphs' own advances %.2f), its glyphs the same"), Bounds(Kerned).GetSize().X, Bounds(Unkerned).GetSize().X),
		Bounds(Kerned).GetSize().X < Bounds(Unkerned).GetSize().X - 5.0 && Kerned.Num() == Unkerned.Num());
	// Its pairs that kern not, and a face with no table of kerning, as their glyphs advance, to the bit: an em to the pixel.
	TestTrue(TEXT("HIH as its glyphs advance"), LineOf(TEXT("HIH"), Bold) && Written(TEXT("HIH"), Bold, LineOf(TEXT("HIH"), Bold)) == Written(TEXT("HIH"), Bold, nullptr));
	TestTrue(TEXT("AVATAR in light, a face with no kerning table, as its glyphs advance"), LineOf(TEXT("AVATAR"), Light)
		&& Written(TEXT("AVATAR"), Light, LineOf(TEXT("AVATAR"), Light)) == Written(TEXT("AVATAR"), Light, nullptr));
	// A ligature's characters one glyph.
	const FDreamCityShapedLine* Fifty = LineOf(TEXT("fifty"), Bold);
	TestTrue(FString::Printf(TEXT("fifty's fi one glyph (%d)"), Fifty ? Fifty->Glyphs.Num() : -1), Fifty && Fifty->Glyphs.Num() == 4);

	// What its face lacks in the default face, at its em, the rest in its own; a word it lacks all of in the default face.
	TestEqual(TEXT("a word of Latin and Chinese keeps its face"), DreamCity::Lettering::FaceFor(Flower, Bold), Bold);
	TestEqual(TEXT("one of Chinese alone the default face"), DreamCity::Lettering::FaceFor(Shop, Bold), Cjk);
	TestEqual(TEXT("one of spaces alone its own"), DreamCity::Lettering::FaceFor(TEXT("  "), Bold), Bold);
	const FDreamCityShapedLine* Hana = LineOf(Flower, Bold);
	const int32 Fallen = Hana ? Hana->Glyphs.FilterByPredicate([](const FDreamCityShapedGlyph& Each) { return Each.bFallback; }).Num() : -1;
	TestTrue(FString::Printf(TEXT("Hana in bold, its Chinese character the default face's (%d of %d)"), Fallen, Hana ? Hana->Glyphs.Num() : -1), Hana && Hana->Glyphs.Num() == 5 && Fallen == 1
		&& Hana->Glyphs.Last().bFallback);
	FString ShapedMissing;
	FString OwnMissing;
	const TArray<FVector2D> HanaShaped = Written(Flower, Bold, Hana, &ShapedMissing);
	const TArray<FVector2D> HanaOwn = Written(Flower, Bold, nullptr, &OwnMissing);
	const TArray<FVector2D> Latin = Written(TEXT("Hana"), Bold, nullptr);
	TestTrue(TEXT("written whole, shaped or not, nothing missing"), ShapedMissing.IsEmpty() && OwnMissing.IsEmpty() && HanaShaped.Num() == HanaOwn.Num() && HanaShaped.Num() > Latin.Num());
	// Its Latin in bold, as the Latin alone is but for where it stands: its glyphs' shapes the same.
	const auto Widths = [](TConstArrayView<FVector2D> Corners, const int32 Count)
	{
		return Bounds(Corners.Left(FMath::Min(Count, Corners.Num()))).GetSize();
	};
	TestTrue(TEXT("its Latin bold"), Widths(HanaOwn, Latin.Num()).Equals(Bounds(Latin).GetSize(), 0.01) && Widths(HanaShaped, Latin.Num()).Equals(Bounds(Latin).GetSize(), 0.01));
	// Its Chinese character after it, as high as the default face writes it at the line's em.
	TArray<FVector2D> Alone;
	ShapeSign(FString() + TCHAR(0x82B1), Cjk, 4000.0, 100.0, Alone);
	const FBox2D Character = Bounds(MakeArrayView(HanaShaped).RightChop(Latin.Num()));
	TestTrue(FString::Printf(TEXT("its Chinese character the default face's size (%s, alone %s), after its Latin"), *Character.GetSize().ToString(), *Bounds(Alone).GetSize().ToString()),
		Character.GetSize().Equals(Bounds(Alone).GetSize(), 0.01) && Character.Min.X > Bounds(MakeArrayView(HanaShaped).Left(Latin.Num())).Max.X);

	// A character no face has a space, said, shaped or not.
	FString Said;
	FString SaidOwn;
	const FDreamCityShapedLine* Gap = LineOf(Unwritten, Bold);
	Written(Unwritten, Bold, Gap, &Said);
	Written(Unwritten, Bold, nullptr, &SaidOwn);
	TestTrue(TEXT("what no face has said, shaped or not"), Gap && Gap->Glyphs.Num() == 3 && Said == FString() + TCHAR(0xE000) && SaidOwn == Said);
	TestTrue(TEXT("and room left for it"), Gap && Written(Unwritten, Bold, Gap) == Written(Unwritten, Bold, nullptr));

	// A line of another word, or another face, not written by; an upright sign writes its own characters.
	TestTrue(TEXT("another word's line not used"), Written(TEXT("HIHI"), Bold, LineOf(TEXT("HIH"), Bold)) == Written(TEXT("HIHI"), Bold, nullptr));
	TestTrue(TEXT("another face's not"), Written(TEXT("AVATAR"), Light, Avatar) == Written(TEXT("AVATAR"), Light, nullptr));
	TArray<FVector2D> UpShaped;
	TArray<FVector2D> UpOwn;
	ShapeSign(TEXT("AVATAR"), Bold, 60.0, 600.0, UpShaped, nullptr, Avatar);
	ShapeSign(TEXT("AVATAR"), Bold, 60.0, 600.0, UpOwn);
	TestTrue(TEXT("an upright sign as it was"), !UpOwn.IsEmpty() && UpShaped == UpOwn);

	// Only on the game thread, where the engine's font cache can be made: none on a thread of its own.
	const int32 Elsewhere = Async(EAsyncExecution::Thread, [&Asked]() { return DreamCity::Lettering::ShapeWithEngine(Asked).Num(); }).Get();
	TestEqual(TEXT("none off the game thread"), Elsewhere, 0);
	TestEqual(TEXT("and the same again on it"), DreamCity::Lettering::ShapeWithEngine(Asked).Num(), Lines.Num());
	// A console variable changed after it: what the engine's font cache leaves behind it told so, and there to be told.
	if (IConsoleVariable* Shape = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.ShapeWords")))
	{
		Shape->Set(Shape->GetBool(), ECVF_SetByCode);
	}
	IConsoleManager::Get().CallAllConsoleVariableSinks();
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
