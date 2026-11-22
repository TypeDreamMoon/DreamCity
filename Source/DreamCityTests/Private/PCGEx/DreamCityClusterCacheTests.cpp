// Copyright DreamMoon. All Rights Reserved.

// PCGEx keeps the cluster it built bound to the edge data, and reuses it downstream when the vertex and edge
// counts still match. Moving the vertices -- with any node that is not PCGEx's own and so does not know to
// drop the cache -- keeps the counts. These tests move every vertex after the graph is built and check that
// what comes out is built from where the vertices are now.

#include "Clusters/PCGExClusterCommon.h"
#include "Data/PCGBasePointData.h"
#include "Elements/PCGExPathfindingFindAllCells.h"
#include "Elements/Paths/PCGExPathToClusters.h"
#include "Fixtures/DreamCityBaselineChain.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "Misc/AutomationTest.h"
#include "Paths/PCGExPathsCommon.h"
#include "Paths/PCGExPathsHelpers.h"
#include "Data/PCGPointArrayData.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityClusterCacheTests
{
	using namespace DreamCityTests;

	/** The four-by-four street grid of the baseline tests, as clusters. */
	FPCGElementRun BuildGridClusters(TArray<TStrongObjectPtr<UObject>>& Keep, const bool bPreBuildFaceEnumerator)
	{
		FPCGDataCollection Roads;
		for (int32 Line = 0; Line < 4; ++Line)
		{
			const double At = Line * 10000.0;
			for (const TPair<FVector, FVector>& Ends : { TPair<FVector, FVector>(FVector(-5000.0, At, 0), FVector(35000.0, At, 0)),
			                                             TPair<FVector, FVector>(FVector(At, -5000.0, 0), FVector(At, 35000.0, 0)) })
			{
				UPCGBasePointData* Path = NewObject<UPCGPointArrayData>();
				Path->SetNumPoints(2);
				TPCGValueRange<FTransform> Transforms = Path->GetTransformValueRange();
				Transforms[0] = FTransform(Ends.Key);
				Transforms[1] = FTransform(Ends.Value);
				PCGExPaths::Helpers::SetClosedLoop(Path, false);
				Keep.Emplace(Path);
				AddInput(Roads, PCGExPaths::Labels::SourcePathsLabel, Path);
			}
		}
		UPCGExPathToClustersSettings* Settings = NewObject<UPCGExPathToClustersSettings>();
		Settings->bFusePaths = true;
		Settings->bFindEdgeEdgeIntersections = true;
		// A performance option: the face enumerator is built once with the graph and cached on the cluster.
		Settings->GraphBuilderDetails.bPreBuildFaceEnumerator = bPreBuildFaceEnumerator;
		Keep.Emplace(Settings);
		return RunPCGElement(Settings, Roads);
	}

	/** Every cell's bounds, sorted, so two runs compare regardless of output order. */
	TArray<FBox2D> CellBounds(const FPCGElementRun& Cells)
	{
		TArray<FBox2D> Result;
		for (const UPCGBasePointData* Path : Cells.PointsOn(PCGExPaths::Labels::OutputPathsLabel))
		{
			FBox2D Box(ForceInit);
			for (const FTransform& Transform : Path->GetConstTransformValueRange())
			{
				Box += FVector2D(Transform.GetLocation());
			}
			Result.Add(Box);
		}
		Result.Sort([](const FBox2D& A, const FBox2D& B) { return A.Min.X < B.Min.X || (A.Min.X == B.Min.X && A.Min.Y < B.Min.Y); });
		return Result;
	}
}

namespace DreamCityClusterCacheTests
{
	using namespace DreamCityTests;
}

namespace DreamCityClusterCacheTests
{
	using namespace DreamCityTests;

	/** Builds the grid, moves every vertex, finds the cells on the moved vertices and the original edges. */
	bool CellsFollowMovedVertices(FAutomationTestBase& Test, const bool bPreBuildFaceEnumerator)
	{
		TArray<TStrongObjectPtr<UObject>> Keep;
		const FPCGElementRun Clusters = BuildGridClusters(Keep, bPreBuildFaceEnumerator);
		if (!Test.TestTrue(TEXT("the grid became clusters"), Clusters.bCompleted))
		{
			return false;
		}

		const FVector Shift(50000.0, 30000.0, 0.0);
		FPCGDataCollection Moved;
		FPCGDataCollection Unmoved;
		for (const FPCGTaggedData& Tagged : Clusters.Output.TaggedData)
		{
			if (Tagged.Pin == PCGExClusters::Labels::OutputEdgesLabel)
			{
				// The edges go on as they are, with the cluster PCGEx bound to them.
				Moved.TaggedData.Add(Tagged);
				Unmoved.TaggedData.Add(Tagged);
			}
			else if (Tagged.Pin == PCGExClusters::Labels::OutputVerticesLabel)
			{
				Unmoved.TaggedData.Add(Tagged);

				// A copy of the vertices, every one of them moved: what any non-PCGEx node that moves points does.
				UPCGBasePointData* Copy = CastChecked<UPCGBasePointData>(StaticDuplicateObject(Tagged.Data.Get(), GetTransientPackage()));
				Keep.Emplace(Copy);
				for (FTransform& Transform : Copy->GetTransformValueRange())
				{
					Transform.AddToTranslation(Shift);
				}
				FPCGTaggedData& MovedTagged = Moved.TaggedData.Add_GetRef(Tagged);
				MovedTagged.Data = Copy;
			}
		}

		UPCGExFindAllCellsSettings* FindCells = NewObject<UPCGExFindAllCellsSettings>();
		Keep.Emplace(FindCells);
		const FPCGElementRun Before = RunPCGElement(FindCells, Unmoved);
		const FPCGElementRun After = RunPCGElement(FindCells, Moved);
		if (!Test.TestTrue(TEXT("both runs finished"), Before.bCompleted && After.bCompleted))
		{
			return false;
		}

		const TArray<FBox2D> BeforeBoxes = CellBounds(Before);
		const TArray<FBox2D> AfterBoxes = CellBounds(After);
		Test.TestEqual(TEXT("nine blocks where the grid was"), BeforeBoxes.Num(), 9);
		if (!Test.TestEqual(TEXT("nine blocks where the grid moved to"), AfterBoxes.Num(), BeforeBoxes.Num()))
		{
			return false;
		}
		for (int32 Index = 0; Index < BeforeBoxes.Num(); ++Index)
		{
			const FVector2D Expected = BeforeBoxes[Index].Min + FVector2D(Shift);
			Test.TestTrue(FString::Printf(TEXT("block %d moved with its vertices"), Index), AfterBoxes[Index].Min.Equals(Expected, 0.01));
		}
		return true;

	}
}

namespace DreamCityClusterCacheTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMovedVerticesTest, "DreamCity.PCGEx.ClusterCache.CellsFollowVerticesMovedAfterTheGraphWasBuilt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMovedVerticesTest::RunTest(const FString& Parameters)
{
	return CellsFollowMovedVertices(*this, /*bPreBuildFaceEnumerator=*/false);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMovedVerticesPrebuiltTest, "DreamCity.PCGEx.ClusterCache.CellsFollowMovedVerticesWithAPrebuiltFaceEnumerator",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMovedVerticesPrebuiltTest::RunTest(const FString& Parameters)
{
	return CellsFollowMovedVertices(*this, /*bPreBuildFaceEnumerator=*/true);
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
