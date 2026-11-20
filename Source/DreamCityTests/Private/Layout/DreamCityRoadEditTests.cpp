// Copyright DreamMoon. All Rights Reserved.

// Roads a hand moved, kept in the .dct as how they differ from what the city lays (edits { ... }, DreamCityRoadEdits.h): a
// junction moved stands where it was put and every identity stays; a road bent runs through its points and is held, so the
// pipeline leaves it; a road taken out is gone; a street added is laid as one drawn by hand; an edit that would cross a road is
// left out and said; one whose road or junction is gone follows the one that stands where it stood, or is said; a junction on a
// road drawn by hand slides along it; the roads an Infill lays meet a junction moved where it now stands; a road bent leaves the
// roads round it as they met -- a grid beside it unturned, the junctions at it merged as they were -- so a junction moved there
// takes them all; edits read in any order give the same city, and none give the city as it was, to the bit.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityRoadEdits.h"
#include "Fixtures/DreamCityCacheFixture.h"
#include "Fixtures/DreamCityLayoutBytes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoadEditTests
{
	/** A main road along X and a cross road along Y, a grid of lanes in each quarter; the network's pipeline steps, the
	 *  district's fill and its edits written in. */
	constexpr TCHAR Town[] = TEXT(R"DCT(
city Edited(Seed = 4)
{
    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));
    network {
        Main  = line((-10m, 150m), (410m, 150m), Class = Avenue);
        Cross = line((200m, -10m), (200m, 310m), Class = Avenue);
        class Avenue  { Width = 12m; Sidewalk = 4m; }
        class Lane    { Width = 6m; Sidewalk = 2m; }
        class Passage { Width = 3m; Sidewalk = 0m; }
        pipeline { %s }
    }
    district All { %s }
%s
}
)DCT");

	const TCHAR* const Grid = TEXT("Fill = grid(Cell = (60m, 45m), Class = Lane);");

	/** Two polylines the same to a hundredth of a millimetre. */
	bool Same(const TArray<FVector2D>& A, const TArray<FVector2D>& B)
	{
		if (A.Num() != B.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < A.Num(); ++Index)
		{
			if (!A[Index].Equals(B[Index], 0.001))
			{
				return false;
			}
		}
		return true;
	}

	/** How near a point the network's roads but one come. */
	double ToOtherRoads(const FDreamCityNetwork& Network, const FDreamCityId& But, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			if (Edge.Parent == But || Network.ParentEdges[Edge.ParentIndex].Kind != EDreamCityRoadKind::Road)
			{
				continue;
			}
			for (int32 Index = 0; Index + 1 < Edge.Points.Num(); ++Index)
			{
				const FVector2D A(Edge.Points[Index]);
				const FVector2D AB = FVector2D(Edge.Points[Index + 1]) - A;
				const double T = AB.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
				Best = FMath::Min(Best, FVector2D::Distance(Point, A + AB * T));
			}
		}
		return Best;
	}

	bool Build(FAutomationTestBase& Test, const FString& Edits, FDreamCityLayout& Out, const TCHAR* District = Grid, const TCHAR* Pipeline = TEXT(""),
		FDreamCityDefinition* OutCity = nullptr)
	{
		const FString Text = FString::Printf(Town, Pipeline, District, *Edits);
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (Compiled.HasErrors())
		{
			return false;
		}
		if (OutCity)
		{
			*OutCity = Compiled.City;
		}
		Out = DreamCity::BuildCity(Compiled.City);
		return true;
	}

	FString Metres(const double Centimetres)
	{
		return FString::Printf(TEXT("%.4fm"), Centimetres / 100.0);
	}

	FString At(const FVector2D& Point)
	{
		return FString::Printf(TEXT("(%s, %s)"), *Metres(Point.X), *Metres(Point.Y));
	}

	/** Laid by a fill: a road of no source. */
	bool IsLaid(const FDreamCityNetwork& Network, const FDreamCitySubEdge& Edge)
	{
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Edge.ParentIndex];
		return !Parent.Source.IsValid() && Parent.Kind == EDreamCityRoadKind::Road;
	}

	/** The crossing of two of the grid's streets, four roads a fill laid, with the smallest identity; none of Except. */
	int32 Crossing(const FDreamCityNetwork& Network, const TArray<int32>& Except = {})
	{
		for (int32 Index = 0; Index < Network.Nodes.Num(); ++Index)
		{
			const FDreamCityNode& Node = Network.Nodes[Index];
			if (!Except.Contains(Index) && Node.Parents.Num() == 2 && Node.Links.Num() == 4
				&& !Node.Links.ContainsByPredicate([&Network](const FDreamCityNodeLink& Link) { return !IsLaid(Network, Network.SubEdges[Link.SubEdge]); }))
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	/** Every node, road and block of a layout. */
	TSet<FDreamCityId> IdentitiesOf(const FDreamCityLayout& Layout)
	{
		TSet<FDreamCityId> Out;
		for (const FDreamCityNode& Node : Layout.Network.Nodes)
		{
			Out.Add(Node.Id);
		}
		for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
		{
			Out.Add(Edge.Id);
		}
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			Out.Add(Block.Id);
		}
		return Out;
	}

	bool SameIdentities(const FDreamCityLayout& A, const FDreamCityLayout& B)
	{
		const TSet<FDreamCityId> First = IdentitiesOf(A);
		const TSet<FDreamCityId> Second = IdentitiesOf(B);
		return First.Num() == Second.Num() && First.Includes(Second);
	}

	int32 Said(const FDreamCityLayout& Layout, const TCHAR* Code)
	{
		int32 Count = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			Count += Diagnostic.Code == Code ? 1 : 0;
		}
		return Count;
	}

	/** Said nothing of its edits. */
	bool Quiet(FAutomationTestBase& Test, const FDreamCityLayout& Layout)
	{
		bool bQuiet = true;
		for (const FDreamCityDiagnostic& Diagnostic : Layout.Diagnostics)
		{
			if (Diagnostic.Code.StartsWith(TEXT("DCT521")))
			{
				Test.AddInfo(Diagnostic.ToString());
				bQuiet = false;
			}
		}
		return bQuiet;
	}

	double Length(const TArray<FVector2D>& Points)
	{
		double Sum = 0;
		for (int32 Index = 1; Index < Points.Num(); ++Index)
		{
			Sum += FVector2D::Distance(Points[Index - 1], Points[Index]);
		}
		return Sum;
	}

	/** How far along a polyline from its first point the point of it nearest Point lies, and the way it runs there. */
	double AlongTo(const TArray<FVector2D>& Points, const FVector2D& Point, FVector2D& OutWay)
	{
		double Best = TNumericLimits<double>::Max();
		double Walked = 0;
		double Along = 0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			const FVector2D AB = Points[Index + 1] - Points[Index];
			const double Span = AB.Size();
			const double T = Span > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - Points[Index], AB) / (Span * Span), 0.0, 1.0) : 0.0;
			const double Distance = FVector2D::Distance(Point, Points[Index] + AB * T);
			if (Distance < Best)
			{
				Best = Distance;
				Along = Walked + Span * T;
				OutWay = AB.GetSafeNormal();
			}
			Walked += Span;
		}
		return Along;
	}

	double ToRoad(const FDreamCityNetwork& Network, const FDreamCityId& Road, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			if (Edge.Parent != Road)
			{
				continue;
			}
			for (int32 Index = 0; Index + 1 < Edge.Points.Num(); ++Index)
			{
				const FVector2D A(Edge.Points[Index]);
				const FVector2D AB = FVector2D(Edge.Points[Index + 1]) - A;
				const double T = AB.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
				Best = FMath::Min(Best, FVector2D::Distance(Point, A + AB * T));
			}
		}
		return Best;
	}

	/** A long road of the grid's, laid with the blocks' own fill, and the middle of its longest stretch between two crossings of
	 *  the grid's streets: where it is bent in these tests, clear of every crossing, between two it is held at. */
	const FDreamCityKeptStreet* Straight(const FDreamCityLayout& Layout, FVector2D& OutMiddle, TArray<int32>* OutEnds = nullptr)
	{
		const auto IsCrossing = [&Layout](const int32 Node)
		{
			const FDreamCityNode& Each = Layout.Network.Nodes[Node];
			return Each.Links.Num() == 4 && !Each.Links.ContainsByPredicate([&Layout](const FDreamCityNodeLink& Link) { return !IsLaid(Layout.Network, Layout.Network.SubEdges[Link.SubEdge]); });
		};
		const FDreamCitySubEdge* Longest = nullptr;
		double Most = 0;
		for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
		{
			if (!IsLaid(Layout.Network, Edge) || Edge.StartNode == Edge.EndNode || !IsCrossing(Edge.StartNode) || !IsCrossing(Edge.EndNode))
			{
				continue;
			}
			double Span = 0;
			for (int32 Index = 1; Index < Edge.Points.Num(); ++Index)
			{
				Span += FVector2D::Distance(FVector2D(Edge.Points[Index - 1]), FVector2D(Edge.Points[Index]));
			}
			const FDreamCityKeptStreet* Street = Layout.Filled.FindByPredicate([&Edge](const FDreamCityKeptStreet& Each) { return Each.Id == Edge.Parent && Each.Pass == 0 && !Each.bClosed; });
			if (Street && Span > Most)
			{
				Most = Span;
				Longest = &Edge;
			}
		}
		if (!Longest)
		{
			return nullptr;
		}
		OutMiddle = (FVector2D(Longest->Points[0]) + FVector2D(Longest->Points.Last())) * 0.5;
		if (OutEnds)
		{
			*OutEnds = { Longest->StartNode, Longest->EndNode };
		}
		const FDreamCityId Road = Longest->Parent;
		return Layout.Filled.FindByPredicate([Road](const FDreamCityKeptStreet& Each) { return Each.Id == Road; });
	}

	/** road "id"(Near, Heading) { bend(Along, Left); } at a point of a road as laid. */
	FString BendAt(const FDreamCityId& Id, const FDreamCityKeptStreet& Street, const FVector2D& Point, const double Left, double* OutAlong = nullptr, FVector2D* OutWay = nullptr)
	{
		FVector2D Way;
		const double Along = AlongTo(Street.Points, Point, Way);
		if (OutAlong)
		{
			*OutAlong = Along;
		}
		if (OutWay)
		{
			*OutWay = Way;
		}
		return FString::Printf(TEXT("road \"%s\"(Near = %s, Heading = %.6fdeg) { bend(%s, %s); }"), *Id.ToString(), *At(Point),
			FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X)), *Metres(Along), *Metres(Left));
	}
}

