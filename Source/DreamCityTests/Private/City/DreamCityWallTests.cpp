// Copyright DreamMoon. All Rights Reserved.

// Town walls: a walled town the arterial passes through at two gates while a lane is cut at the wall's faces; fills
// inside and out keep to their side; lots back onto the wall tagged "wall"; a wall with a grammar becomes stretches
// and gatehouses of its own; a wall lying loose keeps the fills round it out of its town; and the bake stands a wall
// up its height.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWallTests
{
	/** A town 300 m across walled round, an arterial through it east to west, a lane through it south to north, fields
	 *  outside. Gates and grammars are filled in by Walled(). */
	const TCHAR* const WalledTown = TEXT(R"DCT(city Walled(Seed = 12)
{
    Boundary = rect(Size = (600m, 500m));

    network {
        Walls = wall(polygon((-150m, -120m), (140m, -130m), (160m, 110m), (-140m, 130m)), Width = 4m, Height = 9m%WALL%);
        Main  = line((-320m, 5m), (320m, -5m), Class = Arterial);
        Path  = line((-40m, -280m), (-30m, 280m), Class = Lane);
        class Arterial { Width = 12m; Sidewalk = 3m; }
        class Lane     { Width = 6m;  Sidewalk = 1.5m; }
    }

    district Town  { Where = inside(Walls); Fill = grid(Cell = (50m, 35m), Class = Lane); Lots = subdivide(Frontage = 8m .. 12m, MaxDepth = 20m, MinArea = 50m2); }
    district Farms { Where = outside(Walls); Fill = fields(Size = 60m .. 120m, Class = Lane); }
}
)DCT");

	FString Walled(const TCHAR* WallArguments)
	{
		return FString(WalledTown).Replace(TEXT("%WALL%"), WallArguments);
	}

	/** The wall's middle, cm. */
	const TArray<FVector2D> WallMiddle = { FVector2D(-15000, -12000), FVector2D(14000, -13000), FVector2D(16000, 11000), FVector2D(-14000, 13000) };

	double FromMiddle(const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < WallMiddle.Num(); ++Index)
		{
			Best = FMath::Min(Best, FMath::PointDistToSegment(FVector(Point, 0), FVector(WallMiddle[Index], 0), FVector(WallMiddle[(Index + 1) % WallMiddle.Num()], 0)));
		}
		return Best;
	}

	bool InTown(const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = WallMiddle.Num() - 1; Index < WallMiddle.Num(); Previous = Index++)
		{
			const FVector2D& A = WallMiddle[Index];
			const FVector2D& B = WallMiddle[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	/** Whether a polyline crosses the wall's middle. */
	bool CrossesWall(const TArray<FVector>& Points)
	{
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			if (InTown(FVector2D(Points[Index])) != InTown(FVector2D(Points[Index + 1])))
			{
				return true;
			}
		}
		return false;
	}

	FVector2D LotMiddle(const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point / Lot.Polygon.Num();
		}
		return Sum;
	}

	/** How many corners of the city's lots, taken a little into each lot, lie in the wall. */
	int32 CornersInWall(const FDreamCityLayout& City)
	{
		int32 Into = 0;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			const FVector2D At = LotMiddle(Lot);
			for (const FVector2D& Corner : Lot.Polygon)
			{
				Into += FromMiddle(Corner + (At - Corner).GetSafeNormal() * 5.0) < 190.0 ? 1 : 0;
			}
		}
		return Into;
	}

	/** A lot is on the wrong side when a corner of it lies clearly on the other side of the wall's middle, past its
	 *  face: an L-shaped lot round the wall's corner can have its middle anywhere. */
	bool OnSide(const FDreamCityLot& Lot, const bool bInTown)
	{
		return !Lot.Polygon.ContainsByPredicate([bInTown](const FVector2D& Corner) { return InTown(Corner) != bInTown && FromMiddle(Corner) > 300.0; });
	}

	bool Compiles(FAutomationTestBase& Test, const FString& Source, FDreamCityDefinition& OutCity)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			Test.AddInfo(Diagnostic.ToString());
		}
		Test.TestEqual(TEXT("nothing to say"), Compiled.Diagnostics.Num(), 0);
		OutCity = Compiled.City;
		return !Compiled.HasErrors();
	}
}

