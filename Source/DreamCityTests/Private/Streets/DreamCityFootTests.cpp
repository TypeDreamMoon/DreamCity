// Copyright DreamMoon. All Rights Reserved.

// Ways for people on foot: a footbridge over a street, its stairs coming down beside the sidewalks, has no lanes and no paint,
// is walked along its middle, steps onto the sidewalks where its stairs end, and is paved in steps where it climbs steeply.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFootTests
{
	using namespace DreamCityTests;

	// A street along X; a footbridge 6 m over it, its stairs running down along each sidewalk to end 2 m from its middle.
	const TCHAR* const FootCity = TEXT(R"DCT(city Foot(Seed = 19)
{
    Boundary = rect(Size = (300m, 200m));

    network {
        Main   = line((-160m, 0m), (160m, 0m), Class = Street);
        Bridge = line((-30m, -8m, 0m), (-5m, -8m, 6m), (-5m, 8m, 6m), (-30m, 8m, 0m), Class = Footbridge, Level = 1);
        class Street     { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
        class Footbridge { Width = 3m; Sidewalk = 0m; Foot = true; Piers = 15m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

using namespace DreamCityFootTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFootTest, "DreamCity.Streets.Foot.AFootbridgeIsWalkedAcrossAndSteppedOntoTheSidewalks",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFootTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Foot.dct"), FootCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Foot.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FName Footbridge(TEXT("Footbridge"));
	const auto ClassOf = [&Layout](const FDreamCityId& SubEdge)
	{
		const int32 Index = Layout.Network.FindSubEdge(SubEdge);
		return Index == INDEX_NONE ? NAME_None : Layout.Network.SubEdges[Index].Class;
	};
	TestFalse(TEXT("no lane on the footbridge"), Layout.Traffic.Lanes.ContainsByPredicate([&](const FDreamCityLane& Lane) { return ClassOf(Lane.SubEdge) == Footbridge; }));
	const FDreamCityWalkway* Across = Layout.Traffic.Walkways.FindByPredicate([&](const FDreamCityWalkway& Walk) { return ClassOf(Walk.SubEdge) == Footbridge && Walk.Kind == EDreamCityWalkwayKind::Sidewalk; });
	TestNotNull(TEXT("it is walked along its middle"), Across);
	int32 Landings = 0;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		Landings += Walk.Kind == EDreamCityWalkwayKind::Corner && ClassOf(Walk.SubEdge) == Footbridge ? 1 : 0;
	}
	TestEqual(TEXT("and its stairs step onto the sidewalks at both ends"), Landings, 2);

	// From the south sidewalk to the north by the sidewalks, the bridge and its landings alone: no crossing, no turning round
	// the street's ends.
	TArray<TArray<int32>> Next;
	Next.SetNum(Layout.Traffic.WalkNodes.Num());
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		const bool bLanding = Walk.Kind == EDreamCityWalkwayKind::Corner && ClassOf(Walk.SubEdge) == Footbridge;
		if ((Walk.Kind == EDreamCityWalkwayKind::Sidewalk || bLanding) && Next.IsValidIndex(Walk.Start) && Next.IsValidIndex(Walk.End))
		{
			Next[Walk.Start].Add(Walk.End);
			Next[Walk.End].Add(Walk.Start);
		}
	}
	const auto NearestNode = [&Layout](const FVector2D& Where)
	{
		int32 Best = INDEX_NONE;
		double BestDistance = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Layout.Traffic.WalkNodes.Num(); ++Index)
		{
			const double Distance = FVector2D::Distance(FVector2D(Layout.Traffic.WalkNodes[Index]), Where);
			if (Distance < BestDistance)
			{
				BestDistance = Distance;
				Best = Index;
			}
		}
		return Best;
	};
	const int32 South = NearestNode(FVector2D(-14000.0, -600.0));
	const int32 North = NearestNode(FVector2D(-14000.0, 600.0));
	TSet<int32> Reached = { South };
	TArray<int32> Open = { South };
	while (!Open.IsEmpty())
	{
		const int32 At = Open.Pop();
		for (const int32 To : Next.IsValidIndex(At) ? Next[At] : TArray<int32>())
		{
			if (!Reached.Contains(To))
			{
				Reached.Add(To);
				Open.Add(To);
			}
		}
	}
	TestTrue(TEXT("over the street by the footbridge"), South != North && Reached.Contains(North));

	// Baked, its stairs in steps.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Paving = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Sidewalk; });
	if (TestNotNull(TEXT("the paving"), Paving))
	{
		TSet<int32> Treads;
		for (const FVector3f& Point : Paving->Positions)
		{
			if (Point.Z > 50.0f && Point.Z < 550.0f)
			{
				Treads.Add(FMath::RoundToInt32(Point.Z));
			}
		}
		TestTrue(FString::Printf(TEXT("its stairs climb in steps (%d heights between)"), Treads.Num()), Treads.Num() >= 20);
		// Along each side of a flight, beside each tread, a side standing down below the slope: taller than any riser.
		int32 Sides = 0;
		for (int32 Index = 0; Index + 2 < Paving->Indices.Num(); Index += 3)
		{
			const FVector3f A = Paving->Positions[Paving->Indices[Index]];
			const FVector3f B = Paving->Positions[Paving->Indices[Index + 1]];
			const FVector3f C = Paving->Positions[Paving->Indices[Index + 2]];
			const float Low = FMath::Min3(A.Z, B.Z, C.Z);
			const float High = FMath::Max3(A.Z, B.Z, C.Z);
			Sides += FMath::Abs(FVector3f::CrossProduct(B - A, C - A).GetSafeNormal().Z) < 0.05f && High - Low > 40.0f ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("its stairs have sides (%d faces)"), Sides), Sides >= 20);
	}
	return true;
}

#endif
