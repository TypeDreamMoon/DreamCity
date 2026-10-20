// Copyright DreamMoon. All Rights Reserved.

// A raised road drawn as a line of heights changes grade where its points are: built, each change is a vertical curve, its
// grade easing from the one to the other along the road, and its ends where they were drawn.

#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityVerticalCurveTests
{
	using namespace DreamCityTests;

	// Level at 10 m for 300 m, then climbing 10% for 200 m, then level again.
	const TCHAR* const CrestCity = TEXT(R"DCT(city Crest(Seed = 21)
{
    Boundary = rect(Size = (1400m, 400m));

    network {
        Way = line((-500m, 0m, 10m), (-200m, 0m, 10m), (0m, 0m, 30m), (400m, 0m, 30m), Class = Freeway, Level = 1);
        class Freeway { Width = 20m; Sidewalk = 0m; Lanes = (2, 2); Access = Controlled; Speed = 100; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

using namespace DreamCityVerticalCurveTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVerticalCurveTest, "DreamCity.City.Raised.ARaisedRoadsGradeChangesAreVerticalCurves",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVerticalCurveTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Crest.dct"), CrestCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Crest.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityLayout Layout = DreamCity::BuildCity(City.Definition);
	// The road's middle along its carriageway, west to east.
	TArray<FVector> Middle;
	for (int32 SubEdge = 0; SubEdge < Layout.Network.SubEdges.Num() && SubEdge < Layout.Streets.Roads.Num(); ++SubEdge)
	{
		const FDreamCityRoadStrip& Carriageway = Layout.Streets.Roads[SubEdge].Carriageway;
		for (int32 Row = 0; Row < Carriageway.Left.Num() && Row < Carriageway.Right.Num(); ++Row)
		{
			Middle.Add((Carriageway.Left[Row] + Carriageway.Right[Row]) * 0.5);
		}
	}
	Middle.Sort([](const FVector& A, const FVector& B) { return A.X < B.X; });
	if (!TestTrue(TEXT("the road is built"), Middle.Num() > 20))
	{
		return true;
	}
	TestEqual(TEXT("its west end where it was drawn"), Middle[0].Z, 1000.0, 1.0);
	TestEqual(TEXT("its east end too"), Middle.Last().Z, 3000.0, 1.0);
	// Its grade from row to row changes a little at a time, not by the 10% a corner of its line turns through at once.
	double Steepest = 0.0;
	double Turn = 0.0;
	double TurnAt = 0.0;
	double PreviousGrade = 0.0;
	bool bPrevious = false;
	for (int32 Index = 1; Index < Middle.Num(); ++Index)
	{
		const double Run = FVector::Dist2D(Middle[Index - 1], Middle[Index]);
		if (Run < 100.0)
		{
			continue;
		}
		const double Grade = (Middle[Index].Z - Middle[Index - 1].Z) / Run;
		Steepest = FMath::Max(Steepest, Grade);
		if (bPrevious && FMath::Abs(Grade - PreviousGrade) > Turn)
		{
			Turn = FMath::Abs(Grade - PreviousGrade);
			TurnAt = Middle[Index - 1].X;
		}
		PreviousGrade = Grade;
		bPrevious = true;
	}
	TestTrue(FString::Printf(TEXT("it climbs at its drawn grade between its curves (%.3f)"), Steepest), FMath::IsNearlyEqual(Steepest, 0.1, 0.005));
	TestTrue(FString::Printf(TEXT("its grade turns gently (by %.3f at most, at x = %.0f m)"), Turn, TurnAt / 100.0), Turn < 0.02);
	return true;
}

#endif
