// Copyright DreamMoon. All Rights Reserved.

// Guide lines through a junction: where a road whose class says Guides comes into a junction, each lane turning across the
// oncoming -- left where traffic keeps right, right where it keeps left -- is painted a dashed line along each edge of its
// way through, inside the junction; lanes turning side by side share the line between them; a class that does not say
// Guides has none; and the bake paints them.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityGuides.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGuideLineTests
{
	/** Two avenues crossing at the origin, each of {Lanes} lanes each way; the north-south one 300 m long. */
	const TCHAR* const Town = TEXT(R"DCT(city Guides(Seed = 6)
{
    Drive = {Drive};
    Boundary = rect(Size = (300m, 300m));
    network {
        Main  = line((-160m, 0m), (160m, 0m), Class = Avenue);
        Cross = line((0m, -160m), (0m, 160m), Class = Avenue);
        class Avenue { Width = 20m; Sidewalk = 3m; Lanes = ({Lanes}, {Lanes}); Corner = 8m; Crossing = 4m; Priority = 2; Guides = {Guides}; }
    }
    district All { Fill = none; }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const TCHAR* Drive, const TCHAR* Guides, const TCHAR* Lanes = TEXT("2"), const bool bTee = false)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Text = FString(Town).Replace(TEXT("{Drive}"), Drive).Replace(TEXT("{Guides}"), Guides).Replace(TEXT("{Lanes}"), Lanes);
		if (bTee)
		{
			// The north-south avenue ends at the other: nothing goes straight on from it.
			Text = Text.Replace(TEXT("line((0m, -160m), (0m, 160m), Class = Avenue)"), TEXT("line((0m, -160m), (0m, 0m), Class = Avenue)"));
		}
		Files.Texts.Add(TEXT("Cities/Guides.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Guides.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}
}

using namespace DreamCityGuideLineTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGuideLinesTest, "DreamCity.Streets.Guides.TheLanesTurningAcrossAreLinedThroughTheJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGuideLinesTest::RunTest(const FString& Parameters)
{
	for (const TPair<const TCHAR*, EDreamCityTurn>& Drive : { TPair<const TCHAR*, EDreamCityTurn>(TEXT("Right"), EDreamCityTurn::Left), TPair<const TCHAR*, EDreamCityTurn>(TEXT("Left"), EDreamCityTurn::Right) })
	{
		const FDreamCityCompiledCity City = Compile(*this, Drive.Key, TEXT("true"));
		if (City.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const FDreamCityTraffic& Traffic = Built.Layout.Traffic;
		const TArray<FDreamCityGuideLine> Lines = DreamCity::Guides::GuideLines(Built.Layout);
		// Four approaches, the inner lane of each turning across: its two edges.
		TestEqual(FString::Printf(TEXT("keeping %s: two lines for each of the four approaches"), Drive.Key), Lines.Num(), 8);
		const FVector Junction = Built.Layout.Network.Nodes.ContainsByPredicate([](const FDreamCityNode& Node) { return Node.Links.Num() == 4; })
			? Built.Layout.Network.Nodes.FindByPredicate([](const FDreamCityNode& Node) { return Node.Links.Num() == 4; })->Position : FVector::ZeroVector;
		TMap<int32, TArray<const FDreamCityGuideLine*>> ByMovement;
		for (const FDreamCityGuideLine& Line : Lines)
		{
			const FDreamCityMovement& Movement = Traffic.Movements[Line.Movement];
			TestEqual(FString::Printf(TEXT("keeping %s: a line for a turn across"), Drive.Key), Movement.Turn, Drive.Value);
			ByMovement.FindOrAdd(Line.Movement).Add(&Line);
			// Inside the junction: from the cut the lane leaves to the one it turns onto, no further from its middle than
			// half the avenues and their sidewalks.
			const bool bInside = Algo::AllOf(Line.Points, [&Junction](const FVector& Point) { return FVector::Dist2D(Point, Junction) < 3500.0; });
			TestTrue(FString::Printf(TEXT("keeping %s: line of movement %d inside the junction"), Drive.Key, Line.Movement), bInside && Line.Points.Num() >= 2);
		}
		// A lane's two lines a lane wide apart, where it leaves and where it arrives.
		for (const TPair<int32, TArray<const FDreamCityGuideLine*>>& Pair : ByMovement)
		{
			if (!TestEqual(TEXT("two lines a lane"), Pair.Value.Num(), 2))
			{
				continue;
			}
			const double Width = Traffic.Lanes[Traffic.Movements[Pair.Key].From].Width;
			const double Start = FVector::Dist2D(Pair.Value[0]->Points[0], Pair.Value[1]->Points[0]);
			const double End = FVector::Dist2D(Pair.Value[0]->Points.Last(), Pair.Value[1]->Points.Last());
			TestTrue(FString::Printf(TEXT("a lane wide apart (%.0f and %.0f, the lane %.0f cm)"), Start, End, Width), FMath::IsNearlyEqual(Start, Width, 1.0) && FMath::IsNearlyEqual(End, Width, 1.0));
		}
	}

	// Where nothing goes straight on, the inner half of a road's lanes turn across: two lanes side by side, which share the
	// line between them -- three lines, not four -- and the road it meets turns across from its inner lane alone. A class that
	// says nothing has none.
	{
		const FDreamCityCompiledCity City = Compile(*this, TEXT("Right"), TEXT("true"), TEXT("4"), /*bTee=*/true);
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		TMap<int32, int32> PerApproach;
		for (const FDreamCityGuideLine& Line : DreamCity::Guides::GuideLines(Built.Layout))
		{
			const FDreamCityLane& Lane = Built.Layout.Traffic.Lanes[Built.Layout.Traffic.Movements[Line.Movement].From];
			++PerApproach.FindOrAdd(Built.Layout.Network.FindSubEdge(Lane.SubEdge) * 2 + (Lane.bForward ? 1 : 0));
		}
		TArray<int32> Counts;
		PerApproach.GenerateValueArray(Counts);
		Counts.Sort();
		TestEqual(TEXT("a tee: the stem's two lanes turning across share their middle line, the avenue's one has two"), Counts, TArray<int32>{ 2, 3 });
	}
	{
		const FDreamCityCompiledCity City = Compile(*this, TEXT("Right"), TEXT("false"));
		TestEqual(TEXT("a class that says nothing has none"), DreamCity::Guides::GuideLines(DreamCity::Project::BuildCity(City).Layout).Num(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGuideDashesTest, "DreamCity.Streets.Guides.ALineIsPaintedInDashes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGuideDashesTest::RunTest(const FString& Parameters)
{
	// Ten metres: dashes from 0, 2, 4, 6 and 8 m, each a metre long.
	const TArray<TArray<FVector>> Dashes = DreamCity::Guides::Dashes({ FVector(0, 0, 0), FVector(650, 0, 0), FVector(1000, 0, 0) });
	if (TestEqual(TEXT("five dashes"), Dashes.Num(), 5))
	{
		TestTrue(TEXT("the first from the start"), Dashes[0][0].Equals(FVector(0, 0, 0)) && Dashes[0].Last().Equals(FVector(100, 0, 0)));
		TestTrue(TEXT("one over a bend keeps its corner"), Dashes[3].Num() == 3 && Dashes[3][1].Equals(FVector(650, 0, 0)));
		TestTrue(TEXT("the last ends at 9 m"), Dashes[4].Last().Equals(FVector(900, 0, 0)));
	}

	// And the bake paints the lines: more paint with them than without.
	const auto Paint = [this](const TCHAR* Guides)
	{
		const FDreamCityCompiledCity City = Compile(*this, TEXT("Right"), Guides);
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		const FDreamCitySurfaceMesh* Marking = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Marking; });
		return Marking ? Marking->Indices.Num() / 3 : 0;
	};
	const int32 With = Paint(TEXT("true"));
	const int32 Without = Paint(TEXT("false"));
	TestTrue(FString::Printf(TEXT("the bake paints them (%d triangles of paint, %d without)"), With, Without), With > Without);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
