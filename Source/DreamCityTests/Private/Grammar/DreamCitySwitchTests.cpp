// Copyright DreamMoon. All Rights Reserved.

// A switch picks one of its cases as the first of the rules with when it stands for would, and grows what they would to
// the bit; its subject cannot draw, being read for each case.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySwitchTests
{
	using namespace DreamCityTests::Grammar;

	/** A building by its lot's area, written with a switch and with the rules it stands for; and by its height, with a
	 *  switch whose cases are conditions of their own. */
	const TCHAR* const SwitchSource = TEXT(R"DCG(grammar Switched
{
    Lot  -> extrude(lot.height) Mass
    Mass -> switch (lot.area) {
        case < 200m2: Small
        case < 800m2: comp(Faces) { Front: Medium  Side: Medium  Back: Medium }
        else: Large
    }
    Small  -> poly(Material = "small")
    Medium -> poly(Material = "medium")
    Large  -> poly(Material = "large")
}

grammar Written
{
    Lot  -> extrude(lot.height) Mass
    Mass when lot.area < 200m2 -> Small
    Mass when lot.area < 800m2 -> comp(Faces) { Front: Medium  Side: Medium  Back: Medium }
    Mass -> Large
    Small  -> poly(Material = "small")
    Medium -> poly(Material = "medium")
    Large  -> poly(Material = "large")
}

grammar Tall
{
    Lot when lot.height > 1m -> switch {
        case lot.height > 30m: extrude(lot.height) High
        case lot.frontage > 20m: extrude(lot.height) Wide
    }
    Lot -> extrude(lot.height) Plain
    High  -> poly(Material = "high")
    Wide  -> poly(Material = "wide")
    Plain -> poly(Material = "plain")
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

using namespace DreamCitySwitchTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySwitchTest, "DreamCity.Grammar.Switch.ACaseIsTheFirstRuleItsConditionWouldPick",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySwitchTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Switched;
	FDreamCityGrammarIR Written;
	FDreamCityGrammarIR Tall;
	if (!CompileGrammar(*this, SwitchSource, TEXT("Switched"), Switched) || !CompileGrammar(*this, SwitchSource, TEXT("Written"), Written) || !CompileGrammar(*this, SwitchSource, TEXT("Tall"), Tall))
	{
		return false;
	}
	const FDreamCityKit NoKit;
	// 100, 400 and 1200 m2: one case each, grown to the bit as the rules with when grow it.
	const TCHAR* const Expected[] = { TEXT("small"), TEXT("medium"), TEXT("large") };
	const double Sides[] = { 1000.0, 2000.0, 3464.0 };
	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FDreamCityLot Lot = MakeRectLot(FString::Printf(TEXT("Lot%d"), Index), FVector2D(0, 0), 0.0, Sides[Index], Sides[Index], 900.0);
		const FDreamCityGrammarOutput Out = ExpandForTest(Lot, Switched, NoKit);
		TestTrue(FString::Printf(TEXT("a %.0f m2 lot takes the %s case"), Sides[Index] * Sides[Index] / 1e4, Expected[Index]), Count(Out, Expected[Index]) > 0 && Out.Polygons.Num() == Count(Out, Expected[Index]));
		FString Difference;
		TestTrue(FString::Printf(TEXT("as the rules with when grow it (%s)"), *Difference), AreBitIdentical(Out, ExpandForTest(Lot, Written, NoKit), Difference));
	}
	// A switch of conditions: the first that holds; none holding, the next rule of the symbol.
	TestTrue(TEXT("a tall lot is high"), Count(ExpandForTest(MakeRectLot(TEXT("High"), FVector2D(0, 0), 0.0, 1000.0, 1000.0, 4000.0), Tall, NoKit), TEXT("high")) > 0);
	TestTrue(TEXT("a wide one wide"), Count(ExpandForTest(MakeRectLot(TEXT("Wide"), FVector2D(0, 0), 0.0, 3000.0, 1000.0, 900.0), Tall, NoKit), TEXT("wide")) > 0);
	TestTrue(TEXT("neither, the rule after the switch"), Count(ExpandForTest(MakeRectLot(TEXT("Plain"), FVector2D(0, 0), 0.0, 1000.0, 1000.0, 900.0), Tall, NoKit), TEXT("plain")) > 0);

	// What a switch cannot be.
	TestTrue(TEXT("its subject cannot draw"), Fails(TEXT("grammar G\n{\n    Lot -> switch (0 .. 1) { case < 0.5: A  else: B }\n    A -> nil\n    B -> nil\n}\n")));
	TestTrue(TEXT("else is its last case"), Fails(TEXT("grammar G\n{\n    Lot -> switch (lot.area) { else: A  case < 5m2: B }\n    A -> nil\n    B -> nil\n}\n")));
	TestTrue(TEXT("a case has a body"), Fails(TEXT("grammar G\n{\n    Lot -> switch (lot.area) { case < 5m2:  else: B }\n    B -> nil\n}\n")));
	TestTrue(TEXT("nothing follows it"), Fails(TEXT("grammar G\n{\n    Lot -> switch (lot.area) { else: B } C\n    B -> nil\n    C -> nil\n}\n")));
	TestTrue(TEXT("it has a case"), Fails(TEXT("grammar G\n{\n    Lot -> switch (lot.area) { }\n}\n")));
	TestFalse(TEXT("operators before it are every case's"), Fails(TEXT("grammar G\n{\n    Lot -> extrude(3m) switch (lot.area) { case < 5m2: A  else: B }\n    A -> nil\n    B -> nil\n}\n")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
