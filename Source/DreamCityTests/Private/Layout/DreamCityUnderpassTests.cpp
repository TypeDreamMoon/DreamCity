// Copyright DreamMoon. All Rights Reserved.

// A road a fill lays passes under a raised road only where there is headroom under its deck: where a ramp comes down to the
// ground the fill's streets stop short of it, as of a landmark, and where it is high they run on under it.

#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityUnderpassTests
{
	using namespace DreamCityTests;

	// A street along X; north of it a raised road rising along X from the ground at x = -180 m to 12 m at x = 180 m, over a
	// district laid out in a grid of 40 m.
	const TCHAR* const RampCity = TEXT(R"DCT(city Ramp(Seed = 29)
{
    Boundary = rect(Size = (440m, 320m));

    network {
        Main = line((-230m, 0m), (230m, 0m), Class = Street);
        Up   = line((-180m, 90m, 0m), (180m, 90m, 12m), Class = Deck, Level = 1);
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); }
        class Local  { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); }
        class Deck   { Width = 10m; Sidewalk = 0m; Lanes = (1, 1); Piers = 0m; }
    }

    district Town {
        Fill = grid(Cell = (40m, 40m), Class = Local);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

using namespace DreamCityUnderpassTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUnderpassTest, "DreamCity.Layout.Levels.AFillLaysNoStreetUnderARaisedRoadTooLowToPassUnder",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUnderpassTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Ramp.dct"), RampCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Ramp.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityLayout Layout = DreamCity::Project::BuildCity(City).Layout;

	// Where the fill's streets cross under the raised road's line, and how high it is there.
	TArray<double> Under;
	for (const FDreamCitySubEdge& Sub : Layout.Network.SubEdges)
	{
		if (Sub.Layer != 0 || Sub.Class != TEXT("Local"))
		{
			continue;
		}
		for (int32 Index = 0; Index + 1 < Sub.Points.Num(); ++Index)
		{
			FVector Hit;
			if (FMath::SegmentIntersection2D(FVector(FVector2D(Sub.Points[Index]), 0.0), FVector(FVector2D(Sub.Points[Index + 1]), 0.0), FVector(-18000.0, 9000.0, 0.0), FVector(18000.0, 9000.0, 0.0), Hit))
			{
				Under.Add(1200.0 * (Hit.X + 18000.0) / 36000.0);
			}
		}
	}
	const int32 Low = Under.FilterByPredicate([](const double Height) { return Height < 570.0; }).Num();
	const int32 High = Under.Num() - Low;
	TestEqual(TEXT("no street under it where it is low"), Low, 0);
	TestTrue(FString::Printf(TEXT("streets under it where it is high (%d)"), High), High >= 2);
	return true;
}

#endif
