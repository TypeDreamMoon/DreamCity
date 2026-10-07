// Copyright DreamMoon. All Rights Reserved.

// An island town from its text to its buildings. Tests/City/Island.dct draws a coast and three arterials, two of
// them splines in the level; the blocks they close are a patchwork, and each patch is a harbour along the coast, the
// old town round the centre with its organic lanes and its market, or dense or sparse by the noise field, with streets
// of its own; a clock tower stands on the old town's square. Every lot is built with its grammar -- Kyoto or
// NY_Tower -- and the town is drawn by district.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDemoTests
{
	using namespace DreamCityTests;

	/** In the order Island.dct declares them: the patchwork, then its patches. */
	enum EIslandDistrict
	{
		IslandPatchwork,
		IslandHarbour,
		IslandOldTown,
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

	/** The splines Island.dct reads, as the editor reads them from the level: the coast, and the arterials A and B. */
	FDctSplineTable IslandSplines()
	{
		FDctSplineTable Table;
		TArray<FVector> Coast;
		for (const FVector2D& Point : IslandCoast())
		{
			Coast.Emplace(Point.X * 100.0, Point.Y * 100.0, 0.0);
		}
		Table.Add(TEXT("/Game/Island/Coast"), NameGuid(TEXT("Coast")), Coast, true);
		TArray<FVector> West;
		TArray<FVector> North;
		for (int32 Step = 0; Step <= 34; ++Step)
		{
			const double T = -400.0 + Step * 800.0 / 34;
			West.Emplace(T * 100.0, 30.0 * FMath::Sin(T / 120.0) * 100.0, 0.0);
			North.Emplace((-20.0 + 40.0 * FMath::Sin(T / 150.0)) * 100.0, T * 100.0, 0.0);
		}
		Table.Add(TEXT("/Game/Island/A"), NameGuid(TEXT("A")), West);
		Table.Add(TEXT("/Game/Island/B"), NameGuid(TEXT("B")), North);
		return Table;
	}

	FString DistrictColour(const int32 District, const double Height)
	{
		// Muted, and darker as the buildings rise.
		static const TCHAR* Shades[5][3] = {
			{ TEXT("#cfcac0"), TEXT("#bdb6a9"), TEXT("#a9a192") },
			{ TEXT("#b8c4c9"), TEXT("#9fb0b7"), TEXT("#869ba4") },
			{ TEXT("#d8c3a0"), TEXT("#c6ab82"), TEXT("#ae9168") },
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

	FString Source;
	if (!LoadCitySource(*this, TEXT("Island.dct"), Source))
	{
		return false;
	}
	const FDctSplineTable Splines = IslandSplines();
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source, &Splines);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestFalse(TEXT("the text compiles"), Compiled.HasErrors());
	TestFalse(TEXT("with nothing to say but that its imports are not resolved yet"), Compiled.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code != DreamCity::DctCodes::ImportNotResolved;
	}));
	if (Compiled.HasErrors())
	{
		return false;
	}
	const FDreamCityDefinition& Definition = Compiled.City;
	const FDreamCityLayout Town = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("the town has no errors"), Town.HasErrors());
	TestTrue(FString::Printf(TEXT("a town of lots (%d roads, %d blocks, %d lots)"), Town.Network.ParentEdges.Num(), Town.Blocks.Num(), Town.Lots.Num()), Town.Lots.Num() > 300);

	// A block its streets paved over, or too small to cut, gives up a road a fill laid and joins a neighbour: none is
	// left empty that a fill's road bounds.
	{
		TArray<int32> LotsPerBlock;
		LotsPerBlock.SetNumZeroed(Town.Blocks.Num());
		for (const FDreamCityLot& Lot : Town.Lots)
		{
			const int32 Block = Town.FindBlock(Lot.Face);
			if (Block != INDEX_NONE)
			{
				++LotsPerBlock[Block];
			}
		}
		int32 Empty = 0;
		int32 EmptyWithFillSide = 0;
		for (int32 Block = 0; Block < Town.Blocks.Num(); ++Block)
		{
			if (LotsPerBlock[Block] > 0)
			{
				continue;
			}
			++Empty;
			EmptyWithFillSide += Town.Blocks[Block].Sides.ContainsByPredicate([&Town](const FDreamCityBlockSide& Side)
			{
				const FDreamCityParentEdge& Parent = Town.Network.ParentEdges[Town.Network.SubEdges[Side.SubEdge].ParentIndex];
				return Parent.Kind == EDreamCityRoadKind::Road && !Parent.Source.IsValid();
			}) ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("no empty block a fill's road bounds (%d of %d blocks empty)"), Empty, Town.Blocks.Num()), EmptyWithFillSide, 0);
	}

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
	int32 TowerPieces = 0;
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
		const bool bLandmark = Lot.Values.FindRef(DreamCity::LotValues::Landmark) == 1.0;
		TowerPieces += bLandmark ? Output.Instances.Num() : 0;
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
		Buildings.FindOrAdd(bLandmark ? FString(TEXT("#8f8aa3")) : DistrictColour(District, Lot.Values.FindRef(DreamCity::LotValues::Height))).Polygons.Add(Lot.Polygon);
	}
	TestTrue(FString::Printf(TEXT("every district has lots (harbour %d, old town %d, dense %d, sparse %d)"), PerDistrict.FindRef(IslandHarbour),
		PerDistrict.FindRef(IslandOldTown), PerDistrict.FindRef(IslandDense), PerDistrict.FindRef(IslandSparse)),
		PerDistrict.FindRef(IslandHarbour) > 0 && PerDistrict.FindRef(IslandOldTown) > 0 && PerDistrict.FindRef(IslandDense) > 0 && PerDistrict.FindRef(IslandSparse) > 0);
	TestTrue(FString::Printf(TEXT("nearly every lot not reserved is built (%d of %d, %d pieces, %d reserved)"), Built, Town.Lots.Num() - Reserved, Pieces, Reserved),
		Built >= (Town.Lots.Num() - Reserved) * 9 / 10 && Reserved > 0);
	TestTrue(FString::Printf(TEXT("without errors (%s)"), *FString::Join(Problems, TEXT(", "))), Problems.IsEmpty());
	TestTrue(FString::Printf(TEXT("the clock tower is built (%d pieces)"), TowerPieces), Town.FindLot(DreamCity::LandmarkId(City, TEXT("ClockTower"))) != INDEX_NONE && TowerPieces > 0);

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
