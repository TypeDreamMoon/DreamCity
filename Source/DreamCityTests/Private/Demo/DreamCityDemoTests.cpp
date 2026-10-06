// Copyright DreamMoon. All Rights Reserved.

// An island town from its roads to its buildings. A coast and three arterials are authored; a patchwork of
// districts is laid in the blocks they close; every patch gets a grid of its own; the streets are shaped and the lots
// cut; heights drift with a noise field; and every lot is built with the Kyoto grammar. What comes out is drawn.

#include "DreamCityBlocks.h"
#include "DreamCityFills.h"
#include "DreamCityLayout.h"
#include "DreamCityNoise.h"
#include "DreamCityRandom.h"
#include "DreamCityRoadNetwork.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDemoTests
{
	using namespace DreamCityTests;

	const FName ArterialClass = TEXT("Arterial");
	const FName CollectorClass = TEXT("Collector");
	const FName LocalClass = TEXT("Local");

	/** About 600 m across: an irregular coast, two winding arterials and a straight one across them. */
	TArray<FDreamCityRoad> IslandRoads()
	{
		TArray<FDreamCityRoad> Roads;
		TArray<FVector2D> Coast;
		for (int32 Step = 0; Step < 48; ++Step)
		{
			const double Angle = UE_DOUBLE_TWO_PI * Step / 48;
			const double Radius = 300.0 * (1.0 + 0.12 * FMath::Sin(3 * Angle + 0.7) + 0.07 * FMath::Sin(5 * Angle + 2.1));
			Coast.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
		}
		Roads.Add(MakeBoundary(TEXT("Coast"), Coast));

		TArray<FVector2D> West;
		TArray<FVector2D> North;
		for (int32 Step = 0; Step <= 34; ++Step)
		{
			const double T = -400.0 + Step * 800.0 / 34;
			West.Emplace(T, 30.0 * FMath::Sin(T / 120.0));
			North.Emplace(-20.0 + 40.0 * FMath::Sin(T / 150.0), T);
		}
		Roads.Add(MakeRoad(TEXT("A"), West, 18.0, 4.0, false, 0, ArterialClass));
		Roads.Add(MakeRoad(TEXT("B"), North, 18.0, 4.0, false, 0, ArterialClass));
		Roads.Add(MakeRoad(TEXT("C"), { FVector2D(-330, -270), FVector2D(330, 230) }, 16.0, 4.0, false, 0, ArterialClass));
		return Roads;
	}

	FDreamCityRoad Laid(const FDreamCityFillRoad& Fill, const double WidthMetres, const double SidewalkMetres)
	{
		FDreamCityRoad Road;
		Road.ParentEdge = Fill.ParentEdge;
		Road.ParentRecipe = Fill.Recipe;
		Road.Class = Fill.Class;
		Road.Width = WidthMetres * 100.0;
		Road.Sidewalk = SidewalkMetres * 100.0;
		for (const FVector2D& Point : Fill.Points)
		{
			Road.Points.Add(FVector(Point, 0.0));
		}
		return Road;
	}

	FDreamCityStreetSettings StreetClasses()
	{
		FDreamCityStreetSettings Settings;
		FDreamCityStreetClass& Main = Settings.Classes.Add(ArterialClass);
		Main.ForwardLanes = 2;
		Main.BackwardLanes = 2;
		Main.Median = 200;
		Main.CornerRadius = 900;
		Main.CrossingDepth = 400;
		Main.Rank = 3;
		FDreamCityStreetClass& Middle = Settings.Classes.Add(CollectorClass);
		Middle.CornerRadius = 700;
		Middle.CrossingDepth = 300;
		Middle.Rank = 2;
		FDreamCityStreetClass& Small = Settings.Classes.Add(LocalClass);
		Small.CornerRadius = 450;
		Small.CrossingDepth = 250;
		return Settings;
	}

	FString HeightColour(const double Height)
	{
		static const TCHAR* Colours[] = { TEXT("#d8cbb3"), TEXT("#c9b38f"), TEXT("#b39a74"), TEXT("#987f5e"), TEXT("#7c654b") };
		const int32 Bucket = FMath::Clamp(FMath::FloorToInt32((Height - 700.0) / 200.0), 0, 4);
		return Colours[Bucket];
	}
}

