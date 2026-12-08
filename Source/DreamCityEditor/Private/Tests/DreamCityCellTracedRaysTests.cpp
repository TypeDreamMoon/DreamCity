// Copyright DreamMoon. All Rights Reserved.

// What of a cell traced rays and distance fields know. Its words -- a sign's drawn from its city's atlas (City.md, The
// atlas of words), masked; a sign's or an ad's written as triangles; a street's lettering -- take no part in what distance
// fields or traced rays light, which would shade the wall behind them. Its decals -- the streets' paint, a centimetre over
// the carriageway -- take no part in traced rays, distance fields or shadows, which would shade the carriageway under them
// and the paint with it. The rest as they were: a surface of the same material as words but not words among them, and
// paint a city draws with a material that is not a decal.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "PackageTools.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCellTracedRaysTests
{
	/** A city of Surfaces baked into one cell of a world of its own, under a private mount that writes only to this test's
	 *  unique Saved directory, never to project content; all of it taken away again with it. */
	class FBakedCell
	{
	public:
		FBakedCell(FAutomationTestBase& InTest, const TCHAR* Name, TArray<FDreamCitySurfaceMesh> Surfaces)
			: Test(InTest)
			, Mount(FString::Printf(TEXT("/DreamCity%s_%s/"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits)))
			, Directory(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests") / Name / FGuid::NewGuid().ToString(EGuidFormats::Digits)) + TEXT("/"))
		{
			IFileManager::Get().MakeDirectory(*Directory, true);
			FPackageName::RegisterMountPoint(Mount, Directory);
			Data.Reset(NewObject<UDreamCityData>(CreatePackage(*(Mount + TEXT("City"))), TEXT("City"), RF_Public | RF_Standalone));
			World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*(Mount + TEXT("Map"))));
			GEngine->CreateNewWorldContext(EWorldType::Editor).SetCurrentWorld(World);
			Data->City = Name;
			Data->Surfaces = MoveTemp(Surfaces);
			FDreamCityBakeOptions Options;
			Options.CellSize = 1000.0;
			FDreamCityBakeResult Result;
			DreamCityEditor::BakeCells(*World, *Data, Options, Result);
			for (TActorIterator<ADreamCityCellActor> It(World); It; ++It)
			{
				Mesh = It->Surfaces ? It->Surfaces->GetStaticMesh() : nullptr;
			}
		}

		~FBakedCell()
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
			Test.TestTrue(TEXT("removed the exact private fixture directory"), DreamCityEditorTests::DeleteFixtureDirectory(Directory));
		}

		/** The cell's mesh, with a section for each surface; null, reported, if there is none or it has not. */
		UStaticMesh* MeshOf(const int32 Sections) const
		{
			if (!Test.TestNotNull(TEXT("a baked cell's mesh"), Mesh) || !Test.TestEqual(TEXT("a section each"), Mesh->GetStaticMaterials().Num(), Sections))
			{
				return nullptr;
			}
			return Mesh;
		}

	private:
		FAutomationTestBase& Test;
		const FString Mount;
		const FString Directory;
		TStrongObjectPtr<UDreamCityData> Data;
		UWorld* World = nullptr;
		UStaticMesh* Mesh = nullptr;
	};

	/** A ground's triangle. */
	FDreamCitySurfaceMesh Ground()
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = EDreamCitySurfaceKind::Ground;
		Surface.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
		Surface.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
		Surface.Indices = { 0, 1, 2 };
		return Surface;
	}

	/** A triangle of a kind, with a material (none: the plugin's for its kind), at X, upright or lying flat. */
	FDreamCitySurfaceMesh Triangle(const EDreamCitySurfaceKind Kind, const TCHAR* Material, const float X, const bool bFlat = false)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		Surface.Material = Material;
		Surface.Positions = bFlat
			? TArray<FVector3f>{ FVector3f(X, 500, 1), FVector3f(X + 50, 500, 1), FVector3f(X, 550, 1) }
			: TArray<FVector3f>{ FVector3f(X, 100, 300), FVector3f(X + 50, 100, 300), FVector3f(X, 100, 350) };
		Surface.UVs = { FVector2f(0, 0), FVector2f(50, 0), FVector2f(0, 50) };
		Surface.Indices = { 0, 2, 1 };
		return Surface;
	}
}

namespace DreamCityCellTracedRaysTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellWordsTest, "DreamCity.Editor.Cells.WordsTakeNoPartInDistanceFieldsOrTracedRays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellWordsTest::RunTest(const FString& Parameters)
{
	// A ground's triangle, and beside it a sign's quad in white neon, a word's letters' master's: masked.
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
	FDreamCitySurfaceMesh Ink = Triangle(EDreamCitySurfaceKind::Building, TEXT("/DreamCity/Kits/Materials/MI_AdWords"), 100.0f);
	Ink.bLetters = true;
	const FDreamCitySurfaceMesh Wall = Triangle(EDreamCitySurfaceKind::Building, TEXT("/DreamCity/Kits/Materials/MI_AdWords"), 200.0f);
	const FDreamCitySurfaceMesh Lettering = Triangle(EDreamCitySurfaceKind::Lettering, TEXT("/DreamCity/Materials/Streets/MI_Lettering"), 300.0f);
	const bool Words[] = { false, true, true, false, true };

	const FBakedCell Cell(*this, TEXT("CellWords"), { Ground(), Quad, Ink, Wall, Lettering });
	UStaticMesh* Mesh = Cell.MeshOf(static_cast<int32>(UE_ARRAY_COUNT(Words)));
	if (!Mesh)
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellDecalsTest, "DreamCity.Editor.Cells.DecalsTakeNoPartInTracedRaysDistanceFieldsOrShadows",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellDecalsTest::RunTest(const FString& Parameters)
{
	// The ground; a line and a crossing in the plugin's paint, decals; a line a city paints with a material that is not one.
	const FDreamCitySurfaceMesh Line = Triangle(EDreamCitySurfaceKind::Marking, TEXT(""), 100.0f, true);
	const FDreamCitySurfaceMesh Crossing = Triangle(EDreamCitySurfaceKind::Crossing, TEXT(""), 200.0f, true);
	const FDreamCitySurfaceMesh Opaque = Triangle(EDreamCitySurfaceKind::Marking, TEXT("/DreamCity/Materials/Streets/MI_Kerb"), 300.0f, true);
	const bool Decals[] = { false, true, true, false };

	const FBakedCell Cell(*this, TEXT("CellDecals"), { Ground(), Line, Crossing, Opaque });
	UStaticMesh* Mesh = Cell.MeshOf(static_cast<int32>(UE_ARRAY_COUNT(Decals)));
	if (!Mesh)
	{
		return false;
	}
	for (int32 Section = 0; Section < static_cast<int32>(UE_ARRAY_COUNT(Decals)); ++Section)
	{
		const UMaterialInterface* Drawn = Mesh->GetStaticMaterials()[Section].MaterialInterface;
		const FMeshSectionInfo Info = Mesh->GetSectionInfoMap().Get(0, Section);
		const FString Name = Drawn ? Drawn->GetName() : FString(TEXT("none"));
		if (!TestEqual(FString::Printf(TEXT("section %d, %s, a decal"), Section, *Name), Drawn && Drawn->IsDeferredDecal(), Decals[Section]))
		{
			continue;
		}
		const TCHAR* Where = Decals[Section] ? TEXT("out of") : TEXT("in");
		TestEqual(FString::Printf(TEXT("section %d, %s, %s traced rays"), Section, *Name, Where), Info.bVisibleInRayTracing, !Decals[Section]);
		TestEqual(FString::Printf(TEXT("section %d, %s, %s distance fields' lighting"), Section, *Name, Where), Info.bAffectDistanceFieldLighting, !Decals[Section]);
		TestEqual(FString::Printf(TEXT("section %d, %s, %s"), Section, *Name, Decals[Section] ? TEXT("casts no shadow") : TEXT("casts its shadow")), Info.bCastShadow, !Decals[Section]);
	}
	return !HasAnyErrors();
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
