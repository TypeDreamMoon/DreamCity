// Copyright DreamMoon. All Rights Reserved.

// Every junction case in Tests/Cases/Junctions.json through the baseline chain, one test per case. The
// goldens record what stock PCGEx elements make of each layout today -- including the parts that are wrong,
// which is the point: when DreamCity shapes junctions itself, these results are what it is measured against,
// and each case's "expected" text is what it must produce instead.

#include "Baseline/DreamCityBaselineGolden.h"
#include "Fixtures/DreamCityJunctionCases.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityJunctionCaseTests
{
	using namespace DreamCityTests;

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FDreamCityJunctionCaseTest, "DreamCity.Baseline.Cases",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

void FDreamCityJunctionCaseTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	TArray<FJunctionCase> Cases;
	FString Error;
	if (!LoadJunctionCases(Cases, Error))
	{
		// Still one test, so the failure to load is reported rather than silently running nothing.
		OutBeautifiedNames.Add(TEXT("LoadTheCases"));
		OutTestCommands.Add(FString());
		return;
	}
	for (const FJunctionCase& Case : Cases)
	{
		OutBeautifiedNames.Add(Case.Name);
		OutTestCommands.Add(Case.Name);
	}
}

bool FDreamCityJunctionCaseTest::RunTest(const FString& Parameters)
{
	TArray<FJunctionCase> Cases;
	FString Error;
	if (!LoadJunctionCases(Cases, Error))
	{
		AddError(FString::Printf(TEXT("The junction cases did not load: %s"), *Error));
		return false;
	}
	const FJunctionCase* Case = Cases.FindByPredicate([&Parameters](const FJunctionCase& Candidate) { return Candidate.Name == Parameters; });
	if (!Case)
	{
		AddError(FString::Printf(TEXT("No junction case named %s"), *Parameters));
		return false;
	}

	const FBaselineResult Result = RunBaselineChain(ToBaselineInput(*Case));
	if (!Result.bCompleted)
	{
		AddError(FString::Printf(TEXT("The chain did not finish: %s"), *Result.Failure));
		return false;
	}
	TestTrue(TEXT("the frame closes some blocks around the junction"), Result.Blocks.Num() > 0);
	AddInfo(FString::Printf(TEXT("%d blocks, %d lots. Expected once junctions are shaped: %s"), Result.Blocks.Num(), Result.Lots.Num(), *Case->Expected));

	CheckAgainstGolden(*this, ToBaselineInput(*Case).Name, Result, 0.01);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
