// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDckImport.h"

#include "DreamCityDckPatch.h"

namespace DreamCity::Dck
{
	namespace
	{
		bool IsLetter(const TCHAR Character)
		{
			return (Character >= TEXT('a') && Character <= TEXT('z')) || (Character >= TEXT('A') && Character <= TEXT('Z'));
		}

		bool IsDigit(const TCHAR Character)
		{
			return Character >= TEXT('0') && Character <= TEXT('9');
		}

		bool IsNumber(const FStringView Word)
		{
			if (Word.IsEmpty())
			{
				return false;
			}
			for (const TCHAR Character : Word)
			{
				if (!IsDigit(Character))
				{
					return false;
				}
			}
			return true;
		}

		/** "LOD", "LOD0", "lod12": a level of detail, not part of the name. */
		bool IsLod(const FString& Word)
		{
			return Word.StartsWith(TEXT("LOD"), ESearchCase::IgnoreCase) && (Word.Len() == 3 || IsNumber(FStringView(Word).Mid(3)));
		}

		/** A last word without the number or LOD written onto it: "Window01" is "Window", "WallLOD1" "Wall"; "Floor2x2" stays. */
		FString WithoutAttachedSuffix(const FString& Word)
		{
			int32 End = Word.Len();
			while (End > 0 && IsDigit(Word[End - 1]))
			{
				--End;
			}
			if (End > 3 && FStringView(Word).Mid(End - 3, 3).Equals(TEXT("LOD"), ESearchCase::CaseSensitive))
			{
				End -= 3;
			}
			// Only a stem of two letters or more: "L01" and "2x2" are names of their own.
			if (End < 2 || End == Word.Len())
			{
				return Word;
			}
			for (int32 Index = 0; Index < End; ++Index)
			{
				if (!IsLetter(Word[Index]))
				{
					return Word;
				}
			}
			return Word.Left(End);
		}
	}

	FString GuessSlotName(const FStringView Mesh)
	{
		// The asset's own name: "/Game/Kit/SM_Wall.SM_Wall" is SM_Wall.
		FStringView Name = Mesh;
		int32 Index = INDEX_NONE;
		if (Name.FindLastChar(TEXT('/'), Index))
		{
			Name.RightChopInline(Index + 1);
		}
		if (Name.FindLastChar(TEXT('.'), Index))
		{
			Name.RightChopInline(Index + 1);
		}

		// Its words: what lies between anything that is not an ASCII letter or digit.
		TArray<FString> Words;
		FString Word;
		for (const TCHAR Character : Name)
		{
			if (IsLetter(Character) || IsDigit(Character))
			{
				Word.AppendChar(Character);
			}
			else if (!Word.IsEmpty())
			{
				Words.Add(MoveTemp(Word));
				Word.Reset();
			}
		}
		if (!Word.IsEmpty())
		{
			Words.Add(MoveTemp(Word));
		}

		if (Words.Num() > 1 && Words[0].Equals(TEXT("SM"), ESearchCase::IgnoreCase))
		{
			Words.RemoveAt(0);
		}
		while (!Words.IsEmpty() && (IsNumber(Words.Last()) || IsLod(Words.Last())))
		{
			Words.Pop();
		}
		if (!Words.IsEmpty())
		{
			Words.Last() = WithoutAttachedSuffix(Words.Last());
		}

		FString Out;
		for (FString& Each : Words)
		{
			Each[0] = FChar::ToUpper(Each[0]);
			Out += Each;
		}
		if (Out.IsEmpty())
		{
			return TEXT("Slot");
		}
		return IsDigit(Out[0]) ? TEXT("Slot") + Out : Out;
	}

	TArray<FString> GuessSlotNames(const TConstArrayView<FString> Meshes, const TConstArrayView<FString> Taken)
	{
		// Slots are FNames: names that differ in case alone are one name.
		TSet<FString> Used;
		for (const FString& Name : Taken)
		{
			Used.Add(Name);
		}
		TArray<FString> Out;
		for (const FString& Mesh : Meshes)
		{
			const FString Guess = GuessSlotName(Mesh);
			FString Name = Guess;
			for (int32 Suffix = 2; Used.Contains(Name); ++Suffix)
			{
				Name = FString::Printf(TEXT("%s%d"), *Guess, Suffix);
			}
			Used.Add(Name);
			Out.Add(MoveTemp(Name));
		}
		return Out;
	}

	FString WriteImportedKit(const FStringView Kit, const TConstArrayView<FString> Meshes, const FStringView From, const FStringView LineBreak)
	{
		const FString Break(LineBreak);
		const TArray<FString> Names = GuessSlotNames(Meshes);
		int32 Width = 0;
		for (const FString& Name : Names)
		{
			Width = FMath::Max(Width, Name.Len());
		}

		FString Out = FString::Printf(TEXT("// Imported from %s: a slot per static mesh, its name guessed from the mesh's, its size and"), *FString(From)) + Break;
		Out += TEXT("// pivot read from the mesh's bounds.") + Break;
		Out += TEXT("kit ") + Quote(Kit) + Break + TEXT("{") + Break;
		for (int32 Index = 0; Index < Meshes.Num(); ++Index)
		{
			Out += TEXT("    /// guessed") + Break;
			Out += TEXT("    ") + Names[Index] + FString::ChrN(Width - Names[Index].Len() + 1, TEXT(' '))
				+ FString::Printf(TEXT("{ Mesh = %s; Size = auto; Pivot = auto; }"), *Quote(Meshes[Index])) + Break;
		}
		Out += TEXT("}") + Break;
		return Out;
	}
}
