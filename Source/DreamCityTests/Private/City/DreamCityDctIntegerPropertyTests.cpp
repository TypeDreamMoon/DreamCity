// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctIntegerPropertiesTest, "DreamCity.City.Dct.IntegerPropertiesRejectNarrowingOverflow",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctIntegerPropertiesTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Maximum = DreamCity::Dct::Compile(TEXT(R"DCT(city C {
		Boundary = rect((100m, 100m));
		network {
			class Road { Priority = 2147483647; Lanes = (2147483647, 0); }
			R = line((-40m, 0m), (40m, 0m), Class = Road, Level = 2147483647);
			pipeline { Smooth(Iterations = 100); }
		}
		district All { Reserve = { Hall: 2147483647 }; }
	})DCT"));
	if (!TestFalse(TEXT("representable integer properties compile"), Maximum.HasErrors())
		|| !TestEqual(TEXT("one road class"), Maximum.City.Classes.Num(), 1)
		|| !TestEqual(TEXT("boundary and road"), Maximum.City.Roads.Num(), 2)
		|| !TestEqual(TEXT("one district"), Maximum.City.Districts.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("largest level survives"), Maximum.City.Roads[1].Layer, TNumericLimits<int32>::Max());
	TestEqual(TEXT("largest priority survives"), Maximum.City.Classes[0].Street.Rank, TNumericLimits<int32>::Max());
	TestEqual(TEXT("largest one-way lane count survives"), Maximum.City.Classes[0].Street.ForwardLanes, TNumericLimits<int32>::Max());
	TestEqual(TEXT("the other direction is empty"), Maximum.City.Classes[0].Street.BackwardLanes, 0);
	if (TestEqual(TEXT("one reservation"), Maximum.City.Districts[0].Reserve.Num(), 1))
	{
		TestEqual(TEXT("largest reservation count survives"), Maximum.City.Districts[0].Reserve[0].Count, TNumericLimits<int32>::Max());
	}
	if (TestEqual(TEXT("one smoothing step"), Maximum.City.Pipeline.Steps.Num(), 1))
	{
		TestEqual(TEXT("smoothing keeps its tighter bound"), Maximum.City.Pipeline.Steps[0].Iterations, 100);
	}

	const FDreamCityDctResult Split = DreamCity::Dct::Compile(TEXT("city C { Boundary = rect((100m, 100m)); network { class Road { Lanes = 2147483647; } } }"));
	if (TestFalse(TEXT("the maximum total lane count compiles"), Split.HasErrors()) && TestEqual(TEXT("one class"), Split.City.Classes.Num(), 1))
	{
		TestEqual(TEXT("the odd lane stays forward"), Split.City.Classes[0].Street.ForwardLanes, 1073741824);
		TestEqual(TEXT("the remaining lanes stay backward"), Split.City.Classes[0].Street.BackwardLanes, 1073741823);
	}

	enum class ETarget { Level, Priority, Lanes, Reserve, Iterations };
	struct FInvalid
	{
		const TCHAR* Body;
		ETarget Target;
	};
	const FInvalid Invalid[] =
	{
		{ TEXT("network { class Road {} R = line((0m, 0m), (10m, 0m), Class = Road, Level = 2147483648); }"), ETarget::Level },
		{ TEXT("network { class Road {} R = line((0m, 0m), (10m, 0m), Class = Road, Level = 4294967296); }"), ETarget::Level },
		{ TEXT("network { class Road { Priority = 4294967296; } }"), ETarget::Priority },
		{ TEXT("network { class Road { Lanes = 2147483648; } }"), ETarget::Lanes },
		{ TEXT("network { class Road { Lanes = (4294967296, 0); } }"), ETarget::Lanes },
		{ TEXT("network { class Road { Lanes = (0, 4294967296); } }"), ETarget::Lanes },
		{ TEXT("network { class Road { Lanes = (2147483647, 1); } }"), ETarget::Lanes },
		{ TEXT("district All { Reserve = { Hall: 2147483648 }; }"), ETarget::Reserve },
		{ TEXT("district All { Reserve = { Hall: 4294967296 }; }"), ETarget::Reserve },
		{ TEXT("network { pipeline { Smooth(Iterations = 4294967296); } }"), ETarget::Iterations },
	};
	for (const FInvalid& Case : Invalid)
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(FString::Printf(TEXT("city C { Boundary = rect((100m, 100m)); %s }"), Case.Body));
		TestTrue(Case.Body, Result.HasErrors());
		TestTrue(TEXT("the range error has a source position"), Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Item)
		{
			return Item.Code == DreamCity::DctCodes::WrongArgument && Item.Line > 0 && Item.Column > 0;
		}));
		switch (Case.Target)
		{
		case ETarget::Level:
			TestEqual(TEXT("an overflowing layer does not emit a ground road"), Result.City.Roads.Num(), 1);
			break;
		case ETarget::Priority:
			if (TestEqual(TEXT("the class is retained"), Result.City.Classes.Num(), 1))
			{
				TestEqual(TEXT("invalid priority leaves the default"), Result.City.Classes[0].Street.Rank, FDreamCityRoadClass().Street.Rank);
			}
			break;
		case ETarget::Lanes:
			if (TestEqual(TEXT("the class is retained"), Result.City.Classes.Num(), 1))
			{
				TestEqual(TEXT("invalid lanes leave forward default"), Result.City.Classes[0].Street.ForwardLanes, FDreamCityRoadClass().Street.ForwardLanes);
				TestEqual(TEXT("invalid lanes leave backward default"), Result.City.Classes[0].Street.BackwardLanes, FDreamCityRoadClass().Street.BackwardLanes);
			}
			break;
		case ETarget::Reserve:
			if (TestEqual(TEXT("the district is retained"), Result.City.Districts.Num(), 1))
			{
				TestTrue(TEXT("an overflowing reservation is not emitted"), Result.City.Districts[0].Reserve.IsEmpty());
			}
			break;
		case ETarget::Iterations:
			TestTrue(TEXT("an overflowing smoothing step is not emitted"), Result.City.Pipeline.Steps.IsEmpty());
			break;
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
