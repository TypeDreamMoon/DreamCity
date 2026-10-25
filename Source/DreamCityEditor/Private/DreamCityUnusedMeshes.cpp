// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityUnusedMeshes.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DreamCityLog.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "ObjectTools.h"
#include "UObject/Package.h"

namespace DreamCityEditor
{
	TArray<FString> RemoveUnusedMeshes(const FString& CityPath)
	{
		TArray<FString> Removed;
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		if (IsRunningCommandlet())
		{
			Registry.SearchAllAssets(true);
		}
		else if (Registry.IsLoadingAssets())
		{
			return Removed;
		}
		TArray<FAssetData> Unused;
		for (const TCHAR* Root : { TEXT("_Cells"), TEXT("_Lots"), TEXT("_Worlds") })
		{
			TArray<FAssetData> Assets;
			Registry.GetAssetsByPath(FName(CityPath + Root), Assets, /*bRecursive=*/true);
			for (const FAssetData& Asset : Assets)
			{
				const FString Package = Asset.PackageName.ToString();
				if (Asset.AssetClassPath != UStaticMesh::StaticClass()->GetClassPathName() || FindPackage(nullptr, *Package) || !FPackageName::DoesPackageExist(Package))
				{
					continue;
				}
				TArray<FName> Referencers;
				Registry.GetReferencers(Asset.PackageName, Referencers);
				Referencers.Remove(Asset.PackageName);
				if (Referencers.IsEmpty())
				{
					Unused.Add(Asset);
				}
			}
		}
		if (Unused.IsEmpty())
		{
			return Removed;
		}
		ObjectTools::DeleteAssets(Unused, /*bShowConfirmation=*/false);
		for (const FAssetData& Asset : Unused)
		{
			if (!FPackageName::DoesPackageExist(Asset.PackageName.ToString()))
			{
				Removed.Add(Asset.PackageName.ToString());
			}
		}
		UE_LOG(LogDreamCity, Display, TEXT("Removed %d meshes of %s that no map uses any more"), Removed.Num(), *CityPath);
		return Removed;
	}
}
