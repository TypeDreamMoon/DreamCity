// Copyright DreamMoon. All Rights Reserved.

// The interpreter's operators on small grammars whose results can be worked out by hand: setbacks per edge category,
// kit pieces placed on a facade, across their cells and only where a cell's outline holds them, conditions, recursion
// and its depth guard, tapered masses split into floors, rotation, kit categories, and a street profile over a straight
// piece of road.

#include "DreamCityDcgCompiler.h"
#include "DreamCityPolygon.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGrammarVMTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const OperatorsSource = TEXT(R"DCG(grammar Setback
{
    Lot  -> setback(Street = 1m, Sides = 50cm, Rear = edge.wall ? 0m : 2m) Foot
    Foot -> poly(Material = "foot")
}

grammar Facade
{
    Lot    -> extrude(6m) Mass
    Mass   -> comp(Faces) { Front: Facade }
    Facade -> split(Y) "[Storey]*"
    Storey(Size = 3m) -> split(X) "[Bay]*"
    Bay(Size = auto) when scope.last && scope.level == 1 -> mesh(Kit.Panel, Mirror = true)
    Bay -> mesh(Kit.Panel)
}

grammar Posts
{
    Lot    -> extrude(3m) Mass
    Mass   -> comp(Faces) { Front: Facade }
    Facade -> split(X) "[Post]*"
    Post(Size = 1m) when scope.first -> mesh(Kit.First)
    Post when scope.last -> mesh(Kit.Last)
    Post when scope.index == 2 -> mesh(Kit.Third)
    Post -> mesh(Kit.Middle)
}

grammar Height(MinFrontage = 4m)
{
    Lot when lot.height > 10m    -> poly(Material = "tall")
    Lot when lot.frontage < 6m   -> poly(Material = "narrow")
    Lot -> poly(Material = "plain")
}

grammar Stack
{
    Lot -> extrude(12m) Stack
    Stack(Size = 1m, Scalable) when scope.size.z > 3.5m -> split(Z) "[Floor][Stack]"
    Stack -> mesh(Kit.Cap)
    Floor(Size = 3m) -> mesh(Kit.Panel)
}

grammar Forever
{
    Lot -> extrude(3m) Up
    Up  -> translate(0, 0, 1m) Up
}

grammar Taper
{
    Lot   -> extrude(10m) taper(Top = 0.5) Mass
    Mass  -> split(Z) "[Floor]*"
    Floor(Size = 2.5m) -> comp(Faces) { Front: Wall  Top: Cap }
    Wall  -> poly(Material = "wall")
    Cap   -> poly(Material = "cap")
}

grammar Turn
{
    Lot  -> extrude(3m) rotate(Z, 90deg) Mass
    Mass -> mesh(Kit.Panel)
}

grammar Windows
{
    Lot    -> extrude(3m) Mass
    Mass   -> comp(Faces) { Front: Facade  Side: Facade  Back: Facade }
    Facade -> split(X) "[Bay]*"
    Bay(Size = 1m) -> mesh(Kit.Window)
}

grammar Reshape
{
    Lot  -> offset(-1m) translate(1m, 0, 0) Foot
    Foot -> size(X = 50%, Y = 2m) Cut
    Cut  -> poly(Material = "cut")
}

grammar Parallel
{
    Lot     -> Ground Outline Marker
    Ground  -> poly(Material = "ground")
    Outline -> offset(-50cm) poly(Material = "outline")
    Marker  -> { Flag: 0, nil: 1 }
    Flag    -> poly(Material = "flag")
}

grammar Placed
{
    Lot -> split(X) "[Cell]*"
    Cell(Size = 4m) when scope.first -> mesh(Kit.Cap, Place = 0.25, Offset = (0, 50cm, 10cm))
    Cell -> mesh(Kit.Cap, Fit = Center, Place = scope.index, Mirror = true)
}

profile Lamps(MinWidth = 10m)
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Post]*[Gap]"
    Gap(Size = 9m, Scalable) -> nil
    Post(Size = auto) -> mesh(Kit.Cap, Fit = Center, Place = 0.25)
}

profile Kerbs(Align = Right)
{
    Section -> split(X) "[Kerb][Kerb]"
    Kerb(Size = 1m) -> mesh(Kit.Cap, Fit = None)
}

grammar Elevation
{
    Lot  -> extrude(10m) split(Z) "[Low][High]"
    Low(Size = 4m) -> comp(Faces) { Front: Face }
    High(Size = 1m, Scalable) -> comp(Faces) { Front: Face }
    Face when scope.elevation > 3m -> mesh(Kit.Cap)
    Face -> mesh(Kit.Panel)
}

