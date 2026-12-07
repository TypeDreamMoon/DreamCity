// Copyright DreamMoon. All Rights Reserved.

// A baked city keeps what its roads took from their classes -- lanes, median, corners, crossings, rank, the yellow line by
// their kerbs -- the side traffic keeps to and the root of its seeds: what reads its streets without its sources, as traffic
// will, has them.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityRoadSurface.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBakeRoadSemanticsTests
{
	const TCHAR* const LeftHandCity = TEXT(R"DCT(city Left(Seed = 11)
{
    Boundary = rect(Size = (300m, 200m));
    Drive = Left;

    network {
        Main = line((-160m, 0m), (160m, 0m), Class = Avenue);
        Side = line((0m, -110m), (0m, 110m), Class = Oneway);
        class Avenue { Width = 20m; Sidewalk = 3m; Lanes = (2, 1); Median = 1m; Corner = 8m; Crossing = 4m; Priority = 4; NoParking = Solid; }
        class Oneway { Lanes = (1, 0); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBakeRoadSemanticsTest, "DreamCity.Project.Bake.ABakedCityKeepsWhatItsRoadsTookFromTheirClasses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBakeRoadSemanticsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityBakeRoadSemanticsTests;
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Left.dct"), LeftHandCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Left.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the city compiles"), City.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	// The classes, as declared.
	const FDreamCityBakedRoadClass* Avenue = Data->FindRoadClass(TEXT("Avenue"));
	const FDreamCityBakedRoadClass* Oneway = Data->FindRoadClass(TEXT("Oneway"));
	if (!TestTrue(TEXT("both classes are kept"), Avenue && Oneway))
	{
		return false;
	}
	TestTrue(TEXT("an avenue's lanes, two the way it is drawn and one back"), Avenue->ForwardLanes == 2 && Avenue->BackwardLanes == 1);
	TestTrue(TEXT("its median, corners, crossings and rank"), FMath::IsNearlyEqual(Avenue->Median, 100.0) && FMath::IsNearlyEqual(Avenue->CornerRadius, 800.0)
		&& FMath::IsNearlyEqual(Avenue->CrossingDepth, 400.0) && Avenue->Rank == 4);
	TestTrue(TEXT("and its widths"), FMath::IsNearlyEqual(Avenue->Width, 2000.0) && FMath::IsNearlyEqual(Avenue->Sidewalk, 300.0));
	TestTrue(TEXT("a one-way street has no lanes back"), Oneway->ForwardLanes == 1 && Oneway->BackwardLanes == 0);
	TestTrue(TEXT("the avenue's unbroken yellow line by its kerbs, and none by the one-way street's"), Avenue->NoParking == uint8(EDreamCityNoParking::Solid)
		&& Oneway->NoParking == uint8(EDreamCityNoParking::None));
	TestNull(TEXT("a class the city does not declare is not found"), Data->FindRoadClass(TEXT("Nothing")));

	// Every road's class is in the table.
	int32 Roads = 0;
	int32 Unknown = 0;
	for (const FDreamCitySubEdge& Edge : Data->Network.SubEdges)
	{
		const FDreamCityParentEdge& Parent = Data->Network.ParentEdges[Edge.ParentIndex];
		if (Parent.Kind == EDreamCityRoadKind::Road)
		{
			++Roads;
			Unknown += Data->FindRoadClass(Edge.Class) ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("each of the %d roads finds its class"), Roads), Roads > 0 && Unknown == 0);

	// The side traffic keeps to, and the seeds' root.
	TestFalse(TEXT("Drive = Left is kept"), Data->bKeepRight);
	TestTrue(TEXT("and the seed root the layout drew from"), Data->SeedRoot != 0 && Data->SeedRoot == Built.Layout.SeedRoot);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
