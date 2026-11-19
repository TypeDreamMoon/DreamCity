// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityAdAtlasCommandlet.h"

#include "DreamCityAdverts.h"
#include "DreamCityLog.h"
#include "Engine/Texture2D.h"
#include "ImageCore.h"
#include "ImageUtils.h"
#include "KitMeshes/DreamCityKitMaterials.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityAdAtlasCommandletPrivate
{
	/** The package at Path, to be written from scratch, an asset of its name already loaded moved out of the way. */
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

UDreamCityAdAtlasCommandlet::UDreamCityAdAtlasCommandlet()
{
	IsClient = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UDreamCityAdAtlasCommandlet::Main(const FString& Params)
{
	using namespace DreamCityAdAtlasCommandletPrivate;
	using namespace DreamCity::KitMeshes;

	FString Png;
	FString Package;
	int32 Columns = 1;
	int32 Rows = 1;
	int32 Pad = 0;
	FParse::Value(*Params, TEXT("-Png="), Png);
	FParse::Value(*Params, TEXT("-Package="), Package);
	FParse::Value(*Params, TEXT("-Columns="), Columns);
	FParse::Value(*Params, TEXT("-Rows="), Rows);
	FParse::Value(*Params, TEXT("-Pad="), Pad);
	Package = FPackageName::ObjectPathToPackageName(Package);
	if (Png.IsEmpty() || Package.IsEmpty() || !FPackageName::IsValidLongPackageName(Package) || Columns < 1 || Rows < 1 || Pad < 0)
	{
		UE_LOG(LogDreamCity, Error, TEXT("DreamCityAdAtlas takes -Png=<file> -Package=/Game/Ads/T_Ads -Columns=<n> -Rows=<n> -Pad=<texels>"));
		return 1;
	}
	FImage Image;
	if (!FImageUtils::LoadImage(*Png, Image))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s cannot be read as a picture"), *Png);
		return 1;
	}
	// The ads' master reads its cells and padding as fractions of a square atlas.
	if (Image.SizeX != Image.SizeY)
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s is %d by %d: an atlas of adverts is square"), *Png, Image.SizeX, Image.SizeY);
		return 1;
	}

	int32 Failed = 0;
	UTexture2D* Atlas = NewObject<UTexture2D>(PackageFor(Package), FName(FPackageName::GetShortName(Package)), RF_Public | RF_Standalone);
	Atlas->Source.Init(Image);
	Atlas->SRGB = true;
	Atlas->CompressionSettings = TC_Default;
	Atlas->LODGroup = TEXTUREGROUP_World;
	Atlas->MipGenSettings = TMGS_FromTextureGroup;
	Atlas->PostEditChange();
	Failed += Save(Atlas) ? 0 : 1;

	FDreamCityAdverts Table;
	Table.Atlas = Package;
	const TPair<EDreamCityAdLit, const TCHAR*> Parents[] = {
		{ EDreamCityAdLit::None, AdPaperPath }, { EDreamCityAdLit::Back, AdBackPath }, { EDreamCityAdLit::Front, AdFrontPath },
	};
	for (const TPair<EDreamCityAdLit, const TCHAR*>& Each : Parents)
	{
		const FString ParentPath = FString(Each.Value) + TEXT(".") + FPackageName::GetShortName(Each.Value);
		UMaterialInterface* Parent = LoadObject<UMaterialInterface>(nullptr, *ParentPath);
		if (!Parent)
		{
			UE_LOG(LogDreamCity, Error, TEXT("there is no %s to make the atlas's materials of"), Each.Value);
			++Failed;
			continue;
		}
		const FString Path = DreamCity::Adverts::MaterialOf(Table, Each.Key);
		UMaterialInstanceConstant* Instance = NewObject<UMaterialInstanceConstant>(PackageFor(Path), FName(FPackageName::GetShortName(Path)), RF_Public | RF_Standalone);
		Instance->SetParentEditorOnly(Parent);
		Instance->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Atlas")), Atlas);
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Columns")), static_cast<float>(Columns));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Rows")), static_cast<float>(Rows));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Pad")), static_cast<float>(Pad));
		Instance->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(TEXT("Texels")), static_cast<float>(Image.SizeX));
		Instance->PostEditChange();
		Failed += Save(Instance) ? 0 : 1;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Atlas %s, %d by %d px, %d by %d cells, %d texels padding: %d failed"), *Package, Image.SizeX, Image.SizeY, Columns, Rows, Pad, Failed);
	return Failed == 0 ? 0 : 1;
}
