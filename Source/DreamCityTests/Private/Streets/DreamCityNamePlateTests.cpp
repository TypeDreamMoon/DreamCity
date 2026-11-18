// Copyright DreamMoon. All Rights Reserved.

// Name plates: a road's title, written where a profile marks a plate's face. The words are the filled outlines of a font's
// glyphs -- Chinese as well as Latin -- holes left open, in the font's em, centred, and smaller where they would run too
// wide; they face the way the face does and read left to right from in front of it. The .dct gives a road its title, the
// network keeps it, the profiles read whether there is one, and the bake writes it on each face marked, keeping no point.

#include "DreamCityBuildings.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNamePlateTests
{
	/** A corner profile standing a plate by either end of each corner, for the road that comes in there where it has a
	 *  title, both its faces marked. */
	const TCHAR* const Plates = TEXT(R"DCG(profile Plates(Kit = "@dreamcity/kits/Plates", Corner = true)
{
    Section -> split(X) "[Back][Verge]"
    Back(Size = 1m, Scalable) -> nil
    Verge(Size = 60cm) -> split(Y) "[FirstName][Middle][LastName]"
    Middle(Size = 1m, Scalable) -> nil
    FirstName(Size = 1m) when corner.first_titled > 0 -> NameFront NameBack
    FirstName -> nil
    LastName(Size = 1m) when corner.last_titled > 0 -> NameFront NameBack
    LastName -> nil
    NameFront -> point("name", Offset = (1cm, 0, 2.64m), Facing = (1, 0, 0))
    NameBack  -> point("name", Offset = (-1cm, 0, 2.64m), Facing = (-1, 0, 0))
}
)DCG");

	const TCHAR* const PlatesKit = TEXT(R"DCK(kit "@dreamcity/kits/Plates"
{
    Post { Mesh = "/Test/SM_Post"; Size = (10cm, 10cm, 100cm); }
}
)DCK");

	/** Two avenues crossing, only one of them titled. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Plates.dcg";

city Named(Seed = 6)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        {Main}
        Cross = line((0m, -110m), (0m, 110m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; Corner = 6m; Crossing = 4m; Corners = Plates; }
    }
    district All { Fill = none; }
}
)DCT");

	/** The titled road's title, and its line in the town. */
	const FString Title = TEXT("\u6771\u5927\u9053");
	const FString MainLine = FString::Printf(TEXT("Main  = line((-160m, 0m), (160m, 0m), Class = Avenue, Title = \"%s\");"), *Title);

	FString TownWith(const FString& Main)
	{
		return FString(Town).Replace(TEXT("{Main}"), *Main);
	}

	FBox2D BoundsOf(TConstArrayView<FVector2D> Corners)
	{
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Corner : Corners)
		{
			Bounds += Corner;
		}
		return Bounds;
	}

	bool Covers(TConstArrayView<FVector2D> Corners, const FVector2D& Point)
	{
		for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
		{
			const FVector2D& A = Corners[Index];
			const FVector2D& B = Corners[Index + 1];
			const FVector2D& C = Corners[Index + 2];
			const double D0 = FVector2D::CrossProduct(B - A, Point - A);
			const double D1 = FVector2D::CrossProduct(C - B, Point - B);
			const double D2 = FVector2D::CrossProduct(A - C, Point - C);
			if (D0 >= 0.0 && D1 >= 0.0 && D2 >= 0.0)
			{
				return true;
			}
		}
		return false;
	}
}

