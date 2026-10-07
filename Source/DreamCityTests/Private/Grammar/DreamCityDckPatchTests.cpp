// Copyright DreamMoon. All Rights Reserved.

// Editing .dck text field by field: each edit gives the kit it was meant to and leaves every other character of the file
// as it was -- comments, doc comments, blank lines, line endings -- and what it adds is written in the style around it.
// Edits that cannot be made are refused with a reason and leave the text alone.

#include "DreamCityDckCompiler.h"
#include "DreamCityDckPatch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDckPatchTests
{
	const TCHAR* const KyotoPackage = TEXT("@dreamcity/kits/Kyoto_A");
	const TCHAR* const TallPackage = TEXT("@studio/kits/Tall");

	/** The Kyoto kit as the library writes it: a slot a line, braces aligned, comments, a blank line and a category. */
	const TCHAR* const KyotoText = TEXT(
		"// The Kyoto kit as massing.\n"
		"kit \"@dreamcity/kits/Kyoto_A\"\n"
		"{\n"
		"    /// Posts stand on the foot of their centre line.\n"
		"    Post        { Size = (12cm, 280cm, 12cm); Pivot = (6cm, 0, 6cm); }\n"
		"    NorenDoor   { Size = (182cm, 220cm, 6cm); }\n"
		"\n"
		"    // Windows.\n"
		"    KoshiWindow { Size = (91cm, 280cm, 8cm); }\n"
		"    ShojiPanel  { Size = (91cm, 220cm, 4cm); }\n"
		"\n"
		"    category Window = { KoshiWindow: 3, ShojiPanel };\n"
		"}\n");

	/** A kit written a slot over several lines, braces on lines of their own. */
	const TCHAR* const TallText = TEXT(
		"kit \"@studio/kits/Tall\"\n"
		"{\n"
		"    Wall\n"
		"    {\n"
		"        // Modelled lying down.\n"
		"        Size = (100cm, 300cm, 20cm); // measured by hand\n"
		"        Up = Y;\n"
		"    }\n"
		"    Roof\n"
		"    {\n"
		"    }\n"
		"}\n");

	FString Crlf(const FString& Text)
	{
		return Text.Replace(TEXT("\n"), TEXT("\r\n"));
	}

	/** Whether every line break in Text is "\r\n". */
	bool AllCrlf(const FString& Text)
	{
		for (int32 Index = 0; Index < Text.Len(); ++Index)
		{
			if (Text[Index] == TEXT('\n') && (Index == 0 || Text[Index - 1] != TEXT('\r')))
			{
				return false;
			}
		}
		return true;
	}

	/** The edit's text; the edit's error is a test failure. */
	FString Applied(FAutomationTestBase& Test, const TCHAR* What, const FDreamCityDckEdit& Edit)
	{
		if (!Edit.Succeeded())
		{
			Test.AddError(FString::Printf(TEXT("%s: %s"), What, *Edit.Error));
		}
		return Edit.Text;
	}

	/** Expects Text to be exactly Want, and says where they first differ when they do not. */
	void ExpectText(FAutomationTestBase& Test, const TCHAR* What, const FString& Text, const FString& Want)
	{
		if (Text.Equals(Want, ESearchCase::CaseSensitive))
		{
			return;
		}
		int32 Index = 0;
		while (Index < Text.Len() && Index < Want.Len() && Text[Index] == Want[Index])
		{
			++Index;
		}
		const auto Show = [](const FString& In) { return In.Replace(TEXT("\r"), TEXT("\\r")).Replace(TEXT("\n"), TEXT("\\n")); };
		Test.AddError(FString::Printf(TEXT("%s: differs at %d: got \"%s\", want \"%s\""), What, Index, *Show(Text.Mid(Index, 60)), *Show(Want.Mid(Index, 60))));
	}

	/** The one kit of a file that compiles without errors; null, reported, otherwise. */
	const FDreamCityKit* CompiledKit(FAutomationTestBase& Test, const TCHAR* What, const FDreamCityDckResult& Result, const TCHAR* Kit)
	{
		if (Result.HasErrors())
		{
			for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
			{
				Test.AddError(FString::Printf(TEXT("%s: %s"), What, *Diagnostic.ToString()));
			}
			return nullptr;
		}
		const FDreamCityKit* Found = Result.Find(Kit);
		Test.TestNotNull(FString::Printf(TEXT("%s: kit %s"), What, Kit), Found);
		return Found;
	}

	bool SameSlot(const FDreamCityKitSlot& A, const FDreamCityKitSlot& B)
	{
		return A.Name == B.Name && A.Size.Equals(B.Size, 1e-9) && A.Pivot.Equals(B.Pivot, 1e-9) && A.Mesh == B.Mesh && A.MeshRotation.Equals(B.MeshRotation, 1e-9);
	}

	/** Every slot but Except, and every category, compiled the same before and after. */
	void ExpectRestEqual(FAutomationTestBase& Test, const TCHAR* What, const FDreamCityKit& Before, const FDreamCityKit& After, const FName Except)
	{
		for (const FDreamCityKitSlot& Slot : Before.Slots)
		{
			if (Slot.Name == Except)
			{
				continue;
			}
			const int32 Index = After.FindSlot(Slot.Name);
			Test.TestTrue(FString::Printf(TEXT("%s: slot %s is as it was"), What, *Slot.Name.ToString()), Index != INDEX_NONE && SameSlot(Slot, After.Slots[Index]));
		}
		bool bSameCategories = Before.Categories.Num() == After.Categories.Num();
		for (int32 Index = 0; bSameCategories && Index < Before.Categories.Num(); ++Index)
		{
			const FDreamCityKitCategory& A = Before.Categories[Index];
			const FDreamCityKitCategory& B = After.Categories[Index];
			bSameCategories = A.Name == B.Name && A.Slots == B.Slots && A.Weights == B.Weights;
		}
		Test.TestTrue(FString::Printf(TEXT("%s: the categories are as they were"), What), bSameCategories);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchSetTest, "DreamCity.Grammar.Dck.Patch.SettingAValueRewritesTheValueAlone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchSetTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	const FString Source = Crlf(KyotoText);
	const FString Text = Applied(*this, TEXT("set"), DreamCity::Dck::SetProperty(Source, KyotoPackage, TEXT("NorenDoor"), TEXT("Size"), TEXT(" (182cm, 210cm, 6cm) ")));
	ExpectText(*this, TEXT("only the value changes"), Text, Source.Replace(TEXT("(182cm, 220cm, 6cm)"), TEXT("(182cm, 210cm, 6cm)")));

	const FDreamCityDckResult Before = DreamCity::Dck::Compile(Source);
	const FDreamCityDckResult After = DreamCity::Dck::Compile(Text);
	const FDreamCityKit* A = CompiledKit(*this, TEXT("before"), Before, KyotoPackage);
	const FDreamCityKit* B = CompiledKit(*this, TEXT("after"), After, KyotoPackage);
	if (A && B)
	{
		const int32 Door = B->FindSlot(TEXT("NorenDoor"));
		TestTrue(TEXT("the door is 210 cm tall"), Door != INDEX_NONE && B->Slots[Door].Size.Equals(FVector(182, 210, 6), 1e-9));
		ExpectRestEqual(*this, TEXT("set"), *A, *B, TEXT("NorenDoor"));
	}

	const FDreamCityDckEdit Same = DreamCity::Dck::SetProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Pivot"), TEXT("(6cm, 0, 6cm)"));
	TestTrue(TEXT("setting the value already there changes nothing"), Same.Succeeded() && Same.Text.Equals(Source, ESearchCase::CaseSensitive));

	// A mesh's path goes in quoted, and comes back out of the outline as it was given.
	const FString Path = TEXT("/Game/Kyoto/SM \"Noren\" \\ 1");
	const FString WithMesh = Applied(*this, TEXT("mesh"), DreamCity::Dck::SetProperty(Source, KyotoPackage, TEXT("NorenDoor"), TEXT("Mesh"), DreamCity::Dck::Quote(Path)));
	const FDreamCityDckOutline Outline = DreamCity::Dck::Outline(WithMesh);
	const FDreamCityDckOutlineKit* Kit = Outline.Find(KyotoPackage);
	const FDreamCityDckOutlineSlot* Slot = Kit ? Kit->Find(TEXT("NorenDoor")) : nullptr;
	const FDreamCityDckOutlineProperty* Mesh = Slot ? Slot->Find(TEXT("Mesh")) : nullptr;
	TestTrue(TEXT("a quoted path reads back as itself"), Mesh && Mesh->bString && Mesh->String.Equals(Path, ESearchCase::CaseSensitive));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchAddPropertyTest, "DreamCity.Grammar.Dck.Patch.AddingAPropertyFollowsTheSlotsStyle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchAddPropertyTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	using namespace DreamCity::Dck;
	const FString Source = KyotoText;

	// A slot on one line stays on one line; Mesh goes first, as the documentation writes a slot.
	ExpectText(*this, TEXT("mesh before size"),
		Applied(*this, TEXT("mesh"), SetProperty(Source, KyotoPackage, TEXT("NorenDoor"), TEXT("Mesh"), Quote(TEXT("/Game/Kyoto/SM_Noren")))),
		Source.Replace(TEXT("    NorenDoor   { Size"), TEXT("    NorenDoor   { Mesh = \"/Game/Kyoto/SM_Noren\"; Size")));
	ExpectText(*this, TEXT("up after the rest"),
		Applied(*this, TEXT("up"), SetProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Up"), TEXT("Y"))),
		Source.Replace(TEXT("Pivot = (6cm, 0, 6cm); }"), TEXT("Pivot = (6cm, 0, 6cm); Up = Y; }")));
	ExpectText(*this, TEXT("an empty slot on one line"),
		Applied(*this, TEXT("gate"), SetProperty(TEXT("kit \"@a/k\"\n{\n    Gate { }\n}\n"), TEXT("@a/k"), TEXT("Gate"), TEXT("Size"), TEXT("1m"))),
		TEXT("kit \"@a/k\"\n{\n    Gate { Size = 1m; }\n}\n"));

	// A slot over several lines gets a line of its own, indented as its neighbours, above the comments that lead into
	// the property it goes before.
	const FString TallSource = TallText;
	ExpectText(*this, TEXT("pivot before up"),
		Applied(*this, TEXT("pivot"), SetProperty(TallSource, TallPackage, TEXT("Wall"), TEXT("Pivot"), TEXT("(50cm, 0, 10cm)"))),
		TallSource.Replace(TEXT("        Up = Y;\n"), TEXT("        Pivot = (50cm, 0, 10cm);\n        Up = Y;\n")));
	ExpectText(*this, TEXT("mesh above the comment on size"),
		Applied(*this, TEXT("mesh"), SetProperty(TallSource, TallPackage, TEXT("Wall"), TEXT("Mesh"), TEXT("\"/Game/Tall/SM_Wall\""))),
		TallSource.Replace(TEXT("        // Modelled"), TEXT("        Mesh = \"/Game/Tall/SM_Wall\";\n        // Modelled")));
	ExpectText(*this, TEXT("an empty slot over several lines"),
		Applied(*this, TEXT("roof"), SetProperty(TallSource, TallPackage, TEXT("Roof"), TEXT("Size"), TEXT("(4m, 10cm, 4m)"))),
		TallSource.Replace(TEXT("    Roof\n    {\n    }\n"), TEXT("    Roof\n    {\n        Size = (4m, 10cm, 4m);\n    }\n")));

	// Appended after the last property's line, past its comment: removing Up and setting it again is the file it was.
	const FString WithoutUp = Applied(*this, TEXT("remove up"), RemoveProperty(TallSource, TallPackage, TEXT("Wall"), TEXT("Up")));
	ExpectText(*this, TEXT("up's line goes"), WithoutUp, TallSource.Replace(TEXT("        Up = Y;\n"), TEXT("")));
	ExpectText(*this, TEXT("and comes back"), Applied(*this, TEXT("set up"), SetProperty(WithoutUp, TallPackage, TEXT("Wall"), TEXT("Up"), TEXT("Y"))), TallSource);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchRemoveTest, "DreamCity.Grammar.Dck.Patch.RemovingTakesTheLineAndItsDocComment",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchRemoveTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	using namespace DreamCity::Dck;
	const FString Source = KyotoText;
	ExpectText(*this, TEXT("a property on one line, then its neighbour"),
		Applied(*this, TEXT("pivot"), RemoveProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Pivot"))),
		Source.Replace(TEXT(" Pivot = (6cm, 0, 6cm);"), TEXT("")));
	ExpectText(*this, TEXT("the first property on one line"),
		Applied(*this, TEXT("size"), RemoveProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Size"))),
		Source.Replace(TEXT("Size = (12cm, 280cm, 12cm); "), TEXT("")));
	ExpectText(*this, TEXT("the only property"),
		Applied(*this, TEXT("door size"), RemoveProperty(Source, KyotoPackage, TEXT("NorenDoor"), TEXT("Size"))),
		Source.Replace(TEXT("NorenDoor   { Size = (182cm, 220cm, 6cm); }"), TEXT("NorenDoor   { }")));

	// A slot goes with its /// doc comment; a // comment above it stays, as do blank lines.
	ExpectText(*this, TEXT("the post and its doc comment"),
		Applied(*this, TEXT("post"), RemoveSlot(Source, KyotoPackage, TEXT("Post"))),
		Source.Replace(TEXT("    /// Posts stand on the foot of their centre line.\n    Post        { Size = (12cm, 280cm, 12cm); Pivot = (6cm, 0, 6cm); }\n"), TEXT("")));
	const FString WithoutKoshi = Applied(*this, TEXT("koshi"), RemoveSlot(Source, KyotoPackage, TEXT("KoshiWindow")));
	ExpectText(*this, TEXT("the window, not the comment above it"), WithoutKoshi, Source.Replace(TEXT("    KoshiWindow { Size = (91cm, 280cm, 8cm); }\n"), TEXT("")));
	const FDreamCityDckResult Compiled = Compile(WithoutKoshi);
	TestTrue(TEXT("the category that names it says so"), Compiled.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == DreamCity::DckCodes::UnknownName && Diagnostic.Line == 11;
	}));

	// Over several lines: the property's line with the comment after it, not the comment above.
	const FString TallSource = TallText;
	ExpectText(*this, TEXT("size and its comment"),
		Applied(*this, TEXT("tall size"), RemoveProperty(TallSource, TallPackage, TEXT("Wall"), TEXT("Size"))),
		TallSource.Replace(TEXT("        Size = (100cm, 300cm, 20cm); // measured by hand\n"), TEXT("")));
	ExpectText(*this, TEXT("a slot over several lines"),
		Applied(*this, TEXT("tall roof"), RemoveSlot(TallSource, TallPackage, TEXT("Roof"))),
		TallSource.Replace(TEXT("    Roof\n    {\n    }\n"), TEXT("")));

	// Slots sharing a line: one goes with the blanks after it, or before it when it ends the line.
	const FString Shared = TEXT("kit \"@a/k\" {\n    A { } B { }\n}\n");
	ExpectText(*this, TEXT("the first on its line"), Applied(*this, TEXT("a"), RemoveSlot(Shared, TEXT("@a/k"), TEXT("A"))), TEXT("kit \"@a/k\" {\n    B { }\n}\n"));
	ExpectText(*this, TEXT("the last on its line"), Applied(*this, TEXT("b"), RemoveSlot(Shared, TEXT("@a/k"), TEXT("B"))), TEXT("kit \"@a/k\" {\n    A { }\n}\n"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchAddSlotTest, "DreamCity.Grammar.Dck.Patch.AddingASlotFollowsTheKitsStyle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchAddSlotTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	using namespace DreamCity::Dck;
	const FDreamCityDckProperty Lattice[] =
	{
		{ TEXT("Mesh"), Quote(TEXT("/Game/Kyoto/SM_Lattice")) },
		{ TEXT("Size"), TEXT("auto") },
		{ TEXT("Pivot"), TEXT("auto") },
	};

	// One line, its brace aligned with the others, after the last slot and before the category.
	const FString Source = KyotoText;
	ExpectText(*this, TEXT("aligned, with its doc comment"),
		Applied(*this, TEXT("lattice"), AddSlot(Source, KyotoPackage, TEXT("Lattice"), Lattice, TEXT("guessed"))),
		Source.Replace(TEXT("    ShojiPanel  { Size = (91cm, 220cm, 4cm); }\n"),
			TEXT("    ShojiPanel  { Size = (91cm, 220cm, 4cm); }\n    /// guessed\n    Lattice     { Mesh = \"/Game/Kyoto/SM_Lattice\"; Size = auto; Pivot = auto; }\n")));
	ExpectText(*this, TEXT("a name longer than the column"),
		Applied(*this, TEXT("long"), AddSlot(Source, KyotoPackage, TEXT("SlidingLatticeDoor"), {})),
		Source.Replace(TEXT("    ShojiPanel  { Size = (91cm, 220cm, 4cm); }\n"), TEXT("    ShojiPanel  { Size = (91cm, 220cm, 4cm); }\n    SlidingLatticeDoor { }\n")));
	const FDreamCityDckResult Compiled = Compile(Applied(*this, TEXT("lattice"), AddSlot(Source, KyotoPackage, TEXT("Lattice"), { FDreamCityDckProperty{ TEXT("Size"), TEXT("(91cm, 280cm, 3cm)") } })));
	const FDreamCityKit* Kit = CompiledKit(*this, TEXT("with lattice"), Compiled, KyotoPackage);
	const FDreamCityDckResult Original = Compile(Source);
	const FDreamCityKit* Old = CompiledKit(*this, TEXT("without"), Original, KyotoPackage);
	if (Kit && Old)
	{
		const int32 Added = Kit->FindSlot(TEXT("Lattice"));
		TestTrue(TEXT("the slot is there, last"), Added == Kit->Slots.Num() - 1 && Kit->Slots[Added].Size.Equals(FVector(91, 280, 3), 1e-9));
		ExpectRestEqual(*this, TEXT("add"), *Old, *Kit, TEXT("Lattice"));
	}

	// Over several lines, braces where the last slot has them.
	const FString TallSource = TallText;
	ExpectText(*this, TEXT("several lines"),
		Applied(*this, TEXT("floor"), AddSlot(TallSource, TallPackage, TEXT("Floor"), { FDreamCityDckProperty{ TEXT("Size"), TEXT("(4m, 10cm, 4m)") } })),
		TallSource.Replace(TEXT("    Roof\n    {\n    }\n"), TEXT("    Roof\n    {\n    }\n    Floor\n    {\n        Size = (4m, 10cm, 4m);\n    }\n")));

	// A kit with no slots yet.
	ExpectText(*this, TEXT("an empty kit"),
		Applied(*this, TEXT("empty"), AddSlot(TEXT("kit \"@a/k\"\n{\n}\n"), TEXT("@a/k"), TEXT("Wall"), {})),
		TEXT("kit \"@a/k\"\n{\n    Wall { }\n}\n"));
	ExpectText(*this, TEXT("an empty kit on one line"),
		Applied(*this, TEXT("one line"), AddSlot(TEXT("kit \"@a/k\" { }"), TEXT("@a/k"), TEXT("Wall"), {})),
		TEXT("kit \"@a/k\" {\n    Wall { }\n}"));
	ExpectText(*this, TEXT("a kit with only a category"),
		Applied(*this, TEXT("category"), AddSlot(TEXT("kit \"@a/k\"\n{\n\t// Any.\n\tcategory Any = { Wall };\n}\n"), TEXT("@a/k"), TEXT("Wall"), {})),
		TEXT("kit \"@a/k\"\n{\n\tWall { }\n\t// Any.\n\tcategory Any = { Wall };\n}\n"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchRenameTest, "DreamCity.Grammar.Dck.Patch.RenamingASlotRenamesWhatNamesItInTheKit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchRenameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	using namespace DreamCity::Dck;
	const FString Source = KyotoText;
	const FString Text = Applied(*this, TEXT("rename"), RenameSlot(Source, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi")));
	ExpectText(*this, TEXT("the slot and the category, the brace where it was"), Text,
		Source.Replace(TEXT("    KoshiWindow {"), TEXT("    Koshi       {")).Replace(TEXT("{ KoshiWindow: 3"), TEXT("{ Koshi: 3")));
	const FDreamCityDckResult Original = Compile(Source);
	const FDreamCityDckResult Renamed = Compile(Text);
	const FDreamCityKit* Before = CompiledKit(*this, TEXT("before"), Original, KyotoPackage);
	const FDreamCityKit* After = CompiledKit(*this, TEXT("after"), Renamed, KyotoPackage);
	if (Before && After)
	{
		const int32 Koshi = After->FindSlot(TEXT("Koshi"));
		TestTrue(TEXT("the slot keeps its box"), Koshi != INDEX_NONE && After->Slots[Koshi].Size.Equals(Before->Slots[Before->FindSlot(TEXT("KoshiWindow"))].Size, 1e-9));
		TestTrue(TEXT("the category draws it"), After->Categories.Num() == 1 && After->Categories[0].Slots == TArray<FName>{ TEXT("Koshi"), TEXT("ShojiPanel") });
	}
	ExpectText(*this, TEXT("a longer name pushes the brace"),
		Applied(*this, TEXT("longer"), RenameSlot(Source, KyotoPackage, TEXT("Post"), TEXT("CornerPostTall"))),
		Source.Replace(TEXT("    Post        {"), TEXT("    CornerPostTall {")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchLineEndingsTest, "DreamCity.Grammar.Dck.Patch.LineEndingsSurviveEveryEdit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchLineEndingsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	using namespace DreamCity::Dck;
	// Each edit on the file written with "\r\n" is the same edit on the file written with "\n", converted.
	struct FCase
	{
		const TCHAR* What;
		const TCHAR* Source;
		TFunction<FDreamCityDckEdit(const FString&)> Edit;
	};
	const FCase Cases[] =
	{
		{ TEXT("set"), KyotoText, [](const FString& In) { return SetProperty(In, KyotoPackage, TEXT("Post"), TEXT("Size"), TEXT("(14cm, 280cm, 14cm)")); } },
		{ TEXT("add a property"), TallText, [](const FString& In) { return SetProperty(In, TallPackage, TEXT("Wall"), TEXT("Pivot"), TEXT("(1cm, 2cm, 3cm)")); } },
		{ TEXT("add to an empty slot"), TallText, [](const FString& In) { return SetProperty(In, TallPackage, TEXT("Roof"), TEXT("Size"), TEXT("2m")); } },
		{ TEXT("remove a property"), TallText, [](const FString& In) { return RemoveProperty(In, TallPackage, TEXT("Wall"), TEXT("Size")); } },
		{ TEXT("add a slot"), KyotoText, [](const FString& In) { return AddSlot(In, KyotoPackage, TEXT("Lattice"), { FDreamCityDckProperty{ TEXT("Size"), TEXT("auto") } }, TEXT("guessed\nfrom SM_Lattice")); } },
		{ TEXT("add a slot over lines"), TallText, [](const FString& In) { return AddSlot(In, TallPackage, TEXT("Floor"), { FDreamCityDckProperty{ TEXT("Up"), TEXT("Y") } }); } },
		{ TEXT("remove a slot"), KyotoText, [](const FString& In) { return RemoveSlot(In, KyotoPackage, TEXT("Post")); } },
		{ TEXT("rename"), KyotoText, [](const FString& In) { return RenameSlot(In, KyotoPackage, TEXT("ShojiPanel"), TEXT("Shoji")); } },
	};
	for (const FCase& Case : Cases)
	{
		const FString Source = Case.Source;
		const FString Lf = Applied(*this, Case.What, Case.Edit(Source));
		const FString CrLf = Applied(*this, Case.What, Case.Edit(Crlf(Source)));
		TestFalse(FString::Printf(TEXT("%s: the edit did something"), Case.What), Lf.Equals(Source, ESearchCase::CaseSensitive));
		TestFalse(FString::Printf(TEXT("%s: \"\\n\" stays \"\\n\""), Case.What), Lf.Contains(TEXT("\r")));
		TestTrue(FString::Printf(TEXT("%s: \"\\r\\n\" stays \"\\r\\n\""), Case.What), AllCrlf(CrLf));
		ExpectText(*this, Case.What, CrLf, Crlf(Lf));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchRefusedTest, "DreamCity.Grammar.Dck.Patch.EditsThatCannotBeMadeAreRefused",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchRefusedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	using namespace DreamCity::Dck;
	const FString Source = KyotoText;
	const FString Broken = TEXT("kit \"@a/k\" {\n    Wall { Size = ; }\n}\n");
	struct FRefusal
	{
		const TCHAR* What;
		const FString& Source;
		FDreamCityDckEdit Edit;
	};
	const FRefusal Refusals[] =
	{
		{ TEXT("no such kit"), Source, SetProperty(Source, TEXT("@dreamcity/kits/Nara"), TEXT("Post"), TEXT("Size"), TEXT("1m")) },
		{ TEXT("no such slot"), Source, SetProperty(Source, KyotoPackage, TEXT("Gate"), TEXT("Size"), TEXT("1m")) },
		{ TEXT("a file that does not parse"), Broken, SetProperty(Broken, TEXT("@a/k"), TEXT("Wall"), TEXT("Size"), TEXT("1m")) },
		{ TEXT("a value not closed"), Source, SetProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Size"), TEXT("(1m, 2m")) },
		{ TEXT("two values"), Source, SetProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Size"), TEXT("1m; Pivot = auto")) },
		{ TEXT("a value that comments out the rest"), Source, SetProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Size"), TEXT("1m // tall")) },
		{ TEXT("no value"), Source, SetProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Size"), TEXT("  ")) },
		{ TEXT("a property that is no name"), Source, SetProperty(Source, KyotoPackage, TEXT("Post"), TEXT("9Size"), TEXT("1m")) },
		{ TEXT("removing what is not written"), Source, RemoveProperty(Source, KyotoPackage, TEXT("Post"), TEXT("Mesh")) },
		{ TEXT("a slot that is there"), Source, AddSlot(Source, KyotoPackage, TEXT("Post"), {}) },
		{ TEXT("a slot named as a category"), Source, AddSlot(Source, KyotoPackage, TEXT("Window"), {}) },
		{ TEXT("a slot named by a keyword"), Source, AddSlot(Source, KyotoPackage, TEXT("category"), {}) },
		{ TEXT("removing a slot not there"), Source, RemoveSlot(Source, KyotoPackage, TEXT("Gate")) },
		{ TEXT("renaming onto another slot"), Source, RenameSlot(Source, KyotoPackage, TEXT("Post"), TEXT("NorenDoor")) },
		{ TEXT("renaming to no name"), Source, RenameSlot(Source, KyotoPackage, TEXT("Post"), TEXT("Post Tall")) },
		{ TEXT("renaming in a file that does not parse"), Broken, RenameSlot(Broken, TEXT("@a/k"), TEXT("Wall"), TEXT("Pier")) },
	};
	for (const FRefusal& Refusal : Refusals)
	{
		TestTrue(FString::Printf(TEXT("%s: refused with a reason, the text as it was"), Refusal.What),
			!Refusal.Edit.Succeeded() && Refusal.Edit.Text.Equals(Refusal.Source, ESearchCase::CaseSensitive));
		AddInfo(FString::Printf(TEXT("%s: %s"), Refusal.What, *Refusal.Edit.Error));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchOutlineTest, "DreamCity.Grammar.Dck.Patch.TheOutlineIsTheTextAsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchOutlineTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	const FDreamCityDckOutline Outline = DreamCity::Dck::Outline(Crlf(KyotoText));
	TestTrue(TEXT("a clean file can be edited"), Outline.CanEdit());
	const FDreamCityDckOutlineKit* Kit = Outline.Find(KyotoPackage);
	if (!TestNotNull(TEXT("the kit"), Kit))
	{
		return false;
	}
	TArray<FString> Names;
	for (const FDreamCityDckOutlineSlot& Slot : Kit->Slots)
	{
		Names.Add(Slot.Name);
	}
	TestEqual(TEXT("its slots in order"), FString::Join(Names, TEXT(" ")), FString(TEXT("Post NorenDoor KoshiWindow ShojiPanel")));
	TestTrue(TEXT("its category"), Kit->Categories == TArray<FString>{ TEXT("Window") });
	const FDreamCityDckOutlineSlot& Post = Kit->Slots[0];
	TestTrue(TEXT("values as written"), Post.Properties.Num() == 2 && Post.Find(TEXT("Size")) && Post.Find(TEXT("Size"))->Text == TEXT("(12cm, 280cm, 12cm)") && !Post.Find(TEXT("Size"))->bString);
	TestTrue(TEXT("where they are"), Post.Line == 5 && Post.Column == 5 && Post.Find(TEXT("Pivot"))->Line == 5);
	TestNull(TEXT("what is not written is not there"), Post.Find(TEXT("Mesh")));

	const FDreamCityDckOutline Broken = DreamCity::Dck::Outline(TEXT("kit \"@a/k\" {\n    Wall { Size = (1m, ; }\n}\n"));
	TestFalse(TEXT("a file that does not parse cannot be edited"), Broken.CanEdit());
	TestTrue(TEXT("and says where"), !Broken.Problems.IsEmpty() && Broken.Problems[0].Line == 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDckPatchPivotsTest, "DreamCity.Grammar.Dck.Patch.PivotsOfSeveralSlotsAreSetInOneEdit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDckPatchPivotsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDckPatchTests;
	using namespace DreamCity::Dck;
	TestEqual(TEXT("auto"), PivotText(EDreamCityPivotAnchor::Auto, FVector(91, 280, 8)), FString(TEXT("auto")));
	TestEqual(TEXT("the minimum corner"), PivotText(EDreamCityPivotAnchor::MinCorner, FVector(91, 280, 8)), FString(TEXT("(0, 0, 0)")));
	TestEqual(TEXT("the foot's middle"), PivotText(EDreamCityPivotAnchor::BottomCenter, FVector(91, 280, 8)), FString(TEXT("(45.5cm, 0, 4cm)")));
	TestEqual(TEXT("the middle"), PivotText(EDreamCityPivotAnchor::Center, FVector(12, 280, 12)), FString(TEXT("(6cm, 140cm, 6cm)")));
	TestEqual(TEXT("a ten-thousandth of a centimetre"), PivotText(EDreamCityPivotAnchor::Center, FVector(91.43219, 0.000002, 10)), FString(TEXT("(45.7161cm, 0, 5cm)")));

	const FString Source = KyotoText;
	const FDreamCityDckResult Original = Compile(Source);
	const FDreamCityKit* Kit = CompiledKit(*this, TEXT("before"), Original, KyotoPackage);
	if (!Kit)
	{
		return false;
	}

	// Added where a slot has none, replaced where it has one; the doc comment and the aligned braces stay.
	const FString Text = Applied(*this, TEXT("bottom centre"), SetPivots(Source, *Kit, { TEXT("NorenDoor"), TEXT("KoshiWindow"), TEXT("Post") }, EDreamCityPivotAnchor::BottomCenter));
	ExpectText(*this, TEXT("three slots in one edit"), Text, Source
		.Replace(TEXT("NorenDoor   { Size = (182cm, 220cm, 6cm); }"), TEXT("NorenDoor   { Size = (182cm, 220cm, 6cm); Pivot = (91cm, 0, 3cm); }"))
		.Replace(TEXT("KoshiWindow { Size = (91cm, 280cm, 8cm); }"), TEXT("KoshiWindow { Size = (91cm, 280cm, 8cm); Pivot = (45.5cm, 0, 4cm); }")));
	const FDreamCityDckResult Pivoted = Compile(Text);
	if (const FDreamCityKit* After = CompiledKit(*this, TEXT("after"), Pivoted, KyotoPackage))
	{
		TestTrue(TEXT("the door's origin at its foot's middle"), After->Slots[After->FindSlot(TEXT("NorenDoor"))].Pivot.Equals(FVector(91, 0, 3), 1e-9));
		TestTrue(TEXT("the window's too"), After->Slots[After->FindSlot(TEXT("KoshiWindow"))].Pivot.Equals(FVector(45.5, 0, 4), 1e-9));
		TestTrue(TEXT("the post was there already"), SameSlot(After->Slots[After->FindSlot(TEXT("Post"))], Kit->Slots[Kit->FindSlot(TEXT("Post"))]));
		TestTrue(TEXT("the panel is as it was"), SameSlot(After->Slots[After->FindSlot(TEXT("ShojiPanel"))], Kit->Slots[Kit->FindSlot(TEXT("ShojiPanel"))]));
	}
	ExpectText(*this, TEXT("the middle replaces a pivot"), Applied(*this, TEXT("centre"), SetPivots(Source, *Kit, { TEXT("Post") }, EDreamCityPivotAnchor::Center)),
		Source.Replace(TEXT("Pivot = (6cm, 0, 6cm)"), TEXT("Pivot = (6cm, 140cm, 6cm)")));
	ExpectText(*this, TEXT("the corner"), Applied(*this, TEXT("corner"), SetPivots(Source, *Kit, { TEXT("Post") }, EDreamCityPivotAnchor::MinCorner)),
		Source.Replace(TEXT("Pivot = (6cm, 0, 6cm)"), TEXT("Pivot = (0, 0, 0)")));

	// auto needs a mesh to measure; a slot not in the kit cannot be set; neither half-applies.
	const FDreamCityDckEdit NoMesh = SetPivots(Source, *Kit, { TEXT("Post"), TEXT("NorenDoor") }, EDreamCityPivotAnchor::Auto);
	TestTrue(TEXT("auto without a mesh is refused"), !NoMesh.Succeeded() && NoMesh.Text.Equals(Source, ESearchCase::CaseSensitive));
	const FDreamCityDckEdit Missing = SetPivots(Source, *Kit, { TEXT("Post"), TEXT("Gate") }, EDreamCityPivotAnchor::MinCorner);
	TestTrue(TEXT("a slot not there is refused, the others left too"), !Missing.Succeeded() && Missing.Text.Equals(Source, ESearchCase::CaseSensitive));

	const FString Meshed = TEXT("kit \"@a/k\"\n{\n    Panel { Mesh = \"/Game/Kit/SM_Panel\"; Size = auto; Pivot = (0, 0, 0); } // by hand\n}\n");
	FDreamCityKit Measured;
	Measured.Name = TEXT("@a/k");
	Measured.AddSlot(TEXT("Panel"), FVector(100, 300, 4)).Mesh = TEXT("/Game/Kit/SM_Panel");
	ExpectText(*this, TEXT("auto with a mesh"), Applied(*this, TEXT("auto"), SetPivots(Meshed, Measured, { TEXT("Panel") }, EDreamCityPivotAnchor::Auto)),
		Meshed.Replace(TEXT("Pivot = (0, 0, 0)"), TEXT("Pivot = auto")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
