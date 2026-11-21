// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLotData.h"

#include "DreamCityPCGAttributes.h"
#include "PCGContext.h"
#include "Data/PCGPolygon2DData.h"
#include "Metadata/PCGMetadata.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "Metadata/PCGMetadataDomain.h"

namespace DreamCity
{
	UPCGPolygon2DData* LotToPolygon(const FDreamCityLot& Lot, FPCGContext* Context)
	{
		using namespace DreamCityPCGAttributes;
		using namespace DreamCity::LotAttributes;

		UPCGPolygon2DData* Data = FPCGContext::NewObject_AnyThread<UPCGPolygon2DData>(Context);
		UE::Geometry::FPolygon2d Outer;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Outer.AppendVertex(Point);
		}
		Data->SetPolygon(UE::Geometry::FGeneralPolygon2d(Outer));
		Data->SetTransform(FTransform(FVector(0.0, 0.0, Lot.BaseZ)));

		UPCGMetadata* Metadata = Data->MutableMetadata();
		FPCGMetadataDomain& Lots = *Metadata->GetMetadataDomain(PCGMetadataDomainID::Data);
		SetData<int64>(Lots, LotId, Bits(Lot.Id));
		SetData<int64>(Lots, FaceId, Bits(Lot.Face));
		SetData<int64>(Lots, LotAttributes::DistrictId, Bits(Lot.District));
		SetData<int64>(Lots, FrontageEdgeId, Bits(Lot.FrontageEdge));
		SetData<int32>(Lots, Ordinal, Lot.Ordinal);
		SetData<bool>(Lots, Inner, Lot.bInner);
		SetData<bool>(Lots, PositionAnchored, Lot.bPositionAnchored);
		SetData<int64>(Lots, Seed, static_cast<int64>(Lot.Seed));
		SetData<int64>(Lots, BuildingId, Bits(Lot.Building));
		SetData<FName>(Lots, LotAttributes::Grammar, Lot.Grammar);
		SetData<int32>(Lots, LotAttributes::Address, Lot.Address);

		// In name order, so the same lot always makes the same attribute list.
		TArray<TPair<FName, double>> Values;
		for (const TPair<FName, double>& Value : Lot.Values)
		{
			Values.Add(Value);
		}
		Values.Sort([](const TPair<FName, double>& A, const TPair<FName, double>& B) { return A.Key.LexicalLess(B.Key); });
		for (const TPair<FName, double>& Value : Values)
		{
			SetData<double>(Lots, FName(*(FString(ValuePrefix) + Value.Key.ToString())), Value.Value);
		}

