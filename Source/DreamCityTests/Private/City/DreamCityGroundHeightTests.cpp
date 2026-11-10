// Copyright DreamMoon. All Rights Reserved.

// Ground the .dct gives as an expression: the streets on the ground lie on it, the layout keeps it as a grid, the land is
// drawn over it fitted to the streets -- meeting each at its height, never through it -- each lot a terrace level with the
// street before it and walls where terraces part, and a raised road's piers stand on it.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCitySeams.h"
#include "DreamCityTerrain.h"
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
        Spur  = line((-150m, -40m), (-150m, -85m), Class = Street);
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
	// Every node on the ground lies on it, but where a street to it would climb more steeply than a street may, 15%, from the
	// ground at its one end to the ground at its other: there the node is held to the street's grade.
	const FDreamCityNetwork& Net = Built.Layout.Network;
	TArray<bool> bSteep;
	bSteep.Init(false, Net.Nodes.Num());
	for (const FDreamCitySubEdge& Sub : Net.SubEdges)
	{
		if (Sub.Layer != 0 || !Net.Nodes.IsValidIndex(Sub.StartNode) || !Net.Nodes.IsValidIndex(Sub.EndNode))
		{
			continue;
		}
		double Length = 0;
		for (int32 Index = 1; Index < Sub.Points.Num(); ++Index)
		{
			Length += FVector2D::Distance(FVector2D(Sub.Points[Index - 1]), FVector2D(Sub.Points[Index]));
		}
		const double Rise = Field.At(FVector2D(Net.Nodes[Sub.EndNode].Position)) - Field.At(FVector2D(Net.Nodes[Sub.StartNode].Position));
		if (FMath::Abs(Rise) > 0.15 * Length)
		{
			bSteep[Sub.StartNode] = true;
			bSteep[Sub.EndNode] = true;
		}
	}
	int32 Off = 0;
	int32 Held = 0;
	for (int32 Node = 0; Node < Net.Nodes.Num(); ++Node)
	{
		const FDreamCityNode& Here = Net.Nodes[Node];
		if (Here.Layer == 0 && FMath::Abs(Here.Position.Z - Field.At(FVector2D(Here.Position))) > 1.0)
		{
			++(bSteep[Node] ? Held : Off);
		}
	}
	TestEqual(TEXT("every node on the ground lies on it, but where a street there is too steep"), Off, 0);
	// The sidewalk's height nearest a place, along its edges as it is drawn, a kerb above its road, kept by the squares of
	// 10 m their points lie in.
	TMap<FIntPoint, TArray<TPair<FVector, FVector>>> Edges;
	const auto Square = [](const FVector2D& Point) { return FIntPoint(FMath::FloorToInt32(Point.X / 1000.0), FMath::FloorToInt32(Point.Y / 1000.0)); };
	for (int32 Index = 0; Index < Built.Layout.Streets.Roads.Num(); ++Index)
	{
		const FDreamCityRoadSurface& Road = Built.Layout.Streets.Roads[Index];
		if (Built.Layout.Network.SubEdges[Index].Layer != 0)
		{
			continue;
		}
		for (const FDreamCityRoadStrip* Strip : { &Road.LeftSidewalk, &Road.RightSidewalk })
		{
			const FVector Up(0.0, 0.0, Built.Layout.Streets.KerbOf(Index, Strip == &Road.RightSidewalk));
			for (const TArray<FVector>* Edge : { &Strip->Left, &Strip->Right })
			{
				for (int32 At = 0; At + 1 < Edge->Num(); ++At)
				{
					Edges.FindOrAdd(Square(FVector2D((*Edge)[At]))).Emplace((*Edge)[At] + Up, (*Edge)[At + 1] + Up);
				}
			}
		}
	}
	const auto Sidewalk = [&Edges, &Square](const FVector2D& Point, double& OutDistance)
	{
		OutDistance = TNumericLimits<double>::Max();
		double Z = 0;
		const FIntPoint Here = Square(Point);
		for (int32 Y = -1; Y <= 1; ++Y)
		{
			for (int32 X = -1; X <= 1; ++X)
			{
				for (const TPair<FVector, FVector>& Segment : Edges.FindRef(Here + FIntPoint(X, Y)))
				{
					const FVector2D A(Segment.Key);
					const FVector2D Along = FVector2D(Segment.Value) - A;
					const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
					const double Distance = FVector2D::Distance(A + Along * T, Point);
					if (Distance < OutDistance)
					{
						OutDistance = Distance;
						Z = FMath::Lerp(Segment.Key.Z, Segment.Value.Z, T);
					}
				}
			}
		}
		return Z;
	};
	int32 Terraces = 0;
	int32 OffTheStreet = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Lot.Polygon.Num(); ++Edge)
		{
			if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Front)
			{
				double Distance = 0;
				const double Street = Sidewalk((Lot.Polygon[Edge] + Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()]) * 0.5, Distance);
				++Terraces;
				OffTheStreet += Distance < 300.0 && FMath::Abs(Lot.BaseZ - Street) > 30.0 ? 1 : 0;
				break;
			}
		}
	}
	TestTrue(TEXT("there are lots facing streets"), Terraces > 10);
	TestEqual(TEXT("each lot a terrace level with the street before it"), OffTheStreet, 0);
	const FDreamCityGroundGrid& Grid = Built.Layout.Ground;
	if (TestTrue(TEXT("the layout keeps the ground as a grid"), Grid.IsSet()))
	{
		TestEqual(TEXT("its samples are the ground's"), Grid.At(Grid.Origin + FVector2D(Grid.Cell * 7, Grid.Cell * 9)), Field.At(Grid.Origin + FVector2D(Grid.Cell * 7, Grid.Cell * 9)), 0.5);
	}

	// Baked, the land lies on the ground fitted to the streets: at each street line as high as the sidewalk there, and never
	// above a road; terraces part from it behind walls.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCityFittedGround Fitted(Built.Layout);
	// Over a junction's corner sidewalk the fitted ground is as high as the corner is drawn -- graded along its outline from
	// the cuts, not on the face's plane, a kerb above it -- so a terrace's wall standing against its street line meets it.
	{
		const FDreamCityLayout& Layout = Built.Layout;
		int32 Corners = 0;
		int32 Unlike = 0;
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num() && Node < Layout.Streets.Junctions.Num(); ++Node)
		{
			const FDreamCityJunction& Junction = Layout.Streets.Junctions[Node];
			if (Layout.Network.Nodes[Node].Layer != 0 || Junction.bMerge)
			{
				continue;
			}
			const TArray<FVector> Cuts = DreamCity::JunctionCuts(Layout, Node);
			const double Z = Layout.Network.Nodes[Node].Position.Z;
			const auto FaceAt = [&Layout, Node, Z](const FVector2D& Point) { return Layout.Streets.FaceHeight(Node, Z, Point); };
			for (int32 Corner = 0; Corner < Junction.Kerbs.Num() && Corner < Junction.StreetLines.Num(); ++Corner)
			{
				TArray<FVector2D> Ring = Junction.Kerbs[Corner];
				const int32 Kerb = Ring.Num();
				for (int32 Index = Junction.StreetLines[Corner].Num() - 1; Index >= 0; --Index)
				{
					Ring.Add(Junction.StreetLines[Corner][Index]);
				}
				const TArray<double> Heights = DreamCity::GradedRingHeights(Ring, Cuts, FaceAt);
				const double Raised = Layout.Streets.CornerKerb(Layout.Network, Node);
				FVector2D Middle = FVector2D::ZeroVector;
				for (const FVector2D& Point : Ring)
				{
					Middle += Point / Ring.Num();
				}
				for (int32 Index = Kerb; Index + 1 < Ring.Num(); ++Index)
				{
					if (FVector2D::Distance(Ring[Index], Ring[Index + 1]) < 100.0)
					{
						continue;
					}
					const FVector2D On = (Ring[Index] + Ring[Index + 1]) * 0.5;
					const FVector2D Within = On + (Middle - On).GetSafeNormal() * 10.0;
					++Corners;
					Unlike += FMath::Abs(Fitted.At(Within) - (Heights[Index] + Heights[Index + 1]) * 0.5 - Raised) > 5.0 ? 1 : 0;
				}
			}
		}
		TestTrue(FString::Printf(TEXT("corners' street lines looked at (%d)"), Corners), Corners > 10);
		TestEqual(TEXT("and the fitted ground as high as each is drawn there"), Unlike, 0);
	}
	const FDreamCitySurfaceMesh* Land = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Ground; });
	if (TestNotNull(TEXT("the land is drawn"), Land))
	{
		int32 Wrong = 0;
		int32 AtStreets = 0;
		int32 Through = 0;
		for (const FVector3f& Point : Land->Positions)
		{
			double Distance = 0;
			const double Street = Sidewalk(FVector2D(Point.X, Point.Y), Distance);
			const bool bTerrace = Built.Layout.Lots.ContainsByPredicate([&Point](const FDreamCityLot& Lot) { return FMath::IsNearlyEqual(Point.Z, float(Lot.BaseZ - 3.0), 1.0f); });
			Wrong += !bTerrace && FMath::Abs(Point.Z - Fitted.At(FVector2D(Point.X, Point.Y))) > 10.0 ? 1 : 0;
			if (Distance < 50.0)
			{
				++AtStreets;
				Through += !bTerrace && Point.Z > Street + 10.0 ? 1 : 0;
			}
		}
		TestEqual(TEXT("every point of it on the fitted ground or a terrace"), Wrong, 0);
		TestTrue(FString::Printf(TEXT("meeting the streets (%d points)"), AtStreets), AtStreets > 50);
		TestEqual(TEXT("and never above them"), Through, 0);
	}
	// Along every road on the ground, nothing of the land above it.
	if (Land)
	{
		TMap<FIntPoint, TArray<int32>> Triangles;
		const auto Cell = [](const FVector2D& Point) { return FIntPoint(FMath::FloorToInt32(Point.X / 2000.0), FMath::FloorToInt32(Point.Y / 2000.0)); };
		for (int32 Index = 0; Index + 2 < Land->Indices.Num(); Index += 3)
		{
			FBox2D Box(ForceInit);
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				Box += FVector2D(Land->Positions[Land->Indices[Index + Corner]].X, Land->Positions[Land->Indices[Index + Corner]].Y);
			}
			for (int32 Y = Cell(Box.Min).Y; Y <= Cell(Box.Max).Y; ++Y)
			{
				for (int32 X = Cell(Box.Min).X; X <= Cell(Box.Max).X; ++X)
				{
					Triangles.FindOrAdd(FIntPoint(X, Y)).Add(Index);
				}
			}
		}
		int32 Covered = 0;
		int32 Samples = 0;
		for (int32 Road = 0; Road < Built.Layout.Streets.Roads.Num(); ++Road)
		{
			const FDreamCityRoadStrip& Strip = Built.Layout.Streets.Roads[Road].Carriageway;
			if (Built.Layout.Network.SubEdges[Road].Layer != 0)
			{
				continue;
			}
			for (int32 Row = 0; Row < Strip.Left.Num() && Row < Strip.Right.Num(); ++Row)
			{
				const FVector Middle = (Strip.Left[Row] + Strip.Right[Row]) * 0.5;
				const FVector2D Point(Middle);
				++Samples;
				for (const int32 Index : Triangles.FindRef(Cell(Point)))
				{
					const FVector3f& A = Land->Positions[Land->Indices[Index]];
					const FVector3f& B = Land->Positions[Land->Indices[Index + 1]];
					const FVector3f& C = Land->Positions[Land->Indices[Index + 2]];
					const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
					const double W0 = Area != 0 ? ((B.X - Point.X) * (C.Y - Point.Y) - (C.X - Point.X) * (B.Y - Point.Y)) / Area : -1.0;
					const double W1 = Area != 0 ? ((C.X - Point.X) * (A.Y - Point.Y) - (A.X - Point.X) * (C.Y - Point.Y)) / Area : -1.0;
					if (W0 > 0.01 && W1 > 0.01 && 1.0 - W0 - W1 > 0.01 && W0 * A.Z + W1 * B.Z + (1.0 - W0 - W1) * C.Z > Middle.Z + 5.0)
					{
						++Covered;
						break;
					}
				}
			}
		}
		TestTrue(TEXT("roads to look along"), Samples > 100);
		TestEqual(TEXT("no land above any road"), Covered, 0);
	}
	const FDreamCitySurfaceMesh* Walls = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Retaining; });
	TestTrue(TEXT("walls where terraces part on the hill"), Walls && Walls->Indices.Num() > 30);
	// Each with a coping along its top: faces turned up.
	int32 Copings = 0;
	for (int32 Index = 0; Walls && Index + 2 < Walls->Indices.Num(); Index += 3)
	{
		const FVector3f& A = Walls->Positions[Walls->Indices[Index]];
		const FVector3f& B = Walls->Positions[Walls->Indices[Index + 1]];
		const FVector3f& C = Walls->Positions[Walls->Indices[Index + 2]];
		Copings += FVector3f::CrossProduct(B - A, C - A).GetSafeNormal().Z > 0.9f ? 1 : 0;
	}
	TestTrue(TEXT("their copings along their tops"), Copings > 10);
	// And nothing left open between the terraces, their walls and the land round them: no hole, and no step without a face
	// across it.
	const FDreamCitySeams Seams = DreamCity::FindSeams(Data->Surfaces, { FVector2D(-19900.0, -19900.0), FVector2D(19900.0, -19900.0), FVector2D(19900.0, 19900.0), FVector2D(-19900.0, 19900.0) });
	TestEqual(TEXT("no hole"), Seams.Holes.Num(), 0);
	TestEqual(TEXT("no step open"), Seams.Steps.Num(), 0);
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

	// Each road level across but as far as a junction's face it meets leans across it, and meeting each junction's face at
	// its heights where it is cut, leaning with it there.
	const FDreamCityStreets& Streets = Layout.Streets;
	int32 Tilted = 0;
	int32 Stepped = 0;
	int32 Rows = 0;
	int32 Leaning = 0;
	for (int32 Index = 0; Index < Streets.Roads.Num() && Index < Network.SubEdges.Num(); ++Index)
	{
		const FDreamCitySubEdge& Sub = Network.SubEdges[Index];
		const FDreamCityRoadStrip& Strip = Streets.Roads[Index].Carriageway;
		if (Sub.Layer != 0 || Strip.Left.Num() < 2)
		{
			continue;
		}
		for (int32 Row = 0; Row < Strip.Left.Num() && Row < Strip.Right.Num(); ++Row)
		{
			const FVector2D Across(Strip.Left[Row] - Strip.Right[Row]);
			const double Lean = FMath::Max(FMath::Abs(FVector2D::DotProduct(Streets.Junctions[Sub.StartNode].Tilt, Across)), FMath::Abs(FVector2D::DotProduct(Streets.Junctions[Sub.EndNode].Tilt, Across)));
			++Rows;
			Tilted += FMath::Abs(Strip.Left[Row].Z - Strip.Right[Row].Z) > Lean + 1.0 ? 1 : 0;
		}
		for (const bool bStart : { true, false })
		{
			const int32 Node = bStart ? Sub.StartNode : Sub.EndNode;
			const double Z = Network.Nodes[Node].Position.Z;
			for (const FVector& Corner : { bStart ? Strip.Left[0] : Strip.Left.Last(), bStart ? Strip.Right[0] : Strip.Right.Last() })
			{
				Stepped += FMath::Abs(Corner.Z - Streets.FaceHeight(Node, Z, FVector2D(Corner))) > 1.0 ? 1 : 0;
			}
			Leaning += Streets.Junctions[Node].Tilt.Size() > 0.01 ? 1 : 0;
		}
	}
	TestTrue(TEXT("there are roads on the ground"), Rows > 100);
	TestEqual(TEXT("every road level across but as its junctions lean"), Tilted, 0);
	TestEqual(TEXT("every road meets its junctions' faces at their heights"), Stepped, 0);
	TestTrue(TEXT("faces leaning with the hill"), Leaning > 0);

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundStripsTest, "DreamCity.City.Ground.WhatIsLaidOnARoadLiesOnItsHeights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundStripsTest::RunTest(const FString& Parameters)
{
	// The hills' streets with bicycle lanes, tactile paving and humps: each laid on the road where the ground sets it, every
	// point of it on the carriageway or a sidewalk as they are drawn -- not where the road was before the ground moved it.
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Hills.dct"), FString(HillCity).Replace(TEXT("Lanes = (1, 1); Crossing = 3m; }"),
		TEXT("Lanes = (1, 1); Crossing = 3m; Control = Stop; BikeLane = 1.2m; Tactile = 80cm; Humps = true; }")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Hills.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;

	// The height of a strip's triangles, as the bake draws them, over a place; false where none lies over it.
	const auto HeightOn = [](const FDreamCityRoadStrip& Under, const FVector2D& Place, double& OutZ)
	{
		for (int32 Row = 0; Row + 1 < Under.Left.Num() && Row + 1 < Under.Right.Num(); ++Row)
		{
			const FVector Triangles[2][3] = { { Under.Left[Row], Under.Right[Row], Under.Right[Row + 1] }, { Under.Left[Row], Under.Right[Row + 1], Under.Left[Row + 1] } };
			for (const FVector (&Corners)[3] : Triangles)
			{
				const FVector2D A(Corners[0]);
				const FVector2D B(Corners[1]);
				const FVector2D C(Corners[2]);
				const double Twice = (B - A) ^ (C - A);
				if (FMath::Abs(Twice) < 1.0)
				{
					continue;
				}
				const double U = ((Place - A) ^ (C - A)) / Twice;
				const double V = ((B - A) ^ (Place - A)) / Twice;
				if (U >= -0.001 && V >= -0.001 && U + V <= 1.001)
				{
					OutZ = Corners[0].Z + U * (Corners[1].Z - Corners[0].Z) + V * (Corners[2].Z - Corners[0].Z);
					return true;
				}
			}
		}
		return false;
	};
	// Of each, how many points, how many of them within a centimetre of the road, and the furthest off.
	TMap<FString, int32> Points;
	TMap<FString, int32> On;
	TMap<FString, double> Worst;
	for (int32 Index = 0; Index < Layout.Streets.Roads.Num() && Index < Layout.Network.SubEdges.Num(); ++Index)
	{
		const FDreamCityRoadSurface& Road = Layout.Streets.Roads[Index];
		if (Layout.Network.SubEdges[Index].Layer != 0)
		{
			continue;
		}
		const auto Check = [&](const TCHAR* What, const TArray<FDreamCityRoadStrip>& Strips, const bool bOnSidewalk)
		{
			for (const FDreamCityRoadStrip& Strip : Strips)
			{
				for (const TArray<FVector>* Side : { &Strip.Left, &Strip.Right })
				{
					for (const FVector& Point : *Side)
					{
						double Z = 0.0;
						const bool bFound = bOnSidewalk ? HeightOn(Road.LeftSidewalk, FVector2D(Point), Z) || HeightOn(Road.RightSidewalk, FVector2D(Point), Z)
							: HeightOn(Road.Carriageway, FVector2D(Point), Z);
						if (bFound)
						{
							++Points.FindOrAdd(What);
							On.FindOrAdd(What) += FMath::Abs(Point.Z - Z) <= 1.0 ? 1 : 0;
							Worst.FindOrAdd(What) = FMath::Max(Worst.FindRef(What), FMath::Abs(Point.Z - Z));
						}
					}
				}
			}
		};
		Check(TEXT("bicycle lanes"), Road.LeftBikeLane, false);
		Check(TEXT("bicycle lanes"), Road.RightBikeLane, false);
		Check(TEXT("humps"), Road.Humps, false);
		Check(TEXT("tactile paving"), Road.LeftTactile, true);
		Check(TEXT("tactile paving"), Road.RightTactile, true);
	}
	// Cut where the road's heights turn, a strip lies on it to the millimetre; but where a junction's face leans across a short,
	// steep road, the road's quads twist and are drawn as two triangles each, and a strip drawn on quads of its own parts from
	// them by a few centimetres at most.
	for (const TCHAR* What : { TEXT("bicycle lanes"), TEXT("humps"), TEXT("tactile paving") })
	{
		const int32 Of = Points.FindRef(What);
		TestTrue(FString::Printf(TEXT("there are %s (%d points)"), What, Of), Of > 8);
		TestTrue(FString::Printf(TEXT("nearly all the %s on the road's heights (%d of %d within 1 cm)"), What, On.FindRef(What), Of), On.FindRef(What) >= Of * 0.95);
		TestTrue(FString::Printf(TEXT("none of the %s far off them (the worst %.1f cm)"), What, Worst.FindRef(What)), Worst.FindRef(What) <= 10.0);
	}
	return true;
}

#endif
