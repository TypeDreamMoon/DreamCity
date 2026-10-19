// Copyright DreamMoon. All Rights Reserved.

// How a surface's faces are textured: one lying flat by where it is, one standing up -- a wall, a riser -- as it stands,
// across it level and down it upright, so a pattern on a retaining wall runs along the wall and not up it.

#include "DreamCityData.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySurfaceUVTest, "DreamCity.Streets.Surfaces.AStandingFaceIsTexturedLevelAndUpright",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySurfaceUVTest::RunTest(const FString& Parameters)
{
	// A wall 4 m long and 2 m high, facing south, and one facing east.
	for (const FVector& Facing : { FVector(0.0, -1.0, 0.0), FVector(1.0, 0.0, 0.0) })
	{
		const FVector Along = FVector::CrossProduct(Facing, FVector::UpVector);
		const FVector Base(1000.0, 2000.0, 300.0);
		FDreamCitySurfaceMesh Mesh;
		Mesh.AddPolygon({ Base, Base + Along * 400.0, Base + Along * 400.0 + FVector(0.0, 0.0, 200.0), Base + FVector(0.0, 0.0, 200.0) }, Facing);
		if (!TestEqual(TEXT("four corners"), Mesh.UVs.Num(), 4))
		{
			return false;
		}
		const FVector2f Bottom = Mesh.UVs[1] - Mesh.UVs[0];
		const FVector2f Side = Mesh.UVs[2] - Mesh.UVs[1];
		TestTrue(FString::Printf(TEXT("along its foot, across it, left to right (%.0f, %.0f)"), Bottom.X, Bottom.Y), FMath::IsNearlyEqual(Bottom.X, 400.0, 0.01) && FMath::IsNearlyZero(Bottom.Y, 0.01));
		TestTrue(FString::Printf(TEXT("up its side, up the texture (%.0f, %.0f)"), Side.X, Side.Y), FMath::IsNearlyZero(Side.X, 0.01) && FMath::IsNearlyEqual(Side.Y, -200.0, 0.01));
	}
	// One lying flat is textured by where it lies.
	FDreamCitySurfaceMesh Floor;
	Floor.AddPolygon({ FVector(0.0, 0.0, 0.0), FVector(100.0, 0.0, 0.0), FVector(100.0, 100.0, 0.0), FVector(0.0, 100.0, 0.0) }, FVector::UpVector);
	TestTrue(TEXT("a floor by where it lies"), Floor.UVs.Num() == 4 && FVector2f::Distance(Floor.UVs[0], Floor.UVs[2]) > 140.0);
	return true;
}

#endif
