// Copyright DreamMoon. All Rights Reserved.

// A fill's roads cut short of what they may not cross: under a ramp too low to pass under the stub goes back to where it
// meets the rest; at a landmark's ground it stays, reaching the landmark; and a piece cut off from everything goes whole.
// A street that ends where only a way on foot goes on is a dead end for its traffic, which turns back there: no lane leads
// nowhere.

#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCutTests
{
	using namespace DreamCityTests;

	// A street along X, a raised road rising from the ground north of it, a path on foot through the blocks south of it and a
	// street ending at the path, a hall with open ground round it, and a grid laid over all of it. The street ends at the path
	// near the town's edge, 25 m from where the nearest of the grid's streets meets it: nearer one, the two junctions are merged
	// and the street goes on into the grid's street beyond the path.
	const TCHAR* const CutCity = TEXT(R"DCT(city Cuts(Seed = 31)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Main = line((-210m, 0m), (210m, 0m), Class = Street);
        Up   = line((-160m, 90m, 0m), (160m, 90m, 12m), Class = Deck, Level = 1);
        Path = line((57m, -160m), (57m, -20m), Class = Walk);
        Spur = line((150m, -135m), (57m, -135m), Class = Street);
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); }
        class Local  { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); }
        class Deck   { Width = 10m; Sidewalk = 0m; Lanes = (1, 1); Piers = 0m; }
        class Walk   { Width = 3m; Sidewalk = 0m; Foot = true; }
    }

    district Town {
        Fill = grid(Cell = (40m, 40m), Class = Local);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }

    landmark Hall {
        Footprint = rect(Size = (20m, 20m), Center = (-100m, -70m));
        Setback = 15m;
    }
}
)DCT");
}

