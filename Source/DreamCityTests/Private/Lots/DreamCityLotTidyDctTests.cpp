// Copyright DreamMoon. All Rights Reserved.

// What a district's subdivide says of tidying its lots: MinWidth, Notch and MinCorner, and what they are unless said.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotTidyDctTest, "DreamCity.Lots.Tidy.SubdivideTakesTheMinWidthNotchAndMinCornerOfALot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotTidyDctTest::RunTest(const FString& Parameters)
{
	const auto Compile = [this](const FString& Lots, FDreamCityLotRules& OutRules)
	{
		const FString Source = FString::Printf(TEXT(R"DCT(
city Tidy(Seed = 3)
{
    Boundary = polygon((-100m, -100m), (100m, -100m), (100m, 100m), (-100m, 100m));

    network {
        class Local { Width = 8m; Sidewalk = 2m; Priority = 1; }
    }

    district Town {
        Fill    = grid(Cell = (60m, 60m), Class = Local);
        Lots    = %s;
        Height  = 10m;
        Grammar = House;
    }
}
)DCT"), *Lots);
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source);
		for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		if (!Result.City.Districts.IsEmpty())
		{
			OutRules = Result.City.Districts[0].Lots;
		}
		return !Result.HasErrors();
	};

	FDreamCityLotRules Rules;
	TestTrue(TEXT("a subdivide with no tidying parameters compiles"), Compile(TEXT("subdivide(Frontage = 8m .. 12m)"), Rules));
	TestEqual(TEXT("a narrow frontage leaves a minimum width of 4 m"), Rules.MinWidth, 400.0);
	TestEqual(TEXT("notches under 2 m are folded"), Rules.Notch, 200.0);
	TestEqual(TEXT("corners under 30 degrees are trimmed"), Rules.MinCorner, 30.0);

	TestTrue(TEXT("a wide frontage compiles"), Compile(TEXT("subdivide(Frontage = 24m .. 40m)"), Rules));
	TestEqual(TEXT("a quarter of the narrowest frontage is the minimum width, where that is more than 4 m"), Rules.MinWidth, 600.0);

	TestTrue(TEXT("the parameters compile"), Compile(TEXT("subdivide(Frontage = 24m .. 40m, MinWidth = 3m, Notch = 3m, MinCorner = 25deg)"), Rules));
	TestEqual(TEXT("MinWidth is what is said"), Rules.MinWidth, 300.0);
	TestEqual(TEXT("Notch is what is said"), Rules.Notch, 300.0);
	TestEqual(TEXT("MinCorner is what is said, in degrees"), Rules.MinCorner, 25.0);

	TestTrue(TEXT("0 turns each of them off"), Compile(TEXT("subdivide(MinWidth = 0m, Notch = 0m, MinCorner = 0deg)"), Rules));
	TestTrue(TEXT("all three are off"), Rules.MinWidth == 0.0 && Rules.Notch == 0.0 && Rules.MinCorner == 0.0);

	TestFalse(TEXT("a corner of 120 degrees is no sharp corner"), Compile(TEXT("subdivide(MinCorner = 120deg)"), Rules));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
