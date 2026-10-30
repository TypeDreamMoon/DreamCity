// Copyright DreamMoon. All Rights Reserved.

// A crossing is painted as a zebra: bars along the road across its carriageway, laid on the carriageway's own triangles, so
// where the road climbs one way and leans another the bars still lie above it, all of them.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityRoadPaint.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrossingTests
{
	/** The height of a surface's triangle under a point, and whether one is. */
	bool HeightUnder(const FDreamCitySurfaceMesh& Surface, const FVector2D& Point, double& OutZ)
	{
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector A(Surface.Positions[Surface.Indices[Index]]);
			const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
			const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
			const double Area = (B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X);
			if (FMath::Abs(Area) < 1e-6)
			{
				continue;
			}
			const double U = ((B.X - Point.X) * (C.Y - Point.Y) - (B.Y - Point.Y) * (C.X - Point.X)) / Area;
			const double V = ((C.X - Point.X) * (A.Y - Point.Y) - (C.Y - Point.Y) * (A.X - Point.X)) / Area;
			const double W = 1.0 - U - V;
			if (U >= -1e-6 && V >= -1e-6 && W >= -1e-6)
			{
				OutZ = U * A.Z + V * B.Z + W * C.Z;
				return true;
			}
		}
		return false;
	}
}

using namespace DreamCityCrossingTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZebraTest, "DreamCity.Streets.Crossing.ACrossingIsBarsAboveItsCarriagewayOnAHill",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZebraTest::RunTest(const FString& Parameters)
{
	// Two streets crossing on a hillside that rises to the north-east, one of them bending as it climbs.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city Slope(Seed = 11)
{
    Boundary = rect(Size = (300m, 300m));
    area Hill = circle(Radius = 5m, Center = (260m, 300m), Segments = 8);
    Ground = Height(40m - dist(Hill) * 0.09);

    network {
        Along  = line((-140m, -10m), (0m, 0m), (140m, 25m), Class = Street);
        Across = line((0m, -140m), (0m, 140m), Class = Street);
        class Street { Width = 10m; Sidewalk = 3m; Crossing = 3m; Corner = 6m; }
    }

    district Town {
        Fill = none;
    }
}
)DCT"));
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(City, Surfaces);
	DreamCity::RoadPaint::Lay(Surfaces);
	const FDreamCitySurfaceMesh* Crossing = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Crossing; });
	const FDreamCitySurfaceMesh* Carriageway = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; });
	if (!TestNotNull(TEXT("crossings"), Crossing) || !TestNotNull(TEXT("a carriageway"), Carriageway))
	{
		return false;
	}
	// Four crossings round the junction, 10 m of carriageway each: ten bars of 45 cm 45 cm apart, two triangles a bar at least.
	TestTrue(FString::Printf(TEXT("each crossing is bars (%d triangles)"), Crossing->Indices.Num() / 3), Crossing->Indices.Num() / 3 >= 4 * 10 * 2);
	int32 Over = 0;
	int32 Under = 0;
	double Lowest = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index + 2 < Crossing->Indices.Num(); Index += 3)
	{
		// Each triangle's middle, and its corners pulled a little towards it.
		const FVector A(Crossing->Positions[Crossing->Indices[Index]]);
		const FVector B(Crossing->Positions[Crossing->Indices[Index + 1]]);
		const FVector C(Crossing->Positions[Crossing->Indices[Index + 2]]);
		const FVector Middle = (A + B + C) / 3.0;
		for (const FVector& Point : { Middle, FMath::Lerp(A, Middle, 0.05), FMath::Lerp(B, Middle, 0.05), FMath::Lerp(C, Middle, 0.05) })
		{
			double Z = 0;
			if (HeightUnder(*Carriageway, FVector2D(Point), Z))
			{
				++Over;
				Lowest = FMath::Min(Lowest, Point.Z - Z);
				Under += Point.Z - Z < DreamCity::RoadPaint::Lift * 0.5 ? 1 : 0;
			}
		}
	}
	TestTrue(TEXT("the bars lie over the carriageway"), Over > 100);
	TestEqual(FString::Printf(TEXT("and above it everywhere (least %.2f cm)"), Lowest), Under, 0);
	TestTrue(FString::Printf(TEXT("by the paint's lift (least %.2f cm)"), Lowest), FMath::IsNearlyEqual(Lowest, DreamCity::RoadPaint::Lift, 0.1));
	return true;
}

#endif
