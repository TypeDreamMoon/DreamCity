// Copyright DreamMoon. All Rights Reserved.

// The two example grammars expanded on hand-made lots, against goldens under Tests/Grammar: every instance's path,
// slot, identities and transform, every polygon, roof line and diagnostic. A difference writes <name>.json.actual
// next to the golden for review.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGrammarGoldenTests
{
	using namespace DreamCityTests::Grammar;

	/** Positions are centimetres; a tenth of a millimetre is far below anything a kit piece shows. */
	constexpr double GoldenTolerance = 1e-3;

	bool CheckAll(FAutomationTestBase& Test, const TCHAR* File, const TCHAR* Grammar, const FDreamCityKit& Kit, const TArray<FNamedLot>& Lots)
	{
		FString Source;
		FDreamCityGrammarIR Compiled;
		if (!LoadSource(Test, File, Source) || !CompileGrammar(Test, Source, Grammar, Compiled, &Kit))
		{
			return false;
		}
		bool bAllMatch = true;
		for (const FNamedLot& Lot : Lots)
		{
			const FDreamCityGrammarOutput Output = ExpandForTest(Lot.Lot, Compiled, Kit);
			Test.TestFalse(FString::Printf(TEXT("%s on %s expands without errors:\n%s"), Grammar, *Lot.Name, *DescribeDiagnostics(Output.Diagnostics)), Output.HasErrors());
			Test.TestTrue(FString::Printf(TEXT("%s on %s builds something"), Grammar, *Lot.Name), Output.Instances.Num() > 0);
			bAllMatch &= CheckGolden(Test, FString::Printf(TEXT("%s_%s"), Grammar, *Lot.Name), ToGoldenJson(Grammar, Lot.Name, Output), GoldenTolerance);
		}
		return bAllMatch;
	}
}

using namespace DreamCityGrammarGoldenTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKyotoGoldenTest, "DreamCity.Grammar.Golden.KyotoOnHandMadeLotsMatchesItsGoldens",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKyotoGoldenTest::RunTest(const FString& Parameters)
{
	return CheckAll(*this, TEXT("Kyoto.dcg"), TEXT("Kyoto"), KyotoKit(), KyotoLots());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTowerGoldenTest, "DreamCity.Grammar.Golden.NYTowerOnHandMadeLotsMatchesItsGoldens",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTowerGoldenTest::RunTest(const FString& Parameters)
{
	return CheckAll(*this, TEXT("NY_Tower.dcg"), TEXT("NY_Tower"), NyKit(), NyLots());
}

#endif // WITH_DEV_AUTOMATION_TESTS
