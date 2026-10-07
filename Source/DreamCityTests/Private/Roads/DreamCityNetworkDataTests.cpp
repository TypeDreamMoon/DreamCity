// Copyright DreamMoon. All Rights Reserved.

// A road network as a PCGEx cluster: it goes out and comes back field for field -- elevated roads, roads at different
// heights where they meet, a ring meeting nothing, a whole city's merged junctions -- and PCGEx's own cluster nodes
// read it as one of theirs.

#include "Clusters/PCGExClusterCommon.h"
#include "Data/PCGBasePointData.h"
#include "DreamCityNetworkData.h"
#include "DreamCityProject.h"
#include "Elements/PCGExPathfindingFindAllCells.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"
#include "Paths/PCGExPathsCommon.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNetworkDataTests
{
	using namespace DreamCityTests;

	/** Keeps what a conversion made alive for the test. */
	struct FKept
	{
		TArray<TStrongObjectPtr<UPCGBasePointData>> Data;

		explicit FKept(const FDreamCityNetworkData& Network)
		{
			Data.Emplace(Network.Vtx);
			for (UPCGBasePointData* Each : Network.Edges)
			{
				Data.Emplace(Each);
			}
			for (UPCGBasePointData* Each : Network.Roads)
			{
				Data.Emplace(Each);
			}
		}
	};

	/** Whether two arrays of one struct are the same, every UPROPERTY of every element; the first difference reported. */
	template <typename T>
	bool SameElements(FAutomationTestBase& Test, const TCHAR* What, const TArray<T>& Want, const TArray<T>& Got)
	{
		if (!Test.TestEqual(FString::Printf(TEXT("as many %s"), What), Got.Num(), Want.Num()))
		{
			return false;
		}
		for (int32 Index = 0; Index < Want.Num(); ++Index)
		{
			if (!T::StaticStruct()->CompareScriptStruct(&Want[Index], &Got[Index], PPF_None))
			{
				Test.AddError(FString::Printf(TEXT("%s %d differs"), What, Index));
				return false;
			}
		}
		return true;
	}

	/** Out to a cluster and back; true when it comes back the same, field for field and in the same order. */
	bool RoundTrip(FAutomationTestBase& Test, const FDreamCityNetwork& Network)
	{
		const FDreamCityNetworkData Cluster = DreamCity::NetworkToCluster(Network);
		const FKept Kept(Cluster);
		FDreamCityNetwork Back;
		FString Error;
		if (!Test.TestTrue(FString::Printf(TEXT("read back (%s)"), *Error), DreamCity::ClusterToNetwork(Cluster, Back, &Error)))
		{
			return false;
		}
		bool bSame = SameElements(Test, TEXT("parent edges"), Network.ParentEdges, Back.ParentEdges);
		bSame &= SameElements(Test, TEXT("nodes"), Network.Nodes, Back.Nodes);
		bSame &= SameElements(Test, TEXT("sub-edges"), Network.SubEdges, Back.SubEdges);
		return Test.TestTrue(TEXT("the whole network, every field"), bSame && FDreamCityNetwork::StaticStruct()->CompareScriptStruct(&Network, &Back, PPF_None));
	}

	FDreamCityNetwork NetworkOf(FAutomationTestBase& Test, const TArray<FDreamCityRoad>& Roads)
	{
		FDreamCityNetworkResult Result = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings());
		Test.TestTrue(TEXT("the network was built"), Result.bCompleted);
		return MoveTemp(Result.Network);
	}
}

