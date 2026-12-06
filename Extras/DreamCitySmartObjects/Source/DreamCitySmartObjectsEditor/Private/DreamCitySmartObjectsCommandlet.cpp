// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySmartObjectsCommandlet.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCitySmartObjects.h"
#include "Misc/PackageName.h"
#include "Modules/ModuleManager.h"
#include "SmartObjectDefinition.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, DreamCitySmartObjectsEditor)

namespace DreamCitySmartObjectsCommandletPrivate
{
	/** "SOD_Street_Bench_0": a definition's asset name, of what may be in one; "SOD_Marked_seat" a grammar's point's. */
	FString AssetNameOf(const FDreamCityInteractionTemplate& Template, const int32 Point)
	{
		const FName Kind = Template.Interaction.Points.IsValidIndex(Point) ? Template.Interaction.Points[Point].Kind : NAME_None;
		FString Name = Template.Kit.IsEmpty() ? FString::Printf(TEXT("SOD_Marked_%s"), *Kind.ToString().ToLower())
			: FString::Printf(TEXT("SOD_%s_%s_%d"), *FPaths::GetBaseFilename(Template.Kit), *Template.Slot.ToString(), Point);
		for (TCHAR& Each : Name)
		{
			if (!FChar::IsAlnum(Each) && Each != TEXT('_'))
			{
				Each = TEXT('_');
			}
		}
		return Name;
	}

	bool Save(UObject& Asset)
	{
		UPackage* Package = Asset.GetPackage();
		Package->MarkPackageDirty();
		FAssetRegistryModule::AssetCreated(&Asset);
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		const FString File = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		return UPackage::SavePackage(Package, &Asset, *File, Args);
	}
}

UDreamCitySmartObjectsCommandlet::UDreamCitySmartObjectsCommandlet()
{
	IsClient = false;
	IsServer = false;
	IsEditor = true;
	LogToConsole = true;
}

int32 UDreamCitySmartObjectsCommandlet::Main(const FString& Params)
{
	using namespace DreamCitySmartObjectsCommandletPrivate;
	FString CityPath;
	FString Out = TEXT("/Game/DreamCity/SmartObjects");
	if (!FParse::Value(*Params, TEXT("City="), CityPath))
	{
		UE_LOG(LogDreamCitySmartObjects, Error, TEXT("Usage: -run=DreamCitySmartObjects -City=/Game/DreamCity/Town [-Out=/Game/DreamCity/SmartObjects]: a definition for each point of each kind of piece of the city's, and their list"));
		return 1;
	}
	FParse::Value(*Params, TEXT("Out="), Out);
	Out.RemoveFromEnd(TEXT("/"));
	const UDreamCityData* City = LoadObject<UDreamCityData>(nullptr, *CityPath);
	if (!City)
	{
		UE_LOG(LogDreamCitySmartObjects, Error, TEXT("No Dream City at %s"), *CityPath);
		return 1;
	}
	// The list kept as it is, with this city's points made again: another city's kits' points left as they were.
	const FString ListName = TEXT("DA_DreamCitySmartObjects");
	const FString ListPackage = Out / ListName;
	UDreamCitySmartObjectDefinitions* List = LoadObject<UDreamCitySmartObjectDefinitions>(nullptr, *(ListPackage + TEXT(".") + ListName), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!List)
	{
		List = NewObject<UDreamCitySmartObjectDefinitions>(CreatePackage(*ListPackage), *ListName, RF_Public | RF_Standalone);
	}
	int32 Made = 0;
	int32 Failed = 0;
	DreamCity::SmartObjects::ForEachPoint(*City, [&](const FDreamCityInteractionTemplate& Template, const int32 Point, const FString& Key)
	{
		const FString Name = AssetNameOf(Template, Point);
		UPackage* Package = CreatePackage(*(Out / Name));
		if (UObject* Was = FindObject<UObject>(Package, *Name))
		{
			Was->Rename(nullptr, GetTransientPackage(), REN_DontCreateRedirectors | REN_NonTransactional);
		}
		USmartObjectDefinition* Definition = DreamCity::SmartObjects::MakeDefinition(Template, Point, Package, *Name);
		if (Definition && Save(*Definition))
		{
			List->Definitions.Add(Key, Definition);
			++Made;
		}
		else
		{
			++Failed;
		}
	});
	const bool bSaved = Save(*List);
	UE_LOG(LogDreamCitySmartObjects, Display, TEXT("%s: %d Smart Object definitions made in %s, %d not; %s lists %d (name it in Project Settings > Plugins > Dream City Smart Objects)"),
		*City->City, Made, *Out, Failed, *List->GetPathName(), List->Definitions.Num());
	return Failed == 0 && bSaved ? 0 : 1;
}
