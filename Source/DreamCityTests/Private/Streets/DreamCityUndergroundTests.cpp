// Copyright DreamMoon. All Rights Reserved.

// An underground street: a way for people on foot under a street, deep enough to be roofed over, along it inside the city;
// stairs down to it every so far, on alternate sides, each from a landing level with the sidewalk just behind the street line,
// going down along the street and then under it to the way; none too near another street. The .dct draws them as sunken
// roads of the classes it names, on a level of their own, and says what is wrong with an underground it cannot take;
// people step from the sidewalks down the stairs to the way; and what the bake draws meets, with no hole and no step.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "DreamCityUnderground.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityUndergroundTests
{
	/** Three streets across a town, an underground street under the middle one. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Under(Seed = 5)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        Avenue = line((-160m, 0m), (160m, 0m), Class = Street);
        North  = line((-160m, 60m), (160m, 60m), Class = Street);
        South  = line((-160m, -60m), (160m, -60m), Class = Street);
        underground Mall { Under = Avenue; Class = Concourse; Stairs = Stair; Depth = 7m; Entrances = 60m; }
        class Street    { Width = 12m; Sidewalk = 3m; }
        class Concourse { Width = 10m; Sidewalk = 0m; Foot = true; }
        class Stair     { Width = 3m;  Sidewalk = 0m; Foot = true; }
    }
    district All { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m, MinArea = 60m2); Height = 9m; Grammar = Box; }
}
)DCT");

	FString TownWith(const TCHAR* Underground)
	{
		return FString(Town).Replace(TEXT("underground Mall { Under = Avenue; Class = Concourse; Stairs = Stair; Depth = 7m; Entrances = 60m; }"), Underground);
	}
}

using namespace DreamCityUndergroundTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUndergroundLinesTest, "DreamCity.Streets.Underground.AWayUnderTheStreetAndStairsDownToIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUndergroundLinesTest::RunTest(const FString& Parameters)
{
	const TArray<FVector> Street = { FVector(-20000.0, 0.0, 0.0), FVector(20000.0, 0.0, 0.0) };
	FDreamCityUndergroundSpec Spec;
	Spec.Depth = 700.0;
	Spec.Entrances = 6000.0;
	Spec.StreetHalfWidth = 900.0;
	Spec.Kerb = 15.0;
	Spec.Boundary = { FVector2D(-15000.0, -10000.0), FVector2D(15000.0, -10000.0), FVector2D(15000.0, 10000.0), FVector2D(-15000.0, 10000.0) };
	// A street across it at 3000 cm: no stair comes near it.
	Spec.Others = { { FVector(3000.0, -20000.0, 0.0), FVector(3000.0, 20000.0, 0.0) } };
	Spec.OtherHalfWidths = { 900.0 };
	TArray<FDreamCityUndergroundLine> Lines;
	FString Why;
	if (!TestTrue(TEXT("an underground street is made"), DreamCity::MakeUnderground(Street, Spec, Lines, Why)))
	{
		AddError(Why);
		return false;
	}
	const FDreamCityUndergroundLine& Way = Lines[0];
	TestFalse(TEXT("the way first"), Way.bStair);
	TestEqual(TEXT("inside the city, short of its edge by the inset"), Way.Points[0].X, -15000.0 + Spec.Inset, 101.0);
	TestEqual(TEXT("to the far edge"), Way.Points.Last().X, 15000.0 - Spec.Inset, 101.0);
	TestFalse(TEXT("all of it under the street's middle, Depth down"),
		Way.Points.ContainsByPredicate([](const FVector& Point) { return !FMath::IsNearlyEqual(Point.Z, -700.0) || !FMath::IsNearlyZero(Point.Y); }));

	int32 Stairs = 0;
	int32 Wrong = 0;
	double LastSide = 0.0;
	for (int32 Index = 1; Index < Lines.Num(); ++Index)
	{
		const FDreamCityUndergroundLine& Stair = Lines[Index];
		++Stairs;
		const TArray<FVector>& Points = Stair.Points;
		const double Side = FMath::Sign(Points[0].Y);
		// A landing level with the sidewalk, half a metre behind the street line, then back to the stair's line.
		Wrong += !FMath::IsNearlyEqual(FMath::Abs(Points[0].Y), 950.0) || !FMath::IsNearlyEqual(Points[0].Z, 15.0) || !FMath::IsNearlyEqual(Points[1].Z, 15.0)
			|| !FMath::IsNearlyEqual(Points[2].Z, 15.0) || !FMath::IsNearlyEqual(FMath::Abs(Points[1].Y), 900.0 + 150.0) ? 1 : 0;
		// Down along the street, never back up, to the way's depth, then across under it to its middle.
		for (int32 Point = 3; Point + 1 < Points.Num(); ++Point)
		{
			Wrong += Points[Point].Z > Points[Point - 1].Z || Points[Point].X < Points[Point - 1].X ? 1 : 0;
		}
		Wrong += !FMath::IsNearlyEqual(Points[Points.Num() - 2].Z, -700.0) || !FMath::IsNearlyZero(Points.Last().Y) || !FMath::IsNearlyEqual(Points.Last().Z, -700.0) ? 1 : 0;
		// Two steps of run for each of depth.
		Wrong += !FMath::IsNearlyEqual(Points[Points.Num() - 2].X - Points[2].X, 2.0 * 700.0, 1.0) ? 1 : 0;
		Wrong += Side == LastSide ? 1 : 0;
		LastSide = Side;
		// Clear of the street across.
		Wrong += Points.ContainsByPredicate([](const FVector& Point) { return FMath::Abs(Point.X - 3000.0) < 900.0 + 300.0 + 150.0 && Point.Z > -700.0; }) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("stairs (%d)"), Stairs), Stairs >= 3);
	TestEqual(TEXT("each as it should be, on the other side from the last"), Wrong, 0);

	// Nothing of the street inside the city: none.
	FDreamCityUndergroundSpec Outside = Spec;
	Outside.Boundary = { FVector2D(30000.0, 30000.0), FVector2D(31000.0, 30000.0), FVector2D(31000.0, 31000.0) };
	TestFalse(TEXT("no way where its street lies outside the city"), DreamCity::MakeUnderground(Street, Outside, Lines, Why));

	// Along a stretch of the street: the way keeps to it, inside the city still, and so do its stairs.
	FDreamCityUndergroundSpec Stretch = Spec;
	Stretch.AlongFrom = 10000.0;
	Stretch.AlongTo = 20000.0;
	if (TestTrue(TEXT("a way along a stretch of the street"), DreamCity::MakeUnderground(Street, Stretch, Lines, Why)))
	{
		TestEqual(TEXT("from where the stretch starts"), Lines[0].Points[0].X, -10000.0, 1.0);
		TestEqual(TEXT("to where it ends"), Lines[0].Points.Last().X, 0.0, 1.0);
		TestFalse(TEXT("its stairs within it"), Lines.ContainsByPredicate([](const FDreamCityUndergroundLine& Line)
			{
				return Line.Points.ContainsByPredicate([](const FVector& Point) { return Point.X > 1.0; });
			}));
	}
	Stretch.AlongFrom = 35000.0;
	Stretch.AlongTo = 40000.0;
	TestFalse(TEXT("none along a stretch outside the city"), DreamCity::MakeUnderground(Street, Stretch, Lines, Why));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUndergroundCityTest, "DreamCity.Streets.Underground.TheCityDrawsItAndPeopleWalkDownToIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUndergroundCityTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Under.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Under.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	if (City.HasErrors())
	{
		return false;
	}
	// Sunken roads of its classes, on one level below the ground.
	int32 Ways = 0;
	int32 Stairs = 0;
	for (const FDreamCityRoad& Road : City.Definition.Roads)
	{
		Ways += Road.Class == TEXT("Concourse") && Road.Layer == -1 ? 1 : 0;
		Stairs += Road.Class == TEXT("Stair") && Road.Layer == -1 ? 1 : 0;
	}
	TestEqual(TEXT("one way"), Ways, 1);
	TestTrue(FString::Printf(TEXT("and its stairs (%d)"), Stairs), Stairs >= 3);

	// People step from the sidewalks onto the stairs and down to the way.
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TMap<int32, TArray<int32>> Next;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		Next.FindOrAdd(Walk.Start).Add(Walk.End);
		Next.FindOrAdd(Walk.End).Add(Walk.Start);
	}
	int32 From = INDEX_NONE;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		if (Walk.Kind == EDreamCityWalkwayKind::Sidewalk && Walk.Points[0].Z > -100.0)
		{
			From = Walk.Start;
			break;
		}
	}
	TSet<int32> Reached = { From };
	TArray<int32> Open = { From };
	bool bDown = false;
	while (!Open.IsEmpty())
	{
		const int32 At = Open.Pop();
		bDown |= Layout.Traffic.WalkNodes.IsValidIndex(At) && Layout.Traffic.WalkNodes[At].Z < -600.0;
		for (const int32 To : Next.FindRef(At))
		{
			if (!Reached.Contains(To))
			{
				Reached.Add(To);
				Open.Add(To);
			}
		}
	}
	TestTrue(TEXT("from a sidewalk down the stairs to the way"), bDown);

	// Baked, it meets: no hole and no step anywhere in the town.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestNotNull(TEXT("a tunnel"), Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Tunnel; }));
	const TArray<FVector2D> Ring = { FVector2D(-14000.0, -9000.0), FVector2D(14000.0, -9000.0), FVector2D(14000.0, 9000.0), FVector2D(-14000.0, 9000.0) };
	const FDreamCitySeams Seams = DreamCity::FindSeams(Data->Surfaces, Ring);
	TestEqual(TEXT("no hole"), Seams.Holes.Num(), 0);
	TestEqual(TEXT("no step"), Seams.Steps.Num(), 0);
	for (const FVector& Step : Seams.Steps)
	{
		AddInfo(FString::Printf(TEXT("a step at %s"), *Step.ToString()));
	}

	// Each covered junction below the ground, of the way and a stair, is walled round its corners from its floor to its roof:
	// nothing looks out of it into the ground.
	const FDreamCitySurfaceMesh* Tunnel = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Tunnel; });
	int32 Corners = 0;
	int32 Unwalled = 0;
	for (int32 Node = 0; Tunnel && Node < Layout.Network.Nodes.Num() && Node < Layout.Streets.Junctions.Num(); ++Node)
	{
		const FDreamCityNode& Here = Layout.Network.Nodes[Node];
		if (Here.Layer >= 0 || -Here.Position.Z < DreamCity::TunnelHeadroom + DreamCity::TunnelRoof)
		{
			continue;
		}
		for (const TArray<FVector2D>& Kerb : Layout.Streets.Junctions[Node].Kerbs)
		{
			for (int32 Index = 0; Index + 1 < Kerb.Num(); ++Index)
			{
				if (FVector2D::Distance(Kerb[Index], Kerb[Index + 1]) < 50.0)
				{
					continue;
				}
				++Corners;
				const FVector Middle(FVector2D((Kerb[Index] + Kerb[Index + 1]) * 0.5), Here.Position.Z + DreamCity::TunnelHeadroom * 0.5);
				bool bWalled = false;
				for (int32 Triangle = 0; !bWalled && Triangle + 2 < Tunnel->Indices.Num(); Triangle += 3)
				{
					const FVector Closest = FMath::ClosestPointOnTriangleToPoint(Middle, FVector(Tunnel->Positions[Tunnel->Indices[Triangle]]),
						FVector(Tunnel->Positions[Tunnel->Indices[Triangle + 1]]), FVector(Tunnel->Positions[Tunnel->Indices[Triangle + 2]]));
					bWalled = FVector::Distance(Closest, Middle) < 2.0;
				}
				Unwalled += bWalled ? 0 : 1;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("covered junctions below the ground (%d corners)"), Corners), Corners > 0);
	TestEqual(TEXT("each walled round its corners"), Unwalled, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUndergroundWrongTest, "DreamCity.Streets.Underground.TheDctSaysWhatIsWrongWithOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityUndergroundWrongTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Wrong : {
		TEXT("underground Mall { Under = Avenue; Class = Street; Stairs = Stair; }"),
		TEXT("underground Mall { Under = Nowhere; Class = Concourse; Stairs = Stair; }"),
		TEXT("underground Mall { Under = Avenue; Class = Concourse; Stairs = Stair; Depth = 3m; }"),
		TEXT("underground Mall { Under = Avenue; Class = Concourse; }"),
		TEXT("underground Mall { Under = Avenue; Class = Concourse; Stairs = Stair; Width = 8m; }"),
		TEXT("underground Mall { Under = Avenue; Class = Concourse; Stairs = Stair; Along = 100m .. 50m; }"),
		TEXT("underground Mall { Under = Avenue; Class = Concourse; Stairs = Stair; Along = 100m; }") })
	{
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(TownWith(Wrong));
		TestTrue(FString::Printf(TEXT("refused: %s"), Wrong), Result.HasErrors());
	}
	return true;
}

#endif
