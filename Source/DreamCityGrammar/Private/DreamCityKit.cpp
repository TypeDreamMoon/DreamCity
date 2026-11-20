// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityKit.h"

int32 FDreamCityKit::FindSlot(const FName SlotName) const
{
	for (int32 Index = 0; Index < Slots.Num(); ++Index)
	{
		if (Slots[Index].Name == SlotName)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

int32 FDreamCityKit::FindCategory(const FName CategoryName) const
{
	for (int32 Index = 0; Index < Categories.Num(); ++Index)
	{
		if (Categories[Index].Name == CategoryName)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

int32 FDreamCityKit::FindPalette(const FName PaletteName) const
{
	for (int32 Index = 0; Index < Palettes.Num(); ++Index)
	{
		if (Palettes[Index].Name == PaletteName)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}
int32 FDreamCityKit::FindColor(const FName ColorName) const
{
	for (int32 Index = 0; Index < Colors.Num(); ++Index)
	{
		if (Colors[Index].Name == ColorName)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FDreamCityKitSlot& FDreamCityKit::AddSlot(const FName SlotName, const FVector& Size, const FVector& Pivot)
{
	FDreamCityKitSlot& Slot = Slots.AddDefaulted_GetRef();
	Slot.Name = SlotName;
	Slot.Size = Size;
	Slot.Pivot = Pivot;
	return Slot;
}

namespace DreamCity::Kit
{
	void InSeason(FDreamCityKit& Kit, const FName Season)
	{
		for (FDreamCityKitSlot& Slot : Kit.Slots)
		{
			for (const FDreamCityKitSeason& Each : Slot.Seasons)
			{
				if (!Season.IsNone() && Each.Season == Season)
				{
					if (!Each.Mesh.IsEmpty())
					{
						Slot.Mesh = Each.Mesh;
					}
					if (Each.bMaterials)
					{
						Slot.Materials = Each.Materials;
					}
					if (!Each.Flat.IsEmpty())
					{
						Slot.Flat = Each.Flat;
					}
				}
			}
			Slot.Seasons.Reset();
		}
	}
}

namespace DreamCity::Seasons
{
	bool IsSeason(const FStringView Name)
	{
		for (const FName Each : { Spring, Summer, Autumn, Winter })
		{
			if (Name.Equals(Each.ToString(), ESearchCase::CaseSensitive))
			{
				return true;
			}
		}
		return false;
	}

	FName FieldOf(const FName Season)
	{
		return FName(FString::Printf(TEXT("season.%s"), *Season.ToString()));
	}
}

namespace DreamCity::Interaction
{
	bool IsKnownKind(const FName Kind)
	{
		return Kind == Seat || Kind == Lean || Kind == Lie || Kind == Use || Kind == Stand;
	}

	double WidthOf(const FName Kind)
	{
		return Kind == Seat ? 55.0 : Kind == Use ? 70.0 : Kind == Lie ? LieLength : 60.0;
	}

	TArray<FVector> EnterOf(const FName Kind, const FVector& Facing)
	{
		const FVector Way = FVector(Facing.X, Facing.Y, 0.0).GetSafeNormal(UE_DOUBLE_SMALL_NUMBER, FVector::XAxisVector);
		if (Kind == Lie)
		{
			const FVector Side = FVector::CrossProduct(FVector::ZAxisVector, Way);
			return { Side, -Side };
		}
		return { Kind == Seat || Kind == Lean ? Way : -Way };
	}
}
