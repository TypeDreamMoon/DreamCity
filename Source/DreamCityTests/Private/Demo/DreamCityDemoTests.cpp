// Copyright DreamMoon. All Rights Reserved.

// An island town from its definition to its buildings. A coast and three arterials are drawn; the blocks they close
// are a patchwork, and each patch is a harbour along the coast, the old town round the centre with its organic lanes
// and its market, or dense or sparse by the noise field, with streets of its own. Every lot is built with its
// district's grammar -- Kyoto or NY_Tower -- and the town is drawn by district.

#include "DreamCityCity.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDemoTests
{
	using namespace DreamCityTests;

	enum EIslandDistrict
	{
		IslandHarbour,
		IslandOldTown,
		IslandPatchwork,
		IslandDense,
		IslandSparse,
	};

	TArray<FVector2D> IslandCoast()
	{
		TArray<FVector2D> Coast;
		for (int32 Step = 0; Step < 48; ++Step)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Step / 48;
			const double Radius = 300.0 * (1.0 + 0.12 * FMath::Sin(3 * Angle + 0.7) + 0.07 * FMath::Sin(5 * Angle + 2.1));
			Coast.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		return Coast;
	}

	FDreamCityRoadClass RoadClass(const TCHAR* Name, const double Width, const double Sidewalk, const int32 Rank, const double Corner, const double Crossing)
	{
		FDreamCityRoadClass Class;
		Class.Name = Name;
		Class.Width = Width;
		Class.Sidewalk = Sidewalk;
		Class.Street.Rank = Rank;
		Class.Street.CornerRadius = Corner;
		Class.Street.CrossingDepth = Crossing;
		return Class;
	}

	FDreamCityLotRules LotRules(const double FrontageMin, const double FrontageMax, const double Depth, const bool bParty)
	{
		FDreamCityLotRules Rules;
		Rules.FrontageMin = FrontageMin;
		Rules.FrontageMax = FrontageMax;
		Rules.FrontageSkew = 1.4;
		Rules.Wide = 0.1;
		Rules.MaxDepth = Depth;
		Rules.Angle = 2;
		Rules.MinArea = 50.0 * 1.0e4;
		Rules.bPartyWalls = bParty;
		return Rules;
	}

	FDreamCityDefinition Island()
	{
		FDreamCityDefinition City;
		City.City = TEXT("Island");
		City.Seed = 7;
		const TArray<FVector2D> Coast = IslandCoast();
		City.Roads.Add(MakeBoundary(TEXT("Coast"), Coast));
		TArray<FVector2D> West;
		TArray<FVector2D> North;
		for (int32 Step = 0; Step <= 34; ++Step)
		{
			const double T = -400.0 + Step * 800.0 / 34;
			West.Emplace(T, 30.0 * FMath::Sin(T / 120.0));
			North.Emplace(-20.0 + 40.0 * FMath::Sin(T / 150.0), T);
		}
		City.Roads.Add(MakeRoad(TEXT("A"), West, 18.0, 4.0, false, 0, TEXT("Arterial")));
		City.Roads.Add(MakeRoad(TEXT("B"), North, 18.0, 4.0, false, 0, TEXT("Arterial")));
		City.Roads.Add(MakeRoad(TEXT("C"), { FVector2D(-330, -270), FVector2D(330, 230) }, 16.0, 4.0, false, 0, TEXT("Arterial")));
		City.Classes = { RoadClass(TEXT("Arterial"), 1800, 400, 3, 900, 400), RoadClass(TEXT("Collector"), 1200, 300, 2, 700, 300),
			RoadClass(TEXT("Local"), 800, 200, 1, 450, 250), RoadClass(TEXT("Lane"), 600, 150, 1, 300, 0) };
		City.Classes[0].Street.ForwardLanes = 2;
		City.Classes[0].Street.BackwardLanes = 2;
		City.Classes[0].Street.Median = 200;
		TArray<FVector2D> CoastCm;
		for (const FVector2D& Point : Coast)
		{
			CoastCm.Add(Point * 100.0);
		}
		City.Areas.Add(TEXT("Coast"), CoastCm);
		TArray<FVector2D> Centre;
		for (int32 Step = 0; Step < 24; ++Step)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Step / 24;
			Centre.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * 13000.0);
		}
		City.Areas.Add(TEXT("Centre"), Centre);

		FDreamCityExprBuilder Build(City.Expressions);
		City.Districts.SetNum(5);

		// The harbour: patches within 90 m of the coast. Long low sheds on wide lots.
		FDreamCityDistrictRules& Harbour = City.Districts[IslandHarbour];
		Harbour.Name = TEXT("Harbour");
		Harbour.Where = Build.Op(EDreamCityExprOp::Less, Build.Named(EDreamCityExprOp::Distance, TEXT("Coast")), Build.Constant(9000));
		Harbour.Fill.Kind = EDreamCityFillKind::Grid;
		Harbour.Fill.Grid.Cell = FVector2D(9000, 6000);
		Harbour.Fill.Grid.Jitter = 0.2;
		Harbour.Fill.Grid.Class = TEXT("Local");
		Harbour.Lots = LotRules(1400, 2400, 3000, false);
		Harbour.Height = Build.Range(700, 1100);
		Harbour.Grammars = { { TEXT("Kyoto"), 1.0 } };

		// The old town: patches round the centre, organic lanes, low houses built against each other, one market.
		FDreamCityDistrictRules& OldTown = City.Districts[IslandOldTown];
		OldTown.Name = TEXT("OldTown");
		OldTown.Where = Build.Named(EDreamCityExprOp::Inside, TEXT("Centre"));
		OldTown.Fill.Kind = EDreamCityFillKind::Organic;
		OldTown.Fill.Organic.Spacing = 3200;
		OldTown.Fill.Organic.Drop = 0.15;
		OldTown.Fill.Organic.Class = TEXT("Lane");
		OldTown.Lots = LotRules(550, 950, 1600, true);
		OldTown.Height = Build.Range(600, 1000, 1.5);
		OldTown.Grammars = { { TEXT("Kyoto"), 1.0 } };
		FDreamCityReservation Market;
		Market.Name = TEXT("Market");
		Market.Count = 1;
		OldTown.Reserve = { Market };
		OldTown.ReserveScores = { Build.Op(EDreamCityExprOp::Negate, Build.Named(EDreamCityExprOp::Distance, TEXT("Arterial"))) };

		// Every block a patchwork; every patch a harbour, the old town, or dense or sparse by the noise field.
		FDreamCityDistrictRules& Patchwork = City.Districts[IslandPatchwork];
		Patchwork.Name = TEXT("Patchwork");
		Patchwork.Fill.Kind = EDreamCityFillKind::Patchwork;
		Patchwork.Fill.Patchwork.Spacing = 16000;
		Patchwork.Fill.Patchwork.Jitter = 0.6;
		Patchwork.Fill.Patchwork.Class = TEXT("Collector");
		Patchwork.PatchDistricts = { IslandHarbour, IslandOldTown, IslandDense, IslandSparse };
		Patchwork.Lots = LotRules(1000, 1600, 2400, true);

		FDreamCityDistrictRules& Dense = City.Districts[IslandDense];
		Dense.Name = TEXT("Dense");
		Dense.Where = Build.Op(EDreamCityExprOp::Greater, Build.Noise(20000, 2), Build.Constant(0.5));
		Dense.Fill.Kind = EDreamCityFillKind::Grid;
		Dense.Fill.Grid.Cell = FVector2D(5500, 3800);
		Dense.Fill.Grid.Turn = FMath::DegreesToRadians(4.0);
		Dense.Fill.Grid.Jitter = 0.15;
		Dense.Fill.Grid.Merge = 0.1;
		Dense.Fill.Grid.Class = TEXT("Local");
		Dense.Lots = LotRules(900, 1500, 2200, true);
		Dense.Height = Build.Op(EDreamCityExprOp::Lerp, Build.Constant(1800), Build.Constant(6000), Build.Noise(12000));
		Dense.Grammars = { { TEXT("NY_Tower"), 3.0 }, { TEXT("Kyoto"), 1.0 } };
		FDreamCityReservation Square;
		Square.Name = TEXT("Square");
		Square.Share = 0.05;
		Dense.Reserve = { Square };
		Dense.ReserveScores = { INDEX_NONE };

		FDreamCityDistrictRules& Sparse = City.Districts[IslandSparse];
		Sparse.Name = TEXT("Sparse");
		Sparse.Fill.Kind = EDreamCityFillKind::Grid;
		Sparse.Fill.Grid.Cell = FVector2D(8500, 5500);
		Sparse.Fill.Grid.Turn = FMath::DegreesToRadians(-6.0);
		Sparse.Fill.Grid.Jitter = 0.25;
		Sparse.Fill.Grid.Merge = 0.15;
		Sparse.Fill.Grid.Class = TEXT("Local");
		Sparse.Lots = LotRules(1200, 2000, 2600, false);
		Sparse.Height = Build.Range(800, 1400);
		Sparse.Grammars = { { TEXT("Kyoto"), 1.0 } };
		FDreamCityReservation Park;
		Park.Name = TEXT("Park");
		Park.Share = 0.1;
		Sparse.Reserve = { Park };
		Sparse.ReserveScores = { INDEX_NONE };
		return City;
	}

	FString DistrictColour(const int32 District, const double Height)
	{
		// Muted, and darker as the buildings rise.
		static const TCHAR* Shades[5][3] = {
			{ TEXT("#b8c4c9"), TEXT("#9fb0b7"), TEXT("#869ba4") },
			{ TEXT("#d8c3a0"), TEXT("#c6ab82"), TEXT("#ae9168") },
			{ TEXT("#cfcac0"), TEXT("#bdb6a9"), TEXT("#a9a192") },
			{ TEXT("#c9b1a6"), TEXT("#b3968a"), TEXT("#987a6e") },
			{ TEXT("#c7c9b0"), TEXT("#b1b495"), TEXT("#989b7b") },
		};
		const int32 Band = Height < 1200 ? 0 : (Height < 3000 ? 1 : 2);
		return Shades[FMath::Clamp(District, 0, 4)][Band];
	}
}

