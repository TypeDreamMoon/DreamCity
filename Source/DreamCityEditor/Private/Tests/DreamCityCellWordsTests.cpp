// Copyright DreamMoon. All Rights Reserved.

// A cell's masked surface -- a sign's word drawn from its city's atlas (City.md, The atlas of words) -- baked to take no
// part in what distance fields or traced rays light, which would take the whole of its quad; the rest as they were.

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellWordsTest, "DreamCity.Editor.Cells.ASignsWordsQuadTakesNoPartInDistanceFieldsOrTracedRays",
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
	Data->City = TEXT("CellWords");
	Data->Surfaces = { Ground, Quad };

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
	if (!TestNotNull(TEXT("a baked cell's mesh"), Mesh) || !TestEqual(TEXT("two materials"), Mesh->GetStaticMaterials().Num(), 2))
	{
		return false;
	}
	for (int32 Section = 0; Section < 2; ++Section)
	{
		const UMaterialInterface* Drawn = Mesh->GetStaticMaterials()[Section].MaterialInterface;
		const bool bMasked = Drawn && Drawn->GetBlendMode() == BLEND_Masked;
		const FMeshSectionInfo Info = Mesh->GetSectionInfoMap().Get(0, Section);
		TestEqual(FString::Printf(TEXT("section %d, %s, %s distance fields' lighting"), Section, Drawn ? *Drawn->GetName() : TEXT("none"), bMasked ? TEXT("masked, out of") : TEXT("in")),
			Info.bAffectDistanceFieldLighting, !bMasked);
		TestEqual(FString::Printf(TEXT("section %d %s traced rays"), Section, bMasked ? TEXT("out of") : TEXT("in")), Info.bVisibleInRayTracing, !bMasked);
		TestTrue(FString::Printf(TEXT("section %d still casts its shadow"), Section), Info.bCastShadow);
	}
	TestTrue(TEXT("the neon masked, the ground not"), Mesh->GetStaticMaterials().ContainsByPredicate([](const FStaticMaterial& Each)
	{
		return Each.MaterialInterface && Each.MaterialInterface->GetBlendMode() == BLEND_Masked;
	}));
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
