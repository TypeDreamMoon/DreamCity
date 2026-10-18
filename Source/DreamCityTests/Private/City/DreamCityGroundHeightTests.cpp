// Copyright DreamMoon. All Rights Reserved.

// Ground the .dct gives as an expression: the streets on the ground lie on it, each lot stands at the lowest of it under its
// corners, the layout keeps it as a grid, the land is baked over it point by point within each block and not flat across it,
// and a raised road's piers stand on it.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGroundHeightTests
{
	using namespace DreamCityTests;

	const TCHAR* const HillCity = TEXT(R"DCT(city Hills(Seed = 18)
{
    Boundary = rect(Size = (400m, 400m));
    Ground = Height(20m * noise(250m, 2) + 10m * center);

    network {
        Main  = line((-210m, 0m), (210m, 0m), Class = Street);
        Cross = line((0m, -210m), (0m, 210m), Class = Street);
        Deck  = line((-190m, 100m, 45m), (190m, 100m, 45m), Class = Viaduct, Level = 1);
        class Street  { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 3m; }
        class Viaduct { Width = 10m; Sidewalk = 0m; Lanes = (1, 1); Piers = 30m; }
    }

    district Town {
        Fill = grid(Cell = (60m, 60m), Class = Street);
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Height = 10m;
    }
}
)DCT");
}

