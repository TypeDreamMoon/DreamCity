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
