// Copyright DreamMoon. All Rights Reserved.

// The .dcg front end: the two example grammars, a corpus of valid sources and a street profile compile cleanly, and each
// invalid source reports the code and the position it must. Positions are 1-based line and column.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDcgParserTests
{
	using namespace DreamCityTests::Grammar;
	namespace Codes = DreamCity::GrammarCodes;

	/** Every construct of the language at least once. */
	const TCHAR* const Everything = TEXT(R"DCG(// every construct of the language, once
/* a block comment
   over two lines */
grammar Everything(Kit = "@test/kits/T", Modulus = 60cm, MinFrontage = 3m)
{
    const Storey = Kit.Wall.Size.y;
    const Half = Storey / 2 + 0.5 * 10cm - 5mm;

    /// a documented rule
    Lot when lot.inner -> extrude(3m .. 9m ~ skew(1.6)) Mass
    Lot when lot.area > 40m2 && !lot.corner || lot.frontage >= 12m -> setback(Street = 1m, Sides = 50cm, Rear = edge.wall ? 0m : 2m) extrude(lot.height) Mass
    Lot -> extrude(rand(3m, 4m)) Mass
    Mass -> taper(Top = 90%) comp(Faces) { Front: Facade  Side: Wall, Back: Wall; Party: Shared  Top: Cap  Bottom: nil }
    Facade -> split(Y, Fit = Start) "[Floor]+"
    Floor(Size = Storey) -> split(X, Override = { Bay: 1.2m }) "[Edge] <[Bay, Bay], [Bay]>* {Bay: 2, Gap: 1.5} [Edge]"
    Edge(Size = auto) -> mesh(Kit.Wall, Fit = Deform, Mirror = scope.last && scope.index != 0)
    Bay(Size = auto, Scalable) -> translate(0, 0, 5cm) mesh(Kit.Window, Fit = Center, Material = "/Game/M_Glass")
    Gap(Size = max(30cm, Half / 4, 1cm)) -> nil
    Wall when edge.Back -> offset(-10cm) poly("/Game/M_Back")
    Wall -> poly(Material = "/Game/M_Wall")
    Shared -> Brick Trim
    Brick -> poly(Material = "/Game/M_Brick")
    Trim -> size((100%, 20cm, 0.5)) poly(Material = "/Game/M_Trim")
    Cap -> size(X = 50%, Y = 2m) rotate(Z, 15deg) roof(Pitch = rand(25deg, 35deg), Overhang = lerp(20cm, 40cm, 0.5), Gable = { Side, Back }) Roof
    Roof -> { Tiles: 3, Slate: clamp(scope.size.x / 1m, 0, 2), nil: 1 }
    Tiles -> comp(Faces) { Top: Tile  Side: Gable }
    Slate -> mesh(Kit.Roofing, Fit = Tile)
    Tile -> translate(X = 1cm) mesh("/Game/SM_Tile", Fit = None, Place = 0.5, Offset = (0, 0, 1cm))
    Gable -> poly(Material = "/Game/M_Gable")
}

grammar Second { Lot -> extrude(lognormal(Median = 10m, Spread = 0.3, Clamp = (5m, 20m))) Mass  Mass -> roof(Type = Hip, Pitch = abs(-30deg)) nil }
)DCG");

	struct FInvalidCase
	{
		const TCHAR* Source;
		const TCHAR* Code;
		int32 Line;
		int32 Column;
		bool bWithKit;
	};

	const FInvalidCase InvalidCases[] =
	{
		// Lexing and parsing.
		{ TEXT("grammar G { Lot -> nil $ }"), Codes::UnknownCharacter, 1, 24, false },
		{ TEXT("grammar G(Kit = \"abc) { Lot -> nil }"), Codes::UnterminatedString, 1, 17, false },
		{ TEXT("grammar G { Lot -> nil }\n/* never closed"), Codes::UnterminatedComment, 2, 1, false },
		{ TEXT("grammar G { Lot -> extrude(3km) Mass\nMass -> nil }"), Codes::BadNumber, 1, 29, false },
		{ TEXT("grammar G { Lot -> poly(Material = \"a\\qb\") }"), Codes::BadEscape, 1, 38, false },
		{ TEXT("grammar G {\n  Lot extrude(3m) Mass\n}"), Codes::Expected, 2, 7, false },
		{ TEXT("grammar G {\n  Lot -> nil\n"), Codes::Expected, 3, 1, false },
		{ TEXT("grammar G {\n  Lot -> 3m\n}"), Codes::UnexpectedToken, 2, 10, false },
		{ TEXT("grammar G {\n  Lot -> Mass extrude(3m)\n  Mass -> nil\n}"), Codes::NothingMayFollow, 2, 15, false },
		{ TEXT("grammar G {\n  Lot -> split(X) \"[A][B\"\n  A(Size = 1m) -> nil\n  B(Size = 1m) -> nil\n}"), Codes::BadFitString, 2, 25, false },
		{ TEXT("grammar G {\n  Lot -> split(X) \"[A]x\"\n  A(Size = 1m) -> nil\n}"), Codes::BadFitString, 2, 23, false },

		// Meaning.
		{ TEXT("grammar G {\n  Lot -> Mass\n}"), Codes::UnknownSymbol, 2, 10, false },
		{ TEXT("grammar G {\n  Lot -> split(X) \"[A][Bee]\"\n  A(Size = 1m) -> nil\n}"), Codes::UnknownSymbol, 2, 24, false },
		{ TEXT("grammar G {\n  Lot -> Mass\n  Mass -> nil\n  mass -> nil\n}"), Codes::DuplicateName, 4, 3, false },
		{ TEXT("grammar G {\n  const A = 1m;\n  const A = 2m;\n  Lot -> nil\n}"), Codes::DuplicateName, 3, 9, false },
		{ TEXT("grammar G { Lot -> nil }\ngrammar G { Lot -> nil }"), Codes::DuplicateName, 2, 1, false },
		{ TEXT("grammar G {\n  Lot -> extrude(Hight) Mass\n  Mass -> nil\n}"), Codes::UnknownName, 2, 18, false },
		{ TEXT("grammar G {\n  Lot -> setback(Front = 1m) nil\n}"), Codes::UnknownArgument, 2, 18, false },
		{ TEXT("grammar G {\n  Lot -> extrude() Mass\n  Mass -> nil\n}"), Codes::MissingArgument, 2, 10, false },
		{ TEXT("grammar G {\n  Lot -> split(W) \"[A]\"\n  A(Size = 1m) -> nil\n}"), Codes::WrongArgument, 2, 16, false },
		{ TEXT("grammar G {\n  Lot -> setback(Street = 1m, Street = 2m) nil\n}"), Codes::DuplicateArgument, 2, 31, false },
		{ TEXT("grammar G {\n  Lot -> extrude(3m + 30deg) Mass\n  Mass -> nil\n}"), Codes::Dimension, 2, 21, false },
		{ TEXT("grammar G {\n  Lot -> extrude(30deg) Mass\n  Mass -> nil\n}"), Codes::Dimension, 2, 18, false },
		{ TEXT("grammar G {\n  Lot when lot.height -> nil\n}"), Codes::Dimension, 2, 12, false },
		{ TEXT("grammar G {\n  Lot -> nil\n  Lot when lot.height > 3m -> nil\n}"), Codes::UnreachableRule, 3, 3, false },
		{ TEXT("grammar G {\n  Lot -> mass\n  mass -> nil\n}"), Codes::SymbolCase, 3, 3, false },
		{ TEXT("grammar G {\n  Lot -> split(X) \"[A]*\"\n  A -> nil\n}"), Codes::MissingSize, 2, 21, false },
		{ TEXT("grammar G {\n  Lot -> split(X) \"[A]*\"\n  A(Size = auto) -> split(Y) \"[B]\"\n  B(Size = 1m) -> nil\n}"), Codes::AutoOnNonTerminal, 3, 5, false },
		{ TEXT("grammar G {\n  Lot -> nil\n  A(Size = 1m) when scope.first -> nil\n  A(Size = 2m) -> nil\n}"), Codes::ConflictingSize, 4, 5, false },
		{ TEXT("grammar G {\n  Lot -> split(X, Override = { B: 1m }) \"[A]\"\n  A(Size = 1m) -> nil\n  B -> nil\n}"), Codes::OverrideNotInPattern, 2, 32, false },
		{ TEXT("grammar G {\n  const H = lot.height;\n  Lot -> nil\n}"), Codes::NotConstant, 2, 13, false },
		{ TEXT("grammar G {\n  const H = 3m .. 4m;\n  Lot -> nil\n}"), Codes::NotConstant, 2, 16, false },
		{ TEXT("grammar G {\n  Mass -> nil\n}"), Codes::NoStartSymbol, 1, 1, false },
		{ TEXT("grammar G {\n  Lot -> extrude(3m) Mass\n  Mass -> comp(Faces) { Roof: nil }\n}"), Codes::BadComp, 3, 25, false },
		{ TEXT("grammar G {\n  Lot -> extrude(3m) Mass\n  Mass -> comp(Edges) { Front: nil }\n}"), Codes::BadComp, 3, 11, false },
		{ TEXT("grammar G { Lot -> mesh(Kit.Nope) }"), Codes::UnknownKitSlot, 1, 25, true },
		{ TEXT("grammar G {\n  Lot -> geoscript(\"x\")\n}"), Codes::Reserved, 2, 10, false },
		{ TEXT("grammar G { Lot -> mesh(Kit.Panel, Fit = Bend) }"), Codes::WrongArgument, 1, 36, false },
		{ TEXT("grammar G { Lot -> mesh(Kit.Panel, Fit = Tile, Place = 0.5) }"), Codes::WrongArgument, 1, 48, false },
		{ TEXT("grammar G { Lot -> mesh(Kit.Panel, Offset = 10cm) }"), Codes::WrongArgument, 1, 36, false },
		{ TEXT("grammar G { Lot -> mesh(Kit.Panel, Place = 2m) }"), Codes::Dimension, 1, 44, false },
		{ TEXT("import \"@x/y.dcg\";\ngrammar G { Lot -> nil }"), Codes::ImportNotResolved, 1, 1, false },

		// Street profiles.
		{ TEXT("profile P {\n  Lot -> nil\n}"), Codes::NoStartSymbol, 1, 1, false },
		{ TEXT("profile P {\n  Section -> extrude(lot.height) M\n  M -> nil\n}"), Codes::NotConstant, 2, 22, false },
		{ TEXT("grammar G {\n  Lot -> extrude(road.width) M\n  M -> nil\n}"), Codes::NotConstant, 2, 18, false },
		{ TEXT("profile P {\n  Section -> extrude(road.wide) M\n  M -> nil\n}"), Codes::UnknownName, 2, 22, false },
		{ TEXT("profile P {\n  Section -> roof(Type = Flat) nil\n}"), Codes::NotInProfile, 2, 14, false },
		{ TEXT("profile P {\n  Section -> poly(Material = \"x\")\n}"), Codes::NotInProfile, 2, 14, false },
		{ TEXT("profile P(Align = Middle) { Section -> nil }"), Codes::WrongArgument, 1, 11, false },
		{ TEXT("profile P(MinFrontage = 3m) { Section -> nil }"), Codes::UnknownArgument, 1, 11, false },
		{ TEXT("profile P(MinWidth = 30deg) { Section -> nil }"), Codes::Dimension, 1, 22, false },
		{ TEXT("grammar P { Lot -> nil }\nprofile P { Section -> nil }"), Codes::DuplicateName, 2, 1, false },
	};

	/** A street profile with every part of its header, reading the road. */
	const TCHAR* const Profile = TEXT(R"DCG(profile Road_City(Kit = "@test/kits/Street", Align = Left, MinWidth = 8.41m, Reverse = true)
{
    Section -> split(X) "[Walk][Road][Walk]"
    Walk(Size = road.sidewalk) -> split(Y) "[Gap][Lamp]*"
    Road(Size = road.width, Scalable) -> nil
    Gap(Size = road.length / max(road.lanes, 1) / 10, Scalable) -> nil
    Lamp(Size = 1m) when road.layer == 0 && road.median > 0 && road.forward + road.backward > 1 -> mesh(Kit.Lamp, Place = 0.2, Offset = (0, 0, 1cm))
    Lamp -> nil
}

grammar Plain { Lot -> nil }
)DCG");
}