using namespace DreamCityCutTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCutTest, "DreamCity.Layout.Cuts.ACutLeavesNoDeadEndAndNoLaneLeadsNowhere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCutTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Cuts.dct"), CutCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Cuts.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityLayout Layout = DreamCity::Project::BuildCity(City).Layout;
	const FDreamCityNetwork& Network = Layout.Network;

	// Dead ends of the roads the grid laid: only by the hall, reaching it; none under the ramp; no piece meeting nothing.
	int32 Elsewhere = 0;
	FString Where;
	for (const FDreamCityNode& Node : Network.Nodes)
	{
		if (Node.Links.Num() != 1)
		{
			continue;
		}
		const FDreamCitySubEdge& Edge = Network.SubEdges[Node.Links[0].SubEdge];
		if (Edge.Class == TEXT("Local") && Edge.Layer == 0)
		{
			if (FVector2D::Distance(FVector2D(Node.Position), FVector2D(-10000.0, -7000.0)) > 3500.0)
			{
				++Elsewhere;
				Where += FString::Printf(TEXT(" (%.0f, %.0f)"), Node.Position.X / 100.0, Node.Position.Y / 100.0);
			}
		}
	}
	TestEqual(FString::Printf(TEXT("the grid leaves no dead end but by the hall:%s"), *Where), Elsewhere, 0);
	int32 Alone = 0;
	for (const FDreamCitySubEdge& Edge : Network.SubEdges)
	{
		Alone += Edge.Class == TEXT("Local") && Network.Nodes[Edge.StartNode].Links.Num() == 1 && Network.Nodes[Edge.EndNode].Links.Num() == 1 ? 1 : 0;
	}
	TestEqual(TEXT("no piece of it meets nothing"), Alone, 0);
	TestTrue(TEXT("and it lays its streets"), Network.SubEdges.FilterByPredicate([](const FDreamCitySubEdge& Edge) { return Edge.Class == TEXT("Local"); }).Num() > 20);

	// Every lane goes on somewhere, or out of the city.
	int32 Nowhere = 0;
	for (const FDreamCityLane& Lane : Layout.Traffic.Lanes)
	{
		Nowhere += Lane.NumMovements == 0 && !Lane.bToBoundary ? 1 : 0;
	}
	TestTrue(TEXT("there is traffic"), Layout.Traffic.Lanes.Num() > 40);
	TestEqual(TEXT("no lane leads nowhere"), Nowhere, 0);

	// The spur's traffic turns back where it meets the path.
	FString Links;
	for (const FDreamCityNode& Node : Network.Nodes)
	{
		if (FVector2D::Distance(FVector2D(Node.Position), FVector2D(5700.0, -13500.0)) < 1000.0)
		{
			for (const FDreamCityNodeLink& Link : Node.Links)
			{
				Links += Network.SubEdges[Link.SubEdge].Class.ToString() + TEXT(" ");
			}
		}
	}
	const bool bTurnsBack = Layout.Traffic.Movements.ContainsByPredicate([&Network](const FDreamCityMovement& Movement)
	{
		return Movement.Turn == EDreamCityTurn::UTurn && Network.Nodes.IsValidIndex(Movement.Node)
			&& FVector2D::Distance(FVector2D(Network.Nodes[Movement.Node].Position), FVector2D(5700.0, -13500.0)) < 1000.0;
	});
	TestTrue(FString::Printf(TEXT("the spur turns back at the path (roads there: %s)"), *Links), bTurnsBack);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCutJoinTest, "DreamCity.Layout.Cuts.DeadEndsThatMeetAtALandmarksGroundComeRoundItTogether",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCutJoinTest::RunTest(const FString& Parameters)
{
	// The hall in the middle of a square of the grid: the four streets round that square are cut short of its ground, and at
	// each of its corners two of them end 16 m apart.
	const FVector2D Hall(-8300.0, -5000.0);
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Join.dct"), FString(CutCity).Replace(TEXT("Center = (-100m, -70m)"), TEXT("Center = (-83m, -50m)")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Join.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityLayout Layout = DreamCity::Project::BuildCity(City).Layout;
	const FDreamCityNetwork& Network = Layout.Network;

	// No two dead ends by the hall end within 40 m of each other.
	TArray<FVector2D> Ends;
	for (const FDreamCityNode& Node : Network.Nodes)
	{
		if (Node.Links.Num() == 1 && Network.SubEdges[Node.Links[0].SubEdge].Class == TEXT("Local") && FVector2D::Distance(FVector2D(Node.Position), Hall) < 5000.0)
		{
			Ends.Add(FVector2D(Node.Position));
		}
	}
	int32 Near = 0;
	for (int32 A = 0; A < Ends.Num(); ++A)
	{
		for (int32 B = A + 1; B < Ends.Num(); ++B)
		{
			Near += FVector2D::Distance(Ends[A], Ends[B]) < 4000.0 ? 1 : 0;
		}
	}
	TestEqual(FString::Printf(TEXT("no two dead ends by the hall within 40 m of each other (%d dead ends there)"), Ends.Num()), Near, 0);

	// Two that would end 16 m apart at a corner of its ground meet there instead, half way: a bend of the grid's streets out by
	// the hall's corners.
	int32 Bends = 0;
	for (const FDreamCityNode& Node : Network.Nodes)
	{
		const FVector2D Off = FVector2D(Node.Position) - Hall;
		const bool bCorner = FMath::Min(FMath::Abs(Off.X), FMath::Abs(Off.Y)) > 1500.0 && FMath::Max(FMath::Abs(Off.X), FMath::Abs(Off.Y)) < 3500.0;
		bool bLocal = Node.Links.Num() == 2;
		for (const FDreamCityNodeLink& Link : Node.Links)
		{
			bLocal &= Network.SubEdges[Link.SubEdge].Class == TEXT("Local");
		}
		Bends += bCorner && bLocal ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("streets meet round the hall's corners (%d)"), Bends), Bends >= 2);

	// And every lane goes on somewhere.
	int32 Nowhere = 0;
	for (const FDreamCityLane& Lane : Layout.Traffic.Lanes)
	{
		Nowhere += Lane.NumMovements == 0 && !Lane.bToBoundary ? 1 : 0;
	}
	TestEqual(TEXT("no lane leads nowhere"), Nowhere, 0);
	return true;
}

#endif
