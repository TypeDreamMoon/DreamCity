// Copyright DreamMoon. All Rights Reserved.

// The graphs agents move along: every lane and every movement through a junction is a track, joined the way traffic runs and
// unbroken from one to the next; the lane nearest a point is the one a car there is on, the right way; a route follows the
// lanes the way they run, around a one-way street, and finds nothing where nothing leads; the walkways are one graph to walk
// across; a crossing knows the junction it is at, the road it crosses, and the tracks over it -- that road's lanes past their
// stop lines, and movements through its junction -- and nothing else; a way over a road away from its crossings joins its two
// sidewalks straight over its lanes, away from their ends, and is on no route and nearest nothing, and none goes through a
// guard rail the city marks; and a city's graphs are made once for its revision and again for the next.

#include "Algo/IsSorted.h"
#include "DreamCityAgents.h"
#include "DreamCityCity.h"
#include "DreamCityCrossings.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAgentGraphTests
{
	FDreamCityLayout Lay(FAutomationTestBase& Test)
	{
		return DreamCityTests::LayAgentGrid(Test);
	}

	/** The way a track runs at a distance along it, on the ground. */
	FVector2D Heading(const FDreamCityLaneGraph& Graph, const int32 Track, const double Distance)
	{
		FVector Direction;
		Graph.PointAt(Track, Distance, &Direction);
		return FVector2D(Direction).GetSafeNormal();
	}

	/** The lane nearest a point, running within 30 degrees of Towards; INDEX_NONE when it runs otherwise. */
	int32 LaneAt(const FDreamCityLaneGraph& Graph, const FVector2D& Metres, const FVector2D& Towards)
	{
		const FDreamCityTrackPoint Found = Graph.FindNearest(FVector(Metres * 100.0, 0.0), 1000.0);
		if (!Found.IsValid() || FVector2D::DotProduct(Heading(Graph, Found.Track, Found.Distance), Towards) < FMath::Cos(FMath::DegreesToRadians(30.0)))
		{
			return INDEX_NONE;
		}
		return Found.Track;
	}
}

