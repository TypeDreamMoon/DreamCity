// Copyright DreamMoon. All Rights Reserved.

// Walkways over a street's sidewalks: one along each side against its street line, a floor up; stairs down from them onto
// the sidewalks by the kerb, each side its own; bridges across between them, never across a stair. The .dct draws them as
// raised ways for people on foot of the classes it names, on a level of their own, and says what is wrong with a walkway it
// cannot take; people climb the stairs from the sidewalks to them; the buildings along them stand against them, told how
// high they run, and open onto them at their floor; and what the bake draws meets, with no hole and no step.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "DreamCityViaducts.h"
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

namespace DreamCityWalkwayTests
{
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

	// Along a stretch of the street: the walkways keep to it, and their stairs and bridges with them.
	FDreamCityWalkwaySpec Stretch = Spec;
	Stretch.AlongFrom = 22000.0;
	Stretch.AlongTo = 30000.0;
	if (TestTrue(TEXT("walkways along a stretch of the street"), DreamCity::MakeWalkways(Street, Stretch, Lines, Why)))
	{
		TestFalse(TEXT("all of them within it"), Lines.ContainsByPredicate([](const FDreamCityWalkwayLine& Line)
			{
				return Line.Points.ContainsByPredicate([](const FVector& Point) { return Point.X < 2000.0 - 1.0 || Point.X > 10000.0 + 1.0; });
			}));
		TestTrue(TEXT("from where it starts"), FMath::IsNearlyEqual(Lines[0].Points[0].X, 2000.0, 1.0));
	}
	Stretch.AlongFrom = 0.0;
	Stretch.AlongTo = 4000.0;
	TestFalse(TEXT("none along a stretch outside the city"), DreamCity::MakeWalkways(Street, Stretch, Lines, Why));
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