using namespace DreamCityDemoTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDemoIslandTest, "DreamCity.Demo.AnIslandTownFromItsDefinitionToItsBuildings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDemoIslandTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	const FDreamCityDefinition Definition = Island();
	const FDreamCityLayout Town = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("the town has no errors"), Town.HasErrors());
	TestTrue(FString::Printf(TEXT("a town of lots (%d roads, %d blocks, %d lots)"), Town.Network.ParentEdges.Num(), Town.Blocks.Num(), Town.Lots.Num()), Town.Lots.Num() > 300);

	const FDreamCityId City = DreamCity::CityId(Definition.City);
	TArray<FDreamCityId> Districts;
	for (const FDreamCityDistrictRules& Rules : Definition.Districts)
	{
		Districts.Add(DreamCity::DistrictId(City, Rules.Name));
	}

	// Every lot built with its district's grammar; reserved lots are left open.
	FString KyotoSource;
	FString NySource;
	FDreamCityGrammarIR Kyoto;
	FDreamCityGrammarIR Tower;
	const FDreamCityKit KyotoKit = Grammar::KyotoKit();
	const FDreamCityKit NyKit = Grammar::NyKit();
	if (!Grammar::LoadSource(*this, TEXT("Kyoto.dcg"), KyotoSource) || !Grammar::CompileGrammar(*this, KyotoSource, TEXT("Kyoto"), Kyoto, &KyotoKit)
		|| !Grammar::LoadSource(*this, TEXT("NY_Tower.dcg"), NySource) || !Grammar::CompileGrammar(*this, NySource, TEXT("NY_Tower"), Tower, &NyKit))
	{
		return false;
	}
	TMap<FString, FSvgLayer> Buildings;
	FSvgLayer Open;
	Open.Fill = TEXT("#a7b79a");
	Open.Stroke = TEXT("#7f8f72");
	Open.StrokeWidth = 0.3;
	FSvgLayer Ridges;
	Ridges.Stroke = TEXT("#4a3b2c");
	Ridges.StrokeWidth = 0.6;
	TMap<int32, int32> PerDistrict;
	int32 Built = 0;
	int32 Reserved = 0;
	int32 Pieces = 0;
	TArray<FString> Problems;
	for (const FDreamCityLot& Lot : Town.Lots)
	{
		const int32 District = Districts.IndexOfByKey(Lot.District);
		++PerDistrict.FindOrAdd(District);
		if (Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0)
		{
			++Reserved;
			Open.Polygons.Add(Lot.Polygon);
			continue;
		}
		const bool bTower = Lot.Grammar == TEXT("NY_Tower");
		const FDreamCityGrammarOutput Output = DreamCity::Grammar::Expand(Lot, bTower ? Tower : Kyoto, bTower ? NyKit : KyotoKit, FDreamCityExpandOptions());
		Built += Output.Instances.IsEmpty() ? 0 : 1;
		Pieces += Output.Instances.Num();
		for (const FDreamCityDiagnostic& Diagnostic : Output.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Problems.AddUnique(Diagnostic.Code);
			}
		}
		for (const FDreamCityGrammarRoofLine& Line : Output.RoofLines)
		{
			Ridges.Lines.Add({ FVector2D(Line.A), FVector2D(Line.B) });
		}
		Buildings.FindOrAdd(DistrictColour(District, Lot.Values.FindRef(DreamCity::LotValues::Height))).Polygons.Add(Lot.Polygon);
	}
	TestTrue(FString::Printf(TEXT("every district has lots (harbour %d, old town %d, dense %d, sparse %d)"), PerDistrict.FindRef(IslandHarbour),
		PerDistrict.FindRef(IslandOldTown), PerDistrict.FindRef(IslandDense), PerDistrict.FindRef(IslandSparse)),
		PerDistrict.FindRef(IslandHarbour) > 0 && PerDistrict.FindRef(IslandOldTown) > 0 && PerDistrict.FindRef(IslandDense) > 0 && PerDistrict.FindRef(IslandSparse) > 0);
	TestTrue(FString::Printf(TEXT("nearly every lot not reserved is built (%d of %d, %d pieces, %d reserved)"), Built, Town.Lots.Num() - Reserved, Pieces, Reserved),
		Built >= (Town.Lots.Num() - Reserved) * 9 / 10 && Reserved > 0);
	TestTrue(FString::Printf(TEXT("without errors (%s)"), *FString::Join(Problems, TEXT(", "))), Problems.IsEmpty());

	// The drawing: water, the streets, the buildings by district and height, open ground, ridges on top.
	DrawLayout(*this, TEXT("Demo_Island_Streets"), Town);
	TArray<FSvgLayer> Layers;
	FSvgLayer& Water = Layers.AddDefaulted_GetRef();
	Water.Fill = TEXT("#e9eef0");
	Water.Stroke = TEXT("#9fb3bf");
	Water.StrokeWidth = 1.5;
	Water.Polygons.Add(Definition.Areas[TEXT("Coast")]);
	FSvgLayer& Paving = Layers.AddDefaulted_GetRef();
	Paving.Fill = TEXT("#6a6f76");
	Paving.Stroke = TEXT("none");
	for (int32 Node = 0; Node < Town.Streets.Junctions.Num(); ++Node)
	{
		Paving.Polygons.Append(Town.Streets.NodeSurface(Node));
	}
	for (int32 SubEdge = 0; SubEdge < Town.Streets.Roads.Num(); ++SubEdge)
	{
		Paving.Polygons.Append(Town.Streets.RoadSurface(SubEdge));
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
	Layers.Add(Open);
	Layers.Add(Ridges);
	TestTrue(TEXT("drawn"), WriteSvg(DrawingPath(TEXT("Demo_Island")), Layers, 1800.0, 1500.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
