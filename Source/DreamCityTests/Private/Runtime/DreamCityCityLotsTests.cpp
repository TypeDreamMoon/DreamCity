// Copyright DreamMoon. All Rights Reserved.

// A city grown in a PCG graph, cell by cell: the City Lots node gives the lots in the bounds a graph runs in -- every
// lot in exactly one cell of a grid -- Expand Building grows them as the bake did, and the library's graph wires the
// two, and the street pieces of City Street Pieces, to a spawner that draws each piece with its mesh and materials.

#include "Data/PCGBasePointData.h"
#include "Data/PCGPolygon2DData.h"
#include "DreamCityCityLots.h"
#include "DreamCityExpandBuilding.h"
#include "DreamCityStreetPieces.h"
#include "Elements/PCGStaticMeshSpawner.h"
#include "Elements/PCGUserParameterGet.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityPCGElementRunner.h"
#include "InstanceDataPackers/PCGInstanceDataPackerByAttribute.h"
#include "MeshSelectors/PCGMeshSelectorByAttribute.h"
#include "Misc/AutomationTest.h"
#include "PCGEdge.h"
#include "PCGGraph.h"
#include "PCGNode.h"
#include "PCGPin.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityLotsTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLotsInBoundsTest, "DreamCity.Runtime.Lots.EachLotIsInOneCellOfAGrid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLotsInBoundsTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& Data = *Town.Data;
	const TArray<int32> Everywhere = DreamCity::LotsInBounds(Data, FBox(ForceInit));
	const int32 Kept = Data.Lots.FilterByPredicate([&Data](const FDreamCityLot& Lot) { return !Data.IsDetached(Lot.Id); }).Num();
	TestTrue(TEXT("the town has a lot let go of, to leave out"), Kept < Data.Lots.Num());
	TestEqual(TEXT("without bounds, every lot not let go of"), Everywhere.Num(), Kept);

	// 50 m cells over the town and round it: every lot in one of them, none in two.
	TMap<int32, int32> Cells;
	const double Cell = 5000.0;
	for (int32 X = -2; X < 6; ++X)
	{
		for (int32 Y = -2; Y < 5; ++Y)
		{
			const FBox Bounds(FVector(X * Cell, Y * Cell, -1.0e5), FVector((X + 1) * Cell, (Y + 1) * Cell, 1.0e5));
			for (const int32 Index : DreamCity::LotsInBounds(Data, Bounds))
			{
				++Cells.FindOrAdd(Index);
			}
		}
	}
	TestEqual(TEXT("every lot in a cell"), Cells.Num(), Kept);
	int32 Twice = 0;
	for (const TPair<int32, int32>& Each : Cells)
	{
		Twice += Each.Value > 1 ? 1 : 0;
	}
	TestEqual(TEXT("none in two"), Twice, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCityLotsNodeTest, "DreamCity.Runtime.Lots.TheCityLotsNodeFeedsExpandBuilding",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCityLotsNodeTest::RunTest(const FString& Parameters)
{
	FBakedTown Town;
	if (!Town.Make(*this))
	{
		return false;
	}
	const UDreamCityData& Data = *Town.Data;
	const TStrongObjectPtr<UDreamCityCityLotsSettings> Lots(NewObject<UDreamCityCityLotsSettings>());
	Lots->City = Town.Data.Get();
	Lots->bInBounds = false;
	const FPCGElementRun LotsRun = RunPCGElement(Lots.Get(), FPCGDataCollection());
	if (!TestTrue(TEXT("City Lots ran"), LotsRun.bCompleted))
	{
		return false;
	}
	const TArray<FPCGTaggedData> Polygons = LotsRun.Output.GetInputsByPin(UDreamCityCityLotsSettings::LotsPin);
	TestEqual(TEXT("a polygon per lot not let go of"), Polygons.Num(), DreamCity::LotsInBounds(Data, FBox(ForceInit)).Num());
	TestTrue(TEXT("each a Polygon2D"), !Polygons.ContainsByPredicate([](const FPCGTaggedData& Each) { return !Cast<UPCGPolygon2DData>(Each.Data); }));

	// What it gives, Expand Building grows into every piece the bake made, the lots let go of left out.
	FPCGDataCollection Inputs;
	for (const FPCGTaggedData& Each : Polygons)
	{
		AddInput(Inputs, UDreamCityExpandBuildingSettings::LotsPin, Each.Data);
	}
	const TStrongObjectPtr<UDreamCityExpandBuildingSettings> Expand(NewObject<UDreamCityExpandBuildingSettings>());
	Expand->City = Town.Data.Get();
	const FPCGElementRun ExpandRun = RunPCGElement(Expand.Get(), Inputs);
	int32 Points = 0;
	bool bMaterials = true;
	for (const UPCGBasePointData* Pieces : ExpandRun.PointsOn(UDreamCityExpandBuildingSettings::PiecesPin))
	{
		Points += Pieces->GetNumPoints();
		for (int32 Slot = 0; Slot < DreamCity::PieceAttributes::MinimumMaterialAttributes; ++Slot)
		{
			bMaterials &= Pieces->ConstMetadata()->HasAttribute(DreamCity::PieceAttributes::MaterialAttribute(Slot));
		}
		bMaterials &= Pieces->ConstMetadata()->HasAttribute(DreamCity::PieceAttributes::Tint);
	}
	TestEqual(TEXT("every piece the bake made"), Points, Data.InstanceCount());
	TestTrue(TEXT("each point data with the material and tint attributes a spawner is set to"), bMaterials);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBuildingsGraphTest, "DreamCity.Runtime.Lots.TheLibrarysGraphGrowsACityAndDrawsIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBuildingsGraphTest::RunTest(const FString& Parameters)
{
	const UPCGGraph* Graph = LoadObject<UPCGGraph>(nullptr, TEXT("/DreamCity/PCG/PCG_DreamCityBuildings.PCG_DreamCityBuildings"));
	if (!TestNotNull(TEXT("the graph is in the plugin's content"), Graph))
	{
		return false;
	}
	const FPropertyBagPropertyDesc* City = Graph->GetUserParametersStruct() ? Graph->GetUserParametersStruct()->FindPropertyDescByName(TEXT("City")) : nullptr;
	TestTrue(TEXT("its parameter City names a city's asset"), City && City->ValueType == EPropertyBagPropertyType::SoftObject
		&& City->ValueTypeObject == UDreamCityData::StaticClass());

	const auto Find = [Graph](const UClass* Class)
	{
		for (const UPCGNode* Node : Graph->GetNodes())
		{
			if (Node && Node->GetSettings() && Node->GetSettings()->IsA(Class))
			{
				return Node;
			}
		}
		return static_cast<const UPCGNode*>(nullptr);
	};
	const UPCGNode* CityNode = Find(UPCGUserParameterGetSettings::StaticClass());
	const UPCGNode* LotsNode = Find(UDreamCityCityLotsSettings::StaticClass());
	const UPCGNode* ExpandNode = Find(UDreamCityExpandBuildingSettings::StaticClass());
	const UPCGNode* StreetsNode = Find(UDreamCityStreetPiecesSettings::StaticClass());
	const UPCGNode* SpawnerNode = Find(UPCGStaticMeshSpawnerSettings::StaticClass());
	if (!TestTrue(TEXT("City, City Lots, Expand Building, City Street Pieces and a spawner"), CityNode && LotsNode && ExpandNode && StreetsNode && SpawnerNode))
	{
		return false;
	}
	const auto Linked = [](const UPCGNode* From, const UPCGNode* To, const FName ToPin)
	{
		const UPCGPin* Pin = To->GetInputPin(ToPin);
		return Pin && Pin->Edges.ContainsByPredicate([From](const UPCGEdge* Edge) { return Edge && Edge->InputPin && Edge->InputPin->Node == From; });
	};
	TestTrue(TEXT("City feeds the lots, the growing and the street pieces"), Linked(CityNode, LotsNode, TEXT("City")) && Linked(CityNode, ExpandNode, TEXT("City"))
		&& Linked(CityNode, StreetsNode, TEXT("City")));
	TestTrue(TEXT("the lots are grown"), Linked(LotsNode, ExpandNode, UDreamCityExpandBuildingSettings::LotsPin));
	TestTrue(TEXT("and drawn"), Linked(ExpandNode, SpawnerNode, PCGPinConstants::DefaultInputLabel));
	TestTrue(TEXT("by the same spawner as the street pieces"), Linked(StreetsNode, SpawnerNode, PCGPinConstants::DefaultInputLabel));

	const UPCGStaticMeshSpawnerSettings* Spawner = Cast<UPCGStaticMeshSpawnerSettings>(SpawnerNode->GetSettings());
	const UPCGMeshSelectorByAttribute* Selector = Spawner ? Cast<UPCGMeshSelectorByAttribute>(Spawner->MeshSelectorParameters) : nullptr;
	TArray<FName> Materials;
	for (int32 Slot = 0; Slot < DreamCity::PieceAttributes::MinimumMaterialAttributes; ++Slot)
	{
		Materials.Add(DreamCity::PieceAttributes::MaterialAttribute(Slot));
	}
	TestTrue(TEXT("each piece drawn with the mesh and the materials it names"), Selector && Selector->AttributeName == DreamCity::PieceAttributes::Mesh
		&& Selector->bUseAttributeMaterialOverrides && Selector->MaterialOverrideAttributes == Materials);
	const UPCGInstanceDataPackerByAttribute* Packer = Spawner ? Cast<UPCGInstanceDataPackerByAttribute>(Spawner->InstanceDataPackerParameters) : nullptr;
	// The instance's custom data 0 to 2, 3 and 4, and 5 to 7, as M_Surface reads them.
	TestTrue(TEXT("and its tint, its grime and how high it stands and a window's light handed to the material"), Packer && Packer->AttributeSelectors.Num() == 4
		&& Packer->AttributeSelectors[0].GetAttributeName() == DreamCity::PieceAttributes::Tint
		&& Packer->AttributeSelectors[1].GetAttributeName() == DreamCity::PieceAttributes::Grime
		&& Packer->AttributeSelectors[2].GetAttributeName() == DreamCity::PieceAttributes::Rise
		&& Packer->AttributeSelectors[3].GetAttributeName() == DreamCity::PieceAttributes::Light);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
