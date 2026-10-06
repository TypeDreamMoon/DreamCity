// Copyright DreamMoon. All Rights Reserved.

// FDreamCityPCGRunner without the editor: in a commandlet or a game there is no editor world, and the runner
// makes a transient world of its own for the execution source. The editor-world path is the one every baseline
// and PCGEx test already runs through.

#include "Clusters/PCGExClusterCommon.h"
#include "Data/PCGBasePointData.h"
#include "Data/PCGPointArrayData.h"
#include "DreamCityPCGRunner.h"
#include "Elements/Paths/PCGExPathToClusters.h"
#include "Misc/AutomationTest.h"
#include "Paths/PCGExPathsCommon.h"
#include "Paths/PCGExPathsHelpers.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRunnerTransientWorldTest, "DreamCity.Runner.ElementsRunInATransientWorldOfTheRunnersOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRunnerTransientWorldTest::RunTest(const FString& Parameters)
{
	FDreamCityPCGRunner Runner(FDreamCityPCGRunner::EWorldSource::Transient);
	TestTrue(TEXT("the runner made a world of its own"), Runner.UsesTransientWorld());

	// Two crossing paths, fused twice through the same runner.
	TArray<TStrongObjectPtr<UPCGBasePointData>> Keep;
	FPCGDataCollection Inputs;
	for (const TPair<FVector, FVector>& Ends : { TPair<FVector, FVector>(FVector(-100, 0, 0), FVector(100, 0, 0)), TPair<FVector, FVector>(FVector(0, -100, 0), FVector(0, 100, 0)) })
	{
		UPCGBasePointData* Path = NewObject<UPCGPointArrayData>();
		Path->SetNumPoints(2);
		TPCGValueRange<FTransform> Transforms = Path->GetTransformValueRange();
		Transforms[0] = FTransform(Ends.Key);
		Transforms[1] = FTransform(Ends.Value);
		PCGExPaths::Helpers::SetClosedLoop(Path, false);
		Keep.Emplace(Path);
		FDreamCityPCGRunner::AddInput(Inputs, PCGExPaths::Labels::SourcePathsLabel, Path);
	}
	const TStrongObjectPtr<UPCGExPathToClustersSettings> Settings(NewObject<UPCGExPathToClustersSettings>());
	Settings->bFusePaths = true;
	Settings->bFindEdgeEdgeIntersections = true;
	for (int32 Run = 0; Run < 2; ++Run)
	{
		const FDreamCityPCGRun Result = Runner.Run(Settings.Get(), Inputs);
		TestTrue(TEXT("Path : To Clusters finished"), Result.bCompleted);
		const TArray<const UPCGBasePointData*> Vertices = Result.PointsOn(PCGExClusters::Labels::OutputVerticesLabel);
		if (TestEqual(TEXT("one fused vertex set"), Vertices.Num(), 1))
		{
			TestEqual(TEXT("four ends and the crossing"), Vertices[0]->GetNumPoints(), 5);
		}
		TestEqual(TEXT("four edges"), Result.PointsOn(PCGExClusters::Labels::OutputEdgesLabel).Num() > 0 ? Result.PointsOn(PCGExClusters::Labels::OutputEdgesLabel)[0]->GetNumPoints() : 0, 4);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
