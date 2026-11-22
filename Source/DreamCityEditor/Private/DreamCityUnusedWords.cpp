// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWorldCompile.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "UObject/Package.h"
#include "UObject/UObjectGlobals.h"
#include "UObject/UObjectIterator.h"

namespace DreamCityEditor
{
	TArray<FString> DropUnusedWords(UDreamCityData& Data)
	{
		TArray<FString> Dropped;
		const UPackage* Owner = Data.GetOutermost();
		if (!Owner || Owner == GetTransientPackage())
		{
			return Dropped;
		}
		const FString City = Owner->GetName();
		// Its words' atlas and children, its plates', and its raised words' meshes ("<city>_Raised_<fingerprint>").
		const FString Atlases[] = { City + TEXT("_Words"), City + DreamCity::Words::PlatesSuffix, City + TEXT("_Raised") };
		// What it uses now.
		TSet<FString> Used;
		for (const FDreamCityRaisedWord& Word : Data.Expansion.RaisedWords)
		{
			Used.Add(Word.Mesh);
		}
		for (const TArray<FDreamCityWordMaterial>* Materials : { &Data.Expansion.WordMaterials, &Data.Expansion.PlateMaterials })
		{
			for (const FDreamCityWordMaterial& Each : *Materials)
			{
				Used.Add(Each.Words);
			}
		}
		for (const TSoftObjectPtr<UTexture2D>* Kept : { &Data.WordAtlas, &Data.PlateAtlas })
		{
			if (!Kept->IsNull())
			{
				Used.Add(Kept->ToSoftObjectPath().GetLongPackageName());
			}
		}

		// What lies beside it of its words, loaded or on disk, that it does not use.
		IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
		TArray<FAssetData> Beside;
		Registry.GetAssetsByPath(FName(*FPackageName::GetLongPackagePath(City)), Beside, /*bRecursive=*/false, /*bIncludeOnlyOnDiskAssets=*/false);
		TArray<FString> Unused;
		const auto Consider = [&](const FString& Package)
		{
			for (const FString& Atlas : Atlases)
			{
				if ((Package == Atlas || Package.StartsWith(Atlas + TEXT("_"), ESearchCase::CaseSensitive)) && !Used.Contains(Package))
				{
					Unused.AddUnique(Package);
				}
			}
		};
		for (const FAssetData& Asset : Beside)
		{
			Consider(Asset.PackageName.ToString());
		}
		// And those made in this session and not saved yet, under a root the registry does not watch.
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			if (IsValid(*It))
			{
				Consider(It->GetName());
			}
		}
		Unused.Sort();

		TArray<UObject*> Doomed;
		for (const FString& Package : Unused)
		{
			// Referred to by an asset on disk not loaded -- loaded ones are asked as they are now, below -- other than the city
			// and what goes with this: kept.
			TArray<FName> Referrers;
			Registry.GetReferencers(FName(*Package), Referrers);
			const bool bOnDisk = Referrers.ContainsByPredicate([&](const FName& Referrer)
			{
				const FString Name = Referrer.ToString();
				return Name != City && Name != Package && !Unused.Contains(Name) && !FindPackage(nullptr, *Name);
			});
			if (bOnDisk)
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s is no longer used by %s, but is kept: an asset on disk refers to it"), *Package, *City);
				continue;
			}
			UObject* Asset = LoadObject<UObject>(nullptr, *(Package + TEXT(".") + FPackageName::GetShortName(Package)), nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (!Asset)
			{
				continue;
			}
			// Referred to by anything loaded but the city and what goes with this, or by what undo would bring back: kept, for a
			// later bake to take away.
			bool bReferenced = false;
			bool bByUndo = false;
			FReferencerInformationList Referencers;
			ObjectTools::GatherObjectReferencersForDeletion(Asset, bReferenced, bByUndo, &Referencers);
			const auto Other = [&Data, &Unused](const FReferencerInformation& Each)
			{
				return Each.Referencer && Each.Referencer != &Data && Each.Referencer->GetOutermost() != Data.GetOutermost()
					&& !Unused.Contains(Each.Referencer->GetOutermost()->GetName());
			};
			if (bByUndo || (bReferenced && (Referencers.InternalReferences.ContainsByPredicate(Other) || Referencers.ExternalReferences.ContainsByPredicate(Other))))
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s is no longer used by %s, but is kept: %s refers to it"), *Package, *City, bByUndo ? TEXT("undo") : TEXT("something loaded"));
				continue;
			}
			Doomed.Add(Asset);
			Dropped.Add(Package);
		}
		if (!Doomed.IsEmpty())
		{
			ObjectTools::DeleteObjectsUnchecked(Doomed);
			UE_LOG(LogDreamCity, Display, TEXT("Took away %d of %s's words it no longer uses: %s"), Doomed.Num(), *City, *FString::Join(Dropped, TEXT(", ")));
		}
		return Dropped;
	}
}
