// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityMapGameModeCommandlet.h"

#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

UDreamCityMapGameModeCommandlet::UDreamCityMapGameModeCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityMapGameModeCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	FString MapPath;
	FString GameModePath;
	FParse::Value(*Params, TEXT("Map="), MapPath);
	FParse::Value(*Params, TEXT("GameMode="), GameModePath);
	if (MapPath.IsEmpty())
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCityMapGameMode needs -Map=/Game/..."));
		return 1;
	}

	UPackage* Package = LoadPackage(nullptr, *MapPath, LOAD_None);
	UWorld* World = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
	AWorldSettings* Settings = World && World->PersistentLevel ? World->PersistentLevel->GetWorldSettings(/*bChecked*/ false) : nullptr;
	if (!Settings)
	{
		UE_LOG(LogTemp, Error, TEXT("%s is no map with World Settings"), *MapPath);
		return 1;
	}

	UClass* GameMode = nullptr;
	if (!GameModePath.IsEmpty() && GameModePath != TEXT("None"))
	{
		GameMode = LoadClass<AGameModeBase>(nullptr, *GameModePath);
		if (!GameMode)
		{
			UE_LOG(LogTemp, Error, TEXT("%s is no game mode"), *GameModePath);
			return 1;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("%s: game mode override %s -> %s"), *MapPath, *GetNameSafe(Settings->DefaultGameMode.Get()), *GetNameSafe(GameMode));
	Settings->DefaultGameMode = GameMode;
	Package->MarkPackageDirty();

	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetMapPackageExtension());
	if (!UPackage::SavePackage(Package, World, *Filename, Args))
	{
		UE_LOG(LogTemp, Error, TEXT("Could not save %s"), *Filename);
		return 1;
	}
	UE_LOG(LogTemp, Display, TEXT("Saved %s"), *Filename);
	return 0;
#else
	return 1;
#endif
}
