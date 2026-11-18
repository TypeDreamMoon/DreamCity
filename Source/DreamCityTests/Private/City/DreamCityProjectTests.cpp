// Copyright DreamMoon. All Rights Reserved.

// A city compiled with what it names: the .dct finds its grammars through its imports and the grammars their kits
// through their Kit, every file is fingerprinted, every lot with a grammar is built, and what cannot be found is
// reported against the file that names it, where it names it; a problem the layout finds, where the .dct makes what it
// is about, a district or patch no block takes at it. Baked, it is an asset of triangles and instances an actor can draw.

#include "Components/StaticMeshComponent.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityProject.h"
#include "DreamCityRoadSurface.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityProjectTests
{
	using namespace DreamCityTests;

	const FDreamCityDiagnostic* FindDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	}

	/** A town whose layout has things to say: a road drawn in the text and one read from a spline, both wholly outside
	 *  the boundary, and a grid of cells too small for its junctions. */
	/** The grid's cells are too small for the junctions on its streets, and the city's pipeline names the steps that would leave
	 *  streets out for it, told to do nothing, so that what the layout finds is there to be said. */
	const TCHAR* const ProblemCity = TEXT(R"DCT(city Problems(Seed = 5)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        class Road { Width = 10m; Sidewalk = 2m; }
        Main   = line((-10m, 75m), (210m, 75m), Class = Road);
        Stray  = line((300m, 300m), (400m, 300m), Class = Road);
        Bypass = spline("Roads/Bypass", Class = Road); pipeline { Conform(MinAngle = 0deg, Clearance = 0m); JunctionRoom(Slack = 100000m); }
    }

    district Tight {
        Fill = grid(Cell = (16m, 16m), Class = Road);
    }
}
)DCT");

	/** A town with a district whose Where holds only far outside it, in no block, and a patchwork with a patch whose Where
	 *  does the same; the patchwork, and the district after them, do have blocks. */
	const TCHAR* const UnchosenCity = TEXT(R"DCT(city Unchosen(Seed = 4)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));
    area Away = polygon((400m, 400m), (500m, 400m), (500m, 500m), (400m, 500m));

    network {
        class Road { Width = 10m; Sidewalk = 2m; }
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
    }

    district Far {
        Where = inside(Away);
        Fill  = grid(Cell = (40m, 30m), Class = Road);
    }

    district Mixed {
        Where = block.y > 75m;
        Fill  = patchwork(Size = 40m, Class = Road);
        patch Lake  { Where = inside(Away); Fill = none; }
        patch Homes { Fill = grid(Cell = (30m, 20m), Class = Road); }
    }

    district Rest {
        Fill = grid(Cell = (40m, 30m), Class = Road);
    }
}
)DCT");

	/** A town a river parts and a wall stands in: the road across it is cut at the river's banks, the wall is two faces,
	 *  and a grid and a patchwork fill the rest. */
	const TCHAR* const OriginCity = TEXT(R"DCT(city Origins(Seed = 2)
{
    Boundary = rect(Size = (300m, 200m), Center = (150m, 100m));

    network {
        class Road { Width = 8m; Sidewalk = 2m; }
        Main  = line((-10m, 100m), (310m, 100m), Class = Road);
        River = water(line((150m, -10m), (150m, 210m)), Width = 20m, Bank = 4m);
        Walls = wall(polygon((20m, 120m), (120m, 120m), (120m, 190m), (20m, 190m)), Width = 3m, Gates = Road);
    }

    district East {
        Where = block.x > 150m;
        Fill  = patchwork(Size = 60m, Class = Road);
        patch Dense { Fill = grid(Cell = (30m, 20m), Class = Road); }
    }

    district West {
        Fill = grid(Cell = (40m, 30m), Class = Road);
        Lots = subdivide(Frontage = 10m .. 14m, MaxDepth = 18m);
    }
}
)DCT");
}

