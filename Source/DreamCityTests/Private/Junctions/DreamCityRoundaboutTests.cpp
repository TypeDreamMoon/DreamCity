// Copyright DreamMoon. All Rights Reserved.

// Roundabouts: where an avenue crosses a street, a ring round an island in place of the junction -- the roads cut back to
// it, its traffic one way round, on its way where every road coming in gives way; no crossing over it, no sidewalk on its
// island's side; and the island a landmark nothing else is built on.

#include "DreamCityCity.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityRoundabouts.h"
#include "DreamCityStreetProfiles.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoundaboutTests
{
	/** An avenue north to south and a street east to west, crossing at the middle, a roundabout drawn a little off it. */
	const TCHAR* const Town = TEXT(R"DCT(city Circus(Seed = 7)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        NorthSouth = line((0m, -180m), (0m, 180m), Class = Avenue);
        EastWest = line((-180m, 0m), (180m, 0m), Class = Street);
        class Avenue { Width = 12m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; Priority = 3; }
        class Street { Width = 8m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; Priority = 1; }
        roundabout Circus { At = (2m, 1m); Radius = 20m; }
    }
    district Town { Fill = none; }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FString& Text, const bool bErrors = true)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Circus.dct"), Text);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Circus.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (bErrors && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	bool Says(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, const TCHAR* What)
	{
		return Diagnostics.ContainsByPredicate([Code, What](const FDreamCityDiagnostic& Diagnostic)
		{
			return (!Code || Diagnostic.Code == Code) && Diagnostic.Message.Contains(What);
		});
	}

	/** The ring's sub-edges. */
	TArray<int32> RingOf(const FDreamCityNetwork& Network)
	{
		TArray<int32> Out;
		for (int32 SubEdge = 0; SubEdge < Network.SubEdges.Num(); ++SubEdge)
		{
			if (Network.SubEdges[SubEdge].bRoundabout)
			{
				Out.Add(SubEdge);
			}
		}
		return Out;
	}

	/** Whether every lane of the ring has the island -- the middle -- on the side Left says, to its left or to its right. */
	bool IslandOn(const FDreamCityLayout& Layout, const bool bLeft, int32& OutLanes)
	{
		OutLanes = 0;
		bool bAll = true;
		for (const FDreamCityLane& Lane : Layout.Traffic.Lanes)
		{
			const int32 SubEdge = Layout.Network.FindSubEdge(Lane.SubEdge);
			if (SubEdge == INDEX_NONE || !Layout.Network.SubEdges[SubEdge].bRoundabout || Lane.Points.Num() < 2)
			{
				continue;
			}
			++OutLanes;
			const int32 Half = Lane.Points.Num() / 2;
			const FVector2D Way = FVector2D(Lane.Points[Half] - Lane.Points[Half - 1]).GetSafeNormal();
			// Its right: +Y is the right of a way along +X.
			const FVector2D Right(-Way.Y, Way.X);
			const double Out = FVector2D::DotProduct(Right, FVector2D(Lane.Points[Half]));
			bAll &= bLeft ? Out > 0.0 : Out < 0.0;
		}
		return bAll;
	}
}

