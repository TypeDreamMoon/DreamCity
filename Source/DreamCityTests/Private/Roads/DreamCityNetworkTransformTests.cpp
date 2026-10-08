// Copyright DreamMoon. All Rights Reserved.

#include "Data/PCGBasePointData.h"
#include "DreamCityNetworkData.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Metadata/PCGMetadata.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNetworkTransformTests
{
	struct FKept
	{
		TArray<TStrongObjectPtr<UPCGBasePointData>> Data;
		explicit FKept(const FDreamCityNetworkData& Cluster)
		{
			Data.Emplace(Cluster.Vtx);
			for (UPCGBasePointData* Each : Cluster.Edges) { Data.Emplace(Each); }
			for (UPCGBasePointData* Each : Cluster.Roads) { Data.Emplace(Each); }
		}
	};

	FDreamCityNetwork MakeNetwork(FAutomationTestBase& Test)
	{
		using namespace DreamCityTests;
		const TArray<FDreamCityRoad> Roads = {
			MakeRoad3D(TEXT("Slope"), { FVector(-100, 0, 0), FVector(10, 0, 2), FVector(100, 0, 4) }, 8, 2, 0),
			MakeRoad3D(TEXT("Cross"), { FVector(0, -100, 10), FVector(0, 100, 10) }, 8, 2, 0)
		};
		FDreamCityNetworkResult Result = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings());
		Test.TestTrue(TEXT("network built"), Result.bCompleted);
		return MoveTemp(Result.Network);
	}

	bool Read(FAutomationTestBase& Test, const FDreamCityNetworkData& Cluster, FDreamCityNetwork& Network)
	{
		FString Error;
		const bool bRead = DreamCity::ClusterToNetwork(Cluster, Network, &Error);
		return Test.TestTrue(FString::Printf(TEXT("cluster read: %s"), *Error), bRead);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNetworkTranslationTest, "DreamCity.Roads.Cluster.MovedVerticesKeepEachRoadsHeightAboveItsNode",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNetworkTranslationTest::RunTest(const FString& Parameters)
{
	const FDreamCityNetwork Before = DreamCityNetworkTransformTests::MakeNetwork(*this);
	if (Before.SubEdges.IsEmpty()) { return false; }
	const FDreamCityNetworkData Cluster = DreamCity::NetworkToCluster(Before);
	const DreamCityNetworkTransformTests::FKept Kept(Cluster);
	FDreamCityNetwork Unchanged;
	if (!DreamCityNetworkTransformTests::Read(*this, Cluster, Unchanged)) { return false; }
	TestTrue(TEXT("unmoved round trip is field-for-field identical"), FDreamCityNetwork::StaticStruct()->CompareScriptStruct(&Before, &Unchanged, PPF_None));
	const FVector Move(1234, -5678, 900);
	for (FTransform& Transform : Cluster.Vtx->GetTransformValueRange())
	{
		Transform.AddToTranslation(Move);
	}
	FDreamCityNetwork After;
	if (!DreamCityNetworkTransformTests::Read(*this, Cluster, After)) { return false; }
	bool bDifferentRoadHeight = false;
	for (int32 Index = 0; Index < Before.SubEdges.Num(); ++Index)
	{
		const FDreamCitySubEdge& Old = Before.SubEdges[Index];
		const FDreamCitySubEdge& New = After.SubEdges[Index];
		TestTrue(TEXT("sub-edge identity retained"), Old.Id == New.Id);
		for (int32 Point = 0; Point < Old.Points.Num(); ++Point)
		{
			TestTrue(TEXT("endpoints and bends all follow the translation"), New.Points[Point].Equals(Old.Points[Point] + Move, 1e-6));
		}
		for (const bool bStart : { true, false })
		{
			const int32 Node = bStart ? Old.StartNode : Old.EndNode;
			const FVector& OldEnd = bStart ? Old.Points[0] : Old.Points.Last();
			const FVector& NewEnd = bStart ? New.Points[0] : New.Points.Last();
			const double Height = OldEnd.Z - Before.Nodes[Node].Position.Z;
			bDifferentRoadHeight |= FMath::Abs(Height) > 1.0;
			TestEqual(TEXT("road-specific height above its node kept"), NewEnd.Z - After.Nodes[Node].Position.Z, Height, 1e-6);
			TestTrue(TEXT("road endpoint follows node XY"), FVector2D(NewEnd).Equals(FVector2D(After.Nodes[Node].Position), 1e-6));
		}
	}
	TestTrue(TEXT("fixture includes two roads meeting at different heights"), bDifferentRoadHeight);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNetworkBendTransformTest, "DreamCity.Roads.Cluster.MovingOnlyABendRefreshesNodeLinkAngles",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNetworkBendTransformTest::RunTest(const FString& Parameters)
{
	const FDreamCityNetwork Before = DreamCityNetworkTransformTests::MakeNetwork(*this);
	const FDreamCityNetworkData Cluster = DreamCity::NetworkToCluster(Before);
	const DreamCityNetworkTransformTests::FKept Kept(Cluster);
	if (!TestTrue(TEXT("fixture has a bend"), Cluster.Vtx->GetNumPoints() > Before.Nodes.Num())) { return false; }
	Cluster.Vtx->GetTransformValueRange()[Before.Nodes.Num()].AddToTranslation(FVector(0, 1500, 0));
	FDreamCityNetwork After;
	if (!DreamCityNetworkTransformTests::Read(*this, Cluster, After)) { return false; }
	bool bAngleChanged = false;
	for (int32 Node = 0; Node < After.Nodes.Num(); ++Node)
	{
		double Previous = -UE_DOUBLE_PI;
		for (const FDreamCityNodeLink& Link : After.Nodes[Node].Links)
		{
			const TArray<FVector>& Points = After.SubEdges[Link.SubEdge].Points;
			const FVector Direction = Link.bLeaves ? Points[1] - Points[0] : Points[Points.Num() - 2] - Points.Last();
			TestEqual(TEXT("link angle follows the departing segment"), Link.Angle, FMath::Atan2(Direction.Y, Direction.X), 1e-9);
			TestTrue(TEXT("links remain ordered counter-clockwise"), Link.Angle >= Previous);
			Previous = Link.Angle;
		}
		bAngleChanged |= !FDreamCityNode::StaticStruct()->CompareScriptStruct(&Before.Nodes[Node], &After.Nodes[Node], PPF_None);
	}
	TestTrue(TEXT("bend movement changes an endpoint direction"), bAngleChanged);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNetworkLegacyTransformTest, "DreamCity.Roads.Cluster.LegacyVerticesMoveEndpointsInXYAndKeepAuthoredZ",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNetworkLegacyTransformTest::RunTest(const FString& Parameters)
{
	const FDreamCityNetwork Before = DreamCityNetworkTransformTests::MakeNetwork(*this);
	if (Before.SubEdges.IsEmpty()) { return false; }
	const FDreamCityNetworkData Cluster = DreamCity::NetworkToCluster(Before);
	const DreamCityNetworkTransformTests::FKept Kept(Cluster);
	Cluster.Vtx->MutableMetadata()->GetMetadataDomain(PCGMetadataDomainID::Elements)->DeleteAttribute(DreamCity::NetworkAttributes::OriginalPosition);
	for (FTransform& Transform : Cluster.Vtx->GetTransformValueRange())
	{
		Transform.AddToTranslation(FVector(1000, 2000, 3000));
	}
	FDreamCityNetwork After;
	if (!DreamCityNetworkTransformTests::Read(*this, Cluster, After)) { return false; }
	for (int32 Index = 0; Index < Before.SubEdges.Num(); ++Index)
	{
		const FDreamCitySubEdge& Old = Before.SubEdges[Index];
		const FDreamCitySubEdge& New = After.SubEdges[Index];
		TestTrue(TEXT("legacy start XY follows node"), FVector2D(New.Points[0]).Equals(FVector2D(After.Nodes[New.StartNode].Position), 1e-6));
		TestTrue(TEXT("legacy end XY follows node"), FVector2D(New.Points.Last()).Equals(FVector2D(After.Nodes[New.EndNode].Position), 1e-6));
		TestEqual(TEXT("without the old node height, legacy start keeps authored Z"), New.Points[0].Z, Old.Points[0].Z);
		TestEqual(TEXT("without the old node height, legacy end keeps authored Z"), New.Points.Last().Z, Old.Points.Last().Z);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
