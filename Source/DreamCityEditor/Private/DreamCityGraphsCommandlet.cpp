// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGraphsCommandlet.h"

#include "DreamCityCityLots.h"
#include "DreamCityData.h"
#include "DreamCityExpandBuilding.h"
#include "DreamCityLog.h"
#include "DreamCityStreetPieces.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "Elements/PCGUserParameterGet.h"
#include "InstanceDataPackers/PCGInstanceDataPackerByAttribute.h"
#include "MeshSelectors/PCGMeshSelectorByAttribute.h"
#include "Misc/PackageName.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityGraphsCommandletPrivate
{
	const TCHAR* const BuildingsGraph = TEXT("/DreamCity/PCG/PCG_DreamCityBuildings");

	/** The package at Path, written from scratch: an asset of its name already loaded is moved out of the way. */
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

	/**
	 * The city's buildings as a graph: City, a graph parameter, feeds City Lots, Expand Building and City Street Pieces;
	 * the lots in the bounds the graph runs in grow into points, the street pieces in them come as points, and a spawner
	 * draws each with the mesh and materials it names, its tint the instance's custom data.
	 */
	UPCGGraph* MakeBuildingsGraph(UPackage& Package)
	{
		UPCGGraph* Graph = NewObject<UPCGGraph>(&Package, FName(FPackageName::GetShortName(Package.GetName())), RF_Public | RF_Standalone | RF_Transactional);

		FPropertyBagPropertyDesc CityParameter(TEXT("City"), EPropertyBagPropertyType::SoftObject, UDreamCityData::StaticClass());
		Graph->AddUserParameters({ CityParameter });
		const FPropertyBagPropertyDesc* City = Graph->GetUserParametersStruct()->FindPropertyDescByName(TEXT("City"));
		check(City);

		UPCGUserParameterGetSettings* GetCity = nullptr;
		UPCGNode* CityNode = Graph->AddNodeOfType(GetCity);
		GetCity->PropertyGuid = City->ID;
		GetCity->PropertyName = City->Name;
		CityNode->SetNodeTitle(City->Name, /*bApplySanitization=*/false);
		CityNode->SetSettingsInterface(GetCity);

		UDreamCityCityLotsSettings* Lots = nullptr;
		UPCGNode* LotsNode = Graph->AddNodeOfType(Lots);
		UDreamCityExpandBuildingSettings* Expand = nullptr;
		UPCGNode* ExpandNode = Graph->AddNodeOfType(Expand);
		UDreamCityStreetPiecesSettings* Streets = nullptr;
		UPCGNode* StreetsNode = Graph->AddNodeOfType(Streets);

		UPCGStaticMeshSpawnerSettings* Spawner = nullptr;
		UPCGNode* SpawnerNode = Graph->AddNodeOfType(Spawner);
		Spawner->SetMeshSelectorType(UPCGMeshSelectorByAttribute::StaticClass());
		UPCGMeshSelectorByAttribute* Selector = CastChecked<UPCGMeshSelectorByAttribute>(Spawner->MeshSelectorParameters);
		Selector->AttributeName = DreamCity::PieceAttributes::Mesh;
		Selector->bUseAttributeMaterialOverrides = true;
		for (int32 Slot = 0; Slot < DreamCity::PieceAttributes::MinimumMaterialAttributes; ++Slot)
		{
			Selector->MaterialOverrideAttributes.Add(DreamCity::PieceAttributes::MaterialAttribute(Slot));
		}
		Spawner->SetInstancePackerType(UPCGInstanceDataPackerByAttribute::StaticClass());
		UPCGInstanceDataPackerByAttribute* Packer = CastChecked<UPCGInstanceDataPackerByAttribute>(Spawner->InstanceDataPackerParameters);
		Packer->AttributeSelectors.AddDefaulted_GetRef().SetAttributeName(DreamCity::PieceAttributes::Tint);
		Packer->AttributeSelectors.AddDefaulted_GetRef().SetAttributeName(DreamCity::PieceAttributes::Grime);
		Packer->AttributeSelectors.AddDefaulted_GetRef().SetAttributeName(DreamCity::PieceAttributes::Rise);
		Packer->AttributeSelectors.AddDefaulted_GetRef().SetAttributeName(DreamCity::PieceAttributes::Light);

		Graph->AddEdge(CityNode, City->Name, LotsNode, TEXT("City"));
		Graph->AddEdge(CityNode, City->Name, ExpandNode, TEXT("City"));
		Graph->AddEdge(CityNode, City->Name, StreetsNode, TEXT("City"));
		Graph->AddEdge(LotsNode, UDreamCityCityLotsSettings::LotsPin, ExpandNode, UDreamCityExpandBuildingSettings::LotsPin);
		Graph->AddEdge(ExpandNode, UDreamCityExpandBuildingSettings::PiecesPin, SpawnerNode, PCGPinConstants::DefaultInputLabel);
		Graph->AddEdge(StreetsNode, UDreamCityStreetPiecesSettings::PiecesPin, SpawnerNode, PCGPinConstants::DefaultInputLabel);

#if WITH_EDITOR
		// Left to right, as one reads it.
		CityNode->SetNodePosition(-600, 0);
		LotsNode->SetNodePosition(-300, -120);
		ExpandNode->SetNodePosition(0, 0);
		StreetsNode->SetNodePosition(-300, 160);
		SpawnerNode->SetNodePosition(300, 0);
#endif
		return Graph;
	}
}

UDreamCityGraphsCommandlet::UDreamCityGraphsCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityGraphsCommandlet::Main(const FString& Params)
{
	using namespace DreamCityGraphsCommandletPrivate;
	UPackage* Package = PackageFor(BuildingsGraph);
	UPCGGraph* Graph = MakeBuildingsGraph(*Package);
	Package->MarkPackageDirty();
	FSavePackageArgs Args;
	Args.TopLevelFlags = RF_Public | RF_Standalone;
	Args.SaveFlags = SAVE_NoError;
	const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
	const bool bSaved = UPackage::SavePackage(Package, Graph, *Filename, Args);
	UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
	return bSaved ? 0 : 1;
}