using namespace DreamCityDcgParserTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDcgExamplesTest, "DreamCity.Grammar.Parser.TheKyotoAndNYTowerExamplesCompile",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDcgExamplesTest::RunTest(const FString& Parameters)
{
	FString Kyoto;
	FString Tower;
	if (!LoadSource(*this, TEXT("Kyoto.dcg"), Kyoto) || !LoadSource(*this, TEXT("NY_Tower.dcg"), Tower))
	{
		return false;
	}

	// Checked against the kits they are written for, so every kit reference is known to resolve.
	const FDreamCityKit KyotoPieces = KyotoKit();
	const FDreamCityDcgResult KyotoResult = DreamCity::Dcg::Compile(Kyoto, TEXT("Kyoto.dcg"), &KyotoPieces);
	TestEqual(TEXT("Kyoto compiles without any diagnostic"), DescribeDiagnostics(KyotoResult.Diagnostics), FString(TEXT("(no diagnostics)")));
	const FDreamCityKit TowerPieces = NyKit();
	const FDreamCityDcgResult TowerResult = DreamCity::Dcg::Compile(Tower, TEXT("NY_Tower.dcg"), &TowerPieces);
	TestEqual(TEXT("NY_Tower compiles without any diagnostic"), DescribeDiagnostics(TowerResult.Diagnostics), FString(TEXT("(no diagnostics)")));

	const FDreamCityGrammarIR* KyotoGrammar = KyotoResult.Find(TEXT("Kyoto"));
	if (TestNotNull(TEXT("Kyoto"), KyotoGrammar))
	{
		const FDreamCityGrammarIR& Grammar = *KyotoGrammar;
		TestEqual(TEXT("Kyoto's symbols"), Grammar.Symbols.Num(), 15);
		TestEqual(TEXT("Kyoto's rules"), Grammar.Rules.Num(), 16);
		TestEqual(TEXT("a lot starts as Lot"), Grammar.Symbols[Grammar.Start].Name, FName(TEXT("Lot")));
		TestEqual(TEXT("the kit is the header's"), Grammar.Kit, FString(TEXT("@dreamcity/kits/Kyoto_A")));
		TestEqual(TEXT("Modulus = 91cm"), Grammar.Modulus, 91.0);

		const FDreamCityGrammarSymbol& Lattice = Grammar.Symbols[Grammar.FindSymbol(TEXT("Lattice"))];
		TestTrue(TEXT("Lattice is Size = auto"), Lattice.bSizeAuto);
		TestTrue(TEXT("Lattice is Scalable"), Lattice.bScalable);
		TestEqual(TEXT("Lattice measures the window"), Lattice.AutoSlot, FName(TEXT("KoshiWindow")));
		const FDreamCityGrammarSymbol& Shop = Grammar.Symbols[Grammar.FindSymbol(TEXT("Shop"))];
		TestTrue(TEXT("Shop's size is the const FloorH"), Grammar.Expressions.IsValidIndex(Shop.Size) && Grammar.Expressions[Shop.Size].Op == EDreamCityExprOp::Const);

		const FDreamCityGrammarRule& Mass = Grammar.Rules[Grammar.Symbols[Grammar.FindSymbol(TEXT("Mass"))].Rules[0]];
		TestEqual(TEXT("Mass ends in comp"), Mass.Tail, EDreamCityRuleTail::Comp);
		TestEqual(TEXT("Front faces become Facade"), Mass.Comp.Successors[static_cast<int32>(EDreamCityFaceCategory::Front)], Grammar.FindSymbol(TEXT("Facade")));
		TestFalse(TEXT("Kyoto says nothing about shared walls"), Mass.Comp.bPartyMentioned);

		const FDreamCityGrammarSymbol& RoofBase = Grammar.Symbols[Grammar.FindSymbol(TEXT("RoofBase"))];
		TestEqual(TEXT("RoofBase has two rules"), RoofBase.Rules.Num(), 2);
		TestTrue(TEXT("the first is conditional"), Grammar.Rules[RoofBase.Rules[0]].Condition != INDEX_NONE);
		const FDreamCityGrammarOp& Gable = Grammar.Rules[RoofBase.Rules[1]].Ops[0];
		TestEqual(TEXT("the second roofs"), Gable.Kind, EDreamCityOpKind::Roof);
		TestEqual(TEXT("Type = Gable makes the Side edges gables"), Gable.Flags, 1 << static_cast<int32>(EDreamCityFaceCategory::Side));
	}

	const FDreamCityGrammarIR* TowerGrammar = TowerResult.Find(TEXT("NY_Tower"));
	if (TestNotNull(TEXT("NY_Tower"), TowerGrammar))
	{
		const FDreamCityGrammarIR& Grammar = *TowerGrammar;
		const FDreamCityGrammarRule& Wall = Grammar.Rules[Grammar.Symbols[Grammar.FindSymbol(TEXT("Wall"))].Rules[0]];
		TestEqual(TEXT("the main grammar is pasted verbatim"), Wall.Split.Pattern.Text, FString(TEXT("[L00][L01][L02][L03][L04][L05][L06]*[L07][L08][L09]*[L10][L20]")));
		TestEqual(TEXT("twelve levels"), Wall.Split.Pattern.Symbols.Num(), 12);
		TestEqual(TEXT("split(Y)"), Wall.Split.Axis, EDreamCityAxis::Y);
		const FDreamCityGrammarRule& Cornice = Grammar.Rules[Grammar.Symbols[Grammar.FindSymbol(TEXT("L10"))].Rules[0]];
		TestEqual(TEXT("L10 fits by pitch"), Cornice.Split.Fit, EDreamCityFitMode::Pitch);
		const FDreamCityGrammarSymbol& Level0 = Grammar.Symbols[Grammar.FindSymbol(TEXT("L00"))];
		TestTrue(TEXT("L00 is 480cm"), Grammar.Expressions.IsValidIndex(Level0.Size) && Grammar.Expressions[Level0.Size].Value == 480.0);
		const FDreamCityGrammarRule& Corner = Grammar.Rules[Grammar.Symbols[Grammar.FindSymbol(TEXT("L00_LC"))].Rules[0]];
		TestTrue(TEXT("the last corner mirrors"), Corner.Terminal.Mirror != INDEX_NONE);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDcgValidCorpusTest, "DreamCity.Grammar.Parser.EveryConstructCompilesWithoutDiagnostics",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDcgValidCorpusTest::RunTest(const FString& Parameters)
{
	const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Everything, TEXT("Everything.dcg"));
	TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Result.Diagnostics), FString(TEXT("(no diagnostics)")));
	TestEqual(TEXT("two grammars in one file"), Result.Grammars.Num(), 2);

	const FDreamCityGrammarIR* Grammar = Result.Find(TEXT("Everything"));
	if (!TestNotNull(TEXT("Everything"), Grammar))
	{
		return false;
	}
	TestEqual(TEXT("MinFrontage = 3m"), Grammar->MinFrontage, 300.0);
	const FDreamCityGrammarRule& Mass = Grammar->Rules[Grammar->Symbols[Grammar->FindSymbol(TEXT("Mass"))].Rules[0]];
	TestTrue(TEXT("Party is mentioned"), Mass.Comp.bPartyMentioned);
	TestEqual(TEXT("Bottom: nil builds nothing"), Mass.Comp.Successors[static_cast<int32>(EDreamCityFaceCategory::Bottom)], INDEX_NONE);
	const FDreamCityGrammarRule& Shared = Grammar->Rules[Grammar->Symbols[Grammar->FindSymbol(TEXT("Shared"))].Rules[0]];
	TestEqual(TEXT("two parallel successors"), Shared.Successors.Num(), 2);
	const FDreamCityGrammarRule& Roof = Grammar->Rules[Grammar->Symbols[Grammar->FindSymbol(TEXT("Roof"))].Rules[0]];
	TestEqual(TEXT("a weighted successor with nil"), Roof.Tail, EDreamCityRuleTail::Weighted);
	TestEqual(TEXT("three entries"), Roof.Successors.Num(), 3);
	TestEqual(TEXT("the third is nil"), Roof.Successors[2].Symbol, INDEX_NONE);
	const FDreamCityGrammarRule& Cap = Grammar->Rules[Grammar->Symbols[Grammar->FindSymbol(TEXT("Cap"))].Rules[0]];
	TestEqual(TEXT("Cap runs three operators"), Cap.Ops.Num(), 3);
	TestEqual(TEXT("size(X = 50%) is a factor, Y = 2m a length"), Cap.Ops[0].Flags, 1);
	TestEqual(TEXT("Gable = { Side, Back }"), Cap.Ops[2].Flags, (1 << static_cast<int32>(EDreamCityFaceCategory::Side)) | (1 << static_cast<int32>(EDreamCityFaceCategory::Back)));
	const FDreamCityGrammarRule& Floor = Grammar->Rules[Grammar->Symbols[Grammar->FindSymbol(TEXT("Floor"))].Rules[0]];
	TestEqual(TEXT("Floor's string names Edge, Bay and Gap"), Floor.Split.Pattern.Symbols.Num(), 3);
	TestTrue(TEXT("Bay is overridden"), Floor.Split.Overrides.IsValidIndex(1) && Floor.Split.Overrides[1] != INDEX_NONE);
	const FDreamCityGrammarRule& Tile = Grammar->Rules[Grammar->Symbols[Grammar->FindSymbol(TEXT("Tile"))].Rules[0]];
	TestTrue(TEXT("Tile is placed halfway across and moved up"), Tile.Terminal.Place != INDEX_NONE && Tile.Terminal.Offset.Num() == 3);
	const FDreamCityGrammarRule& Edge = Grammar->Rules[Grammar->Symbols[Grammar->FindSymbol(TEXT("Edge"))].Rules[0]];
	TestEqual(TEXT("Edge's piece is bent along a curved scope"), Edge.Terminal.Fit, EDreamCityMeshFit::Deform);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDcgProfileTest, "DreamCity.Grammar.Parser.AProfileCompilesAsAGrammarDoesAndReadsTheRoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDcgProfileTest::RunTest(const FString& Parameters)
{
	const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Profile, TEXT("Profile.dcg"));
	TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Result.Diagnostics), FString(TEXT("(no diagnostics)")));
	TestEqual(TEXT("a profile and a grammar in one file"), Result.Grammars.Num(), 2);
	const FDreamCityGrammarIR* Road = Result.Find(TEXT("Road_City"));
	const FDreamCityGrammarIR* Plain = Result.Find(TEXT("Plain"));
	if (!TestNotNull(TEXT("Road_City"), Road) || !TestNotNull(TEXT("Plain"), Plain))
	{
		return false;
	}
	TestTrue(TEXT("Road_City is a profile, Plain a grammar"), Road->bProfile && !Plain->bProfile);
	TestEqual(TEXT("its kit"), Road->Kit, FString(TEXT("@test/kits/Street")));
	TestEqual(TEXT("Align = Left"), Road->Align, EDreamCityProfileAlign::Left);
	TestEqual(TEXT("MinWidth = 8.41m"), Road->MinWidth, 841.0, 1e-9);
	TestTrue(TEXT("Reverse = true"), Road->bReverse);
	TestEqual(TEXT("it starts from Section"), Road->Start, Road->FindSymbol(TEXT("Section")));
	TArray<FString> Read;
	for (const FDreamCityExprNode& Node : Road->Expressions)
	{
		if (Node.Op == EDreamCityExprOp::RoadValue)
		{
			Read.Add(Node.Name.ToString());
		}
	}
	TestEqual(TEXT("it reads the road"), FString::Join(Read, TEXT(" ")), FString(TEXT("sidewalk width length lanes layer median forward backward")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDcgUnitsTest, "DreamCity.Grammar.Parser.UnitsFoldToCentimetresDegreesAndFractions",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDcgUnitsTest::RunTest(const FString& Parameters)
{
	const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(TEXT(
		"grammar U { const A = 3.2m; const B = 40cm; const C = 5mm; const D = 30deg; const E = 400m2; const F = 10%; const G = 7; Lot -> nil }"));
	const FDreamCityGrammarIR* Grammar = Result.Find(TEXT("U"));
	if (!TestFalse(TEXT("compiles"), Result.HasErrors()) || !TestNotNull(TEXT("grammar U"), Grammar))
	{
		return false;
	}
	const TArray<double> Expected = { 320.0, 40.0, 0.5, 30.0, 4000000.0, 0.1, 7.0 };
	if (!TestEqual(TEXT("seven consts"), Grammar->Consts.Num(), Expected.Num()))
	{
		return false;
	}
	for (int32 Index = 0; Index < Expected.Num(); ++Index)
	{
		const FDreamCityExprNode& Node = Grammar->Expressions[Grammar->Consts[Index].Value];
		TestEqual(FString::Printf(TEXT("const %s"), *Grammar->Consts[Index].Name.ToString()), Node.Value, Expected[Index]);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDcgInvalidCorpusTest, "DreamCity.Grammar.Parser.InvalidSourcesReportTheirCodeAndPosition",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDcgInvalidCorpusTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = KyotoKit();
	for (const FInvalidCase& Case : InvalidCases)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Case.Source, TEXT("Case.dcg"), Case.bWithKit ? &Kit : nullptr);
		if (!HasDiagnostic(Result.Diagnostics, Case.Code, Case.Line, Case.Column))
		{
			AddError(FString::Printf(TEXT("Expected %s at %d:%d for\n%s\nbut got\n%s"), Case.Code, Case.Line, Case.Column, Case.Source, *DescribeDiagnostics(Result.Diagnostics)));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
