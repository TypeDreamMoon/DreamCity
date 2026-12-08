// Copyright DreamMoon. All Rights Reserved.

// How far it is on foot between places of a city, and where its streets are to bring things on from (Query.md), over the small
// test town baked: a walk field as long as the shortest route and through nothing shut; blockades shutting the walk edges they
// cross by the regions open; sweep points along every block's streets, as far apart as asked, saying where there is room; a
// world's stations, the nearest on foot, its speakers and its sweep points by the regions open now.

#include "DreamCityActor.h"
#include "DreamCityAgents.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityQuerySubsystem.h"
#include "DreamCityRegions.h"
#include "DreamCityWays.h"
#include "DreamCityZonesSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWaysTests
{
	/** The small test town (DreamCityTests::SmallCity), baked; null, said, where it does not compile. */
	UDreamCityData* BakeSmall(FAutomationTestBase& Test)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(DreamCityTests::SmallFiles()));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	/** How long a route is: its edges' lengths. */
	double LengthOf(const FDreamCityWalkGraph& Walks, const TArray<int32>& Route)
	{
		double Length = 0.0;
		for (const int32 Edge : Route)
		{
			Length += Walks.GetEdges()[Edge].Length;
		}
		return Length;
	}

	/** The first route between two nodes of a piece with at least Edges edges, by a stream; false where none is found. */
	bool LongRoute(const FDreamCityWalkGraph& Walks, FRandomStream& Random, const int32 Edges, int32& OutFrom, int32& OutTo, TArray<int32>& OutRoute)
	{
		for (int32 Try = 0; Try < 400; ++Try)
		{
			OutFrom = Random.RandHelper(Walks.GetNodes().Num());
			OutTo = Random.RandHelper(Walks.GetNodes().Num());
			if (OutFrom != OutTo && Walks.PieceOf(OutFrom) == Walks.PieceOf(OutTo))
			{
				OutRoute = Walks.FindRoute(OutFrom, OutTo);
				if (OutRoute.Num() >= Edges)
				{
					return true;
				}
			}
		}
		return false;
	}

	/** A blockade from Inside to Outside across the middle of a walk edge, square to it: Width wide. */
	FDreamCityBlockade AcrossEdge(const FDreamCityWalkGraph& Walks, const int32 Edge, const FName Inside, const FName Outside, const TCHAR* Name)
	{
		FVector Direction = FVector::ForwardVector;
		const FVector Middle = Walks.PointAt(Edge, Walks.GetEdges()[Edge].Length * 0.5, &Direction);
		FDreamCityBlockade Blockade;
		Blockade.Id = FDreamCityId(EDreamCityIdKind::Blockade, GetTypeHash(FString(Name)));
		Blockade.Inside = Inside;
		Blockade.Outside = Outside;
		Blockade.Location = Middle;
		Blockade.Across = FVector2D(Direction).GetSafeNormal();
		Blockade.Width = 300.0f;
		Blockade.MinZ = static_cast<float>(Middle.Z - 300.0);
		Blockade.MaxZ = static_cast<float>(Middle.Z + 300.0);
		return Blockade;
	}

	/** How far Point is from a polyline on the ground. */
	double DistanceTo(const TArray<FVector>& Points, const FVector& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Best = FMath::Min(Best, FMath::PointDistToSegment(FVector(FVector2D(Point), 0.0), FVector(FVector2D(Points[Index]), 0.0), FVector(FVector2D(Points[Index + 1]), 0.0)));
		}
		return Best;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWalkFieldTest, "DreamCity.Query.Ways.AWalkFieldIsAsLongAsTheShortestRouteAndGoesThroughNothingShut",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityWalkFieldTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(BakeSmall(*this));
		const FDreamCityAgentGraphs Graphs = Data ? DreamCity::Agents::GraphsOf(*Data) : FDreamCityAgentGraphs();
		if (!Data || !TestTrue(TEXT("a walk graph"), Graphs.Walks.IsValid() && Graphs.Walks->GetNodes().Num() > 20))
		{
			return false;
		}
		const FDreamCityWalkGraph& Walks = *Graphs.Walks;
		TestFalse(TEXT("nothing ridden in the town: its shortest routes are its shortest walks"),
			Walks.GetEdges().ContainsByPredicate([](const FDreamCityWalkEdge& Edge) { return Edge.IsRidden(); }));

		// From node to node: as long as the shortest route, either way.
		FRandomStream Random(17);
		int32 Wrong = 0;
		int32 Compared = 0;
		for (int32 Pair = 0; Pair < 40; ++Pair)
		{
			const int32 From = Random.RandHelper(Walks.GetNodes().Num());
			const int32 To = Random.RandHelper(Walks.GetNodes().Num());
			if (From == To || Walks.PieceOf(From) != Walks.PieceOf(To))
			{
				continue;
			}
			const double Route = LengthOf(Walks, Walks.FindRoute(From, To));
			const double There = FDreamCityWalkField(Walks, Walks.GetNodes()[From]).DistanceTo(Walks.GetNodes()[To]);
			const double Back = FDreamCityWalkField(Walks, Walks.GetNodes()[To]).DistanceTo(Walks.GetNodes()[From]);
			++Compared;
			if ((!FMath::IsNearlyEqual(There, Route, 1.0) || !FMath::IsNearlyEqual(Back, Route, 1.0)) && ++Wrong <= 5)
			{
				AddError(FString::Printf(TEXT("%d to %d: route %.1f, walked %.1f there and %.1f back"), From, To, Route, There, Back));
			}
		}
		TestTrue(TEXT("pairs compared"), Compared >= 20);
		TestEqual(TEXT("as long as the shortest route"), Wrong, 0);

		// Partway along an edge: its gap and what is left of it counted.
		const int32 Edge = Walks.GetEdges().IndexOfByPredicate([](const FDreamCityWalkEdge& Each) { return Each.Start != INDEX_NONE && Each.Length > 2000.0; });
		if (TestTrue(TEXT("a long edge"), Edge != INDEX_NONE))
		{
			const FDreamCityWalkEdge& Of = Walks.GetEdges()[Edge];
			const FVector Quarter = Walks.PointAt(Edge, Of.Length * 0.25) + FVector(0.0, 0.0, 50.0);
			const FDreamCityWalkField Field(Walks, Quarter);
			TestTrue(TEXT("to its start, a quarter of it and the gap"), FMath::IsNearlyEqual(Field.DistanceTo(Walks.GetNodes()[Of.Start]), Of.Length * 0.25 + 50.0, 2.0));
			TestTrue(TEXT("to its middle, along it"), FMath::IsNearlyEqual(Field.DistanceTo(Walks.PointAt(Edge, Of.Length * 0.5)), Of.Length * 0.25 + 50.0, 2.0));
		}
		TestFalse(TEXT("from far off every way: nowhere"), FDreamCityWalkField(Walks, FVector(-100000.0, 0.0, 0.0)).IsValid());
		TestTrue(TEXT("to far off every way: none"), FDreamCityWalkField(Walks, Walks.GetNodes()[0]).DistanceTo(FVector(-100000.0, 0.0, 0.0)) < 0.0);

		// An edge of the shortest route shut: the field goes round it as the route does, or reaches nothing where nothing does.
		int32 From = INDEX_NONE;
		int32 To = INDEX_NONE;
		TArray<int32> Route;
		if (TestTrue(TEXT("a long route"), LongRoute(Walks, Random, 4, From, To, Route)))
		{
			TBitArray<> Shut(false, Walks.GetEdges().Num());
			Shut[Route[Route.Num() / 2]] = true;
			const TArray<int32> Round = Walks.FindRoute(From, To, &Shut);
			const double Walked = FDreamCityWalkField(Walks, Walks.GetNodes()[From], &Shut).DistanceTo(Walks.GetNodes()[To]);
			TestTrue(TEXT("round what is shut, as the route goes"), Round.IsEmpty() ? Walked < 0.0 : FMath::IsNearlyEqual(Walked, LengthOf(Walks, Round), 1.0));
			TestTrue(TEXT("no shorter than before"), Round.IsEmpty() || Walked >= LengthOf(Walks, Route) - 1.0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWaysShutTest, "DreamCity.Query.Ways.BlockadesShutTheWalkEdgesTheyCrossByTheRegionsOpen",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityWaysShutTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(BakeSmall(*this));
		const FDreamCityAgentGraphs Graphs = Data ? DreamCity::Agents::GraphsOf(*Data) : FDreamCityAgentGraphs();
		if (!Data || !TestTrue(TEXT("a walk graph"), Graphs.Walks.IsValid()))
		{
			return false;
		}
		const FDreamCityWalkGraph& Walks = *Graphs.Walks;
		const int32 Edge = Walks.GetEdges().IndexOfByPredicate([](const FDreamCityWalkEdge& Each)
		{
			return Each.Kind == EDreamCityWalkwayKind::Sidewalk && Each.Start != INDEX_NONE && Each.Length > 1000.0;
		});
		if (!TestTrue(TEXT("a sidewalk"), Edge != INDEX_NONE))
		{
			return false;
		}
		FDreamCityRegion A;
		A.Id = TEXT("A");
		A.Opens = 1;
		FDreamCityRegion B;
		B.Id = TEXT("B");
		B.Opens = 2;
		FDreamCityRegion Never;
		Never.Id = TEXT("Never");
		Data->Regions = { A, B, Never };
		Data->Blockades = { AcrossEdge(Walks, Edge, TEXT("A"), TEXT("B"), TEXT("AB")) };

		TestEqual(TEXT("open by round 1"), DreamCity::Ways::RegionsOpenBy(*Data, 1).Num(), 1);
		TestTrue(TEXT("open by round 2"), DreamCity::Ways::RegionsOpenBy(*Data, 2).Num() == 2 && DreamCity::Ways::RegionsOpenBy(*Data, 2).Contains(TEXT("B")));
		TestFalse(TEXT("one that says none never opens"), DreamCity::Ways::RegionsOpenBy(*Data, 99).Contains(TEXT("Never")));
		const FDreamCityBlockade& Blockade = Data->Blockades[0];
		TestTrue(TEXT("closed with one side open"), DreamCity::Ways::IsClosedWith(Blockade, { TEXT("A") }));
		TestFalse(TEXT("open with both"), DreamCity::Ways::IsClosedWith(Blockade, { TEXT("A"), TEXT("B") }));
		FDreamCityBlockade FromNone = Blockade;
		FromNone.Inside = NAME_None;
		TestFalse(TEXT("ground of no region always open"), DreamCity::Ways::IsClosedWith(FromNone, { TEXT("B") }));

		const TBitArray<> Shut = DreamCity::Ways::ShutBy(*Data, Walks, [](const FDreamCityBlockade& Each) { return DreamCity::Ways::IsClosedWith(Each, { TEXT("A") }); });
		TestTrue(TEXT("the edge it crosses shut"), Shut.IsValidIndex(Edge) && Shut[Edge]);
		TestTrue(TEXT("few others"), Shut.CountSetBits() <= 3);
		const TBitArray<> Open = DreamCity::Ways::ShutBy(*Data, Walks, [](const FDreamCityBlockade&) { return false; });
		TestEqual(TEXT("none shut where none is closed"), Open.CountSetBits(), 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySweepPointsTest, "DreamCity.Query.Ways.SweepPointsLineEveryBlocksStreetsAsFarApartAsAskedAndSayWhereThereIsRoom",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCitySweepPointsTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(BakeSmall(*this));
		const FDreamCityAgentGraphs Graphs = Data ? DreamCity::Agents::GraphsOf(*Data) : FDreamCityAgentGraphs();
		if (!Data || !TestTrue(TEXT("a walk graph and blocks"), Graphs.Walks.IsValid() && Data->Blocks.Num() > 2))
		{
			return false;
		}
		const FDreamCityNetwork& Network = Data->Network;
		for (FDreamCityBlock& Block : Data->Blocks)
		{
			Block.Region = Block.Centroid.X < 10000.0 ? FName(TEXT("West")) : FName(TEXT("East"));
		}
		// The road down the middle of the town, of a region of its own.
		const int32 Middle = Network.SubEdges.IndexOfByPredicate([&Network](const FDreamCitySubEdge& Road)
		{
			return Network.ParentEdges[Road.ParentIndex].Kind == EDreamCityRoadKind::Road && FMath::IsNearlyEqual(Road.Points[0].Y, 7500.0, 10.0)
				&& FMath::IsNearlyEqual(Road.Points.Last().Y, 7500.0, 10.0);
		});
		if (!TestTrue(TEXT("the main road"), Middle != INDEX_NONE))
		{
			return false;
		}
		Data->RoadRegions.Add(Network.SubEdges[Middle].Id, TEXT("Avenue"));

		const TArray<FDreamCitySweepPoint> Points = DreamCity::Ways::SweepPointsOf(*Data, *Graphs.Walks, 2000.0);
		TestTrue(TEXT("points"), Points.Num() > 20);
		int32 Wrong = 0;
		const auto Fail = [this, &Wrong](const FString& Why)
		{
			if (++Wrong <= 8)
			{
				AddError(Why);
			}
		};
		TMap<FDreamCityId, int32> OfBlock;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const FDreamCitySweepPoint& Point = Points[Index];
			++OfBlock.FindOrAdd(Point.BlockId);
			const int32 Road = Network.SubEdges.IndexOfByPredicate([&Point](const FDreamCitySubEdge& Each) { return Each.Id == Point.Road; });
			if (Road == INDEX_NONE)
			{
				Fail(TEXT("a point of no road"));
				continue;
			}
			const FDreamCitySubEdge& Of = Network.SubEdges[Road];
			// The middle of the sidewalk, 6 m off the road's middle; of its half of the carriageway, 2.5 m.
			const double Off = DistanceTo(Of.Points, Point.Location);
			const double Expected = Point.bCarriageway ? Of.Width * 0.25 : Of.Width * 0.5 + Of.Sidewalk * 0.5;
			if (!FMath::IsNearlyEqual(Off, Expected, 5.0))
			{
				Fail(FString::Printf(TEXT("(%.0f, %.0f) %.0f cm off its road, not %.0f"), Point.Location.X, Point.Location.Y, Off, Expected));
			}
			for (const int32 Node : { Of.StartNode, Of.EndNode })
			{
				if (FVector::Dist2D(Network.Nodes[Node].Position, Point.Location) < Of.Width * 0.5 + Of.Sidewalk - 1.0)
				{
					Fail(FString::Printf(TEXT("(%.0f, %.0f) in a junction"), Point.Location.X, Point.Location.Y));
				}
			}
			const FName Region = Road == Middle ? FName(TEXT("Avenue")) : Data->Blocks.FindByPredicate([&Point](const FDreamCityBlock& Each) { return Each.Id == Point.BlockId; })->Region;
			if (Point.Region != Region)
			{
				Fail(FString::Printf(TEXT("(%.0f, %.0f) of %s, not %s"), Point.Location.X, Point.Location.Y, *Point.Region.ToString(), *Region.ToString()));
			}
			// Room: the carriageway's half 2.5 m either side, the sidewalk's 1 m.
			const float Clear = Point.bCarriageway ? 250.0f : 100.0f;
			if (!FMath::IsNearlyEqual(Point.Clearance, Clear, 1.0f) || Point.bLarge != Point.bCarriageway || Point.bMainRoad)
			{
				Fail(FString::Printf(TEXT("(%.0f, %.0f) clear %.0f, large %d, main %d"), Point.Location.X, Point.Location.Y, Point.Clearance, Point.bLarge, Point.bMainRoad));
			}
			// As far apart as asked, along the same strip of the same road's side.
			if (Index > 0 && Points[Index - 1].Road == Point.Road && Points[Index - 1].BlockId == Point.BlockId && Points[Index - 1].bCarriageway == Point.bCarriageway)
			{
				const double Apart = FVector::Dist2D(Points[Index - 1].Location, Point.Location);
				if (Apart < 1000.0 || Apart > 3000.0)
				{
					Fail(FString::Printf(TEXT("(%.0f, %.0f) %.0f cm from the one before"), Point.Location.X, Point.Location.Y, Apart));
				}
			}
		}
		TestEqual(TEXT("each where it should be"), Wrong, 0);
		const int32 Bare = Data->Blocks.FilterByPredicate([&OfBlock](const FDreamCityBlock& Block) { return !OfBlock.Contains(Block.Id); }).Num();
		TestEqual(TEXT("every block's streets lined"), Bare, 0);

		// A tree on a sidewalk's point leaves it no room; a class ranked a main road's makes them all on main roads.
		const FDreamCitySweepPoint* OnSidewalk = Points.FindByPredicate([](const FDreamCitySweepPoint& Point) { return !Point.bCarriageway; });
		if (TestNotNull(TEXT("a point on a sidewalk"), OnSidewalk))
		{
			FDreamCityPoint& Tree = Data->Points.AddDefaulted_GetRef();
			Tree.Tags = { DreamCity::PointTags::Tree };
			Tree.Location = OnSidewalk->Location + FVector(10.0, 0.0, 0.0);
			const FVector At = OnSidewalk->Location;
			for (FDreamCityBakedRoadClass& Class : Data->RoadClasses)
			{
				Class.Rank = 3;
			}
			const TArray<FDreamCitySweepPoint> Again = DreamCity::Ways::SweepPointsOf(*Data, *Graphs.Walks, 2000.0);
			const FDreamCitySweepPoint* Same = Again.FindByPredicate([&At](const FDreamCitySweepPoint& Point) { return Point.Location.Equals(At, 1.0); });
			TestTrue(TEXT("a tree beside it: no room"), Same && Same->Clearance <= 11.0f && !Same->bLarge);
			TestTrue(TEXT("all on main roads"), !Again.ContainsByPredicate([](const FDreamCitySweepPoint& Point) { return !Point.bMainRoad; }));
		}
		TestTrue(TEXT("as far apart as asked: half as many twice as far"), DreamCity::Ways::SweepPointsOf(*Data, *Graphs.Walks, 4000.0).Num() < Points.Num() * 0.7);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationsQueryTest, "DreamCity.Query.Ways.AWorldsStationsSpeakersAndSweepPointsByTheRegionsOpenAndTheNearestOnFoot",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityStationsQueryTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(BakeSmall(*this));
		const FDreamCityAgentGraphs Graphs = Data ? DreamCity::Agents::GraphsOf(*Data) : FDreamCityAgentGraphs();
		if (!Data || !TestTrue(TEXT("a walk graph"), Graphs.Walks.IsValid()))
		{
			return false;
		}
		const FDreamCityWalkGraph& Walks = *Graphs.Walks;
		for (FDreamCityBlock& Block : Data->Blocks)
		{
			Block.Region = Block.Centroid.X < 10000.0 ? FName(TEXT("West")) : FName(TEXT("East"));
		}
		const auto NodeNear = [&Walks](const FVector2D& Place)
		{
			int32 Best = 0;
			for (int32 Node = 1; Node < Walks.GetNodes().Num(); ++Node)
			{
				if (FVector2D::Distance(FVector2D(Walks.GetNodes()[Node]), Place) < FVector2D::Distance(FVector2D(Walks.GetNodes()[Best]), Place))
				{
					Best = Node;
				}
			}
			return Walks.GetNodes()[Best];
		};
		const FVector SouthWest = NodeNear(FVector2D(2000.0, 2000.0));
		const FVector NorthEast = NodeNear(FVector2D(18000.0, 13000.0));

		// A line over the town and a station on it, a way out at either corner; another station with a gate alone, in the middle.
		FDreamCityRail& Line = Data->Transit.Lines.AddDefaulted_GetRef();
		Line.Name = TEXT("Loop");
		Line.Points = { FVector(0.0, 7500.0, 1200.0), FVector(20000.0, 7500.0, 1200.0) };
		FDreamCityStation& Corners = Data->Transit.Stations.AddDefaulted_GetRef();
		Corners.Id = FDreamCityId(EDreamCityIdKind::Station, 11);
		Corners.Name = TEXT("Corners");
		Corners.Title = TEXT("Corners Station");
		Corners.Line = 0;
		Corners.Along = 5000.0f;
		Corners.Exits.AddDefaulted_GetRef().Ground = SouthWest;
		FDreamCityStationExit& Lift = Corners.Exits.AddDefaulted_GetRef();
		Lift.Ground = NorthEast;
		Lift.Kind = EDreamCityStationExitKind::Lift;
		FDreamCityStation& Gated = Data->Transit.Stations.AddDefaulted_GetRef();
		Gated.Id = FDreamCityId(EDreamCityIdKind::Station, 12);
		Gated.Name = TEXT("Gated");
		Gated.Line = 0;
		Gated.Along = 15000.0f;
		Gated.Gates.AddDefaulted_GetRef().Location = NodeNear(FVector2D(10000.0, 7500.0));

		// A speaker either side of the town, and a screen.
		const auto Mark = [&Data](const FName Tag, const FVector& At)
		{
			FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
			Point.Tags = { Tag };
			Point.Location = At;
			Point.Id = FDreamCityId(EDreamCityIdKind::Instance, GetTypeHash(At));
		};
		Mark(DreamCity::PointTags::Speaker, FVector(3000.0, 2000.0, 400.0));
		Mark(DreamCity::PointTags::Speaker, FVector(17000.0, 13000.0, 400.0));
		Mark(DreamCity::PointTags::Screen, FVector(17000.0, 12000.0, 400.0));

		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(&World.Get());
		UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(&World.Get());
		if (!TestNotNull(TEXT("the world's query"), Query) || !TestNotNull(TEXT("the world's zones"), Zones))
		{
			return false;
		}

		// Its stations, as the city lists them.
		const TArray<FDreamCityStationInfo> Stations = Query->Stations();
		if (!TestEqual(TEXT("two stations"), Stations.Num(), 2))
		{
			return false;
		}
		TestTrue(TEXT("named, titled, on its line"), Stations[0].Name == TEXT("Corners") && Stations[0].Title == TEXT("Corners Station") && Stations[0].Line == TEXT("Loop"));
		TestTrue(TEXT("its middle on its line"), Stations[0].Location.Equals(FVector(5000.0, 7500.0, 1200.0), 1.0) && Stations[0].Along.Equals(FVector::ForwardVector, 0.01));
		TestTrue(TEXT("its ways out"), Stations[0].Exits.Num() == 2 && Stations[0].Exits[1].Kind == TEXT("Lift") && Stations[0].Exits[0].Kind == TEXT("Stair"));
		TestEqual(TEXT("of the region its first way out lands in"), Stations[0].Region, FName(TEXT("West")));
		TestTrue(TEXT("a station of gates alone"), Stations[1].Exits.IsEmpty() && Stations[1].Gates.Num() == 1);

		// The nearest on foot: by its way out nearest, else its gate.
		FDreamCityStationInfo Nearest;
		double Distance = -1.0;
		int32 Exit = INDEX_NONE;
		TestTrue(TEXT("a station near the north east corner"), Query->NearestStation(NorthEast + FVector(100.0, 0.0, 0.0), Nearest, Distance, Exit));
		TestTrue(TEXT("by its way out there"), Nearest.Name == TEXT("Corners") && Exit == 1 && Distance >= 0.0 && Distance < 500.0);
		TestTrue(TEXT("a station in the middle"), Query->NearestStation(NodeNear(FVector2D(10000.0, 7000.0)), Nearest, Distance, Exit));
		TestTrue(TEXT("by its gate"), Nearest.Name == TEXT("Gated") && Exit == INDEX_NONE);

		// On foot, through no blockade closed: one across the first edge of the way from corner to corner.
		const double Before = Query->WalkDistance(SouthWest, NorthEast);
		const double Straight = FVector::Dist2D(SouthWest, NorthEast);
		TestTrue(TEXT("corner to corner, no shorter than straight"), Before >= Straight - 1.0 && Before < Straight * 2.0);
		const FDreamCityWalkPoint Start = FDreamCityWalkField::NearestOpen(Walks, SouthWest, nullptr, 100.0);
		FDreamCityRegion West;
		West.Id = TEXT("West");
		West.Opens = 1;
		FDreamCityRegion East;
		East.Id = TEXT("East");
		East.Opens = 2;
		Data->Regions = { West, East };
		for (const int32 Edge : Walks.EdgesAt(Walks.GetEdges()[Start.Edge].Start))
		{
			Data->Blockades.Add(AcrossEdge(Walks, Edge, TEXT("West"), TEXT("East"), *FString::Printf(TEXT("SW%d"), Edge)));
		}
		for (const int32 Edge : Walks.EdgesAt(Walks.GetEdges()[Start.Edge].End))
		{
			Data->Blockades.Add(AcrossEdge(Walks, Edge, TEXT("West"), TEXT("East"), *FString::Printf(TEXT("SW%d"), Edge)));
		}
		Zones->SetOpenZones({ TEXT("West") });
		const TBitArray<> ShutNow = Query->ShutNow(*Data);
		TestTrue(TEXT("the edges the closed blockades cross shut"), ShutNow.IsValidIndex(Start.Edge) && ShutNow[Start.Edge]);
		const double Shut = Query->WalkDistance(SouthWest, NorthEast);
		const double Round = FDreamCityWalkField(Walks, SouthWest, &ShutNow).DistanceTo(NorthEast);
		TestTrue(FString::Printf(TEXT("hemmed in: round what is shut (%.0f, %.0f; before %.0f)"), Shut, Round, Before), FMath::IsNearlyEqual(Shut, Round, 0.01));
		const FDreamCityWalkPoint Moved = FDreamCityWalkField::NearestOpen(Walks, SouthWest, &ShutNow, FDreamCityWalkField::DefaultGap);
		TestTrue(TEXT("from the nearest open way"), Moved.Edge != INDEX_NONE && !ShutNow[Moved.Edge]);
		TestTrue(TEXT("blockades not honoured: as before"), FMath::IsNearlyEqual(Query->WalkDistance(SouthWest, NorthEast, false), Before, 1.0));
		Zones->OpenAllZones();
		TestTrue(TEXT("all open again: as before"), FMath::IsNearlyEqual(Query->WalkDistance(SouthWest, NorthEast), Before, 1.0));
		Data->Blockades.Reset();

		// Speakers: anywhere, near a place, of the regions open.
		TestEqual(TEXT("speakers anywhere"), Query->PointsTagged(DreamCity::PointTags::Speaker, FVector::ZeroVector).Num(), 2);
		TestEqual(TEXT("near the south west"), Query->PointsTagged(DreamCity::PointTags::Speaker, FVector(2500.0, 2000.0, 0.0), 2000.0).Num(), 1);
		TestEqual(TEXT("screens"), Query->PointsTagged(DreamCity::PointTags::Screen, FVector::ZeroVector).Num(), 1);
		Zones->SetOpenZones({ TEXT("West") });
		const TArray<FDreamCityMarkedPoint> Open = Query->PointsTagged(DreamCity::PointTags::Speaker, FVector::ZeroVector, -1.0, true);
		TestTrue(TEXT("of the regions open: the west's"), Open.Num() == 1 && Open[0].Region == TEXT("West") && Open[0].Location.X < 10000.0);

		// Sweep points: in the ring asked, of the regions open, none by a stage.
		const FVector Center(10000.0, 7500.0, 0.0);
		FDreamCitySweepFilter Filter;
		const TArray<FDreamCitySweepPoint> Ring = Query->SweepPoints(Center, 3000.0, 6000.0, Filter);
		const TArray<FDreamCitySweepPoint>& All = Query->SweepPointsOf(*Data);
		const int32 Expected = All.FilterByPredicate([&Center](const FDreamCitySweepPoint& Point)
		{
			const double Away = FVector::Dist2D(Point.Location, Center);
			return Away >= 3000.0 && Away <= 6000.0 && Point.Region == TEXT("West");
		}).Num();
		TestTrue(TEXT("in the ring, of the regions open"), Ring.Num() == Expected && Expected > 0);
		FDreamCitySweepFilter Clear = Filter;
		Clear.Stages = { Ring[0].Location };
		Clear.StageRadius = 100.0f;
		TestEqual(TEXT("none by a stage"), Query->SweepPoints(Center, 3000.0, 6000.0, Clear).Num(), Ring.Num() - 1);
		FDreamCitySweepFilter Large = Filter;
		Large.bLargeOnly = true;
		TestTrue(TEXT("room for something large: the carriageway's"), !Query->SweepPoints(Center, 3000.0, 6000.0, Large).ContainsByPredicate([](const FDreamCitySweepPoint& Point) { return !Point.bLarge; }));
		Zones->OpenAllZones();
		TestTrue(TEXT("all open: more"), Query->SweepPoints(Center, 3000.0, 6000.0, Filter).Num() > Ring.Num());
		return true;
	}
}

#endif