using namespace DreamCityRoundaboutTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundaboutRingTest, "DreamCity.Junctions.Roundabouts.AJunctionBecomesARingRoundAnIsland",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundaboutRingTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	TestEqual(TEXT("the roundabout read"), City.Definition.Roundabouts.Num(), 1);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityNetwork& Network = Layout.Network;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		TestFalse(FString::Printf(TEXT("laid, nothing overlapping, its island on no road: %s"), *Diagnostic.ToString()),
			Diagnostic.Code == TEXT("DCT5505") || Diagnostic.Code == TEXT("DCT5201") || Diagnostic.Code == TEXT("DCT5207") || Diagnostic.Code == TEXT("DCT5301"));
	}

	// The ring: four pieces between the four roads, along the circle round where they crossed, of the avenue's class -- the
	// more important -- its two lanes one way.
	const TArray<int32> Ring = RingOf(Network);
	TestEqual(TEXT("the ring in four pieces"), Ring.Num(), 4);
	for (const int32 SubEdge : Ring)
	{
		const FDreamCitySubEdge& Edge = Network.SubEdges[SubEdge];
		bool bOnCircle = true;
		for (const FVector& Point : Edge.Points)
		{
			bOnCircle &= FMath::Abs(FVector2D(Point).Size() - 2000.0) < 30.0;
		}
		TestTrue(FString::Printf(TEXT("%s along the circle, of the avenue's class (%s), one way (%d, %d)"), *Edge.Id.ToString(), *Edge.Class.ToString(), Edge.ForwardLanes, Edge.BackwardLanes),
			bOnCircle && Edge.Class == TEXT("Avenue") && Edge.ForwardLanes == 2 && Edge.BackwardLanes == 0);
	}
	// No junction where the roads crossed; one where each comes to the ring, of three roads.
	int32 OnRing = 0;
	for (const FDreamCityNode& Node : Network.Nodes)
	{
		const double From = FVector2D(Node.Position).Size();
		TestFalse(FString::Printf(TEXT("no junction inside the ring (%s)"), *Node.Position.ToString()), From < 1500.0);
		if (FMath::Abs(From - 2000.0) < 30.0)
		{
			++OnRing;
			TestEqual(TEXT("each a junction of three roads"), Node.Links.Num(), 3);
		}
	}
	TestEqual(TEXT("a junction where each road comes to the ring"), OnRing, 4);

	// The island: a landmark's lot at the middle, and no other lot inside the ring.
	const FDreamCityId Island = DreamCity::LandmarkId(Layout.City, TEXT("island Circus"));
	bool bIsland = false;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		FVector2D Middle = FVector2D::ZeroVector;
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Middle += Corner / Lot.Polygon.Num();
		}
		if (Lot.Id == Island)
		{
			bIsland = Middle.Size() < 100.0;
		}
		else
		{
			TestFalse(FString::Printf(TEXT("no lot but the island inside the ring (%s at %s)"), *Lot.Id.ToString(), *Middle.ToString()), Middle.Size() < 2000.0);
		}
	}
	TestTrue(TEXT("the island a landmark at the middle"), bIsland);

	// Its traffic keeps the island on its left, as traffic keeping right goes round; every way from one road onto another
	// goes round the ring.
	int32 Lanes = 0;
	TestTrue(TEXT("the island on the left of every lane round it"), IslandOn(Layout, true, Lanes));
	TestEqual(TEXT("two lanes on each piece of the ring"), Lanes, 8);
	const FDreamCityLaneGraph Graph(Layout.Traffic);
	int32 Routes = 0;
	for (int32 In = 0; In < Layout.Traffic.Lanes.Num(); ++In)
	{
		const FDreamCityLane& Coming = Layout.Traffic.Lanes[In];
		const int32 ComingEdge = Network.FindSubEdge(Coming.SubEdge);
		if (ComingEdge == INDEX_NONE || Network.SubEdges[ComingEdge].bRoundabout || !Network.Nodes.IsValidIndex(Coming.ToNode)
			|| FMath::Abs(FVector2D(Network.Nodes[Coming.ToNode].Position).Size() - 2000.0) > 30.0)
		{
			continue;
		}
		for (int32 Out = 0; Out < Layout.Traffic.Lanes.Num(); ++Out)
		{
			const FDreamCityLane& Going = Layout.Traffic.Lanes[Out];
			const int32 GoingEdge = Network.FindSubEdge(Going.SubEdge);
			if (GoingEdge == INDEX_NONE || GoingEdge == ComingEdge || Network.SubEdges[GoingEdge].bRoundabout || !Network.Nodes.IsValidIndex(Going.FromNode)
				|| FMath::Abs(FVector2D(Network.Nodes[Going.FromNode].Position).Size() - 2000.0) > 30.0)
			{
				continue;
			}
			const TArray<int32> Route = Graph.FindRoute(In, Out);
			const bool bRound = Route.ContainsByPredicate([&](const int32 Track)
			{
				const int32 Lane = Graph.GetTracks()[Track].Lane;
				const int32 Edge = Lane == INDEX_NONE ? INDEX_NONE : Network.FindSubEdge(Layout.Traffic.Lanes[Lane].SubEdge);
				return Edge != INDEX_NONE && Network.SubEdges[Edge].bRoundabout;
			});
			Routes += !Route.IsEmpty() && bRound ? 1 : 0;
		}
	}
	TestEqual(TEXT("from each road in onto each other road out, round the ring"), Routes, 12);

	// Run without lights: the ring on its way, each road coming in giving way.
	const FDreamCityJunctionRules Rules = DreamCity::JunctionRulesOf(Layout, City.Definition.Classes);
	for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
	{
		if (FMath::Abs(FVector2D(Network.Nodes[Node].Position).Size() - 2000.0) > 30.0)
		{
			continue;
		}
		TestFalse(TEXT("no lights"), Rules.Signalled.Contains(Node));
		const TMap<int32, EDreamCityApproach>* Approaches = Rules.Approaches.Find(Node);
		if (!TestNotNull(TEXT("its roads' ways in"), Approaches))
		{
			continue;
		}
		for (const TPair<int32, EDreamCityApproach>& Approach : *Approaches)
		{
			const bool bFromRing = FMath::Abs(FVector2D(Network.Nodes[Approach.Key].Position).Size() - 2000.0) < 30.0;
			TestEqual(FString::Printf(TEXT("from %s: %s"), *Network.Nodes[Approach.Key].Position.ToString(), bFromRing ? TEXT("on its way round") : TEXT("giving way")),
				Approach.Value, bFromRing ? EDreamCityApproach::Free : EDreamCityApproach::Yield);
		}
	}

	// On foot: round the outside of the ring, over the roads coming in, never over the ring nor onto the island.
	int32 OverRoads = 0;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		const int32 SubEdge = Network.FindSubEdge(Walk.SubEdge);
		const bool bRing = SubEdge != INDEX_NONE && Network.SubEdges[SubEdge].bRoundabout;
		if (Walk.Kind == EDreamCityWalkwayKind::Crossing)
		{
			TestFalse(TEXT("no crossing over the ring"), bRing);
			OverRoads += bRing ? 0 : 1;
		}
		if (bRing)
		{
			bool bOutside = true;
			for (const FVector& Point : Walk.Points)
			{
				bOutside &= FVector2D(Point).Size() > 2000.0;
			}
			TestTrue(FString::Printf(TEXT("its sidewalk on the outside only (%s)"), *Walk.Id.ToString()), bOutside);
		}
	}
	TestEqual(TEXT("a crossing over each road where it comes to the ring"), OverRoads, 4);

	// The avenue cut in two: its first piece keeps its source, the second is the roundabout's piece of it.
	const FDreamCityRoad* Drawn = City.Definition.Roads.FindByPredicate([](const FDreamCityRoad& Road) { return Road.Class == TEXT("Avenue"); });
	const FGuid Second = Drawn ? DreamCity::RoundaboutPieceSource(Drawn->Source, TEXT("Circus"), 1) : FGuid();
	int32 Pieces = 0;
	for (const FDreamCityParentEdge& Parent : Network.ParentEdges)
	{
		Pieces += Drawn && Parent.Class == TEXT("Avenue") && !Parent.bRoundabout ? 1 : 0;
	}
	TestEqual(TEXT("the avenue in two pieces"), Pieces, 2);
	TestTrue(TEXT("its first piece keeps its source, its second named from it and the roundabout"), Drawn
		&& Network.ParentEdges.ContainsByPredicate([&](const FDreamCityParentEdge& Parent) { return Parent.Source == DreamCity::SourceId(Drawn->Source); })
		&& Network.ParentEdges.ContainsByPredicate([&](const FDreamCityParentEdge& Parent) { return Parent.Source == DreamCity::SourceId(Second); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundaboutRoundTest, "DreamCity.Junctions.Roundabouts.TheRingIsRoundToItsJunctions",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundaboutRoundTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, Town);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityNetwork& Network = Layout.Network;
	const FDreamCityStreets& Streets = Layout.Streets;
	// The ring 20 m round the middle, the avenue's 12 m wide: its island's kerb 14 m out, its outer kerb 26 m, the street line
	// behind its sidewalk 30 m. Its surface and its junctions keep to those circles -- a straight stretch 12 m long would stray
	// most of a metre in -- and its surface meets each junction where the junction cut it.
	const auto Off = [](const FVector2D& Point, const double Radius) { return FMath::Abs(Point.Size() - Radius); };
	constexpr double Tolerance = 15.0;
	for (const int32 SubEdge : RingOf(Network))
	{
		const FDreamCityRoadSurface& Road = Streets.Roads[SubEdge];
		TestFalse(FString::Printf(TEXT("%s joined to its junctions"), *Network.SubEdges[SubEdge].Id.ToString()),
			Road.Issues.ContainsByPredicate([](const FDreamCityRoadIssue& Issue) { return Issue.Kind == EDreamCityRoadIssue::CutOffCentreline; }));
		double Worst = 0.0;
		for (const TArray<FVector>* Side : { &Road.Carriageway.Left, &Road.Carriageway.Right })
		{
			for (const FVector& Point : *Side)
			{
				Worst = FMath::Max(Worst, FMath::Min(Off(FVector2D(Point), 1400.0), Off(FVector2D(Point), 2600.0)));
			}
		}
		const FDreamCityRoadStrip& Outside = Road.LeftSidewalk.IsEmpty() ? Road.RightSidewalk : Road.LeftSidewalk;
		for (const TArray<FVector>* Side : { &Outside.Left, &Outside.Right })
		{
			for (const FVector& Point : *Side)
			{
				Worst = FMath::Max(Worst, FMath::Min(Off(FVector2D(Point), 2600.0), Off(FVector2D(Point), 3000.0)));
			}
		}
		TestTrue(FString::Printf(TEXT("%s on its circles (%.1f cm off at most)"), *Network.SubEdges[SubEdge].Id.ToString(), Worst), !Outside.IsEmpty() && Worst <= Tolerance);
	}
	int32 Junctions = 0;
	for (int32 Node = 0; Node < Network.Nodes.Num(); ++Node)
	{
		if (Off(FVector2D(Network.Nodes[Node].Position), 2000.0) > 30.0)
		{
			continue;
		}
		++Junctions;
		const FDreamCityJunction& Junction = Streets.Junctions[Node];
		// Its ring legs cut square to the circle, a kerb at each end on its circle; its face nowhere inside the island's kerb.
		for (const FDreamCityJunctionCut& Cut : Junction.Cuts)
		{
			const int32 SubEdge = Network.FindSubEdge(Cut.SubEdge);
			if (SubEdge != INDEX_NONE && Network.SubEdges[SubEdge].bRoundabout)
			{
				const double Inner = FMath::Min(Off(Cut.Left, 1400.0), Off(Cut.Right, 1400.0));
				const double Outer = FMath::Min(Off(Cut.Left, 2600.0), Off(Cut.Right, 2600.0));
				TestTrue(FString::Printf(TEXT("the ring's cut from the island's kerb to the outer kerb (%.1f, %.1f cm off)"), Inner, Outer), Inner <= Tolerance && Outer <= Tolerance);
			}
		}
		double Inside = 0.0;
		for (const FVector2D& Point : Junction.Polygon)
		{
			Inside = FMath::Max(Inside, 1400.0 - Point.Size());
		}
		TestTrue(FString::Printf(TEXT("the face of %s outside the island (%.1f cm in)"), *Network.Nodes[Node].Id.ToString(), Inside), Inside <= Tolerance);
		// The island's kerb round it, from cut to cut.
		const TArray<FVector2D>* IslandKerb = Junction.Kerbs.FindByPredicate([](const TArray<FVector2D>& Kerb)
		{
			return !Kerb.ContainsByPredicate([](const FVector2D& Point) { return Point.Size() > 2000.0; });
		});
		if (TestNotNull(TEXT("a kerb along the island"), IslandKerb))
		{
			double Worst = 0.0;
			for (const FVector2D& Point : *IslandKerb)
			{
				Worst = FMath::Max(Worst, Off(Point, 1400.0));
			}
			TestTrue(FString::Printf(TEXT("round the island's circle (%.1f cm off, %d points)"), Worst, IslandKerb->Num()), Worst <= Tolerance && IslandKerb->Num() >= 4);
		}
	}
	TestEqual(TEXT("four junctions round the ring"), Junctions, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundaboutIslandTest, "DreamCity.Junctions.Roundabouts.TheLibrarysIslandIsGrassInAKerbWithATree",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundaboutIslandTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("kits/Street.dck") })
	{
		FString Read;
		TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
		Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
	}
	Files.Texts.Add(TEXT("Cities/Circus.dct"), TEXT("import \"@dreamcity/grammars/Streets.dcg\";\n") + FString(Town).Replace(TEXT("Radius = 20m;"), TEXT("Radius = 20m; Island = RoundaboutIsland;")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Circus.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		TestFalse(FString::Printf(TEXT("compiled, its grammar found: %s"), *Diagnostic.ToString()), Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error || Diagnostic.Message.Contains(TEXT("RoundaboutIsland")));
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const int32 Island = Built.Layout.FindLot(DreamCity::LandmarkId(Built.Layout.City, TEXT("island Circus")));
	if (!TestTrue(TEXT("the island built"), Island != INDEX_NONE && Built.Buildings.IsValidIndex(Island)))
	{
		return true;
	}
	TestEqual(TEXT("drawn by the library's grammar"), Built.Layout.Lots[Island].Grammar, FName(TEXT("RoundaboutIsland")));
	const FDreamCityGrammarOutput& Output = Built.Buildings[Island];
	const FDreamCityGrammarInstance* Tree = Output.Instances.FindByPredicate([](const FDreamCityGrammarInstance& Instance) { return Instance.Slot == TEXT("Tree"); });
	TestTrue(TEXT("a tree in its middle"), Tree && FVector2D(Tree->Transform.GetLocation()).Size() < 100.0);
	TestTrue(FString::Printf(TEXT("its kerb and its grass (%d polygons)"), Output.Polygons.Num()), Output.Polygons.Num() >= 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundaboutKeepLeftTest, "DreamCity.Junctions.Roundabouts.WhereTrafficKeepsLeftItGoesRoundTheOtherWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundaboutKeepLeftTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this, FString(Town).Replace(TEXT("Boundary = rect"), TEXT("Drive = Left;\n    Boundary = rect")));
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Lanes = 0;
	TestTrue(TEXT("the island on the right of every lane round it"), IslandOn(Built.Layout, false, Lanes));
	TestEqual(TEXT("the ring laid"), Lanes, 8);
	for (const FDreamCityWalkway& Walk : Built.Layout.Traffic.Walkways)
	{
		const int32 SubEdge = Built.Layout.Network.FindSubEdge(Walk.SubEdge);
		if (SubEdge != INDEX_NONE && Built.Layout.Network.SubEdges[SubEdge].bRoundabout)
		{
			for (const FVector& Point : Walk.Points)
			{
				TestTrue(TEXT("its sidewalk on the outside"), FVector2D(Point).Size() > 2000.0);
			}
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundaboutWordsTest, "DreamCity.Junctions.Roundabouts.TheDctSaysWhatARoundaboutMustBe",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundaboutWordsTest::RunTest(const FString& Parameters)
{
	const FString Base = Town;
	const auto Compiled = [this](const FString& Text) { return Compile(*this, Text, false).Diagnostics; };
	const auto Built = [this](const FString& Text)
	{
		const FDreamCityCompiledCity City = Compile(*this, Text);
		return City.HasErrors() ? TArray<FDreamCityDiagnostic>() : DreamCity::Project::BuildCity(City).Diagnostics;
	};
	const FString Drawn = TEXT("roundabout Circus { At = (2m, 1m); Radius = 20m; }");
	TestTrue(TEXT("one that says not where it is"), Says(Compiled(Base.Replace(*Drawn, TEXT("roundabout Circus { Radius = 20m; }"))), nullptr, TEXT("says where it is, At = (x, y)")));
	TestTrue(TEXT("one too small"), Says(Compiled(Base.Replace(TEXT("Radius = 20m"), TEXT("Radius = 5m"))), nullptr, TEXT("Radius")));
	TestTrue(TEXT("a class the network does not declare"), Says(Compiled(Base.Replace(TEXT("Radius = 20m;"), TEXT("Radius = 20m; Class = Lane;"))), nullptr, TEXT("declares no class Lane")));
	TestTrue(TEXT("something it does not take"), Says(Compiled(Base.Replace(TEXT("Radius = 20m;"), TEXT("Radius = 20m; Lanes = 2;"))), nullptr, TEXT("it takes At, Radius, Class and Island")));
	TestTrue(TEXT("two of one name"), Says(Compiled(Base.Replace(*Drawn, *(Drawn + TEXT("\n        ") + Drawn))), nullptr, TEXT("there is a roundabout Circus already")));

	// Laid: no junction near, a road through it away from its middle, a ring that leaves no island.
	TestTrue(TEXT("no junction near"), Says(Built(Base.Replace(TEXT("At = (2m, 1m)"), TEXT("At = (90m, 90m)"))), TEXT("DCT5505"), TEXT("finds no junction of roads on the ground")));
	TestTrue(TEXT("a road through it away from its middle"), Says(Built(Base.Replace(TEXT("EastWest = line"), TEXT("Off = line((-180m, 12m), (180m, 12m), Class = Street);\n        EastWest = line"))),
		TEXT("DCT5505"), TEXT("run through its ring away from its middle")));
	TestTrue(TEXT("no room for an island"), Says(Built(Base.Replace(TEXT("Radius = 20m;"), TEXT("Radius = 10m; Class = Wide;")).Replace(TEXT("class Street {"),
		TEXT("class Wide { Width = 16m; Sidewalk = 3m; Lanes = (2, 2); }\n        class Street {"))), TEXT("DCT5505"), TEXT("leaves its island")));
	return true;
}

#endif
