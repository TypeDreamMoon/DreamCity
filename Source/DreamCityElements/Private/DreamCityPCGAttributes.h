// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "Metadata/PCGMetadataAttributeTpl.h"
#include "Metadata/PCGMetadataDomain.h"

// How DreamCity's data travels as PCG attributes: an identity as an int64 holding its bits (zero for none, its kind
// fixed by the attribute's name), a whole data's fields as single values on its data domain, an element's as values
// on its entry. Lots (DreamCityLotData.h) and road networks (DreamCityNetworkData.h) both go this way.

namespace DreamCityPCGAttributes
{
	inline int64 Bits(const FDreamCityId& Id)
	{
		return Id.IsValid() ? static_cast<int64>(Id.Value) : 0;
	}

	inline FDreamCityId FromBits(const int64 Value, const EDreamCityIdKind Kind)
	{
		return Value == 0 ? FDreamCityId() : FDreamCityId(Kind, static_cast<uint64>(Value));
	}

	/** Sets a value on a data domain, which has one entry; the entry is made when there is none yet. */
	template <typename T>
	void SetData(FPCGMetadataDomain& Domain, const FName Name, const T& Value)
	{
		if (Domain.GetItemCountForChild() == 0)
		{
			Domain.AddEntry();
		}
		Domain.CreateAttribute<T>(Name, Value, /*bAllowsInterpolation=*/false, /*bOverrideParent=*/false)->SetValue(PCGFirstEntryKey, Value);
	}

	template <typename T>
	T GetData(const FPCGMetadataDomain& Domain, const FName Name, const T& Default = T{})
	{
		const FPCGMetadataAttribute<T>* Attribute = Domain.GetConstTypedAttribute<T>(Name);
		return Attribute ? Attribute->GetValueFromItemKey(PCGFirstEntryKey) : Default;
	}

	/** An element's value, Keys being the elements' entries (an array view, or a point data's value range); Default
	 *  where the attribute or the element is missing. */
	template <typename T, typename KeysType>
	T GetItem(const FPCGMetadataAttribute<T>* Attribute, const KeysType& Keys, const int32 Item, const T& Default = T{})
	{
		return Attribute && Keys.IsValidIndex(Item) ? Attribute->GetValueFromItemKey(Keys[Item]) : Default;
	}
}
