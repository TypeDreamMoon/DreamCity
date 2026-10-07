// Copyright DreamMoon. All Rights Reserved.

#include "KitMeshes/DreamCityKitMeshesCommandlet.h"

#include "DreamCityLog.h"
#include "KitMeshes/DreamCityKitMaterials.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityKitMeshesCommandletPrivate
{
	using namespace DreamCity::KitMeshes;

	/**
	 * The package at Path, to be written from scratch: what its file on disk holds is never read, and an asset of its
	 * name already loaded is moved out of the way.
	 */
	UPackage* PackageFor(const FString& Path)
	{
		UPackage* Package = CreatePackage(*Path);
		if (UObject* Old = StaticFindObjectFast(UObject::StaticClass(), Package, FName(FPackageName::GetShortName(Path))))
		{
			Old->ClearFlags(RF_Public | RF_Standalone);
			Old->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
		Package->MarkAsFullyLoaded();
		return Package;
	}

	bool Save(UObject* Asset)
	{
		UPackage* Package = Asset->GetOutermost();
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
		return bSaved;
	}
}

UDreamCityKitMeshesCommandlet::UDreamCityKitMeshesCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityKitMeshesCommandlet::Main(const FString& Params)
{
	using namespace DreamCityKitMeshesCommandletPrivate;

	FString Filename;
	if (!FPackageName::TryConvertLongPackageNameToFilename(FString(MasterPath), Filename))
	{
		UE_LOG(LogDreamCity, Error, TEXT("/DreamCity/ is not mounted: the plugin's content cannot be written"));
		return 1;
	}

	int32 Failed = 0;
	UMaterial* Master = CreateMaster(PackageFor(MasterPath), FName(FPackageName::GetShortName(MasterPath)));
	Failed += Save(Master) ? 0 : 1;

	for (int32 Index = 0; Index < static_cast<int32>(ESurface::Num); ++Index)
	{
		const ESurface Surface = static_cast<ESurface>(Index);
		const FString Path = SurfaceMaterialPath(Surface);
		UMaterialInstanceConstant* Instance = CreateInstance(PackageFor(Path), FName(FPackageName::GetShortName(Path)), Master, LookOf(Surface));
		Failed += Save(Instance) ? 0 : 1;
	}
	for (const TPair<FString, FSurfaceLook>& Street : StreetLooks())
	{
		UMaterialInstanceConstant* Instance = CreateInstance(PackageFor(Street.Key), FName(FPackageName::GetShortName(Street.Key)), Master, Street.Value);
		Failed += Save(Instance) ? 0 : 1;
	}

	if (Failed > 0)
	{
		UE_LOG(LogDreamCity, Error, TEXT("%d assets could not be saved"), Failed);
	}
	return Failed > 0 ? 1 : 0;
}
