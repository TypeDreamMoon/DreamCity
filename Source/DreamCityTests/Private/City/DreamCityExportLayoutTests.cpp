// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityExportLayoutCommandlet.h"

#include "DreamCityData.h"
#include "Dom/JsonObject.h"
#include "Misc/AutomationTest.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityExportLayoutTest, "DreamCity.ExportLayout.ParcelsRoadsAnchorsAndStationsKeepTheirWorldCoordinates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityExportLayoutTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage()));
	FDreamCityLot& Lot = Data->Lots.AddDefaulted_GetRef();
	Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, 0xfedcba9876543210ULL);
	Lot.Region = TEXT("Harbour");
	Lot.Polygon = {{-150.25, 0}, {300, 0}, {0, 420}};
	Lot.BaseZ = -50;
	Lot.Values.Add(DreamCity::LotValues::Height, 950);
	FDreamCityAnchor& Anchor = Data->Anchors.AddDefaulted_GetRef();
	Anchor.Id = TEXT("Pier");
	Anchor.Lot = Lot.Id;
	Anchor.World = FTransform(FRotator(0, 45, 0), FVector(-75, 25, 180));

	FDreamCityNetwork& Net = Data->Network;
	Net.Nodes.SetNum(2);
	Net.Nodes[0].Id = FDreamCityId(EDreamCityIdKind::Node, 10);
	Net.Nodes[1].Id = FDreamCityId(EDreamCityIdKind::Node, 20);
	Net.ParentEdges.SetNum(2);
	Net.ParentEdges[0].Id = FDreamCityId(EDreamCityIdKind::Edge, 30);
	Net.ParentEdges[1].Kind = EDreamCityRoadKind::Water;
	Net.SubEdges.SetNum(2);
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FDreamCitySubEdge& Edge = Net.SubEdges[Index];
		Edge.Id = FDreamCityId(EDreamCityIdKind::Edge, 40 + Index);
		Edge.ParentIndex = Index;
		Edge.StartNode = 1;
		Edge.EndNode = 0;
		Edge.Points = {{500, 0, -30}, {100, 0, 0}};
	}
	FDreamCityRail& Line = Data->Transit.Lines.AddDefaulted_GetRef();
	Line.Id = FDreamCityId(EDreamCityIdKind::Rail, 50);
	Line.Points = {{100, 200, 700}, {1100, 200, 700}};
	FDreamCityStation& Stop = Data->Transit.Stations.AddDefaulted_GetRef();
	Stop.Id = FDreamCityId(EDreamCityIdKind::Station, 60);
	Stop.Line = 0;
	Stop.Along = 400;

	FString Json, Again;
	TSharedPtr<FJsonObject> Root;
	if (!TestTrue(TEXT("exports"), DreamCity::Project::ExportLayoutJson(*Data, Json))
		|| !TestTrue(TEXT("reads"), FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root)))
	{
		return false;
	}
	TestTrue(TEXT("same saved order"), DreamCity::Project::ExportLayoutJson(*Data, Again) && Again == Json);
	TestEqual(TEXT("schema"), Root->GetIntegerField(TEXT("schema")), 1);
	TestEqual(TEXT("centimetres"), Root->GetStringField(TEXT("units")), FString(TEXT("cm")));
	for (const TCHAR* Key : { TEXT("lots"), TEXT("anchors"), TEXT("roads"), TEXT("lines"), TEXT("stations") })
	{
		if (!TestEqual(Key, Root->GetArrayField(Key).Num(), 1)) { return false; }
	}
	const auto Parcel = Root->GetArrayField(TEXT("lots"))[0]->AsObject();
	TestEqual(TEXT("full lot id"), Parcel->GetStringField(TEXT("id")), Lot.Id.ToString());
	TestEqual(TEXT("height"), Parcel->GetNumberField(TEXT("height")), 950.0);
	TestEqual(TEXT("first corner"), Parcel->GetArrayField(TEXT("polygon"))[0]->AsArray()[0]->AsNumber(), -150.25);
	const auto Road = Root->GetArrayField(TEXT("roads"))[0]->AsObject();
	TestEqual(TEXT("starts at node one"), Road->GetStringField(TEXT("from")), Net.Nodes[1].Id.ToString());
	TestEqual(TEXT("own height"), Road->GetArrayField(TEXT("points"))[0]->AsArray()[2]->AsNumber(), -30.0);
	const auto Place = Root->GetArrayField(TEXT("anchors"))[0]->AsObject();
	TestEqual(TEXT("bound lot"), Place->GetStringField(TEXT("lot")), Lot.Id.ToString());
	TestEqual(TEXT("world height"), Place->GetArrayField(TEXT("position"))[2]->AsNumber(), 180.0);
	const auto Station = Root->GetArrayField(TEXT("stations"))[0]->AsObject();
	TestEqual(TEXT("line id"), Station->GetStringField(TEXT("line")), Line.Id.ToString());
	TestEqual(TEXT("station along its line"), Station->GetArrayField(TEXT("position"))[0]->AsNumber(), 500.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityExportLayoutIndexTest, "DreamCity.ExportLayout.InvalidReferencesLeaveNoPartialReport",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityExportLayoutIndexTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage()));
	FString Json;
	TestTrue(TEXT("empty layout is valid"), DreamCity::Project::ExportLayoutJson(*Data, Json));
	Data->Network.SubEdges.AddDefaulted();
	TestFalse(TEXT("missing parent"), DreamCity::Project::ExportLayoutJson(*Data, Json));
	TestTrue(TEXT("no stale result"), Json.IsEmpty());
	Data->Network.SubEdges.Reset();
	Data->Transit.Stations.AddDefaulted();
	TestFalse(TEXT("missing line"), DreamCity::Project::ExportLayoutJson(*Data, Json));
	Data->Transit.Stations[0].Line = Data->Transit.Lines.AddDefaulted();
	TestFalse(TEXT("empty line"), DreamCity::Project::ExportLayoutJson(*Data, Json));
	return true;
}

#endif