using namespace DreamCityRoadEditTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditJunctionTest, "DreamCity.Layout.RoadEdits.AJunctionMovedStandsWhereItWasPutAndEveryIdentityStays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditJunctionTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before))
	{
		return false;
	}
	const int32 Node = Crossing(Before.Network);
	if (!TestTrue(TEXT("a crossing of two of the grid's streets"), Node != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityNode& Was = Before.Network.Nodes[Node];
	const FVector2D To = FVector2D(Was.Position) + FVector2D(400.0, -300.0);
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { junction(\"%s\", Near = %s, By = (4m, -3m)); }"), *Was.Id.ToString(), *At(FVector2D(Was.Position))), After))
	{
		return false;
	}
	const int32 Moved = After.Network.FindNode(Was.Id);
	if (!TestTrue(TEXT("the junction is made again"), Moved != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityNode& Now = After.Network.Nodes[Moved];
	TestTrue(FString::Printf(TEXT("it stands where the hand put it (%.2f cm off)"), FVector2D::Distance(FVector2D(Now.Position), To)), FVector2D(Now.Position).Equals(To, 1.0));
	bool bMet = true;
	bool bHeld = true;
	for (const FDreamCityNodeLink& Link : Now.Links)
	{
		const FDreamCitySubEdge& Edge = After.Network.SubEdges[Link.SubEdge];
		bMet &= FVector2D(Link.bLeaves ? Edge.Points[0] : Edge.Points.Last()).Equals(To, 1.0);
		bHeld &= After.Network.ParentEdges[Edge.ParentIndex].bHeld;
	}
	TestTrue(TEXT("every road there meets it there"), bMet);
	TestTrue(TEXT("and is held"), bHeld);
	TestTrue(TEXT("every node, road and block is made again, and none other"), SameIdentities(Before, After));
	TestTrue(TEXT("nothing said of the edit"), Quiet(*this, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditBendTest, "DreamCity.Layout.RoadEdits.ABentRoadRunsThroughItsPointsAndIsHeld",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditBendTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before))
	{
		return false;
	}
	FVector2D Middle;
	TArray<int32> Ends;
	const FDreamCityKeptStreet* Street = Straight(Before, Middle, &Ends);
	if (!TestNotNull(TEXT("a street of the grid"), Street))
	{
		return false;
	}
	const FDreamCityId Road = Street->Id;
	FVector2D Way;
	const FString Edit = BendAt(Road, *Street, Middle, 300.0, nullptr, &Way);
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { %s }"), *Edit), After))
	{
		return false;
	}
	const FVector2D Through = Middle + FVector2D(-Way.Y, Way.X) * 300.0;
	TestTrue(FString::Printf(TEXT("the road runs through the point it is bent to (%.2f cm off)"), ToRoad(After.Network, Road, Through)), ToRoad(After.Network, Road, Through) < 1.0);
	// Only between the junctions either side of the bend: they stand where they stood.
	for (const int32 End : Ends)
	{
		const FDreamCityNode& Was = Before.Network.Nodes[End];
		const int32 Now = After.Network.FindNode(Was.Id);
		TestTrue(FString::Printf(TEXT("junction %s, at an end of the stretch bent, stands where it stood"), *Was.Id.ToString()),
			Now != INDEX_NONE && FVector2D(After.Network.Nodes[Now].Position).Equals(FVector2D(Was.Position), 1.0));
	}
	const int32 Parent = After.Network.FindParentEdge(Road);
	TestTrue(TEXT("and is held"), Parent != INDEX_NONE && After.Network.ParentEdges[Parent].bHeld);
	TestTrue(TEXT("every node, road and block is made again, and none other"), SameIdentities(Before, After));
	TestTrue(TEXT("nothing said of the edit"), Quiet(*this, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditPinTest, "DreamCity.Layout.RoadEdits.ABendMovesTheRoadOnlyBetweenTheRoadsItMeetsEitherSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditPinTest::RunTest(const FString& Parameters)
{
	// A street of the grid has a point of its own at each street it crosses; a lane drawn across it meets it between two. Bent
	// between its crossing and the lane, it moves there alone: where the lane meets it stays.
	FDreamCityLayout Plain;
	if (!Build(*this, TEXT(""), Plain))
	{
		return false;
	}
	FVector2D Middle;
	TArray<int32> Ends;
	const FDreamCityKeptStreet* Street = Straight(Plain, Middle, &Ends);
	if (!TestNotNull(TEXT("a street of the grid"), Street))
	{
		return false;
	}
	const FDreamCityId Road = Street->Id;
	FVector2D Way;
	AlongTo(Street->Points, Middle, Way);
	const FVector2D Side(-Way.Y, Way.X);
	const FString Lane = FString::Printf(TEXT("street Across = line(%s, %s, Class = Lane);"), *At(Middle - Side * 2000.0), *At(Middle + Side * 2000.0));
	FDreamCityLayout Crossed;
	if (!Build(*this, FString::Printf(TEXT("edits { %s }"), *Lane), Crossed))
	{
		return false;
	}
	const FDreamCityId Across = DreamCity::Kept::DrawnId(DreamCity::Dct::InlineGuid(TEXT("edits/Across")));
	const int32 Meets = Crossed.Network.Nodes.IndexOfByPredicate([&Across, &Road](const FDreamCityNode& Each) { return Each.Parents.Contains(Across) && Each.Parents.Contains(Road); });
	if (!TestTrue(TEXT("the lane crosses the street"), Meets != INDEX_NONE))
	{
		return false;
	}
	// Bent halfway between the stretch's first end and the lane, 3 m aside.
	const FVector2D Quarter = (FVector2D(Plain.Network.Nodes[Ends[0]].Position) + Middle) * 0.5;
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { %s %s }"), *Lane, *BendAt(Road, *Street, Quarter, 300.0)), After))
	{
		return false;
	}
	const FDreamCityNode& Was = Crossed.Network.Nodes[Meets];
	const int32 Now = After.Network.FindNode(Was.Id);
	TestTrue(TEXT("where the lane meets it stands where it stood"), Now != INDEX_NONE && FVector2D(After.Network.Nodes[Now].Position).Equals(FVector2D(Was.Position), 1.0));
	TestTrue(TEXT("and the road runs through its bend"), ToRoad(After.Network, Road, Quarter + Side * 300.0) < 1.0);
	TestTrue(TEXT("nothing said of the edit"), Quiet(*this, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditRemoveTest, "DreamCity.Layout.RoadEdits.ARoadTakenOutIsGoneAndTheBlocksEitherSideAreOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditRemoveTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before))
	{
		return false;
	}
	FVector2D Middle;
	const FDreamCityKeptStreet* Street = Straight(Before, Middle);
	if (!TestNotNull(TEXT("a street of the grid"), Street))
	{
		return false;
	}
	const FDreamCityId Road = Street->Id;
	FVector2D Way;
	AlongTo(Street->Points, Middle, Way);
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { remove(\"%s\", Near = %s, Heading = %.6fdeg); }"), *Road.ToString(), *At(Middle), FMath::RadiansToDegrees(FMath::Atan2(Way.Y, Way.X))), After))
	{
		return false;
	}
	TestEqual(TEXT("the road is gone"), After.Network.FindParentEdge(Road), INDEX_NONE);
	TestTrue(FString::Printf(TEXT("the blocks either side of it are one (%d blocks, %d before)"), After.Blocks.Num(), Before.Blocks.Num()), After.Blocks.Num() < Before.Blocks.Num());
	TestFalse(TEXT("no lot faces it"), After.Lots.ContainsByPredicate([Road](const FDreamCityLot& Lot) { return Lot.FrontageEdge == Road; }));
	TestTrue(TEXT("nothing said of the edit"), Quiet(*this, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditStreetTest, "DreamCity.Layout.RoadEdits.AStreetAddedInTheTextIsLaidAsOneDrawnByHand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditStreetTest::RunTest(const FString& Parameters)
{
	// Across the north-east block, 7 m short of the cross road at its west end and of the boundary at its east.
	FDreamCityLayout After;
	FDreamCityDefinition City;
	if (!Build(*this, TEXT("edits { street BackLane = line((207m, 200m), (300m, 230m), (393m, 220m), Class = Lane); }"), After, Grid, TEXT(""), &City))
	{
		return false;
	}
	const FDreamCityId Id = DreamCity::Kept::DrawnId(DreamCity::Dct::InlineGuid(TEXT("edits/BackLane")));
	if (!TestEqual(TEXT("one small road added"), City.DrawnStreets.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("its identity from its name"), City.DrawnStreets[0].Id, Id);
	TestTrue(TEXT("laid as one drawn by hand, its ends meeting what they come near"), City.DrawnStreets[0].bDrawn && City.DrawnStreets[0].bMeetsNear && City.DrawnStreets[0].Pass == 0);
	double West = TNumericLimits<double>::Max();
	for (const FDreamCitySubEdge& Edge : After.Network.SubEdges)
	{
		if (Edge.Parent == Id)
		{
			for (const FVector& Point : Edge.Points)
			{
				West = FMath::Min(West, Point.X);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("a road of the city, its end met to the cross road (%.0f cm)"), West), FMath::Abs(West - 20000.0) < 100.0);
	int32 Facing = 0;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		Facing += Lot.FrontageEdge == Id ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("lots face it (%d)"), Facing), Facing > 2);
	TestTrue(TEXT("no fill keeps it"), !After.Filled.ContainsByPredicate([&Id](const FDreamCityKeptStreet& Each) { return Each.Id == Id; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditRefusedTest, "DreamCity.Layout.RoadEdits.AnEditThatWouldCrossARoadIsLeftOutAndSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditRefusedTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before))
	{
		return false;
	}
	const int32 Node = Crossing(Before.Network);
	FVector2D Middle;
	const FDreamCityKeptStreet* Street = Straight(Before, Middle);
	if (!TestTrue(TEXT("a crossing and a street of the grid"), Node != INDEX_NONE && Street != nullptr))
	{
		return false;
	}
	// The crossing moved past the next street, 45 m off; the street bent 100 m aside, over the next street, or out of its block.
	const FDreamCityNode& Was = Before.Network.Nodes[Node];
	const FDreamCityId Road = Street->Id;
	FVector2D Way;
	const FString Bent = BendAt(Road, *Street, Middle, 10000.0, nullptr, &Way);
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { junction(\"%s\", Near = %s, By = (2m, 60m)); %s }"), *Was.Id.ToString(), *At(FVector2D(Was.Position)), *Bent), After))
	{
		return false;
	}
	const int32 Kept = After.Network.FindNode(Was.Id);
	TestTrue(TEXT("the junction stands where the network fused it"), Kept != INDEX_NONE && FVector2D(After.Network.Nodes[Kept].Position).Equals(FVector2D(Was.Position), 1.0));
	TestTrue(TEXT("the street runs as its fill laid it"), ToRoad(After.Network, Road, Middle) < 1.0);
	const int32 Parent = After.Network.FindParentEdge(Road);
	TestTrue(TEXT("and is not held"), Parent != INDEX_NONE && !After.Network.ParentEdges[Parent].bHeld);
	TestEqual(TEXT("both said"), Said(After, TEXT("DCT5212")), 2);
	TestTrue(TEXT("every node, road and block as it was"), SameIdentities(Before, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditFollowTest, "DreamCity.Layout.RoadEdits.AnEditWhoseRoadIsGoneFollowsTheRoadWhereItStoodOrIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditFollowTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before))
	{
		return false;
	}
	FVector2D Middle;
	const FDreamCityKeptStreet* Street = Straight(Before, Middle);
	// A crossing off that street: moving it moves none of the street.
	TArray<int32> OnIt;
	for (int32 Index = 0; Street && Index < Before.Network.Nodes.Num(); ++Index)
	{
		if (Before.Network.Nodes[Index].Parents.Contains(Street->Id))
		{
			OnIt.Add(Index);
		}
	}
	const int32 Node = Crossing(Before.Network, OnIt);
	if (!TestTrue(TEXT("a crossing and a street of the grid"), Node != INDEX_NONE && Street != nullptr))
	{
		return false;
	}
	// Edits of identities the city does not make: two where its junction and its street stand, two far off.
	const FDreamCityId Gone(EDreamCityIdKind::Edge, 1);
	const FDreamCityId GoneNode(EDreamCityIdKind::Node, 1);
	const FDreamCityNode& Was = Before.Network.Nodes[Node];
	FVector2D Way;
	const FString Bent = BendAt(Gone, *Street, Middle, 300.0, nullptr, &Way);
	const FString Edits = FString::Printf(TEXT("edits { %s junction(\"%s\", Near = %s, By = (4m, -3m)); junction(\"DC:node:0000000000000002\", Near = (-500m, -500m), By = (1m, 0m)); remove(\"DC:edge:0000000000000002\", Near = (-500m, -500m), Heading = 0deg); }"),
		*Bent, *GoneNode.ToString(), *At(FVector2D(Was.Position)));
	FDreamCityLayout After;
	if (!Build(*this, Edits, After))
	{
		return false;
	}
	const FVector2D Through = Middle + FVector2D(-Way.Y, Way.X) * 300.0;
	TestTrue(TEXT("the bend follows the street where its own ran"), ToRoad(After.Network, Street->Id, Through) < 1.0);
	const int32 Moved = After.Network.FindNode(Was.Id);
	TestTrue(TEXT("the move follows the junction where its own stood"),
		Moved != INDEX_NONE && FVector2D(After.Network.Nodes[Moved].Position).Equals(FVector2D(Was.Position) + FVector2D(400.0, -300.0), 1.0));
	TestEqual(TEXT("each said where it follows"), Said(After, TEXT("DCT5211")), 2);
	TestEqual(TEXT("and the two far off said to meet nothing"), Said(After, TEXT("DCT5210")), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditSlideTest, "DreamCity.Layout.RoadEdits.AJunctionOnARoadDrawnByHandSlidesAlongIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditSlideTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before))
	{
		return false;
	}
	// Where streets of the grid meet the main road -- from either side, merged into one junction where they meet it near each
	// other -- away from the cross road and the boundary.
	const FDreamCityId Main = DreamCity::ParentEdgeId(DreamCity::SourceId(DreamCity::Dct::InlineGuid(TEXT("Main"))));
	int32 Node = INDEX_NONE;
	for (int32 Index = 0; Index < Before.Network.Nodes.Num() && Node == INDEX_NONE; ++Index)
	{
		const FDreamCityNode& Each = Before.Network.Nodes[Index];
		const bool bOnlyTheGridElse = !Each.Parents.ContainsByPredicate([&Before, &Main](const FDreamCityId& Parent)
		{
			const int32 Road = Before.Network.FindParentEdge(Parent);
			return Parent != Main && (Road == INDEX_NONE || Before.Network.ParentEdges[Road].Source.IsValid());
		});
		if (Each.Parents.Num() >= 2 && Each.Parents.Contains(Main) && bOnlyTheGridElse && FMath::Abs(Each.Position.X - 20000.0) > 3000.0 && Each.Position.X > 2000.0
			&& Each.Position.X < 38000.0)
		{
			Node = Index;
		}
	}
	if (!TestTrue(TEXT("a street of the grid on the main road"), Node != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityNode& Was = Before.Network.Nodes[Node];
	// Away from the junction on the main road nearest it, so it comes no nearer one it could be merged with.
	double Nearest = TNumericLimits<double>::Max();
	for (const FDreamCityNode& Other : Before.Network.Nodes)
	{
		if (Other.Id != Was.Id && Other.Parents.Contains(Main) && FMath::Abs(Other.Position.X - Was.Position.X) < FMath::Abs(Nearest))
		{
			Nearest = Other.Position.X - Was.Position.X;
		}
	}
	const double Slide = Nearest > 0 ? -500.0 : 500.0;
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { junction(\"%s\", Near = %s, By = (%s, 7m)); }"), *Was.Id.ToString(), *At(FVector2D(Was.Position)), *Metres(Slide)), After))
	{
		return false;
	}
	const int32 Moved = After.Network.FindNode(Was.Id);
	if (!TestTrue(TEXT("the junction is made again"), Moved != INDEX_NONE))
	{
		return false;
	}
	// The main road runs along X at 150 m: the junction slides 5 m along it, and stays on it.
	const FVector2D Now(After.Network.Nodes[Moved].Position);
	TestTrue(FString::Printf(TEXT("it slid along the road drawn by hand (%.1f, %.1f)"), Now.X, Now.Y),
		FMath::IsNearlyEqual(Now.X, Was.Position.X + Slide, 1.0) && FMath::IsNearlyEqual(Now.Y, 15000.0, 1.0));
	const int32 Parent = After.Network.FindParentEdge(Main);
	TestTrue(TEXT("the road drawn by hand runs as drawn, and is not held"), Parent != INDEX_NONE && !After.Network.ParentEdges[Parent].bHeld
		&& After.Network.ParentEdges[Parent].Points.Num() == 2);
	TestTrue(TEXT("nothing said of the edit"), Quiet(*this, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditHeldTest, "DreamCity.Layout.RoadEdits.AnEditedRoadIsHeldByThePipeline",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditHeldTest::RunTest(const FString& Parameters)
{
	// Only a spanning tree of the roads the fill laid stays: a road the tree leaves out, bent by a hand, stays as a road drawn
	// by hand would.
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before, Grid, TEXT("Spanning();")))
	{
		return false;
	}
	const FDreamCityKeptStreet* Left = Before.Filled.FindByPredicate([&Before](const FDreamCityKeptStreet& Each)
	{
		return Each.Pass == 0 && !Each.bClosed && Each.Points.Num() >= 2 && Length(Each.Points) > 4000.0 && Before.Network.FindParentEdge(Each.Id) == INDEX_NONE;
	});
	if (!TestNotNull(TEXT("a road the tree leaves out"), Left))
	{
		return false;
	}
	// Bent a metre a third of the way along it, clear of where it meets the streets either end.
	double Walked = 0;
	const double Third = Length(Left->Points) / 3.0;
	FVector2D Point = Left->Points[0];
	for (int32 Index = 1; Index < Left->Points.Num(); ++Index)
	{
		const double Span = FVector2D::Distance(Left->Points[Index - 1], Left->Points[Index]);
		if (Walked + Span >= Third)
		{
			Point = FMath::Lerp(Left->Points[Index - 1], Left->Points[Index], (Third - Walked) / Span);
			break;
		}
		Walked += Span;
	}
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { %s }"), *BendAt(Left->Id, *Left, Point, 100.0)), After, Grid, TEXT("Spanning();")))
	{
		return false;
	}
	const int32 Parent = After.Network.FindParentEdge(Left->Id);
	TestTrue(TEXT("the road bent stays, held"), Parent != INDEX_NONE && After.Network.ParentEdges[Parent].bHeld);
	TestTrue(TEXT("nothing said of the edit"), Quiet(*this, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditInfillTest, "DreamCity.Layout.RoadEdits.TheRoadsAnInfillLaysMeetAJunctionMovedWhereItNowStands",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditInfillTest::RunTest(const FString& Parameters)
{
	// Large cells, and passages through the blocks they close: a crossing of the cells' streets moved 6 m, the passages laid in
	// the blocks round it as moved.
	const TCHAR* const WithInfill = TEXT("Fill = grid(Cell = (90m, 70m), Class = Lane); Infill = grid(Cell = (30m, 400m), Class = Passage);");
	FDreamCityLayout Before;
	if (!Build(*this, TEXT(""), Before, WithInfill))
	{
		return false;
	}
	int32 Node = INDEX_NONE;
	for (int32 Index = 0; Index < Before.Network.Nodes.Num() && Node == INDEX_NONE; ++Index)
	{
		const FDreamCityNode& Each = Before.Network.Nodes[Index];
		const bool bOfTheFill = Each.Parents.Num() == 2 && !Each.Parents.ContainsByPredicate([&Before](const FDreamCityId& Parent)
		{
			const FDreamCityKeptStreet* Street = Before.Filled.FindByPredicate([&Parent](const FDreamCityKeptStreet& Kept) { return Kept.Id == Parent; });
			return !Street || Street->Pass != 0;
		});
		Node = bOfTheFill && Each.Links.Num() == 4 ? Index : INDEX_NONE;
	}
	if (!TestTrue(TEXT("a crossing of the cells' streets"), Node != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityNode& Was = Before.Network.Nodes[Node];
	FDreamCityLayout After;
	if (!Build(*this, FString::Printf(TEXT("edits { junction(\"%s\", Near = %s, By = (6m, 0m)); }"), *Was.Id.ToString(), *At(FVector2D(Was.Position))), After, WithInfill))
	{
		return false;
	}
	const int32 Moved = After.Network.FindNode(Was.Id);
	TestTrue(TEXT("the junction stands where the hand put it"), Moved != INDEX_NONE && FVector2D(After.Network.Nodes[Moved].Position).Equals(FVector2D(Was.Position) + FVector2D(600.0, 0.0), 1.0));
	// Every end of a passage within 40 m of the junction meets a road of the city where it ends: none is left short of, or
	// past, a road that moved with it.
	const FVector2D Now(Was.Position + FVector(600.0, 0.0, 0.0));
	const auto Loose = [&Now](const FDreamCityLayout& Layout, int32& OutEnds)
	{
		int32 Count = 0;
		OutEnds = 0;
		for (const FDreamCityKeptStreet& Passage : Layout.Filled)
		{
			if (Passage.Pass != 2 || Passage.Points.Num() < 2 || Passage.bClosed || Layout.Network.FindParentEdge(Passage.Id) == INDEX_NONE)
			{
				continue;
			}
			for (const FVector2D& End : { Passage.Points[0], Passage.Points.Last() })
			{
				if (FVector2D::Distance(End, Now) < 4000.0)
				{
					++OutEnds;
					Count += ToOtherRoads(Layout.Network, Passage.Id, End) > 60.0 ? 1 : 0;
				}
			}
		}
		return Count;
	};
	int32 Ends = 0;
	const int32 Left = Loose(After, Ends);
	TestTrue(FString::Printf(TEXT("passages end near it (%d ends)"), Ends), Ends > 2);
	TestEqual(TEXT("every end of a passage near it on a road of the city"), Left, 0);
	TestTrue(TEXT("nothing said of the edit"), Quiet(*this, After));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditSameTest, "DreamCity.Layout.RoadEdits.EditsInAnyOrderGiveOneCityAndNoneTheCityAsItWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditSameTest::RunTest(const FString& Parameters)
{
	FDreamCityLayout Plain;
	FDreamCityLayout Empty;
	if (!Build(*this, TEXT(""), Plain) || !Build(*this, TEXT("edits { Near = 10m; Turn = 30deg; }"), Empty))
	{
		return false;
	}
	TestTrue(TEXT("no edits: the city as it was, to the bit"), DreamCityTests::LayoutHash(Empty) == DreamCityTests::LayoutHash(Plain));

	const int32 Node = Crossing(Plain.Network);
	FVector2D Middle;
	const FDreamCityKeptStreet* Street = Straight(Plain, Middle);
	if (!TestTrue(TEXT("a crossing and a street of the grid"), Node != INDEX_NONE && Street != nullptr))
	{
		return false;
	}
	const FDreamCityNode& Was = Plain.Network.Nodes[Node];
	const FString Junction = FString::Printf(TEXT("junction(\"%s\", Near = %s, By = (4m, -3m));"), *Was.Id.ToString(), *At(FVector2D(Was.Position)));
	const FString Bent = BendAt(Street->Id, *Street, Middle, 300.0);
	FDreamCityLayout One;
	FDreamCityLayout Other;
	if (!Build(*this, FString::Printf(TEXT("edits { %s %s }"), *Junction, *Bent), One) || !Build(*this, FString::Printf(TEXT("edits { %s %s }"), *Bent, *Junction), Other))
	{
		return false;
	}
	TestTrue(TEXT("in either order, one city to the bit"), DreamCityTests::LayoutHash(One) == DreamCityTests::LayoutHash(Other));
	TestTrue(TEXT("and not the city as it was"), DreamCityTests::LayoutHash(One) != DreamCityTests::LayoutHash(Plain));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditBendShapeTest, "DreamCity.Layout.RoadEdits.ABendMovesAPointOfTheRoadsOwnOrAddsOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditBendShapeTest::RunTest(const FString& Parameters)
{
	using DreamCity::RoadEdits::Bend;
	// An L: 30 m east, then 20 m north.
	const TArray<FVector2D> Road = { FVector2D(0, 0), FVector2D(3000, 0), FVector2D(3000, 2000) };
	TArray<FVector2D> Out;
	FString Why;
	TestTrue(TEXT("bent 10 m along it, 2 m to its left: a point added there"), Bend(Road, false, { { 1000.0, 200.0 } }, Out, Why)
		&& Same(Out, { FVector2D(0, 0), FVector2D(1000, 200), FVector2D(3000, 0), FVector2D(3000, 2000) }));
	TestTrue(TEXT("bent 40 m along it, 1 m to its right: past the corner, on the stretch north"), Bend(Road, false, { { 4000.0, -100.0 } }, Out, Why)
		&& Same(Out, { FVector2D(0, 0), FVector2D(3000, 0), FVector2D(3100, 1000), FVector2D(3000, 2000) }));
	// At its corner, out along the corner's middle.
	const double Diagonal = 300.0 / FMath::Sqrt(2.0);
	TestTrue(TEXT("bent at its corner: its own point moved, square to the turn"), Bend(Road, false, { { 3000.0, 300.0 } }, Out, Why) && Out.Num() == 3
		&& Out[1].Equals(FVector2D(3000.0 - Diagonal, Diagonal), 0.001));
	TestFalse(TEXT("not within a metre of an end"), Bend(Road, false, { { 50.0, 100.0 } }, Out, Why));
	TestFalse(TEXT("nor past it"), Bend(Road, false, { { 6000.0, 100.0 } }, Out, Why));
	TestFalse(TEXT("nor twice at one place"), Bend(Road, false, { { 1000.0, 100.0 }, { 1000.5, 200.0 } }, Out, Why));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditDctTest, "DreamCity.City.Dct.EditsSayWhatAHandMovedOfTheRoads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditDctTest::RunTest(const FString& Parameters)
{
	const auto Compile = [](const TCHAR* Edits)
	{
		return DreamCity::Dct::Compile(FString::Printf(Town, TEXT(""), Grid, Edits));
	};
	const auto Count = [](const FDreamCityDctResult& Result, const TCHAR* Code)
	{
		return Result.Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; }).Num();
	};
	const FDreamCityDctResult Read = Compile(TEXT(R"(edits {
        Near = 12m;
        Turn = 30deg;
        junction("DC:node:00000000000000a2", Near = (12m, 34m), By = (4m, -1.5m));
        road "DC:edge:00000000000000b1"(Near = (12m, 70m), Heading = 90deg, Fill = Infill) { bend(51.5m, -2m); bend(28m, 3.5m); }
        remove("DC:edge:00000000000000b0", Near = (60m, 120m), Heading = 0deg, Fill = Patch);
        junction("DC:node:00000000000000a1", Near = (1m, 2m), By = (0m, 1m));
        street BackLane = line((40m, 20m), (61m, 26m), Class = Lane, Infill = true);
    })"));
	if (!TestFalse(TEXT("it compiles"), Read.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Diagnostic : Read.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		return false;
	}
	const FDreamCityRoadEdits& Edits = Read.City.RoadEdits;
	TestEqual(TEXT("how near"), Edits.FollowNear, 1200.0);
	TestEqual(TEXT("how nearly"), Edits.FollowTurn, FMath::DegreesToRadians(30.0), 1e-9);
	TestTrue(TEXT("two junctions moved, by identity"), Edits.Junctions.Num() == 2 && Edits.Junctions[0].Node == FDreamCityId(EDreamCityIdKind::Node, 0xa1)
		&& Edits.Junctions[1].Node == FDreamCityId(EDreamCityIdKind::Node, 0xa2));
	TestTrue(TEXT("each where it stood and how far"), Edits.Junctions.Num() == 2 && Edits.Junctions[1].Near.Equals(FVector2D(1200, 3400)) && Edits.Junctions[1].By.Equals(FVector2D(400, -150)));
	TestTrue(TEXT("two roads, by identity"), Edits.Roads.Num() == 2 && Edits.Roads[0].Road == FDreamCityId(EDreamCityIdKind::Edge, 0xb0) && Edits.Roads[1].Road == FDreamCityId(EDreamCityIdKind::Edge, 0xb1));
	if (Edits.Roads.Num() == 2)
	{
		const FDreamCityRoadEdit& Removed = Edits.Roads[0];
		const FDreamCityRoadEdit& Bent = Edits.Roads[1];
		TestTrue(TEXT("one taken out, a patch's"), Removed.bRemove && Removed.Pass == 1 && Removed.Bends.IsEmpty() && Removed.Near.Equals(FVector2D(6000, 12000)));
		TestTrue(TEXT("one bent, an Infill's, its bends in order along it"), !Bent.bRemove && Bent.Pass == 2 && Bent.Bends.Num() == 2
			&& FMath::IsNearlyEqual(Bent.Bends[0].Along, 2800.0) && FMath::IsNearlyEqual(Bent.Bends[0].Left, 350.0)
			&& FMath::IsNearlyEqual(Bent.Bends[1].Along, 5150.0) && FMath::IsNearlyEqual(Bent.Bends[1].Left, -200.0)
			&& FMath::IsNearlyEqual(Bent.Heading, UE_DOUBLE_HALF_PI, 1e-9));
		TestTrue(TEXT("each where it is written"), Bent.Position.Line > 0 && Removed.Position.Line > 0);
	}
	TestTrue(TEXT("a street added, an Infill's"), Read.City.DrawnStreets.Num() == 1 && Read.City.DrawnStreets[0].Pass == 2 && Read.City.DrawnStreets[0].Points.Num() == 2);

	// What it cannot say.
	TestEqual(TEXT("one thing edited twice: the first kept, said"), Count(Compile(TEXT("edits { junction(\"DC:node:0000000000000001\", Near = (0m, 0m), By = (1m, 0m)); junction(\"DC:node:0000000000000001\", Near = (0m, 0m), By = (2m, 0m)); }")),
		DreamCity::DctCodes::EditTwice), 1);
	TestTrue(TEXT("a junction named by a road's identity"), Compile(TEXT("edits { junction(\"DC:edge:0000000000000001\", Near = (0m, 0m), By = (1m, 0m)); }")).HasErrors());
	TestTrue(TEXT("an identity that is none"), Compile(TEXT("edits { remove(\"High\", Near = (0m, 0m), Heading = 0deg); }")).HasErrors());
	TestTrue(TEXT("a road edit that says not where its road ran"), Compile(TEXT("edits { remove(\"DC:edge:0000000000000001\"); }")).HasErrors());
	TestTrue(TEXT("bent twice at one place"), Compile(TEXT("edits { road \"DC:edge:0000000000000001\"(Near = (0m, 0m), Heading = 0deg) { bend(10m, 1m); bend(10m, 2m); } }")).HasErrors());
	TestTrue(TEXT("a street of no class the city declares"), Compile(TEXT("edits { street A = line((0m, 0m), (10m, 0m), Class = Nope); }")).HasErrors());
	TestTrue(TEXT("no other edit"), Compile(TEXT("edits { move(\"DC:node:0000000000000001\"); }")).HasErrors());
	TestTrue(TEXT("one edits block"), Compile(TEXT("edits { } edits { }")).HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadEditNeighboursTest, "DreamCity.Layout.RoadEdits.ARoadBentLeavesTheRoadsAtItsJunctionAsTheyMetAndOneMovedThereTakesThemAll",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadEditNeighboursTest::RunTest(const FString& Parameters)
{
	// The library's island, as the editor was tried on it: a Collector a patchwork laid between two of its patches meets two
	// others at a Y, and a patch's Local leaves it -- the Y the city makes is merged there of the patchwork's and the corner
	// 16.8 m down its edge where the Local began (DC:node:2e20217a5fd7f481). The Collector bent 7.8 m off its middle: the
	// patch's grid beside it runs as it ran, square to the roads it met, not to the first stretch of the bend; the Y is merged
	// as before and the Local still leaves it, not left out for leaving the Y as the bent road's first stretch comes into it.
	// The Y moved too: it stands where it was put, all three roads at it, and nothing is said of either edit.
	using namespace DreamCityTests;
	const TCHAR* const Island = TEXT("@dreamcity/cities/Island");
	const FString Tail = TEXT("Setback   = 10m;\r\n    }\r\n}");
	const FString Moved = TEXT("        junction(\"DC:node:2e20217a5fd7f481\", Near = (-151.45m, 177.1m), By = (6.58m, -7.57m));\r\n");
	const FString Bend = TEXT("        road \"DC:edge:a755751d45a5547f\"(Near = (-118.29m, 183.64m), Heading = 11.14deg) { bend(39.32m, 7.84m); }\r\n");
	const auto Laid = [this, Island, &Tail](const FString& Edits)
	{
		const FDreamCityCompiledCity City = Edits.IsEmpty() ? CompileLibrary(*this, Island)
			: CompileLibrary(*this, Island, Tail, TEXT("Setback   = 10m;\r\n    }\r\n    edits {\r\n") + Edits + TEXT("    }\r\n}"));
		TestFalse(TEXT("the island compiles"), City.HasErrors());
		return DreamCity::BuildCity(City.Definition);
	};
	const FDreamCityLayout Plain = Laid(FString());
	const FDreamCityLayout Bent = Laid(Bend);
	const FDreamCityLayout Both = Laid(Moved + Bend);

	FDreamCityId Y;
	FDreamCityId Collector;
	FDreamCityId Local;
	FDreamCityId Other;
	FDreamCityId::Parse(TEXT("DC:node:2e20217a5fd7f481"), Y);
	FDreamCityId::Parse(TEXT("DC:edge:a755751d45a5547f"), Collector);
	FDreamCityId::Parse(TEXT("DC:edge:eb4cdb420cdc7bde"), Local);
	FDreamCityId::Parse(TEXT("DC:edge:e25e6b2b615bf7db"), Other);
	// The roads at the Y, by their parent edges.
	const auto RoadsAtY = [&Y](const FDreamCityLayout& Layout)
	{
		TArray<FDreamCityId> Roads;
		const int32 Node = Layout.Network.FindNode(Y);
		for (int32 Link = 0; Node != INDEX_NONE && Link < Layout.Network.Nodes[Node].Links.Num(); ++Link)
		{
			Roads.AddUnique(Layout.Network.SubEdges[Layout.Network.Nodes[Node].Links[Link].SubEdge].Parent);
		}
		Roads.Sort();
		return Roads;
	};
	TArray<FDreamCityId> Three = { Collector, Local, Other };
	Three.Sort();
	// What the patches laid, by identity: a grid turned numbers its streets anew.
	const auto Patched = [](const FDreamCityLayout& Layout)
	{
		TArray<FDreamCityId> Roads;
		for (const FDreamCityKeptStreet& Street : Layout.Filled)
		{
			if (Street.Pass == 1)
			{
				Roads.AddUnique(Street.Id);
			}
		}
		Roads.Sort();
		return Roads;
	};
	if (!TestTrue(TEXT("the island makes the Y, the Collector, the other and the Local at it"), RoadsAtY(Plain) == Three))
	{
		return false;
	}

	// Bent alone.
	TestTrue(TEXT("bent: the patches lay the streets they laid"), Patched(Bent) == Patched(Plain));
	TestTrue(TEXT("bent: the Y made as before, the Local still at it"), RoadsAtY(Bent) == Three);
	TestTrue(TEXT("bent: nothing said of the edit"), Quiet(*this, Bent));

	// Bent, and the Y moved.
	const int32 Node = Both.Network.FindNode(Y);
	TestTrue(TEXT("both: the Y stands where it was put"), Node != INDEX_NONE && FVector2D(Both.Network.Nodes[Node].Position).Equals(FVector2D(-14487.0, 16953.0), 1.0));
	TestTrue(TEXT("both: the Collector, the other and the Local at it"), RoadsAtY(Both) == Three);
	TestTrue(TEXT("both: the patches lay the streets they laid"), Patched(Both) == Patched(Plain));
	TestTrue(TEXT("both: nothing said of either edit"), Quiet(*this, Both));
	return true;
}

#endif