using namespace DreamCityProjectTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectCompileTest, "DreamCity.City.Project.ACityIsCompiledWithItsGrammarsAndKits",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectCompileTest::RunTest(const FString& Parameters)
{
	const FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestFalse(TEXT("no errors"), City.HasErrors());
	TestTrue(TEXT("the grammar it imports"), City.Grammars.Contains(TEXT("Box")));
	TestTrue(TEXT("the kit the grammar names"), City.Kits.Contains(TEXT("@dreamcity/kits/Box")));
	TestEqual(TEXT("three files read"), City.Sources.Num(), 3);
	TestEqual(TEXT("each fingerprinted"), City.Sources.FindRef(TEXT("@dreamcity/kits/Box.dck")), DreamCity::Project::Fingerprint(BoxKit));
	if (City.HasErrors())
	{
		return false;
	}

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TestFalse(TEXT("it builds"), Built.Layout.HasErrors());
	TestEqual(TEXT("a building per lot"), Built.Buildings.Num(), Built.Layout.Lots.Num());
	int32 Panels = 0;
	int32 Roofs = 0;
	int32 Empty = 0;
	for (const FDreamCityGrammarOutput& Building : Built.Buildings)
	{
		Panels += Building.Instances.Num();
		Roofs += Building.Polygons.Num();
		Empty += Building.Instances.IsEmpty() ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("%d lots built with %d panels and %d roofs, %d empty"), Built.Layout.Lots.Num(), Panels, Roofs, Empty),
		Built.Layout.Lots.Num() > 20 && Empty == 0 && Panels > Built.Layout.Lots.Num() * 4 && Roofs >= Built.Layout.Lots.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectProblemsTest, "DreamCity.City.Project.WhatCannotBeFoundIsReportedAgainstWhatNamesIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectProblemsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Small.dct"), FString(SmallCity).Replace(TEXT("@dreamcity/grammars/Box.dcg"), TEXT("@nowhere/Box.dcg")));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = FindDiagnostic(City.Diagnostics, PackageNotFound);
		TestTrue(TEXT("an import in no package root, against the city at the import"), Found && Found->File == TEXT("Cities/Small.dct") && Found->Line == 1
			&& Found->Column == 1);
		const FDreamCityDiagnostic* Missing = FindDiagnostic(City.Diagnostics, GrammarNotFound);
		TestTrue(TEXT("and its grammar missing, a warning where the district names it"), Missing && Missing->Severity == EDreamCityDiagnosticSeverity::Warning
			&& Missing->Line == 16 && Missing->Column == 9);
	}
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Cities/Small.dct"), FString(SmallCity).Replace(TEXT("@dreamcity/grammars/Box.dcg"), TEXT("@dreamcity/grammars/Gone.dcg")));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = FindDiagnostic(City.Diagnostics, FileNotFound);
		TestTrue(TEXT("an import whose file is not there, at the import"), Found && Found->File == TEXT("Cities/Small.dct") && Found->Line == 1 && Found->Column == 1);
	}
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Remove(TEXT("Lib/kits/Box.dck"));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = FindDiagnostic(City.Diagnostics, FileNotFound);
		TestTrue(TEXT("a kit file that is not there, against the grammar where it names the kit"), Found && Found->File == TEXT("Lib/grammars/Box.dcg") && Found->Line == 1
			&& Found->Column == 13);
	}
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), FString(BoxGrammar).Replace(TEXT("Kit.Panel"), TEXT("Kit.Panel.Size")));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = City.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code.StartsWith(TEXT("DCG")); });
		TestTrue(TEXT("a grammar's own error, in the grammar's file at its line"), Found && Found->File == TEXT("Lib/grammars/Box.dcg") && Found->Line == 5
			&& Found->ToString().StartsWith(TEXT("Lib/grammars/Box.dcg:5:")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectLayoutPlacesTest, "DreamCity.City.Project.WhatTheLayoutFindsIsReportedWhereTheCityMakesIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectLayoutPlacesTest::RunTest(const FString& Parameters)
{
	FFileTable Files;
	Files.Texts.Add(TEXT("Cities/Problems.dct"), ProblemCity);
	FDctSplineTable Splines;
	Splines.Add(TEXT("Roads/Bypass"), FGuid(0x5eed, 1, 2, 3), { FVector(30000, -10000, 0), FVector(40000, -10000, 0) });
	FDreamCityProjectSources Sources = SmallSources(Files);
	Sources.Splines = &Splines;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Problems.dct"), Sources);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	TestTrue(TEXT("every problem the layout finds is said against the city"), Built.Diagnostics.Num() > 0
		&& !Built.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.File != TEXT("Cities/Problems.dct"); }));

	// The roads left out, each where it is drawn: the one drawn in the text, and the one read from a spline.
	const auto LeftOut = [&Built](const FGuid& Source)
	{
		const FDreamCityId Road = DreamCity::ParentEdgeId(DreamCity::SourceId(Source));
		return Built.Diagnostics.FindByPredicate([&Road](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5304") && Diagnostic.Ids.Contains(Road); });
	};
	const FDreamCityDiagnostic* Stray = LeftOut(DreamCity::Dct::InlineGuid(TEXT("Stray")));
	TestTrue(TEXT("a road drawn in the text, at its line"), Stray && Stray->Line == 8 && Stray->Column == 9);
	const FDreamCityDiagnostic* Bypass = LeftOut(FGuid(0x5eed, 1, 2, 3));
	TestTrue(TEXT("a road read from a spline, at its spline()"), Bypass && Bypass->Line == 9 && Bypass->Column == 9);

	// The junctions the grid's cells are too small for, each on the road it is about: a street the fill laid at the
	// district's Fill, the road drawn at its line.
	const FDreamCityNetwork& Network = Built.Layout.Network;
	const FDreamCityId Main = DreamCity::SourceId(DreamCity::Dct::InlineGuid(TEXT("Main")));
	int32 Laid = 0;
	int32 Drawn = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		const int32 SubEdge = Diagnostic.Code == TEXT("DCT5201") && !Diagnostic.Ids.IsEmpty() ? Network.FindSubEdge(Diagnostic.Ids[0]) : INDEX_NONE;
		if (SubEdge == INDEX_NONE)
		{
			continue;
		}
		const FDreamCityParentEdge& Parent = Network.ParentEdges[Network.SubEdges[SubEdge].ParentIndex];
		const bool bLaid = !Parent.Source.IsValid();
		Laid += bLaid ? 1 : 0;
		Drawn += Parent.Source == Main ? 1 : 0;
		const int32 Line = bLaid ? 13 : Parent.Source == Main ? 7 : 0;
		TestTrue(FString::Printf(TEXT("%s, at %d:9"), *Diagnostic.ToString(), Line), Diagnostic.Line == Line && Diagnostic.Column == 9);
	}
	TestTrue(FString::Printf(TEXT("on streets the fill laid (%d)"), Laid), Laid > 0);
	AddInfo(FString::Printf(TEXT("%d on the road drawn"), Drawn));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectUnchosenTest, "DreamCity.City.Project.ADistrictOrPatchNoBlockTakesIsSaidAtIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectUnchosenTest::RunTest(const FString& Parameters)
{
	FFileTable Files;
	Files.Texts.Add(TEXT("Cities/Unchosen.dct"), UnchosenCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Unchosen.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	TestFalse(TEXT("the compile cannot tell: no district or patch stands after an else"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT2020");
	}));

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TArray<const FDreamCityDiagnostic*> Unchosen;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
		if (Diagnostic.Code == TEXT("DCT2020"))
		{
			Unchosen.Add(&Diagnostic);
		}
	}
	const FDreamCityId CityId = DreamCity::CityId(City.Definition.City);
	const auto SaidOf = [&](const TCHAR* Name, const int32 Line)
	{
		const FDreamCityId District = DreamCity::DistrictId(CityId, Name);
		return Unchosen.ContainsByPredicate([&](const FDreamCityDiagnostic* Diagnostic)
		{
			return Diagnostic->Severity == EDreamCityDiagnosticSeverity::Warning && Diagnostic->Ids.Contains(District) && Diagnostic->File == TEXT("Cities/Unchosen.dct")
				&& Diagnostic->Line == Line;
		});
	};
	TestTrue(TEXT("the district whose Where holds in no block is never chosen, said at it"), SaidOf(TEXT("Far"), 11));
	TestTrue(TEXT("and the patch none of the patchwork's patches takes, at it"), SaidOf(TEXT("Lake"), 19));
	TestEqual(TEXT("and nothing else is: the patchwork, its other patch and the district after them have blocks"), Unchosen.Num(), 2);

	TSet<FDreamCityId> BuiltDistricts;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		BuiltDistricts.Add(Lot.District);
	}
	TestTrue(TEXT("the patchwork's homes and the rest are built, the far district not"), BuiltDistricts.Contains(DreamCity::DistrictId(CityId, TEXT("Homes")))
		&& BuiltDistricts.Contains(DreamCity::DistrictId(CityId, TEXT("Rest"))) && !BuiltDistricts.Contains(DreamCity::DistrictId(CityId, TEXT("Far"))));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectOriginsTest, "DreamCity.City.Project.EveryRoadAndBlockKnowsWhatMadeIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectOriginsTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(OriginCity);
	for (const FDreamCityDiagnostic& Diagnostic : Result.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("it compiles"), Result.HasErrors()))
	{
		return false;
	}
	const FDreamCityDefinition& City = Result.City;
	const auto At = [](const FDreamCitySourcePosition& Position, const int32 Line, const int32 Column) { return Position.Line == Line && Position.Column == Column; };
	TestTrue(TEXT("the boundary, where it is drawn"), At(City.DrawnAt.FindRef(DreamCity::Dct::InlineGuid(TEXT("Boundary"))), 3, 5));
	TestTrue(TEXT("a road"), At(City.DrawnAt.FindRef(DreamCity::Dct::InlineGuid(TEXT("Main"))), 7, 9));
	TestTrue(TEXT("water"), At(City.DrawnAt.FindRef(DreamCity::Dct::InlineGuid(TEXT("River"))), 8, 9));
	TestTrue(TEXT("a wall"), At(City.DrawnAt.FindRef(DreamCity::Dct::InlineGuid(TEXT("Walls"))), 9, 9));
	if (TestEqual(TEXT("three districts"), City.Districts.Num(), 3))
	{
		TestTrue(TEXT("a district, its block and its Fill"), At(City.Districts[0].Position, 12, 5) && At(City.Districts[0].FillPosition, 14, 9));
		TestTrue(TEXT("a patch, its own Fill"), At(City.Districts[1].Position, 15, 9) && At(City.Districts[1].FillPosition, 15, 23));
		TestTrue(TEXT("a district's Lots"), At(City.Districts[2].LotsPosition, 20, 9));
	}

	FDreamCityOrigins Origins;
	const FDreamCityLayout Layout = DreamCity::BuildCity(City, nullptr, &Origins);
	TestFalse(TEXT("it builds"), Layout.HasErrors());
	TMap<FGuid, int32> Drawn;
	int32 Laid = 0;
	TSet<int32> Districts;
	for (const FDreamCityParentEdge& Parent : Layout.Network.ParentEdges)
	{
		const FGuid* Whole = Origins.Drawn.Find(Parent.Id);
		const int32* District = Origins.Laid.Find(Parent.Id);
		if (!TestTrue(FString::Printf(TEXT("road %s comes from something"), *Parent.Id.ToString()), (Whole != nullptr) != (District != nullptr)))
		{
			continue;
		}
		if (Whole)
		{
			TestTrue(FString::Printf(TEXT("road %s is drawn, and from the definition"), *Parent.Id.ToString()), Parent.Source.IsValid() && City.DrawnAt.Contains(*Whole));
			++Drawn.FindOrAdd(*Whole);
		}
		else
		{
			TestFalse(FString::Printf(TEXT("road %s is laid"), *Parent.Id.ToString()), Parent.Source.IsValid());
			++Laid;
			Districts.Add(*District);
		}
	}
	TestTrue(FString::Printf(TEXT("the road across the river, in two pieces (%d)"), Drawn.FindRef(DreamCity::Dct::InlineGuid(TEXT("Main")))),
		Drawn.FindRef(DreamCity::Dct::InlineGuid(TEXT("Main"))) >= 2);
	TestTrue(FString::Printf(TEXT("the wall, its faces (%d)"), Drawn.FindRef(DreamCity::Dct::InlineGuid(TEXT("Walls")))), Drawn.FindRef(DreamCity::Dct::InlineGuid(TEXT("Walls"))) >= 2);
	TestTrue(TEXT("the river's shore"), Drawn.Contains(DreamCity::Dct::InlineGuid(TEXT("River"))));
	TestTrue(FString::Printf(TEXT("streets laid by every district that fills (%d streets, %d districts)"), Laid, Districts.Num()), Laid > 0 && Districts.Num() == 3);
	int32 Unzoned = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		Unzoned += Lot.Values.FindRef(DreamCity::LotValues::Landmark) != 1.0 && !Origins.Zoned.Contains(Lot.Face) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("every block with lots is zoned (%d lots, %d not)"), Layout.Lots.Num(), Unzoned), Layout.Lots.Num() > 0 && Unzoned == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectBakeTest, "DreamCity.City.Project.ABuiltCityIsBakedIntoAnAsset",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectBakeTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	TestEqual(TEXT("the city's name"), Data->City, FString(TEXT("Small")));
	TestEqual(TEXT("its lots"), Data->Lots.Num(), Built.Layout.Lots.Num());
	TestEqual(TEXT("its blocks"), Data->Blocks.Num(), Built.Layout.Blocks.Num());
	TestEqual(TEXT("the files it was compiled from"), Data->Sources.Num(), 3);
	TestEqual(TEXT("baked once"), Data->Revision, 1);

	// The ground and the streets, facing up; the roofs, of the material the grammar names.
	const auto Surface = [Data](const EDreamCitySurfaceKind Kind, const TCHAR* Material)
	{
		return Data->Surfaces.FindByPredicate([Kind, Material](const FDreamCitySurfaceMesh& Mesh) { return Mesh.Kind == Kind && Mesh.Material == Material; });
	};
	for (const EDreamCitySurfaceKind Kind : { EDreamCitySurfaceKind::Ground, EDreamCitySurfaceKind::Carriageway, EDreamCitySurfaceKind::Sidewalk })
	{
		TestNotNull(*FString::Printf(TEXT("%s is drawn"), *StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Kind))), Surface(Kind, TEXT("")));
	}
	for (const FDreamCitySurfaceMesh& Each : Data->Surfaces)
	{
		if (Each.Kind == EDreamCitySurfaceKind::Building)
		{
			continue;
		}
		const FDreamCitySurfaceMesh* Mesh = &Each;
		const FString What = StaticEnum<EDreamCitySurfaceKind>()->GetNameStringByValue(static_cast<int64>(Each.Kind));
		int32 Down = 0;
		for (int32 Index = 0; Index + 2 < Mesh->Indices.Num(); Index += 3)
		{
			const FVector3f A = Mesh->Positions[Mesh->Indices[Index]];
			const FVector3f B = Mesh->Positions[Mesh->Indices[Index + 1]];
			const FVector3f C = Mesh->Positions[Mesh->Indices[Index + 2]];
			Down += FVector3f::CrossProduct(B - A, C - A).Z < -1e-3f ? 1 : 0;
		}
		TestEqual(*FString::Printf(TEXT("%s: %d triangles, all facing up"), *What, Mesh->Indices.Num() / 3), Down, 0);
		TestEqual(*FString::Printf(TEXT("%s: a texture coordinate per vertex"), *What), Mesh->UVs.Num(), Mesh->Positions.Num());
	}
	const FDreamCitySurfaceMesh* Roofs = Surface(EDreamCitySurfaceKind::Building, TEXT("/Game/M_Roof"));
	TestTrue(TEXT("a roof over every lot"), Roofs && Roofs->Indices.Num() / 3 >= Data->Lots.Num());

	// Every panel a box: a slot with no mesh is the unit cube made its slot's size, stretched over its wall, so each
	// building's boxes stand from its lot's ground to its height and keep within a panel's depth of its lot.
	int32 Panels = 0;
	for (const FDreamCityGrammarOutput& Building : Built.Buildings)
	{
		Panels += Building.Instances.Num();
	}
	if (!TestEqual(TEXT("one group of boxes"), Data->Instances.Num(), 1) || !TestTrue(TEXT("of no mesh"), Data->Instances[0].Mesh.IsEmpty()))
	{
		return false;
	}
	TestEqual(TEXT("a box per panel"), Data->InstanceCount(), Panels);
	TestEqual(TEXT("each with its identity"), Data->Instances[0].Instances.Num(), Panels);
	int32 Box = 0;
	int32 Misplaced = 0;
	for (int32 Index = 0; Index < Built.Buildings.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Built.Layout.Lots[Index];
		const FBox2D Footprint = FBox2D(Lot.Polygon).ExpandBy(25.0);
		FBox Reach(ForceInit);
		for (int32 Piece = 0; Piece < Built.Buildings[Index].Instances.Num(); ++Piece, ++Box)
		{
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector Point((Corner & 1) ? 50.0 : -50.0, (Corner & 2) ? 50.0 : -50.0, (Corner & 4) ? 50.0 : -50.0);
				Reach += Data->Instances[0].Transforms[Box].TransformPosition(Point);
			}
		}
		const bool bStands = FMath::IsNearlyEqual(Reach.Min.Z, Lot.BaseZ, 1.0) && Reach.Max.Z > Lot.BaseZ + 899.0 && Reach.Max.Z < Lot.BaseZ + 1501.0;
		const bool bWithin = Footprint.IsInside(FVector2D(Reach.Min)) && Footprint.IsInside(FVector2D(Reach.Max));
		if (Reach.IsValid && (!bStands || !bWithin) && Misplaced++ < 3)
		{
			AddError(FString::Printf(TEXT("lot %s: its boxes reach %s"), *Lot.Id.ToString(), *Reach.ToString()));
		}
	}
	TestEqual(TEXT("every building's boxes stand on its lot"), Misplaced, 0);

	// A mesh that is there is placed turned into the scope's axes; baking again says so.
	Files.Texts.Add(TEXT("Lib/kits/Box.dck"), FString(BoxKit).Replace(TEXT("Panel { "), TEXT("Panel { Mesh = \"/Game/Kit/SM_Panel\"; ")));
	const FDreamCityCompiledCity Meshed = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	TestFalse(TEXT("the kit with a mesh compiles"), Meshed.HasErrors());
	DreamCity::Project::Bake(Meshed, Built, *Data, [](const FString& Mesh) { return Mesh == TEXT("/Game/Kit/SM_Panel"); });
	TestEqual(TEXT("baked twice"), Data->Revision, 2);
	if (TestEqual(TEXT("one group of the mesh"), Data->Instances.Num(), 1) && TestEqual(TEXT("named"), Data->Instances[0].Mesh, FString(TEXT("/Game/Kit/SM_Panel"))))
	{
		const FDreamCityKitSlot& Slot = Meshed.Kits[TEXT("@dreamcity/kits/Box")].Slots[0];
		const FDreamCityGrammarOutput* First = Built.Buildings.FindByPredicate([](const FDreamCityGrammarOutput& Building) { return !Building.Instances.IsEmpty(); });
		// Turned into the scope's axes and stretched along them: each corner of the mesh, modelled standing on its Z, lands
		// where the grammar put that corner of the slot's box, so the panel stretched over its wall reaches the wall's top.
		bool bPlaced = First != nullptr;
		for (int32 Corner = 0; bPlaced && Corner < 8; ++Corner)
		{
			const FVector Point((Corner & 1) ? 300.0 : 0.0, (Corner & 2) ? -20.0 : 0.0, (Corner & 4) ? 300.0 : 0.0);
			const FVector Expected = First->Instances[0].Transform.TransformPosition(Slot.MeshRotation.RotateVector(Point));
			bPlaced = Data->Instances[0].Transforms[0].TransformPosition(Point).Equals(Expected, 0.1);
		}
		TestTrue(TEXT("placed where the grammar put it, turned and stretched along the scope's axes"), bPlaced);
	}
	DreamCity::Project::Bake(Meshed, Built, *Data, [](const FString&) { return false; });
	TestTrue(TEXT("a mesh that is not there is a box again"), Data->Instances.Num() == 1 && Data->Instances[0].Mesh.IsEmpty() && Data->InstanceCount() == Panels);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectCellsTest, "DreamCity.City.Project.ABakedCitySplitsIntoCells",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectCellsTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [](const FString&) { return false; });

	// 50 m cells over a city 200 m by 150 m: every triangle and every piece in exactly one, where it lies.
	constexpr double CellSize = 5000.0;
	const TArray<FDreamCityCell> Cells = Data->SplitIntoCells(CellSize);
	TestTrue(FString::Printf(TEXT("a dozen cells or so (%d)"), Cells.Num()), Cells.Num() >= 12 && Cells.Num() <= 30);
	int32 Triangles = 0;
	int32 CellTriangles = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		Triangles += Surface.Indices.Num() / 3;
	}
	TSet<FDreamCityId> Pieces;
	int32 Misplaced = 0;
	for (int32 Index = 0; Index < Cells.Num(); ++Index)
	{
		const FDreamCityCell& Cell = Cells[Index];
		if (Index > 0)
		{
			const FIntPoint& Before = Cells[Index - 1].Cell;
			TestTrue(TEXT("cells by row, then column"), Before.Y < Cell.Cell.Y || (Before.Y == Cell.Cell.Y && Before.X < Cell.Cell.X));
		}
		for (const FDreamCitySurfaceMesh& Surface : Cell.Surfaces)
		{
			CellTriangles += Surface.Indices.Num() / 3;
			for (int32 Corner = 0; Corner + 2 < Surface.Indices.Num(); Corner += 3)
			{
				const FVector3f Centroid = (Surface.Positions[Surface.Indices[Corner]] + Surface.Positions[Surface.Indices[Corner + 1]] + Surface.Positions[Surface.Indices[Corner + 2]]) / 3.0f;
				Misplaced += UDreamCityData::CellOf(FVector(Centroid), CellSize) == Cell.Cell ? 0 : 1;
			}
			TestEqual(TEXT("a texture coordinate per vertex"), Surface.UVs.Num(), Surface.Positions.Num());
		}
		for (const FDreamCityInstanceGroup& Group : Cell.Instances)
		{
			TestEqual(TEXT("an identity per piece"), Group.Instances.Num(), Group.Transforms.Num());
			for (int32 Piece = 0; Piece < Group.Transforms.Num(); ++Piece)
			{
				Misplaced += UDreamCityData::CellOf(Group.Transforms[Piece].GetLocation(), CellSize) == Cell.Cell ? 0 : 1;
				Pieces.Add(Group.Instances[Piece]);
			}
		}
	}
	TestEqual(TEXT("every triangle in a cell"), CellTriangles, Triangles);
	TestEqual(TEXT("every piece in a cell, once"), Pieces.Num(), Data->InstanceCount());
	TestEqual(TEXT("each where it lies"), Misplaced, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectGroundTest, "DreamCity.City.Project.ACityStandsOnTheGroundItNames",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectGroundTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Small.dct"), FString(SmallCity).Replace(TEXT("    Boundary ="), TEXT("    Ground   = Project(Actor = \"Island/Terrain\");\n    Boundary =")));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()) || !TestEqual(TEXT("standing on the terrain"), City.Definition.Ground, FString(TEXT("Island/Terrain"))))
	{
		return false;
	}
	{
		FFileTable Bad = SmallFiles();
		Bad.Texts.Add(TEXT("Cities/Small.dct"), FString(SmallCity).Replace(TEXT("    Boundary ="), TEXT("    Ground   = Project();\n    Boundary =")));
		const FDreamCityCompiledCity Without = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Bad));
		TestTrue(TEXT("Project() names the actor"), Without.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == MissingArgument; }));
	}

	// A slab tipped 3 degrees, under the whole city.
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AStaticMeshActor* Slab = World->SpawnActor<AStaticMeshActor>(FVector(10000, 7500, 0), FRotator(3, 0, 0));
	Slab->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Slab->SetActorScale3D(FVector(300, 250, 1));
	Slab->SetActorLabel(TEXT("Terrain"));
	Slab->SetFolderPath(TEXT("Island"));
	TestTrue(TEXT("nothing to stand on at a path no actor is at"), FDreamCityLevelGround(*World, TEXT("Island/Sea")).IsEmpty());
	const FDreamCityLevelGround Ground(*World, TEXT("Island/Terrain"));
	if (!TestFalse(TEXT("the terrain is found"), Ground.IsEmpty()))
	{
		return false;
	}

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, &Ground);
	TestTrue(TEXT("built on the ground"), Built.bOnGround);
	double Low = TNumericLimits<double>::Max();
	double High = TNumericLimits<double>::Lowest();
	int32 Off = 0;
	const auto OnGround = [&Ground, &Off](const FVector& Point)
	{
		double Z = 0;
		Off += Ground.Height(FVector2D(Point), Z) && FMath::IsNearlyEqual(Point.Z, Z, 0.5) ? 0 : 1;
	};
	for (const FDreamCityNode& Node : Built.Layout.Network.Nodes)
	{
		OnGround(Node.Position);
		Low = FMath::Min(Low, Node.Position.Z);
		High = FMath::Max(High, Node.Position.Z);
	}
	for (const FDreamCityRoadSurface& Road : Built.Layout.Streets.Roads)
	{
		for (const FVector& Point : Road.Carriageway.Left)
		{
			OnGround(Point);
		}
	}
	TestEqual(TEXT("every node and every carriageway edge on the ground"), Off, 0);
	TestTrue(FString::Printf(TEXT("which rises across the city (%.0f to %.0f cm)"), Low, High), High - Low > 500.0);
	int32 Floating = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		double Lowest = TNumericLimits<double>::Max();
		for (const FVector2D& Corner : Lot.Polygon)
		{
			double Z = 0;
			if (Ground.Height(Corner, Z))
			{
				Lowest = FMath::Min(Lowest, Z);
			}
		}
		Floating += FMath::IsNearlyEqual(Lot.BaseZ, Lowest, 0.5) ? 0 : 1;
	}
	TestEqual(TEXT("every lot at the lowest ground under its corners"), Floating, 0);

	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestFalse(TEXT("the ground is the blocks' land"), Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Ground; }));
	TestTrue(TEXT("and the streets are there"), Data->Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProjectBulkTest, "DreamCity.City.Project.ABakedCityIsWrittenInBulkAndReadBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProjectBulkTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [](const FString&) { return false; });
	if (!TestTrue(TEXT("something to write"), !Data->Surfaces.IsEmpty() && !Data->Instances.IsEmpty()))
	{
		return false;
	}

	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	TArray<FDreamCitySurfaceMesh> Surfaces = Data->Surfaces;
	TArray<FDreamCityInstanceGroup> Groups = Data->Instances;
	for (FDreamCitySurfaceMesh& Surface : Surfaces)
	{
		TestTrue(TEXT("a surface is written in bulk"), Surface.Serialize(Writer));
	}
	for (FDreamCityInstanceGroup& Group : Groups)
	{
		TestTrue(TEXT("a group is written in bulk"), Group.Serialize(Writer));
	}

	FMemoryReader Reader(Bytes);
	Reader.SetCustomVersions(Writer.GetCustomVersions());
	for (const FDreamCitySurfaceMesh& Want : Data->Surfaces)
	{
		FDreamCitySurfaceMesh Got;
		Got.Serialize(Reader);
		TestTrue(TEXT("a surface reads back as it was"), Got.Kind == Want.Kind && Got.Material == Want.Material && Got.Positions == Want.Positions
			&& Got.UVs == Want.UVs && Got.Indices == Want.Indices);
	}
	for (const FDreamCityInstanceGroup& Want : Data->Instances)
	{
		FDreamCityInstanceGroup Got;
		Got.Serialize(Reader);
		bool bSame = Got.Mesh == Want.Mesh && Got.Instances == Want.Instances && Got.Lots == Want.Lots && Got.Transforms.Num() == Want.Transforms.Num();
		for (int32 Index = 0; bSame && Index < Want.Transforms.Num(); ++Index)
		{
			bSame = Got.Transforms[Index].Equals(Want.Transforms[Index], 0.0);
		}
		TestTrue(TEXT("a group reads back as it was"), bSame);
	}
	TestTrue(TEXT("and nothing is left over"), Reader.AtEnd());

	// An archive written before bulk -- one whose versions do not name it -- reads as tagged properties.
	TArray<uint8> Old;
	FMemoryReader Before(Old);
	Before.SetCustomVersions(FCustomVersionContainer());
	FDreamCityInstanceGroup Unread;
	TestFalse(TEXT("an older archive is left to the tagged properties"), Unread.Serialize(Before));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
