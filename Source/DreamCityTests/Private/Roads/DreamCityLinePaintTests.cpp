// Copyright DreamMoon. All Rights Reserved.

// A road's paint as its class says: the centre line white, yellow, two yellow or broken; the lines between lanes unbroken,
// or broken but for the last 30 m before the stop line their lanes come to.

#include "DreamCityProject.h"
#include "DreamCityRoadSurface.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLinePaintTests
{
	/** A road 100 m along +X, 12 m wide with 3 m sidewalks, two lanes each way, cut 10 m in from each node with a 4 m crossing and
	 *  a stop line at each end: its paint runs from 15 m to 85 m. */
	FDreamCityRoadSurfaceInput Road()
	{
		FDreamCityRoadSurfaceInput Input;
		Input.SubEdge = FDreamCityId(EDreamCityIdKind::Edge, 1);
		Input.Centerline = { FVector(0.0, 0.0, 0.0), FVector(10000.0, 0.0, 0.0) };
		FDreamCityRoadProfile& Profile = Input.Profile;
		Profile.LeftHalfWidth = 600;
		Profile.RightHalfWidth = 600;
		Profile.LeftSidewalk = 300;
		Profile.RightSidewalk = 300;
		Profile.ForwardLanes = 2;
		Profile.BackwardLanes = 2;
		// Seen from each end's node: at the start driving along +X, its right +Y; at the end driving back, its right -Y.
		FDreamCityJunctionCut Start;
		Start.Setback = 1000;
		Start.Left = FVector2D(1000, -600);
		Start.Right = FVector2D(1000, 600);
		Start.StreetLeft = FVector2D(1000, -900);
		Start.StreetRight = FVector2D(1000, 900);
		FDreamCityJunctionCut End;
		End.Setback = 1000;
		End.Left = FVector2D(9000, 600);
		End.Right = FVector2D(9000, -600);
		End.StreetLeft = FVector2D(9000, 900);
		End.StreetRight = FVector2D(9000, -900);
		Input.Start = { Start, 400, true };
		Input.End = { End, 400, true };
		return Input;
	}

	constexpr double PaintFrom = 1500.0;
	constexpr double PaintTo = 8500.0;

	/** The markings of a kind whose points all lie Y off the centreline, each as the span of X it runs over. */
	TArray<TPair<double, double>> Spans(const FDreamCityRoadSurface& Surface, const EDreamCityRoadMarking Kind, const double Y, bool* bOutYellow = nullptr)
	{
		TArray<TPair<double, double>> Out;
		for (const FDreamCityRoadMarking& Line : Surface.Markings)
		{
			if (Line.Kind == Kind && Line.Points.Num() >= 2 && !Line.Points.ContainsByPredicate([Y](const FVector& Point) { return FMath::Abs(Point.Y - Y) > 0.5; }))
			{
				Out.Emplace(Line.Points[0].X, Line.Points.Last().X);
				if (bOutYellow)
				{
					*bOutYellow = Line.bYellow;
				}
			}
		}
		Out.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
		return Out;
	}
}

