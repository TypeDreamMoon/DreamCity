// Copyright DreamMoon. All Rights Reserved.

// The .dck front end: the Kyoto kit written as text is the kit the grammar tests build by hand; sizes and pivots left
// to the mesh come from its bounds, turned into the scope's axes; and problems are reported where they are.

#include "DreamCityDckCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDckTests
{
	/** Mesh bounds by path, as the editor reads them from the assets. */
	class FMeshTable final : public IDreamCityDckMeshes
	{
	public:
		TMap<FString, FBox> Boxes;

		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FBox* Found = Boxes.Find(Path);
			if (Found)
			{
				OutBounds = *Found;
			}
			return Found != nullptr;
		}
	};

	void LogKitDiagnostics(FAutomationTestBase& Test, const FDreamCityDckResult& Result)
	{
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			Test.AddInfo(Diagnostic.ToString());
		}
	}

	struct FKitProblem
	{
		const TCHAR* Source;
		const TCHAR* Code;
		int32 Line;
		int32 Column;
	};
}

using namespace DreamCityDckTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckKyotoTest, "DreamCity.Grammar.Dck.TheKyotoKitWrittenAsTextIsTheKyotoKit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckKyotoTest::RunTest(const FString& Parameters)
{
	const TCHAR* Source = TEXT(R"DCK(
// The Kyoto kit: posts, doors, panels and tiles, sized by hand.
kit "@dreamcity/kits/Kyoto_A"
{
    /// Posts are modelled with their origin at the foot of their centre line.
    Post        { Mesh = "/Game/Kyoto/SM_Post";     Size = (12cm, 280cm, 12cm); Pivot = (6cm, 0, 6cm); }
    NorenDoor   { Mesh = "/Game/Kyoto/SM_Noren";    Size = (182cm, 220cm, 6cm); }
    ShojiPanel  { Mesh = "/Game/Kyoto/SM_Shoji";    Size = (91cm, 220cm, 4cm); }
    KoshiWindow { Mesh = "/Game/Kyoto/SM_Koshi";    Size = (91cm, 280cm, 8cm); }
    RoofTile    { Mesh = "/Game/Kyoto/SM_RoofTile"; Size = (91cm, 91cm, 6cm); Flat = "/Game/Kyoto/MI_Roof"; }

    category Window = { KoshiWindow: 3, ShojiPanel };
}
)DCK");
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source);
	LogKitDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityKit* Kit = Result.Find(TEXT("@dreamcity/kits/Kyoto_A"));
	if (!TestNotNull(TEXT("the kit, by its package"), Kit))
	{
		return false;
	}
	const FDreamCityKit Want = DreamCityTests::Grammar::KyotoKit();
	if (TestEqual(TEXT("its slots"), Kit->Slots.Num(), Want.Slots.Num()))
	{
		for (int32 Index = 0; Index < Want.Slots.Num(); ++Index)
		{
			const FDreamCityKitSlot& A = Kit->Slots[Index];
			const FDreamCityKitSlot& B = Want.Slots[Index];
			TestTrue(FString::Printf(TEXT("slot %s"), *B.Name.ToString()), A.Name == B.Name && A.Size == B.Size && A.Pivot == B.Pivot && !A.Mesh.IsEmpty());
		}
	}
	TestTrue(TEXT("a mesh path is kept"), Kit->Slots[0].Mesh == TEXT("/Game/Kyoto/SM_Post"));
	TestTrue(TEXT("so is the material a roof tiled with a piece is drawn flat in"), Kit->Slots[4].Flat == TEXT("/Game/Kyoto/MI_Roof") && Kit->Slots[0].Flat.IsEmpty());
	if (TestEqual(TEXT("one category"), Kit->Categories.Num(), 1))
	{
		const FDreamCityKitCategory& Window = Kit->Categories[0];
		TestTrue(TEXT("window draws koshi three times in four"), Window.Name == TEXT("Window") && Window.Slots == TArray<FName>{ TEXT("KoshiWindow"), TEXT("ShojiPanel") }
			&& Window.Weights == TArray<double>{ 3.0, 1.0 });
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckBoundsTest, "DreamCity.Grammar.Dck.WhatIsLeftToTheMeshComesFromItsBounds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckBoundsTest::RunTest(const FString& Parameters)
{
	FMeshTable Meshes;
	// A wall panel modelled Z up, 1 m along X, 20 cm thick along Y, 3 m tall, its origin at the middle of its foot.
	Meshes.Boxes.Add(TEXT("/Game/Kit/SM_Wall"), FBox(FVector(-50, -10, 0), FVector(50, 10, 300)));
	const TCHAR* Source = TEXT(R"DCK(
kit "@studio/kits/Panels"
{
    Wall      { Mesh = "/Game/Kit/SM_Wall"; Size = auto; Pivot = auto; }
    Narrow    { Mesh = "/Game/Kit/SM_Wall"; Size = 60cm; }
    Sideways  { Mesh = "/Game/Kit/SM_Wall"; Forward = Y; Up = Z; }
    Massing   { Size = (4m, 3m, 4m); }
}
)DCK");
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source, &Meshes);
	LogKitDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityKit* Kit = Result.Find(TEXT("@studio/kits/Panels"));
	if (!TestNotNull(TEXT("the kit"), Kit) || !TestEqual(TEXT("four slots"), Kit->Slots.Num(), 4))
	{
		return false;
	}
	const FDreamCityKitSlot& Wall = Kit->Slots[0];
	TestTrue(TEXT("along the face, up it, out of it"), Wall.Size.Equals(FVector(100, 300, 20), 1e-6));
	TestTrue(TEXT("its origin from the box's corner"), Wall.Pivot.Equals(FVector(50, 0, 10), 1e-6));
	TestTrue(TEXT("the mesh's X runs along the face"), Wall.MeshRotation.RotateVector(FVector(1, 0, 0)).Equals(FVector(1, 0, 0), 1e-6));
	TestTrue(TEXT("its Z up the face"), Wall.MeshRotation.RotateVector(FVector(0, 0, 1)).Equals(FVector(0, 1, 0), 1e-6));
	TestTrue(TEXT("a length given is X; the rest from the bounds"), Kit->Slots[1].Size.Equals(FVector(60, 300, 20), 1e-6));
	const FDreamCityKitSlot& Sideways = Kit->Slots[2];
	TestTrue(TEXT("turned: its Y along the face"), Sideways.MeshRotation.RotateVector(FVector(0, 1, 0)).Equals(FVector(1, 0, 0), 1e-6) && Sideways.Size.Equals(FVector(20, 300, 100), 1e-6));
	TestTrue(TEXT("a slot with no mesh is a box"), Kit->Slots[3].Mesh.IsEmpty() && Kit->Slots[3].Size.Equals(FVector(400, 300, 400), 1e-6) && Kit->Slots[3].Pivot.IsZero());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckProblemsTest, "DreamCity.Grammar.Dck.ProblemsAreReportedWhereTheyAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DckCodes;
	FMeshTable Meshes;
	Meshes.Boxes.Add(TEXT("/Game/Kit/SM_Wall"), FBox(FVector(-50, -10, 0), FVector(50, 10, 300)));
	const FKitProblem Problems[] =
	{
		{ TEXT("// nothing\n"), NoKit, 1, 1 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Colour = Red; }\n}"), UnknownArgument, 2, 10 },
		{ TEXT("kit \"@a/k\" {\n  Wall { }\n  Wall { }\n}"), DuplicateName, 3, 3 },
		{ TEXT("kit \"@a/k\" {\n  Wall { }\n  category Any = { Wall, Door };\n}"), UnknownName, 3, 26 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Mesh = \"/Game/Kit/SM_Wall\"; Size = auto; }\n}"), NoBounds, 2, 45 },
		{ TEXT("kit \"@a/k\" {\n  Door { Mesh = \"/Game/Kit/SM_Door\"; }\n}"), MeshNotFound, 2, 3 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Forward = W; }\n}"), WrongArgument, 2, 20 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Forward = Z; Up = Z; }\n}"), WrongArgument, 2, 28 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Size = 3deg; }\n}"), Dimension, 2, 17 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Flat = Glass; }\n}"), UnknownName, 2, 17 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Flat = 3m; }\n}"), WrongArgument, 2, 17 },
		{ TEXT("kit Brick {\n}"), WrongArgument, 1, 5 },
	};
	for (const FKitProblem& Problem : Problems)
	{
		// The fourth and sixth read meshes; the fifth must not have anything to read them from.
		const bool bMeshes = FString(Problem.Source).Contains(TEXT("SM_Door"));
		const FDreamCityDckResult Result = DreamCity::Dck::Compile(Problem.Source, bMeshes ? &Meshes : nullptr);
		const FDreamCityDiagnostic* Found = Result.Diagnostics.FindByPredicate([&Problem](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == Problem.Code && Diagnostic.Line == Problem.Line && Diagnostic.Column == Problem.Column;
		});
		if (!TestNotNull(FString::Printf(TEXT("%s at %d:%d in: %s"), Problem.Code, Problem.Line, Problem.Column, *FString(Problem.Source).Replace(TEXT("\n"), TEXT(" | "))), Found))
		{
			LogKitDiagnostics(*this, Result);
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
