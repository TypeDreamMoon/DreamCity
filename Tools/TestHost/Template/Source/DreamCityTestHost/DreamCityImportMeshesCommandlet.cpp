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
#include "DreamCityKitSolids.h"
#include "Factories/FbxFactory.h"
#include "Factories/FbxImportUI.h"
#include "Factories/FbxStaticMeshImportData.h"
#include "IAssetTools.h"
#include "Misc/FileHelper.h"
#include "PhysicsEngine/BodySetup.h"
#include "UObject/MetaData.h"
#include "UObject/SavePackage.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogDreamCityImportMeshes, Log, All);

#if WITH_EDITOR
namespace DreamCityImportMeshesPrivate
{
	/** What a mesh imported to collide with nothing says so with, in its package's metadata: none of its own, on purpose. */
	const TCHAR* const CollisionKey = TEXT("DreamCity.Collision");
	const TCHAR* const NoCollision = TEXT("None");

	/** The names -NoCollision gives: "Name,Name", or "@file" -- a name a line, # a comment -- relative to the project. */
	TArray<FString> NamesOf(const FString& Given)
	{
		TArray<FString> Names;
		if (Given.StartsWith(TEXT("@")))
		{
			FString File = Given.RightChop(1);
			if (FPaths::IsRelative(File))
			{
				File = FPaths::Combine(FPaths::ProjectDir(), File);
			}
			TArray<FString> Lines;
			if (!FFileHelper::LoadFileToStringArray(Lines, *File))
			{
				UE_LOG(LogDreamCityImportMeshes, Error, TEXT("-NoCollision: cannot read %s"), *File);
			}
			for (FString& Line : Lines)
			{
				Line.TrimStartAndEndInline();
				if (!Line.IsEmpty() && !Line.StartsWith(TEXT("#")))
				{
					Names.Add(Line);
				}
			}
			return Names;
		}
		Given.ParseIntoArray(Names, TEXT(","));
		for (FString& Name : Names)
		{
			Name.TrimStartAndEndInline();
		}
		return Names;
	}

	/** Whether a file holds collision of its own: a node named UCX_ -- written as it is in a binary file as in a text one. */
	bool HasCollisionOfItsOwn(const FString& File)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *File))
		{
			return false;
		}
		static const uint8 Mark[] = { 'U', 'C', 'X', '_' };
		for (int32 Index = 0; Index + 4 <= Bytes.Num(); ++Index)
		{
			if (FMemory::Memcmp(&Bytes[Index], Mark, 4) == 0)
			{
				return true;
			}
		}
		return false;
	}

	bool Save(UStaticMesh& Mesh)
	{
		UPackage* Package = Mesh.GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		return UPackage::SavePackage(Package, &Mesh, *Filename, Args);
	}
}
#endif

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
	using namespace DreamCityImportMeshesPrivate;
	FString Source;
	FString Dest;
	FString Only;
	FString Bare;
	FParse::Value(*Params, TEXT("Source="), Source);
	FParse::Value(*Params, TEXT("Dest="), Dest);
	FParse::Value(*Params, TEXT("Only="), Only, /*bShouldStopOnSeparator*/ false);
	FParse::Value(*Params, TEXT("NoCollision="), Bare, /*bShouldStopOnSeparator*/ false);
	if (Source.IsEmpty() || !Dest.StartsWith(TEXT("/")))
	{
		UE_LOG(LogDreamCityImportMeshes, Error, TEXT("Usage: -run=DreamCityImportMeshes -Source=<folder> -Dest=/Game/<path> [-Only=Name,...] [-NoCollision=Name,... | @file] [-Fresh]"));
		return 1;
	}
	// What a body meets of each mesh: the collision its file brings (UCX_ nodes) where it brings any; none for a mesh
	// -NoCollision names, which its package's metadata says on purpose; and for the rest, boxes storey by storey as the
	// library's kits have (DreamCity::KitMeshes::CollideAsSolids).
	const TArray<FString> Uncollided = NamesOf(Bare);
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
		// Saved below, once it collides as it should.
		Task->bSave = false;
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

		// Imported over itself, a mesh whose file brings no collision keeps what it had: made again here either way.
		FString Collides;
		FMetaData& MetaData = Mesh->GetOutermost()->GetMetaData();
		if (HasCollisionOfItsOwn(Task->Filename))
		{
			MetaData.RemoveValue(Mesh, CollisionKey);
			Collides = FString::Printf(TEXT("%d of its file's"), Mesh->GetBodySetup() ? Mesh->GetBodySetup()->AggGeom.GetElementCount() : 0);
		}
		else if (Uncollided.Contains(Name))
		{
			if (UBodySetup* Body = Mesh->GetBodySetup())
			{
				Body->RemoveSimpleCollision();
				Body->InvalidatePhysicsData();
				Body->CreatePhysicsMeshes();
			}
			MetaData.SetValue(Mesh, CollisionKey, NoCollision);
			Collides = TEXT("none, as -NoCollision says");
		}
		else
		{
			MetaData.RemoveValue(Mesh, CollisionKey);
			Collides = DreamCity::KitMeshes::CollideAsSolids(*Mesh)
				? FString::Printf(TEXT("%d boxes storey by storey"), Mesh->GetBodySetup()->AggGeom.GetElementCount()) : FString(TEXT("none: nothing to stand round"));
		}
		if (!Save(*Mesh))
		{
			UE_LOG(LogDreamCityImportMeshes, Error, TEXT("%s could not be saved"), *Mesh->GetPathName());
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
		UE_LOG(LogDreamCityImportMeshes, Display, TEXT("Imported %s: min (%.1f, %.1f, %.1f) max (%.1f, %.1f, %.1f) cm, %d triangles, slots (%s), collision %s"),
			*Mesh->GetPathName(), Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z, Triangles, *FString::Join(Slots, TEXT(", ")), *Collides);
	}
	for (const FString& Name : Uncollided)
	{
		if (!Files.ContainsByPredicate([&Name](const FString& File) { return FPaths::GetBaseFilename(File) == Name; }) && Wanted.IsEmpty())
		{
			UE_LOG(LogDreamCityImportMeshes, Warning, TEXT("-NoCollision names %s, which is no file in %s"), *Name, *Source);
		}
	}

	UE_LOG(LogDreamCityImportMeshes, Display, TEXT("Imported %d of %d meshes into %s"), Files.Num() - Failed, Files.Num(), *Dest);
	return Failed == 0 ? 0 : 1;
#else
	return 1;
#endif
}
