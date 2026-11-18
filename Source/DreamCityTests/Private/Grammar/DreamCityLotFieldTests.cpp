// Copyright DreamMoon. All Rights Reserved.

// A building's grammar reads the city's fields as its lot has them: once, at the lot's centre, before it grows -- what a
// hand painted there over what the lot's district gives, else the field's default -- kept on the lot, so that a city grown
// at run time reads what the bake read, and a change to a district's field grows only that district's lots again. A field
// the city does not declare reads 0, and is said.

#include "DreamCityBuildings.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityFields.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLayout.h"
#include "DreamCityPaint.h"
#include "DreamCityPolygon.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLotFieldTests
{
	using namespace DreamCityTests;

	/** The small town's south half let go -- the block south of its main road -- its north half kept, but for what a hand
	 *  painted bare at its eastern end. */
	FFileTable FieldFiles(const TCHAR* WornUpkeep = TEXT("0.2"))
	{
		FFileTable Files = SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("    Boundary = rect"), TEXT("    field Upkeep = amount(Default = 0.9);\n    area South = polygon((-50m, -50m), (250m, -50m), (250m, 75m), (-50m, 75m));\n    Boundary = rect"));
		City = City.Replace(TEXT("    district All {"), *FString::Printf(TEXT("    district Worn {\n        Where   = inside(South);\n        Fill    = grid(Cell = (60m, 40m), Class = Road);\n        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);\n        Height  = 9m .. 15m;\n        Grammar = Box;\n        Upkeep  = %s;\n    }\n\n    district All {"), WornUpkeep));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall when field.Upkeep < 0.1 -> mesh(Kit.Panel, Material = "/Game/M_Bare")
    Wall when field.Upkeep < 0.5 -> mesh(Kit.Panel, Material = "/Game/M_Worn")
    Wall -> mesh(Kit.Panel, Material = "/Game/M_Kept")
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");
		return Files;
	}

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const FFileTable& Files)
	{
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		// Upkeep painted to nothing from 160 m east, the whole town's height.
		City.Definition.Paint.CellSize = 500.0;
		FDreamCityPaintLayer& Layer = City.Definition.Paint.Layers.AddDefaulted_GetRef();
		Layer.Name = TEXT("Upkeep");
		Layer.Kind = EDreamCityPaintKind::Amount;
		for (int32 Y = -4; Y <= 34; ++Y)
		{
			for (int32 X = 32; X <= 44; ++X)
			{
				Layer.Cells.Add(FIntPoint(X, Y), 0);
			}
		}
		return City;
	}

	/** The material of a building's walls; none for a building with none, or with walls of more than one. */
	FName WallsOf(const FDreamCityGrammarOutput& Building)
	{
		FName Walls;
		for (const FDreamCityGrammarInstance& Piece : Building.Instances)
		{
			if (!Walls.IsNone() && Piece.Material != Walls)
			{
				return NAME_None;
			}
			Walls = Piece.Material;
		}
		return Walls;
	}
}

