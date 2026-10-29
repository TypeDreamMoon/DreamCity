// Copyright DreamMoon. All Rights Reserved.

// Direction signs: traffic coming into a junction by a road whose class says Directions is shown which way leads where --
// left, straight on and right, each way's road and what it leads to, a landmark along it or a district it comes into -- on
// a sign a corner profile stands before the junction, drawn by the bake.

#include "DreamCityData.h"
#include "DreamCityDirections.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLettering.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDirectionsTests
{
	/** Two titled avenues crossing at the origin, a district north of Main and one south of it, each titled, and a titled tower
	 *  by Cross 120 m north; the avenues' corners dressed by a profile standing a sign before the junction for each road that
	 *  comes in by it. Directions as Class says. */
	DreamCityTests::FFileTable WaysFiles(const FString& Class)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Ways.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Signs.dcg";

city Ways(Seed = 1)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        Main  = line((-190m, 0m), (190m, 0m), Class = Avenue, Title = "Main St");
        Cross = line((0m, -190m), (0m, 190m), Class = Avenue, Title = "Cross Ave");
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Corners = Ways; %s }
    }
    district Uptown { Where = block.y > 0; Fill = none; Lots = whole; Title = "Uptown"; }
    district Docks  { Where = else; Fill = none; Lots = whole; Title = "Docks"; }
    landmark Tower { Footprint = rect(Size = (20m, 20m), Center = (30m, 120m)); Title = "Clock Tower"; }
}
)DCT"), *Class));
		Files.Texts.Add(TEXT("Lib/grammars/Signs.dcg"), TEXT(R"DCG(profile Ways(Kit = "@dreamcity/kits/Box", Corner = true)
{
    Section -> split(Y) "[Start][Rest][End]"
    Start(Size = 40cm) when corner.first_directions > 0 -> point("directions", Size = (4.2m, 2.2m), Place = 0, Offset = (3.6m, -12m, 5.9m), Facing = (0, -1, 0))
    Start -> nil
    Rest(Size = 1cm, Scalable) -> nil
    End(Size = 40cm) when corner.last_directions > 0 -> point("directions", Size = (4.2m, 2.2m), Place = 0, Offset = (3.6m, 12.4m, 5.9m), Facing = (0, 1, 0))
    End -> nil
}
)DCG"));
		return Files;
	}

	int32 NodeAt(const FDreamCityNetwork& Network, const FVector2D& At)
	{
		return Network.Nodes.IndexOfByPredicate([&At](const FDreamCityNode& Node) { return FVector2D::Distance(FVector2D(Node.Position), At) < 100.0; });
	}

	/** The sub-edge at Node whose other end lies the way Toward points. */
	int32 RoadToward(const FDreamCityNetwork& Network, const int32 Node, const FVector2D& Toward)
	{
		for (const FDreamCityNodeLink& Link : Network.Nodes[Node].Links)
		{
			const FDreamCitySubEdge& Sub = Network.SubEdges[Link.SubEdge];
			const FVector2D Far(Sub.StartNode == Node ? Sub.Points.Last() : Sub.Points[0]);
			if ((Far - FVector2D(Network.Nodes[Node].Position)).GetSafeNormal().Dot(Toward) > 0.9)
			{
				return Link.SubEdge;
			}
		}
		return INDEX_NONE;
	}
}