using namespace DreamCityAgentGraphTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphTracksTest, "DreamCity.Agents.Graph.EveryLaneAndMovementIsATrackJoinedAsTrafficRuns",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphTracksTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityTraffic& Traffic = Layout.Traffic;
	const FDreamCityLaneGraph Graph(Traffic);
	if (!TestEqual(TEXT("a track for every lane and every movement"), Graph.GetTracks().Num(), Traffic.Lanes.Num() + Traffic.Movements.Num())
		|| !TestTrue(TEXT("and there is traffic to move"), Traffic.Movements.Num() > 0))
	{
		return true;
	}

	bool bLanesFirst = true;
	bool bJoined = true;
	bool bBack = true;
	bool bUnbroken = true;
	bool bMeasured = true;
	for (int32 Track = 0; Track < Graph.GetTracks().Num(); ++Track)
	{
		const FDreamCityTrack& Here = Graph.GetTrack(Track);
		bLanesFirst &= Track < Traffic.Lanes.Num() ? Here.Lane == Track : Here.Movement == Track - Traffic.Lanes.Num();
		// A lane goes on to its movements, a movement to the lane it joins; and each is where it came from.
		TArray<int32> Expected;
		if (Here.IsLane())
		{
			const FDreamCityLane& Lane = Traffic.Lanes[Here.Lane];
			for (int32 Movement = Lane.FirstMovement; Movement < Lane.FirstMovement + Lane.NumMovements; ++Movement)
			{
				Expected.Add(Graph.TrackOfMovement(Movement));
			}
		}
		else
		{
			Expected.Add(Traffic.Movements[Here.Movement].To);
		}
		bJoined &= TArray<int32>(Graph.NextOf(Track)) == Expected;
		for (const int32 Onward : Graph.NextOf(Track))
		{
			bBack &= Graph.PreviousOf(Onward).Contains(Track);
			// Where one ends the next begins.
			bUnbroken &= FVector::Dist(Here.Points.Last(), Graph.GetTrack(Onward).Points[0]) < 1.0;
		}
		bool bRising = Here.Distances.Num() == Here.Points.Num() && Here.Distances[0] == 0.0;
		for (int32 Index = 1; Index < Here.Distances.Num(); ++Index)
		{
			bRising &= Here.Distances[Index] >= Here.Distances[Index - 1];
		}
		bMeasured &= bRising && FMath::IsNearlyEqual(Here.Length, Here.Distances.Last())
			&& Graph.PointAt(Track, 0.0).Equals(Here.Points[0], 0.01) && Graph.PointAt(Track, Here.Length).Equals(Here.Points.Last(), 0.01)
			&& Graph.PointAt(Track, -100.0).Equals(Here.Points[0], 0.01) && Graph.PointAt(Track, Here.Length + 100.0).Equals(Here.Points.Last(), 0.01);
	}
	TestTrue(TEXT("the lanes are the first tracks, in order, the movements after them"), bLanesFirst);
	TestTrue(TEXT("a lane goes on to its movements and a movement to the lane it joins"), bJoined);
	TestTrue(TEXT("and each knows where it was come to from"), bBack);
	TestTrue(TEXT("where one track ends the next begins"), bUnbroken);
	TestTrue(TEXT("each is measured along, and a point along it is held to its ends"), bMeasured);

	// A lane stops before the junction it reaches, where its road has a stop line; one through the boundary leaves the city.
	bool bStops = false;
	bool bLeaves = false;
	for (const FDreamCityTrack& Track : Graph.GetTracks())
	{
		bStops |= Track.IsLane() && Track.StopAt > 0.0 && Track.StopAt < Track.Length;
		bLeaves |= Track.bLeaves && Graph.NextOf(int32(&Track - Graph.GetTracks().GetData())).IsEmpty();
	}
	TestTrue(TEXT("lanes stop short of their junctions"), bStops);
	TestTrue(TEXT("and lanes through the boundary leave, going on nowhere"), bLeaves);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphNearestTest, "DreamCity.Agents.Graph.TheNearestLaneIsTheOneACarThereIsOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphNearestTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityLaneGraph Graph(Layout.Traffic);

	// Traffic keeps right: on the south street, drawn eastwards, the eastbound lane is on the right of the way it is drawn,
	// +Y in the engine's world, and the westbound one on the left.
	TestTrue(TEXT("a car just right of the south street's middle is on its eastbound lane"), LaneAt(Graph, FVector2D(0.0, -58.0), FVector2D(1.0, 0.0)) != INDEX_NONE);
	TestTrue(TEXT("one just left of it on its westbound lane"), LaneAt(Graph, FVector2D(0.0, -62.0), FVector2D(-1.0, 0.0)) != INDEX_NONE);

	const FDreamCityTrackPoint Far = Graph.FindNearest(FVector(0.0, 0.0, 0.0), 500.0);
	TestFalse(TEXT("nothing is found further away than asked"), Far.IsValid());

	const FDreamCityTrackPoint Any = Graph.FindNearest(FVector(-10000.0, -6000.0, 0.0), 2000.0, false);
	const FDreamCityTrackPoint Lane = Graph.FindNearest(FVector(-10000.0, -6000.0, 0.0), 2000.0);
	TestTrue(TEXT("in a junction the nearest track may be a movement through it"), Any.IsValid() && !Graph.GetTrack(Any.Track).IsLane());
	TestTrue(TEXT("unless only lanes are asked for"), Lane.IsValid() && Graph.GetTrack(Lane.Track).IsLane() && Lane.Gap >= Any.Gap);

	const TArray<int32> Near = Graph.TracksNear(FVector(-10000.0, -6000.0, 0.0), 1000.0);
	bool bMovements = false;
	for (const int32 Track : Near)
	{
		bMovements |= !Graph.GetTrack(Track).IsLane() && Graph.GetTrack(Track).Node != INDEX_NONE;
	}
	TestTrue(TEXT("the tracks near a junction include the movements through it"), bMovements);
	TestTrue(TEXT("in order"), Algo::IsSorted(Near));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphRouteTest, "DreamCity.Agents.Graph.ARouteFollowsTheLanesTheWayTheyRun",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphRouteTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityLaneGraph Graph(Layout.Traffic);

	// From the south street westbound, between the two north-south streets, to the one-way street eastbound between them.
	const int32 From = LaneAt(Graph, FVector2D(0.0, -62.0), FVector2D(-1.0, 0.0));
	const int32 To = LaneAt(Graph, FVector2D(0.0, 60.0), FVector2D(1.0, 0.0));
	if (!TestTrue(TEXT("both lanes are found"), From != INDEX_NONE && To != INDEX_NONE))
	{
		return true;
	}
	const TArray<int32> Route = Graph.FindRoute(From, To);
	if (!TestTrue(TEXT("a route is found"), Route.Num() >= 3))
	{
		return true;
	}
	TestEqual(TEXT("it starts on the lane it is asked from"), Route[0], From);
	TestEqual(TEXT("and ends on the lane it is asked to"), Route.Last(), To);
	bool bFollows = true;
	bool bAlternates = true;
	for (int32 Index = 1; Index < Route.Num(); ++Index)
	{
		bFollows &= Graph.NextOf(Route[Index - 1]).Contains(Route[Index]);
		bAlternates &= Graph.GetTrack(Route[Index - 1]).IsLane() != Graph.GetTrack(Route[Index]).IsLane();
	}
	TestTrue(TEXT("each track goes on to the next"), bFollows);
	TestTrue(TEXT("lane, way through a junction, lane"), bAlternates);
	// Westbound, then up the west street towards +Y, then onto the one-way street eastbound. In the engine's world +Y is on
	// the right of +X, so heading west +Y is on the left, and heading +Y east is: two turns, both to the left.
	int32 Turns = 0;
	int32 Lefts = 0;
	for (const int32 Track : Route)
	{
		const FDreamCityTrack& Here = Graph.GetTrack(Track);
		Turns += !Here.IsLane() && Here.Turn != EDreamCityTurn::Straight ? 1 : 0;
		Lefts += !Here.IsLane() && Here.Turn == EDreamCityTurn::Left ? 1 : 0;
	}
	TestTrue(TEXT("the shortest way turns twice, both times to the left"), Turns == 2 && Lefts == 2);
	TestEqual(TEXT("and is found the same every time"), Graph.FindRoute(From, To), Route);

	// The one-way street runs east: from its eastbound lane there is no going back west along it, and a lane that comes in
	// across the boundary is reached from nowhere.
	const int32 Entering = LaneAt(Graph, FVector2D(-180.0, 60.0), FVector2D(1.0, 0.0));
	TestTrue(TEXT("the one-way street's lane in from the boundary is found"), Entering != INDEX_NONE && Graph.GetTrack(Entering).bEnters);
	TestTrue(TEXT("and nothing leads to it"), Entering != INDEX_NONE && Graph.FindRoute(From, Entering).IsEmpty());
	TestEqual(TEXT("a route from a track to itself is that track"), Graph.FindRoute(From, From), TArray<int32>{ From });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphWalkTest, "DreamCity.Agents.Graph.TheWalkwaysAreOneGraphToWalkAcross",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphWalkTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityWalkGraph Graph(Layout.Traffic);
	if (!TestTrue(TEXT("there are walk nodes"), Graph.GetNodes().Num() > 2))
	{
		return true;
	}
	TestEqual(TEXT("an edge for every walkway, then the ways over the roads away from their crossings"), Graph.GetEdges().Num(),
		Layout.Traffic.Walkways.Num() + Graph.GetJaywalks().Num());
	TestEqual(TEXT("the walkways are all of one piece"), Graph.NumPieces(), 1);

	// From the walk node furthest south-west to the one furthest north-east.
	int32 From = 0;
	int32 To = 0;
	for (int32 Node = 1; Node < Graph.GetNodes().Num(); ++Node)
	{
		const FVector& Here = Graph.GetNodes()[Node];
		From = Here.X + Here.Y < Graph.GetNodes()[From].X + Graph.GetNodes()[From].Y ? Node : From;
		To = Here.X + Here.Y > Graph.GetNodes()[To].X + Graph.GetNodes()[To].Y ? Node : To;
	}
	const TArray<int32> Route = Graph.FindRoute(From, To);
	if (!TestTrue(TEXT("one corner can be walked to from the other"), !Route.IsEmpty()))
	{
		return true;
	}
	int32 At = From;
	bool bChained = true;
	bool bCrosses = false;
	for (const int32 Edge : Route)
	{
		bChained &= Graph.GetEdges()[Edge].Start == At || Graph.GetEdges()[Edge].End == At;
		bCrosses |= Graph.GetEdges()[Edge].Kind == EDreamCityWalkwayKind::Crossing;
		At = Graph.OtherEnd(Edge, At);
	}
	TestTrue(TEXT("each walkway starts where the last ended"), bChained && At == To);
	TestTrue(TEXT("and the way crosses a road"), bCrosses);

	const FDreamCityWalkPoint Found = Graph.FindNearest(Graph.GetNodes()[From] + FVector(30.0, 30.0, 0.0), 500.0);
	TestTrue(TEXT("the nearest walkway to a point by a walk node meets it"), Found.IsValid()
		&& (Graph.GetEdges()[Found.Edge].Start == From || Graph.GetEdges()[Found.Edge].End == From || Found.Gap < 100.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphCrossingsTest, "DreamCity.Agents.Graph.ACrossingKnowsItsJunctionItsRoadAndTheTrafficOverIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphCrossingsTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityLaneGraph Lanes(Layout.Traffic);
	const FDreamCityWalkGraph Walks(Layout.Traffic);
	const FDreamCityCrossings Crossings(Layout.Traffic, Lanes, Walks);

	int32 Expected = 0;
	for (int32 Edge = 0; Edge < Walks.GetEdges().Num(); ++Edge)
	{
		if (Walks.GetEdges()[Edge].Kind == EDreamCityWalkwayKind::Crossing || Walks.GetEdges()[Edge].Kind == EDreamCityWalkwayKind::Jaywalk)
		{
			++Expected;
			TestTrue(FString::Printf(TEXT("walk edge %d, a crossing, is found as one"), Edge), Crossings.Find(Edge) && Crossings.Find(Edge)->Edge == Edge);
		}
		else
		{
			TestNull(FString::Printf(TEXT("walk edge %d is no crossing"), Edge), Crossings.Find(Edge));
		}
	}
	if (!TestTrue(TEXT("there are crossings"), Expected > 0) || !TestEqual(TEXT("one for each"), Crossings.GetCrossings().Num(), Expected))
	{
		return true;
	}

	for (const FDreamCityCrossing& Crossing : Crossings.GetCrossings())
	{
		// The ways over the roads away from them are the next test's.
		if (Walks.GetEdges()[Crossing.Edge].Kind == EDreamCityWalkwayKind::Jaywalk)
		{
			continue;
		}
		const FDreamCityWalkway& Walkway = Layout.Traffic.Walkways[Walks.GetEdges()[Crossing.Edge].Walkway];
		const FString What = FString::Printf(TEXT("the crossing on walk edge %d"), Crossing.Edge);
		if (!TestTrue(What + TEXT(" is at a junction, over a road from another"), Crossing.Node != INDEX_NONE && Crossing.Road != INDEX_NONE && Crossing.Node != Crossing.Road))
		{
			continue;
		}
		// Every lane of the road it crosses goes over it; nothing else but movements through its junction does.
		for (int32 Lane = 0; Lane < Layout.Traffic.Lanes.Num(); ++Lane)
		{
			const FDreamCityLane& Data = Layout.Traffic.Lanes[Lane];
			const FDreamCityConflict* Over = Crossing.Conflicts.FindByPredicate([Lane](const FDreamCityConflict& Conflict) { return Conflict.Track == Lane; });
			if (Data.SubEdge == Walkway.SubEdge)
			{
				if (TestNotNull(What + FString::Printf(TEXT(": its road's lane %d goes over it"), Lane), Over) && Data.ToNode == Crossing.Node && Lanes.GetTrack(Lane).StopAt >= 0.0)
				{
					TestTrue(What + FString::Printf(TEXT(": lane %d stops short of it, at %.0f cm of %.0f"), Lane, Lanes.GetTrack(Lane).StopAt, Over->AlongTrack),
						Lanes.GetTrack(Lane).StopAt < Over->AlongTrack);
				}
			}
			else
			{
				TestNull(What + FString::Printf(TEXT(": lane %d, of another road, does not go over it"), Lane), Over);
			}
		}
		for (const FDreamCityConflict& Conflict : Crossing.Conflicts)
		{
			const FDreamCityTrack& Track = Lanes.GetTrack(Conflict.Track);
			TestTrue(What + TEXT(": what goes over it is its road or its junction"), Track.IsLane() || Track.Node == Crossing.Node);
			TestTrue(What + TEXT(": where, on both"), Conflict.AlongTrack >= 0.0 && Conflict.AlongTrack <= Track.Length
				&& Conflict.AlongCrossing >= 0.0 && Conflict.AlongCrossing <= Walks.GetEdges()[Crossing.Edge].Length);
		}
		TestTrue(What + TEXT(": in track order"), Algo::IsSortedBy(Crossing.Conflicts, &FDreamCityConflict::Track));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphJaywalkTest, "DreamCity.Agents.Graph.AWayOverARoadAwayFromItsCrossingsJoinsItsTwoSidewalks",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphJaywalkTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityLaneGraph Lanes(Layout.Traffic);
	const FDreamCityWalkGraph Walks(Layout.Traffic);
	const FDreamCityCrossings Crossings(Layout.Traffic, Lanes, Walks);
	const TArray<FDreamCityWalkEdge>& Edges = Walks.GetEdges();
	const TArray<FDreamCityJaywalk>& Jaywalks = Walks.GetJaywalks();
	if (!TestTrue(FString::Printf(TEXT("there are ways over the roads away from their crossings: %d"), Jaywalks.Num()), Jaywalks.Num() > 20))
	{
		return true;
	}
	const double FromEnd = FDreamCityWalkGraph::JaywalkFromEnd;
	int32 Wrong = 0;
	TSet<FDreamCityId> Roads;
	for (int32 Index = 0; Index < Jaywalks.Num(); ++Index)
	{
		const FDreamCityJaywalk& Way = Jaywalks[Index];
		const FString What = FString::Printf(TEXT("the way over the road %d"), Index);
		const FDreamCityWalkEdge& Edge = Edges[Way.Edge];
		// An edge of its own after the walkways, with no walk nodes: on no route.
		if (!TestTrue(What + TEXT(" is an edge of its own"), Way.Edge >= Layout.Traffic.Walkways.Num() && Edge.Kind == EDreamCityWalkwayKind::Jaywalk
			&& Edge.Walkway == INDEX_NONE && Edge.Start == INDEX_NONE && Edge.End == INDEX_NONE && Walks.JaywalkOf(Way.Edge) == &Way))
		{
			continue;
		}
		// From one sidewalk of a road to its other, away from either end of both.
		const bool bSidewalks = Edges[Way.From].Kind == EDreamCityWalkwayKind::Sidewalk && Edges[Way.To].Kind == EDreamCityWalkwayKind::Sidewalk && Way.From != Way.To
			&& Layout.Traffic.Walkways[Way.From].SubEdge == Layout.Traffic.Walkways[Way.To].SubEdge;
		const bool bAway = Way.FromDistance >= FromEnd - 0.1 && Way.FromDistance <= Edges[Way.From].Length - FromEnd + 0.1
			&& Way.ToDistance >= FromEnd - 0.1 && Way.ToDistance <= Edges[Way.To].Length - FromEnd + 0.1;
		const bool bJoined = FVector::Dist(Edge.Points[0], Walks.PointAt(Way.From, Way.FromDistance)) < 1.0
			&& FVector::Dist(Edge.Points.Last(), Walks.PointAt(Way.To, Way.ToDistance)) < 1.0;
		// Straight over: across the sidewalk it leaves.
		FVector Along;
		Walks.PointAt(Way.From, Way.FromDistance, &Along);
		const bool bStraight = FMath::Abs(FVector::DotProduct((Edge.Points.Last() - Edge.Points[0]).GetSafeNormal2D(), Along.GetSafeNormal2D())) <= 0.5;
		// Over its road's lanes, and nothing else: at no junction.
		const FDreamCityCrossing* Over = Crossings.Find(Way.Edge);
		int32 OfRoad = 0;
		bool bOnlyRoad = Over != nullptr;
		for (const FDreamCityConflict& Conflict : Over ? Over->Conflicts : TArray<FDreamCityConflict>())
		{
			const bool bLane = Lanes.GetTrack(Conflict.Track).IsLane();
			bOnlyRoad &= bLane && Layout.Traffic.Lanes[Conflict.Track].SubEdge == Layout.Traffic.Walkways[Way.From].SubEdge;
			OfRoad += bLane ? 1 : 0;
		}
		const bool bOverLanes = Over && Over->Node == INDEX_NONE && Over->Lanes == OfRoad && OfRoad >= 1 && bOnlyRoad;
		// Found from both its sidewalks, and by nothing near it.
		const bool bListed = Walks.JaywalksFrom(Way.From).Contains(Index) && Walks.JaywalksFrom(Way.To).Contains(Index);
		const FDreamCityWalkPoint Nearest = Walks.FindNearest(Walks.PointAt(Way.Edge, Edge.Length * 0.5), 3000.0);
		const bool bHidden = !Nearest.IsValid() || Edges[Nearest.Edge].Kind != EDreamCityWalkwayKind::Jaywalk;
		if (!bSidewalks || !bAway || !bJoined || !bStraight || !bOverLanes || !bListed || !bHidden)
		{
			++Wrong;
			AddError(FString::Printf(TEXT("%s: sidewalks %d, away from their ends %d, joined %d, straight %d, over its lanes %d, listed %d, nearest nothing %d"),
				*What, bSidewalks, bAway, bJoined, bStraight, bOverLanes, bListed, bHidden));
		}
		Roads.Add(Layout.Traffic.Walkways[Way.From].SubEdge);
	}
	TestEqual(TEXT("every way over a road is as it should be"), Wrong, 0);

	// Along each sidewalk, by how far along, and no further apart than the spacing.
	int32 Gaps = 0;
	int32 Unsorted = 0;
	for (int32 Edge = 0; Edge < Layout.Traffic.Walkways.Num(); ++Edge)
	{
		const TConstArrayView<int32> From = Walks.JaywalksFrom(Edge);
		for (int32 Index = 1; Index < From.Num(); ++Index)
		{
			const double Step = Jaywalks[From[Index]].DistanceOn(Edge) - Jaywalks[From[Index - 1]].DistanceOn(Edge);
			Unsorted += Step < 0.0 ? 1 : 0;
			Gaps += Step > FDreamCityWalkGraph::JaywalkSpacing * 1.5 ? 1 : 0;
		}
	}
	TestEqual(TEXT("each sidewalk's ways over its road in order along it"), Unsorted, 0);
	TestEqual(TEXT("one every ten metres or so"), Gaps, 0);
	TestTrue(FString::Printf(TEXT("over many roads: %d"), Roads.Num()), Roads.Num() > 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphBarrierTest, "DreamCity.Agents.Graph.NoWayOverARoadGoesThroughAGuardRail",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphBarrierTest::RunTest(const FString& Parameters)
{
	// A rail along the kerb of one sidewalk, marked at the middle of each 2 m of it as a street profile marks its rails; and a
	// seat by it.
	const FDreamCityLayout Layout = Lay(*this);
	const FDreamCityWalkGraph Open(Layout.Traffic);
	if (!TestTrue(TEXT("ways over the roads"), !Open.GetJaywalks().IsEmpty()))
	{
		return true;
	}
	const FDreamCityJaywalk& Any = Open.GetJaywalks()[Open.GetJaywalks().Num() / 2];
	const int32 Railed = Any.From;
	const FDreamCityWalkEdge& Sidewalk = Open.GetEdges()[Railed];
	// Towards the road: the way over it, from its start.
	const FVector Towards = (Open.GetEdges()[Any.Edge].Points[1] - Open.GetEdges()[Any.Edge].Points[0]).GetSafeNormal2D();
	UDreamCityData* City = NewObject<UDreamCityData>();
	City->Traffic = Layout.Traffic;
	City->Revision = 7;
	for (double Along = 100.0; Along < Sidewalk.Length; Along += 200.0)
	{
		FDreamCityPoint& Rail = City->Points.AddDefaulted_GetRef();
		Rail.Location = Open.PointAt(Railed, Along) + Towards * (Sidewalk.Width * 0.5 - 15.0);
		Rail.Tags = { DreamCity::PointTags::Barrier };
	}
	FDreamCityPoint& Seat = City->Points.AddDefaulted_GetRef();
	Seat.Location = Open.PointAt(Railed, Sidewalk.Length * 0.5);
	Seat.Tags = { DreamCity::PointTags::Seat };

	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*City);
	int32 Through = 0;
	int32 Elsewhere = 0;
	for (const FDreamCityJaywalk& Way : Graphs.Walks->GetJaywalks())
	{
		Through += Way.From == Railed || Way.To == Railed ? 1 : 0;
		Elsewhere += Way.From == Railed || Way.To == Railed ? 0 : 1;
	}
	int32 Before = 0;
	for (const FDreamCityJaywalk& Way : Open.GetJaywalks())
	{
		Before += Way.From == Railed || Way.To == Railed ? 0 : 1;
	}
	TestEqual(TEXT("no way over the road from the railed sidewalk"), Through, 0);
	TestEqual(TEXT("and all of them elsewhere"), Elsewhere, Before);
	TestEqual(TEXT("the seat is a place, the rail none"), Graphs.Places->GetPlaces().Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAgentGraphCacheTest, "DreamCity.Agents.Graph.ACitysGraphsAreMadeOnceForItsRevision",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAgentGraphCacheTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = Lay(*this);
	UDreamCityData* City = NewObject<UDreamCityData>();
	City->Traffic = Layout.Traffic;
	City->Revision = 3;

	const FDreamCityAgentGraphs First = DreamCity::Agents::GraphsOf(*City);
	const FDreamCityAgentGraphs Again = DreamCity::Agents::GraphsOf(*City);
	TestTrue(TEXT("a city's graphs are made"), First.IsValid() && First.Lanes->GetTracks().Num() == Layout.Traffic.Lanes.Num() + Layout.Traffic.Movements.Num());
	TestTrue(TEXT("once, and shared after"), First.Lanes == Again.Lanes && First.Walks == Again.Walks && First.Crossings == Again.Crossings);

	City->Revision = 4;
	const FDreamCityAgentGraphs Next = DreamCity::Agents::GraphsOf(*City);
	TestTrue(TEXT("a new bake makes them again"), Next.IsValid() && Next.Lanes != First.Lanes);
	TestTrue(TEXT("while the old ones held stay as they were"), First.Lanes->GetTracks().Num() == Next.Lanes->GetTracks().Num());
	return true;
}

#endif
