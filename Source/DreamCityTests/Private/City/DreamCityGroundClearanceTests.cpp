// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDctCompiler.h"
#include "DreamCityProject.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGroundClearanceTests
{
	class FFlatGround final : public IDreamCityGround
	{
	public:
		explicit FFlatGround(const double InZ, const bool bInPresent = true)
			: Z(InZ), bPresent(bInPresent)
		{
		}

		virtual bool Height(const FVector2D& Point, double& OutZ) const override
		{
			OutZ = Z;
			return bPresent;
		}

	private:
		double Z;
		bool bPresent;
	};

	const TCHAR* const Source = TEXT(R"DCT(city C {
		Ground = Project(Actor = "Terrain");
		Boundary = rect(Size = (100m, 100m));
		network {
			class Road { Width = 10m; Sidewalk = 0m; }
			Main = line((-50m, 0m), (50m, 0m), Class = Road);
			Bridge = line((-40m, -25m, 10m), (40m, -25m, 10m), Class = Road, Level = 1);
			Higher = line((-40m, -25m, 15m), (40m, -25m, 15m), Class = Road, Level = 2);
		}
		district All { Fill = none; Lots = whole; }
	})DCT");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundClearanceTest, "DreamCity.City.Project.ClearanceTracksTheProjectedLotBase",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundClearanceTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityGroundClearanceTests;
	// The ground under a raised road is kept open, so no lot lies below the bridges but a landmark, which stands where it is put.
	const FString Hall = FString(Source).Replace(TEXT("district All { Fill = none; Lots = whole; }"),
		TEXT("district All { Fill = none; Lots = whole; } landmark Hall { Footprint = rect(Size = (10m, 10m), Center = (0m, -25m)); Height = 6m; }"));
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Hall);
	if (!TestFalse(TEXT("the city compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	FDreamCityCompiledCity City;
	City.Definition = Compiled.City;
	for (const double GroundZ : { -500.0, 0.0, 500.0, 1200.0 })
	{
		const FFlatGround Ground(GroundZ);
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, &Ground);
		TestFalse(TEXT("the projected layout builds"), Built.Layout.HasErrors());
		int32 Sheltered = 0;
		int32 Open = 0;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			TestEqual(TEXT("the lot stands on the projected ground"), Lot.BaseZ, GroundZ);
			if (const double* Clearance = Lot.Values.Find(DreamCity::LotValues::Clearance))
			{
				++Sheltered;
				TestEqual(TEXT("clearance follows the lowest bridge above the new base"), *Clearance, 1000.0 - GroundZ, 0.01);
			}
			else
			{
				++Open;
			}
		}
		TestEqual(TEXT("the landmark below both bridges is the lot checked"), Sheltered, 1);
		TestTrue(TEXT("a lot without a bridge keeps no clearance"), Open > 0);
		for (const FDreamCitySubEdge& Edge : Built.Layout.Network.SubEdges)
		{
			if (Edge.Layer > 0)
			{
				for (const FVector& Point : Edge.Points)
				{
					TestEqual(TEXT("raised roads keep their absolute heights"), Point.Z, Edge.Layer == 1 ? 1000.0 : 1500.0);
				}
			}
		}
	}
	const FFlatGround Missing(500.0, false);
	const FDreamCityBuiltCity WithoutGround = DreamCity::Project::BuildCity(City, nullptr, &Missing);
	for (const FDreamCityLot& Lot : WithoutGround.Layout.Lots)
	{
		TestEqual(TEXT("missing ground leaves the base alone"), Lot.BaseZ, 0.0);
		if (const double* Clearance = Lot.Values.Find(DreamCity::LotValues::Clearance))
		{
			TestEqual(TEXT("missing ground leaves clearance alone"), *Clearance, 1000.0, 0.01);
		}
	}
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundHeightInputsTest, "DreamCity.City.Project.HeightExpressionsReadProjectedClearance",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundHeightInputsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityGroundClearanceTests;
	const FString Heights = FString(Source).Replace(TEXT("district All { Fill = none; Lots = whole; }"), TEXT(R"DCT(
		district All {
			Fill = none;
			Lots = subdivide(Frontage = 10m .. 15m, MaxDepth = 40m, MinArea = 20m2);
			Party = Shared;
			Height = clamp(lot.clearance - 1m, 2m, 8m);
		}
		landmark Hall {
			Footprint = rect(Size = (10m, 10m), Center = (0m, -25m, 2m));
			Height = min(7m, max(2m, lot.clearance - 2m));
		}
	)DCT"));
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Heights);
	if (!TestFalse(TEXT("the height expressions compile"), Compiled.HasErrors()))
	{
		return false;
	}
	FDreamCityCompiledCity City;
	City.Definition = Compiled.City;
	const FFlatGround Raised(500.0);
	const FFlatGround Lowered(-500.0);
	const IDreamCityGround* Grounds[] = { nullptr, &Raised, &Lowered };
	for (const IDreamCityGround* Ground : Grounds)
	{
		const double Base = Ground == &Raised ? 500.0 : Ground == &Lowered ? -500.0 : 0.0;
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, Ground);
		TestFalse(TEXT("the city with height expressions builds"), Built.Layout.HasErrors());
		int32 Landmarks = 0;
		int32 Sheltered = 0;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			const bool bLandmark = Lot.Values.FindRef(DreamCity::LotValues::Landmark) != 0;
			const double ExpectedBase = bLandmark && !Ground ? 200.0 : Base;
			Landmarks += bLandmark ? 1 : 0;
			const double* Clearance = Lot.Values.Find(DreamCity::LotValues::Clearance);
			if (Clearance)
			{
				TestEqual(TEXT("the expression's clearance input is relative to the final base"), *Clearance, 1000.0 - ExpectedBase, 0.01);
				Sheltered += bLandmark ? 0 : 1;
			}
			const double Room = Clearance ? *Clearance : 0.0;
			const double Expected = bLandmark ? FMath::Clamp(Room - 200.0, 200.0, 700.0) : FMath::Clamp(Room - 100.0, 200.0, 800.0);
			TestEqual(TEXT("each lot is projected before its height is drawn"), Lot.BaseZ, ExpectedBase);
			const double* Height = Lot.Values.Find(DreamCity::LotValues::Height);
			if (TestNotNull(bLandmark ? TEXT("landmark height") : TEXT("district height"), Height))
			{
				TestEqual(TEXT("the nonlinear height expression uses the final clearance"), *Height, Expected, 0.01);
			}
			for (const FDreamCityLotEdge& Edge : Lot.Edges)
			{
				if (Edge.Category != EDreamCityEdgeCategory::Party)
				{
					continue;
				}
				const int32 OtherIndex = Built.Layout.FindLot(Edge.Neighbor);
				if (!TestTrue(TEXT("a shared wall has its neighbour"), OtherIndex != INDEX_NONE))
				{
					continue;
				}
				const FDreamCityLot& Other = Built.Layout.Lots[OtherIndex];
				const double OtherRoom = Other.Values.FindRef(DreamCity::LotValues::Clearance);
				const double OtherHeight = Other.Values.FindRef(DreamCity::LotValues::Landmark) != 0
					? FMath::Clamp(OtherRoom - 200.0, 200.0, 700.0) : FMath::Clamp(OtherRoom - 100.0, 200.0, 800.0);
				const double Bottom = FMath::Max(Lot.BaseZ, Other.BaseZ);
				const double Top = FMath::Min(Lot.BaseZ + Expected, Other.BaseZ + OtherHeight);
				TestEqual(TEXT("shared walls start at the higher projected base"), Edge.PartyBottom, Top > Bottom ? Bottom - Lot.BaseZ : 0.0, 0.01);
				TestEqual(TEXT("shared walls end at the lower newly evaluated roof"), Edge.PartyTop, Top > Bottom ? Top - Lot.BaseZ : 0.0, 0.01);
			}
		}
		TestEqual(TEXT("the landmark is checked"), Landmarks, 1);
		TestEqual(TEXT("no ordinary lot stands below the bridge: the ground under it is kept open"), Sheltered, 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWallGroundInputsTest, "DreamCity.City.Project.WallGrammarLotsUseTheGroundCallback",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWallGroundInputsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityGroundClearanceTests;
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(TEXT(R"DCT(city C {
		Ground = Project(Actor = "Terrain");
		Boundary = rect((100m, 100m));
		network {
			class Road { Width = 10m; Sidewalk = 0m; }
			Main = line((-50m, 0m), (50m, 0m), Class = Road);
			Walls = wall(line((0m, -40m), (0m, 40m)), Width = 4m, Height = 9m,
				Gates = Road, Grammar = TownWall, Towers = every(20m));
		}
		district All { Fill = none; Lots = whole; }
	})DCT"));
	if (!TestFalse(TEXT("the walled city compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	FDreamCityCompiledCity City;
	City.Definition = Compiled.City;
	const FFlatGround Ground(500.0);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, &Ground);
	TestFalse(TEXT("the walled city builds"), Built.Layout.HasErrors());
	int32 Walls = 0;
	int32 Towers = 0;
	int32 Gates = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		TestEqual(TEXT("all lots, including late wall lots, stand on ground"), Lot.BaseZ, 500.0);
		Walls += Lot.Values.FindRef(DreamCity::LotValues::Wall) != 0 ? 1 : 0;
		Towers += Lot.Values.FindRef(DreamCity::LotValues::Tower) != 0 ? 1 : 0;
		Gates += Lot.Values.FindRef(DreamCity::LotValues::Gate) != 0 ? 1 : 0;
	}
	TestTrue(TEXT("wall stretches are checked"), Walls > 0);
	TestTrue(TEXT("towers are checked"), Towers > 0);
	TestTrue(TEXT("gatehouses are checked"), Gates > 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