		FPCGMetadataDomain& Vertices = *Metadata->GetMetadataDomain(PCGMetadataDomainID::Elements);
		Data->AllocateMetadataEntries();
		const TArrayView<PCGMetadataEntryKey> Keys = Data->GetMutableVerticesEntryKeys();
		for (PCGMetadataEntryKey& Key : Keys)
		{
			Key = Vertices.AddEntry();
		}
		FPCGMetadataAttribute<FName>* Categories = Vertices.CreateAttribute<FName>(EdgeCategory, NAME_None, false, false);
		FPCGMetadataAttribute<int64>* Neighbors = Vertices.CreateAttribute<int64>(NeighborId, 0, false, false);
		FPCGMetadataAttribute<int64>* Parties = Vertices.CreateAttribute<int64>(PartyId, 0, false, false);
		FPCGMetadataAttribute<int64>* PartySeeds = Vertices.CreateAttribute<int64>(PartySeed, 0, false, false);
		FPCGMetadataAttribute<bool>* Owners = Vertices.CreateAttribute<bool>(OwnsParty, false, false, false);
		FPCGMetadataAttribute<double>* Bottoms = Vertices.CreateAttribute<double>(PartyBottom, 0.0, false, false);
		FPCGMetadataAttribute<double>* Tops = Vertices.CreateAttribute<double>(PartyTop, 0.0, false, false);
		FPCGMetadataAttribute<FString>* Tags = Vertices.CreateAttribute<FString>(EdgeTags, FString(), false, false);
		const UEnum* CategoryEnum = StaticEnum<EDreamCityEdgeCategory>();
		for (int32 Vertex = 0; Vertex < Keys.Num(); ++Vertex)
		{
			const FDreamCityLotEdge Edge = Lot.Edges.IsValidIndex(Vertex) ? Lot.Edges[Vertex] : FDreamCityLotEdge();
			const PCGMetadataEntryKey Key = Keys[Vertex];
			Categories->SetValue(Key, FName(*CategoryEnum->GetNameStringByValue(static_cast<int64>(Edge.Category))));
			Neighbors->SetValue(Key, Bits(Edge.Neighbor));
			Parties->SetValue(Key, Bits(Edge.Party));
			PartySeeds->SetValue(Key, static_cast<int64>(Edge.PartySeed));
			Owners->SetValue(Key, Edge.bOwnsParty);
			Bottoms->SetValue(Key, Edge.PartyBottom);
			Tops->SetValue(Key, Edge.PartyTop);
			Tags->SetValue(Key, FString::JoinBy(Edge.Tags, TEXT(","), [](const FName Tag) { return Tag.ToString(); }));
		}
		return Data;
	}

	bool PolygonToLot(const UPCGPolygon2DData& Data, FDreamCityLot& OutLot, FString* OutError)
	{
		using namespace DreamCityPCGAttributes;
		using namespace DreamCity::LotAttributes;

		const auto Fail = [OutError](const TCHAR* Reason)
		{
			if (OutError)
			{
				*OutError = Reason;
			}
			return false;
		};

		const UE::Geometry::FGeneralPolygon2d& Polygon = Data.GetPolygon();
		if (!Polygon.GetHoles().IsEmpty())
		{
			return Fail(TEXT("The polygon has holes; a lot has none."));
		}
		const TArray<FVector2D>& Outer = Polygon.GetOuter().GetVertices();
		if (Outer.Num() < 3)
		{
			return Fail(TEXT("The polygon has fewer than three vertices."));
		}
		const UPCGMetadata* Metadata = Data.ConstMetadata();
		const FPCGMetadataDomain* Lots = Metadata ? Metadata->GetConstMetadataDomain(PCGMetadataDomainID::Data) : nullptr;
		if (!Lots || GetData<int64>(*Lots, LotId) == 0)
		{
			return Fail(TEXT("The polygon carries no lot identity."));
		}

		FDreamCityLot Lot;
		Lot.Id = FromBits(GetData<int64>(*Lots, LotId), EDreamCityIdKind::Lot);
		Lot.Face = FromBits(GetData<int64>(*Lots, FaceId), EDreamCityIdKind::Face);
		Lot.District = FromBits(GetData<int64>(*Lots, LotAttributes::DistrictId), EDreamCityIdKind::District);
		Lot.FrontageEdge = FromBits(GetData<int64>(*Lots, FrontageEdgeId), EDreamCityIdKind::Edge);
		Lot.Ordinal = GetData<int32>(*Lots, Ordinal);
		Lot.bInner = GetData<bool>(*Lots, Inner);
		Lot.bPositionAnchored = GetData<bool>(*Lots, PositionAnchored);
		Lot.Seed = static_cast<uint64>(GetData<int64>(*Lots, Seed));
		Lot.Building = FromBits(GetData<int64>(*Lots, BuildingId), EDreamCityIdKind::Lot);
		Lot.Grammar = GetData<FName>(*Lots, LotAttributes::Grammar);
		Lot.Address = GetData<int32>(*Lots, LotAttributes::Address, INDEX_NONE);

		TArray<FName> Names;
		TArray<EPCGMetadataTypes> Types;
		Lots->GetAttributes(Names, Types);
		for (int32 Index = 0; Index < Names.Num(); ++Index)
		{
			const FString Name = Names[Index].ToString();
			if (Types[Index] == EPCGMetadataTypes::Double && Name.StartsWith(ValuePrefix, ESearchCase::CaseSensitive))
			{
				Lot.Values.Add(FName(*Name.RightChop(FCString::Strlen(ValuePrefix))), GetData<double>(*Lots, Names[Index]));
			}
		}

		// The footprint in the world, wherever a PCG node may have moved the polygon to.
		const FTransform& Transform = Data.GetTransform();
		Lot.BaseZ = Transform.GetLocation().Z;
		for (const FVector2D& Point : Outer)
		{
			Lot.Polygon.Add(FVector2D(Transform.TransformPosition(FVector(Point, 0.0))));
		}

		const FPCGMetadataDomain* Vertices = Metadata->GetConstMetadataDomain(PCGMetadataDomainID::Elements);
		const TConstArrayView<PCGMetadataEntryKey> Keys = Data.GetConstVerticesEntryKeys();
		const FPCGMetadataAttribute<FName>* Categories = Vertices ? Vertices->GetConstTypedAttribute<FName>(EdgeCategory) : nullptr;
		const FPCGMetadataAttribute<int64>* Neighbors = Vertices ? Vertices->GetConstTypedAttribute<int64>(NeighborId) : nullptr;
		const FPCGMetadataAttribute<int64>* Parties = Vertices ? Vertices->GetConstTypedAttribute<int64>(PartyId) : nullptr;
		const FPCGMetadataAttribute<int64>* PartySeeds = Vertices ? Vertices->GetConstTypedAttribute<int64>(PartySeed) : nullptr;
		const FPCGMetadataAttribute<bool>* Owners = Vertices ? Vertices->GetConstTypedAttribute<bool>(OwnsParty) : nullptr;
		const FPCGMetadataAttribute<double>* Bottoms = Vertices ? Vertices->GetConstTypedAttribute<double>(PartyBottom) : nullptr;
		const FPCGMetadataAttribute<double>* Tops = Vertices ? Vertices->GetConstTypedAttribute<double>(PartyTop) : nullptr;
		const FPCGMetadataAttribute<FString>* Tags = Vertices ? Vertices->GetConstTypedAttribute<FString>(EdgeTags) : nullptr;
		const UEnum* CategoryEnum = StaticEnum<EDreamCityEdgeCategory>();
		for (int32 Vertex = 0; Vertex < Outer.Num(); ++Vertex)
		{
			FDreamCityLotEdge& Edge = Lot.Edges.AddDefaulted_GetRef();
			const int64 Category = CategoryEnum->GetValueByNameString(GetItem<FName>(Categories, Keys, Vertex).ToString());
			Edge.Category = Category == INDEX_NONE ? EDreamCityEdgeCategory::Side : static_cast<EDreamCityEdgeCategory>(Category);
			Edge.Neighbor = FromBits(GetItem<int64>(Neighbors, Keys, Vertex), Edge.Category == EDreamCityEdgeCategory::Front ? EDreamCityIdKind::Edge : EDreamCityIdKind::Lot);
			Edge.Party = FromBits(GetItem<int64>(Parties, Keys, Vertex), EDreamCityIdKind::Party);
			Edge.PartySeed = static_cast<uint64>(GetItem<int64>(PartySeeds, Keys, Vertex));
			Edge.bOwnsParty = GetItem<bool>(Owners, Keys, Vertex);
			Edge.PartyBottom = GetItem<double>(Bottoms, Keys, Vertex);
			Edge.PartyTop = GetItem<double>(Tops, Keys, Vertex);
			TArray<FString> TagNames;
			GetItem<FString>(Tags, Keys, Vertex).ParseIntoArray(TagNames, TEXT(","), /*InCullEmpty=*/true);
			for (const FString& Tag : TagNames)
			{
				Edge.Tags.Add(FName(*Tag));
			}
		}

		OutLot = MoveTemp(Lot);
		return true;
	}
}