grammar Marks
{
    Lot when lot.over > 0 || lot.walkway > 0 -> poly(Material = "raised")
    Lot -> poly(Material = "ground")
}
)DCG");

	/** A straight piece of road 30 m long: a 12 m carriageway between two 4 m sidewalks. */
	FDreamCityRoadSection TestSection(const double Width = 2000.0)
	{
		FDreamCityRoadSection Section;
		Section.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("Road")).Build();
		Section.Seed = 7;
		Section.Width = Width;
		Section.Length = 3000.0;
		Section.Values = { { DreamCity::RoadValues::Width, Width - 800.0 }, { DreamCity::RoadValues::Sidewalk, 400.0 }, { DreamCity::RoadValues::Length, 3000.0 } };
		return Section;
	}

	FDreamCityKit TestKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Test");
		Kit.AddSlot(TEXT("Panel"), FVector(250, 300, 20));
		Kit.AddSlot(TEXT("First"), FVector(100, 300, 20));
		Kit.AddSlot(TEXT("Middle"), FVector(100, 300, 20));
		Kit.AddSlot(TEXT("Third"), FVector(100, 300, 20));
		Kit.AddSlot(TEXT("Last"), FVector(100, 300, 20));
		Kit.AddSlot(TEXT("Cap"), FVector(100, 100, 100));
		Kit.AddSlot(TEXT("Clear"), FVector(100, 300, 5));
		Kit.AddSlot(TEXT("Leaded"), FVector(100, 300, 5));
		FDreamCityKitCategory& Window = Kit.Categories.AddDefaulted_GetRef();
		Window.Name = TEXT("Window");
		Window.Slots = { TEXT("Clear"), TEXT("Leaded") };
		Window.Weights = { 3.0, 1.0 };
		return Kit;
	}

	bool CompileOperators(FAutomationTestBase& Test, const TCHAR* Name, FDreamCityGrammarIR& Out)
	{
		return CompileGrammar(Test, OperatorsSource, Name, Out);
	}

	bool PointsAre(const TArray<FVector>& Points, const TArray<FVector>& Expected)
	{
		if (Points.Num() != Expected.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			if (!Points[Index].Equals(Expected[Index], 1e-6))
			{
				return false;
			}
		}
		return true;
	}

	FString DescribePoints(const TArray<FVector>& Points)
	{
		TArray<FString> Parts;
		for (const FVector& Point : Points)
		{
			Parts.Add(FString::Printf(TEXT("(%.3f, %.3f, %.3f)"), Point.X, Point.Y, Point.Z));
		}
		return FString::Join(Parts, TEXT(" "));
	}
}