using namespace DreamCityDemoTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDemoIslandTest, "DreamCity.Demo.AnIslandTownFromItsRoadsToItsBuildings",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDemoIslandTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	const FDreamCityId City = DreamCity::CityId(TEXT("Island"));
	const uint64 Root = DreamCity::SeedRoot(City, 7);
	const FDreamCityId Town = FDreamCityIdBuilder(EDreamCityIdKind::District, City).Text(TEXT("Town")).Build();
	const uint64 TownSeed = DreamCity::SeedFor(Root, Town);

	// The blocks the authored roads close, each laid out as a patchwork of districts with collectors between.
	TArray<FDreamCityRoad> Roads = IslandRoads();
	const FDreamCityNetworkResult Authored = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings());
	const FDreamCityBlocksResult Primary = DreamCity::FindBlocks(Authored.Network);
	TestTrue(FString::Printf(TEXT("the arterials close blocks on the island (%d)"), Primary.Blocks.Num()), Primary.Blocks.Num() >= 4);
	TArray<FDreamCityPatch> Patches;
	for (const FDreamCityBlock& Block : Primary.Blocks)
	{
		FDreamCityPatchworkSettings Settings;
		Settings.Spacing = 16000;
		Settings.Jitter = 0.6;
		Settings.Class = CollectorClass;
		const FDreamCityFillResult Patchwork = FillPatchwork(DreamCity::FillFrameOf(Authored.Network, Block, Town, TownSeed), Settings);
		for (const FDreamCityFillRoad& Road : Patchwork.Roads)
		{
			Roads.Add(Laid(Road, 12.0, 3.0));
		}
		Patches.Append(Patchwork.Patches);
	}

	// Every patch's blocks get a grid of the patch's own: its spacing, turn, jitter and merges drawn from its seed.
	const FDreamCityNetworkResult Patched = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings());
	const FDreamCityBlocksResult Secondary = DreamCity::FindBlocks(Patched.Network);
	for (const FDreamCityBlock& Block : Secondary.Blocks)
	{
		const FDreamCityPatch* Patch = nullptr;
		for (const FDreamCityPatch& Each : Patches)
		{
			if (!Patch || FVector2D::DistSquared(Block.Centroid, Each.Site) < FVector2D::DistSquared(Block.Centroid, Patch->Site))
			{
				Patch = &Each;
			}
		}
		if (!Patch)
		{
			continue;
		}
		FDreamCityRandom Random(Patch->Seed);
		FDreamCityGridSettings Grid;
		Grid.Cell = FVector2D(Random.Range(5500, 9000), Random.Range(3500, 6000));
		Grid.Turn = FMath::DegreesToRadians(Random.Range(-8.0, 8.0));
		Grid.Jitter = Random.Range(0.0, 0.3);
		Grid.Merge = Random.Range(0.0, 0.2);
		Grid.Class = LocalClass;
		for (const FDreamCityFillRoad& Road : FillGrid(DreamCity::FillFrameOf(Patched.Network, Block, Patch->Id, Patch->Seed), Grid).Roads)
		{
			Roads.Add(Laid(Road, 8.0, 2.0));
		}
	}

	// Streets and lots.
	FDreamCityLayoutInput Input;
	Input.City = TEXT("Island");
	Input.Seed = 7;
	Input.Roads = Roads;
	Input.Streets = StreetClasses();
	Input.Lots.FrontageMin = 700;
	Input.Lots.FrontageMax = 1400;
	Input.Lots.FrontageSkew = 1.4;
	Input.Lots.Wide = 0.1;
	Input.Lots.MaxDepth = 2400;
	Input.Lots.Angle = 2;
	Input.Lots.MinArea = 60.0 * 1.0e4;
	Input.Lots.bPartyWalls = true;
	FDreamCityLayout Layout = RunLayout(*this, Input, /*bAllowErrors=*/true);
	TestFalse(TEXT("the layout has no errors"), Layout.HasErrors());
	TestTrue(FString::Printf(TEXT("a town of lots (%d roads, %d blocks, %d lots)"), Layout.Network.ParentEdges.Num(), Layout.Blocks.Num(), Layout.Lots.Num()), Layout.Lots.Num() > 300);

	// Heights drift across the town; shared walls rise as high as the lower of their two buildings.
	const FDreamCityNoise Heights(DreamCity::SeedFor(Root, TEXT("noise/height")));
	for (FDreamCityLot& Lot : Layout.Lots)
	{
		FVector2D Centroid = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Centroid += Point / Lot.Polygon.Num();
		}
		Lot.Values.Add(DreamCity::LotValues::Height, FMath::Lerp(700.0, 1700.0, Heights.Sample(Centroid, 20000.0, 2)));
	}
	DreamCity::ResolvePartyTops(Layout.Lots);

	// Every lot built.
	FString Source;
	FDreamCityGrammarIR Kyoto;
	const FDreamCityKit Kit = Grammar::KyotoKit();
	if (!Grammar::LoadSource(*this, TEXT("Kyoto.dcg"), Source) || !Grammar::CompileGrammar(*this, Source, TEXT("Kyoto"), Kyoto, &Kit))
	{
		return false;
	}
	int32 Built = 0;
	int32 Pieces = 0;
	TArray<FString> Problems;
	FSvgLayer Ridges;
	Ridges.Stroke = TEXT("#4a3b2c");
	Ridges.StrokeWidth = 0.8;
	TMap<FString, FSvgLayer> Buildings;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const FDreamCityGrammarOutput Output = DreamCity::Grammar::Expand(Lot, Kyoto, Kit, FDreamCityExpandOptions());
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
		FSvgLayer& Layer = Buildings.FindOrAdd(HeightColour(Lot.Values.FindRef(DreamCity::LotValues::Height)));
		Layer.Polygons.Add(Lot.Polygon);
	}
	TestTrue(FString::Printf(TEXT("nearly every lot is built (%d of %d, %d pieces)"), Built, Layout.Lots.Num(), Pieces), Built >= Layout.Lots.Num() * 9 / 10);
	TestTrue(FString::Printf(TEXT("without errors (%s)"), *FString::Join(Problems, TEXT(", "))), Problems.IsEmpty());

	// The drawing: streets, then the buildings by height, their ridges on top.
	DrawLayout(*this, TEXT("Demo_Island_Streets"), Layout);
	TArray<FSvgLayer> Layers;
	FSvgLayer& Water = Layers.AddDefaulted_GetRef();
	Water.Fill = TEXT("#e9eef0");
	Water.Stroke = TEXT("#9fb3bf");
	Water.StrokeWidth = 1.5;
	for (const FDreamCityRoad& Road : Input.Roads)
	{
		if (Road.Kind == EDreamCityRoadKind::Boundary)
		{
			TArray<FVector2D>& Ring = Water.Polygons.AddDefaulted_GetRef();
			for (const FVector& Point : Road.Points)
			{
				Ring.Add(FVector2D(Point));
			}
		}
	}
	FSvgLayer& Paving = Layers.AddDefaulted_GetRef();
	Paving.Fill = TEXT("#6a6f76");
	Paving.Stroke = TEXT("none");
	for (int32 Node = 0; Node < Layout.Streets.Junctions.Num(); ++Node)
	{
		Paving.Polygons.Append(Layout.Streets.NodeSurface(Node));
	}
	for (int32 SubEdge = 0; SubEdge < Layout.Streets.Roads.Num(); ++SubEdge)
	{
		Paving.Polygons.Append(Layout.Streets.RoadSurface(SubEdge));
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
	Layers.Add(Ridges);
	TestTrue(TEXT("drawn"), WriteSvg(DrawingPath(TEXT("Demo_Island")), Layers, 1800.0, 1500.0));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
