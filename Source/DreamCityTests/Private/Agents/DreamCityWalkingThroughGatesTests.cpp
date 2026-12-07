// Copyright DreamMoon. All Rights Reserved.

// People walk through a wall where a road passes it by a gate: its sidewalks go on through the gate even where the junctions of
// the streets along the wall either side take in all of the road between the wall's faces.

#include "DreamCityAgents.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityWays.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWalkingThroughGatesTests
{
	/** A walled square a road runs through east to west, a street along the inside of its east wall and one along the outside,
	 *  each a few metres from it, so that their junctions with the road reach through the gate. */
	const TCHAR* const GatedTown = TEXT(R"DCT(city Gates(Seed = 5)
{
    Boundary = rect(Size = (300m, 200m));

    network {
        Fence  = wall(polygon((-60m, -50m), (60m, -50m), (60m, 50m), (-60m, 50m)), Width = 2m, Height = 5m, Gates = Street);
        Main   = line((-150m, 0m), (150m, 0m), Class = Street);
        Within = line((54m, -40m), (54m, 40m), Class = Street);
        Beyond = line((67m, -90m), (67m, 90m), Class = Street);
        class Street { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Corner = 9m; Crossing = 3m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");

	UDreamCityData* Bake(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Gates.dct"), GatedTown);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Gates.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		Test.TestEqual(TEXT("the east gate is found"), Built.Layout.Gates.Num(), 2);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
		return Data;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkingThroughGatesTest, "DreamCity.Agents.Graph.SidewalksGoOnThroughAGateTheJunctionsBesideItTakeIn",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityWalkingThroughGatesTest::RunTest(const FString& Parameters)
	{
		const UDreamCityData* City = Bake(*this);
		if (HasAnyErrors())
		{
			return false;
		}
		const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
		if (!TestTrue(TEXT("a walk graph"), Graphs.Walks.IsValid()))
		{
			return false;
		}
		const FDreamCityWalkGraph& Walks = *Graphs.Walks;
		// Either side of the east wall, on the road's north sidewalk and on its south one: inside the town between the wall and the
		// street along it, and out beyond the street outside.
		for (const double Y : { 900.0, -900.0 })
		{
			const FDreamCityWalkPoint Inside = Walks.FindNearest(FVector(4000.0, Y, 0.0), 500.0);
			const FDreamCityWalkPoint Outside = Walks.FindNearest(FVector(9000.0, Y, 0.0), 500.0);
			if (!TestTrue(TEXT("a sidewalk inside the wall"), Inside.IsValid()) || !TestTrue(TEXT("a sidewalk outside the wall"), Outside.IsValid()))
			{
				return false;
			}
			const int32 InsidePiece = Walks.PieceOf(Walks.GetEdges()[Inside.Edge].Start);
			const int32 OutsidePiece = Walks.PieceOf(Walks.GetEdges()[Outside.Edge].Start);
			TestEqual(FString::Printf(TEXT("the sidewalk at y = %.0f m inside the wall and outside it are one way"), Y / 100.0), InsidePiece, OutsidePiece);
			const FDreamCityWalkField Field(Walks, Inside.Location);
			const double Walk = Field.DistanceTo(Outside.Location);
			// Round by the west gate it is over 240 m; through this one, past the two junctions and over their crossings, under 150 m.
			TestTrue(FString::Printf(TEXT("from inside to outside at y = %.0f m is walked through the gate, not round (%.0f m)"), Y / 100.0, Walk / 100.0), Walk > 0.0 && Walk < 15000.0);
		}
		return true;
	}
}

#endif
