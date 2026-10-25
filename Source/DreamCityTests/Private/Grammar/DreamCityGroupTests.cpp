// Copyright DreamMoon. All Rights Reserved.

// A group, Name { rules }, holds the rules of its own symbols: a rule reads a name in its own symbol's group first, then in
// the groups it is written in, inner first, then at the grammar's top, so two groups may each have a Cell of their own.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGroupTests
{
	using namespace DreamCityTests::Grammar;

	/** Two floors, each with a Cell of its own, and a top-level Cell of the grammar's. */
	const TCHAR* const GroupSource = TEXT(R"DCG(grammar Floors
{
    Lot -> extrude(8m) split(Z) "[L00][L01][Cap]"
    L00(Size = 3m) -> split(X) "[Cell]*"
    L00 {
        Cell(Size = 2m, Scalable) -> poly(Material = "ground")
    }
    L01(Size = 4m, Scalable) -> split(X) "[Cell]*"
    L01 {
        Cell(Size = 3m, Scalable) -> Pane
        Pane(Size = 1m, Scalable) -> poly(Material = "upper")
    }
    Cap(Size = 1m) -> split(X) "[Cell][L01.Pane]"
    Cell(Size = 1m, Scalable) -> poly(Material = "top")
}
)DCG");

	int32 Count(const FDreamCityGrammarOutput& Output, const TCHAR* Material)
	{
		int32 Found = 0;
		for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			Found += Polygon.Material == FName(Material) ? 1 : 0;
		}
		return Found;
	}

	bool Fails(const TCHAR* Text)
	{
		return DreamCity::Dcg::Compile(Text, TEXT("Bad.dcg")).HasErrors();
	}
}

using namespace DreamCityGroupTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroupTest, "DreamCity.Grammar.Groups.ARuleReadsItsOwnGroupsSymbolsFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroupTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Floors;
	if (!CompileGrammar(*this, GroupSource, TEXT("Floors"), Floors))
	{
		return false;
	}
	TArray<FString> Names;
	for (const FDreamCityGrammarSymbol& Symbol : Floors.Symbols)
	{
		Names.Add(Symbol.Name.ToString());
	}
	TestTrue(FString::Printf(TEXT("each group's symbols qualified by it (%s)"), *FString::Join(Names, TEXT(", "))),
		Names.Contains(TEXT("L00.Cell")) && Names.Contains(TEXT("L01.Cell")) && Names.Contains(TEXT("L01.Pane")) && Names.Contains(TEXT("Cell")));

	// The ground floor's cells its own, the upper floor's its own -- each reaching Pane in its group -- and the cap's the
	// grammar's, beside one named by its group.
	const FDreamCityKit NoKit;
	const FDreamCityGrammarOutput Out = ExpandForTest(MakeRectLot(TEXT("Floors"), FVector2D(0, 0), 0.0, 1200.0, 1000.0, 700.0), Floors, NoKit);
	TestTrue(FString::Printf(TEXT("ground cells (%d)"), Count(Out, TEXT("ground"))), Count(Out, TEXT("ground")) > 0);
	TestTrue(FString::Printf(TEXT("upper cells and the cap's pane (%d)"), Count(Out, TEXT("upper"))), Count(Out, TEXT("upper")) > 0);
	TestTrue(FString::Printf(TEXT("the cap's own cell, the grammar's (%d)"), Count(Out, TEXT("top"))), Count(Out, TEXT("top")) > 0);

	// A name no group it is read in holds is not found; a const belongs to the grammar.
	TestTrue(TEXT("Pane is L01's, not the grammar's"), Fails(TEXT("grammar G\n{\n    Lot -> Pane\n    L01 {\n        Pane -> nil\n    }\n}\n")));
	TestTrue(TEXT("a const in a group"), Fails(TEXT("grammar G\n{\n    Lot -> nil\n    L01 {\n        const W = 2m;\n        Pane -> nil\n    }\n}\n")));
	TestFalse(TEXT("groups in groups"), Fails(TEXT("grammar G\n{\n    Lot -> A\n    A -> B\n    A {\n        B -> C\n        B {\n            C -> nil\n        }\n    }\n}\n")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
