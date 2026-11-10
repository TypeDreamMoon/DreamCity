// Copyright DreamMoon. All Rights Reserved.

// On a hill of the city's own, a main road carries on at its grade through the junctions on it, their faces leaning with it,
// and only the streets crossing it ease in; and no road climbs faster than its class allows, the ground fitted to it.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityHillJunctionTests
{
	using namespace DreamCityTests;

	// Ground rising 6% eastward; an avenue along X up it, a street across it at x = 0; and a lane up a 25% bank to the north,
	// steeper than any class allows.
	const TCHAR* const SlopeCity = TEXT(R"DCT(city Slope(Seed = 51)
{
    Boundary = rect(Size = (600m, 400m));
    area Foot = circle(Radius = 1m, Center = (-2000m, 0m), Segments = 8);
    area South = rect(Size = (2000m, 1000m), Center = (0m, -380m));
    Ground = Height(dist(Foot) * 0.06 + clamp(dist(South) * 0.25, 0m, 20m));

    network {
        Main   = line((-280m, 0m), (280m, 0m), Class = Avenue);
        Across = line((0m, -180m), (0m, 180m), Class = Street);
        class Avenue { Width = 14m; Sidewalk = 3m; Lanes = (2, 2); Priority = 3; Corner = 6m; Crossing = 3m; }
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 1; Corner = 4m; Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 25m);
    }
}
)DCT");

	/** The middles of a strip's rows. */
	TArray<FVector> Middles(const FDreamCityRoadStrip& Strip)
	{
		TArray<FVector> Out;
		for (int32 Row = 0; Row < Strip.Left.Num() && Row < Strip.Right.Num(); ++Row)
		{
			Out.Add((Strip.Left[Row] + Strip.Right[Row]) * 0.5);
		}
		return Out;
	}
}

using namespace DreamCityHillJunctionTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHillJunctionTest, "DreamCity.City.Ground.AMainRoadCarriesOnAtItsGradeThroughAJunctionOnAHill",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHillJunctionTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Slope.dct"), SlopeCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Slope.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityNetwork& Network = Layout.Network;
	const FDreamCityStreets& Streets = Layout.Streets;

	// The junction where the street crosses the avenue leans with the avenue, 6% up eastward.
	int32 Crossing = INDEX_NONE;
	for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
	{
		if (Network.Nodes[Node].Links.Num() == 4 && FVector2D(Network.Nodes[Node].Position).Size() < 100.0)
		{
			Crossing = Node;
		}
	}
	if (!TestTrue(TEXT("the crossing"), Crossing != INDEX_NONE))
	{
		return true;
	}
	const FVector2D Tilt = Streets.Junctions[Crossing].Tilt;
	TestEqual(TEXT("its face leans with the avenue"), Tilt.X, 0.06, 0.005);
	TestEqual(TEXT("and not across it"), Tilt.Y, 0.0, 0.005);

	// The avenue carries on at its grade up to the junction and away from it: no flat step where it meets it.
	int32 Flattened = 0;
	int32 Steps = 0;
	int32 Steep = 0;
	int32 Climbs = 0;
	for (int32 Index = 0; Index < Network.SubEdges.Num() && Index < Streets.Roads.Num(); ++Index)
	{
		const FDreamCitySubEdge& Sub = Network.SubEdges[Index];
		if (Sub.Layer != 0 || Streets.Roads[Index].Carriageway.IsEmpty())
		{
			continue;
		}
		const TArray<FVector> Rows = Middles(Streets.Roads[Index].Carriageway);
		const bool bAvenue = Sub.Class == FName(TEXT("Avenue"));
		for (int32 Row = 1; Row < Rows.Num(); ++Row)
		{
			const double Run = FVector2D::Distance(FVector2D(Rows[Row - 1]), FVector2D(Rows[Row]));
			if (Run < 100.0)
			{
				continue;
			}
			const double Grade = (Rows[Row].Z - Rows[Row - 1].Z) / Run;
			if (bAvenue)
			{
				++Steps;
				Flattened += FMath::Abs(FMath::Abs(Grade) - 0.06) > 0.012 ? 1 : 0;
			}
			// No road climbs faster than its class: a street 15%, an avenue 10%.
			++Climbs;
			Steep += FMath::Abs(Grade) > (bAvenue ? 0.10 : 0.15) + 0.005 ? 1 : 0;
		}
	}
	TestTrue(TEXT("the avenue's rows"), Steps > 20);
	TestEqual(TEXT("the avenue keeps its grade, through its junction too"), Flattened, 0);
	TestTrue(TEXT("rows to measure"), Climbs > 40);
	TestEqual(TEXT("no road steeper than its class allows, up the bank too"), Steep, 0);

	// Baked, nowhere a hole, nor a step nothing stands across: the terraces' walls, the roads and their junctions meet.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySeams Seams = DreamCity::FindSeams(Data->Surfaces, { FVector2D(-29900.0, -19900.0), FVector2D(29900.0, -19900.0), FVector2D(29900.0, 19900.0), FVector2D(-29900.0, 19900.0) });
	TestEqual(TEXT("no hole"), Seams.Holes.Num(), 0);
	TestEqual(TEXT("no open step"), Seams.Steps.Num(), 0);
	for (int32 Index = 0; Index < Seams.Steps.Num() && Index < 5; ++Index)
	{
		AddInfo(FString::Printf(TEXT("a step at %s, %.0f cm"), *Seams.Steps[Index].ToString(), Seams.Drops[Index]));
	}
	for (int32 Index = 0; Index < Seams.Holes.Num() && Index < 5; ++Index)
	{
		AddInfo(FString::Printf(TEXT("a hole at %s"), *Seams.Holes[Index].ToString()));
	}
	return true;
}

#endif
