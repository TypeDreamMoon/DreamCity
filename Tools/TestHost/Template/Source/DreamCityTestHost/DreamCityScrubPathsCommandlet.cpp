// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityScrubPathsCommandlet.h"

#include "HAL/FileManager.h"
#include "Misc/PackageName.h"
#include "UObject/MetaData.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectHash.h"

UDreamCityScrubPathsCommandlet::UDreamCityScrubPathsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityScrubPathsCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	FString Path;
	FString Key = TEXT("DreamFX.SourceFullPath");
	FParse::Value(*Params, TEXT("Path="), Path);
	FParse::Value(*Params, TEXT("Key="), Key);
	FString Folder;
	if (Path.IsEmpty() || !FPackageName::TryConvertLongPackageNameToFilename(Path / TEXT("x"), Folder))
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCityScrubPaths needs -Path=/Mount/Folder of a mounted folder"));
		return 1;
	}
	Folder = FPaths::GetPath(Folder);
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Folder, TEXT("*.uasset"), /*Files*/ true, /*Directories*/ false);
	Files.Sort();
	int32 Saved = 0;
	int32 Failed = 0;
	for (const FString& File : Files)
	{
		FString PackageName;
		if (!FPackageName::TryConvertFilenameToLongPackageName(File, PackageName))
		{
			UE_LOG(LogTemp, Error, TEXT("%s is in no mounted folder"), *File);
			++Failed;
			continue;
		}
		UPackage* Package = LoadPackage(nullptr, *PackageName, LOAD_None);
		UObject* Asset = Package ? Package->FindAssetInPackage() : nullptr;
		if (!Asset)
		{
			UE_LOG(LogTemp, Error, TEXT("Could not load %s"), *PackageName);
			++Failed;
			continue;
		}
		FMetaData& MetaData = Package->GetMetaData();
		int32 Removed = 0;
		ForEachObjectWithPackage(Package, [&MetaData, &Key, &Removed](UObject* Object)
		{
			if (!MetaData.GetValue(Object, *Key).IsEmpty())
			{
				MetaData.RemoveValue(Object, *Key);
				++Removed;
			}
			return true;
		});
		if (Removed == 0)
		{
			continue;
		}
		Package->MarkPackageDirty();
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		if (!UPackage::SavePackage(Package, Asset, *File, Args))
		{
			UE_LOG(LogTemp, Error, TEXT("Could not save %s"), *File);
			++Failed;
			continue;
		}
		UE_LOG(LogTemp, Display, TEXT("%s: %s taken out of %d object(s)"), *PackageName, *Key, Removed);
		++Saved;
	}
	UE_LOG(LogTemp, Display, TEXT("DreamCityScrubPaths: %d asset(s) under %s, %d saved, %d failed"), Files.Num(), *Path, Saved, Failed);
	return Failed == 0 ? 0 : 1;
#else
	return 1;
#endif
}
