// Copyright DreamMoon. All Rights Reserved.

// A piece that reacts, is carried or is a door, bent onto a curve (Fit = Deform): drawn as triangles with the streets, it
// cannot move and is no item of the city's -- said once for its kind, with how many (DCG5082); one of the same street laid as
// it is, not bent, an item as ever.

#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionBentTests
{
	/** A road round a quarter of a circle, each sidewalk kerbed with the box bent along it and a post at its middle, each to
	 *  be knocked over. */
	DreamCityTests::FFileTable CurvedFiles(const FString& Mesh)
	{
		TArray<FString> Points;
		for (int32 Step = 0; Step <= 24; ++Step)
		{
			const double Angle = FMath::DegreesToRadians(-10.0 + 110.0 * Step / 24.0);
			Points.Add(FString::Printf(TEXT("(%.2fm, %.2fm)"), 80.0 * FMath::Cos(Angle), 80.0 * FMath::Sin(Angle)));
		}
		DreamCityTests::FFileTable Files;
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
    Walk(Size = road.sidewalk) -> KerbMesh PostMesh
    KerbMesh -> mesh(Kit.Kerb, Fit = Deform)
    PostMesh -> mesh(Kit.Post, Fit = Center)
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/kits/Kerbs.dck"), FString::Printf(TEXT(R"DCK(kit "@dreamcity/kits/Kerbs"
{
    Kerb { Mesh = "%s"; Size = (100cm, 30cm, 20cm); Materials = ("/Game/Test/M_Kerb"); react { Knock = Tip; } }
    Post { Mesh = "%s"; Size = (30cm, 30cm, 100cm); react { Knock = Tip; } }
}
)DCK"), *Mesh, *Mesh));
		return Files;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractBentTest, "DreamCity.Interact.Bake.APieceThatReactsBentOntoACurveIsSaidAndIsNoItem",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractBentTest::RunTest(const FString& Parameters)
	{
		const DreamCityTests::Grammar::FTestBoxMesh Box;
		if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()))
		{
			return false;
		}
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Curved.dct"), DreamCityTests::SmallSources(CurvedFiles(Box.Path())));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		// Said once, of the kerbs alone: the posts are laid as they are.
		AddExpectedMessage(TEXT("DCG5082"), EAutomationExpectedMessageFlags::Contains, 1);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
		const FString Path = Box.Path();
		DreamCity::Project::Bake(City, Built, *Data, [&Path](const FString& Mesh) { return Mesh == Path; });
		const FDreamCityInteractionData& Used = Data->Interaction;
		int32 Kerbs = 0;
		int32 Posts = 0;
		for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
		{
			const FName Slot = Used.Templates[Used.Items.Templates[Item]].Slot;
			Kerbs += Slot == FName(TEXT("Kerb")) ? 1 : 0;
			Posts += Slot == FName(TEXT("Post")) ? 1 : 0;
		}
		TestEqual(TEXT("a kerb bent along the street no item"), Kerbs, 0);
		TestEqual(TEXT("a post on each sidewalk, each an item"), Posts, 2);
		return true;
	}
}

#endif
