// Copyright DreamMoon. All Rights Reserved.

// The noise field: its range and balance, that it is a function of seed and position only, that it is smooth,
// that it scales with its scale, and a few values pinned so a change to the field is a decision, not an accident.

#include "DreamCityNoise.h"
#include "DreamCityRandom.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNoiseTests
{
	/** 40,000 samples over a 2 km square. */
	template <typename FunctionType>
	void ForGrid(FunctionType&& Function)
	{
		for (int32 Y = 0; Y < 200; ++Y)
		{
			for (int32 X = 0; X < 200; ++X)
			{
				Function(FVector2D(X * 1000.0 - 100000.0, Y * 1000.0 - 100000.0));
			}
		}
	}
}

using namespace DreamCityNoiseTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNoiseRangeTest, "DreamCity.Core.Noise.SpansZeroToOneAndAveragesAHalf",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNoiseRangeTest::RunTest(const FString& Parameters)
{
	const FDreamCityNoise Noise(DreamCity::SeedFor(1337, TEXT("noise/height")));
	for (const int32 Octaves : { 1, 2, 4 })
	{
		double Sum = 0;
		double Low = 1;
		double High = 0;
		int32 Count = 0;
		ForGrid([&](const FVector2D& Position)
		{
			const double Value = Noise.Sample(Position, 24000.0, Octaves);
			Sum += Value;
			Low = FMath::Min(Low, Value);
			High = FMath::Max(High, Value);
			++Count;
		});
		TestTrue(FString::Printf(TEXT("%d octaves: within [0, 1] (%.3f .. %.3f)"), Octaves, Low, High), Low >= 0.0 && High <= 1.0);
		TestTrue(FString::Printf(TEXT("%d octaves: reaching well into both halves"), Octaves), Low < 0.25 && High > 0.75);
		TestTrue(FString::Printf(TEXT("%d octaves: averaging a half (%.3f)"), Octaves, Sum / Count), FMath::IsNearlyEqual(Sum / Count, 0.5, 0.05));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNoiseSeedTest, "DreamCity.Core.Noise.DependsOnItsSeedAndThePositionOnly",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNoiseSeedTest::RunTest(const FString& Parameters)
{
	const FDreamCityNoise First(42);
	const FDreamCityNoise Again(42);
	const FDreamCityNoise Other(43);
	int32 Same = 0;
	int32 Different = 0;
	int32 Count = 0;
	ForGrid([&](const FVector2D& Position)
	{
		const double Value = First.Sample(Position, 24000.0, 2);
		Same += Value == Again.Sample(Position, 24000.0, 2) ? 1 : 0;
		Different += FMath::Abs(Value - Other.Sample(Position, 24000.0, 2)) > 1e-6 ? 1 : 0;
		++Count;
	});
	TestEqual(TEXT("the same seed gives the same field to the bit"), Same, Count);
	TestTrue(FString::Printf(TEXT("another seed gives another field (%d of %d differ)"), Different, Count), Different > Count * 9 / 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNoiseSmoothTest, "DreamCity.Core.Noise.IsSmoothAndScalesWithItsScale",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNoiseSmoothTest::RunTest(const FString& Parameters)
{
	const FDreamCityNoise Noise(7);
	double Step = 0;
	bool bScales = true;
	ForGrid([&](const FVector2D& Position)
	{
		Step = FMath::Max(Step, FMath::Abs(Noise.Sample(Position, 24000.0, 2) - Noise.Sample(Position + FVector2D(1, 1), 24000.0, 2)));
		bScales &= Noise.Sample(Position, 24000.0, 2) == Noise.Sample(Position * 2.0, 48000.0, 2);
	});
	TestTrue(FString::Printf(TEXT("a centimetre's step moves the field by little (%.2e)"), Step), Step < 1e-3);
	TestTrue(TEXT("twice the position at twice the scale is the same value, to the bit"), bScales);
	TestEqual(TEXT("no scale gives the mean"), Noise.Sample(FVector2D(123, 456), 0.0), 0.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNoisePinnedTest, "DreamCity.Core.Noise.PinnedValuesStayPut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNoisePinnedTest::RunTest(const FString& Parameters)
{
	// Cities depend on these: a change here moves every noise-driven district and height in every city.
	const FDreamCityNoise Noise(DreamCity::SeedFor(DreamCity::SeedRoot(FDreamCityId(EDreamCityIdKind::City, 1), 1337), TEXT("noise/height")));
	const TPair<FVector2D, double> Pinned[] = {
		{ FVector2D(0, 0), 0.59286585669894887 },
		{ FVector2D(12345.5, -6789.25), 0.61002505594968126 },
		{ FVector2D(-250000, 175000), 0.45021661866494611 },
	};
	for (const TPair<FVector2D, double>& Each : Pinned)
	{
		const double Value = Noise.Sample(Each.Key, 24000.0, 3);
		TestTrue(FString::Printf(TEXT("at %s: %.17g"), *Each.Key.ToString(), Value), FMath::IsNearlyEqual(Value, Each.Value, 1e-12));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
