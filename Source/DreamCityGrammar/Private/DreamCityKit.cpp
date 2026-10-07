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
