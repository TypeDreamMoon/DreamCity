// Copyright DreamMoon. All Rights Reserved.

// Signs: a grammar marks a sign's face with point("sign", Size = ...), and the city's words are written there -- upright
// on a tall face, along a line on a wide one -- by the bake and by every lot grown again from the asset alike; the signs of
// a building that give one Word say one word, and a district may give words of its own.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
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

using namespace DreamCitySignTests;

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

#endif // WITH_DEV_AUTOMATION_TESTS
