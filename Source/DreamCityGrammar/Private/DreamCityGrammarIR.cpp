// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityGrammarIR.h"

int32 FDreamCityGrammarIR::FindSymbol(const FName SymbolName) const
{
	for (int32 Index = 0; Index < Symbols.Num(); ++Index)
	{
		if (Symbols[Index].Name == SymbolName)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

const FDreamCitySettleClass* FDreamCitySettleRules::FindClass(const FName Tag) const
{
	return Classes.FindByPredicate([Tag](const FDreamCitySettleClass& Class) { return Class.Tag == Tag; });
}

const FDreamCitySettleZoneRule* FDreamCitySettleRules::FindZone(const EDreamCitySettleZone Zone) const
{
	return Zones.FindByPredicate([Zone](const FDreamCitySettleZoneRule& Rule) { return Rule.Zone == Zone; });
}

const FDreamCitySettleLimit* FDreamCitySettleRules::FindLimit(const FName Name) const
{
	return Limits.FindByPredicate([Name](const FDreamCitySettleLimit& Limit) { return Limit.Name == Name; });
}
