// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNaniteMaterialsCommandlet.h"

#include "DreamCityLog.h"
#include "Materials/MaterialInstanceConstant.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityNaniteMaterialsCommandletPrivate
{
	const TCHAR* const DefaultOut = TEXT("/Game/DreamCity/Nanite");

	/** The packages named after Key in Params, split at commas. */
	TArray<FString> NaniteMaterialsListOf(const FString& Params, const TCHAR* Key)
	{
		FString Text;
		TArray<FString> List;
		if (FParse::Value(*Params, Key, Text, /*bShouldStopOnSeparator*/ false))
		{
			Text.ParseIntoArray(List, TEXT(","));
			for (FString& Entry : List)
			{
				Entry.TrimStartAndEndInline();
			}
			List.RemoveAll([](const FString& Entry) { return Entry.IsEmpty(); });
		}
		return List;
	}

	/** Path's object: Path itself where it names one, else the asset of the package Path names. */
	FString NaniteMaterialsObjectPath(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
	}
}

UDreamCityNaniteMaterialsCommandlet::UDreamCityNaniteMaterialsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityNaniteMaterialsCommandlet::Main(const FString& Params)
{
	using namespace DreamCityNaniteMaterialsCommandletPrivate;

	const TArray<FString> Materials = NaniteMaterialsListOf(Params, TEXT("Materials="));
	FString Out = DefaultOut;
	FParse::Value(*Params, TEXT("Out="), Out);
	Out.RemoveFromEnd(TEXT("/"));
	const bool bDryRun = FParse::Param(*Params, TEXT("DryRun"));
	if (Materials.IsEmpty())
	{
		UE_LOG(LogDreamCity, Error, TEXT("DreamCityNaniteMaterials: no -Materials=<material>,<material>... to make fit for Nanite"));
		return 1;
	}

	const uint32 NaniteBit = 1u << MATUSAGE_Nanite;
	bool bFailed = false;
	int32 Made = 0;
	for (const FString& Path : Materials)
	{
		UMaterialInterface* Source = LoadObject<UMaterialInterface>(nullptr, *NaniteMaterialsObjectPath(Path));
		if (!Source)
		{
			UE_LOG(LogDreamCity, Error, TEXT("DreamCityNaniteMaterials: %s does not load as a material"), *Path);
			bFailed = true;
			continue;
		}
		if (Source->GetUsageFlags() & NaniteBit)
		{
			UE_LOG(LogDreamCity, Display, TEXT("DreamCityNaniteMaterials: %s is used with Nanite already: left out"), *Source->GetPathName());
			continue;
		}
		const FString Name = Source->GetName() + TEXT("_Nanite");
		const FString PackagePath = Out / Name;
		if (bDryRun)
		{
			UE_LOG(LogDreamCity, Display, TEXT("DreamCityNaniteMaterials: would make %s.%s, an instance of %s used with Nanite"), *PackagePath, *Name,
				*Source->GetPathName());
			continue;
		}

		UPackage* Package = FPackageName::DoesPackageExist(PackagePath) ? LoadPackage(nullptr, *PackagePath, LOAD_None) : nullptr;
		Package = Package ? Package : CreatePackage(*PackagePath);
		UMaterialInstanceConstant* Instance = FindObject<UMaterialInstanceConstant>(Package, *Name);
		if (!Instance)
		{
			if (UObject* Other = StaticFindObject(UObject::StaticClass(), Package, *Name))
			{
				Other->Rename(*MakeUniqueObjectName(GetTransientPackage(), Other->GetClass(), *(Name + TEXT("_Old"))).ToString(), GetTransientPackage(),
					REN_DontCreateRedirectors | REN_NonTransactional);
				Other->ClearFlags(RF_Public | RF_Standalone);
			}
			Instance = NewObject<UMaterialInstanceConstant>(Package, *Name, RF_Public | RF_Standalone);
		}
		Instance->SetParentEditorOnly(Source);

		// The usage the instance says of its own: Nanite set, every other its parent's; then its own shaders, its permutation
		// no longer its parent's.
		FMaterialInstanceBasePropertyOverrides Overrides = Instance->BasePropertyOverrides;
		Overrides.bOverride_UsageFlags = NaniteBit;
		Overrides.UsageFlags = Source->GetUsageFlags() | NaniteBit;
		FStaticParameterSet Statics;
		Instance->GetStaticParameterValues(Statics);
		Instance->UpdateStaticPermutation(Statics, Overrides, /*bForceStaticPermutationUpdate*/ true);
		Instance->PostEditChange();
		Instance->MarkPackageDirty();

		if (!(Instance->GetUsageFlags() & NaniteBit))
		{
			UE_LOG(LogDreamCity, Error, TEXT("DreamCityNaniteMaterials: %s is not used with Nanite once made"), *Instance->GetPathName());
			bFailed = true;
			continue;
		}
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.Error = GError;
		if (!UPackage::SavePackage(Package, Instance, *Filename, Args))
		{
			UE_LOG(LogDreamCity, Error, TEXT("DreamCityNaniteMaterials: %s did not save"), *Filename);
			bFailed = true;
			continue;
		}
		++Made;
		UE_LOG(LogDreamCity, Display, TEXT("DreamCityNaniteMaterials: %s, an instance of %s used with Nanite (usage 0x%08x, its parent's 0x%08x)"),
			*Instance->GetPathName(), *Source->GetPathName(), Instance->GetUsageFlags(), Source->GetUsageFlags());
	}
	UE_LOG(LogDreamCity, Display, TEXT("DreamCityNaniteMaterials: %d made of %d%s"), Made, Materials.Num(), bFailed ? TEXT(", some failed") : TEXT(""));
	return bFailed ? 1 : 0;
}
