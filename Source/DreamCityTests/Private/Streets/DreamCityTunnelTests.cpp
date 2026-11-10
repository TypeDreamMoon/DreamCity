// Copyright DreamMoon. All Rights Reserved.

// Sunken roads: a road that dips under a street is open to the sky between walls where it is shallow, covered over -- a
// tunnel, walls and a roof -- where it is deep, with a portal over each mouth; the ground and the lots keep off where it is
// open, and the land over the tunnel is the block's.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTunnelTests
{
	using namespace DreamCityTests;

	// A street along X, and a road on level -1 along Y that comes down from the ground to 8 m below it, passes under the
	// street, and comes back up.
	const TCHAR* const TunnelCity = TEXT(R"DCT(city Dip(Seed = 17)
{
    Boundary = rect(Size = (700m, 700m));

    network {
        Main  = line((-340m, 0m), (340m, 0m), Class = Street);
        Under = line((0m, -300m, 0m), (0m, -200m, 0m), (0m, -100m, -8m), (0m, 100m, -8m), (0m, 200m, 0m), (0m, 300m, 0m), Class = Sunk, Level = -1);
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
        class Sunk   { Width = 8m; Sidewalk = 0m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 30m);
    }
}
)DCT");

	const FDreamCitySurfaceMesh* SurfaceOf(const UDreamCityData& Data, const EDreamCitySurfaceKind Kind)
	{
		return Data.Surfaces.FindByPredicate([Kind](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == Kind; });
	}

	/** Whether a surface covers a point in plan. */
	bool Covers(const FDreamCitySurfaceMesh& Surface, const FVector2D& Point)
	{
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector2D A(Surface.Positions[Surface.Indices[Index]].X, Surface.Positions[Surface.Indices[Index]].Y);
			const FVector2D B(Surface.Positions[Surface.Indices[Index + 1]].X, Surface.Positions[Surface.Indices[Index + 1]].Y);
			const FVector2D C(Surface.Positions[Surface.Indices[Index + 2]].X, Surface.Positions[Surface.Indices[Index + 2]].Y);
			const double D1 = FVector2D::CrossProduct(B - A, Point - A);
			const double D2 = FVector2D::CrossProduct(C - B, Point - B);
			const double D3 = FVector2D::CrossProduct(A - C, Point - C);
			if ((D1 >= 0 && D2 >= 0 && D3 >= 0) || (D1 <= 0 && D2 <= 0 && D3 <= 0))
			{
				return true;
			}
		}
		return false;
	}
}

