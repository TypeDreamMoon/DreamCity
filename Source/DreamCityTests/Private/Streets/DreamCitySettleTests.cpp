// Copyright DreamMoon. All Rights Reserved.

// A settle table read as it is written.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySettleTests
{
	/** A table of its own for the tests: lamps, trees, benches, bins and kiosks, and every zone. */
	const TCHAR* const TestTable = TEXT(R"DCG(
settle Test
{
    Default  = 1.5m;
    Headroom = 2.1m;

    class "lamp"   { Clear = 1m; Stage = Anchor; }
    class "tree"   { Stage = Filler; Keep = { "lamp": 3m }; }
    class "bench"  { Clear = 0.5m; Stage = Filler; }
    class "bin"    { Clear = 0.5m; Stage = Filler; }
    class "kiosk"  { Stage = Fixture; }
    class "stain"  { Stage = Decal; }

    zone Door     { Margin = 0.3m; }
    zone Drive    { Margin = 0.5m; }
    zone Crossing { Margin = 1m; Allow = ("signal"); }
    zone Corner   { Reach = 3m; Allow = ("lamp", "signal", "sign", "bollard", "post", "name"); }
    zone Sight    { Reach = 9m; Height = 1m; Allow = ("lamp", "signal", "sign", "post", "name"); }
    zone Stop     { Margin = 1m; Allow = ("bench", "bin"); }
    zone Painted  { Field = Opening; Above = 0.5; }

    limit Kiosk  { Count = 1; Per = City; }
    cap Uprights { Of = ("lamp"); Count = 2; Within = 20m; }
}
)DCG");

	/** The table compiled; false, said, where it does not compile. */
	bool CompileTable(FAutomationTestBase& Test, const FString& Source, const FName Name, FDreamCitySettleRules& Out)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Source, TEXT("Table.dcg"), nullptr);
		const FDreamCityGrammarIR* IR = Result.Find(Name);
		if (Result.HasErrors() || !IR || !IR->bSettle)
		{
			Test.AddError(FString::Printf(TEXT("the table compiles: %s"), *DreamCityTests::Grammar::DescribeDiagnostics(Result.Diagnostics)));
			return false;
		}
		Out = IR->Settle;
		return true;
	}
}

using namespace DreamCitySettleTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleTableTest, "DreamCity.Grammar.Settle.ATableIsReadAsItIsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleTableTest::RunTest(const FString& Parameters)
{
	FDreamCitySettleRules Rules;
	if (!CompileTable(*this, TestTable, TEXT("Test"), Rules))
	{
		return false;
	}
	TestTrue(TEXT("its default and its headroom, in centimetres"), Rules.Default == 150.0 && Rules.Headroom == 210.0);
	TestEqual(TEXT("its classes"), Rules.Classes.Num(), 6);
	const FDreamCitySettleClass* Tree = Rules.FindClass(TEXT("tree"));
	TestTrue(TEXT("a tree is a filler that keeps 3 m from a lamp, and its own Clear unsaid"), Tree && Tree->Stage == EDreamCitySettleStage::Filler && Tree->Clear < 0.0
		&& Tree->Keep.Num() == 1 && Tree->Keep[0].Of == TEXT("lamp") && Tree->Keep[0].Clear == 300.0);
	const FDreamCitySettleZoneRule* Crossing = Rules.FindZone(EDreamCitySettleZone::Crossing);
	TestTrue(TEXT("a crossing a metre wider either way, signals allowed"), Crossing && Crossing->Margin == 100.0 && Crossing->Allow == TArray<FName>{ TEXT("signal") });
	const FDreamCitySettleZoneRule* Sight = Rules.FindZone(EDreamCitySettleZone::Sight);
	TestTrue(TEXT("the sight triangle 9 m back, what is no higher than a metre allowed"), Sight && Sight->Reach == 900.0 && Sight->Height == 100.0 && Sight->Allow.Num() == 5);
	const FDreamCitySettleZoneRule* Painted = Rules.FindZone(EDreamCitySettleZone::Painted);
	TestTrue(TEXT("where the field Opening reads more than a half"), Painted && Painted->Field == TEXT("Opening") && Painted->Above == 0.5);
	TestEqual(TEXT("seven zones"), Rules.Zones.Num(), 7);
	const FDreamCitySettleLimit* Kiosk = Rules.FindLimit(TEXT("Kiosk"));
	TestTrue(TEXT("one kiosk in the city"), Kiosk && Kiosk->Count == 1 && Kiosk->Per == EDreamCitySettlePer::City);
	TestTrue(TEXT("at most two lamps in any 20 m"), Rules.Caps.Num() == 1 && Rules.Caps[0].Of == TArray<FName>{ TEXT("lamp") } && Rules.Caps[0].Count == 2 && Rules.Caps[0].Within == 2000.0);

	using namespace DreamCity::GrammarCodes;
	struct FWrong
	{
		const TCHAR* Source;
		const TCHAR* Code;
	};
	const FWrong Wrongs[] =
	{
		{ TEXT("settle T\n{\n    Spacing = 1m;\n}"), UnknownArgument },
		{ TEXT("settle T\n{\n    zone Hydrant { Margin = 1m; }\n}"), WrongArgument },
		{ TEXT("settle T\n{\n    class \"tree\" { Stage = Soon; }\n}"), WrongArgument },
		{ TEXT("settle T\n{\n    Default = 30deg;\n}"), Dimension },
		{ TEXT("settle T\n{\n    Default = 1m;\n    Default = 2m;\n}"), DuplicateArgument },
		{ TEXT("settle T\n{\n    limit K { Per = Planet; }\n}"), WrongArgument },
		{ TEXT("settle T\n{\n    zone Painted { Above = 0.5; }\n}"), MissingArgument },
		{ TEXT("grammar T\n{\n    Lot -> nil\n}\nsettle T\n{\n}"), DuplicateName },
	};
	for (const FWrong& Wrong : Wrongs)
	{
		const TArray<FDreamCityDiagnostic> Diagnostics = DreamCity::Dcg::Compile(Wrong.Source, TEXT("T.dcg"), nullptr).Diagnostics;
		if (!TestTrue(FString::Printf(TEXT("%s is said, in: %s"), Wrong.Code, *FString(Wrong.Source).Replace(TEXT("\n"), TEXT(" | "))), DreamCityTests::Grammar::HasDiagnostic(Diagnostics, Wrong.Code)))
		{
			AddInfo(DreamCityTests::Grammar::DescribeDiagnostics(Diagnostics));
		}
	}
	return true;
}

#endif