using namespace DreamCityNamePlateTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLetteringShapeTest, "DreamCity.Streets.NamePlates.WordsAreTheirGlyphsFilledCentredAndFitted",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLetteringShapeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Lettering;
	const FString Font = DefaultFont();
	TArray<FVector2D> Corners;
	FString Missing;
	if (!TestTrue(TEXT("the engine's font is read"), Shape(TEXT("\u53E3"), Font, 14.0, 80.0, Corners, &Missing)))
	{
		return false;
	}
	TestTrue(TEXT("a glyph is triangles"), Corners.Num() >= 6 && Corners.Num() % 3 == 0);
	bool bCounterClockwise = true;
	for (int32 Index = 0; Index + 2 < Corners.Num(); Index += 3)
	{
		bCounterClockwise &= FVector2D::CrossProduct(Corners[Index + 1] - Corners[Index], Corners[Index + 2] - Corners[Index]) > 0.0;
	}
	TestTrue(TEXT("each wound counter-clockwise"), bCounterClockwise);
	// Its hole open: the middle of the square is not drawn, its stroke is.
	const FBox2D Square = BoundsOf(Corners);
	TestFalse(TEXT("its hole left open"), Covers(Corners, Square.GetCenter()));
	TestTrue(TEXT("its stroke drawn"), Covers(Corners, FVector2D(Square.Min.X + 0.3, Square.GetCenter().Y)));
	TestTrue(TEXT("centred across"), FMath::Abs(Square.GetCenter().X) < 2.0);
	TestTrue(FString::Printf(TEXT("as high as the em at most (%.1f cm)"), Square.GetSize().Y), Square.GetSize().Y <= 14.0 && Square.GetSize().Y > 8.0);
	TestTrue(TEXT("nothing missing"), Missing.IsEmpty());

	// Too long for the width: drawn smaller, to fit.
	TArray<FVector2D> Long;
	Shape(Title + Title + Title + Title, Font, 14.0, 80.0, Long);
	TestTrue(FString::Printf(TEXT("fitted to its width (%.1f cm)"), BoundsOf(Long).GetSize().X), BoundsOf(Long).GetSize().X <= 80.0 + 0.01 && BoundsOf(Long).GetSize().X > 60.0);

	// A character the font has no glyph for is said and left as a space.
	TArray<FVector2D> Gap;
	FString Lacking;
	Shape(FString(TEXT("A")) + FString::Chr(TCHAR(0xE012)) + TEXT("B"), Font, 14.0, 80.0, Gap, &Lacking);
	TestTrue(TEXT("the missing one said"), Lacking.Len() == 1);
	TestTrue(TEXT("the others drawn"), !Gap.IsEmpty());

	// Many glyphs drawn for the first time in one word: each as it is drawn again, however many came after it.
	FString Many;
	for (int32 Code = 0x7A00; Code < 0x7A00 + 400; ++Code)
	{
		Many.AppendChar(TCHAR(Code));
	}
	TArray<FVector2D> First;
	TArray<FVector2D> Again;
	Shape(Many, Font, 14.0, 100000.0, First);
	Shape(Many, Font, 14.0, 100000.0, Again);
	TestTrue(FString::Printf(TEXT("the same the first time as the next (%d corners)"), First.Num()), First.Num() > 400 * 6 && First == Again);

	// No font, nothing.
	TestFalse(TEXT("an unreadable font draws nothing"), Shape(TEXT("A"), TEXT("Z:/Nowhere/None.ttf"), 14.0, 80.0, Corners));

	// Written facing -X: its faces face that way, and it reads left to right from in front -- A on the reader's left,
	// which is -Y there.
	FDreamCitySurfaceMesh Mesh;
	TestTrue(TEXT("written"), AddLettering(Mesh, TEXT("AB"), FVector(100.0, 0.0, 250.0), FVector(-1.0, 0.0, 0.0), 14.0, 80.0, 0.4, Font));
	bool bFacing = Mesh.Indices.Num() >= 6;
	for (int32 Index = 0; Index + 2 < Mesh.Indices.Num(); Index += 3)
	{
		const FVector A(Mesh.Positions[Mesh.Indices[Index]]);
		const FVector B(Mesh.Positions[Mesh.Indices[Index + 1]]);
		const FVector C(Mesh.Positions[Mesh.Indices[Index + 2]]);
		bFacing &= FVector::DotProduct(FVector::CrossProduct(B - A, C - A), FVector(-1.0, 0.0, 0.0)) > 0.0 && FMath::IsNearlyEqual(A.X, 99.6, 0.01);
	}
	TestTrue(TEXT("facing the way it is written to, just in front"), bFacing);
	TestTrue(TEXT("A on the reader's left"), Mesh.Positions[Mesh.Indices[0]].Y < Mesh.Positions[Mesh.Indices.Last()].Y);
	TestFalse(TEXT("nothing written facing straight up"), AddLettering(Mesh, TEXT("A"), FVector::ZeroVector, FVector::UpVector, 14.0, 80.0, 0.4, Font));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLetteringWeldedTest, "DreamCity.Streets.NamePlates.AWordsGlyphsShareTheirCorners",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLetteringWeldedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Lettering;
	const FString Font = DefaultFont();
	// A word as its glyphs' triangles stand, three corners each.
	TArray<FVector2D> Flat;
	TArray<FVector> Corners;
	TArray<FVector2D> UVs;
	if (!TestTrue(TEXT("a word shaped and stood"), Shape(TEXT("Brindlo 麺"), Font, 14.0, 80.0, Flat) && Stand(Flat, FVector(100.0, 0.0, 250.0), FVector(-1.0, 0.0, 0.0), 0.4, Corners, UVs)))
	{
		return false;
	}
	TSet<TPair<FVector3f, FVector2f>> Distinct;
	for (int32 Index = 0; Index < Corners.Num(); ++Index)
	{
		Distinct.Add(TPair<FVector3f, FVector2f>(FVector3f(Corners[Index]), FVector2f(UVs[Index])));
	}

	// Written: the same triangles, in the same order, each place a vertex once.
	FDreamCitySurfaceMesh Mesh;
	AddLettering(Mesh, TEXT("Brindlo 麺"), FVector(100.0, 0.0, 250.0), FVector(-1.0, 0.0, 0.0), 14.0, 80.0, 0.4, Font);
	bool bSame = Mesh.Indices.Num() == Corners.Num();
	for (int32 Index = 0; bSame && Index < Corners.Num(); ++Index)
	{
		bSame &= Mesh.Positions[Mesh.Indices[Index]] == FVector3f(Corners[Index]) && Mesh.UVs[Mesh.Indices[Index]] == FVector2f(UVs[Index]);
	}
	TestTrue(TEXT("its triangles as they stood"), bSame);
	TestTrue(FString::Printf(TEXT("a vertex for each place a corner is (%d, of %d corners)"), Mesh.Positions.Num(), Corners.Num()),
		Mesh.Positions.Num() == Distinct.Num() && Mesh.Positions.Num() * 2 < Corners.Num());

	// A brand's sign as a building's target writes it: shared corners, each its colour; and two signs never share one.
	TArray<FDreamCitySurfaceMesh> Surfaces;
	TArray<FDreamCityInstanceGroup> Groups;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	FDreamCityLetters Sign;
	Sign.Material = TEXT("/Game/M_Neon");
	Sign.Corners = Corners;
	Sign.UVs = UVs;
	Sign.Colour = FColor(140, 106, 79);
	Target.AddLetters({ Sign, Sign });
	TestTrue(FString::Printf(TEXT("two signs, each its own vertices, each coloured (%d vertices, %d colours)"), Surfaces.Num() == 1 ? Surfaces[0].Positions.Num() : -1,
		Surfaces.Num() == 1 ? Surfaces[0].Colors.Num() : -1), Surfaces.Num() == 1 && Surfaces[0].Positions.Num() == 2 * Distinct.Num()
		&& Surfaces[0].Colors.Num() == Surfaces[0].Positions.Num() && Surfaces[0].Indices.Num() == 2 * Corners.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamePlateCityTest, "DreamCity.Streets.NamePlates.TheBakeWritesATitledRoadsNameWhereItsPlatesAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamePlateCityTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Named.dct"), TownWith(MainLine));
	Files.Texts.Add(TEXT("Lib/grammars/Plates.dcg"), Plates);
	Files.Texts.Add(TEXT("Lib/kits/Plates.dck"), PlatesKit);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Named.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	// The title the .dct gives, on the road and on its parent edge.
	const FDreamCityRoad* Main = City.Definition.Roads.FindByPredicate([](const FDreamCityRoad& Road) { return !Road.Title.IsEmpty(); });
	TestTrue(TEXT("the road has its title"), Main && Main->Title == Title);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestEqual(TEXT("its parent edge keeps it, the other none"), Built.Layout.Network.ParentEdges.FilterByPredicate([](const FDreamCityParentEdge& Edge) { return Edge.Title == Title; }).Num(), 1);

	// Each of the four corners at the crossing has the titled road at one end: one plate each, two faces.
	int32 Faces = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			Faces += Point.Tags.Contains(DreamCity::PointTags::Name) ? 1 : 0;
		}
	}
	TestEqual(TEXT("a plate by the titled road's end of each corner, both faces marked"), Faces, 8);

	// Baked: the title on every face, all alike, none kept as a place.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Lettering = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Lettering; });
	if (!TestNotNull(TEXT("lettering"), Lettering))
	{
		return false;
	}
	const int32 Triangles = Lettering->Indices.Num() / 3;
	TestTrue(FString::Printf(TEXT("the same words on each face (%d triangles)"), Triangles), Triangles > 0 && Triangles % 8 == 0);
	bool bUp = true;
	for (const FVector3f& Position : Lettering->Positions)
	{
		bUp &= Position.Z > 250.0f && Position.Z < 290.0f;
	}
	TestTrue(TEXT("up where the faces are"), bUp);
	TestFalse(TEXT("no place kept where a plate is"), Data->Points.ContainsByPredicate([](const FDreamCityPoint& Point) { return Point.HasTag(DreamCity::PointTags::Name); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamePlateWrongTest, "DreamCity.Streets.NamePlates.TheDctSaysWhatIsWrongWithATitle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamePlateWrongTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Wrong : {
		TEXT("Main  = line((-160m, 0m), (160m, 0m), Class = Avenue, Title = 5m);"),
		TEXT("Main  = line((-160m, 0m), (160m, 0m), Class = Avenue, Title = \"A\", Title = \"B\");"),
		TEXT("Main  = rect(Size = (100m, 80m), Class = Avenue, Title = Avenue);") })
	{
		TestTrue(FString::Printf(TEXT("refused: %s"), Wrong), DreamCity::Dct::Compile(TownWith(Wrong)).HasErrors());
	}
	TestFalse(TEXT("as it is"), DreamCity::Dct::Compile(TownWith(MainLine)).HasErrors());
	TestFalse(TEXT("a rect road takes one"), DreamCity::Dct::Compile(TownWith(TEXT("Main = rect(Size = (100m, 80m), Class = Avenue, Title = \"Ring\");"))).HasErrors());
	return true;
}

#endif
