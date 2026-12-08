// Copyright DreamMoon. All Rights Reserved.

// A cell's surfaces baked into a static mesh keep what a mesh authored where a surface kept it -- its normals,
// tangents, vertex colours and texture coordinates past the first -- and are not computed over; the surfaces of
// polygons and streets beside them are computed as ever.

#include "DreamCityCellActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "MeshDescription.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "StaticMeshAttributes.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCellAttributesTest, "DreamCity.Editor.Cells.ASurfaceThatKeptWhatItsMeshAuthoredIsBakedWithIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityCellAttributesTest::RunTest(const FString& Parameters)
{
	// A private mount writes only to this test's unique Saved directory, never to project content.
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityAttributes_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/CellAttributes") / Token) + TEXT("/");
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
		TestTrue(TEXT("removed the exact private fixture directory"), DreamCityEditorTests::DeleteFixtureDirectory(Directory));
	};

	// A triangle lying flat that a mesh authored normals leaning towards +X for, tangents square to them, a red vertex
	// colour and a second texture coordinate; and a flat triangle of a polygon beside it, keeping nothing.
	const FVector3f Leaning(0.6f, 0.0f, 0.8f);
	const FVector4f Tangent(0.8f, 0.0f, -0.6f, 1.0f);
	FDreamCitySurfaceMesh Kept;
	Kept.Kind = EDreamCitySurfaceKind::Building;
	Kept.Positions = { FVector3f(100, 100, 0), FVector3f(400, 100, 0), FVector3f(100, 400, 0) };
	Kept.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
	Kept.Indices = { 0, 1, 2 };
	Kept.Normals = { Leaning, Leaning, Leaning };
	Kept.Tangents = { Tangent, Tangent, Tangent };
	Kept.Colors = { FColor(255, 0, 0, 255), FColor(255, 0, 0, 255), FColor(255, 0, 0, 255) };
	Kept.ExtraUVChannels = 1;
	Kept.ExtraUVs = { FVector2f(0.25f, 0.5f), FVector2f(0.75f, 0.5f), FVector2f(0.25f, 0.9f) };
	FDreamCitySurfaceMesh Plain;
	Plain.Kind = EDreamCitySurfaceKind::Ground;
	Plain.Positions = { FVector3f(500, 100, 0), FVector3f(800, 100, 0), FVector3f(500, 400, 0) };
	Plain.UVs = { FVector2f(0, 0), FVector2f(300, 0), FVector2f(0, 300) };
	Plain.Indices = { 0, 1, 2 };
	Data->City = TEXT("Attributes");
	Data->Surfaces = { Kept, Plain };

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
	if (!TestNotNull(TEXT("a baked cell"), Cell) || !TestNotNull(TEXT("its mesh"), Mesh))
	{
		return false;
	}
	const FMeshDescription* Source = Mesh->GetMeshDescription(0);
	if (!TestNotNull(TEXT("its source"), Source))
	{
		return false;
	}

	// The source keeps what the surface kept, section by section: the first has its own, the second the defaults.
	const FStaticMeshConstAttributes Attributes(*Source);
	const TVertexInstanceAttributesConstRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	const TVertexInstanceAttributesConstRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
	const TVertexInstanceAttributesConstRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();
	const TVertexInstanceAttributesConstRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
	TestEqual(TEXT("two texture coordinate channels, for the surface that has a second"), UVs.GetNumChannels(), 2);
	int32 KeptCorners = 0;
	int32 Wrong = 0;
	for (const FTriangleID Triangle : Source->Triangles().GetElementIDs())
	{
		const bool bIsKept = Source->GetTrianglePolygonGroup(Triangle).GetValue() == 0;
		for (const FVertexInstanceID Instance : Source->GetTriangleVertexInstances(Triangle))
		{
			if (bIsKept)
			{
				++KeptCorners;
				Wrong += Normals[Instance].Equals(Leaning, 1e-6f) && Tangents[Instance].Equals(FVector3f(Tangent.X, Tangent.Y, Tangent.Z), 1e-6f)
					&& Colors[Instance].Equals(FVector4f(1.0f, 0.0f, 0.0f, 1.0f), 1e-6f) && UVs.Get(Instance, 1).Y > 0.4f ? 0 : 1;
			}
			else
			{
				// Nothing was authored here: the second channel is zero and the colour white.
				Wrong += UVs.Get(Instance, 1).IsNearlyZero() && Colors[Instance].Equals(FVector4f(1.0f, 1.0f, 1.0f, 1.0f), 1e-6f) ? 0 : 1;
			}
		}
	}
	TestEqual(TEXT("three corners of the surface that kept its own"), KeptCorners, 3);
	TestEqual(TEXT("each with what it kept, the other's with nothing"), Wrong, 0);

	// And so the build left them alone: the mesh draws the normals the mesh authored, not those of the triangle it lies
	// flat as, which are up; the polygon's triangle beside it is computed, up.
	const FStaticMeshRenderData* Render = Mesh->GetRenderData();
	if (!TestTrue(TEXT("built"), Render && !Render->LODResources.IsEmpty() && Render->LODResources[0].Sections.Num() == 2))
	{
		return false;
	}
	const FStaticMeshLODResources& Lod = Render->LODResources[0];
	if (!TestTrue(TEXT("with vertices to read"), Lod.VertexBuffers.StaticMeshVertexBuffer.GetNumVertices() >= 6))
	{
		return false;
	}
	for (int32 SectionIndex = 0; SectionIndex < 2; ++SectionIndex)
	{
		const FStaticMeshSection& Section = Lod.Sections[SectionIndex];
		int32 Drawn = 0;
		int32 Off = 0;
		for (uint32 Vertex = Section.MinVertexIndex; Vertex <= Section.MaxVertexIndex; ++Vertex)
		{
			++Drawn;
			const FVector3f Normal = Lod.VertexBuffers.StaticMeshVertexBuffer.VertexTangentZ(Vertex);
			Off += Normal.Equals(SectionIndex == 0 ? Leaning : FVector3f(0.0f, 0.0f, 1.0f), 0.02f) ? 0 : 1;
		}
		TestTrue(FString::Printf(TEXT("section %d has its vertices"), SectionIndex), Drawn >= 3);
		TestEqual(FString::Printf(TEXT("section %d draws %s"), SectionIndex, SectionIndex == 0 ? TEXT("the authored normals") : TEXT("the computed, up")), Off, 0);
	}
	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
