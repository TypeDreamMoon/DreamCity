// Copyright DreamMoon. All Rights Reserved.

// Importing UE's shape grammars: fit strings read as UE's parser reads them, slot names from City Sample's mesh names,
// a kit and a grammar written from definitions built in code, which compile and grow a building whose levels fill its
// walls, and City Sample's own definition read and imported where the project has it.

#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCodes.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityFit.h"
#include "DreamCityProject.h"
#include "DreamCitySgdImport.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySgdImportTests
{
	/** Runs of spaces as one: the files align their columns, the tests do not. */
	FString Squash(const FString& Text)
	{
		FString Out;
		for (const TCHAR Character : Text)
		{
			if (Character != TEXT(' ') || !Out.EndsWith(TEXT(" ")))
			{
				Out.AppendChar(Character);
			}
		}
		return Out;
	}

	/** Whether the grammar, squashed, has a rule for Symbol that goes on as Rest: with or without the space the files align by. */
	bool HasRule(const FString& Grammar, const TCHAR* Symbol, const TCHAR* Rest)
	{
		return Grammar.Contains(FString(Symbol) + Rest) || Grammar.Contains(FString(Symbol) + TEXT(" ") + Rest);
	}

	FString Prefixed(const FString& Symbol)
	{
		return TEXT("L01_") + Symbol;
	}

	/** A module placing a mesh found in the project, modelled along Y and running back from its origin, as City Sample's are. */
	FDreamCitySgdModule MeshModule(const TCHAR* Symbol, const TCHAR* Mesh, const double Size, const bool bScalable = false)
	{
		FDreamCitySgdModule Module;
		Module.Symbol = Symbol;
		Module.Mesh = Mesh;
		Module.bMeshFound = true;
		Module.Bounds = FBox(FVector(-70, -Size, 0), FVector(20, 0, 300));
		Module.Size = Size;
		Module.bScalable = bScalable;
		Module.PivotOffset = FVector(0, Size * 0.5, 0);
		Module.ForwardAxis = EAxis::Y;
		return Module;
	}

	/** A module that places nothing: a gap. */
	FDreamCitySgdModule GapModule(const TCHAR* Symbol, const double Size)
	{
		FDreamCitySgdModule Module;
		Module.Symbol = Symbol;
		Module.Size = Size;
		Module.bGuessPivotOffset = true;
		Module.ForwardAxis = EAxis::Y;
		return Module;
	}

	FDreamCitySgdSlot Slot(const TCHAR* Symbol, const double Size, const int32 Rule)
	{
		FDreamCitySgdSlot Slot;
		Slot.Symbol = Symbol;
		Slot.Size = Size;
		Slot.Rules = { Rule };
		return Slot;
	}

	/**
	 * A building of three levels as City Sample writes one: a foundation under the ground, a wall level that repeats,
	 * a parapet placed mirrored, and a slot the main grammar leaves out. Its corner module is in the kit and not in a
	 * string; the parapet's mesh is not in the project.
	 */
	FDreamCitySgdDefinition TestDefinition()
	{
		FDreamCitySgdDefinition Definition;
		Definition.Path = TEXT("/Game/Test/SGD_Test.SGD_Test");
		Definition.Description = TEXT("A test building.");
		Definition.MainGrammar = TEXT("L00, L01*, L20");
		Definition.MinimumSize = 500;
		Definition.bReverseSpline = true;
		Definition.Slots = { Slot(TEXT("L00"), 0.5, 0), Slot(TEXT("L01"), 300, 1), Slot(TEXT("L20"), 150, 2), Slot(TEXT("L09"), 300, 1) };
		Definition.Slots[2].bMirror = true;

		FDreamCitySgdRule& Foundation = Definition.Rules.AddDefaulted_GetRef();
		Foundation.Path = TEXT("/Game/Test/RULE_Test_L00.RULE_Test_L00");
		Foundation.Grammar = TEXT("[FC][FS]+[LC]");
		Foundation.Modules = { GapModule(TEXT("FC"), 0.1), MeshModule(TEXT("FS"), TEXT("/Game/Test/SM_BLDG_T_L0_A_Foundation_01_N1"), 200, true), GapModule(TEXT("LC"), 0.1) };
		Foundation.Modules[1].Bounds = FBox(FVector(-50, -200, -250), FVector(0, 0, 0));

		FDreamCitySgdRule& Wall = Definition.Rules.AddDefaulted_GetRef();
		Wall.Path = TEXT("/Game/Test/RULE_Test_L01.RULE_Test_L01");
		Wall.Grammar = TEXT("[FC][WS1][W1]+[LC]");
		Wall.Modules = {
			MeshModule(TEXT("C_E"), TEXT("/Game/Test/SM_BLDG_T_L01_A_CornerEx_01_N1"), 150),
			MeshModule(TEXT("W1"), TEXT("/Game/Test/SM_BLDG_T_L01_A_Wall_01_N1"), 325),
			MeshModule(TEXT("WS1"), TEXT("/Game/Test/SM_BLDG_T_L01_A_Wall_01_N1"), 325, true),
			GapModule(TEXT("FC"), 0.1),
			GapModule(TEXT("LC"), 0.1),
			MeshModule(TEXT("WS111"), TEXT("/Game/Test/SM_BLDG_T_L01_A_Wall_01_N1"), 325, true),
		};

		FDreamCitySgdRule& Parapet = Definition.Rules.AddDefaulted_GetRef();
		Parapet.Path = TEXT("/Game/Test/RULE_Test_L20.RULE_Test_L20");
		Parapet.Grammar = TEXT("[P]+");
		Parapet.PositionOnSlot = 0.25;
		Parapet.Modules = {
			MeshModule(TEXT("P"), TEXT("/Game/Test/SM_BLDG_T_L20_A_Parapet_01_N1"), 100, true),
			MeshModule(TEXT("P2"), TEXT("/Game/Test/SM_BLDG_T_L20_A_Parapet_01_N1"), 50),
		};
		Parapet.Modules[0].bMeshFound = false;
		Parapet.Modules[1].bMeshFound = false;
		return Definition;
	}

	/** The test definition's meshes that are in the project, by their bounds; not the parapet's. */
	class FTestMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			if (Path == TEXT("/Game/Test/SM_BLDG_T_L0_A_Foundation_01_N1"))
			{
				OutBounds = FBox(FVector(-50, -200, -250), FVector(0, 0, 0));
				return true;
			}
			if (Path == TEXT("/Game/Test/SM_BLDG_T_L01_A_Wall_01_N1"))
			{
				OutBounds = FBox(FVector(-70, -325, 0), FVector(20, 0, 300));
				return true;
			}
			if (Path == TEXT("/Game/Test/SM_BLDG_T_L01_A_CornerEx_01_N1"))
			{
				OutBounds = FBox(FVector(-150, 0, 0), FVector(5, 150, 300));
				return true;
			}
			return false;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdFitStringTest, "DreamCity.Grammar.Sgd.FitStringsReadAsUEReadsThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdFitStringTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySgdImportTests;
	struct FCase
	{
		const TCHAR* Source;
		const TCHAR* Expected;
		bool bNotes;
	};
	const FCase Cases[] =
	{
		// What the fitter reads as UE does is kept as written, symbols renamed.
		{ TEXT("[FC][WS1][W1]+[LC]"), TEXT("[L01_FC][L01_WS1][L01_W1]+[L01_LC]"), false },
		{ TEXT("[FC][W1]2<[W1,E1,W1]>+<[WS1]>*[LC]"), TEXT("[L01_FC][L01_W1]2<[L01_W1,L01_E1,L01_W1]>+<[L01_WS1]>*[L01_LC]"), false },
		{ TEXT("[FC][WS2]1[WS1]+[WS2][LC]"), TEXT("[L01_FC][L01_WS2]1[L01_WS1]+[L01_WS2][L01_LC]"), false },
		{ TEXT("[FC][W3]*<WS3>[LC]"), TEXT("[L01_FC][L01_W3]*<L01_WS3>[L01_LC]"), false },
		{ TEXT("<[A,B],[C]>3 {A: 2, B: 1}"), TEXT("<[L01_A,L01_B],[L01_C]>3 {L01_A: 2, L01_B: 1}"), false },
		// The rest is written out again: bare symbols and repeated ones as groups, every weight given.
		{ TEXT("FC, W1*, LC"), TEXT("[L01_FC][L01_W1]*[L01_LC]"), false },
		{ TEXT("[FC][WS2]+[,E1][WS2]+[LC]"), TEXT("[L01_FC][L01_WS2]+[L01_E1][L01_WS2]+[L01_LC]"), false },
		{ TEXT("{A:2, B}"), TEXT("{L01_A: 2, L01_B: 1}"), false },
		{ TEXT("[A*, B]"), TEXT("[[L01_A]*, L01_B]"), false },
		// What UE places nothing for is left out, and said.
		{ TEXT("[A]0[B]"), TEXT("[L01_B]"), true },
		{ TEXT("[A B]"), TEXT("[L01_A]"), true },
		{ TEXT("[][A]"), TEXT("[L01_A]"), true },
	};
	for (const FCase& Case : Cases)
	{
		DreamCity::Sgd::FFitString Fit;
		FString Error;
		if (!TestTrue(FString::Printf(TEXT("%s reads: %s"), Case.Source, *Error), DreamCity::Sgd::TranslateFitString(Case.Source, Prefixed, Fit, Error)))
		{
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s is written"), Case.Source), Fit.Text, FString(Case.Expected));
		TestEqual(FString::Printf(TEXT("%s: what is left out is said"), Case.Source), !Fit.Notes.IsEmpty(), Case.bNotes);
		FDreamCityFitString Parsed;
		int32 Offset = 0;
		TestTrue(FString::Printf(TEXT("%s parses as DreamCity's fitter reads it"), *Fit.Text), DreamCity::Fit::Parse(Fit.Text, Parsed, Error, Offset));
	}

	DreamCity::Sgd::FFitString Main;
	FString Error;
	TestTrue(TEXT("a main grammar reads"), DreamCity::Sgd::TranslateFitString(TEXT("L00, L01, L06*, L07, L09*, L20"), [](const FString& Symbol) { return Symbol; }, Main, Error));
	TestEqual(TEXT("its slots stacked, the repeated ones as groups"), Main.Text, FString(TEXT("[L00][L01][L06]*[L07][L09]*[L20]")));
	TestEqual(TEXT("its symbols, in order"), FString::Join(Main.Symbols, TEXT(" ")), FString(TEXT("L00 L01 L06 L07 L09 L20")));

	for (const TCHAR* Bad : { TEXT("[A>"), TEXT("[A"), TEXT(""), TEXT("[]"), TEXT("[A-B]") })
	{
		DreamCity::Sgd::FFitString Fit;
		FString Why;
		TestFalse(FString::Printf(TEXT("'%s' does not read"), Bad), DreamCity::Sgd::TranslateFitString(Bad, Prefixed, Fit, Why));
		TestFalse(FString::Printf(TEXT("'%s' says why"), Bad), Why.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdSlotNameTest, "DreamCity.Grammar.Sgd.SlotNamesFromCitySampleMeshes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdSlotNameTest::RunTest(const FString& Parameters)
{
	const TPair<const TCHAR*, const TCHAR*> Guesses[] =
	{
		{ TEXT("/Game/Building/CH/A/Kit_Bldg_CHA_L1_A/Mesh/SM_BLDG_CHA_L01_A_Wall_01_N1"), TEXT("Wall_01") },
		{ TEXT("/Game/Kit/SM_BLDG_CHA_L01_A_CornerExL_01_N1.SM_BLDG_CHA_L01_A_CornerExL_01_N1"), TEXT("CornerExL_01") },
		{ TEXT("SM_BLDG_NY_L0_A_Foundation_02_N1"), TEXT("Foundation_02") },
		{ TEXT("SM_BLDG_NYA_L1_A_Wall_07S_N1"), TEXT("Wall_07S") },
		{ TEXT("SM_Post_02_LOD0"), TEXT("Post_02") },
		{ TEXT("SM_Corner_L01"), TEXT("Corner") },
		{ TEXT("Melody"), TEXT("Melody") },
	};
	for (const TPair<const TCHAR*, const TCHAR*>& Guess : Guesses)
	{
		TestEqual(FString::Printf(TEXT("%s names a slot %s"), Guess.Key, Guess.Value), DreamCity::Sgd::GuessSlotName(Guess.Key), FString(Guess.Value));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdWriteTest, "DreamCity.Grammar.Sgd.WritesAKitAndAGrammarThatGrowABuilding",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdWriteTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySgdImportTests;
	using namespace DreamCityTests::Grammar;

	const FDreamCitySgdImport Import = DreamCity::Sgd::Write(TestDefinition(), TEXT("@game/kits/TestBuilding"), TEXT("TestBuilding"), TEXT("\r\n"));
	for (const FString& Error : Import.Errors)
	{
		AddError(Error);
	}
	if (!Import.IsValid())
	{
		return false;
	}
	TestFalse(TEXT("every line break as asked"), Import.Kit.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")) || Import.Grammar.Replace(TEXT("\r\n"), TEXT("")).Contains(TEXT("\n")));

	// The kit: a slot per mesh as its modules place it, modules alike sharing one, named after level and mesh.
	const FString Kit = Squash(Import.Kit);
	TestEqual(TEXT("five slots: the foundation, the wall its three modules share, the corner, two parapets"), Import.Slots, 5);
	TestTrue(TEXT("the foundation: its length, its level's height, its origin at the far end, along Y"), Kit.Contains(
		TEXT("L00_Foundation_01 { Mesh = \"/Game/Test/SM_BLDG_T_L0_A_Foundation_01_N1\"; Size = (200cm, 0.5cm); Pivot = (200cm, 0, 0); Forward = Y; }")));
	TestTrue(TEXT("the wall, its modules said above it"), Kit.Contains(TEXT("/// L01: W1, WS1, WS111\r\n L01_Wall_01 { Mesh = \"/Game/Test/SM_BLDG_T_L01_A_Wall_01_N1\"; Size = (325cm, 300cm); Pivot = (325cm, 0, 0); Forward = Y; }")));
	TestTrue(TEXT("the corner, in no string, in the kit"), Kit.Contains(TEXT("/// L01: C_E\r\n L01_CornerEx_01 {")));
	TestTrue(TEXT("the same mesh placed another way is a slot of its own, told apart by its symbol"), Kit.Contains(TEXT("L20_Parapet_01_P2 { Mesh = \"/Game/Test/SM_BLDG_T_L20_A_Parapet_01_N1\"; Size = (50cm, 150cm); Pivot = (50cm, 0, 0);")));
	TestFalse(TEXT("the slot the main grammar leaves out is not in the kit"), Kit.Contains(TEXT("L09_")));
	TestEqual(TEXT("the parapet's mesh is not in the project"), FString::Join(Import.MissingMeshes, TEXT(" ")), FString(TEXT("/Game/Test/SM_BLDG_T_L20_A_Parapet_01_N1")));

	// The grammar: levels stacked as the main grammar says, each split as its rule says, symbols prefixed.
	const FString Grammar = Squash(Import.Grammar);
	TestTrue(TEXT("the header names the kit and the shortest frontage"), Grammar.Contains(TEXT("/// A test building.\r\ngrammar TestBuilding(Kit = \"@game/kits/TestBuilding\", MinFrontage = 500cm)")));
	TestTrue(TEXT("as tall as the levels that stand, and whole wall levels nearest the lot's height"), Grammar.Contains(
		TEXT("Lot -> extrude(150.5cm + max(0, round((lot.height - 150.5cm) / 300cm)) * 300cm) Mass")));
	TestTrue(TEXT("the levels stacked up the walls"), Grammar.Contains(TEXT("Wall -> split(Y) \"[L00][L01]*[L20]\"")));
	TestTrue(TEXT("a level split along the face"), Grammar.Contains(TEXT("L00(Size = 0.5cm) -> split(X) \"[L00_FC][L00_FS]+[L00_LC]\"")));
	TestTrue(TEXT("a module without a mesh is a gap of its size"), Grammar.Contains(TEXT("L00_FC(Size = 0.1cm) -> nil")));
	TestTrue(TEXT("a module with one a mesh terminal, Size = auto, Scalable as it says"), Grammar.Contains(TEXT("L00_FS(Size = auto, Scalable) -> mesh(Kit.L00_Foundation_01)")));
	TestTrue(TEXT("two modules on one mesh, one slot"), Grammar.Contains(TEXT("L01_WS1(Size = auto, Scalable) -> mesh(Kit.L01_Wall_01)")) && Grammar.Contains(TEXT("L01_W1 (Size = auto) -> mesh(Kit.L01_Wall_01)")));
	TestTrue(TEXT("a mirrored slot mirrors its pieces"), Grammar.Contains(TEXT("L20_P(Size = auto, Scalable) -> mesh(Kit.L20_Parapet_01, Mirror = true)")));
	TestTrue(TEXT("a level with an outside corner begins with it, unscaled, at the face's start"), HasRule(Grammar, TEXT("L01_FC"), TEXT("(Size = 0.1cm) -> mesh(Kit.L01_CornerEx_01, Fit = None, Place = 0)")));
	TestTrue(TEXT("its last corner is a gap, and a level with no corner module begins with one"), HasRule(Grammar, TEXT("L01_LC"), TEXT("(Size = 0.1cm) -> nil")) && HasRule(Grammar, TEXT("L00_FC"), TEXT("(Size = 0.1cm) -> nil")));
	TestTrue(TEXT("the modules not in a string are said"), Grammar.Contains(TEXT("// RULE_Test_L01; in the kit, not in its string: C_E, WS111")));
	TestTrue(TEXT("the widest face a level needs: the wall level's, its gaps and two walls"), FMath::IsNearlyEqual(Import.WidestFace, 650.2, 1e-6) && Import.WidestLevel == TEXT("L01"));
	TestTrue(TEXT("which the grammar says"), Grammar.Contains(TEXT("L01's string needs the widest face, 6.502 m")));
	const FString LeftOut = FString::Join(Import.LeftOut, TEXT("\n"));
	TestTrue(TEXT("the slot left out is said"), LeftOut.Contains(TEXT("L09 is not in the main grammar")));
	TestTrue(TEXT("a rule's position on the slot is said"), LeftOut.Contains(TEXT("RULE_Test_L20's position on the slot (0.25) is left out")));
	TestTrue(TEXT("the reversed spline is said"), LeftOut.Contains(TEXT("reversed")));
	TestTrue(TEXT("and the grammar says it all"), Grammar.Contains(TEXT("// Left out:")) && Grammar.Contains(TEXT("L09 is not in the main grammar")));

	// It compiles: the kit with the meshes, the one not there its only complaint, and the grammar against the kit.
	const FTestMeshes Meshes;
	const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(Import.Kit, &Meshes);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		if (Diagnostic.Code != DreamCity::DckCodes::MeshNotFound || !Diagnostic.Message.Contains(TEXT("Parapet")))
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityKit* Built = Compiled.Find(TEXT("@game/kits/TestBuilding"));
	if (!TestNotNull(TEXT("the kit, by its package"), Built))
	{
		return false;
	}
	const int32 WallSlot = Built->FindSlot(TEXT("L01_Wall_01"));
	if (TestTrue(TEXT("the wall slot"), WallSlot != INDEX_NONE))
	{
		const FDreamCityKitSlot& Slot = Built->Slots[WallSlot];
		TestTrue(TEXT("its box: along, up, and its mesh's depth out of the face"), Slot.Size.Equals(FVector(325, 300, 90), 1e-6));
		TestTrue(TEXT("its origin at the box's far end, at the foot, on the face"), Slot.Pivot.Equals(FVector(325, 0, 0), 1e-6));
		TestTrue(TEXT("its Y runs along the face, its X out of it"), Slot.MeshRotation.RotateVector(FVector::YAxisVector).Equals(FVector::XAxisVector, 1e-6)
			&& Slot.MeshRotation.RotateVector(FVector::XAxisVector).Equals(FVector::ZAxisVector, 1e-6));
	}

	FDreamCityGrammarIR Compiled2;
	if (!CompileGrammar(*this, Import.Grammar, TEXT("TestBuilding"), Compiled2, Built))
	{
		return false;
	}

	// On a lot 10 m tall: the levels that always stand, 1.505 m, and the three wall levels nearest; nothing too short and
	// no gap left.
	const FDreamCityLot Lot = MakeRectLot(TEXT("Test"), FVector2D(0, 0), 0, 2000, 1500, 1000);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Compiled2, *Built);
	TestFalse(FString::Printf(TEXT("it grows without errors:\n%s"), *DescribeDiagnostics(Output.Diagnostics)), Output.HasErrors());
	TestFalse(TEXT("its levels fill the walls"), HasDiagnostic(Output.Diagnostics, TEXT("DCG5020")) || HasDiagnostic(Output.Diagnostics, TEXT("DCG5021")));
	double Top = 0;
	int32 Walls = 0;
	for (const FDreamCityGrammarInstance& Instance : Output.Instances)
	{
		Top = FMath::Max(Top, Instance.Transform.GetLocation().Z);
		Walls += Instance.Slot == TEXT("L01_Wall_01") ? 1 : 0;
	}
	TestTrue(TEXT("wall pieces on three levels of four faces"), Walls >= 12);
	int32 Corners = 0;
	for (const FDreamCityGrammarInstance& Instance : Output.Instances)
	{
		Corners += Instance.Slot == TEXT("L01_CornerEx_01") ? 1 : 0;
	}
	TestEqual(TEXT("a corner piece where each face of each wall level begins: one a corner of the footprint"), Corners, 12);
	TestTrue(FString::Printf(TEXT("the parapet's foot at 0.5 cm + 3 x 3 m, the highest origin: %g"), Top), FMath::IsNearlyEqual(Top, 900.5, 1e-3));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdWriteShapesTest, "DreamCity.Grammar.Sgd.WritesEachShapeOfDefinition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdWriteShapesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySgdImportTests;

	// Two rules on one slot are both grown over it, each with its own prefix; a rule that does not override the string
	// takes the definition's; without the main grammar every slot stands once.
	{
		FDreamCitySgdDefinition Definition = TestDefinition();
		Definition.bUseGrammar = false;
		Definition.Slots.SetNum(3);
		Definition.Slots[1].Rules = { 1, 2 };
		Definition.Rules[2].bOverrideGrammar = false;
		Definition.RuleGrammar = TEXT("[P2]*");
		const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Definition, TEXT("@game/kits/Shapes"), TEXT("Shapes"));
		for (const FString& Error : Import.Errors)
		{
			AddError(Error);
		}
		const FString Grammar = Squash(Import.Grammar);
		TestTrue(TEXT("every slot once"), Grammar.Contains(TEXT("Wall -> split(Y) \"[L00][L01][L20]\"")));
		TestTrue(TEXT("a fixed height: nothing repeats"), Grammar.Contains(TEXT("Lot -> extrude(450.5cm) Mass")));
		TestTrue(TEXT("both rules over the slot"), Grammar.Contains(TEXT("L01 (Size = 300cm) -> L01_R1 L01_R2")) || Grammar.Contains(TEXT("L01(Size = 300cm) -> L01_R1 L01_R2")));
		TestTrue(TEXT("each its own split"), Grammar.Contains(TEXT("L01_R1 -> split(X) \"[L01_R1_FC][L01_R1_WS1][L01_R1_W1]+[L01_R1_LC]\"")) && Grammar.Contains(TEXT("L01_R2 -> split(X) \"[L01_R2_P2]*\"")));
		TestTrue(TEXT("the definition's string for a rule that does not override it"), Grammar.Contains(TEXT("L01_R2_P2 (Size = auto) -> mesh(Kit.L01_Parapet_01_P2)")) || Grammar.Contains(TEXT("L01_R2_P2(Size = auto) -> mesh(Kit.L01_Parapet_01_P2)")));

		FDreamCityGrammarIR Compiled;
		const FDreamCityDckResult Kit = DreamCity::Dck::Compile(Import.Kit);
		TestFalse(TEXT("the kit compiles"), Kit.HasErrors());
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Import.Grammar, TEXT("Shapes.dcg"), Kit.Find(TEXT("@game/kits/Shapes")));
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				AddError(Diagnostic.ToString());
			}
		}
	}

	// What cannot be written is an error, and nothing is written.
	struct FBad
	{
		const TCHAR* What;
		TFunction<void(FDreamCitySgdDefinition&)> Change;
		const TCHAR* Grammar;
		const TCHAR* Says;
	};
	const FBad Bad[] =
	{
		{ TEXT("a road"), [](FDreamCitySgdDefinition& D) { D.Orientation = EDreamCitySgdOrientation::Horizontal; }, TEXT("Road"), TEXT("horizontal") },
		{ TEXT("a grammar name that is no name"), [](FDreamCitySgdDefinition&) {}, TEXT("2Bad"), TEXT("cannot name a grammar") },
		{ TEXT("a level no slot stands for"), [](FDreamCitySgdDefinition& D) { D.MainGrammar = TEXT("L00, L05"); }, TEXT("Bad"), TEXT("no slot is called that") },
		{ TEXT("a module no rule has"), [](FDreamCitySgdDefinition& D) { D.Rules[1].Grammar = TEXT("[FC][W9]+[LC]"); }, TEXT("Bad"), TEXT("no module of it is called that") },
		{ TEXT("a string that does not parse"), [](FDreamCitySgdDefinition& D) { D.Rules[1].Grammar = TEXT("[FC][W1>"); }, TEXT("Bad"), TEXT("RULE_Test_L01's grammar") },
		{ TEXT("a mesh modelled along Z"), [](FDreamCitySgdDefinition& D) { D.Rules[1].Modules[1].ForwardAxis = EAxis::Z; }, TEXT("Bad"), TEXT("modelled along Z") },
		{ TEXT("a length read from a mesh not there"), [](FDreamCitySgdDefinition& D) { D.Rules[2].Modules[0].bGuessSize = true; }, TEXT("Bad"), TEXT("not in the project") },
		{ TEXT("a slot with no height"), [](FDreamCitySgdDefinition& D) { D.Slots[1].Size = 0; }, TEXT("Bad"), TEXT("has no height") },
		{ TEXT("a slot named as the grammar's own rules"), [](FDreamCitySgdDefinition& D) { D.Slots[2].Symbol = TEXT("Roof"); D.MainGrammar = TEXT("L00, Roof"); }, TEXT("Bad"), TEXT("writes itself") },
	};
	for (const FBad& Case : Bad)
	{
		FDreamCitySgdDefinition Definition = TestDefinition();
		Case.Change(Definition);
		const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Definition, TEXT("@game/kits/Bad"), Case.Grammar);
		const FString Errors = FString::Join(Import.Errors, TEXT("\n"));
		TestFalse(FString::Printf(TEXT("%s is an error"), Case.What), Import.IsValid());
		TestTrue(FString::Printf(TEXT("%s says so: %s"), Case.What, *Errors), Errors.Contains(Case.Says));
		TestTrue(FString::Printf(TEXT("%s writes nothing"), Case.What), Import.Kit.IsEmpty() && Import.Grammar.IsEmpty());
	}

	// A module the string does not name is left out of the kit when it cannot be written, and the import goes on.
	FDreamCitySgdDefinition Definition = TestDefinition();
	Definition.Rules[1].Modules[0].ForwardAxis = EAxis::Z;
	const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Definition, TEXT("@game/kits/Corner"), TEXT("Corner"));
	TestTrue(TEXT("a corner modelled along Z, in no string, is no error"), Import.IsValid());
	TestFalse(TEXT("and is not in the kit"), Import.Kit.Contains(TEXT("CornerEx")));
	TestTrue(TEXT("which is said"), FString::Join(Import.LeftOut, TEXT("\n")).Contains(TEXT("C_E is modelled along Z")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdReadTest, "DreamCity.Grammar.Sgd.ReadsAndImportsACitySampleBuilding",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdReadTest::RunTest(const FString& Parameters)
{
	// City Sample's content is never part of DreamCity: a project that has its PCG plugin reads the real definition,
	// any other has nothing to read.
	const FString Path = TEXT("/CitySamplePCG/PCG/DataAssets/Buildings/CHA/SGD_CHA_A");
	if (!FPackageName::MountPointExists(TEXT("/CitySamplePCG/")) || !FPackageName::DoesPackageExist(Path))
	{
		AddInfo(TEXT("City Sample's PCG plugin is not in this project, so there is no shape grammar to read: skipped"));
		return true;
	}

	FDreamCitySgdDefinition Definition;
	FString Error;
	if (!TestTrue(FString::Printf(TEXT("%s reads: %s"), *Path, *Error), DreamCity::Sgd::Read(Path, Definition, Error)))
	{
		return false;
	}
	TestEqual(TEXT("its path, as an object path"), Definition.Path, Path + TEXT(".SGD_CHA_A"));
	TestTrue(TEXT("a building's: vertical"), Definition.Orientation == EDreamCitySgdOrientation::Vertical);
	TestTrue(TEXT("with a description"), !Definition.Description.IsEmpty());
	if (!TestTrue(TEXT("slots and the rules they name"), !Definition.Slots.IsEmpty() && !Definition.Rules.IsEmpty()))
	{
		return false;
	}

	// Each slot a level: a height and rules, each read once.
	for (const FDreamCitySgdSlot& Slot : Definition.Slots)
	{
		TestTrue(FString::Printf(TEXT("slot %s has a height"), *Slot.Symbol), Slot.Size > 0.0);
		TestTrue(FString::Printf(TEXT("slot %s names its rules"), *Slot.Symbol), !Slot.Rules.IsEmpty()
			&& !Slot.Rules.ContainsByPredicate([&Definition](const int32 Rule) { return !Definition.Rules.IsValidIndex(Rule); }));
	}
	DreamCity::Sgd::FFitString Main;
	TestTrue(FString::Printf(TEXT("the main grammar reads: %s"), *Error), DreamCity::Sgd::TranslateFitString(Definition.MainGrammar, [](const FString& Symbol) { return Symbol; }, Main, Error));

	// Each rule: its string, read as UE reads it, kept as written but for its symbols' prefix; its modules, a mesh
	// keeping its path whether or not it is in the project.
	int32 Meshes = 0;
	for (const FDreamCitySgdRule& Rule : Definition.Rules)
	{
		TestTrue(FString::Printf(TEXT("%s is CHA's"), *Rule.Path), Rule.Path.StartsWith(TEXT("/CitySamplePCG/PCG/DataAssets/Buildings/CHA/RULE_CHA_")));
		DreamCity::Sgd::FFitString Row;
		if (TestTrue(FString::Printf(TEXT("%s's string reads: %s"), *Rule.Path, *Error), DreamCity::Sgd::TranslateFitString(Rule.Grammar, [](const FString& Symbol) { return TEXT("X_") + Symbol; }, Row, Error)))
		{
			TestEqual(FString::Printf(TEXT("%s's string is kept as written"), *Rule.Path), Row.Text.Replace(TEXT("X_"), TEXT("")), Rule.Grammar.TrimStartAndEnd());
		}
		TestFalse(FString::Printf(TEXT("%s has modules"), *Rule.Path), Rule.Modules.IsEmpty());
		for (const FDreamCitySgdModule& Module : Rule.Modules)
		{
			TestFalse(FString::Printf(TEXT("%s: every module has a symbol"), *Rule.Path), Module.Symbol.IsEmpty());
			TestTrue(FString::Printf(TEXT("%s's %s has a length"), *Rule.Path, *Module.Symbol), Module.Size > 0.0 || Module.bGuessSize);
			if (!Module.Mesh.IsEmpty())
			{
				++Meshes;
				TestTrue(FString::Printf(TEXT("%s's %s names its mesh by package"), *Rule.Path, *Module.Symbol), Module.Mesh.StartsWith(TEXT("/")) && !Module.Mesh.Contains(TEXT(".")));
				TestTrue(FString::Printf(TEXT("%s's %s: a mesh in the project is measured"), *Rule.Path, *Module.Symbol), !Module.bMeshFound || Module.Bounds.IsValid);
			}
		}
	}
	TestTrue(TEXT("modules place meshes"), Meshes > 0);

	// Written as a kit and a grammar, which compile with the project's meshes, a mesh not in it their only complaint.
	const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Definition, TEXT("@game/kits/CHA_A"), TEXT("CHA_A"));
	for (const FString& Each : Import.Errors)
	{
		AddError(Each);
	}
	if (!Import.IsValid())
	{
		return false;
	}
	TestEqual(TEXT("a level per slot the main grammar stacks"), Import.Levels, Main.Symbols.Num());
	TestTrue(TEXT("kit slots"), Import.Slots > 0);
	const FDreamCityDckResult Kit = DreamCity::Dck::Compile(Import.Kit, &DreamCity::Project::AssetMeshes());
	for (const FDreamCityDiagnostic& Diagnostic : Kit.Diagnostics)
	{
		if (Diagnostic.Code != DreamCity::DckCodes::MeshNotFound || Import.MissingMeshes.IsEmpty())
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityKit* Compiled = Kit.Find(TEXT("@game/kits/CHA_A"));
	if (!TestNotNull(TEXT("the kit"), Compiled))
	{
		return false;
	}
	TestEqual(TEXT("as many slots as written"), Compiled->Slots.Num(), Import.Slots);
	const FDreamCityDcgResult Grammar = DreamCity::Dcg::Compile(Import.Grammar, TEXT("CHA_A.dcg"), Compiled);
	for (const FDreamCityDiagnostic& Diagnostic : Grammar.Diagnostics)
	{
		if (Diagnostic.Severity != EDreamCityDiagnosticSeverity::Info)
		{
			AddError(Diagnostic.ToString());
		}
	}
	TestNotNull(TEXT("the grammar"), Grammar.Find(TEXT("CHA_A")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySgdCornersTest, "DreamCity.Grammar.Sgd.ALevelBeginsWithItsOutsideCorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySgdCornersTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySgdImportTests;
	const auto Grammar = [this](const TFunctionRef<void(FDreamCitySgdRule&)> Change, FString& OutKit)
	{
		FDreamCitySgdDefinition Definition = TestDefinition();
		Change(Definition.Rules[1]);
		const FDreamCitySgdImport Import = DreamCity::Sgd::Write(Definition, TEXT("@game/kits/Corners"), TEXT("Corners"));
		for (const FString& Error : Import.Errors)
		{
			AddError(Error);
		}
		OutKit = Squash(Import.Kit);
		return Squash(Import.Grammar);
	};
	const auto Corner = [](const TCHAR* Slot) { return FString::Printf(TEXT("(Size = 0.1cm) -> mesh(Kit.%s, Fit = None, Place = 0)"), Slot); };
	FString Kit;

	// The outside corner is C_E; C_CE, the same corner some definitions call another way, when there is no C_E; nothing
	// else is one.
	const FString Both = Grammar([](FDreamCitySgdRule& Rule) { Rule.Modules.Add(MeshModule(TEXT("C_CE"), TEXT("/Game/Test/SM_BLDG_T_L01_A_CornerCe_01_N1"), 160)); }, Kit);
	TestTrue(TEXT("C_E before C_CE"), HasRule(Both, TEXT("L01_FC"), *Corner(TEXT("L01_CornerEx_01"))));
	TestTrue(TEXT("and C_CE is in the kit all the same"), Kit.Contains(TEXT("L01_CornerCe_01 {")));
	const FString Centre = Grammar([](FDreamCitySgdRule& Rule)
	{
		Rule.Modules.RemoveAll([](const FDreamCitySgdModule& Module) { return Module.Symbol == TEXT("C_E"); });
		Rule.Modules.Add(MeshModule(TEXT("C_CE"), TEXT("/Game/Test/SM_BLDG_T_L01_A_CornerCe_01_N1"), 160));
	}, Kit);
	TestTrue(TEXT("C_CE when there is no C_E"), HasRule(Centre, TEXT("L01_FC"), *Corner(TEXT("L01_CornerCe_01"))));
	// An inside corner, C_I, where the face begins at one -- and the outside one everywhere else, where the rule has one.
	const FString Inside = Grammar([](FDreamCitySgdRule& Rule) { Rule.Modules[0].Symbol = TEXT("C_I"); }, Kit);
	TestTrue(TEXT("an inside corner where the face begins at one"), HasRule(Inside, TEXT("L01_FC"), TEXT("(Size = 0.1cm) when edge.start_turn < 0deg -> mesh(Kit.L01_CornerEx_01, Fit = None, Place = 0)")));
	TestTrue(TEXT("and nothing at an outside one without C_E"), HasRule(Inside, TEXT("L01_FC"), TEXT("-> nil")));
	const FString BothCorners = Grammar([](FDreamCitySgdRule& Rule) { Rule.Modules.Add(MeshModule(TEXT("C_I"), TEXT("/Game/Test/SM_BLDG_T_L01_A_CornerIn_01_N1"), 160)); }, Kit);
	TestTrue(TEXT("both: the inside one first"), HasRule(BothCorners, TEXT("L01_FC"), TEXT("(Size = 0.1cm) when edge.start_turn < 0deg -> mesh(Kit.L01_CornerIn_01, Fit = None, Place = 0)")));
	TestTrue(TEXT("then the outside one"), HasRule(BothCorners, TEXT("L01_FC"), TEXT("-> mesh(Kit.L01_CornerEx_01, Fit = None, Place = 0)")));
	const FString Gap = Grammar([](FDreamCitySgdRule& Rule) { Rule.Modules[0].Mesh.Empty(); }, Kit);
	TestTrue(TEXT("nor is a corner that places nothing"), HasRule(Gap, TEXT("L01_FC"), TEXT("(Size = 0.1cm) -> nil")));
	const FString Mirrored = [this]()
	{
		FDreamCitySgdDefinition Definition = TestDefinition();
		Definition.Slots[1].bMirror = true;
		return Squash(DreamCity::Sgd::Write(Definition, TEXT("@game/kits/Corners"), TEXT("Corners")).Grammar);
	}();
	TestTrue(TEXT("a mirrored level mirrors it, as it does its walls"), HasRule(Mirrored, TEXT("L01_FC"), *Corner(TEXT("L01_CornerEx_01")).Replace(TEXT("Place = 0)"), TEXT("Place = 0, Mirror = true)"))));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
