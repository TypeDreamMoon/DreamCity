// Copyright DreamMoon. All Rights Reserved.

// How far a place is from a road of a class is how far in plan, whatever level the road is on: a district by a raised
// freeway knows it is by it.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDistRaisedTest, "DreamCity.City.Expressions.DistanceToARaisedRoadIsInPlan",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDistRaisedTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city Raised(Seed = 2)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Main = line((-210m, -60m), (210m, -60m), Class = Street);
        Side = line((0m, -160m), (0m, 160m), Class = Street);
        Deck = line((-210m, 60m, 12m), (210m, 60m, 12m), Class = Freeway, Level = 1);
        class Street  { Width = 8m; Sidewalk = 2m; }
        class Freeway { Width = 12m; Sidewalk = 0m; Piers = 30m; }
    }

    district ByTheFreeway {
        Where = dist(Freeway) < 40m;
        Fill = grid(Cell = (50m, 40m), Class = Street);
    }
    district Rest {
        Fill = grid(Cell = (50m, 40m), Class = Street);
    }
}
)DCT"));
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	FDreamCityOrigins Origins;
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City, nullptr, &Origins);
	TestFalse(TEXT("it builds"), City.HasErrors());
	const FDreamCityId By = DreamCity::DistrictId(DreamCity::CityId(TEXT("Raised")), TEXT("ByTheFreeway"));
	int32 Near = 0;
	int32 Wrong = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		if (Lot.District != By)
		{
			continue;
		}
		++Near;
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Middle += Point / Lot.Polygon.Num();
		}
		Wrong += FMath::Abs(Middle.Y - 6000.0) > 12000.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("the blocks by the raised freeway are its district (%d lots)"), Near), Near > 10);
	TestEqual(TEXT("and only those"), Wrong, 0);
	return true;
}

#endif
