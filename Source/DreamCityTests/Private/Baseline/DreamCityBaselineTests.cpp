// Copyright DreamMoon. All Rights Reserved.

// The baseline chain on a plain grid: the numbers a first reader can check by hand, the golden every later
// change is diffed against, and ten runs that must agree to the bit.

#include "Baseline/DreamCityBaselineGolden.h"
#include "Fixtures/DreamCityBaselineChain.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBaselineTests
{
	using namespace DreamCityTests;

	/** Four roads each way, 100 m apart, each running 50 m past the last road it crosses: every crossing has
	 *  to be found, and the sixteen stubs are dead ends outside the blocks. */
	FBaselineInput GridInput()
	{
		FBaselineInput Input;
		Input.Name = TEXT("Grid");
		for (int32 Line = 0; Line < 4; ++Line)
		{
			const double At = Line * 10000.0;
			Input.Roads.Add({ FVector2D(-5000.0, At), FVector2D(35000.0, At) });
			Input.Roads.Add({ FVector2D(At, -5000.0), FVector2D(At, 35000.0) });
		}
		return Input;
	}

	/** Forty wavy roads each way and six long diagonals: thousands of crossings, and more points and cluster
	 *  nodes than PCGEx's batch sizes (1024 points, 512 nodes), so its work really is split across threads. */
	FBaselineInput StressInput()
	{
		FBaselineInput Input;
		Input.Name = TEXT("Stress");
		constexpr int32 Lines = 40;
		constexpr double Spacing = 6000.0;
		constexpr double Length = Lines * Spacing;
		for (int32 Line = 0; Line < Lines; ++Line)
		{
			FPolygon2 EastWest;
			FPolygon2 NorthSouth;
			for (int32 Step = 0; Step <= 60; ++Step)
			{
				const double Along = -3000.0 + Step * (Length + 6000.0) / 60.0;
				const double Wave = 700.0 * FMath::Sin(Along / 9000.0 + Line * 0.7);
				EastWest.Emplace(Along, Line * Spacing + Wave);
				NorthSouth.Emplace(Line * Spacing + Wave, Along);
			}
			Input.Roads.Add(MoveTemp(EastWest));
			Input.Roads.Add(MoveTemp(NorthSouth));
		}
		for (int32 Diagonal = 0; Diagonal < 6; ++Diagonal)
		{
			const double Shift = (Diagonal - 2.5) * 30000.0;
			Input.Roads.Add({ FVector2D(-3000.0, -3000.0 + Shift), FVector2D(Length + 3000.0, Length + 3000.0 + Shift) });
		}
		return Input;
	}
}

using namespace DreamCityTests;
using namespace DreamCityBaselineTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBaselineGridTest, "DreamCity.Baseline.Grid.NineBlocksNineLotsAsTheGoldenHasThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBaselineGridTest::RunTest(const FString& Parameters)
{
	const FBaselineInput Input = GridInput();
	const FBaselineResult Result = RunBaselineChain(Input);
	if (!Result.bCompleted)
	{
		AddError(FString::Printf(TEXT("The chain did not finish: %s"), *Result.Failure));
		return false;
	}

	TestEqual(TEXT("blocks"), Result.Blocks.Num(), 9);
	TestEqual(TEXT("lots"), Result.Lots.Num(), 9);
	for (const FPolygon2& Block : Result.Blocks)
	{
		TestEqual(TEXT("a block is 100 m square"), FMath::Abs(SignedArea(Block)), 1.0e8, 1.0);
	}
	for (const FPolygon2& Lot : Result.Lots)
	{
		// 100 m less a 6 m half road on each side.
		TestEqual(TEXT("a lot is 88 m square"), FMath::Abs(SignedArea(Lot)), 88.0 * 88.0 * 1.0e4, 10.0);
	}

	CheckAgainstGolden(*this, Input.Name, Result, 0.01);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBaselineRepeatTest, "DreamCity.Baseline.Grid.TenRunsAgreeToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBaselineRepeatTest::RunTest(const FString& Parameters)
{
	const FBaselineInput Input = GridInput();
	const FBaselineResult First = RunBaselineChain(Input);
	if (!First.bCompleted)
	{
		AddError(FString::Printf(TEXT("The chain did not finish: %s"), *First.Failure));
		return false;
	}
	for (int32 Run = 1; Run < 10; ++Run)
	{
		const FBaselineResult Again = RunBaselineChain(Input);
		FString Difference;
		if (!Again.bCompleted)
		{
			AddError(FString::Printf(TEXT("Run %d did not finish: %s"), Run, *Again.Failure));
			return false;
		}
		// Order and starting vertices included: a consumer that walks the output as it comes must see the
		// same thing every time, not merely the same set.
		if (!AreBitIdentical(First, Again, Difference))
		{
			AddError(FString::Printf(TEXT("Run %d differs from run 0: %s"), Run, *Difference));
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBaselineStressRepeatTest, "DreamCity.Baseline.Stress.TenRunsAgreeToTheBitWithThreadsInPlay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBaselineStressRepeatTest::RunTest(const FString& Parameters)
{
	const FBaselineInput Input = StressInput();
	const FBaselineResult First = RunBaselineChain(Input);
	if (!First.bCompleted)
	{
		AddError(FString::Printf(TEXT("The chain did not finish: %s"), *First.Failure));
		return false;
	}
	AddInfo(FString::Printf(TEXT("%d roads -> %d blocks, %d lots in %.2f s"), Input.Roads.Num(), First.Blocks.Num(), First.Lots.Num(), First.Seconds));
	TestTrue(TEXT("well over a thousand blocks"), First.Blocks.Num() > 1000);

	int32 FirstDifferentRun = INDEX_NONE;
	FString FirstDifference;
	int32 SameSetDifferentOrder = 0;
	for (int32 Run = 1; Run < 10; ++Run)
	{
		const FBaselineResult Again = RunBaselineChain(Input);
		if (!Again.bCompleted)
		{
			AddError(FString::Printf(TEXT("Run %d did not finish: %s"), Run, *Again.Failure));
			return false;
		}
		FString Difference;
		if (!AreBitIdentical(First, Again, Difference))
		{
			if (FirstDifferentRun == INDEX_NONE)
			{
				FirstDifferentRun = Run;
				FirstDifference = Difference;
			}
			// Tell a reordering apart from different geometry.
			FString CanonicalDifference;
			SameSetDifferentOrder += AreBitIdentical(Canonical(First), Canonical(Again), CanonicalDifference) ? 1 : 0;
		}
	}
	if (FirstDifferentRun != INDEX_NONE)
	{
		AddError(FString::Printf(TEXT("Run %d differs from run 0: %s (%d of the differing runs are the same polygons in another order)"),
			FirstDifferentRun, *FirstDifference, SameSetDifferentOrder));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
