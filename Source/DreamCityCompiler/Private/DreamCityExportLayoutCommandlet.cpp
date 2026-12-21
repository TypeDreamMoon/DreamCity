// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityExportLayoutCommandlet.h"

#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonWriter.h"

namespace DreamCity::Project
{
	bool ExportLayoutJson(const UDreamCityData& City, FString& OutJson)
	{
		OutJson.Reset();
		const FDreamCityNetwork& Network = City.Network;
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			if (!Network.ParentEdges.IsValidIndex(Edge.ParentIndex) || !Network.Nodes.IsValidIndex(Edge.StartNode)
				|| !Network.Nodes.IsValidIndex(Edge.EndNode))
			{
				return false;
			}
		}
		for (const FDreamCityStation& Station : City.Transit.Stations)
		{
			if (!City.Transit.Lines.IsValidIndex(Station.Line) || City.Transit.Lines[Station.Line].Points.Num() < 2)
			{
				return false;
			}
		}

		// Stream the arrays directly. Preserve the bake's ordering and keep identities as strings even on 64-bit readers.
		const auto Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&OutJson);
		const auto Point = [&Writer](const FVector& P)
		{
			Writer->WriteArrayStart();
			Writer->WriteValue(P.X);
			Writer->WriteValue(P.Y);
			Writer->WriteValue(P.Z);
			Writer->WriteArrayEnd();
		};

		Writer->WriteObjectStart();
		Writer->WriteValue(TEXT("schema"), 1);
		Writer->WriteValue(TEXT("units"), FString(TEXT("cm")));
		Writer->WriteArrayStart(TEXT("lots"));
		for (const FDreamCityLot& Lot : City.Lots)
		{
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("id"), Lot.Id.ToString());
			Writer->WriteValue(TEXT("district"), City.DistrictName(Lot.District).ToString());
			Writer->WriteValue(TEXT("region"), Lot.Region.ToString());
			Writer->WriteValue(TEXT("baseZ"), Lot.BaseZ);
			if (const double* Height = Lot.Values.Find(DreamCity::LotValues::Height))
			{
				Writer->WriteValue(TEXT("height"), *Height);
			}
			Writer->WriteArrayStart(TEXT("polygon"));
			for (const FVector2D& P : Lot.Polygon)
			{
				Writer->WriteArrayStart();
				Writer->WriteValue(P.X);
				Writer->WriteValue(P.Y);
				Writer->WriteArrayEnd();
			}
			Writer->WriteArrayEnd();
			Writer->WriteObjectEnd();
		}
		Writer->WriteArrayEnd();

		Writer->WriteArrayStart(TEXT("roads"));
		for (const FDreamCitySubEdge& Edge : Network.SubEdges)
		{
			const FDreamCityParentEdge& Parent = Network.ParentEdges[Edge.ParentIndex];
			if (Parent.Kind != EDreamCityRoadKind::Road)
			{
				continue;
			}
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("id"), Edge.Id.ToString());
			Writer->WriteValue(TEXT("parent"), Parent.Id.ToString());
			Writer->WriteValue(TEXT("from"), Network.Nodes[Edge.StartNode].Id.ToString());
			Writer->WriteValue(TEXT("to"), Network.Nodes[Edge.EndNode].Id.ToString());
			Writer->WriteValue(TEXT("class"), Edge.Class.ToString());
			Writer->WriteValue(TEXT("layer"), Edge.Layer);
			Writer->WriteValue(TEXT("width"), Edge.Width);
			Writer->WriteValue(TEXT("sidewalk"), Edge.Sidewalk);
			Writer->WriteValue(TEXT("region"), City.RoadRegions.FindRef(Edge.Id).ToString());
			Writer->WriteArrayStart(TEXT("points"));
			for (const FVector& P : Edge.Points)
			{
				Point(P);
			}
			Writer->WriteArrayEnd();
			Writer->WriteObjectEnd();
		}
		Writer->WriteArrayEnd();

		Writer->WriteArrayStart(TEXT("anchors"));
		for (const FDreamCityAnchor& Anchor : City.Anchors)
		{
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("name"), Anchor.Id.ToString());
			Writer->WriteValue(TEXT("lot"), Anchor.Lot.ToString());
			Writer->WriteValue(TEXT("yawDegrees"), Anchor.World.Rotator().Yaw);
			Writer->WriteIdentifierPrefix(TEXT("position"));
			Point(Anchor.World.GetLocation());
			Writer->WriteObjectEnd();
		}
		Writer->WriteArrayEnd();

		Writer->WriteArrayStart(TEXT("lines"));
		for (const FDreamCityRail& Line : City.Transit.Lines)
		{
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("id"), Line.Id.ToString());
			Writer->WriteValue(TEXT("name"), Line.Name.ToString());
			Writer->WriteValue(TEXT("loop"), Line.bLoop);
			Writer->WriteValue(TEXT("tracks"), Line.Tracks);
			Writer->WriteValue(TEXT("spacing"), Line.Spacing);
			Writer->WriteArrayStart(TEXT("points"));
			for (const FVector& P : Line.Points)
			{
				Point(P);
			}
			Writer->WriteArrayEnd();
			Writer->WriteObjectEnd();
		}
		Writer->WriteArrayEnd();

		Writer->WriteArrayStart(TEXT("stations"));
		for (const FDreamCityStation& Station : City.Transit.Stations)
		{
			const FDreamCityRail& Line = City.Transit.Lines[Station.Line];
			Writer->WriteObjectStart();
			Writer->WriteValue(TEXT("id"), Station.Id.ToString());
			Writer->WriteValue(TEXT("line"), Line.Id.ToString());
			Writer->WriteValue(TEXT("name"), Station.Name.ToString());
			Writer->WriteValue(TEXT("along"), Station.Along);
			Writer->WriteIdentifierPrefix(TEXT("position"));
			Point(DreamCity::Transit::PointAt(Line, Station.Along));
			Writer->WriteObjectEnd();
		}
		Writer->WriteArrayEnd();
		Writer->WriteObjectEnd();
		return Writer->Close();
	}
}

UDreamCityExportLayoutCommandlet::UDreamCityExportLayoutCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityExportLayoutCommandlet::Main(const FString& Params)
{
	FString Asset, Out;
	if (!FParse::Value(*Params, TEXT("Asset="), Asset) || !FParse::Value(*Params, TEXT("Out="), Out)
		|| !FPaths::GetExtension(Out).Equals(TEXT("json"), ESearchCase::IgnoreCase))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityExportLayout -Asset=/Game/.../City -Out=<new file.json>"));
		return 1;
	}
	if (FPaths::FileExists(Out))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Output already exists: %s"), *Out);
		return 1;
	}
	const FString Object = Asset.Contains(TEXT(".")) ? Asset : Asset + TEXT(".") + FPackageName::GetShortName(Asset);
	const UDreamCityData* Data = LoadObject<UDreamCityData>(nullptr, *Object);
	FString Json;
	if (!Data || !DreamCity::Project::ExportLayoutJson(*Data, Json))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Cannot read layout for %s. Check the city asset and its network and station indices."), *Asset);
		return 1;
	}
	if (!FFileHelper::SaveStringToFile(Json, *Out, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_NoReplaceExisting))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Cannot write %s. Choose a new, writable JSON file."), *Out);
		return 1;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Exported %d lots, %d anchors and %d stations to %s"), Data->Lots.Num(), Data->Anchors.Num(), Data->Transit.Stations.Num(), *Out);
	return 0;
}