using namespace DreamCityLinePaintTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCentreLineTest, "DreamCity.Roads.Paint.ACentreLineIsPaintedAsItsClassSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCentreLineTest::RunTest(const FString& Parameters)
{
	// As a road has always been: one white line, unbroken, from paint's start to its end.
	{
		bool bYellow = true;
		const TArray<TPair<double, double>> White = Spans(BuildRoadSurface(Road()), EDreamCityRoadMarking::Centre, 0.0, &bYellow);
		TestTrue(FString::Printf(TEXT("white: one unbroken line (%d)"), White.Num()), White.Num() == 1 && FMath::IsNearlyEqual(White[0].Key, PaintFrom, 1.0)
			&& FMath::IsNearlyEqual(White[0].Value, PaintTo, 1.0) && !bYellow);
	}
	// Yellow: the same line, yellow.
	{
		FDreamCityRoadSurfaceInput Input = Road();
		Input.Profile.CentreLine = EDreamCityCentreLine::Yellow;
		bool bYellow = false;
		const TArray<TPair<double, double>> Yellow = Spans(BuildRoadSurface(Input), EDreamCityRoadMarking::Centre, 0.0, &bYellow);
		TestTrue(TEXT("yellow: one unbroken yellow line"), Yellow.Num() == 1 && bYellow);
	}
	// Two yellow lines, 15 cm either side of the middle, and none on it.
	{
		FDreamCityRoadSurfaceInput Input = Road();
		Input.Profile.CentreLine = EDreamCityCentreLine::DoubleYellow;
		const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
		bool bLeft = false;
		bool bRight = false;
		const TArray<TPair<double, double>> Left = Spans(Surface, EDreamCityRoadMarking::Centre, -15.0, &bLeft);
		const TArray<TPair<double, double>> Right = Spans(Surface, EDreamCityRoadMarking::Centre, 15.0, &bRight);
		TestTrue(TEXT("double yellow: a yellow line each side of the middle"), Left.Num() == 1 && Right.Num() == 1 && bLeft && bRight);
		TestEqual(TEXT("and none on it"), Spans(Surface, EDreamCityRoadMarking::Centre, 0.0).Num(), 0);
	}
	// Broken: white dashes 5 m long, 5 m apart, from where the paint starts.
	{
		FDreamCityRoadSurfaceInput Input = Road();
		Input.Profile.CentreLine = EDreamCityCentreLine::Dashed;
		bool bYellow = true;
		const TArray<TPair<double, double>> Dashes = Spans(BuildRoadSurface(Input), EDreamCityRoadMarking::Centre, 0.0, &bYellow);
		bool bEven = Dashes.Num() == 7 && !bYellow;
		for (int32 Dash = 0; bEven && Dash < Dashes.Num(); ++Dash)
		{
			bEven &= FMath::IsNearlyEqual(Dashes[Dash].Key, PaintFrom + 1000.0 * Dash, 1.0) && FMath::IsNearlyEqual(Dashes[Dash].Value - Dashes[Dash].Key, 500.0, 1.0);
		}
		TestTrue(FString::Printf(TEXT("dashed: seven white dashes 5 m long every 10 m (%d)"), Dashes.Num()), bEven);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLaneLineTest, "DreamCity.Roads.Paint.ALaneLineIsBrokenButBeforeItsStopLine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLaneLineTest::RunTest(const FString& Parameters)
{
	// Unbroken, as a road has always been.
	TestEqual(TEXT("solid: one line between the lanes each way"), Spans(BuildRoadSurface(Road()), EDreamCityRoadMarking::Lane, 300.0).Num(), 1);

	// Broken: the lanes going +X, right of the middle, come to the stop line at 85 m and the line between them is unbroken over
	// the 30 m before it, dashes 6 m long and 9 m apart before that; the lanes going back come to the one at 15 m.
	FDreamCityRoadSurfaceInput Input = Road();
	Input.Profile.LaneLine = EDreamCityLaneLine::Dashed;
	const FDreamCityRoadSurface Surface = BuildRoadSurface(Input);
	const TArray<TPair<double, double>> Forward = Spans(Surface, EDreamCityRoadMarking::Lane, 300.0);
	const TArray<TPair<double, double>> Backward = Spans(Surface, EDreamCityRoadMarking::Lane, -300.0);
	TestTrue(FString::Printf(TEXT("forward: dashes, then unbroken over the last 30 m (%d pieces)"), Forward.Num()), Forward.Num() >= 3
		&& FMath::IsNearlyEqual(Forward.Last().Key, PaintTo - 3000.0, 1.0) && FMath::IsNearlyEqual(Forward.Last().Value, PaintTo, 1.0)
		&& FMath::IsNearlyEqual(Forward[0].Key, PaintFrom, 1.0) && FMath::IsNearlyEqual(Forward[0].Value - Forward[0].Key, 600.0, 1.0)
		&& FMath::IsNearlyEqual(Forward[1].Key - Forward[0].Value, 900.0, 1.0));
	TestTrue(FString::Printf(TEXT("backward: unbroken over the first 30 m, then dashes (%d pieces)"), Backward.Num()), Backward.Num() >= 3
		&& FMath::IsNearlyEqual(Backward[0].Key, PaintFrom, 1.0) && FMath::IsNearlyEqual(Backward[0].Value, PaintFrom + 3000.0, 1.0)
		&& FMath::IsNearlyEqual(Backward[1].Value - Backward[1].Key, 600.0, 1.0));

	// Where its lanes stop at no line, broken all the way.
	Input.End.bStop = false;
	const TArray<TPair<double, double>> Running = Spans(BuildRoadSurface(Input), EDreamCityRoadMarking::Lane, 300.0);
	TestTrue(TEXT("no stop line: no unbroken stretch"), !Running.IsEmpty() && Running.Last().Value - Running.Last().Key <= 600.0 + 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPaintWordsTest, "DreamCity.Roads.Paint.TheDctSaysHowAClassIsPainted",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPaintWordsTest::RunTest(const FString& Parameters)
{
	const auto Compile = [](const FString& Class)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Painted.dct"), FString::Printf(TEXT(R"DCT(city Painted(Seed = 1)
{
    Boundary = rect(Size = (200m, 200m), Center = (0m, 0m));
    network {
        Main = line((-90m, 0m), (90m, 0m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (2, 2); %s }
    }
    district Town { Fill = none; }
}
)DCT"), *Class));
		return DreamCity::Project::CompileCity(TEXT("Cities/Painted.dct"), DreamCityTests::SmallSources(Files));
	};
	const FDreamCityCompiledCity Painted = Compile(TEXT("CentreLine = DoubleYellow; LaneLine = Dashed;"));
	const FDreamCityRoadClass* Avenue = Painted.Definition.Classes.FindByPredicate([](const FDreamCityRoadClass& Each) { return Each.Name == TEXT("Avenue"); });
	TestTrue(TEXT("read"), !Painted.HasErrors() && Avenue && Avenue->Street.CentreLine == EDreamCityCentreLine::DoubleYellow && Avenue->Street.LaneLine == EDreamCityLaneLine::Dashed);
	const auto Says = [](const FDreamCityCompiledCity& City, const TCHAR* What)
	{
		return City.Diagnostics.ContainsByPredicate([What](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error && Each.Message.Contains(What); });
	};
	TestTrue(TEXT("a centre line it does not know"), Says(Compile(TEXT("CentreLine = Purple;")), TEXT("CentreLine is White")));
	TestTrue(TEXT("a lane line it does not know"), Says(Compile(TEXT("LaneLine = Dotted;")), TEXT("LaneLine is Solid")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