using namespace DreamCityWallTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWallGatesTest, "DreamCity.City.Walls.RoadsLeaveTheTownOnlyThroughItsGates",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWallGatesTest::RunTest(const FString& Parameters)
{
	FDreamCityDefinition Definition;
	if (!Compiles(*this, Walled(TEXT(", Gates = Arterial")), Definition) || !TestEqual(TEXT("one wall"), Definition.Walls.Num(), 1))
	{
		return false;
	}
	const FDreamCityWall& Wall = Definition.Walls[0];
	TestTrue(TEXT("4 m thick, 9 m high, closed, with gates for arterials"), Wall.Width == 400.0 && Wall.Height == 900.0 && Wall.bClosed
		&& Wall.Gates == TArray<FName>{ TEXT("Arterial") } && Wall.Source == DreamCity::Dct::InlineGuid(TEXT("Walls")));
	TestTrue(TEXT("a line to measure from"), Definition.Lines.Contains(TEXT("Walls")));

	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("it builds"), City.HasErrors());

	// Its faces close blocks, and nothing between them is a block.
	TestTrue(TEXT("two faces, out and in"), City.Network.ParentEdges.FilterByPredicate([](const FDreamCityParentEdge& Parent) { return Parent.Kind == EDreamCityRoadKind::Wall; }).Num() == 2);
	int32 InWall = 0;
	for (const FDreamCityBlock& Block : City.Blocks)
	{
		InWall += FromMiddle(Block.Centroid) < 200.0 ? 1 : 0;
	}
	TestEqual(TEXT("no block in the wall"), InWall, 0);

	// The arterial passes through two gates; the lane ends at the wall's faces, three roads of it.
	const FDreamCityId Main = DreamCity::ParentEdgeId(DreamCity::SourceId(DreamCity::Dct::InlineGuid(TEXT("Main"))));
	const FDreamCityId City_ = DreamCity::CityId(TEXT("Walled"));
	if (TestEqual(TEXT("two gates"), City.Gates.Num(), 2))
	{
		TArray<FDreamCityId> Want = { DreamCity::GateId(City_, Wall.Source, Main, 0), DreamCity::GateId(City_, Wall.Source, Main, 1) };
		Want.Sort();
		TestTrue(TEXT("both on the arterial, named by it and counted along it"), City.Gates[0].Id == Want[0] && City.Gates[1].Id == Want[1]
			&& City.Gates[0].Road == Main && City.Gates[1].Road == Main);
		for (const FDreamCityGate& Gate : City.Gates)
		{
			TestTrue(TEXT("on the wall's middle"), FromMiddle(FVector2D(Gate.Position)) < 50.0);
			TestTrue(TEXT("facing out of the town"), !InTown(FVector2D(Gate.Position) + Gate.Outward * 1000.0));
			TestEqual(TEXT("as wide as the road and its sidewalks"), Gate.Opening, 1800.0);
			TestTrue(TEXT("its gatehouse the wall deep and the opening and two towers long"), Gate.Footprint.Num() == 4
				&& FMath::IsNearlyEqual(FVector2D::Distance(Gate.Footprint[0], Gate.Footprint[1]), 1800.0 + 1200.0, 1.0)
				&& FMath::IsNearlyEqual(FVector2D::Distance(Gate.Footprint[1], Gate.Footprint[2]), 400.0, 1.0));
		}
	}
	int32 Lanes = 0;
	TArray<FString> Crossing;
	for (const FDreamCityParentEdge& Parent : City.Network.ParentEdges)
	{
		if (Parent.Kind != EDreamCityRoadKind::Road)
		{
			continue;
		}
		Lanes += Parent.Source.IsValid() && Parent.Class == TEXT("Lane") ? 1 : 0;
		if (Parent.Id != Main && CrossesWall(Parent.Points))
		{
			Crossing.Add(Parent.Id.ToString());
		}
	}
	TestEqual(TEXT("the lane is three roads, cut at the wall"), Lanes, 3);
	TestTrue(FString::Printf(TEXT("no road but the arterial crosses the wall (%s)"), *FString::Join(Crossing, TEXT(", "))), Crossing.IsEmpty());

	// Lots keep off the wall, those along it are tagged so, the town's lots are inside and the fields outside.
	int32 IntoWall = 0;
	int32 Tagged = 0;
	int32 TaggedOff = 0;
	int32 Misplaced = 0;
	int32 Fields = 0;
	const FDreamCityId Town = DreamCity::DistrictId(City_, TEXT("Town"));
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const FVector2D At = LotMiddle(Lot);
		for (int32 Index = 0; Index < Lot.Polygon.Num(); ++Index)
		{
			const FVector2D Probe = Lot.Polygon[Index] + (At - Lot.Polygon[Index]).GetSafeNormal() * 5.0;
			if (FromMiddle(Probe) < 190.0)
			{
				++IntoWall;
				AddInfo(FString::Printf(TEXT("a lot reaches into the wall at %s: %s"), *Probe.ToString(), *FString::JoinBy(Lot.Polygon, TEXT(" "), [](const FVector2D& P) { return FString::Printf(TEXT("(%.0f,%.0f)"), P.X, P.Y); })));
			}
			if (Lot.Edges[Index].Tags.Contains(TEXT("wall")))
			{
				++Tagged;
				const FVector2D EdgeMiddle = (Lot.Polygon[Index] + Lot.Polygon[(Index + 1) % Lot.Polygon.Num()]) * 0.5;
				// Two metres off its middle, or up to three at a mitred corner.
				if (FromMiddle(EdgeMiddle) < 170.0 || FromMiddle(EdgeMiddle) > 300.0)
				{
					++TaggedOff;
					AddInfo(FString::Printf(TEXT("an edge tagged wall lies off it at %s, %.0f cm from its middle: %s"), *EdgeMiddle.ToString(), FromMiddle(EdgeMiddle), *FString::JoinBy(Lot.Polygon, TEXT(" "), [](const FVector2D& P) { return FString::Printf(TEXT("(%.0f,%.0f)"), P.X, P.Y); })));
				}
			}
		}
		const bool bField = Lot.Values.FindRef(DreamCity::LotValues::Field) == 1.0;
		Fields += bField ? 1 : 0;
		Misplaced += (bField && !OnSide(Lot, false)) || (Lot.District == Town && !OnSide(Lot, true)) ? 1 : 0;
	}
	TestEqual(TEXT("no lot reaches into the wall"), IntoWall, 0);
	TestTrue(FString::Printf(TEXT("lots back onto the wall, tagged so (%d)"), Tagged), Tagged >= 10);
	TestEqual(TEXT("every edge tagged so lies along a face of the wall"), TaggedOff, 0);
	TestTrue(FString::Printf(TEXT("fields outside (%d)"), Fields), Fields >= 8);
	TestEqual(TEXT("the town's lots inside the wall, the fields outside it"), Misplaced, 0);

	// What of it stands, less its gates' openings, to be built its height.
	double WallArea = 0;
	for (const FDreamCityWallPiece& Piece : City.Walls)
	{
		TestTrue(TEXT("stood 9 m high"), Piece.Height == 900.0 && Piece.Wall == TEXT("Walls"));
		double Area = 0;
		for (int32 Index = 0; Index < Piece.Area.Outer.Points.Num(); ++Index)
		{
			const FVector2D& A = Piece.Area.Outer.Points[Index];
			const FVector2D& B = Piece.Area.Outer.Points[(Index + 1) % Piece.Area.Outer.Points.Num()];
			Area += (A.X * B.Y - B.X * A.Y) * 0.5;
		}
		for (const FDreamCityRing& Hole : Piece.Area.Holes)
		{
			for (int32 Index = 0; Index < Hole.Points.Num(); ++Index)
			{
				const FVector2D& A = Hole.Points[Index];
				const FVector2D& B = Hole.Points[(Index + 1) % Hole.Points.Num()];
				Area += (A.X * B.Y - B.X * A.Y) * 0.5;
			}
		}
		WallArea += Area;
	}
	// About 1100 m round, 4 m thick, less two openings 18 m wide.
	TestTrue(FString::Printf(TEXT("the wall, its gates open (%.0f m2)"), WallArea / 10000.0), City.Walls.Num() == 2 && WallArea > 4000.0 * 10000.0 && WallArea < 4500.0 * 10000.0);

	// Dragging a corner of it keeps its gates and the town's blocks.
	FDreamCityDefinition Dragged = Definition;
	Dragged.Walls[0].Points[2] += FVector(150, -80, 0);
	const FDreamCityLayout Moved = DreamCity::BuildCity(Dragged);
	TestTrue(TEXT("the same gates"), Moved.Gates.Num() == 2 && Moved.Gates[0].Id == City.Gates[0].Id && Moved.Gates[1].Id == City.Gates[1].Id);
	int32 Kept = 0;
	int32 TownBlocks = 0;
	for (const FDreamCityBlock& Block : City.Blocks)
	{
		if (InTown(Block.Centroid))
		{
			++TownBlocks;
			Kept += Moved.FindBlock(Block.Id) != INDEX_NONE ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("most of the town's blocks kept (%d of %d)"), Kept, TownBlocks), Kept * 4 >= TownBlocks * 3);
	DreamCityTests::DrawLayout(*this, TEXT("City_Walled"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWallGrammarTest, "DreamCity.City.Walls.AWallWithAGrammarIsBuiltAsStretchesAndGatehouses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWallGrammarTest::RunTest(const FString& Parameters)
{
	FDreamCityDefinition Definition;
	if (!Compiles(*this, Walled(TEXT(", Gates = { Arterial }, Grammar = { TownWall: 3, Ruin: 1 }")), Definition))
	{
		return false;
	}
	TestTrue(TEXT("its grammars, by weight"), Definition.Walls[0].Grammars.Num() == 2 && Definition.Walls[0].Grammars[0] == TPair<FName, double>(TEXT("TownWall"), 3.0));
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("it builds"), City.HasErrors());

	TArray<const FDreamCityLot*> Stretches;
	TArray<const FDreamCityLot*> Gatehouses;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		if (Lot.Values.FindRef(DreamCity::LotValues::Wall) == 1.0)
		{
			Stretches.Add(&Lot);
		}
		if (Lot.Values.FindRef(DreamCity::LotValues::Gate) == 1.0)
		{
			Gatehouses.Add(&Lot);
		}
	}
	// Four segments; the two the arterial passes through each in two pieces either side of the gatehouse.
	TestEqual(TEXT("six stretches"), Stretches.Num(), 6);
	if (!TestEqual(TEXT("two gatehouses"), Gatehouses.Num(), 2))
	{
		return false;
	}
	const FDreamCityId City_ = DreamCity::CityId(TEXT("Walled"));
	TestTrue(TEXT("the first stretch named by its segment and piece"), City.FindLot(DreamCity::WallStretchId(City_, Definition.Walls[0].Source, 0, 0)) != INDEX_NONE);
	for (const FDreamCityLot* Lot : Stretches)
	{
		TestTrue(TEXT("a stretch stands in no block, built with one of the wall's grammars, its height"), !Lot->Face.IsValid()
			&& (Lot->Grammar == TEXT("TownWall") || Lot->Grammar == TEXT("Ruin")) && Lot->Values.FindRef(DreamCity::LotValues::Height) == 900.0);
		TestTrue(TEXT("it starts at its face out of the town"), Lot->Edges[0].Category == EDreamCityEdgeCategory::Front
			&& !InTown((Lot->Polygon[0] + Lot->Polygon[1]) * 0.5 + FVector2D((Lot->Polygon[1] - Lot->Polygon[0]).GetSafeNormal().Y, -(Lot->Polygon[1] - Lot->Polygon[0]).GetSafeNormal().X) * 300.0));
		TestTrue(TEXT("and has a face into it"), Lot->Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Back; }));
	}
	for (const FDreamCityLot* Lot : Gatehouses)
	{
		const int32 Gate = City.Gates.IndexOfByPredicate([Lot](const FDreamCityGate& Each) { return Each.Id == Lot->Id; });
		TestTrue(TEXT("a gatehouse is its gate's lot, on its footprint, facing out along its road"), Gate != INDEX_NONE && Lot->Polygon.Num() == 4
			&& Lot->Values.FindRef(DreamCity::LotValues::Opening) == 1800.0 && Lot->Edges[0].Category == EDreamCityEdgeCategory::Front
			&& Lot->Edges[0].Neighbor == City.Gates[Gate].Road && Lot->FrontageEdge == City.Gates[Gate].Road);
	}
	TestFalse(TEXT("the bake lays only the ground under a wall its grammar builds"), City.Walls.ContainsByPredicate([](const FDreamCityWallPiece& Piece) { return Piece.Height != 0.0; }));

	// Without its gates it is one ring of stretches, a piece per segment.
	FDreamCityDefinition Closed = Definition;
	Closed.Walls[0].Gates.Reset();
	const FDreamCityLayout Shut = DreamCity::BuildCity(Closed);
	const int32 ShutStretches = Shut.Lots.FilterByPredicate([](const FDreamCityLot& Lot) { return Lot.Values.FindRef(DreamCity::LotValues::Wall) == 1.0; }).Num();
	TestTrue(FString::Printf(TEXT("no gate, four stretches (%d)"), ShutStretches), Shut.Gates.IsEmpty() && ShutStretches == 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLooseWallTest, "DreamCity.City.Walls.AWallLyingLooseKeepsTheFillsRoundItOutOfItsTown",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLooseWallTest::RunTest(const FString& Parameters)
{
	// No road reaches the wall: the land round it, which reaches far to the east so that its middle lies outside the
	// town, has it as a hole, and its town is a block of its own.
	FString Source = Walled(TEXT(""));
	Source.ReplaceInline(TEXT("Boundary = rect(Size = (600m, 500m));"), TEXT("Boundary = rect(Size = (900m, 500m), Center = (250m, 0m));"));
	Source.ReplaceInline(TEXT("        Main  = line((-320m, 5m), (320m, -5m), Class = Arterial);\n"), TEXT(""));
	Source.ReplaceInline(TEXT("        Path  = line((-40m, -280m), (-30m, 280m), Class = Lane);\n"), TEXT(""));
	FDreamCityDefinition Definition;
	if (!Compiles(*this, Source, Definition))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("it builds"), City.HasErrors());
	TArray<FString> Crossing;
	for (const FDreamCityParentEdge& Parent : City.Network.ParentEdges)
	{
		if (Parent.Kind == EDreamCityRoadKind::Road && CrossesWall(Parent.Points))
		{
			Crossing.Add(Parent.Id.ToString());
		}
	}
	TestTrue(FString::Printf(TEXT("no road a fill laid crosses the wall (%s)"), *FString::Join(Crossing, TEXT(", "))), Crossing.IsEmpty());
	const FDreamCityId Town = DreamCity::DistrictId(DreamCity::CityId(TEXT("Walled")), TEXT("Town"));
	int32 TownLots = 0;
	int32 Misplaced = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		TownLots += Lot.District == Town ? 1 : 0;
		Misplaced += OnSide(Lot, Lot.District == Town) ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("the town has its lots (%d)"), TownLots), TownLots > 20);
	TestEqual(TEXT("no lot reaches into the wall"), CornersInWall(City), 0);
	TestEqual(TEXT("the town's lots inside, the fields outside"), Misplaced, 0);
	DreamCityTests::DrawLayout(*this, TEXT("City_WalledLoose"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWallBakeTest, "DreamCity.City.Walls.TheBakeStandsAWallUpItsHeight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWallBakeTest::RunTest(const FString& Parameters)
{
	FDreamCityDefinition Definition;
	if (!Compiles(*this, Walled(TEXT(", Gates = Arterial")), Definition))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(City, Surfaces);
	const FDreamCitySurfaceMesh* Wall = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Wall; });
	if (!TestNotNull(TEXT("a wall's surface"), Wall))
	{
		return false;
	}
	float Top = TNumericLimits<float>::Lowest();
	float Bottom = TNumericLimits<float>::Max();
	int32 Upright = 0;
	for (int32 Index = 0; Index + 2 < Wall->Indices.Num(); Index += 3)
	{
		const FVector A(Wall->Positions[Wall->Indices[Index]]);
		const FVector B(Wall->Positions[Wall->Indices[Index + 1]]);
		const FVector C(Wall->Positions[Wall->Indices[Index + 2]]);
		Upright += FMath::Abs(FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z) < 0.01 ? 1 : 0;
	}
	for (const FVector3f& Position : Wall->Positions)
	{
		Top = FMath::Max(Top, Position.Z);
		Bottom = FMath::Min(Bottom, Position.Z);
	}
	TestTrue(FString::Printf(TEXT("its faces stand from below the ground to 9 m (%.0f to %.0f cm, %d upright triangles)"), Bottom, Top, Upright),
		FMath::IsNearlyEqual(Top, 900.0f, 0.5f) && Bottom < 0.0f && Upright >= 16);
	TestEqual(TEXT("drawn with its own material"), DreamCity::SurfaceMaterialPath(*Wall), FString(TEXT("/DreamCity/Materials/Streets/MI_Wall")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWallTowersTest, "DreamCity.City.Walls.TowersStandAtTheCornersAndAlongTheWall",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWallTowersTest::RunTest(const FString& Parameters)
{
	FDreamCityDefinition Definition;
	if (!Compiles(*this, Walled(TEXT(", Gates = where(Arterial), Grammar = TownWall, Towers = every(40m .. 60m)")), Definition))
	{
		return false;
	}
	TestTrue(TEXT("Gates = where(Arterial) is Gates = Arterial"), Definition.Walls[0].Gates == TArray<FName>{ TEXT("Arterial") });
	TestTrue(TEXT("towers 40 to 60 m apart"), Definition.Walls[0].TowerSpacingMin == 4000.0 && Definition.Walls[0].TowerSpacingMax == 6000.0);
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("it builds"), City.HasErrors());

	const auto Inside = [](const TArray<FVector2D>& Square, const FVector2D& Point)
	{
		// Strictly inside a convex square, a centimetre in from each side.
		for (int32 Index = 0; Index < Square.Num(); ++Index)
		{
			const FVector2D Edge = Square[(Index + 1) % Square.Num()] - Square[Index];
			if (FVector2D::CrossProduct(Edge.GetSafeNormal(), Point - Square[Index]) < 1.0)
			{
				return false;
			}
		}
		return true;
	};
	TArray<const FDreamCityLot*> Towers;
	TArray<const FDreamCityLot*> Others;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		if (Lot.Values.FindRef(DreamCity::LotValues::Tower) == 1.0)
		{
			Towers.Add(&Lot);
		}
		else if (Lot.Values.FindRef(DreamCity::LotValues::Wall) == 1.0 || Lot.Values.FindRef(DreamCity::LotValues::Gate) == 1.0)
		{
			Others.Add(&Lot);
		}
	}
	// About 1070 m round: four corners and some twenty between, less the ones the two gatehouses take.
	TestTrue(FString::Printf(TEXT("towers at the corners and along the wall (%d)"), Towers.Num()), Towers.Num() >= 16 && Towers.Num() <= 28);
	const FDreamCityId City_ = DreamCity::CityId(TEXT("Walled"));
	int32 Corners = 0;
	for (const FDreamCityLot* Tower : Towers)
	{
		FVector2D Centre = FVector2D::ZeroVector;
		for (const FVector2D& Point : Tower->Polygon)
		{
			Centre += Point;
		}
		Centre /= Tower->Polygon.Num();
		bool bNamed = false;
		for (int32 Ordinal = 0; Ordinal < 64 && !bNamed; ++Ordinal)
		{
			bNamed = Tower->Id == DreamCity::WallTowerId(City_, Definition.Walls[0].Source, Ordinal);
		}
		TestTrue(TEXT("a tower is named by its place along the wall, a square on its middle, a third above it, in no block"), bNamed && Tower->Polygon.Num() == 4
			&& FromMiddle(Centre) < 1.0 && Tower->Values.FindRef(DreamCity::LotValues::Height) == 1200.0 && !Tower->Face.IsValid() && Tower->Grammar == TEXT("TownWall"));
		Corners += WallMiddle.ContainsByPredicate([&Centre](const FVector2D& Corner) { return FVector2D::Distance(Corner, Centre) < 1.0; }) ? 1 : 0;
		for (const FDreamCityLot* Other : Others)
		{
			for (const FVector2D& Point : Other->Polygon)
			{
				TestFalse(TEXT("no stretch or gatehouse reaches into a tower"), Inside(Tower->Polygon, Point));
			}
		}
	}
	TestEqual(TEXT("one at each corner"), Corners, 4);

	// The same towers, by identity, however high the wall.
	FDreamCityDefinition Higher = Definition;
	Higher.Walls[0].Height = 1400.0;
	const FDreamCityLayout Raised = DreamCity::BuildCity(Higher);
	int32 Kept = 0;
	for (const FDreamCityLot* Tower : Towers)
	{
		Kept += Raised.FindLot(Tower->Id) != INDEX_NONE ? 1 : 0;
	}
	TestEqual(TEXT("raising the wall keeps every tower"), Kept, Towers.Num());

	// Without a grammar the bake stands the towers up a third above the wall.
	FDreamCityDefinition Plain = Definition;
	Plain.Walls[0].Grammars.Reset();
	const FDreamCityLayout Bare = DreamCity::BuildCity(Plain);
	const int32 TowerPieces = Bare.Walls.FilterByPredicate([](const FDreamCityWallPiece& Piece) { return Piece.Height == 1200.0; }).Num();
	TestTrue(FString::Printf(TEXT("a piece of wall for each tower, a third higher (%d)"), TowerPieces), TowerPieces == Towers.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWallProblemsTest, "DreamCity.City.Walls.AWallsProblemsAreReportedWhereTheyAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWallProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const auto Says = [this](const FString& Wall, const TCHAR* Code, const TCHAR* What)
	{
		FString Source = Walled(TEXT(""));
		Source.ReplaceInline(TEXT("Walls = wall(polygon((-150m, -120m), (140m, -130m), (160m, 110m), (-140m, 130m)), Width = 4m, Height = 9m);"), *Wall);
		const FDreamCityDctResult Result = DreamCity::Dct::Compile(Source);
		TestTrue(What, Result.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code && Diagnostic.Line == 6; }));
	};
	Says(TEXT("Walls = wall(Width = 4m);"), MissingArgument, TEXT("a wall is drawn first"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Gates = Ferry);"), UnknownName, TEXT("gates name road classes"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Width = 10cm);"), WrongArgument, TEXT("a wall is thicker than half a metre"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Grammar = 3m);"), WrongArgument, TEXT("a wall's grammar is a name or a weighted set"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Grammar = { A: 0 });"), WrongArgument, TEXT("a weight is more than nothing"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Gates = where(Ferry));"), UnknownName, TEXT("where() names road classes"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Gates = when(Arterial));"), WrongArgument, TEXT("gates are classes or where() of them"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Towers = 50m);"), WrongArgument, TEXT("towers are every(spacing)"));
	Says(TEXT("Walls = wall(circle(Radius = 100m), Width = 4m, Towers = every(5m));"), WrongArgument, TEXT("towers stand three widths apart at least"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWallGateJunctionTest, "DreamCity.City.Walls.AJunctionJustInsideAGateIsCutShortAgainstItUnsaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWallGateJunctionTest::RunTest(const FString& Parameters)
{
	// A street along the inside of a wall, 5 m from its face, crossing the arterial that comes in at its gate: the junction
	// needs more of the arterial than lies between it and the wall, and is cut short against the gate. There is nothing at the
	// gate to merge it with or move it from, so that is not said.
	const TCHAR* const Source = TEXT(R"DCT(city Gate(Seed = 12)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Walls = wall(line((-100m, -140m), (-100m, 140m)), Width = 4m, Height = 9m, Gates = Arterial);
        Main  = line((-190m, 0m), (190m, 0m), Class = Arterial);
        Inner = line((-93m, -120m), (-93m, 120m), Class = Lane);
        class Arterial { Width = 12m; Sidewalk = 3m; Crossing = 4m; }
        class Lane     { Width = 6m;  Sidewalk = 1.5m; }
    }

    district Town { Fill = none; Lots = subdivide(Frontage = 8m .. 12m, MaxDepth = 20m, MinArea = 50m2); }
}
)DCT");
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	bool bCutShort = false;
	for (int32 Node = 0; Node < City.Network.Nodes.Num() && Node < City.Streets.Junctions.Num(); ++Node)
	{
		if (FVector2D::Distance(FVector2D(City.Network.Nodes[Node].Position), FVector2D(-9300.0, 0.0)) < 100.0)
		{
			bCutShort |= City.Streets.Junctions[Node].Cuts.ContainsByPredicate([](const FDreamCityJunctionCut& Cut) { return Cut.bClamped; });
		}
	}
	TestTrue(TEXT("the junction inside the gate is cut short against it"), bCutShort);
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		TestNotEqual(FString::Printf(TEXT("and that is not said: %s"), *Diagnostic.ToString()), Diagnostic.Code, FString(TEXT("DCT5201")));
	}
	return true;
}
#endif // WITH_DEV_AUTOMATION_TESTS
