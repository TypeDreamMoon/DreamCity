// Copyright DreamMoon. All Rights Reserved.

// The .dck front end: the Kyoto kit written as text is the kit the grammar tests build by hand; sizes and pivots left
// to the mesh come from its bounds, turned into the scope's axes; and problems are reported where they are.

#include "DreamCityDckCompiler.h"
#include "DreamCityKitFit.h"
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

namespace DreamCityDckTests
{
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
		{ TEXT("kit \"@a/k\" {\n  Wall { Scalable = 3m; }\n}"), WrongArgument, 2, 21 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Flip = 1; }\n}"), WrongArgument, 2, 17 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Tags = 5; }\n}"), WrongArgument, 2, 17 },
		{ TEXT("kit \"@a/k\" {\n  Wall { Tags = (\"a\", 5); }\n}"), WrongArgument, 2, 17 },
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckSlotWordsTest, "DreamCity.Grammar.Dck.TheSlotWordsOfTheProposalAreRead",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckSlotWordsTest::RunTest(const FString& Parameters)
{
	const TCHAR* Source = TEXT(R"DCK(
kit "@studio/kits/Words"
{
    Wall    { Size = (3m, 3m, 20cm); Scalable = true; Tileable = true; Mirrorable = true; Tags = ("pane", glass, "pane"); }
    Door    { Size = (1m, 2m, 10cm); Forward = Y; Flip = true; Tags = "entrance"; }
    Flipped { Size = (1m, 2m, 10cm); Flip = true; Forward = Y; }
    Written { Size = (1m, 2m, 10cm); Forward = -Y; }
    Plain   { Size = 1m; Scalable = false; Tileable = false; Flip = false; }
    Alone   { Size = 1m; }
}
)DCK");
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source);
	LogKitDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say: the words are supported now"), Result.Diagnostics.Num(), 0);
	const FDreamCityKit* Kit = Result.Find(TEXT("@studio/kits/Words"));
	if (!TestNotNull(TEXT("the kit"), Kit) || !TestEqual(TEXT("six slots"), Kit->Slots.Num(), 6))
	{
		return false;
	}
	const FDreamCityKitSlot& Wall = Kit->Slots[0];
	TestTrue(TEXT("a wall is scalable, tileable and mirrorable"), Wall.bScalable && Wall.bTileable && Wall.bMirrorable);
	TestTrue(TEXT("its tags, strings or bare words, each once"), Wall.Tags == TArray<FString>{ TEXT("pane"), TEXT("glass") });
	TestTrue(TEXT("a single tag is a list of one"), Kit->Slots[1].Tags == TArray<FString>{ TEXT("entrance") });
	for (const int32 Index : { 1, 2, 3, 4, 5 })
	{
		const FDreamCityKitSlot& Slot = Kit->Slots[Index];
		TestTrue(FString::Printf(TEXT("slot %s keeps no flag it was not given, or was given as false"), *Slot.Name.ToString()), !Slot.bScalable && !Slot.bTileable && !Slot.bMirrorable);
	}
	TestTrue(TEXT("no tags where none are given"), Kit->Slots[2].Tags.IsEmpty() && Kit->Slots[5].Tags.IsEmpty());

	// Flip is writing the opposite axis, whichever of the two comes first.
	const FQuat Written = Kit->Slots[3].MeshRotation;
	TestTrue(TEXT("Forward = Y; Flip = true is Forward = -Y"), Kit->Slots[1].MeshRotation.Equals(Written, 1e-9));
	TestTrue(TEXT("and so is Flip = true; Forward = Y"), Kit->Slots[2].MeshRotation.Equals(Written, 1e-9));
	TestFalse(TEXT("which is not Forward = Y"), Kit->Slots[4].MeshRotation.Equals(Written, 1e-6));
	const FDreamCityDckResult Flipped = DreamCity::Dck::Compile(TEXT("kit \"@a/k\" { Wall { Size = 1m; Flip = true; } }"));
	const FDreamCityDckResult Backwards = DreamCity::Dck::Compile(TEXT("kit \"@a/k\" { Wall { Size = 1m; Forward = -X; } }"));
	if (TestTrue(TEXT("both compile"), !Flipped.HasErrors() && !Backwards.HasErrors() && Flipped.Kits.Num() == 1 && Backwards.Kits.Num() == 1))
	{
		TestTrue(TEXT("Flip alone turns the default X to -X"), Flipped.Kits[0].Slots[0].MeshRotation.Equals(Backwards.Kits[0].Slots[0].MeshRotation, 1e-9));
	}

	// A kit's arguments mean nothing and are left out, with a warning that says so; the kit is read all the same.
	const FDreamCityDckResult WithArguments = DreamCity::Dck::Compile(TEXT("kit \"@a/k\"(Version = 2) { Wall { Size = 1m; } }"));
	TestFalse(TEXT("a kit's argument is no error"), WithArguments.HasErrors());
	TestTrue(TEXT("but is said to be left out"), WithArguments.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == DreamCity::DckCodes::NotSupported && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning;
	}));
	TestNotNull(TEXT("and the kit is there"), WithArguments.Find(TEXT("@a/k")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckScalableSlotTest, "DreamCity.Grammar.Dck.ASymbolSizedFromAScalableSlotIsScalable",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckScalableSlotTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	const auto MakeKit = [this](const bool bScalable) -> FDreamCityKit
	{
		const FString Source = FString::Printf(TEXT(
			"kit \"@studio/kits/Fence\"\n"
			"{\n"
			"    Post  { Size = (12cm, 280cm, 12cm); }\n"
			"    Panel { Size = (91cm, 280cm, 3cm); %s}\n"
			"}\n"), bScalable ? TEXT("Scalable = true; ") : TEXT(""));
		const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source);
		LogKitDiagnostics(*this, Result);
		return Result.Kits.IsEmpty() || Result.HasErrors() ? FDreamCityKit() : Result.Kits[0];
	};
	const FDreamCityKit Scalable = MakeKit(true);
	const FDreamCityKit Rigid = MakeKit(false);
	if (!TestTrue(TEXT("both kits compile"), Scalable.Slots.Num() == 2 && Rigid.Slots.Num() == 2 && Scalable.Slots[1].bScalable && !Rigid.Slots[1].bScalable))
	{
		return false;
	}

	const auto Grow = [this](const FDreamCityKit& Kit, const TCHAR* PanelRule, FDreamCityGrammarOutput& Out) -> bool
	{
		const FString Source = FString::Printf(TEXT(
			"grammar Fence(Kit = \"@studio/kits/Fence\")\n"
			"{\n"
			"    Lot   -> extrude(280cm) Mass\n"
			"    Mass  -> comp(Faces) { Front: Face }\n"
			"    Face  -> split(X, Fit = Start) \"[Post][Panel]+[Post]\"\n"
			"    Post(Size = auto) -> mesh(Kit.Post, Fit = None)\n"
			"    Panel(%s) -> mesh(Kit.Panel, Fit = Stretch)\n"
			"}\n"), PanelRule);
		FDreamCityGrammarIR Grammar;
		if (!CompileGrammar(*this, Source, TEXT("Fence"), Grammar, &Kit))
		{
			return false;
		}
		Out = ExpandForTest(MakeRectLot(TEXT("Fence"), FVector2D::ZeroVector, 0, 300, 600, 280), Grammar, Kit);
		return true;
	};

	// 12 + 3 x 91 + 12 is 297 cm of the face's 300: a rigid row leaves 3 cm; a scalable panel takes them up.
	FDreamCityGrammarOutput Rule, Slot, Expression, Declined, RigidRow, RigidSlotRule;
	if (!Grow(Rigid, TEXT("Size = auto, Scalable"), Rule) || !Grow(Scalable, TEXT("Size = auto"), Slot) || !Grow(Scalable, TEXT("Size = Kit.Panel.Size.x"), Expression)
		|| !Grow(Scalable, TEXT("Size = auto, Scalable = false"), Declined) || !Grow(Rigid, TEXT("Size = auto"), RigidRow) || !Grow(Rigid, TEXT("Size = Kit.Panel.Size.x"), RigidSlotRule))
	{
		return false;
	}
	TestFalse(TEXT("the rule's Scalable fills the face"), HasDiagnostic(Rule.Diagnostics, TEXT("DCG5020")));
	TestTrue(TEXT("a rigid row leaves the gap"), HasDiagnostic(RigidRow.Diagnostics, TEXT("DCG5020")) && HasDiagnostic(RigidSlotRule.Diagnostics, TEXT("DCG5020")));
	TestEqual(TEXT("five pieces: a post, three panels, a post"), Rule.Instances.Num(), 5);
	FString Difference;
	TestTrue(FString::Printf(TEXT("a Scalable slot does what Scalable on the rule does, Size = auto: %s"), *Difference), AreBitIdentical(Rule, Slot, Difference));
	TestTrue(FString::Printf(TEXT("and Size = Kit.Panel.Size.x: %s"), *Difference), AreBitIdentical(Rule, Expression, Difference));
	TestTrue(TEXT("unless the rule says Scalable = false, which leaves the gap"), HasDiagnostic(Declined.Diagnostics, TEXT("DCG5020")));
	bool bSameRow = Declined.Instances.Num() == RigidRow.Instances.Num();
	for (int32 Index = 0; bSameRow && Index < Declined.Instances.Num(); ++Index)
	{
		bSameRow &= Declined.Instances[Index].Transform.Equals(RigidRow.Instances[Index].Transform, 1e-9);
	}
	TestTrue(TEXT("and places the row of the rigid kit, piece for piece"), bSameRow);

	// The kit editor's fit preview takes the row a split makes.
	using DreamCity::Dck::FitKit;
	const FDreamCityKitFit PreviewRigid = FitKit(Rigid, TEXT("[Post][Panel]+[Post]"), 300, EDreamCityFitMode::Start);
	const FDreamCityKitFit PreviewScalable = FitKit(Scalable, TEXT("[Post][Panel]+[Post]"), 300, EDreamCityFitMode::Start);
	TestTrue(TEXT("a rigid slot leaves the gap in the preview"), PreviewRigid.Result.Status == EDreamCityFitStatus::Gap);
	TestTrue(TEXT("a Scalable slot fills it, without being listed"), PreviewScalable.Result.Status == EDreamCityFitStatus::Filled && PreviewScalable.Result.Pieces.Num() == 5
		&& FMath::IsNearlyEqual(PreviewScalable.Result.Pieces[1].Scale, 276.0 / 273.0, 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckFootprintTest, "DreamCity.Grammar.Dck.ASlotSaysTheGroundItsPieceTakes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckFootprintTest::RunTest(const FString& Parameters)
{
	const TCHAR* Source = TEXT(R"DCK(
kit "@studio/kits/Ground"
{
    Tree   { Size = (4m, 4m, 7m); Footprint = (1m, 80cm); }
    Post   { Size = (20cm, 20cm, 3m); Footprint = 30cm; }
    Sign   { Size = (1m, 1m, 2m); Footprint = 0; }
    Bench  { Size = (2m, 60cm, 80cm); }
}
)DCK");
	const FDreamCityDckResult Result = DreamCity::Dck::Compile(Source);
	LogKitDiagnostics(*this, Result);
	TestEqual(TEXT("nothing to say"), Result.Diagnostics.Num(), 0);
	const FDreamCityKit* Kit = Result.Find(TEXT("@studio/kits/Ground"));
	if (!TestNotNull(TEXT("the kit"), Kit) || !TestEqual(TEXT("four slots"), Kit->Slots.Num(), 4))
	{
		return false;
	}
	TestTrue(TEXT("(x, y) along the slot's X and Y"), Kit->Slots[0].Footprint == FVector2D(100.0, 80.0));
	TestTrue(TEXT("one length a square"), Kit->Slots[1].Footprint == FVector2D(30.0, 30.0));
	TestTrue(TEXT("0 none"), Kit->Slots[2].Footprint == FVector2D(0.0, 0.0));
	TestTrue(TEXT("where it says none, unsaid: its box's base"), Kit->Slots[3].Footprint.X < 0.0 && Kit->Slots[3].Footprint.Y < 0.0);
	for (const TCHAR* Wrong : { TEXT("(1m, 1m, 1m)"), TEXT("-1m"), TEXT("{ a }"), TEXT("3deg") })
	{
		const FDreamCityDckResult Bad = DreamCity::Dck::Compile(*FString::Printf(TEXT("kit \"@a/k\" { Tree { Size = 1m; Footprint = %s; } }"), Wrong));
		TestTrue(FString::Printf(TEXT("Footprint = %s is an error"), Wrong), Bad.HasErrors());
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