using namespace DreamCityTunnelTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTunnelTest, "DreamCity.Streets.Tunnel.ASunkenRoadIsOpenBetweenWallsWhereShallowAndCoveredWhereDeep",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTunnelTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Dip.dct"), TunnelCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Dip.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	const FDreamCitySurfaceMesh* Tunnel = SurfaceOf(*Data, EDreamCitySurfaceKind::Tunnel);
	if (!TestNotNull(TEXT("the sunken road is baked with walls and a roof"), Tunnel))
	{
		return true;
	}
	// The roof's underside, 5.5 m over the road where it runs 8 m down; and the portals and the open walls up to the ground.
	double Lowest = TNumericLimits<double>::Max();
	double Highest = TNumericLimits<double>::Lowest();
	bool bRoof = false;
	for (const FVector3f& Point : Tunnel->Positions)
	{
		Lowest = FMath::Min<double>(Lowest, Point.Z);
		Highest = FMath::Max<double>(Highest, Point.Z);
		bRoof |= FMath::IsNearlyEqual(Point.Z, -800.0f + DreamCity::TunnelHeadroom, 2.0f) && FMath::Abs(Point.Y) <= 10100.0f;
	}
	TestTrue(TEXT("a roof over the tunnel, its headroom over the road"), bRoof);
	// Lamps along the middle of its roof, giving light of their own.
	const FDreamCitySurfaceMesh* Lamps = SurfaceOf(*Data, EDreamCitySurfaceKind::Lamp);
	if (TestNotNull(TEXT("lamps in the tunnel"), Lamps))
	{
		int32 Hanging = 0;
		int32 Aside = 0;
		for (const FVector3f& Point : Lamps->Positions)
		{
			Hanging += FMath::IsNearlyEqual(Point.Z, -800.0f + DreamCity::TunnelHeadroom - DreamCity::LampDrop, 2.0f) ? 1 : 0;
			Aside += FMath::Abs(Point.X) > 100.0f ? 1 : 0;
		}
		TestTrue(TEXT("hanging under its roof where it runs level"), Hanging >= 8);
		TestEqual(TEXT("along its middle"), Aside, 0);
		TestEqual(TEXT("of the plugin's lamp material"), DreamCity::SurfaceMaterialPath(*Lamps), FString(TEXT("/DreamCity/Materials/Streets/MI_Lamp")));
	}
	TestTrue(FString::Printf(TEXT("from the road's surface (%.0f cm)"), Lowest), Lowest <= -790.0);
	TestTrue(FString::Printf(TEXT("up to the ground (%.0f cm)"), Highest), Highest >= -10.0);

	// Where it is open to the sky the ground and the lots keep off; over the tunnel the land is the block's.
	const FDreamCitySurfaceMesh* Ground = SurfaceOf(*Data, EDreamCitySurfaceKind::Ground);
	if (TestNotNull(TEXT("the ground"), Ground))
	{
		TestFalse(TEXT("no ground over the cutting"), Covers(*Ground, FVector2D(0.0, -15000.0)));
		TestTrue(TEXT("the ground over the tunnel"), Covers(*Ground, FVector2D(0.0, -5000.0)));
		TestTrue(TEXT("and beside the cutting"), Covers(*Ground, FVector2D(2000.0, -15000.0)));

		// Where it is open, each wall's coping runs out to where the ground is cut, 50 cm out from the road's edge, and the
		// ground meets it there, level: no gap between them to see down through, up to the tunnel's mouth.
		int32 Met = 0;
		int32 Apart = 0;
		double Land = 0;
		for (const FVector3f& Point : Ground->Positions)
		{
			if (FMath::Abs(FMath::Abs(Point.X) - 450.0f) > 1.0f || Point.Y < -18000.0f || Point.Y > -11000.0f)
			{
				continue;
			}
			Land = Point.Z;
			const bool bMet = Tunnel->Positions.ContainsByPredicate([&Point](const FVector3f& Corner)
			{
				return FMath::Abs(Corner.X - Point.X) < 1.0f && FMath::Abs(Corner.Y - Point.Y) < 1.0f && FMath::Abs(Corner.Z - Point.Z) < 1.0f;
			});
			++(bMet ? Met : Apart);
		}
		TestTrue(TEXT("the ground meets the walls' coping where it is cut"), Met > 0);
		TestEqual(TEXT("and nowhere stands apart from it"), Apart, 0);
		// A railing along the coping where the wall drops to the road.
		int32 Railing = 0;
		for (const FVector3f& Corner : Tunnel->Positions)
		{
			Railing += FMath::Abs(Corner.X) > 399.0f && FMath::Abs(Corner.X) < 426.0f && Corner.Y > -18000.0f && Corner.Y < -13000.0f && Corner.Z > Land + 100.0 ? 1 : 0;
		}
		TestTrue(TEXT("a railing along the top of the walls"), Railing > 0);
	}
	const auto LotAt = [&Built](const FVector2D& Point)
	{
		return Built.Layout.Lots.ContainsByPredicate([&Point](const FDreamCityLot& Lot)
		{
			int32 Crossings = 0;
			const TArray<FVector2D>& Ring = Lot.Polygon;
			for (int32 Index = 0, Prev = Ring.Num() - 1; Index < Ring.Num(); Prev = Index++)
			{
				if ((Ring[Index].Y > Point.Y) != (Ring[Prev].Y > Point.Y)
					&& Point.X < (Ring[Prev].X - Ring[Index].X) * (Point.Y - Ring[Index].Y) / (Ring[Prev].Y - Ring[Index].Y) + Ring[Index].X)
				{
					++Crossings;
				}
			}
			return Crossings % 2 == 1;
		});
	};
	TestFalse(TEXT("no lot over the cutting"), LotAt(FVector2D(0.0, -15000.0)));
	TestTrue(TEXT("lots beside it"), LotAt(FVector2D(3000.0, -15000.0)) || LotAt(FVector2D(-3000.0, -15000.0)));

	// Nowhere in the city a hole, nor a step nothing stands across.
	const FDreamCitySeams Seams = DreamCity::FindSeams(Data->Surfaces, { FVector2D(-35000.0, -35000.0), FVector2D(35000.0, -35000.0), FVector2D(35000.0, 35000.0), FVector2D(-35000.0, 35000.0) });
	TestEqual(TEXT("no hole"), Seams.Holes.Num(), 0);
	TestEqual(TEXT("no open step"), Seams.Steps.Num(), 0);
	for (int32 Index = 0; Index < Seams.Steps.Num() && Index < 5; ++Index)
	{
		AddInfo(FString::Printf(TEXT("a step at %s, %.0f cm"), *Seams.Steps[Index].ToString(), Seams.Drops[Index]));
	}
	for (int32 Index = 0; Index < Seams.Holes.Num() && Index < 5; ++Index)
	{
		AddInfo(FString::Printf(TEXT("a hole at %s"), *Seams.Holes[Index].ToString()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHillTunnelTest, "DreamCity.Streets.Tunnel.AStraightRoadThroughAHillIsMeasuredAlongItsLength",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityHillTunnelTest::RunTest(const FString& Parameters)
{
	// A hill 22 m over its middle, falling to the ground 190 m out; a road on level -1 straight through it, drawn by its ends
	// and its middle alone, 2 m down there.
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Hill.dct"), TEXT(R"DCT(city Hill(Seed = 23)
{
    Boundary = rect(Size = (600m, 300m));
    area Peak = circle(Radius = 40m, Segments = 32);
    Ground = Height(clamp(30m - dist(Peak) * 0.2, 0m, 30m));

    network {
        West  = line((-300m, 0m), (-250m, 0m), Class = Way);
        Bore  = line((-250m, 0m, 0m), (0m, 0m, -2m), (250m, 0m, 0m), Class = Way, Level = -1);
        East  = line((250m, 0m), (300m, 0m), Class = Way);
        North = line((-300m, 100m), (300m, 100m), Class = Way);
        South = line((-300m, -100m), (300m, -100m), Class = Way);
        class Way { Width = 10m; Sidewalk = 0m; Lanes = (1, 1); }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 30m);
    }
}
)DCT"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Hill.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Tunnel = SurfaceOf(*Data, EDreamCitySurfaceKind::Tunnel);
	const FDreamCitySurfaceMesh* Land = SurfaceOf(*Data, EDreamCitySurfaceKind::Ground);
	if (!TestNotNull(TEXT("what it runs between"), Tunnel) || !TestNotNull(TEXT("the land"), Land))
	{
		return true;
	}
	int32 Roof = 0;
	int32 TallOverTheMiddle = 0;
	for (const FVector3f& Point : Tunnel->Positions)
	{
		Roof += FMath::Abs(Point.X) < 2000.0f && FMath::IsNearlyEqual(Point.Z, 350.0f, 30.0f) ? 1 : 0;
		TallOverTheMiddle += FMath::Abs(Point.X) < 10000.0f && Point.Z > 1000.0f ? 1 : 0;
	}
	TestTrue(TEXT("covered over its middle, a roof 5.5 m over it"), Roof > 0);
	TestEqual(TEXT("its mouths out where the hill is low, not over its middle"), TallOverTheMiddle, 0);
	TestTrue(TEXT("the land over its middle"), Covers(*Land, FVector2D(0.0, 0.0)) && Covers(*Land, FVector2D(10000.0, 0.0)));
	TestFalse(TEXT("and open where it comes out"), Covers(*Land, FVector2D(18000.0, 0.0)));
	return true;
}

#endif
