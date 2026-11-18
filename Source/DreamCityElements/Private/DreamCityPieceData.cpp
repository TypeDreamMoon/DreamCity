// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPieceData.h"

#include "Data/PCGBasePointData.h"
#include "DreamCityData.h"
#include "DreamCityExpandBuilding.h"
#include "DreamCityPCGAttributes.h"
#include "Metadata/PCGMetadata.h"

namespace DreamCity
{
	void WritePieces(UPCGBasePointData& Points, const int32 Count, const TFunctionRef<FDreamCityPieceView(int32)> ViewOf)
	{
		using namespace DreamCityPCGAttributes;
		using namespace DreamCity::PieceAttributes;
		Points.SetNumPoints(Count);
		TPCGValueRange<FTransform> Transforms = Points.GetTransformValueRange();
		TPCGValueRange<int64> Entries = Points.GetMetadataEntryValueRange();
		UPCGMetadata* Metadata = Points.MutableMetadata();
		FPCGMetadataDomain& Domain = *Metadata->GetMetadataDomain(PCGMetadataDomainID::Elements);
		FPCGMetadataAttribute<FSoftObjectPath>* Meshes = Domain.CreateAttribute<FSoftObjectPath>(Mesh, FSoftObjectPath(), false, false);
		FPCGMetadataAttribute<int64>* Instances = Domain.CreateAttribute<int64>(InstanceId, 0, false, false);
		FPCGMetadataAttribute<int64>* Lots = Domain.CreateAttribute<int64>(LotId, 0, false, false);
		FPCGMetadataAttribute<FVector>* Tints = Domain.CreateAttribute<FVector>(Tint, FVector::OneVector, false, false);
		FPCGMetadataAttribute<float>* Grimes = Domain.CreateAttribute<float>(Grime, 0.0f, false, false);
		FPCGMetadataAttribute<float>* Rises = Domain.CreateAttribute<float>(Rise, 0.0f, false, false);
		FPCGMetadataAttribute<FVector>* Lights = Domain.CreateAttribute<FVector>(Light, FVector::ZeroVector, false, false);
		FPCGMetadataAttribute<int32>* Showns = Domain.CreateAttribute<int32>(Shown, 0, false, false);
		TArray<FPCGMetadataAttribute<FSoftObjectPath>*> Materials;
		int32 Slots = MinimumMaterialAttributes;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Slots = FMath::Max(Slots, ViewOf(Index).Materials.Num());
		}
		while (Materials.Num() < Slots)
		{
			Materials.Add(Domain.CreateAttribute<FSoftObjectPath>(MaterialAttribute(Materials.Num()), FSoftObjectPath(), false, false));
		}
		TMap<FString, FSoftObjectPath> PathOf;
		const auto Find = [&PathOf](const FString& Object) -> const FSoftObjectPath&
		{
			const FSoftObjectPath* Path = PathOf.Find(Object);
			return Path ? *Path : PathOf.Add(Object, FSoftObjectPath(Object));
		};
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const FDreamCityPieceView Piece = ViewOf(Index);
			Transforms[Index] = *Piece.Transform;
			Entries[Index] = Metadata->AddEntry();
			Meshes->SetValue(Entries[Index], Find(DreamCity::MeshObjectPath(*Piece.Mesh)));
			for (int32 Slot = 0; Slot < Piece.Materials.Num(); ++Slot)
			{
				if (!Piece.Materials[Slot].IsEmpty())
				{
					Materials[Slot]->SetValue(Entries[Index], Find(DreamCity::ObjectPathOf(Piece.Materials[Slot])));
				}
			}
			Instances->SetValue(Entries[Index], Bits(Piece.Instance));
			Lots->SetValue(Entries[Index], Bits(Piece.Lot));
			if (Piece.bTinted)
			{
				Tints->SetValue(Entries[Index], FVector(Piece.Tint.R, Piece.Tint.G, Piece.Tint.B));
			}
			// A window keeps how high it stands, grimy or not: its material tells its floor by it.
			if (Piece.Grime > 0.0f || Piece.Light.X > 0.0f)
			{
				Grimes->SetValue(Entries[Index], Piece.Grime);
				Rises->SetValue(Entries[Index], Piece.Rise);
			}
			if (Piece.Light.X > 0.0f)
			{
				Lights->SetValue(Entries[Index], FVector(Piece.Light));
			}
			if (Piece.Shown != EDreamCityShown::Always)
			{
				Showns->SetValue(Entries[Index], static_cast<int32>(Piece.Shown));
			}
		}
	}
}
