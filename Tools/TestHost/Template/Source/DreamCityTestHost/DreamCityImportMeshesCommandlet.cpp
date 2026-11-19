// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityImportMeshesCommandlet.h"

#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "StaticMeshResources.h"
#include "UObject/Package.h"

#if WITH_EDITOR
#include "AssetImportTask.h"
#include "AssetToolsModule.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "IAssetTools.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogDreamCityImportMeshes, Log, All);

UDreamCityImportMeshesCommandlet::UDreamCityImportMeshesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityImportMeshesCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	FString Source;
	FString Dest;
	FString Only;
	FParse::Value(*Params, TEXT("Source="), Source);
	FParse::Value(*Params, TEXT("Dest="), Dest);
	FParse::Value(*Params, TEXT("Only="), Only, /*bShouldStopOnSeparator*/ false);
	if (Source.IsEmpty() || !Dest.StartsWith(TEXT("/")))
	{
		UE_LOG(LogDreamCityImportMeshes, Error, TEXT("Usage: -run=DreamCityImportMeshes -Source=<folder> -Dest=/Game/<path> [-Only=Name,...]"));
		return 1;
	}
	Dest.RemoveFromEnd(TEXT("/"));

	TArray<FString> Wanted;
	Only.ParseIntoArray(Wanted, TEXT(","));

	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *FPaths::Combine(Source, TEXT("*.fbx")), true, false);
	Files.Sort();
	if (!Wanted.IsEmpty())
	{
		Files.RemoveAll([&Wanted](const FString& File) { return !Wanted.Contains(FPaths::GetBaseFilename(File)); });
	}
	if (Files.IsEmpty())
	{
		UE_LOG(LogDreamCityImportMeshes, Error, TEXT("No .fbx to import in %s"), *Source);
		return 1;
	}

	// The legacy importer: it is the one a factory can be handed with its options set, and it makes no materials when told not to.
	if (IConsoleVariable* Interchange = IConsoleManager::Get().FindConsoleVariable(TEXT("Interchange.FeatureFlags.Import.FBX")))
	{
		Interchange->Set(false, ECVF_SetByCode);
	}

	// -Fresh: what is there goes first, so the mesh is made new -- imported again over itself, a mesh keeps the slot names
	// it had wherever the file's slots line up with them by place.
	const bool bFresh = FParse::Param(*Params, TEXT("Fresh"));

	IAssetTools& AssetTools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
	int32 Failed = 0;
	for (const FString& File : Files)
	{
		const FString Name = FPaths::GetBaseFilename(File);
		if (bFresh)
		{
			const FString Existing = FPackageName::LongPackageNameToFilename(Dest / Name, FPackageName::GetAssetPackageExtension());
			if (IFileManager::Get().FileExists(*Existing) && !FindPackage(nullptr, *(Dest / Name)))
			{
				IFileManager::Get().Delete(*Existing);
			}
		}

		UFbxImportUI* Options = NewObject<UFbxImportUI>();
		Options->bImportMesh = true;
		Options->bImportAsSkeletal = false;
		Options->MeshTypeToImport = FBXIT_StaticMesh;
		Options->bImportAnimations = false;
		Options->bImportMaterials = false;
		Options->bImportTextures = false;
		Options->bAutomatedImportShouldDetectType = false;
		Options->StaticMeshImportData->bReorderMaterialToFbxOrder = true;
		Options->StaticMeshImportData->bCombineMeshes = true;
		Options->StaticMeshImportData->bAutoGenerateCollision = false;
		Options->StaticMeshImportData->bGenerateLightmapUVs = false;
		Options->StaticMeshImportData->bRemoveDegenerates = true;
		Options->StaticMeshImportData->bBuildNanite = false;
		Options->StaticMeshImportData->NormalImportMethod = FBXNIM_ImportNormals;

		UFbxFactory* Factory = NewObject<UFbxFactory>();
		Factory->ImportUI = Options;
		Factory->SetDetectImportTypeOnImport(false);

		UAssetImportTask* Task = NewObject<UAssetImportTask>();
		Task->Filename = FPaths::Combine(Source, File);
		Task->DestinationPath = Dest;
		Task->DestinationName = Name;
		Task->bAutomated = true;
		Task->bReplaceExisting = true;
		Task->bReplaceExistingSettings = true;
		Task->bSave = true;
		Task->Factory = Factory;
		Task->Options = Options;

		AssetTools.ImportAssetTasks({ Task });

		UStaticMesh* Mesh = nullptr;
		for (UObject* Object : Task->GetObjects())
		{
			Mesh = Cast<UStaticMesh>(Object);
			if (Mesh)
			{
				break;
			}
		}
		if (!Mesh)
		{
			UE_LOG(LogDreamCityImportMeshes, Error, TEXT("%s did not import"), *File);
			++Failed;
			continue;
		}

		const FBox Box = Mesh->GetBoundingBox();
		const int32 Triangles = Mesh->GetRenderData() && Mesh->GetRenderData()->LODResources.Num() > 0
			? Mesh->GetRenderData()->LODResources[0].GetNumTriangles() : 0;
		TArray<FString> Slots;
		for (const FStaticMaterial& Material : Mesh->GetStaticMaterials())
		{
			Slots.Add(Material.MaterialSlotName.ToString());
		}
		UE_LOG(LogDreamCityImportMeshes, Display, TEXT("Imported %s: min (%.1f, %.1f, %.1f) max (%.1f, %.1f, %.1f) cm, %d triangles, slots (%s)"),
			*Mesh->GetPathName(), Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z, Triangles, *FString::Join(Slots, TEXT(", ")));
	}

	UE_LOG(LogDreamCityImportMeshes, Display, TEXT("Imported %d of %d meshes into %s"), Files.Num() - Failed, Files.Num(), *Dest);
	return Failed == 0 ? 0 : 1;
#else
	return 1;
#endif
}
