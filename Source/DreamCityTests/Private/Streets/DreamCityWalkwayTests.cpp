// Copyright DreamMoon. All Rights Reserved.

// Walkways over a street's sidewalks: one along each side against its street line, a floor up; stairs down from them onto
// the sidewalks by the kerb, each side its own; bridges across between them, never across a stair. The .dct draws them as
// raised ways for people on foot of the classes it names, on a level of their own, and says what is wrong with a walkway it
// cannot take; people climb the stairs from the sidewalks to them; the buildings along them stand against them, told how
// high they run; and what the bake draws meets, with no hole and no step.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "DreamCityWalkways.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWalkwayTests
{
	/** An avenue with walkways over it, and two streets across it. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Over(Seed = 6)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        Avenue = line((-160m, 0m), (160m, 0m), Class = Street);
        West   = line((-80m, -110m), (-80m, 110m), Class = Lane);
        East   = line((80m, -110m), (80m, 110m), Class = Lane);
        walkway Upper { Over = Avenue; Class = Deck; Stairs = Stair; Height = 6m; Entrances = 60m; Crossings = 90m; }
        class Street { Width = 16m; Sidewalk = 4m; }
        class Lane   { Width = 8m; Sidewalk = 2m; }
        class Deck   { Width = 2.5m; Sidewalk = 0m; Foot = true; Piers = 12m; }
        class Stair  { Width = 1.2m; Sidewalk = 0m; Foot = true; Piers = 12m; }
    }
    district All { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m, MinArea = 60m2); Height = 12m; Grammar = Box; }
}
)DCT");

	const TCHAR* const Walkway = TEXT("walkway Upper { Over = Avenue; Class = Deck; Stairs = Stair; Height = 6m; Entrances = 60m; Crossings = 90m; }");
}

using namespace DreamCityWalkwayTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkwayLinesTest, "DreamCity.Streets.Walkways.WalkwaysOverBothSidewalksStairsDownAndBridgesAcross",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkwayLinesTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Street = { FVector(-20000.0, 0.0, 0.0), FVector(20000.0, 0.0, 0.0) };
	FDreamCityWalkwaySpec Spec;
	Spec.Height = 600.0;
	Spec.Entrances = 6000.0;
	Spec.Crossings = 9000.0;
	Spec.HalfWidth = 800.0;
	Spec.Sidewalk = 400.0;
	Spec.Kerb = 15.0;
	Spec.WalkwayWidth = 250.0;
	Spec.StairWidth = 120.0;
	Spec.Boundary = { FVector2D(-15000.0, -10000.0), FVector2D(15000.0, -10000.0), FVector2D(15000.0, 10000.0), FVector2D(-15000.0, 10000.0) };
	TArray<FDreamCityWalkwayLine> Lines;
	FString Why;
	if (!TestTrue(TEXT("walkways are made"), DreamCity::MakeWalkways(Street, Spec, Lines, Why)))
	{
		AddError(Why);
		return false;
	}
	const double Floor = 15.0 + 600.0;
	const double WalkwayAt = 800.0 + 400.0 - 125.0;
	const double StairAt = 800.0 + DreamCity::WalkwayStairFromKerb + 60.0;
	int32 Walkways = 0;
	int32 Stairs = 0;
	int32 Crossings = 0;
	int32 Wrong = 0;
	TArray<TPair<double, double>> StairStretches;
	TArray<double> CrossingsAt;
	for (const FDreamCityWalkwayLine& Line : Lines)
	{
		const TArray<FVector>& Points = Line.Points;
		switch (Line.Kind)
		{
		case EDreamCityWalkwayLine::Walkway:
			++Walkways;
			// Against the street line, a floor over the sidewalk, inside the city less the inset.
			Wrong += Points.ContainsByPredicate([&](const FVector& Point) { return !FMath::IsNearlyEqual(FMath::Abs(Point.Y), WalkwayAt) || !FMath::IsNearlyEqual(Point.Z, Floor); }) ? 1 : 0;
			Wrong += FMath::Abs(Points[0].X - (-15000.0 + Spec.Inset)) > 101.0 ? 1 : 0;
			break;
		case EDreamCityWalkwayLine::Stair:
			++Stairs;
			// From the walkway's middle across to the stair's line by the kerb, then down along the street onto the sidewalk.
			Wrong += !FMath::IsNearlyEqual(FMath::Abs(Points[0].Y), WalkwayAt) || !FMath::IsNearlyEqual(FMath::Abs(Points[1].Y), StairAt) || !FMath::IsNearlyEqual(Points[1].Z, Floor) ? 1 : 0;
			Wrong += !FMath::IsNearlyEqual(Points.Last().Z, 15.0) || !FMath::IsNearlyEqual(Points.Last().X - Points[2].X, 2.0 * 600.0, 1.0) ? 1 : 0;
			for (int32 Index = 3; Index < Points.Num(); ++Index)
			{
				Wrong += Points[Index].Z > Points[Index - 1].Z ? 1 : 0;
			}
			StairStretches.Emplace(Points[0].X, Points.Last().X);
			break;
		case EDreamCityWalkwayLine::Crossing:
			++Crossings;
			// Straight across from one walkway's middle to the other's.
			Wrong += Points.Num() != 2 || !FMath::IsNearlyEqual(Points[0].X, Points[1].X) || !FMath::IsNearlyEqual(Points[0].Y, -Points[1].Y)
				|| !FMath::IsNearlyEqual(FMath::Abs(Points[0].Y), WalkwayAt) || !FMath::IsNearlyEqual(Points[0].Z, Floor) ? 1 : 0;
			CrossingsAt.Add(Points[0].X);
			break;
		}
	}
	TestEqual(TEXT("a walkway a side"), Walkways, 2);
	TestTrue(FString::Printf(TEXT("stairs down (%d) and bridges across (%d)"), Stairs, Crossings), Stairs >= 6 && Crossings >= 2);
	TestEqual(TEXT("each where it should be"), Wrong, 0);
	int32 Crossed = 0;
	for (const double At : CrossingsAt)
	{
		Crossed += StairStretches.ContainsByPredicate([At](const TPair<double, double>& Stretch) { return At > Stretch.Key && At < Stretch.Value; }) ? 1 : 0;
	}
	TestEqual(TEXT("no bridge across a stair"), Crossed, 0);

	// A sidewalk too narrow for a walkway and a stair side by side: none.
	FDreamCityWalkwaySpec Narrow = Spec;
	Narrow.Sidewalk = 300.0;
	TestFalse(TEXT("none on a sidewalk too narrow"), DreamCity::MakeWalkways(Street, Narrow, Lines, Why));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkwayCityTest, "DreamCity.Streets.Walkways.TheCityDrawsThemAndTheBuildingsAlongThemKnow",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkwayCityTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Over.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Over.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	if (City.HasErrors())
	{
		return false;
	}
	TestTrue(TEXT("raised ways of its classes, on one level above the ground"), City.Definition.Roads.ContainsByPredicate([](const FDreamCityRoad& Road) { return Road.Class == TEXT("Deck") && Road.Layer == 1; })
		&& City.Definition.Roads.ContainsByPredicate([](const FDreamCityRoad& Road) { return Road.Class == TEXT("Stair") && Road.Layer == 1; }));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;

	// The buildings along the avenue stand against its street line under the walkways, and are told how high they run over
	// them; those along the lanes not.
	int32 Told = 0;
	int32 Wrongly = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const double* Height = Lot.Values.Find(DreamCity::LotValues::Walkway);
		double Middle = 0.0;
		double Nearest = TNumericLimits<double>::Max();
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Middle += Corner.Y / Lot.Polygon.Num();
			Nearest = FMath::Min(Nearest, FMath::Abs(Corner.Y));
		}
		if (Height)
		{
			++Told;
			Wrongly += !FMath::IsNearlyEqual(*Height + Lot.BaseZ, 615.0, 1.0) || FMath::Abs(Middle) > 4000.0 || Nearest > 1201.0 ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the buildings along the avenue are told (%d)"), Told), Told > 6);
	TestEqual(TEXT("how high the walkway runs, and only they"), Wrongly, 0);

	// From a sidewalk up a stair onto the walkways.
	TMap<int32, TArray<int32>> Next;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		Next.FindOrAdd(Walk.Start).Add(Walk.End);
		Next.FindOrAdd(Walk.End).Add(Walk.Start);
	}
	const FDreamCityWalkway* Start = Layout.Traffic.Walkways.FindByPredicate([](const FDreamCityWalkway& Walk) { return Walk.Kind == EDreamCityWalkwayKind::Sidewalk && Walk.Points[0].Z < 100.0; });
	bool bUp = false;
	if (TestNotNull(TEXT("a sidewalk"), Start))
	{
		TSet<int32> Reached = { Start->Start };
		TArray<int32> Open = { Start->Start };
		while (!Open.IsEmpty())
		{
			const int32 At = Open.Pop();
			bUp |= Layout.Traffic.WalkNodes.IsValidIndex(At) && Layout.Traffic.WalkNodes[At].Z > 500.0;
			for (const int32 To : Next.FindRef(At))
			{
				if (!Reached.Contains(To))
				{
					Reached.Add(To);
					Open.Add(To);
				}
			}
		}
	}
	TestTrue(TEXT("from a sidewalk up a stair to the walkways"), bUp);

	// Baked, it meets.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const TArray<FVector2D> Ring = { FVector2D(-14000.0, -9000.0), FVector2D(14000.0, -9000.0), FVector2D(14000.0, 9000.0), FVector2D(-14000.0, 9000.0) };
	const FDreamCitySeams Seams = DreamCity::FindSeams(Data->Surfaces, Ring);
	TestEqual(TEXT("no hole"), Seams.Holes.Num(), 0);
	TestEqual(TEXT("no step"), Seams.Steps.Num(), 0);
	for (int32 Index = 0; Index < Seams.Steps.Num(); ++Index)
	{
		AddInfo(FString::Printf(TEXT("a step at %s, %.0f cm"), *Seams.Steps[Index].ToString(), Seams.Drops[Index]));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkwayWrongTest, "DreamCity.Streets.Walkways.TheDctSaysWhatIsWrongWithOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkwayWrongTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Wrong : {
		TEXT("walkway Upper { Over = Avenue; Class = Street; Stairs = Stair; }"),
		TEXT("walkway Upper { Over = Nowhere; Class = Deck; Stairs = Stair; }"),
		TEXT("walkway Upper { Over = Avenue; Class = Deck; Stairs = Stair; Height = 2m; }"),
		TEXT("walkway Upper { Over = Avenue; Class = Deck; }"),
		TEXT("walkway Upper { Over = West; Class = Deck; Stairs = Stair; }"),
		TEXT("walkway Upper { Over = Avenue; Class = Deck; Stairs = Stair; Width = 3m; }") })
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(FString(Town).Replace(Walkway, Wrong));
		TestTrue(FString::Printf(TEXT("refused: %s"), Wrong), Result.HasErrors());
	}
	return true;
}

#endif