using namespace DreamCityGroundHeightTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundHeightTest, "DreamCity.City.Ground.ACityStandsOnTheHeightItsDctGives",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundHeightTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Hills.dct"), HillCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Hills.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityGroundField Field(City.Definition);
	if (!TestTrue(TEXT("the ground is an expression"), Field.IsSet()))
	{
		return true;
	}
	double Lowest = TNumericLimits<double>::Max();
	double Highest = TNumericLimits<double>::Lowest();
	for (int32 Step = 0; Step < 21; ++Step)
	{
		const double Z = Field.At(FVector2D(-20000.0 + Step * 2000.0, -15000.0 + Step * 1500.0));
		Lowest = FMath::Min(Lowest, Z);
		Highest = FMath::Max(Highest, Z);
	}
	TestTrue(FString::Printf(TEXT("it rises and falls (%.0f to %.0f cm)"), Lowest, Highest), Highest - Lowest > 300.0);
	TestEqual(TEXT("the same place is always as high"), Field.At(FVector2D(1234.0, -5678.0)), Field.At(FVector2D(1234.0, -5678.0)));

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestTrue(TEXT("it is built on the ground"), Built.bOnGround);
	int32 Off = 0;
	for (const FDreamCityNode& Node : Built.Layout.Network.Nodes)
	{
		Off += Node.Layer == 0 && FMath::Abs(Node.Position.Z - Field.At(FVector2D(Node.Position))) > 1.0 ? 1 : 0;
	}
	TestEqual(TEXT("every node on the ground lies on it"), Off, 0);
	int32 Floating = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		double Under = TNumericLimits<double>::Max();
		for (const FVector2D& Corner : Lot.Polygon)
		{
			Under = FMath::Min(Under, Field.At(Corner));
		}
		Floating += FMath::Abs(Lot.BaseZ - Under) > 1.0 ? 1 : 0;
	}
	TestTrue(TEXT("there are lots"), Built.Layout.Lots.Num() > 10);
	TestEqual(TEXT("each lot stands at the lowest of the ground under its corners"), Floating, 0);
	const FDreamCityGroundGrid& Grid = Built.Layout.Ground;
	if (TestTrue(TEXT("the layout keeps the ground as a grid"), Grid.IsSet()))
	{
		TestEqual(TEXT("its samples are the ground's"), Grid.At(Grid.Origin + FVector2D(Grid.Cell * 7, Grid.Cell * 9)), Field.At(Grid.Origin + FVector2D(Grid.Cell * 7, Grid.Cell * 9)), 0.5);
	}

	// Baked, the land follows it within each block.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Land = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Ground; });
	if (TestNotNull(TEXT("the land is drawn"), Land))
	{
		int32 Wrong = 0;
		for (const FVector3f& Point : Land->Positions)
		{
			Wrong += FMath::Abs(Point.Z - Grid.At(FVector2D(Point.X, Point.Y))) > 10.0 ? 1 : 0;
		}
		TestEqual(TEXT("every point of it on the ground"), Wrong, 0);
		int32 Outline = 0;
		for (const FDreamCityBlock& Block : Built.Layout.Blocks)
		{
			for (const FDreamCityArea& Area : Block.Shape)
			{
				Outline += Area.Outer.Points.Num();
			}
		}
		TestTrue(FString::Printf(TEXT("with points within the blocks, not only round them (%d against %d)"), Land->Positions.Num(), Outline), Land->Positions.Num() > 3 * Outline);
	}
	int32 Piers = 0;
	int32 Sunk = 0;
	for (const FDreamCityPier& Pier : DreamCity::PlacePiers(Built.Layout))
	{
		++Piers;
		Sunk += FMath::Abs(Pier.Foot.Z - Grid.At(FVector2D(Pier.Foot))) > 1.0 ? 1 : 0;
	}
	TestTrue(TEXT("the raised road has piers"), Piers > 4);
	TestEqual(TEXT("each standing on the ground"), Sunk, 0);

	// A lot's values are nothing the ground can ask.
	FFileTable Bad = SmallFiles();
	Bad.Texts.Add(TEXT("Cities/Bad.dct"), FString(HillCity).Replace(TEXT("Height(20m * noise(250m, 2) + 10m * center)"), TEXT("Height(lot.area / 1m)")));
	const FDreamCityCompiledCity Wrong = DreamCity::Project::CompileCity(TEXT("Cities/Bad.dct"), SmallSources(Bad));
	TestTrue(TEXT("the ground asks only about a place"), Wrong.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundRoadsTest, "DreamCity.City.Ground.RoadsAreLevelAcrossAndTheirTrafficOnThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundRoadsTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Hills.dct"), HillCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Hills.dct"), SmallSources(Files));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityNetwork& Network = Layout.Network;

	// Each road level across, and meeting its junctions at their nodes' heights.
	int32 Tilted = 0;
	int32 Stepped = 0;
	int32 Rows = 0;
	for (int32 Index = 0; Index < Layout.Streets.Roads.Num() && Index < Network.SubEdges.Num(); ++Index)
	{
		const FDreamCitySubEdge& Sub = Network.SubEdges[Index];
		const FDreamCityRoadStrip& Strip = Layout.Streets.Roads[Index].Carriageway;
		if (Sub.Layer != 0 || Strip.Left.Num() < 2)
		{
			continue;
		}
		for (int32 Row = 0; Row < Strip.Left.Num() && Row < Strip.Right.Num(); ++Row)
		{
			++Rows;
			Tilted += FMath::Abs(Strip.Left[Row].Z - Strip.Right[Row].Z) > 1.0 ? 1 : 0;
		}
		Stepped += FMath::Abs(Strip.Left[0].Z - Network.Nodes[Sub.StartNode].Position.Z) > 1.0 ? 1 : 0;
		Stepped += FMath::Abs(Strip.Left.Last().Z - Network.Nodes[Sub.EndNode].Position.Z) > 1.0 ? 1 : 0;
	}
	TestTrue(TEXT("there are roads on the ground"), Rows > 100);
	TestEqual(TEXT("every road level across"), Tilted, 0);
	TestEqual(TEXT("every road meets its junctions level"), Stepped, 0);

	// Its lanes and walkways on it, where it lies: not at the heights it was drawn at.
	const auto Near = [&Layout](const FVector& Point, const bool bSidewalks)
	{
		double Best = TNumericLimits<double>::Max();
		double Z = 0;
		for (const FDreamCityRoadSurface& Road : Layout.Streets.Roads)
		{
			for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.LeftSidewalk, &Road.RightSidewalk })
			{
				if (bSidewalks == (Strip == &Road.Carriageway))
				{
					continue;
				}
				for (int32 Row = 0; Row < Strip->Left.Num() && Row < Strip->Right.Num(); ++Row)
				{
					const FVector Middle = (Strip->Left[Row] + Strip->Right[Row]) * 0.5;
					const double Distance = FVector2D::DistSquared(FVector2D(Middle), FVector2D(Point));
					if (Distance < Best)
					{
						Best = Distance;
						Z = Middle.Z;
					}
				}
			}
		}
		return Z;
	};
	int32 Off = 0;
	int32 Points = 0;
	for (const FDreamCityLane& Lane : Layout.Traffic.Lanes)
	{
		for (const FVector& Point : Lane.Points)
		{
			++Points;
			Off += FMath::Abs(Point.Z - Near(Point, false)) > 50.0 ? 1 : 0;
		}
	}
	TestTrue(TEXT("there is traffic"), Points > 100);
	TestEqual(TEXT("every lane on its road"), Off, 0);
	int32 Afloat = 0;
	for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
	{
		if (Walk.Kind == EDreamCityWalkwayKind::Sidewalk)
		{
			for (const FVector& Point : Walk.Points)
			{
				Afloat += FMath::Abs(Point.Z - Near(Point, true)) > 50.0 ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("every walkway on its sidewalk"), Afloat, 0);
	return true;
}

#endif
