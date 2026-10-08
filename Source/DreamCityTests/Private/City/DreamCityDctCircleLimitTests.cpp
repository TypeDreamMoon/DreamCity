// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctCircleLimitTest, "DreamCity.City.Dct.CircleSegmentsAreBoundedBeforeAllocation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctCircleLimitTest::RunTest(const FString& Parameters)
{
	for (const int32 Segments : { 3, 64, 4096 })
	{
		const FString Source = FString::Printf(TEXT("city C { Boundary = circle(10m, Segments = %d); district All { Fill = none; Lots = whole; } }"), Segments);
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source);
		TestFalse(FString::Printf(TEXT("%d segments compile"), Segments), Result.HasErrors());
		if (TestEqual(TEXT("one boundary"), Result.City.Roads.Num(), 1))
		{
			TestEqual(TEXT("exactly the requested points"), Result.City.Roads[0].Points.Num(), Segments);
		}
	}
	for (const TCHAR* Segments : { TEXT("2"), TEXT("3.5"), TEXT("4097"), TEXT("1000000000"), TEXT("9223372036854775808") })
	{
		const FString Source = FString::Printf(TEXT("city C { Boundary = circle(10m, Segments = %s); district All { Fill = none; Lots = whole; } }"), Segments);
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source);
		TestTrue(FString::Printf(TEXT("%s segments fail"), Segments), Result.HasErrors());
		TestTrue(TEXT("an invalid circle emits no boundary"), Result.City.Roads.IsEmpty());
		TestTrue(TEXT("the segment argument is diagnosed"), Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Item)
		{
			return Item.Code == DreamCity::DctCodes::WrongArgument;
		}));
	}
	const FDreamCityDctResult Default = DreamCity::Dct::Compile(TEXT("city C { Boundary = circle(10m); district All { Fill = none; Lots = whole; } }"));
	if (TestEqual(TEXT("the default circle compiles"), Default.City.Roads.Num(), 1))
	{
		TestEqual(TEXT("the default remains 64"), Default.City.Roads[0].Points.Num(), 64);
	}
	const FDreamCityDctResult Road = DreamCity::Dct::Compile(TEXT(
		"city C { Boundary = rect((100m, 100m)); network { class Road {} Ring = circle(10m, Segments = 4097, Class = Road); } "
		"district All { Fill = none; Lots = whole; } }"));
	TestTrue(TEXT("the same bound applies to roads"), Road.HasErrors());
	TestEqual(TEXT("the rejected road is not emitted"), Road.City.Roads.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctWholeRangeTest, "DreamCity.City.Dct.WholeNumbersStayInsideTheirIntegerRange",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctWholeRangeTest::RunTest(const FString& Parameters)
{
	struct FSeedCase
	{
		const TCHAR* Text;
		int64 Value;
	};
	const FSeedCase Valid[] =
	{
		{ TEXT("-9223372036854775808"), TNumericLimits<int64>::Min() },
		{ TEXT("9223372036854774784"), TNumericLimits<int64>::Max() - 1023 },
		{ TEXT("-7"), -7 },
	};
	for (const FSeedCase& Seed : Valid)
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(FString::Printf(
			TEXT("city C(Seed = %s) { Boundary = rect((100m, 100m)); district All { Fill = none; Lots = whole; } }"), Seed.Text));
		TestFalse(FString::Printf(TEXT("representable seed %s compiles"), Seed.Text), Result.HasErrors());
		TestEqual(TEXT("the seed keeps its value"), Result.City.Seed, Seed.Value);
	}
	// INT64_MAX itself rounds to 2^63 in the expression's double. It must not be cast to int64.
	for (const TCHAR* Seed : { TEXT("9223372036854775807"), TEXT("9223372036854775808"), TEXT("-9223372036854777856") })
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(FString::Printf(
			TEXT("city C(Seed = %s) { Boundary = rect((100m, 100m)); district All { Fill = none; Lots = whole; } }"), Seed));
		TestTrue(FString::Printf(TEXT("out-of-range seed %s fails"), Seed), Result.HasErrors());
		TestTrue(TEXT("the unsafe conversion is diagnosed"), Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Item)
		{
			return Item.Code == DreamCity::DctCodes::WrongArgument;
		}));
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