using namespace DreamCityNetworkDataTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNetworkDataRoundTripTest, "DreamCity.Roads.Cluster.ANetworkLeavesForPCGExAndComesBackFieldForField",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNetworkDataRoundTripTest::RunTest(const FString& Parameters)
{
	// The test town, with a viaduct over it, a lane that climbs to meet the town's east street from above, a dead end
	// into a block and a ring road meeting nothing.
	TArray<FDreamCityRoad> Roads = TownRoads();
	Roads.Add(MakeRoad3D(TEXT("Viaduct"), { FVector(-50, 50, 8), FVector(150, 150, 9), FVector(350, 250, 8) }, 14.0, 0.0, 1));
	Roads.Add(MakeRoad3D(TEXT("Climb"), { FVector(300, 150, 3), FVector(400, 150, 6), FVector(450, 180, 6) }, 8.0, 2.0, 0));
	Roads.Add(MakeRoad(TEXT("DeadEnd"), { FVector2D(150, 0), FVector2D(150, 60) }, 6.0, 1.5));
	Roads.Add(MakeRoad(TEXT("Ring"), { FVector2D(600, 0), FVector2D(700, 0), FVector2D(700, 100), FVector2D(600, 100) }, 8.0, 2.0, /*bClosed=*/true));
	const FDreamCityNetwork Network = NetworkOf(*this, Roads);
	TestTrue(TEXT("roads on two layers"), Network.Nodes.ContainsByPredicate([](const FDreamCityNode& Node) { return Node.Layer == 1; }));
	TestTrue(TEXT("a sub-edge whose end is not at its node's height"), Network.SubEdges.ContainsByPredicate([&Network](const FDreamCitySubEdge& SubEdge)
	{
		return SubEdge.Points[0].Z != Network.Nodes[SubEdge.StartNode].Position.Z || SubEdge.Points.Last().Z != Network.Nodes[SubEdge.EndNode].Position.Z;
	}));
	TestTrue(TEXT("a sub-edge from a node back to itself"), Network.SubEdges.ContainsByPredicate([](const FDreamCitySubEdge& SubEdge) { return SubEdge.StartNode == SubEdge.EndNode; }));
	RoundTrip(*this, Network);

	// A whole city's: fills, the boundary, junctions merged and their links laid again.
	FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("the small city compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestTrue(TEXT("its network has a boundary"), Built.Layout.Network.ParentEdges.ContainsByPredicate([](const FDreamCityParentEdge& Parent) { return Parent.Kind == EDreamCityRoadKind::Boundary; }));
	RoundTrip(*this, Built.Layout.Network);

	// What PCG sees: a cluster, its vertices the nodes then the bends, every piece of every road an edge.
	const FDreamCityNetworkData Cluster = DreamCity::NetworkToCluster(Network);
	const FKept Kept(Cluster);
	int32 Bends = 0;
	int32 Pieces = 0;
	for (const FDreamCitySubEdge& SubEdge : Network.SubEdges)
	{
		Bends += SubEdge.Points.Num() - 2;
		Pieces += SubEdge.Points.Num() - 1;
	}
	int32 Edges = 0;
	for (const UPCGBasePointData* Set : Cluster.Edges)
	{
		Edges += Set->GetNumPoints();
	}
	TestEqual(TEXT("a vertex per node and bend"), Cluster.Vtx->GetNumPoints(), Network.Nodes.Num() + Bends);
	TestEqual(TEXT("an edge per piece"), Edges, Pieces);
	TestEqual(TEXT("a path per road"), Cluster.Roads.Num(), Network.ParentEdges.Num());
	TestTrue(FString::Printf(TEXT("an edge set per connected part (%d)"), Cluster.Edges.Num()), Cluster.Edges.Num() >= 3);

	// Something that is not a network says so.
	FDreamCityNetworkData Broken = Cluster;
	Broken.Roads.Pop();
	FDreamCityNetwork Back;
	FString Error;
	TestFalse(TEXT("a road missing is no network"), DreamCity::ClusterToNetwork(Broken, Back, &Error));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNetworkDataCellsTest, "DreamCity.Roads.Cluster.PCGExFindsTheBlocksOfANetworksCluster",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNetworkDataCellsTest::RunTest(const FString& Parameters)
{
	const FDreamCityNetwork Network = NetworkOf(*this, TownRoads());
	const FDreamCityNetworkData Cluster = DreamCity::NetworkToCluster(Network);
	const FKept Kept(Cluster);

	// PCGEx's Find All Cells on the cluster as it is, paired by its tags.
	FPCGDataCollection Inputs;
	Cluster.AddTo(Inputs);
	Inputs.TaggedData.RemoveAll([](const FPCGTaggedData& Tagged) { return Tagged.Pin == DreamCity::NetworkAttributes::RoadsPin; });
	const TStrongObjectPtr<UPCGExFindAllCellsSettings> FindCells(NewObject<UPCGExFindAllCellsSettings>());
	const FPCGElementRun Cells = RunPCGElement(FindCells.Get(), Inputs);
	if (!TestTrue(TEXT("Find All Cells ran"), Cells.bCompleted))
	{
		return false;
	}

	// The town's six blocks, street to street.
	TArray<FBox2D> Found;
	for (const UPCGBasePointData* Path : Cells.PointsOn(PCGExPaths::Labels::OutputPathsLabel))
	{
		FBox2D Box(ForceInit);
		for (const FTransform& Transform : Path->GetConstTransformValueRange())
		{
			Box += FVector2D(Transform.GetLocation());
		}
		Found.Add(Box);
	}
	if (!TestEqual(TEXT("six blocks"), Found.Num(), 6))
	{
		return false;
	}
	for (int32 Column = 0; Column < 3; ++Column)
	{
		for (int32 Row = 0; Row < 2; ++Row)
		{
			const FBox2D Want(FVector2D(Column * 10000.0, Row * 10000.0), FVector2D((Column + 1) * 10000.0, (Row + 1) * 10000.0));
			TestTrue(FString::Printf(TEXT("the block at column %d, row %d"), Column, Row), Found.ContainsByPredicate([&Want](const FBox2D& Box)
			{
				return Box.Min.Equals(Want.Min, 1.0) && Box.Max.Equals(Want.Max, 1.0);
			}));
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
