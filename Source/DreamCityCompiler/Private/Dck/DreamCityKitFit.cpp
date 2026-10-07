// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityKitFit.h"

#include "DreamCityRandom.h"

namespace DreamCity::Dck
{
	FDreamCityKitFit FitKit(const FDreamCityKit& Kit, const FStringView Fit, const double Width, const EDreamCityFitMode Mode, const TConstArrayView<FName> Scalable, const uint64 Seed)
	{
		FDreamCityKitFit Out;
		FString Problem;
		int32 Offset = 0;
		if (!DreamCity::Fit::Parse(Fit, Out.Pattern, Problem, Offset))
		{
			Out.Error = FString::Printf(TEXT("the fit string does not parse at %d: %s"), Offset + 1, *Problem);
			return Out;
		}

		// Sized as the grammar sizes Size = auto: a slot by its own box, a category by its first slot's.
		TArray<FDreamCityFitSymbol> Symbols;
		for (const FName Symbol : Out.Pattern.Symbols)
		{
			int32 Slot = Kit.FindSlot(Symbol);
			if (Slot == INDEX_NONE)
			{
				const int32 Category = Kit.FindCategory(Symbol);
				if (Category != INDEX_NONE && !Kit.Categories[Category].Slots.IsEmpty())
				{
					Slot = Kit.FindSlot(Kit.Categories[Category].Slots[0]);
				}
			}
			if (Slot == INDEX_NONE)
			{
				Out.Error = FString::Printf(TEXT("kit %s has no slot or category %s"), *Kit.Name, *Symbol.ToString());
				return Out;
			}
			FDreamCityFitSymbol& Fitted = Symbols.AddDefaulted_GetRef();
			Fitted.Size = Kit.Slots[Slot].Size.X;
			Fitted.bScalable = Scalable.Contains(Symbol);
			Out.Sizes.Add(Fitted.Size);
		}

		FDreamCityRandom Random(Seed);
		Out.Result = DreamCity::Fit::Solve(Out.Pattern, Symbols, Width, Mode, Random);
		return Out;
	}
}
