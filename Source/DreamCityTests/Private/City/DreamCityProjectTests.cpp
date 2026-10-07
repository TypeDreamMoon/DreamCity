// Copyright DreamMoon. All Rights Reserved.

// A city compiled with what it names: the .dct finds its grammars through its imports and the grammars their kits
// through their Kit, every file is fingerprinted, every lot with a grammar is built, and what cannot be found is
// reported against the file that names it. Baked, it is an asset of triangles and instances an actor can draw.

#include "Components/StaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityProject.h"
#include "DreamCityRoadSurface.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityProjectTests
{
	class FFileTable final : public IDreamCityTextFiles
	{
	public:
		TMap<FString, FString> Texts;

		virtual bool Read(const FString& File, FString& OutText) const override
		{
			const FString* Found = Texts.Find(File);
			if (Found)
			{
				OutText = *Found;
			}
			return Found != nullptr;
		}
	};

	const TCHAR* const SmallCity = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Small(Seed = 3)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 15m;
        Grammar = Box;
    }
}
)DCT");

	const TCHAR* const BoxGrammar = TEXT(R"DCG(grammar Box(Kit = "@dreamcity/kits/Box")
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall -> mesh(Kit.Panel, Fit = Stretch)
    Roof -> poly(Material = "/Game/M_Roof")
}
)DCG");

	const TCHAR* const BoxKit = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    Panel { Size = (3m, 3m, 20cm); }
}
)DCK");

	FFileTable SmallFiles()
	{
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Small.dct"), SmallCity);
		Files.Texts.Add(TEXT("Lib/grammars/Box.dcg"), BoxGrammar);
		Files.Texts.Add(TEXT("Lib/kits/Box.dck"), BoxKit);
		return Files;
	}

	FDreamCityProjectSources SmallSources(const FFileTable& Files)
	{
		FDreamCityProjectSources Sources;
		Sources.Files = &Files;
		Sources.Packages.Roots = { { TEXT("dreamcity"), TEXT("Lib") } };
		return Sources;
	}

	const FDreamCityDiagnostic* FindDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	}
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
	TestEqual(TEXT("each fingerprinted"), City.Sources.FindRef(TEXT("Lib/kits/Box.dck")), DreamCity::Project::Fingerprint(BoxKit));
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
		TestTrue(TEXT("an import in no package root, against the city"), Found && Found->File == TEXT("Cities/Small.dct"));
		const FDreamCityDiagnostic* Missing = FindDiagnostic(City.Diagnostics, GrammarNotFound);
		TestTrue(TEXT("and its grammar missing, a warning"), Missing && Missing->Severity == EDreamCityDiagnosticSeverity::Warning);
	}
	{
		FFileTable Files = SmallFiles();
		Files.Texts.Remove(TEXT("Lib/kits/Box.dck"));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		const FDreamCityDiagnostic* Found = FindDiagnostic(City.Diagnostics, FileNotFound);
		TestTrue(TEXT("a kit file that is not there, against the grammar"), Found && Found->File == TEXT("Lib/grammars/Box.dcg"));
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
		TestTrue(TEXT("placed where the grammar put it, turned"), First && Data->Instances[0].Transforms[0].Equals(FTransform(Slot.MeshRotation) * First->Instances[0].Transform, 1e-3));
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

#endif // WITH_DEV_AUTOMATION_TESTS