	// What holds them up is lighter than a road's: slender columns under a slab FootDeckThickness deep.
	int32 Columns = 0;
	int32 Heavy = 0;
	for (const FDreamCityPier& Pier : DreamCity::PlacePiers(Layout))
	{
		const FDreamCitySubEdge* Edge = Layout.Network.SubEdges.FindByPredicate([&Pier](const FDreamCitySubEdge& Each) { return Each.Id == Pier.SubEdge; });
		if (!Edge || (Edge->Class != TEXT("Deck") && Edge->Class != TEXT("Stair")))
		{
			continue;
		}
		++Columns;
		Heavy += !Pier.bFoot ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("the walkways stand on columns (%d)"), Columns), Columns > 4);
	TestEqual(TEXT("slender ones, none a road's pier"), Heavy, 0);
	// Each to one side of the sidewalk under it, flush with its walkway's edge: none on the line people walk below, a
	// column's half and 60 cm off it.
	int32 OnTheLine = 0;
	for (const FDreamCityPier& Pier : DreamCity::PlacePiers(Layout))
	{
		for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
		{
			if (!Pier.bFoot || Walk.Kind != EDreamCityWalkwayKind::Sidewalk || Walk.Points.Num() < 2 || Walk.Points[0].Z > 100.0)
			{
				continue;
			}
			double Nearest = TNumericLimits<double>::Max();
			for (int32 Index = 0; Index + 1 < Walk.Points.Num(); ++Index)
			{
				const FVector2D A(Walk.Points[Index]);
				const FVector2D AB = FVector2D(Walk.Points[Index + 1]) - A;
				const double T = AB.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(FVector2D(Pier.Foot) - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
				Nearest = FMath::Min(Nearest, FVector2D::Distance(FVector2D(Pier.Foot), A + AB * T));
			}
			OnTheLine += Nearest < 60.0 + DreamCity::FootColumn * 0.5 - 1.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("no column on a sidewalk's line"), OnTheLine, 0);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkwayFrontsTest, "DreamCity.Streets.Walkways.TheBuildingsAlongThemOpenOntoThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWalkwayFrontsTest::RunTest(const FString& Parameters)
{
	// The buildings along the avenue stand 2 m back from its street lines, which the walkways run against.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Over.dct"), FString(Town).Replace(TEXT("Height = 12m; Grammar = Box; }"), TEXT("Height = 12m; Grammar = Box; Setback = setback(Street = 2m); }")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Over.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);

	// Where a walkway runs against a lot along it: on its street line, at the walkway's floor, the lot standing 2 m back.
	const TArray<FDreamCityWalkwayFront> Fronts = DreamCity::WalkwayFronts(Built.Layout);
	TestTrue(FString::Printf(TEXT("the walkways run against the lots along them (%d)"), Fronts.Num()), Fronts.Num() > 6);
	int32 Wrong = 0;
	for (const FDreamCityWalkwayFront& Front : Fronts)
	{
		Wrong += !FMath::IsNearlyEqual(FMath::Abs(Front.From.Y), 1200.0, 2.0) || !FMath::IsNearlyEqual(FMath::Abs(Front.To.Y), 1200.0, 2.0)
			|| !FMath::IsNearlyEqual(Front.Floor, 615.0, 1.0) || !FMath::IsNearlyEqual(Front.Depth, 200.0, 1.0) || !FMath::IsNearlyEqual(FMath::Abs(Front.Inward.Y), 1.0, 1e-3) ? 1 : 0;
	}
	TestEqual(TEXT("each on the street line, at the walkway's floor, 2 m deep"), Wrong, 0);

	// Baked: the strip each stands back across is floored at the walkway's height, and the walkway's parapet on the buildings'
	// side stands aside in front of them, while the one on the street's side stands.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	double Floored = 0.0;
	int32 BuildingSide = 0;
	int32 StreetSide = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector3f A = Surface.Positions[Surface.Indices[Index]];
			const FVector3f B = Surface.Positions[Surface.Indices[Index + 1]];
			const FVector3f C = Surface.Positions[Surface.Indices[Index + 2]];
			const FVector3f Middle = (A + B + C) / 3.0f;
			const FVector3f Normal = FVector3f::CrossProduct(B - A, C - A);
			if (Surface.Kind == EDreamCitySurfaceKind::Sidewalk && FMath::Abs(Middle.Z - 615.0f) < 2.0f && FMath::Abs(Middle.Y) > 1205.0f && FMath::Abs(Middle.Y) < 1395.0f)
			{
				Floored += Normal.Size() * 0.5;
			}
			// A parapet's face along the avenue, a walkway's floor up: on its edge by the buildings, or by the street.
			if (Surface.Kind == EDreamCitySurfaceKind::Viaduct && FMath::Abs(Middle.X) < 6000.0 && Middle.Z > 620.0f && Middle.Z < 615.0f + DreamCity::DeckParapet
				&& FMath::Abs(Normal.GetSafeNormal().Y) > 0.9f)
			{
				BuildingSide += FMath::Abs(FMath::Abs(Middle.Y) - 1200.0f) < 40.0f ? 1 : 0;
				StreetSide += FMath::Abs(FMath::Abs(Middle.Y) - 950.0f) < 40.0f ? 1 : 0;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the strips floored: %.0f m2"), Floored / 1e4), Floored > 100.0 * 1e4);
	TestTrue(FString::Printf(TEXT("the parapet stands by the street (%d faces)"), StreetSide), StreetSide > 10);
	TestEqual(TEXT("and aside by the buildings, at the stairs' landings too"), BuildingSide, 0);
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
		TEXT("walkway Upper { Over = Avenue; Class = Deck; Stairs = Stair; Width = 3m; }"),
		TEXT("walkway Upper { Over = Avenue; Class = Deck; Stairs = Stair; Along = 0m .. 0m; }") })
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(FString(Town).Replace(Walkway, Wrong));
		TestTrue(FString::Printf(TEXT("refused: %s"), Wrong), Result.HasErrors());
	}
	return true;
}
}

#endif