using namespace DreamCityDirectionsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDirectionsWaysTest, "DreamCity.Streets.Directions.ASignShowsWhichWayLeadsWhere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDirectionsWaysTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::FFileTable Files = WaysFiles(TEXT("Directions = true;"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Ways.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("compiles"), City.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : City.Diagnostics)
		{
			AddInfo(Each.Message);
		}
		return false;
	}
	TestTrue(TEXT("the class says Directions"), City.Definition.Classes.ContainsByPredicate([](const FDreamCityRoadClass& Class) { return Class.Street.bDirections; }));
	TestTrue(TEXT("the districts' titles"), City.Definition.Districts.Num() == 2 && City.Definition.Districts[0].Title == TEXT("Uptown"));
	TestTrue(TEXT("the landmark's"), City.Definition.Landmarks.ContainsByPredicate([](const FDreamCityLandmark& Landmark) { return Landmark.Title == TEXT("Clock Tower"); }));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const int32 Node = NodeAt(Layout.Network, FVector2D::ZeroVector);
	if (!TestTrue(TEXT("the junction"), Node != INDEX_NONE))
	{
		return false;
	}
	TMap<FDreamCityId, FString> Titles;
	for (const FDreamCityDistrictRules& District : City.Definition.Districts)
	{
		Titles.Add(DreamCity::DistrictId(Layout.City, District.Name), District.Title);
	}
	Titles.Add(DreamCity::LandmarkId(Layout.City, TEXT("Tower")), TEXT("Clock Tower"));

	// Coming in from the west, heading +X: +Y on the right, where the tower stands by Cross.
	const int32 West = RoadToward(Layout.Network, Node, FVector2D(-1.0, 0.0));
	const FDreamCityDirections Ways = DreamCity::Directions::WaysOut(Layout, Node, West, Titles);
	TestEqual(TEXT("straight on, Main on east"), Ways.Straight.SubEdge, RoadToward(Layout.Network, Node, FVector2D(1.0, 0.0)));
	TestEqual(TEXT("right, Cross towards +Y"), Ways.Right.SubEdge, RoadToward(Layout.Network, Node, FVector2D(0.0, 1.0)));
	TestEqual(TEXT("left, Cross towards -Y"), Ways.Left.SubEdge, RoadToward(Layout.Network, Node, FVector2D(0.0, -1.0)));
	TestTrue(FString::Printf(TEXT("right: Cross Ave, and the tower along it: %s"), *FString::Join(Ways.Right.Words, TEXT(" / "))),
		Ways.Right.Words.Num() == 2 && Ways.Right.Words[0] == TEXT("Cross Ave") && Ways.Right.Words[1] == TEXT("Clock Tower"));
	TestTrue(FString::Printf(TEXT("straight on is the road coming in: not its title again: %s"), *FString::Join(Ways.Straight.Words, TEXT(" / "))),
		!Ways.Straight.Words.Contains(TEXT("Main St")));
	TestTrue(FString::Printf(TEXT("left: Cross Ave first: %s"), *FString::Join(Ways.Left.Words, TEXT(" / "))), !Ways.Left.Words.IsEmpty() && Ways.Left.Words[0] == TEXT("Cross Ave"));
	TestFalse(TEXT("left, south, never leads into the district north of Main: the lots along the way are those beside it, not every lot on its road"), Ways.Left.Words.Contains(TEXT("Uptown")));

	// The sign drawn: an arrow up the middle, out to both sides, and the words at each head, within the face.
	TArray<FVector2D> Flat;
	TestTrue(TEXT("drawn"), DreamCity::Directions::ShapeSign(Ways, 420.0, 220.0, DreamCity::Lettering::DefaultFont(), Flat));
	FBox2D Box(ForceInit);
	for (const FVector2D& Corner : Flat)
	{
		Box += Corner;
	}
	TestTrue(FString::Printf(TEXT("within its face: %s"), *Box.ToString()), !Flat.IsEmpty() && Box.Min.X >= -210.0 && Box.Max.X <= 210.0 && Box.Min.Y >= -110.0 && Box.Max.Y <= 110.0);
	TestTrue(TEXT("out to both sides"), Box.Min.X < -150.0 && Box.Max.X > 150.0);
	const int32 Before = Flat.Num();
	FDreamCityDirections OnlyOn = Ways;
	OnlyOn.Left = FDreamCityWayOut();
	OnlyOn.Right = FDreamCityWayOut();
	DreamCity::Directions::ShapeSign(OnlyOn, 420.0, 220.0, DreamCity::Lettering::DefaultFont(), Flat);
	TestTrue(TEXT("a way straight on alone draws less"), Flat.Num() < Before);

	// Baked: the corner's signs drawn in the city's lettering, each 12 m back along a road coming in and 5.9 m up; none where
	// the class does not say.
	const auto LetteringOf = [](const FDreamCityCompiledCity& Compiled)
	{
		const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
		DreamCity::Project::Bake(Compiled, DreamCity::Project::BuildCity(Compiled), *Data, [](const FString&) { return false; });
		TArray<FVector3f> Positions;
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Surface.Kind == EDreamCitySurfaceKind::Lettering)
			{
				Positions.Append(Surface.Positions);
			}
		}
		return Positions;
	};
	const TArray<FVector3f> Signs = LetteringOf(City);
	TestTrue(TEXT("drawn by the bake"), !Signs.IsEmpty());
	const bool bWhereSigns = !Signs.ContainsByPredicate([](const FVector3f& Point) { return Point.Z < 470.0f || Point.Z > 710.0f || FVector2f(Point).Size() < 1200.0f; });
	TestTrue(TEXT("each up on its plate, before the junction"), bWhereSigns);
	const DreamCityTests::FFileTable Plain = WaysFiles(TEXT(""));
	TestTrue(TEXT("none unless the class says"), LetteringOf(DreamCity::Project::CompileCity(TEXT("Cities/Ways.dct"), DreamCityTests::SmallSources(Plain))).IsEmpty());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
