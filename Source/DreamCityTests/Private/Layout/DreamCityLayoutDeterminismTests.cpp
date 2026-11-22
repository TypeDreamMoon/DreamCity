// Copyright DreamMoon. All Rights Reserved.

// The same input gives the same layout to the bit, identities included, and it does not matter which world
// runs PCGEx's elements.

#include "DreamCityIdentitySidecar.h"
#include "DreamCityLayout.h"
#include "DreamCityPCGRunner.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutDeterminismTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutTenRunsTest, "DreamCity.Layout.Determinism.TenRunsAgreeToTheBitIdentitiesIncluded",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutTenRunsTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayoutInput Input = MixedInput();
	const FDreamCityLayout First = RunLayout(*this, Input);
	const FString Reference = LayoutToJson(First, 0);
	const FString ReferenceSidecar = DreamCity::WriteIdentitySidecar(First.City, First.Identities);
	AddInfo(FString::Printf(TEXT("%d nodes, %d sub-edges, %d blocks, %d lots, %d identities"), First.Network.Nodes.Num(), First.Network.SubEdges.Num(),
		First.Blocks.Num(), First.Lots.Num(), First.Identities.Num()));
	TestTrue(TEXT("a city of some size"), First.Blocks.Num() > 20 && First.Lots.Num() > 100);

	for (int32 Run = 1; Run < 10; ++Run)
	{
		const FDreamCityLayout Again = DreamCity::BuildLayout(Input);
		const FString Text = LayoutToJson(Again, 0);
		if (Text != Reference)
		{
			AddError(FString::Printf(TEXT("Run %d differs from run 0 at %s"), Run, *FirstDifference(Reference, Text)));
			return false;
		}
		const FString Sidecar = DreamCity::WriteIdentitySidecar(Again.City, Again.Identities);
		if (Sidecar != ReferenceSidecar)
		{
			AddError(FString::Printf(TEXT("Run %d's identities differ from run 0's at %s"), Run, *FirstDifference(ReferenceSidecar, Sidecar)));
			return false;
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutTransientWorldTest, "DreamCity.Layout.Determinism.ATransientWorldGivesTheSameLayoutAsTheEditors",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutTransientWorldTest::RunTest(const FString& Parameters)
{
	FDreamCityPCGRunner Runner(FDreamCityPCGRunner::EWorldSource::Transient);
	const FDreamCityLayoutInput Input = MixedInput();
	const FDreamCityLayout Transient = DreamCity::BuildLayout(Input, &Runner);
	const FDreamCityLayout Editor = DreamCity::BuildLayout(Input);
	TestTrue(TEXT("both completed"), Transient.bCompleted && Editor.bCompleted);
	const FString A = LayoutToJson(Transient, 0);
	const FString B = LayoutToJson(Editor, 0);
	TestTrue(FString::Printf(TEXT("the same layout to the bit %s"), *FirstDifference(A, B)), A == B);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
