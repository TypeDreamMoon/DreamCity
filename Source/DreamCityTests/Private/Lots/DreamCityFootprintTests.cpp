// Copyright DreamMoon. All Rights Reserved.

// What a footprint offers to build on: how wide the largest circle in it is, and how sharp its sharpest corner.

#include "Algo/Reverse.h"
#include "DreamCityFootprint.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFootprintTests
{
	TArray<FVector2D> Rectangle(const double Width, const double Height)
	{
		return { FVector2D(0, 0), FVector2D(Width, 0), FVector2D(Width, Height), FVector2D(0, Height) };
	}

	/** An L: two arms Arm wide and Length long, meeting in a corner. */
	TArray<FVector2D> Elbow(const double Arm, const double Length)
	{
		return { FVector2D(0, 0), FVector2D(Length, 0), FVector2D(Length, Arm), FVector2D(Arm, Arm), FVector2D(Arm, Length), FVector2D(0, Length) };
	}
}

using namespace DreamCityFootprintTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFootprintWidthTest, "DreamCity.Lots.Footprint.TheWidthOfAFootprintIsTheLargestCircleInIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFootprintWidthTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("a square is as wide as it is across"), DreamCity::FootprintWidth(Rectangle(1000.0, 1000.0)), 1000.0, 5.0);
	TestEqual(TEXT("a long strip is as wide as the strip"), DreamCity::FootprintWidth(Rectangle(300.0, 3000.0)), 300.0, 5.0);

	TArray<FVector2D> Clockwise = Rectangle(500.0, 2000.0);
	Algo::Reverse(Clockwise);
	TestEqual(TEXT("whichever way the ring winds"), DreamCity::FootprintWidth(Clockwise), 500.0, 5.0);

	// An elbow of two strips 3 m wide is thin all the way: its corner holds a circle only a little wider than the arms.
	const double Elbowed = DreamCity::FootprintWidth(Elbow(300.0, 3000.0));
	TestTrue(FString::Printf(TEXT("an elbow is about as wide as its arms (%.1f cm)"), Elbowed), Elbowed >= 300.0 && Elbowed <= 360.0);

	// A lot with a long thin tail is as wide as its body.
	const TArray<FVector2D> Tailed = { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(1200, 1000), FVector2D(5000, 1000), FVector2D(5000, 1100), FVector2D(0, 1100) };
	TestTrue(TEXT("a thin tail does not make a body thin, nor a body a tail wide"), DreamCity::FootprintWidth(Tailed) >= 1000.0 && DreamCity::FootprintWidth(Tailed) <= 1250.0);

	// A triangle's largest circle is its incircle: a right triangle with legs 3 and 4 and hypotenuse 5 has radius 1.
	TestEqual(TEXT("a 3-4-5 triangle holds a circle 2 across"), DreamCity::FootprintWidth({ FVector2D(0, 0), FVector2D(400, 0), FVector2D(0, 300) }), 200.0, 5.0);

	TestEqual(TEXT("a ring with no area is no width at all"), DreamCity::FootprintWidth({ FVector2D(0, 0), FVector2D(100, 0), FVector2D(200, 0) }), 0.0);
	TestEqual(TEXT("and neither is one with no corners"), DreamCity::FootprintWidth({}), 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFootprintCornerTest, "DreamCity.Lots.Footprint.TheSharpestCornerIsTheSmallestInteriorAngle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFootprintCornerTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("a rectangle's corners are right angles"), DreamCity::SharpestCorner(Rectangle(1000.0, 400.0)), 90.0, 0.001);

	const TArray<FVector2D> Triangle = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(0, 577.350269) };
	TestEqual(TEXT("a 30-60-90 triangle's sharpest corner is 30"), DreamCity::SharpestCorner(Triangle), 30.0, 0.001);
	TArray<FVector2D> Clockwise = Triangle;
	Algo::Reverse(Clockwise);
	TestEqual(TEXT("whichever way the ring winds"), DreamCity::SharpestCorner(Clockwise), 30.0, 0.001);

	// The reflex corner of an elbow is not a sharp one.
	TestEqual(TEXT("a reflex corner is no corner to measure"), DreamCity::SharpestCorner(Elbow(300.0, 3000.0)), 90.0, 0.001);

	// A needle of a corner: 2 degrees.
	const TArray<FVector2D> Needle = { FVector2D(0, 0), FVector2D(3000, -52.4), FVector2D(3000, 52.4) };
	TestTrue(TEXT("a needle is about 2 degrees"), DreamCity::SharpestCorner(Needle) < 2.1 && DreamCity::SharpestCorner(Needle) > 1.9);

	// A vertex on a straight edge is no corner, and edges under a centimetre make none.
	TestEqual(TEXT("a vertex on a straight edge has 180 degrees"), DreamCity::SharpestCorner({ FVector2D(0, 0), FVector2D(500, 0), FVector2D(1000, 0), FVector2D(1000, 1000), FVector2D(0, 1000) }), 90.0, 0.001);
	TestEqual(TEXT("a ring with no corners has none to measure"), DreamCity::SharpestCorner({}), 180.0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
