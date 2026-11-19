// Copyright DreamMoon. All Rights Reserved.

// A cell's words -- a sign's drawn from its city's atlas (City.md, The atlas of words), masked; a sign's or an ad's written
// as triangles; a street's lettering -- baked to take no part in what distance fields or traced rays light, which would
// shade the wall behind them; the rest as they were, a surface of the same material as words but not words among them.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellWordsTest, "DreamCity.Editor.Cells.WordsTakeNoPartInDistanceFieldsOrTracedRays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellWordsTest::RunTest(const FString& Parameters)
{
	// A private mount writes only to this test's unique Saved directory, never to project content.
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityCellWords_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellWords") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("City"))), TEXT("City"), RF_Public | RF_Standalone));
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*(Mount + TEXT("Map"))));
	GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
		World->GetOutermost()->SetDirtyFlag(false);
		Data.Reset();
		TArray<UPackage*> Packages;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			if (It->GetName().StartsWith(Mount))
			{
				It->SetDirtyFlag(false);
				Packages.Add(*It);
			}
		}
		UPackageTools::FUnloadPackageParams Unload(Packages);
		Unload.bUnloadDirtyPackages = true;
		Unload.bResetTransBuffer = false;
		UPackageTools::UnloadPackages(Unload);
		FPackageName::UnRegisterMountPoint(Mount, Directory);
		TestTrue(TEXT("removed the exact private fixture directory"), IFileManager::Get().DeleteDirectory(*Directory, false, true));
	};

	// A ground's triangle, and beside it a sign's quad in white neon, a word's letters' master's: masked.
	FDreamCitySurfaceMesh Ground;
	Ground.Kind = EDreamCitySurfaceKind::Ground;
	Ground.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
	Ground.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
	Ground.Indices = { 0, 1, 2 };
	FDreamCitySurfaceMesh Quad;
	Quad.Kind = EDreamCitySurfaceKind::Building;
	Quad.Material = TEXT("/DreamCity/Kits/Materials/MI_NeonWhite");
	Quad.Positions = { FVector3f(500, 100, 300), FVector3f(800, 100, 300), FVector3f(800, 100, 400), FVector3f(500, 100, 400) };
	Quad.UVs = { FVector2f(0, 100), FVector2f(100, 100), FVector2f(100, 0), FVector2f(0, 0) };
	Quad.Indices = { 0, 2, 1, 0, 3, 2 };
	Quad.ExtraUVChannels = 2;
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		Quad.ExtraUVs.Append({ FVector2f(0.0f, 0.0f), FVector2f(0.25f, 0.125f) });
	}
	Quad.bLetters = true;
	// An ad's words written as triangles, in its opaque ink; a wall of that very material, not words; a street's lettering.
	const auto Triangle = [](const EDreamCitySurfaceKind Kind, const TCHAR* Material, const float X)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		Surface.Material = Material;
		Surface.Positions = { FVector3f(X, 100, 300), FVector3f(X + 50, 100, 300), FVector3f(X, 100, 350) };
		Surface.UVs = { FVector2f(0, 0), FVector2f(50, 0), FVector2f(0, 50) };
		Surface.Indices = { 0, 2, 1 };
		return Surface;
	};
	FDreamCitySurfaceMesh Ink = Triangle(EDreamCitySurfaceKind::Building, TEXT("/DreamCity/Kits/Materials/MI_AdWords"), 100.0f);
	Ink.bLetters = true;
	const FDreamCitySurfaceMesh Wall = Triangle(EDreamCitySurfaceKind::Building, TEXT("/DreamCity/Kits/Materials/MI_AdWords"), 200.0f);
	const FDreamCitySurfaceMesh Lettering = Triangle(EDreamCitySurfaceKind::Lettering, TEXT("/DreamCity/Materials/Streets/MI_Lettering"), 300.0f);
	Data->City = TEXT("CellWords");
	Data->Surfaces = { Ground, Quad, Ink, Wall, Lettering };
	const bool Words[] = { false, true, true, false, true };

	FDreamCityBakeOptions Options;
	Options.CellSize = 1000.0;
	{
		FDreamCityBakeResult Result;
		DreamCityEditor::BakeCells(*World, *Data, Options, Result);
	}
	ADreamCityCellActor* Cell = nullptr;
	for (TActorIterator<ADreamCityCellActor> It(World); It; ++It)
	{
		Cell = *It;
	}
	UStaticMesh* Mesh = Cell && Cell->Surfaces ? Cell->Surfaces->GetStaticMesh() : nullptr;
	if (!TestNotNull(TEXT("a baked cell's mesh"), Mesh) || !TestEqual(TEXT("a section each"), Mesh->GetStaticMaterials().Num(), static_cast<int32>(UE_ARRAY_COUNT(Words))))
	{
		return false;
	}
	for (int32 Section = 0; Section < static_cast<int32>(UE_ARRAY_COUNT(Words)); ++Section)
	{
		const UMaterialInterface* Drawn = Mesh->GetStaticMaterials()[Section].MaterialInterface;
		const FMeshSectionInfo Info = Mesh->GetSectionInfoMap().Get(0, Section);
		TestEqual(FString::Printf(TEXT("section %d, %s, %s distance fields' lighting"), Section, Drawn ? *Drawn->GetName() : TEXT("none"), Words[Section] ? TEXT("words, out of") : TEXT("in")),
			Info.bAffectDistanceFieldLighting, !Words[Section]);
		TestEqual(FString::Printf(TEXT("section %d %s traced rays"), Section, Words[Section] ? TEXT("out of") : TEXT("in")), Info.bVisibleInRayTracing, !Words[Section]);
		TestTrue(FString::Printf(TEXT("section %d still casts its shadow"), Section), Info.bCastShadow);
	}
	TestTrue(TEXT("the neon masked, the ground not"), Mesh->GetStaticMaterials().ContainsByPredicate([](const FStaticMaterial& Each)
	{
		return Each.MaterialInterface && Each.MaterialInterface->GetBlendMode() == BLEND_Masked;
	}));
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
