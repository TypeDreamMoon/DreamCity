// Copyright DreamMoon. All Rights Reserved.

// A street profile that lays a piece with Fit = Deform along a curved road, compiled, built and baked as a city: the
// piece is surface of its own kind, drawn with the streets and not among the lots' buildings, in the material the piece
// is made of, and no instance is left of it.

#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDeformProjectTests
{
	using namespace DreamCityTests;

	/** A road round a quarter of a circle, 80 m from the origin, its sidewalks kerbed with the box. */
	FFileTable CurvedFiles(const FString& Mesh)
	{
		TArray<FString> Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const double Angle = FMath::DegreesToRadians(-10.0 + 110.0 * Step / 24.0);
			Points.Add(FString::Printf(TEXT("(%.2fm, %.2fm)"), 80.0 * FMath::Cos(Angle), 80.0 * FMath::Sin(Angle)));
		}
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Curved.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Kerbs.dcg";

city Curved(Seed = 2)
{
    Boundary = rect(Size = (240m, 240m), Center = (0m, 0m));
    network {
        Bend = line(%s, Class = Road);
        class Road { Width = 12m; Sidewalk = 4m; Profile = Kerbed; }
    }
    district All { Fill = none; }
}
)DCT"), *FString::Join(Points, TEXT(", "))));
		Files.Texts.Add(TEXT("Lib/grammars/Kerbs.dcg"), TEXT(R"DCG(profile Kerbed(Kit = "@dreamcity/kits/Kerbs")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> mesh(Kit.Kerb, Fit = Deform)
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/kits/Kerbs.dck"), FString::Printf(TEXT(R"DCK(kit "@dreamcity/kits/Kerbs"
{
    Kerb { Mesh = "%s"; Size = (100cm, 30cm, 20cm); Materials = ("/Game/Test/M_Kerb"); }
}
)DCK"), *Mesh));
		return Files;
	}
}

using namespace DreamCityDeformProjectTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformProjectTest, "DreamCity.City.Project.APieceBentAlongAStreetIsBakedAsSurfaceOfItsOwnKind",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformProjectTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::Grammar::FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()))
	{
		return false;
	}
	const FFileTable Files = CurvedFiles(Box.Path());
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Curved.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Kerbs = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		Kerbs += Street.Output.Instances.Num();
	}
	TestEqual(TEXT("a kerb along each sidewalk"), Kerbs, 2);

	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	const FString Path = Box.Path();
	DreamCity::Project::Bake(City, Built, *Data, [&Path](const FString& Mesh) { return Mesh == Path; });

	// No instance of a kerb: it is surface, of the street piece kind, in the material it is made of.
	TestEqual(TEXT("no kerb is placed as an instance"), Data->StreetPieceCount(), 0);
	int32 OfItsKind = 0;
	int32 Elsewhere = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		if (Surface.Material == TEXT("/Game/Test/M_Kerb"))
		{
			OfItsKind += Surface.Kind == EDreamCitySurfaceKind::StreetPiece ? 1 : 0;
			Elsewhere += Surface.Kind == EDreamCitySurfaceKind::StreetPiece ? 0 : 1;
			TestTrue(TEXT("with triangles to draw"), Surface.Indices.Num() > 12 * 3);
			// What the mesh authored goes with them, to be drawn as an instance of it would be.
			const FDreamCitySurfaceLayout Layout = Surface.Layout();
			TestTrue(TEXT("its normals, tangents, colours and second texture coordinates"), Layout.bNormals && Layout.bTangents && Layout.bColors && Layout.ExtraUVs == 1);
		}
		else
		{
			Elsewhere += Surface.Kind == EDreamCitySurfaceKind::StreetPiece ? 1 : 0;
		}
	}
	TestEqual(TEXT("one surface of the kerb"), OfItsKind, 1);
	TestEqual(TEXT("and none of that kind or material but it"), Elsewhere, 0);

	// A city grown at run time draws the streets as baked and grows its buildings again, the kinds it keeps apart.
	TestEqual(TEXT("it is no building"), Data->Surfaces.FilterByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Building; }).Num(), 0);
	TestTrue(TEXT("and no kind of street surface a city's material is given for"), DreamCity::SurfaceMaterialPath(Data->Surfaces.Last()) == TEXT("/Game/Test/M_Kerb"));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