using namespace DreamCityLotFieldTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotFieldSourcesTest, "DreamCity.Grammar.Fields.ABuildingReadsAFieldAsItsLotHasIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotFieldSourcesTest::RunTest(const FString& Parameters)
{
	const FFileTable Files = FieldFiles();
	const FDreamCityCompiledCity City = Compile(*this, Files);
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityId Worn = DreamCity::DistrictId(Built.Layout.City, TEXT("Worn"));
	const FName Upkeep(TEXT("Upkeep"));

	int32 Painted = 0;
	int32 OfDistrict = 0;
	int32 OfDefault = 0;
	int32 Wrong = 0;
	for (int32 Index = 0; Index < Built.Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Built.Layout.Lots[Index];
		if (Lot.Grammar != TEXT("Box") || Built.Buildings[Index].Instances.IsEmpty())
		{
			continue;
		}
		const double* Has = Lot.Fields.Find(Upkeep);
		if (!Has || Lot.Fields.Num() != 1)
		{
			++Wrong;
			continue;
		}
		const FVector2D Centre = DreamCity::Polygon::Centroid(Lot.Polygon);
		// Where it was painted the paint, whatever the district gives; a lot of the let-go district its 0.2; any other the
		// default. Between the middles of the last cell painted and the first not a lot reads a blend, and is counted with none.
		const double Expected = Centre.X >= 16250.0 ? 0.0 : Centre.X <= 15750.0 ? (Lot.District == Worn ? 0.2 : 0.9) : *Has;
		Painted += Centre.X >= 16250.0 ? 1 : 0;
		OfDistrict += Centre.X <= 15750.0 && Lot.District == Worn ? 1 : 0;
		OfDefault += Centre.X <= 15750.0 && Lot.District != Worn ? 1 : 0;
		const FName Walls = WallsOf(Built.Buildings[Index]);
		const FName ExpectedWalls(*Has < 0.1 ? TEXT("/Game/M_Bare") : *Has < 0.5 ? TEXT("/Game/M_Worn") : TEXT("/Game/M_Kept"));
		if (!FMath::IsNearlyEqual(*Has, Expected, 1e-9) || Walls != ExpectedWalls)
		{
			AddInfo(FString::Printf(TEXT("lot %s at (%.0f, %.0f): Upkeep %g, expected %g; walls %s"), *Lot.Id.ToString(), Centre.X, Centre.Y, *Has, Expected, *Walls.ToString()));
			++Wrong;
		}
	}
	TestTrue(FString::Printf(TEXT("lots of each source: painted %d, the district's %d, the default %d"), Painted, OfDistrict, OfDefault), Painted > 0 && OfDistrict > 0 && OfDefault > 0);
	TestEqual(TEXT("each lot has the field as its place gives it, and its grammar reads it"), Wrong, 0);

	// What the asset keeps grows at run time as the bake grew it.
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	int32 Regrown = 0;
	int32 Unlike = 0;
	for (int32 Index = 0; Index < Built.Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Built.Layout.Lots[Index];
		const int32 Kept = Data->FindLot(Lot.Id);
		if (Lot.Grammar != TEXT("Box") || Built.Buildings[Index].Instances.IsEmpty() || Kept == INDEX_NONE)
		{
			continue;
		}
		++Regrown;
		const FDreamCityBuilding Grown = DreamCity::GrowBuilding(Data->Lots[Kept], Data->Expansion);
		const FName Walls = WallsOf(Built.Buildings[Index]);
		const bool bSame = Grown.Pieces.Num() == Built.Buildings[Index].Instances.Num() && !Grown.Pieces.ContainsByPredicate([&Walls](const FDreamCityPlacedPiece& Piece)
		{
			return Piece.Materials.IsEmpty() || Piece.Materials[0] != Walls.ToString();
		});
		Unlike += bSame ? 0 : 1;
	}
	TestTrue(TEXT("the asset keeps the lots"), Regrown > 0);
	TestEqual(TEXT("a lot grown from the asset reads the field the bake read"), Unlike, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotFieldMissingTest, "DreamCity.Grammar.Fields.AFieldTheCityDoesNotDeclareReadsZeroAndIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotFieldMissingTest::RunTest(const FString& Parameters)
{
	const FDreamCityDcgResult Compiled = DreamCity::Dcg::Compile(TEXT(R"DCG(grammar Reads(Kit = "@test/kits/Box")
{
    Lot when field.Wealth.max > 0.5 -> Rich
    Lot when field.Missing == 0 -> Poor
    Lot -> nil
    Rich -> extrude(3m) mesh(Kit.Panel)
    Poor -> extrude(3m) mesh(Kit.Panel, Material = "/Game/M_Poor")
}
)DCG"), TEXT("Reads.dcg"));
	const FDreamCityGrammarIR* Grammar = Compiled.Find(TEXT("Reads"));
	if (!TestFalse(TEXT("a grammar reads fields, and their most and least"), Compiled.HasErrors()) || !TestNotNull(TEXT("the grammar"), Grammar))
	{
		return false;
	}
	// And Upkeep, which a piece that says no grime of its own is as grimy by.
	TestTrue(TEXT("it says which fields it reads"), DreamCity::Grammar::FieldsRead(*Grammar) == TArray<FName>({ TEXT("Missing"), TEXT("Upkeep"), TEXT("Wealth") }));

	FDreamCityKit Kit;
	Kit.Name = TEXT("@test/kits/Box");
	Kit.AddSlot(TEXT("Panel"), FVector(300, 300, 20));
	FDreamCityLot Lot;
	Lot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("fields")).Build();
	Lot.Polygon = { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 1000), FVector2D(0, 1000) };
	Lot.Edges.SetNum(4);
	Lot.Edges[0].Category = EDreamCityEdgeCategory::Front;

	Lot.Fields.Add(TEXT("Wealth"), 0.8);
	const FDreamCityGrammarOutput Rich = DreamCity::Grammar::Expand(Lot, *Grammar, Kit);
	TestTrue(TEXT("a field the lot has is read"), Rich.Instances.Num() == 1 && Rich.Instances[0].Material.IsNone());

	Lot.Fields.Reset();
	const FDreamCityGrammarOutput Poor = DreamCity::Grammar::Expand(Lot, *Grammar, Kit);
	TestTrue(TEXT("one it has not reads 0"), Poor.Instances.Num() == 1 && Poor.Instances[0].Material == TEXT("/Game/M_Poor"));
	TestTrue(TEXT("and is said"), Poor.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == TEXT("DCG5052") && Each.Severity == EDreamCityDiagnosticSeverity::Warning;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotFieldCacheTest, "DreamCity.Grammar.Fields.ADistrictsFieldChangedGrowsOnlyItsLotsAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotFieldCacheTest::RunTest(const FString& Parameters)
{
	const FFileTable Before = FieldFiles(TEXT("0.2"));
	const FFileTable After = FieldFiles(TEXT("0.3"));
	const FDreamCityCompiledCity First = Compile(*this, Before);
	const FDreamCityCompiledCity Second = Compile(*this, After);
	if (First.HasErrors() || Second.HasErrors())
	{
		return false;
	}
	FDreamCityBuildCache Cache;
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(First, nullptr, nullptr, nullptr, false, &Cache);
	const FDreamCityId Worn = DreamCity::DistrictId(Built.Layout.City, TEXT("Worn"));
	int32 WornLots = 0;
	int32 Lots = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		if (Lot.Grammar == TEXT("Box"))
		{
			++Lots;
			// The paint holds a lot past the middle of its first cell whatever its district gives.
			WornLots += Lot.District == Worn && DreamCity::Polygon::Centroid(Lot.Polygon).X < 16250.0 ? 1 : 0;
		}
	}
	DreamCity::Project::BuildCity(Second, nullptr, nullptr, nullptr, false, &Cache);
	TestTrue(TEXT("the let-go district has lots"), WornLots > 0 && WornLots < Lots);
	TestEqual(TEXT("its lots, and only they, are grown again"), Cache.Buildings.Grown, WornLots);
	TestEqual(TEXT("every other is taken"), Cache.Buildings.Kept, Lots - WornLots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotAdvertisingTest, "DreamCity.Grammar.Fields.ALotKnowsHowFarItsCityLetsItAdvertise",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotAdvertisingTest::RunTest(const FString& Parameters)
{
	// The small town's walls as far as each lot may advertise: its south half Showcase, the rest General but for what a hand
	// painted None at its eastern end; and the same town with no such field.
	const auto Files = [](const bool bField)
	{
		FFileTable Out = FieldFiles();
		FString& City = Out.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("    field Upkeep = amount(Default = 0.9);\n"), bField
			? TEXT("    field Advertising = kinds(None = 0, Strict = 1, General = 2, Showcase = 3, Default = General);\n") : TEXT(""));
		City = City.Replace(TEXT("        Upkeep  = 0.2;\n"), bField ? TEXT("        Advertising = Showcase;\n") : TEXT(""));
		Out.Texts[TEXT("Lib/grammars/Box.dcg")] = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall when lot.advertising >= 3 -> mesh(Kit.Panel, Material = "/Game/M_Showcase")
    Wall when lot.advertising >= 2 -> mesh(Kit.Panel, Material = "/Game/M_General")
    Wall -> mesh(Kit.Panel, Material = "/Game/M_None")
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");
		return Out;
	};
	for (const bool bField : { true, false })
	{
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files(bField)));
		if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
		{
			return false;
		}
		City.Definition.Paint.CellSize = 500.0;
		FDreamCityPaintLayer& Layer = City.Definition.Paint.Layers.AddDefaulted_GetRef();
		Layer.Name = TEXT("Advertising");
		Layer.Kind = EDreamCityPaintKind::Kind;
		for (int32 Y = -4; Y <= 34; ++Y)
		{
			for (int32 X = 32; X <= 44; ++X)
			{
				Layer.Cells.Add(FIntPoint(X, Y), 0);
			}
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		const FDreamCityId Worn = DreamCity::DistrictId(Built.Layout.City, TEXT("Worn"));
		int32 Lots = 0;
		int32 Wrong = 0;
		int32 Said = 0;
		TSet<FName> Shown;
		for (int32 Index = 0; Index < Built.Layout.Lots.Num(); ++Index)
		{
			const FDreamCityLot& Lot = Built.Layout.Lots[Index];
			if (Lot.Grammar != TEXT("Box") || Built.Buildings[Index].Instances.IsEmpty())
			{
				continue;
			}
			++Lots;
			Said += Built.Buildings[Index].Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCG5051") || Each.Code == TEXT("DCG5052"); }).Num();
			// A painted cell's kind is its own, never blended: east of the first cell's start, None.
			const double Expected = !bField || DreamCity::Polygon::Centroid(Lot.Polygon).X >= 16000.0 ? 0.0 : Lot.District == Worn ? 3.0 : 2.0;
			const FName Walls = WallsOf(Built.Buildings[Index]);
			Shown.Add(Walls);
			Wrong += Lot.Values.FindRef(DreamCity::LotValues::Advertising) == Expected && (Expected > 0.0 || !Lot.Values.Contains(DreamCity::LotValues::Advertising))
				&& Walls == (Expected >= 3.0 ? TEXT("/Game/M_Showcase") : Expected >= 2.0 ? TEXT("/Game/M_General") : TEXT("/Game/M_None")) ? 0 : 1;
		}
		TestTrue(FString::Printf(TEXT("%s: lots grown (%d), each as far as it may advertise (%d not)"), bField ? TEXT("the field") : TEXT("no field"), Lots, Wrong), Lots > 6 && Wrong == 0);
		TestEqual(FString::Printf(TEXT("%s: what each lot shows"), bField ? TEXT("the field") : TEXT("no field")), Shown.Num(), bField ? 3 : 1);
		TestEqual(FString::Printf(TEXT("%s: and nothing said"), bField ? TEXT("the field") : TEXT("no field")), Said, 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
