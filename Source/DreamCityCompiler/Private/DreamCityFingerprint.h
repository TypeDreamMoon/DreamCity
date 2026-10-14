// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDeform.h"
#include "DreamCityId.h"
#include "Hash/xxhash.h"
#include "Serialization/MemoryWriter.h"

/**
 * The bytes a fingerprint is taken of, put in field by field, so that what is put is what is meant: an identity's bytes
 * after its kind are padding, and a name is an index only this process knows (as the caches that keep fingerprints are).
 */
class FDreamCityFingerprint
{
public:
	template <typename T>
	requires std::is_arithmetic_v<T>
	void Put(const T Item)
	{
		PutBytes(&Item, sizeof(Item));
	}

	void Put(const FDreamCityId& Id)
	{
		Put(Id.Value);
		Put(static_cast<uint8>(Id.Kind));
	}

	void Put(const FName Name)
	{
		Put(Name.GetDisplayIndex().ToUnstableInt());
		Put(Name.GetNumber());
	}

	void Put(const FString& Text)
	{
		Put(Text.Len());
		PutBytes(*Text, Text.Len() * sizeof(TCHAR));
	}

	void Put(const FVector& Vector)
	{
		Put(Vector.X);
		Put(Vector.Y);
		Put(Vector.Z);
	}

	void Put(const FVector2D& Vector)
	{
		Put(Vector.X);
		Put(Vector.Y);
	}

	void Put(const FLinearColor& Color)
	{
		Put(Color.R);
		Put(Color.G);
		Put(Color.B);
		Put(Color.A);
	}

	void Put(const FTransform& Transform)
	{
		const FQuat Rotation = Transform.GetRotation();
		Put(Rotation.X);
		Put(Rotation.Y);
		Put(Rotation.Z);
		Put(Rotation.W);
		Put(Transform.GetTranslation());
		Put(Transform.GetScale3D());
	}

	void Put(const TArray<FVector>& Points)
	{
		Put(Points.Num());
		PutBytes(Points.GetData(), Points.Num() * sizeof(FVector));
	}

	void Put(const TArray<double>& Numbers)
	{
		Put(Numbers.Num());
		PutBytes(Numbers.GetData(), Numbers.Num() * sizeof(double));
	}

	void Put(const FDreamCityDeformCurve& Curve)
	{
		Put(Curve.Stations);
		Put(Curve.Points);
		Put(Curve.Sides);
	}

	void Put(const TArray<FVector2D>& Points)
	{
		Put(Points.Num());
		PutBytes(Points.GetData(), Points.Num() * sizeof(FVector2D));
	}

	void Put(const TArray<FName>& Names)
	{
		Put(Names.Num());
		for (const FName Name : Names)
		{
			Put(Name);
		}
	}

	/** In the order the map holds them. */
	void Put(const TMap<FName, double>& Values)
	{
		Put(Values.Num());
		for (const TPair<FName, double>& Value : Values)
		{
			Put(Value.Key);
			Put(Value.Value);
		}
	}

	/** A struct as reflection writes it, whatever is added to it later. */
	void Put(UScriptStruct* Type, void* Data)
	{
		TArray<uint8> Written;
		FMemoryWriter Writer(Written);
		Type->SerializeBin(Writer, Data);
		Put(Written.Num());
		PutBytes(Written.GetData(), Written.Num());
	}

	void Reserve(const int32 Size)
	{
		Bytes.Reserve(Size);
	}

	uint64 Finish() const
	{
		return FXxHash64::HashBuffer(Bytes.GetData(), Bytes.Num()).Hash;
	}

private:
	void PutBytes(const void* Data, const int64 Size)
	{
		const int32 At = Bytes.AddUninitialized(static_cast<int32>(Size));
		FMemory::Memcpy(Bytes.GetData() + At, Data, Size);
	}

	TArray<uint8> Bytes;
};
