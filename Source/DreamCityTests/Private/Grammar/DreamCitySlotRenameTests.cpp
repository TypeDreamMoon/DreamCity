// Copyright DreamMoon. All Rights Reserved.

// Renaming a slot everywhere: the .dck's slot and categories, and every Kit.<Slot> of the grammars and profiles built
// from the kit, each name replaced where the parser says it stands and nothing else of any file changed. Grammars of
// other kits are left alone; a name that would clash, in the kit or in a grammar, is refused.

#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCompiler.h"
#include "DreamCitySlotRename.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySlotRenameTests
{
	const TCHAR* const KyotoPackage = TEXT("@dreamcity/kits/Kyoto_A");

	const TCHAR* const KitText = TEXT(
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

	/** Built from the kit: a const and a terminal name the slot, the terminal in another case; a comment and a path do
	 *  not. */
	const TCHAR* const KyotoGrammar = TEXT(
		"// Kyoto: storeys of lattices between posts.\n"
		"grammar Kyoto(Kit = \"@dreamcity/kits/Kyoto_A\", Modulus = 91cm)\n"
		"{\n"
		"    const FloorH = Kit.KoshiWindow.Size.y;   // as tall as the lattice window measures\n"
		"\n"
		"    Lot    -> extrude(lot.height) Mass\n"
		"    Mass   -> comp(Faces) { Front: Facade  Side: Sign }\n"
		"    Facade -> split(Y) \"[Koshi]+\"\n"
		"    Koshi(Size = FloorH) -> split(X) \"[Post][Lattice]+[Post]\"\n"
		"    Post(Size = auto)    -> mesh(Kit.Post)\n"
		"    /// Kit.KoshiWindow in a comment stays as it is.\n"
		"    Lattice(Size = auto, Scalable) -> mesh(Kit.koshiwindow, Fit = Stretch)\n"
		"    Sign   -> mesh(\"/Game/Kit.KoshiWindow\")\n"
		"}\n");

	/** A grammar of another kit naming a slot of the same name, and a profile of this kit. */
	const TCHAR* const MixedGrammars = TEXT(
		"grammar Other(Kit = \"@studio/kits/Other\")\n"
		"{\n"
		"    Lot  -> extrude(3m) Mass\n"
		"    Mass -> comp(Faces) { Front: Wall }\n"
		"    Wall -> mesh(Kit.KoshiWindow)\n"
		"}\n"
		"\n"
		"profile Lane(Kit = \"@dreamcity/kits/Kyoto_A\")\n"
		"{\n"
		"    Section -> split(X) \"[Edge]*\"\n"
		"    Edge(Size = auto) -> mesh(Kit.KoshiWindow)\n"
		"}\n");

	/** Only grammars of another kit. */
	const TCHAR* const OtherGrammar = TEXT(
		"grammar Elsewhere(Kit = \"@studio/kits/Other\")\n"
		"{\n"
		"    Lot -> mesh(Kit.KoshiWindow)\n"
		"}\n");

	FString Crlf(const FString& Text)
	{
		return Text.Replace(TEXT("\n"), TEXT("\r\n"));
	}

	TArray<FDreamCitySourceFile> Grammars(const FString& Kyoto = KyotoGrammar, const FString& Mixed = MixedGrammars, const FString& Other = OtherGrammar)
	{
		return { { TEXT("grammars/Kyoto.dcg"), Kyoto }, { TEXT("grammars/Mixed.dcg"), Mixed }, { TEXT("grammars/Other.dcg"), Other } };
	}

	const FDreamCityRenamedFile* FindFile(const FDreamCitySlotRename& Rename, const TCHAR* Path)
	{
		return Rename.Files.FindByPredicate([Path](const FDreamCityRenamedFile& File) { return File.Path == Path; });
	}

	/** Where Offset falls, counted as an editor counts: lines and columns from 1. */
	FIntPoint LineAndColumn(const FString& Text, const int32 Offset)
	{
		FIntPoint At(1, 1);
		for (int32 Index = 0; Index < Offset; ++Index)
		{
			At = Text[Index] == TEXT('\n') ? FIntPoint(At.X + 1, 1) : FIntPoint(At.X, At.Y + 1);
		}
		return At;
	}

	/** Every span names Slot, without case, at the line and column of its offset. */
	void ExpectSpans(FAutomationTestBase& Test, const TCHAR* What, const FString& Text, const TArray<FDreamCityTextSpan>& Spans, const TCHAR* Slot)
	{
		for (const FDreamCityTextSpan& Span : Spans)
		{
			const FIntPoint At = LineAndColumn(Text, Span.Offset);
			Test.TestTrue(FString::Printf(TEXT("%s: %d:%d names %s"), What, Span.Line, Span.Column, Slot),
				Text.Mid(Span.Offset, Span.Length).Equals(Slot, ESearchCase::IgnoreCase) && At == FIntPoint(Span.Line, Span.Column));
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySlotReferencesTest, "DreamCity.Grammar.Dck.Rename.GrammarsBuiltFromTheKitNameItsSlots",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySlotReferencesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySlotRenameTests;
	using DreamCity::Dcg::FindSlotReferences;
	const FString Kyoto = KyotoGrammar;
	const TArray<FDreamCityTextSpan> InKyoto = FindSlotReferences(Kyoto, KyotoPackage, TEXT("KoshiWindow"));
	TestEqual(TEXT("the const and the terminal, not the comment or the path"), InKyoto.Num(), 2);
	ExpectSpans(*this, TEXT("Kyoto"), Kyoto, InKyoto, TEXT("KoshiWindow"));
	TestTrue(TEXT("in source order"), InKyoto.Num() == 2 && InKyoto[0].Line == 4 && InKyoto[0].Column == 24 && InKyoto[1].Line == 12);

	const FString Mixed = MixedGrammars;
	const TArray<FDreamCityTextSpan> InMixed = FindSlotReferences(Mixed, KyotoPackage, TEXT("KoshiWindow"));
	TestTrue(TEXT("the profile of the kit, not the grammar of another"), InMixed.Num() == 1 && InMixed[0].Line == 11);
	ExpectSpans(*this, TEXT("Mixed"), Mixed, InMixed, TEXT("KoshiWindow"));
	TestEqual(TEXT("a kit's package is compared without case"), FindSlotReferences(Mixed, TEXT("@DreamCity/Kits/kyoto_a"), TEXT("KoshiWindow")).Num(), 1);
	TestTrue(TEXT("a grammar of another kit names nothing of this one"), FindSlotReferences(OtherGrammar, KyotoPackage, TEXT("KoshiWindow")).IsEmpty());

	TArray<FDreamCityDiagnostic> Problems;
	const TArray<FDreamCityTextSpan> Broken = FindSlotReferences(TEXT("grammar G(Kit = \"@dreamcity/kits/Kyoto_A\") { Lot -> mesh(Kit.KoshiWindow\n"), KyotoPackage, TEXT("KoshiWindow"), &Problems);
	TestTrue(TEXT("a file that does not parse names nothing, and says why"), Broken.IsEmpty() && !Problems.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySlotRenameTest, "DreamCity.Grammar.Dck.Rename.RenamingASlotRenamesItInTheGrammarsOfItsKit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySlotRenameTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySlotRenameTests;
	using DreamCity::Dck::RenameSlotEverywhere;
	const FDreamCitySourceFile Kit{ TEXT("kits/Kyoto_A.dck"), KitText };
	const FDreamCitySlotRename Rename = RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi"), Grammars());
	if (!TestTrue(TEXT("renamed"), Rename.Succeeded()))
	{
		AddError(Rename.Error);
		return false;
	}
	TestEqual(TEXT("the kit and the two files that name the slot"), Rename.Files.Num(), 3);
	TestEqual(TEXT("names changed"), Rename.Count(), 5);

	const FDreamCityRenamedFile* Dck = FindFile(Rename, TEXT("kits/Kyoto_A.dck"));
	const FDreamCityRenamedFile* Kyoto = FindFile(Rename, TEXT("grammars/Kyoto.dcg"));
	const FDreamCityRenamedFile* Mixed = FindFile(Rename, TEXT("grammars/Mixed.dcg"));
	TestNull(TEXT("a file of another kit is not among what changes"), FindFile(Rename, TEXT("grammars/Other.dcg")));
	if (!TestNotNull(TEXT("the kit"), Dck) || !TestNotNull(TEXT("Kyoto"), Kyoto) || !TestNotNull(TEXT("Mixed"), Mixed))
	{
		return false;
	}
	TestTrue(TEXT("the kit first"), Rename.Files[0].Path == Kit.Path);
	TestEqual(TEXT("the slot and its category entry, the brace where it was"), Dck->Text,
		FString(KitText).Replace(TEXT("    KoshiWindow {"), TEXT("    Koshi       {")).Replace(TEXT("{ KoshiWindow: 3"), TEXT("{ Koshi: 3")));
	TestEqual(TEXT("the kit's names"), Dck->Names.Num(), 2);
	ExpectSpans(*this, TEXT("kit"), KitText, Dck->Names, TEXT("KoshiWindow"));
	TestEqual(TEXT("each Kit.KoshiWindow of the grammar, whatever its case, and nothing else"), Kyoto->Text,
		FString(KyotoGrammar).Replace(TEXT("= Kit.KoshiWindow.Size.y"), TEXT("= Kit.Koshi.Size.y")).Replace(TEXT("mesh(Kit.koshiwindow,"), TEXT("mesh(Kit.Koshi,")));
	TestEqual(TEXT("the profile of the kit, not the grammar of another"), Mixed->Text,
		FString(MixedGrammars).Replace(TEXT("Edge(Size = auto) -> mesh(Kit.KoshiWindow)"), TEXT("Edge(Size = auto) -> mesh(Kit.Koshi)")));

	// What is renamed still means the same: the grammar compiles against the renamed kit as it did against the old.
	const FDreamCityDckResult Before = DreamCity::Dck::Compile(KitText);
	const FDreamCityDckResult After = DreamCity::Dck::Compile(Dck->Text);
	const FDreamCityKit* OldKit = Before.Find(KyotoPackage);
	const FDreamCityKit* NewKit = After.Find(KyotoPackage);
	if (TestNotNull(TEXT("the kit compiles"), OldKit) && TestNotNull(TEXT("the renamed kit compiles"), NewKit))
	{
		TestFalse(TEXT("the grammar against the kit"), DreamCity::Dcg::Compile(KyotoGrammar, TEXT("Kyoto.dcg"), OldKit).HasErrors());
		TestFalse(TEXT("the renamed grammar against the renamed kit"), DreamCity::Dcg::Compile(Kyoto->Text, TEXT("Kyoto.dcg"), NewKit).HasErrors());
		TestTrue(TEXT("the old name is gone from the grammar"), DreamCity::Dcg::Compile(KyotoGrammar, TEXT("Kyoto.dcg"), NewKit).HasErrors());
	}

	// Line endings are the files' own.
	const FDreamCitySlotRename Windows = RenameSlotEverywhere({ Kit.Path, Crlf(KitText) }, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi"),
		Grammars(Crlf(KyotoGrammar), Crlf(MixedGrammars), Crlf(OtherGrammar)));
	TestTrue(TEXT("\"\\r\\n\" stays \"\\r\\n\""), Windows.Succeeded() && Windows.Files.Num() == 3
		&& Windows.Files[0].Text.Equals(Crlf(Dck->Text), ESearchCase::CaseSensitive) && Windows.Files[1].Text.Equals(Crlf(Kyoto->Text), ESearchCase::CaseSensitive)
		&& Windows.Files[2].Text.Equals(Crlf(Mixed->Text), ESearchCase::CaseSensitive));

	// A new case of the same name is a rename, and clashes with nothing.
	const FDreamCitySlotRename Case = RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshiwindow"), Grammars());
	TestTrue(TEXT("a new case"), Case.Succeeded() && Case.Count() == 5);

	// The name it has already changes nothing.
	const FDreamCitySlotRename Same = RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("KoshiWindow"), Grammars());
	TestTrue(TEXT("the same name changes nothing"), Same.Succeeded() && Same.Files.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySlotRenameRefusedTest, "DreamCity.Grammar.Dck.Rename.NamesThatClashAreRefused",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySlotRenameRefusedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySlotRenameTests;
	using DreamCity::Dck::RenameSlotEverywhere;
	const FDreamCitySourceFile Kit{ TEXT("kits/Kyoto_A.dck"), KitText };
	const FString NamesKoshi = FString(KyotoGrammar).Replace(TEXT("mesh(Kit.Post)"), TEXT("mesh(Kit.Koshi)"));
	const FString Broken = FString(KyotoGrammar).Replace(TEXT("split(Y) \"[Koshi]+\""), TEXT("split(Y \"[Koshi]+\""));
	struct FRefusal
	{
		const TCHAR* What;
		FDreamCitySlotRename Rename;
	};
	const FRefusal Refusals[] =
	{
		{ TEXT("onto another slot"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("ShojiPanel"), Grammars()) },
		{ TEXT("onto a category"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("window"), Grammars()) },
		{ TEXT("to no name"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi Window"), Grammars()) },
		{ TEXT("a slot not there"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("Gate"), TEXT("Torii"), Grammars()) },
		{ TEXT("a name a grammar of the kit already uses"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi"), Grammars(NamesKoshi)) },
		{ TEXT("a grammar of the kit that does not parse"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi"), Grammars(Broken)) },
	};
	for (const FRefusal& Refusal : Refusals)
	{
		TestTrue(FString::Printf(TEXT("%s: refused with a reason, nothing changed"), Refusal.What), !Refusal.Rename.Succeeded() && Refusal.Rename.Files.IsEmpty());
		AddInfo(FString::Printf(TEXT("%s: %s"), Refusal.What, *Refusal.Rename.Error));
	}
	TestTrue(TEXT("the clash says where"), Refusals[4].Rename.Error.Contains(TEXT("grammars/Kyoto.dcg")) && Refusals[4].Rename.Error.Contains(TEXT("Kit.Koshi")));

	// What another kit's grammars name, or a broken file that does not mention the kit, is no business of this one.
	const FString OtherNamesKoshi = FString(OtherGrammar).Replace(TEXT("Kit.KoshiWindow"), TEXT("Kit.Koshi"));
	const FString OtherBroken = TEXT("grammar Elsewhere(Kit = \"@studio/kits/Other\") { Lot -> mesh(Kit.Koshi\n");
	TestTrue(TEXT("another kit's grammar may name the new name"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi"),
		Grammars(KyotoGrammar, MixedGrammars, OtherNamesKoshi)).Succeeded());
	TestTrue(TEXT("a broken file of another kit is passed over"), RenameSlotEverywhere(Kit, KyotoPackage, TEXT("KoshiWindow"), TEXT("Koshi"),
		Grammars(KyotoGrammar, MixedGrammars, OtherBroken)).Succeeded());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
