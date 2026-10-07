// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityImportKitCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDckImport.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

namespace DreamCityImportKitCommandletPrivate
{
	/** Mesh bounds from the assets, to check what is written compiles. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString ObjectPath = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *ObjectPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};
}

UDreamCityImportKitCommandlet::UDreamCityImportKitCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityImportKitCommandlet::Main(const FString& Params)
{
	using namespace DreamCityImportKitCommandletPrivate;

	FString Folder;
	FString Kit;
	if (!FParse::Value(*Params, TEXT("Folder="), Folder) || !FParse::Value(*Params, TEXT("Kit="), Kit))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityImportKit -Folder=/Game/... -Kit=<package, such as @game/kits/Fence> [-Recursive] [-Force]"));
		return 1;
	}
	Folder.RemoveFromEnd(TEXT("/"));
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(Folder, false, &Reason))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s is not a content folder: %s"), *Folder, *Reason.ToString());
		return 1;
	}

	// Where the kit goes: the file its package names, which is never silently replaced.
	FString File;
	if (!FDreamCityPackages::Default().Resolve(Kit, TEXT(".dck"), File))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s is in no package root: name it @dreamcity/..., @game/... or /Game/..."), *Kit);
		return 1;
	}
	File = FPaths::ConvertRelativePathToFull(File);
	if (IFileManager::Get().FileExists(*File) && !FParse::Param(*Params, TEXT("Force")))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s is already there; -Force replaces it"), *File);
		return 1;
	}

	// The folder's static meshes, in a stable order.
	const bool bRecursive = FParse::Param(*Params, TEXT("Recursive"));
	IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
	Registry.ScanPathsSynchronous({ Folder }, true);
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(Folder));
	Filter.bRecursivePaths = bRecursive;
	Filter.ClassPaths.Add(UStaticMesh::StaticClass()->GetClassPathName());
	Filter.bRecursiveClasses = true;
	TArray<FAssetData> Assets;
	Registry.GetAssets(Filter, Assets);
	if (Assets.IsEmpty())
	{
		UE_LOG(LogDreamCity, Error, TEXT("There is no static mesh in %s%s"), *Folder, bRecursive ? TEXT(" or under it") : TEXT(" (-Recursive looks under it too)"));
		return 1;
	}
	TArray<FString> Meshes;
	for (const FAssetData& Asset : Assets)
	{
		Meshes.AddUnique(Asset.PackageName.ToString());
	}
	Meshes.Sort();

	// Written, then compiled with the meshes' bounds before it goes to disk.
	const FString Text = DreamCity::Dck::WriteImportedKit(Kit, Meshes, Folder, LINE_TERMINATOR);
	const FAssetMeshes Bounds;
	const FDreamCityDckResult Compiled = DreamCity::Dck::Compile(Text, &Bounds);
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Diagnostic.ToString());
	}
	const FDreamCityKit* Imported = Compiled.Find(Kit);
	if (Compiled.HasErrors() || !Imported)
	{
		UE_LOG(LogDreamCity, Error, TEXT("The kit written from %s does not compile; nothing was written"), *Folder);
		return 1;
	}
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(File), true);
	if (!FFileHelper::SaveStringToFile(Text, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Could not write %s"), *File);
		return 1;
	}
	for (int32 Index = 0; Index < Imported->Slots.Num() && Index < Meshes.Num(); ++Index)
	{
		const FDreamCityKitSlot& Slot = Imported->Slots[Index];
		// The pivot is where the mesh's origin sits from its box's minimum corner: which way a piece reaches from it.
		UE_LOG(LogDreamCity, Display, TEXT("%-24s %s  %.1f x %.1f x %.1f cm, pivot (%.1f, %.1f, %.1f)"), *Slot.Name.ToString(), *Meshes[Index],
			Slot.Size.X, Slot.Size.Y, Slot.Size.Z, Slot.Pivot.X, Slot.Pivot.Y, Slot.Pivot.Z);
	}
	UE_LOG(LogDreamCity, Display, TEXT("Wrote %s: kit %s, %d slots; their names are guesses"), *File, *Kit, Imported->Slots.Num());
	return 0;
}