using namespace DreamCityGrammarVMTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMSetbackTest, "DreamCity.Grammar.VM.SetbackMovesEachEdgeByItsCategoryAndTags",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMSetbackTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileOperators(*this, TEXT("Setback"), Grammar))
	{
		return false;
	}
	FDreamCityLot Lot = MakeRectLot(TEXT("Deep"), FVector2D(0, 0), 0, 1000, 2000, 900);
	FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	if (TestEqual(TEXT("one footprint"), Output.Polygons.Num(), 1))
	{
		const TArray<FVector> Expected = { FVector(50, 100, 0), FVector(950, 100, 0), FVector(950, 1800, 0), FVector(50, 1800, 0) };
		TestTrue(FString::Printf(TEXT("1 m from the street, 50 cm from the sides, 2 m from the back, starting at the front: %s"), *DescribePoints(Output.Polygons[0].Points)),
			PointsAre(Output.Polygons[0].Points, Expected));
	}

	// An edge tagged "wall" is seen by edge.wall while its own distance is worked out.
	Lot.Edges[2].Tags.Add(TEXT("wall"));
	Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	if (TestEqual(TEXT("one footprint against the wall"), Output.Polygons.Num(), 1))
	{
		const TArray<FVector> Expected = { FVector(50, 100, 0), FVector(950, 100, 0), FVector(950, 2000, 0), FVector(50, 2000, 0) };
		TestTrue(FString::Printf(TEXT("built up to the town wall: %s"), *DescribePoints(Output.Polygons[0].Points)), PointsAre(Output.Polygons[0].Points, Expected));
	}

	// Turned and moved, the same lot gives the same footprint, turned and moved.
	const FDreamCityLot Turned = MakeRectLot(TEXT("Turned"), FVector2D(3000, -2000), 30, 1000, 2000, 900);
	Output = ExpandForTest(Turned, Grammar, FDreamCityKit());
	if (TestEqual(TEXT("one turned footprint"), Output.Polygons.Num(), 1))
	{
		TArray<FVector2D> Plan;
		for (const FVector& Point : Output.Polygons[0].Points)
		{
			Plan.Emplace(Point.X, Point.Y);
		}
		TestEqual(TEXT("900 by 1700"), DreamCity::Polygon::SignedArea(Plan), 900.0 * 1700.0, 1e-3);
	}

	// A lot too small for its setback builds nothing and says why.
	const FDreamCityLot Tiny = MakeRectLot(TEXT("Tiny"), FVector2D(0, 0), 0, 80, 250, 900);
	Output = ExpandForTest(Tiny, Grammar, FDreamCityKit());
	TestEqual(TEXT("nothing is left"), Output.Polygons.Num(), 0);
	TestTrue(TEXT("DCG5010 at the setback"), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::PolygonCollapsed, 3, 13));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMFacadeTest, "DreamCity.Grammar.VM.KitPiecesSitInTheirCellsFacingTheStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMFacadeTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileOperators(*this, TEXT("Facade"), Grammar))
	{
		return false;
	}
	const FDreamCityKit Kit = TestKit();
	const FDreamCityLot Lot = MakeRectLot(TEXT("Facade"), FVector2D(0, 0), 0, 1000, 800, 600);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, Kit);
	TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Output.Diagnostics), FString(TEXT("(no diagnostics)")));
	if (!TestEqual(TEXT("two storeys of four bays"), Output.Instances.Num(), 8))
	{
		return false;
	}

	// Seen from the street, X runs left to right along the front, Y up, Z out towards the street.
	const FTransform& First = Output.Instances[0].Transform;
	TestTrue(TEXT("the first bay's corner is the lot's"), First.TransformPosition(FVector::ZeroVector).Equals(FVector(0, 0, 0), 1e-9));
	TestTrue(TEXT("its far corner is 2.5 m along and 3 m up"), First.TransformPosition(FVector(250, 300, 0)).Equals(FVector(250, 0, 300), 1e-9));
	TestTrue(TEXT("its depth points at the street"), First.TransformVector(FVector(0, 0, 20)).Equals(FVector(0, -20, 0), 1e-9));
	TestEqual(TEXT("its path"), Output.Instances[0].Path, FString(TEXT("Lot/Mass/Facade[front.0]/Storey[0]/Bay[0]/mesh[0]")));

	const FDreamCityGrammarInstance& Upper = Output.Instances[5];
	TestEqual(TEXT("the second bay upstairs"), Upper.Path, FString(TEXT("Lot/Mass/Facade[front.0]/Storey[1]/Bay[1]/mesh[0]")));
	TestTrue(TEXT("sits 2.5 m along and 3 m up"), Upper.Transform.TransformPosition(FVector::ZeroVector).Equals(FVector(250, 0, 300), 1e-9));

	// The last bay upstairs is mirrored: it covers the same box, entered from the other end.
	const FDreamCityGrammarInstance& Mirrored = Output.Instances[7];
	TestTrue(TEXT("mirrored along X"), Mirrored.Transform.GetScale3D().X < 0);
	TestTrue(TEXT("its origin is at the box's far end"), Mirrored.Transform.TransformPosition(FVector::ZeroVector).Equals(FVector(1000, 0, 300), 1e-9));
	TestTrue(TEXT("and its far end at the box's near end"), Mirrored.Transform.TransformPosition(FVector(250, 0, 0)).Equals(FVector(750, 0, 300), 1e-9));

	// The same lot turned a quarter: the front runs up Y and faces +X.
	const FDreamCityLot Turned = MakeRectLot(TEXT("FacadeTurned"), FVector2D(500, 500), 90, 1000, 800, 600);
	const FDreamCityGrammarOutput TurnedOutput = ExpandForTest(Turned, Grammar, Kit);
	if (TestEqual(TEXT("the turned lot has eight bays too"), TurnedOutput.Instances.Num(), 8))
	{
		const FTransform& Bay = TurnedOutput.Instances[0].Transform;
		TestTrue(TEXT("along the front is +Y"), Bay.TransformVector(FVector(250, 0, 0)).Equals(FVector(0, 250, 0), 1e-9));
		TestTrue(TEXT("out of the facade is +X"), Bay.TransformVector(FVector(0, 0, 20)).Equals(FVector(20, 0, 0), 1e-9));
	}

	// A pivot is honoured: the mesh origin sits at the pivot inside the cell.
	FDreamCityKit Pivoted = Kit;
	Pivoted.Slots[Pivoted.FindSlot(TEXT("Panel"))].Pivot = FVector(125, 0, 10);
	const FDreamCityGrammarOutput PivotOutput = ExpandForTest(Lot, Grammar, Pivoted);
	if (TestEqual(TEXT("pivoted bays"), PivotOutput.Instances.Num(), 8))
	{
		TestTrue(TEXT("the pivot is 1.25 m along the cell"), PivotOutput.Instances[1].Transform.TransformPosition(FVector(-125, 0, -10)).Equals(FVector(250, 0, 0), 1e-9));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMConditionsTest, "DreamCity.Grammar.VM.ConditionsPickTheFirstRuleThatHolds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMConditionsTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Posts;
	if (CompileOperators(*this, TEXT("Posts"), Posts))
	{
		const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Posts"), FVector2D(0, 0), 0, 500, 500, 300), Posts, TestKit());
		TArray<FString> Slots;
		for (const FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			Slots.Add(Instance.Slot.ToString());
		}
		TestEqual(TEXT("first, by index, last and the rest"), FString::Join(Slots, TEXT(" ")), FString(TEXT("First Middle Third Middle Last")));
	}

	FDreamCityGrammarIR Height;
	if (CompileOperators(*this, TEXT("Height"), Height))
	{
		const auto Material = [this, &Height](const FDreamCityLot& Lot)
		{
			const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Height, FDreamCityKit());
			return Output.Polygons.Num() == 1 ? Output.Polygons[0].Material.ToString() : FString(TEXT("nothing"));
		};
		TestEqual(TEXT("a tall lot"), Material(MakeRectLot(TEXT("Tall"), FVector2D(0, 0), 0, 500, 900, 1200)), FString(TEXT("tall")));
		TestEqual(TEXT("a narrow lot"), Material(MakeRectLot(TEXT("Narrow"), FVector2D(0, 0), 0, 500, 900, 600)), FString(TEXT("narrow")));
		TestEqual(TEXT("a plain lot"), Material(MakeRectLot(TEXT("Plain"), FVector2D(0, 0), 0, 800, 900, 600)), FString(TEXT("plain")));

		// Below MinFrontage the lot is skipped, with a warning.
		const FDreamCityGrammarOutput Skipped = ExpandForTest(MakeRectLot(TEXT("Sliver"), FVector2D(0, 0), 0, 350, 900, 600), Height, FDreamCityKit());
		TestEqual(TEXT("a sliver is skipped"), Skipped.Polygons.Num(), 0);
		TestTrue(TEXT("and says so"), HasDiagnostic(Skipped.Diagnostics, DreamCity::GrammarCodes::BadLot));
	}

	// How high a scope starts over the lot's base, wherever the lot stands.
	FDreamCityGrammarIR Elevation;
	if (CompileOperators(*this, TEXT("Elevation"), Elevation))
	{
		FDreamCityLot Lot = MakeRectLot(TEXT("Elevation"), FVector2D(0, 0), 0, 500, 500, 1000);
		for (const double Base : { 0.0, 750.0 })
		{
			Lot.BaseZ = Base;
			const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Elevation, TestKit());
			TArray<FString> Slots;
			for (const FDreamCityGrammarInstance& Instance : Output.Instances)
			{
				Slots.Add(Instance.Slot.ToString());
			}
			TestEqual(FString::Printf(TEXT("the face on the ground and the one 4 m up, the lot at %.0f"), Base), FString::Join(Slots, TEXT(" ")), FString(TEXT("Panel Cap")));
		}
	}

	// What the city marks only some lots with is 0 on the rest, and nothing is said of it.
	FDreamCityGrammarIR Marks;
	if (CompileOperators(*this, TEXT("Marks"), Marks))
	{
		FDreamCityLot Lot = MakeRectLot(TEXT("Marks"), FVector2D(0, 0), 0, 500, 500, 1000);
		const FDreamCityGrammarOutput Plain = ExpandForTest(Lot, Marks, FDreamCityKit());
		TestTrue(TEXT("a lot of no mark is on the ground"), Plain.Polygons.Num() == 1 && Plain.Polygons[0].Material == TEXT("ground"));
		TestEqual(FString::Printf(TEXT("and nothing is said: %s"), *DescribeDiagnostics(Plain.Diagnostics)), Plain.Diagnostics.Num(), 0);
		Lot.Values.Add(DreamCity::LotValues::Over, 700.0);
		const FDreamCityGrammarOutput Raised = ExpandForTest(Lot, Marks, FDreamCityKit());
		TestTrue(TEXT("a piece over a way is told"), Raised.Polygons.Num() == 1 && Raised.Polygons[0].Material == TEXT("raised"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMRecursionTest, "DreamCity.Grammar.VM.RecursionRunsUntilItsConditionFailsOrTheDepthGuard",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMRecursionTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Stack;
	if (CompileOperators(*this, TEXT("Stack"), Stack))
	{
		const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Stack"), FVector2D(0, 0), 0, 1000, 1000, 1200), Stack, TestKit());
		TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Output.Diagnostics), FString(TEXT("(no diagnostics)")));
		const TArray<FString> Paths =
		{
			TEXT("Lot/Stack/Floor[0]/mesh[0]"),
			TEXT("Lot/Stack/Stack[1]/Floor[0]/mesh[0]"),
			TEXT("Lot/Stack/Stack[1]/Stack[1]/Floor[0]/mesh[0]"),
			TEXT("Lot/Stack/Stack[1]/Stack[1]/Stack[1]/mesh[0]"),
		};
		TArray<FString> Got;
		for (const FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			Got.Add(Instance.Path);
		}
		TestEqual(TEXT("three floors, then the cap where less than 3.5 m is left"), FString::Join(Got, TEXT(" ")), FString::Join(Paths, TEXT(" ")));
		for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
		{
			TestEqual(FString::Printf(TEXT("piece %d sits 3 m above the last"), Index), Output.Instances[Index].Transform.GetTranslation().Z, 300.0 * Index, 1e-9);
		}
	}

	FDreamCityGrammarIR Forever;
	if (CompileOperators(*this, TEXT("Forever"), Forever))
	{
		const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Forever"), FVector2D(0, 0), 0, 1000, 1000, 300), Forever, TestKit());
		TestTrue(FString::Printf(TEXT("DCG5040 where the recursion is:\n%s"), *DescribeDiagnostics(Output.Diagnostics)),
			HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::DepthExceeded, 46, 5));
		TestTrue(TEXT("reported once"), Output.Diagnostics.Num() == 1);
		TestEqual(TEXT("the guard stops it at the depth limit"), Output.ScopeCount, DreamCity::GrammarIR::DefaultMaxDepth + 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMTaperTest, "DreamCity.Grammar.VM.ATaperedMassSplitsIntoShrinkingFloors",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMTaperTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Taper;
	if (!CompileOperators(*this, TEXT("Taper"), Taper))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Taper"), FVector2D(0, 0), 0, 1000, 1000, 1000), Taper, FDreamCityKit());
	if (!TestEqual(TEXT("four floors, a wall and a top each"), Output.Polygons.Num(), 8))
	{
		return false;
	}
	for (int32 Floor = 0; Floor < 4; ++Floor)
	{
		const FDreamCityGrammarPolygon& Wall = Output.Polygons[Floor * 2];
		const FDreamCityGrammarPolygon& Cap = Output.Polygons[Floor * 2 + 1];
		const double Bottom = 1.0 - 0.5 * Floor / 4.0;
		const double Top = 1.0 - 0.5 * (Floor + 1) / 4.0;
		TArray<FVector2D> Plan;
		for (const FVector& Point : Cap.Points)
		{
			Plan.Emplace(Point.X, Point.Y);
			TestEqual(FString::Printf(TEXT("floor %d's top is level at its height"), Floor), Point.Z, 250.0 * (Floor + 1), 1e-9);
		}
		TestEqual(FString::Printf(TEXT("floor %d's top shrinks with the taper"), Floor), DreamCity::Polygon::SignedArea(Plan), 1e6 * Top * Top, 1e-3);
		TestEqual(FString::Printf(TEXT("floor %d's front is a trapezoid"), Floor), Wall.Points.Num(), 4);
		TestEqual(FString::Printf(TEXT("floor %d's front is as wide at the bottom as the floor below's top"), Floor),
			FVector::Distance(Wall.Points[0], Wall.Points[1]), 1000.0 * Bottom, 1e-9);
		TestTrue(FString::Printf(TEXT("floor %d's front leans back"), Floor), Wall.Normal.Z > 0 && Wall.Normal.Y < 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMRotateTest, "DreamCity.Grammar.VM.RotateTurnsAScopeAboutItsCentre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMRotateTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Turn;
	if (!CompileOperators(*this, TEXT("Turn"), Turn))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Turn"), FVector2D(0, 0), 0, 1000, 600, 300), Turn, TestKit());
	if (!TestEqual(TEXT("one piece"), Output.Instances.Num(), 1))
	{
		return false;
	}
	// The 10 x 6 x 3 m box turned a quarter about its centre (5, 3) lies 6 m along X and 10 m along Y.
	const FTransform& Box = Output.Instances[0].Transform;
	TestTrue(TEXT("its near corner"), Box.TransformPosition(FVector::ZeroVector).Equals(FVector(800, -200, 0), 1e-9));
	TestTrue(TEXT("its far corner"), Box.TransformPosition(FVector(250, 300, 20)).Equals(FVector(200, 800, 300), 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMCategoryTest, "DreamCity.Grammar.VM.AKitCategoryDrawsItsSlotsByWeight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMCategoryTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Windows;
	if (!CompileOperators(*this, TEXT("Windows"), Windows))
	{
		return false;
	}
	int32 Clear = 0;
	int32 Leaded = 0;
	for (int32 Lot = 0; Lot < 10; ++Lot)
	{
		const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(FString::Printf(TEXT("Windows%d"), Lot), FVector2D(0, 0), 0, 2000, 2000, 300), Windows, TestKit());
		for (const FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			Clear += Instance.Slot == FName(TEXT("Clear")) ? 1 : 0;
			Leaded += Instance.Slot == FName(TEXT("Leaded")) ? 1 : 0;
		}
	}
	TestEqual(TEXT("every window is one of the category's slots"), Clear + Leaded, 10 * 4 * 20);
	TestTrue(FString::Printf(TEXT("3 : 1 comes out near 600 : 200 (%d : %d)"), Clear, Leaded), FMath::Abs(Clear - 600) < 80);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMReshapeTest, "DreamCity.Grammar.VM.OffsetTranslateAndSizeReshapeTheScope",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMReshapeTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Reshape;
	if (!CompileOperators(*this, TEXT("Reshape"), Reshape))
	{
		return false;
	}
	// In by 1 m all round, along by 1 m, then half as wide and 2 m deep from the scope's corner.
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Reshape"), FVector2D(0, 0), 0, 1000, 2000, 300), Reshape, FDreamCityKit());
	if (TestEqual(TEXT("one polygon"), Output.Polygons.Num(), 1))
	{
		const TArray<FVector> Expected = { FVector(200, 100, 0), FVector(600, 100, 0), FVector(600, 300, 0), FVector(200, 300, 0) };
		TestTrue(FString::Printf(TEXT("offset, moved and resized: %s"), *DescribePoints(Output.Polygons[0].Points)), PointsAre(Output.Polygons[0].Points, Expected));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMParallelTest, "DreamCity.Grammar.VM.ParallelSuccessorsEachBuildFromTheSameScope",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMParallelTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Parallel;
	if (!CompileOperators(*this, TEXT("Parallel"), Parallel))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Parallel"), FVector2D(0, 0), 0, 1000, 1000, 300), Parallel, FDreamCityKit());
	TArray<FString> Paths;
	for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
	{
		Paths.Add(Polygon.Path);
	}
	TestEqual(TEXT("both successors build, each under its own name; a pick of nil builds nothing"), FString::Join(Paths, TEXT(" ")),
		FString(TEXT("Lot/Ground/poly[0] Lot/Outline/poly[0]")));
	if (Output.Polygons.Num() == 2)
	{
		TestEqual(TEXT("the first sees the lot as it is"), Output.Polygons[0].Points[1].X, 1000.0, 1e-9);
		TestEqual(TEXT("the second's offset does not reach the first"), Output.Polygons[1].Points[1].X, 950.0, 1e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMPlaceTest, "DreamCity.Grammar.VM.PlaceAndOffsetPutAPieceAcrossItsCell",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMPlaceTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Placed;
	if (!CompileOperators(*this, TEXT("Placed"), Placed))
	{
		return false;
	}
	// Two 4 m cells across an 8 m by 6 m lot, a 1 m cap in each.
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Placed"), FVector2D(0, 0), 0, 800, 600, 300), Placed, TestKit());
	TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Output.Diagnostics), FString(TEXT("(no diagnostics)")));
	if (!TestEqual(TEXT("a cap in each cell"), Output.Instances.Num(), 2))
	{
		return false;
	}

	// A quarter of the way across what the cell leaves it, at its own width, stretched along Y as the fit says, then moved.
	const FTransform& First = Output.Instances[0].Transform;
	TestTrue(FString::Printf(TEXT("the first stands 75 cm in, moved 50 cm along Y and 10 cm up (%s)"), *First.GetTranslation().ToString()),
		First.GetTranslation().Equals(FVector(75, 50, 10), 1e-9));
	TestTrue(FString::Printf(TEXT("its own width, the lot's depth (%s)"), *First.GetScale3D().ToString()), First.GetScale3D().Equals(FVector(1, 6, 1), 1e-9));

	// Flush with the far end, centred along Y, and mirrored within the same box.
	const FTransform& Second = Output.Instances[1].Transform;
	TestTrue(FString::Printf(TEXT("the second is flush with the lot's far side, its origin there as it is mirrored (%s)"), *Second.GetTranslation().ToString()),
		Second.GetTranslation().Equals(FVector(800, 250, 0), 1e-9));
	TestTrue(TEXT("and flipped along X"), Second.GetScale3D().Equals(FVector(-1, 1, 1), 1e-9));

	// Past the end is clamped, and said.
	const FDreamCityGrammarOutput Wide = ExpandForTest(MakeRectLot(TEXT("Placed3"), FVector2D(0, 0), 0, 1200, 600, 300), Placed, TestKit());
	TestTrue(TEXT("Place = 2 is clamped to 1, with DCG5060"), HasDiagnostic(Wide.Diagnostics, DreamCity::GrammarCodes::BadValue)
		&& Wide.Instances.Num() == 3 && Wide.Instances[2].Transform.GetTranslation().Equals(FVector(1200, 250, 0), 1e-9));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMProfileTest, "DreamCity.Grammar.VM.AProfileDressesARoadSectionAcrossAndAlong",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMProfileTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Lamps;
	FDreamCityGrammarIR Kerbs;
	FDreamCityGrammarIR Placed;
	if (!CompileOperators(*this, TEXT("Lamps"), Lamps) || !CompileOperators(*this, TEXT("Kerbs"), Kerbs) || !CompileOperators(*this, TEXT("Placed"), Placed))
	{
		return false;
	}
	const FDreamCityKit Kit = TestKit();
	FDreamCityExpandOptions Options;
	Options.bRecordPaths = true;

	// Across, the sidewalks and the carriageway from road.*; along each sidewalk, a post every 10 m or so.
	const FDreamCityRoadSection Section = TestSection();
	const FDreamCityGrammarOutput Output = DreamCity::Grammar::ExpandProfile(Section, Lamps, Kit, Options);
	TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Output.Diagnostics), FString(TEXT("(no diagnostics)")));
	if (!TestEqual(TEXT("two posts on each sidewalk"), Output.Instances.Num(), 4))
	{
		return false;
	}
	TArray<FString> Where;
	for (const FDreamCityGrammarInstance& Instance : Output.Instances)
	{
		Where.Add(FString::Printf(TEXT("%.1f,%.1f"), Instance.Transform.GetTranslation().X, Instance.Transform.GetTranslation().Y));
		TestEqual(FString::Printf(TEXT("%s hangs off the road"), *Instance.Path), Instance.Scope, DreamCity::Grammar::ScopeId(Section.Id, Instance.Path));
	}
	TestEqual(TEXT("a quarter of the way across each sidewalk, the gaps sharing what is left along it"), FString::Join(Where, TEXT(" ")),
		FString(TEXT("75.0,933.3 75.0,1966.7 1675.0,933.3 1675.0,1966.7")));
	TestEqual(TEXT("paths start at Section"), Output.Instances[1].Path, FString(TEXT("Section/Walk[0]/Post[3]/mesh[0]")));

	// The same section again is the same to the bit; another seed draws nothing here, so it is too.
	FString Difference;
	TestTrue(TEXT("a pure function of the section"), AreBitIdentical(Output, DreamCity::Grammar::ExpandProfile(Section, Lamps, Kit, Options), Difference));

	// Narrower than MinWidth, skipped and said at Section.
	const FDreamCityGrammarOutput Narrow = DreamCity::Grammar::ExpandProfile(TestSection(900.0), Lamps, Kit, Options);
	TestTrue(TEXT("a road narrower than MinWidth is skipped, with DCG5001 at Section"), Narrow.Instances.IsEmpty()
		&& HasDiagnostic(Narrow.Diagnostics, DreamCity::GrammarCodes::BadLot, Lamps.Symbols[Lamps.Start].Line, Lamps.Symbols[Lamps.Start].Column));

	// Strips that do not fill the road stand where Align says: from the right, against the left, or centred.
	const auto KerbsAt = [&](const EDreamCityProfileAlign Align)
	{
		FDreamCityGrammarIR Aligned = Kerbs;
		Aligned.Align = Align;
		TArray<FString> Xs;
		for (const FDreamCityGrammarInstance& Instance : DreamCity::Grammar::ExpandProfile(Section, Aligned, Kit).Instances)
		{
			Xs.Add(FString::Printf(TEXT("%.0f"), Instance.Transform.GetTranslation().X));
		}
		return FString::Join(Xs, TEXT(" "));
	};
	TestEqual(TEXT("Align = Right starts at the right street line"), KerbsAt(EDreamCityProfileAlign::Right), FString(TEXT("0 100")));
	TestEqual(TEXT("Align = Left ends at the left one"), KerbsAt(EDreamCityProfileAlign::Left), FString(TEXT("1800 1900")));
	TestEqual(TEXT("Align = Center between them"), KerbsAt(EDreamCityProfileAlign::Center), FString(TEXT("900 1000")));

	// A profile dresses roads and a grammar builds on lots, each only its own.
	TestTrue(TEXT("a grammar does not dress a road"), HasDiagnostic(DreamCity::Grammar::ExpandProfile(Section, Placed, Kit).Diagnostics, DreamCity::GrammarCodes::BadLot));
	TestTrue(TEXT("nor a profile build on a lot"), HasDiagnostic(ExpandForTest(MakeRectLot(TEXT("Road"), FVector2D(0, 0), 0, 1000, 1000, 300), Lamps, Kit).Diagnostics,
		DreamCity::GrammarCodes::BadLot));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMTileCutTest, "DreamCity.Grammar.VM.ATilingEndsWhereItsPolygonDoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMTileCutTest::RunTest(const FString& Parameters)
{
	using ECategory = EDreamCityEdgeCategory;
	FDreamCityKit Kit;
	Kit.Name = TEXT("Tiles");
	Kit.AddSlot(TEXT("Tile"), FVector(100, 100, 6)).Mesh = TEXT("/Game/Tiles/SM_Tile");
	FDreamCityKitSlot& Painted = Kit.AddSlot(TEXT("Painted"), FVector(100, 100, 6));
	Painted.Mesh = TEXT("/Game/Tiles/SM_Painted");
	Painted.Materials = { TEXT("/Game/Tiles/MI_Painted") };
	// Its texture across its top as read from its mesh: two repeats a metre, both ways.
	Painted.bTopTexture = true;
	Painted.TopU = FVector2D(0.02, 0.0);
	Painted.TopV = FVector2D(0.0, 0.02);
	FDreamCityKitSlot& Flat = Kit.AddSlot(TEXT("Flat"), FVector(100, 100, 6));
	Flat.Mesh = TEXT("/Game/Tiles/SM_Flat");
	Flat.Flat = TEXT("/Game/Tiles/MI_FlatTiles");
	// As a kit piece's top is: a metre to a unit along X, down Y, starting half a unit along.
	Flat.bTopTexture = true;
	Flat.TopU = FVector2D(0.01, 0.0);
	Flat.TopV = FVector2D(0.0, -0.01);
	Flat.TopOrigin = FVector2D(0.5, 0.0);
	const TCHAR* Source = TEXT("grammar Tiled { Lot -> mesh(Kit.Tile, Fit = Tile) } grammar Painted { Lot -> mesh(Kit.Painted, Fit = Tile) } grammar Flat { Lot -> mesh(Kit.Flat, Fit = Tile) }");
	FDreamCityGrammarIR Tiled;
	FDreamCityGrammarIR PaintedTiles;
	FDreamCityGrammarIR FlatTiles;
	if (!CompileGrammar(*this, Source, TEXT("Tiled"), Tiled, &Kit) || !CompileGrammar(*this, Source, TEXT("Painted"), PaintedTiles, &Kit)
		|| !CompileGrammar(*this, Source, TEXT("Flat"), FlatTiles, &Kit))
	{
		return false;
	}

	// A trapezoid whose sides lean in a metre over its 6 m depth: ten cells along it, six up, and the first and last
	// cell of every row crossed by a side.
	const TArray<FVector2D> Trapezoid = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(900, 600), FVector2D(100, 600) };
	const FDreamCityLot Lot = MakeLot(TEXT("Trapezoid"), Trapezoid, { ECategory::Front, ECategory::Side, ECategory::Back, ECategory::Side }, 900);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Tiled, Kit);
	TestEqual(TEXT("the cells wholly inside are pieces"), Output.Instances.Num(), 48);
	TestEqual(TEXT("the cells a side crosses are cut"), Output.Polygons.Num(), 12);
	double Covered = 0;
	for (const FDreamCityGrammarInstance& Piece : Output.Instances)
	{
		const FVector Extent = Piece.Transform.GetRotation().RotateVector(Piece.Transform.GetScale3D() * FVector(100, 100, 6));
		const FVector2D Min(Piece.Transform.GetTranslation());
		const FVector2D Max = Min + FVector2D(Extent);
		const FVector2D Middle = (Min + Max) * 0.5;
		for (const FVector2D& Corner : { Min, Max, FVector2D(Min.X, Max.Y), FVector2D(Max.X, Min.Y) })
		{
			if (!DreamCity::Polygon::Contains(Trapezoid, Corner + (Middle - Corner) * 1e-6))
			{
				AddError(FString::Printf(TEXT("%s reaches past the polygon at %s"), *Piece.Path, *Corner.ToString()));
			}
		}
		Covered += FMath::Abs(Extent.X * Extent.Y);
	}
	for (const FDreamCityGrammarPolygon& Cut : Output.Polygons)
	{
		TArray<FVector2D> Plan;
		for (const FVector& Point : Cut.Points)
		{
			Plan.Emplace(Point.X, Point.Y);
			TestEqual(FString::Printf(TEXT("%s lies flat at the pieces' depth"), *Cut.Path), Point.Z, 6.0, 1e-6);
		}
		Covered += DreamCity::Polygon::SignedArea(Plan);
		TestTrue(FString::Printf(TEXT("%s is drawn in its mesh's material"), *Cut.Path), Cut.Material.IsNone() && Cut.Mesh == TEXT("/Game/Tiles/SM_Tile"));
		TestTrue(FString::Printf(TEXT("%s faces up"), *Cut.Path), Cut.Normal.Equals(FVector::UpVector, 1e-9));
		TestTrue(FString::Printf(TEXT("%s's texture runs along the tiling"), *Cut.Path), Cut.UAxis.Equals(FVector::XAxisVector, 1e-9) && Cut.VAxis.Equals(FVector::YAxisVector, 1e-9));
	}
	TestEqual(TEXT("pieces and cuts cover the polygon once"), Covered, DreamCity::Polygon::SignedArea(Trapezoid), 1e-3);

	// A rule's or slot's material draws the cuts instead of the mesh's own, textured as the piece's top would be in its
	// cell: twice a metre's units a metre, from the cell's corner.
	for (const FDreamCityGrammarPolygon& Cut : ExpandForTest(Lot, PaintedTiles, Kit).Polygons)
	{
		TestTrue(FString::Printf(TEXT("%s is drawn in the slot's material"), *Cut.Path), Cut.Material == FName(TEXT("/Game/Tiles/MI_Painted")) && Cut.Mesh.IsEmpty());
		TestTrue(FString::Printf(TEXT("%s is textured as its piece"), *Cut.Path), Cut.UAxis.Equals(FVector(2, 0, 0), 1e-9) && Cut.VAxis.Equals(FVector(0, 2, 0), 1e-9)
			&& FMath::IsNearlyEqual(FMath::Fmod(Cut.UVOrigin.X, 100.0), 0.0, 1e-6) && FMath::IsNearlyEqual(FMath::Fmod(Cut.UVOrigin.Y, 100.0), 0.0, 1e-6));
	}

	// A slot with a Flat material is drawn as the surface it tiles: one polygon over the whole of it, at the pieces'
	// depth, its texture running along the scope from where the tiling starts.
	const FDreamCityGrammarOutput Flattened = ExpandForTest(Lot, FlatTiles, Kit);
	TestEqual(TEXT("a flat tiling lays no piece"), Flattened.Instances.Num(), 0);
	if (TestEqual(TEXT("and draws one polygon"), Flattened.Polygons.Num(), 1))
	{
		const FDreamCityGrammarPolygon& Surface = Flattened.Polygons[0];
		TArray<FVector2D> Plan;
		for (const FVector& Point : Surface.Points)
		{
			Plan.Emplace(Point.X, Point.Y);
		}
		TestEqual(TEXT("the whole polygon"), DreamCity::Polygon::SignedArea(Plan), DreamCity::Polygon::SignedArea(Trapezoid), 1e-3);
		TestTrue(TEXT("in the Flat material"), Surface.Material == FName(TEXT("/Game/Tiles/MI_FlatTiles")) && Surface.Mesh.IsEmpty());
		TestTrue(TEXT("at the pieces' depth"), Surface.Points.Num() == 4 && FMath::IsNearlyEqual(Surface.Points[0].Z, 6.0, 1e-6));
		TestTrue(TEXT("its texture the pieces' top, one after the next from where the tiling starts"), Surface.UAxis.Equals(FVector::XAxisVector, 1e-9)
			&& Surface.VAxis.Equals(-FVector::YAxisVector, 1e-9) && Surface.UVOrigin.Equals(FVector(0, 0, 6), 1e-6) && Surface.UVOffset.Equals(FVector2D(50, 0), 1e-9));
	}

	// Offline the pieces are laid, a flat slot's too, and those the edge crosses are clipped to the polygon.
	FDreamCityExpandOptions Offline;
	Offline.bOffline = true;
	Offline.bRecordPaths = true;
	for (const FDreamCityGrammarIR* Grammar : { &Tiled, &FlatTiles })
	{
		const FDreamCityGrammarOutput Laid = DreamCity::Grammar::Expand(Lot, *Grammar, Kit, Offline);
		TestEqual(TEXT("offline, every cell is a piece"), Laid.Instances.Num(), 60);
		TestEqual(TEXT("and nothing is drawn flat"), Laid.Polygons.Num(), 0);
		double Clipped = 0;
		int32 Clips = 0;
		for (const FDreamCityGrammarInstance& Piece : Laid.Instances)
		{
			if (Piece.Clip.IsEmpty())
			{
				continue;
			}
			++Clips;
			TArray<FVector2D> Plan;
			for (const FVector& Point : Piece.Clip)
			{
				Plan.Emplace(Point.X, Point.Y);
			}
			Clipped += DreamCity::Polygon::SignedArea(Plan);
			TestTrue(FString::Printf(TEXT("%s is a cut"), *Piece.Path), Piece.Path.Contains(TEXT("/cut[")));
		}
		TestEqual(TEXT("the pieces the sides cross are clipped"), Clips, 12);
		TestEqual(TEXT("to what of their cells the polygon holds"), Clipped, 60000.0, 1e-3);
	}

	// A rectangle is its own box: every cell a piece, nothing cut.
	const FDreamCityGrammarOutput Box = ExpandForTest(MakeRectLot(TEXT("Box"), FVector2D(0, 0), 0, 1000, 600, 900), Tiled, Kit);
	TestEqual(TEXT("a rectangle is all pieces"), Box.Instances.Num(), 60);
	TestEqual(TEXT("and nothing cut"), Box.Polygons.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVMOutlineTest, "DreamCity.Grammar.VM.APieceAtItsOwnSizeStandsOnlyWhereItsOutlineHoldsIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityVMOutlineTest::RunTest(const FString& Parameters)
{
	using ECategory = EDreamCityEdgeCategory;
	// Plant on a roof: 2 m rows across the footprint's box, 2 m spots along each, a marker and a 1 m unit in each spot.
	const TCHAR* Source = TEXT(R"DCG(grammar Plant
{
    Lot  -> split(Y) "[Row]*"
    Row(Size = 2m, Scalable)  -> split(X) "[Spot]*"
    Spot(Size = 2m, Scalable) -> Mark Unit
    Mark -> poly(Material = "spot")
    Unit -> mesh(Kit.Cap, Fit = Center)
}
)DCG");
	FDreamCityGrammarIR Plant;
	if (!CompileGrammar(*this, Source, TEXT("Plant"), Plant))
	{
		return false;
	}
	const FDreamCityKit Kit = TestKit();
	const auto UnitsOutside = [this](const FDreamCityGrammarOutput& Output, const TArray<FVector2D>& Outline)
	{
		int32 Outside = 0;
		for (const FDreamCityGrammarInstance& Unit : Output.Instances)
		{
			const FVector2D Min(Unit.Transform.GetTranslation());
			const FVector2D Max = Min + FVector2D(100, 100);
			const FVector2D Middle = (Min + Max) * 0.5;
			for (const FVector2D& Corner : { Min, Max, FVector2D(Min.X, Max.Y), FVector2D(Max.X, Min.Y) })
			{
				if (!DreamCity::Polygon::Contains(Outline, Corner + (Middle - Corner) * 1e-6))
				{
					AddInfo(FString::Printf(TEXT("%s stands past the outline at %s"), *Unit.Path, *Corner.ToString()));
					++Outside;
					break;
				}
			}
		}
		return Outside;
	};

	// A side leaning in at 45 degrees cuts the first spot of each row in half, through the middle of its unit: those
	// three units are left out, and every other spot keeps its own.
	const TArray<FVector2D> Steep = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 600), FVector2D(600, 600) };
	const FDreamCityGrammarOutput Leaning = ExpandForTest(MakeLot(TEXT("Steep"), Steep, { ECategory::Front, ECategory::Side, ECategory::Back, ECategory::Side }, 900), Plant, Kit);
	TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Leaning.Diagnostics), FString(TEXT("(no diagnostics)")));
	TestEqual(TEXT("rows of five, four and three spots"), Leaning.Polygons.Num(), 12);
	TestEqual(TEXT("a unit in every spot but the three the side cuts through"), Leaning.Instances.Num(), 9);
	TestEqual(TEXT("none stands past the side"), UnitsOutside(Leaning, Steep), 0);

	// A side leaning in a metre over the depth cuts the first spots too, but not as far as their units: all stay.
	const TArray<FVector2D> Gentle = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 600), FVector2D(100, 600) };
	const FDreamCityGrammarOutput Kept = ExpandForTest(MakeLot(TEXT("Gentle"), Gentle, { ECategory::Front, ECategory::Side, ECategory::Back, ECategory::Side }, 900), Plant, Kit);
	TestEqual(TEXT("a unit in every spot"), Kept.Instances.Num(), Kept.Polygons.Num());
	TestEqual(TEXT("none past the side"), UnitsOutside(Kept, Gentle), 0);

	// A rectangle is its own box: a unit in every spot.
	const FDreamCityGrammarOutput Box = ExpandForTest(MakeRectLot(TEXT("Box"), FVector2D(0, 0), 0, 1000, 600, 900), Plant, Kit);
	TestEqual(TEXT("a rectangle keeps them all"), Box.Instances.Num(), 15);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
