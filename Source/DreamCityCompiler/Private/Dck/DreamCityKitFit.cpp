// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityKitFit.h"

#include "DreamCityGrammarVM.h"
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
			// A slot marked Scalable stretches in a fit as a symbol sized from it does in a split; the list adds to those.
			Fitted.bScalable = Scalable.Contains(Symbol) || Kit.Slots[Slot].bScalable;
			Out.Sizes.Add(Fitted.Size);
		}

		FDreamCityRandom Random(Seed);
		Out.Result = DreamCity::Fit::Solve(Out.Pattern, Symbols, Width, Mode, Random);
		return Out;
	}

	FDreamCityKitRow PlaceKitRow(const FDreamCityKit& Kit, const FDreamCityKitFit& Fitted, const double Height, const EDreamCityMeshFit MeshFit, const uint64 Seed)
	{
		FDreamCityKitRow Row;
		const TArray<FDreamCityFitPiece>& Pieces = Fitted.Result.Pieces;
		TArray<const FDreamCityKitSlot*> Slots;
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			const FName Symbol = Fitted.Pattern.Symbols.IsValidIndex(Pieces[Index].Symbol) ? Fitted.Pattern.Symbols[Pieces[Index].Symbol] : NAME_None;
			int32 Slot = Kit.FindSlot(Symbol);
			const int32 Category = Slot == INDEX_NONE ? Kit.FindCategory(Symbol) : INDEX_NONE;
			if (Category != INDEX_NONE)
			{
				const FDreamCityKitCategory& Members = Kit.Categories[Category];
				TArray<double, TInlineAllocator<8>> Weights;
				for (int32 Member = 0; Member < Members.Slots.Num(); ++Member)
				{
					Weights.Add(Members.Weights.IsValidIndex(Member) ? Members.Weights[Member] : 1.0);
				}
				FDreamCityRandom Random(DreamCity::SeedFor(Seed, FString::Printf(TEXT("[%d]"), Index)));
				const int32 Pick = Random.Weighted(Weights);
				Slot = Pick == INDEX_NONE ? INDEX_NONE : Kit.FindSlot(Members.Slots[Pick]);
			}
			Slots.Add(Slot == INDEX_NONE ? nullptr : &Kit.Slots[Slot]);
			if (Slots.Last())
			{
				Row.Height = FMath::Max(Row.Height, Slots.Last()->Size.Y);
			}
		}
		if (Height > 0)
		{
			Row.Height = Height;
		}

		// Each piece in its cell of the face: as long as the fit made it and as tall as the face, with no depth, so the
		// piece keeps its own.
		for (int32 Index = 0; Index < Pieces.Num(); ++Index)
		{
			const FDreamCityFitPiece& Piece = Pieces[Index];
			const FDreamCityKitSlot* Slot = Slots[Index];
			FDreamCityGrammarInstance& Instance = Row.Pieces.AddDefaulted_GetRef();
			Instance.Slot = Slot ? Slot->Name : NAME_None;
			Instance.Asset = Slot ? Slot->Mesh : FString();
			Instance.Rule = Fitted.Pattern.Symbols.IsValidIndex(Piece.Symbol) ? Fitted.Pattern.Symbols[Piece.Symbol] : NAME_None;
			Instance.Transform = DreamCity::Grammar::PlaceInBox(FVector(Piece.Start, 0.0, 0.0), FVector(Piece.Size, Row.Height, 0.0), Slot, MeshFit);
		}
		return Row;
	}
}
