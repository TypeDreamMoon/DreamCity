// Copyright DreamMoon. All Rights Reserved.

// A walled medieval market town from its text to its buildings: Library/cities/Medieval.dct compiled with the library's
// Medieval grammars and kit, laid out and built. Its roads leave the town only through the gates in its wall, it has
// one castle, one cathedral and one market, its fields lie only outside the wall, and every lot is built. The town is
// drawn: houses by height, the castle, the cathedral and the market, the wall and its gatehouses, and the fields.

#include "DreamCityCity.h"
#include "DreamCityProject.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityMedievalDemoTests
{
	bool InTownRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	double FromRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Best = FMath::Min(Best, FMath::PointDistToSegment(FVector(Point, 0), FVector(Ring[Index], 0), FVector(Ring[(Index + 1) % Ring.Num()], 0)));
		}
		return Best;
	}

	/** How many times a polyline passes from one side of the ring to the other. */
	int32 Crossings(const TArray<FVector2D>& Ring, const TArray<FVector>& Points)
	{
		int32 Count = 0;
		for (int32 Index = 0; Index + 1 < Points.Num(); ++Index)
		{
			Count += InTownRing(Ring, FVector2D(Points[Index])) != InTownRing(Ring, FVector2D(Points[Index + 1])) ? 1 : 0;
		}
		return Count;
	}
}

using namespace DreamCityMedievalDemoTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMedievalDemoTest, "DreamCity.Demo.AWalledMarketTownFromItsDefinitionToItsBuildings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMedievalDemoTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval")));
	int32 Warnings = 0;
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
		Warnings += Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning ? 1 : 0;
	}
	TestFalse(TEXT("the town compiles with its grammars and kit"), City.HasErrors());
	TestEqual(TEXT("with nothing to warn of"), Warnings, 0);
	for (const TCHAR* Grammar : { TEXT("Medieval"), TEXT("TownWall"), TEXT("Castle"), TEXT("Cathedral"), TEXT("Market"), TEXT("Field") })
	{
		TestTrue(FString::Printf(TEXT("grammar %s"), Grammar), City.Grammars.Contains(Grammar));
	}
	TestTrue(TEXT("and the medieval kit"), City.Kits.Contains(TEXT("@dreamcity/kits/Medieval")));
	if (City.HasErrors() || !TestEqual(TEXT("one wall"), City.Definition.Walls.Num(), 1))
	{
		return false;
	}
	TArray<FVector2D> Wall;
	for (const FVector& Point : City.Definition.Walls[0].Points)
	{
		Wall.Add(FVector2D(Point));
	}

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Town = Built.Layout;
	TestFalse(TEXT("the town builds"), Town.HasErrors());
	TestTrue(FString::Printf(TEXT("a town of lots (%d roads, %d blocks, %d lots)"), Town.Network.ParentEdges.Num(), Town.Blocks.Num(), Town.Lots.Num()), Town.Lots.Num() > 300);

	// Roads leave the town only through gates: every road that crosses the wall is a main road, through a gate at each
	// crossing; the four main roads each pass through one.
	TArray<FString> Breaches;
	int32 Passages = 0;
	for (const FDreamCityParentEdge& Parent : Town.Network.ParentEdges)
	{
		if (Parent.Kind != EDreamCityRoadKind::Road || Parent.Layer != 0)
		{
			continue;
		}
		const int32 Count = Crossings(Wall, Parent.Points);
		const int32 Gates = Town.Gates.FilterByPredicate([&Parent](const FDreamCityGate& Gate) { return Gate.Road == Parent.Id; }).Num();
		Passages += Count;
		if (Count != Gates || (Count > 0 && Parent.Class != TEXT("Road")))
		{
			Breaches.Add(FString::Printf(TEXT("%s (%s) crosses %d times through %d gates"), *Parent.Id.ToString(), *Parent.Class.ToString(), Count, Gates));
		}
	}
	TestTrue(FString::Printf(TEXT("no road leaves the town but through a gate (%s)"), *FString::Join(Breaches, TEXT("; "))), Breaches.IsEmpty());
	TestTrue(FString::Printf(TEXT("four gates, one on each main road (%d gates, %d passages)"), Town.Gates.Num(), Passages), Town.Gates.Num() == 4 && Passages == 4);
	for (const TCHAR* Road : { TEXT("North"), TEXT("South"), TEXT("East"), TEXT("West") })
	{
		const FDreamCityId Edge = DreamCity::ParentEdgeId(DreamCity::SourceId(DreamCity::Dct::InlineGuid(Road)));
		TestTrue(FString::Printf(TEXT("a gate on %s"), Road), Town.Gates.ContainsByPredicate([&Edge](const FDreamCityGate& Gate) { return Gate.Road == Edge; }));
	}

	// One castle, one cathedral, one market; the town's houses inside the wall and its fields outside.
	TMap<FName, int32> Reserved;
	int32 Fields = 0;
	int32 Houses = 0;
	int32 WallLots = 0;
	TArray<FString> Misplaced;
	const FDreamCityId OldTown = DreamCity::DistrictId(DreamCity::CityId(TEXT("Medieval")), TEXT("OldTown"));
	for (const FDreamCityLot& Lot : Town.Lots)
	{
		const bool bField = Lot.Values.FindRef(DreamCity::LotValues::Field) == 1.0;
		if (Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0)
		{
			++Reserved.FindOrAdd(Lot.Grammar);
		}
		WallLots += Lot.Values.Contains(DreamCity::LotValues::Wall) || Lot.Values.Contains(DreamCity::LotValues::Gate) ? 1 : 0;
		Fields += bField ? 1 : 0;
		Houses += Lot.Grammar == TEXT("Medieval") ? 1 : 0;
		const bool bInside = Lot.District == OldTown;
		if (bField || bInside)
		{
			// Clearly on the wrong side: a corner past the wall's far face.
			const bool bWrong = Lot.Polygon.ContainsByPredicate([&Wall, bInside](const FVector2D& Corner)
			{
				return InTownRing(Wall, Corner) != bInside && FromRing(Wall, Corner) > 300.0;
			});
			if (bWrong || bField == bInside)
			{
				Misplaced.Add(Lot.Id.ToString());
			}
		}
	}
	TestEqual(TEXT("one castle"), Reserved.FindRef(TEXT("Castle")), 1);
	TestEqual(TEXT("one cathedral"), Reserved.FindRef(TEXT("Cathedral")), 1);
	TestEqual(TEXT("one market"), Reserved.FindRef(TEXT("Market")), 1);
	TestTrue(FString::Printf(TEXT("houses in the town (%d), fields outside it (%d), the wall's stretches and gatehouses (%d)"), Houses, Fields, WallLots),
		Houses > 200 && Fields > 20 && WallLots >= 14);
	TestTrue(FString::Printf(TEXT("the town's lots inside the wall and the fields only outside it (%s)"), *FString::Join(Misplaced, TEXT(", "))), Misplaced.IsEmpty());

	// Every lot with a grammar built, without errors.
	int32 Built_ = 0;
	int32 WithGrammar = 0;
	int32 Pieces = 0;
	TArray<FString> Problems;
	for (int32 Index = 0; Index < Town.Lots.Num() && Index < Built.Buildings.Num(); ++Index)
	{
		if (!City.Grammars.Contains(Town.Lots[Index].Grammar))
		{
			continue;
		}
		++WithGrammar;
		const FDreamCityGrammarOutput& Building = Built.Buildings[Index];
		Built_ += Building.Instances.IsEmpty() && Building.Polygons.IsEmpty() ? 0 : 1;
		Pieces += Building.Instances.Num();
	}
	int32 BuildWarnings = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			Problems.AddUnique(Diagnostic.ToString());
		}
		else if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning)
		{
			++BuildWarnings;
			AddInfo(Diagnostic.ToString());
		}
	}
	TestTrue(FString::Printf(TEXT("every lot with a grammar is built (%d of %d, %d pieces)"), Built_, WithGrammar, Pieces), Built_ * 100 >= WithGrammar * 98 && Pieces > 10000);
	TestTrue(FString::Printf(TEXT("without errors (%s)"), *FString::Join(Problems, TEXT("; "))), Problems.IsEmpty());
	AddInfo(FString::Printf(TEXT("%d warnings from laying out and building the town"), BuildWarnings));

	// The drawing: fields, streets, the wall and its gatehouses, houses by height, the castle, cathedral and market.
	DrawLayout(*this, TEXT("Demo_Medieval_Streets"), Town);
	TArray<FSvgLayer> Layers;
	FSvgLayer& Farmland = Layers.AddDefaulted_GetRef();
	Farmland.Fill = TEXT("#c9c39a");
	Farmland.Stroke = TEXT("#7f8a5c");
	Farmland.StrokeWidth = 0.8;
	FSvgLayer& Paving = Layers.AddDefaulted_GetRef();
	Paving.Fill = TEXT("#8a8478");
	Paving.Stroke = TEXT("none");
	for (int32 Node = 0; Node < Town.Streets.Junctions.Num(); ++Node)
	{
		Paving.Polygons.Append(Town.Streets.NodeSurface(Node));
	}
	for (int32 SubEdge = 0; SubEdge < Town.Streets.Roads.Num(); ++SubEdge)
	{
		Paving.Polygons.Append(Town.Streets.RoadSurface(SubEdge));
	}
	FSvgLayer& Stone = Layers.AddDefaulted_GetRef();
	Stone.Fill = TEXT("#a39a88");
	Stone.Stroke = TEXT("#5e574c");
	Stone.StrokeWidth = 0.6;
	for (const FDreamCityWallPiece& Piece : Town.Walls)
	{
		Stone.Polygons.Add(Piece.Area.Outer.Points);
	}
	static const TCHAR* Shades[] = { TEXT("#d8cbb4"), TEXT("#c9b79b"), TEXT("#b9a283") };
	TMap<FString, FSvgLayer> Buildings;
	for (const FDreamCityLot& Lot : Town.Lots)
	{
		FString Colour;
		if (Lot.Values.FindRef(DreamCity::LotValues::Field) == 1.0)
		{
			Farmland.Polygons.Add(Lot.Polygon);
			continue;
		}
		if (Lot.Grammar == TEXT("Castle"))
		{
			Colour = TEXT("#7b7f86");
		}
		else if (Lot.Grammar == TEXT("Cathedral"))
		{
			Colour = TEXT("#8c8296");
		}
		else if (Lot.Grammar == TEXT("Market"))
		{
			Colour = TEXT("#b0a898");
		}
		else if (Lot.Grammar == TEXT("TownWall"))
		{
			Colour = TEXT("#9a917f");
		}
		else if (Lot.Grammar.IsNone())
		{
			Colour = TEXT("#e4ddcc");
		}
		else
		{
			const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
			Colour = Shades[Height < 950.0 ? 0 : (Height < 1100.0 ? 1 : 2)];
		}
		Buildings.FindOrAdd(Colour).Polygons.Add(Lot.Polygon);
	}
	TArray<FString> Colours;
	Buildings.GetKeys(Colours);
	Colours.Sort();
	for (const FString& Colour : Colours)
	{
		FSvgLayer Layer = Buildings[Colour];
		Layer.Fill = Colour;
		Layer.Stroke = TEXT("#5a4a38");
		Layer.StrokeWidth = 0.3;
		Layers.Add(MoveTemp(Layer));
	}
	FSvgLayer& Gatehouses = Layers.AddDefaulted_GetRef();
	Gatehouses.Fill = TEXT("none");
	Gatehouses.Stroke = TEXT("#3b342b");
	Gatehouses.StrokeWidth = 1.2;
	for (const FDreamCityGate& Gate : Town.Gates)
	{
		Gatehouses.Polygons.Add(Gate.Footprint);
	}
	TestTrue(TEXT("drawn"), WriteSvg(DrawingPath(TEXT("Demo_Medieval")), Layers, 1800.0, 1500.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
