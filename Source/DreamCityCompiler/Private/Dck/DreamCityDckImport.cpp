// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDckImport.h"

#include "DreamCityDckPatch.h"
#include "Internationalization/Regex.h"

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

	namespace
	{
		/** A mesh's name as the rules read it: the asset's own name without its SM_ prefix. */
		FString RuleName(const FStringView Mesh)
		{
			FString Name(Mesh);
			int32 Index = INDEX_NONE;
			if (Name.FindLastChar(TEXT('/'), Index))
			{
				Name.RightChopInline(Index + 1);
			}
			if (Name.FindLastChar(TEXT('.'), Index))
			{
				Name.RightChopInline(Index + 1);
			}
			if (Name.StartsWith(TEXT("SM_"), ESearchCase::IgnoreCase))
			{
				Name.RightChopInline(3);
			}
			return Name;
		}

		bool Matches(const FString& Pattern, const FString& Name)
		{
			FRegexMatcher Matcher(FRegexPattern(Pattern, ERegexPatternFlags::CaseInsensitive), Name);
			return Matcher.FindNext();
		}

		/** Name without its last part, and that part: "Door_L" is ("Door", "L"). */
		bool LastPart(const FString& Name, FString& OutStem, FString& OutPart)
		{
			int32 Index = INDEX_NONE;
			if (!Name.FindLastChar(TEXT('_'), Index) || Index == 0)
			{
				return false;
			}
			OutStem = Name.Left(Index);
			OutPart = Name.Mid(Index + 1);
			return true;
		}

		FString Words(const TArray<FString>& Items)
		{
			TArray<FString> Quoted;
			for (const FString& Item : Items)
			{
				Quoted.Add(Quote(Item));
			}
			return Items.Num() == 1 ? Quoted[0] : TEXT("(") + FString::Join(Quoted, TEXT(", ")) + TEXT(")");
		}
	}

	FDreamCityKitImportRules ParseImportRules(const FStringView Text, TArray<FString>& OutProblems)
	{
		FDreamCityKitImportRules Rules;
		TArray<FString> Lines;
		FString(Text).ParseIntoArrayLines(Lines, /*bCullEmpty=*/false);
		FString Section;
		for (int32 Line = 0; Line < Lines.Num(); ++Line)
		{
			const FString Trimmed = Lines[Line].TrimStartAndEnd();
			if (Trimmed.IsEmpty() || Trimmed.StartsWith(TEXT(";")))
			{
				continue;
			}
			if (Trimmed.StartsWith(TEXT("[")) && Trimmed.EndsWith(TEXT("]")))
			{
				Section = Trimmed.Mid(1, Trimmed.Len() - 2).TrimStartAndEnd();
				if (Section != TEXT("Categories") && Section != TEXT("Tileable") && Section != TEXT("Tags") && Section != TEXT("Pairs") && Section != TEXT("Points"))
				{
					OutProblems.Add(FString::Printf(TEXT("line %d: [%s] is no section of the import rules: [Categories], [Tileable], [Tags], [Pairs] or [Points]"), Line + 1, *Section));
				}
				continue;
			}
			FString Name;
			FString Value;
			if (!Trimmed.Split(TEXT("="), &Name, &Value))
			{
				OutProblems.Add(FString::Printf(TEXT("line %d: expected Name = pattern"), Line + 1));
				continue;
			}
			Name.TrimStartAndEndInline();
			Value.TrimStartAndEndInline();
			if (Section == TEXT("Pairs"))
			{
				FString Left;
				FString Right;
				if (!Value.Split(TEXT(","), &Left, &Right))
				{
					OutProblems.Add(FString::Printf(TEXT("line %d: a pair is the last parts of two names, as in Sides = L, R"), Line + 1));
					continue;
				}
				Rules.Pairs.Emplace(Left.TrimStartAndEnd(), Right.TrimStartAndEnd());
				continue;
			}
			if (Value.IsEmpty())
			{
				OutProblems.Add(FString::Printf(TEXT("line %d: %s has no pattern"), Line + 1, *Name));
				continue;
			}
			if (Section == TEXT("Categories"))
			{
				Rules.Categories.Add({ Name, Value });
			}
			else if (Section == TEXT("Tileable"))
			{
				Rules.Tileable.Add(Value);
			}
			else if (Section == TEXT("Tags"))
			{
				Rules.Tags.Add({ Name, Value });
			}
			else if (Section == TEXT("Points"))
			{
				Rules.Points.Add({ Name, Value });
			}
			else
			{
				OutProblems.Add(FString::Printf(TEXT("line %d: %s is in no section"), Line + 1, *Name));
			}
		}
		return Rules;
	}

	FString GuessPoint(const FStringView Kind, const FDreamCityKitImportShape& Shape)
	{
		const FVector& Size = Shape.Size;
		if (Size.X <= 0.0 || Size.Y <= 0.0 || Kind.IsEmpty())
		{
			return FString();
		}
		// A length as a .dck writes one, to a millimetre.
		const auto Cm = [](const double Value)
		{
			const double Rounded = FMath::RoundToDouble(Value * 10.0) / 10.0;
			return Rounded == 0.0 ? FString(TEXT("0")) : FString::Printf(TEXT("%gcm"), Rounded);
		};
		const FString Name(Kind);
		const double Rest = Shape.Rest > 0.0 ? Shape.Rest : 0.55 * Size.Y;
		if (Name.Equals(TEXT("Seat"), ESearchCase::IgnoreCase))
		{
			return FString::Printf(TEXT("point Seat { At = (%s, %s, %s); Facing = Z;%s }"), *Cm(0.5 * Size.X), *Cm(Rest), *Cm(0.5 * Size.Z),
				Size.X >= 110.0 ? TEXT(" Every = 60cm; Along = X;") : TEXT(""));
		}
		if (Name.Equals(TEXT("Lean"), ESearchCase::IgnoreCase))
		{
			return FString::Printf(TEXT("point Lean { At = (%s, %s, %s); Facing = Z;%s }"), *Cm(0.5 * Size.X), *Cm(Shape.Rest > 0.0 ? Shape.Rest : Size.Y), *Cm(Size.Z),
				Size.X >= 140.0 ? TEXT(" Every = 70cm; Along = X;") : TEXT(""));
		}
		if (Name.Equals(TEXT("Lie"), ESearchCase::IgnoreCase))
		{
			return FString::Printf(TEXT("point Lie { At = (%s, %s, %s); Facing = X; Length = %s; }"), *Cm(0.5 * Size.X), *Cm(Rest), *Cm(0.5 * Size.Z),
				*Cm(FMath::Min(Size.X, 190.0)));
		}
		return FString::Printf(TEXT("point %s { At = (%s, 0, %s); Facing = -Z; }"), *Name, *Cm(0.5 * Size.X), *Cm(Size.Z + 40.0));
	}

	double GuessModulus(const TConstArrayView<double> Widths)
	{
		TArray<double> Candidates;
		for (const double Width : Widths)
		{
			if (Width >= 50.0)
			{
				Candidates.AddUnique(FMath::RoundToDouble(Width));
			}
		}
		Candidates.Sort(TGreater<double>());
		for (const double Candidate : Candidates)
		{
			int32 Whole = 0;
			int32 Measured = 0;
			for (const double Width : Widths)
			{
				if (Width < 50.0)
				{
					continue;
				}
				++Measured;
				const double Times = Width / Candidate;
				Whole += Times >= 0.98 && FMath::Abs(Times - FMath::RoundToDouble(Times)) <= 0.02 * FMath::RoundToDouble(Times) ? 1 : 0;
			}
			if (Measured > 0 && Whole * 5 >= Measured * 4)
			{
				return Candidate;
			}
		}
		return 0.0;
	}

	FString WriteImportedKit(const FStringView Kit, const TConstArrayView<FString> Meshes, const FStringView From, const FDreamCityKitImportRules& Rules,
		const TConstArrayView<double> Widths, const FStringView LineBreak, const TConstArrayView<FDreamCityKitImportShape> Shapes)
	{
		const FString Break(LineBreak);
		const TArray<FString> Names = GuessSlotNames(Meshes);
		TArray<FString> RuleNames;
		for (const FString& Mesh : Meshes)
		{
			RuleNames.Add(RuleName(Mesh));
		}

		// What the rules say of each slot, and the guesses to say above it.
		TArray<TArray<FString>> Guessed;
		TArray<TArray<FString>> Tags;
		TArray<FString> Fields;
		TMap<FString, TArray<FString>> Members;
		Guessed.SetNum(Meshes.Num());
		Tags.SetNum(Meshes.Num());
		Fields.SetNum(Meshes.Num());
		TArray<bool> Mirrorable;
		Mirrorable.Init(false, Meshes.Num());
		for (int32 Index = 0; Index < Meshes.Num(); ++Index)
		{
			Guessed[Index].Add(TEXT("name"));
			for (const FDreamCityKitImportRules::FRule& Category : Rules.Categories)
			{
				if (Matches(Category.Pattern, RuleNames[Index]))
				{
					Members.FindOrAdd(Category.Name).Add(Names[Index]);
					Guessed[Index].Add(FString::Printf(TEXT("%s by %s"), *Category.Name, *Category.Pattern));
					break;
				}
			}
			for (const FString& Tileable : Rules.Tileable)
			{
				if (Matches(Tileable, RuleNames[Index]))
				{
					Fields[Index] += TEXT(" Tileable = true;");
					Guessed[Index].Add(FString::Printf(TEXT("Tileable by %s"), *Tileable));
					break;
				}
			}
			for (const FDreamCityKitImportRules::FRule& Tag : Rules.Tags)
			{
				if (Matches(Tag.Pattern, RuleNames[Index]))
				{
					Tags[Index].Add(Tag.Name);
					Guessed[Index].Add(FString::Printf(TEXT("%s by %s"), *Tag.Name, *Tag.Pattern));
				}
			}
			// Where it is used, by the first rule its name matches, where its mesh measures it.
			for (const FDreamCityKitImportRules::FRule& Use : Rules.Points)
			{
				if (Matches(Use.Pattern, RuleNames[Index]))
				{
					const FString Point = Shapes.IsValidIndex(Index) ? GuessPoint(Use.Name, Shapes[Index]) : FString();
					if (!Point.IsEmpty())
					{
						Fields[Index] += TEXT(" ") + Point;
						Guessed[Index].Add(FString::Printf(TEXT("point %s by %s"), *Use.Name, *Use.Pattern));
					}
					break;
				}
			}
		}
		// Mirror images: the same name but its last part, one Left and the other Right.
		for (const TPair<FString, FString>& Pair : Rules.Pairs)
		{
			for (int32 Index = 0; Index < Meshes.Num(); ++Index)
			{
				FString Stem;
				FString Part;
				if (!LastPart(RuleNames[Index], Stem, Part) || !Part.Equals(Pair.Key, ESearchCase::IgnoreCase))
				{
					continue;
				}
				for (int32 Other = 0; Other < Meshes.Num(); ++Other)
				{
					FString OtherStem;
					FString OtherPart;
					if (Other != Index && LastPart(RuleNames[Other], OtherStem, OtherPart) && OtherStem.Equals(Stem, ESearchCase::IgnoreCase)
						&& OtherPart.Equals(Pair.Value, ESearchCase::IgnoreCase))
					{
						for (const TPair<int32, int32>& Both : { TPair<int32, int32>(Index, Other), TPair<int32, int32>(Other, Index) })
						{
							Mirrorable[Both.Key] = true;
							Tags[Both.Key].AddUnique(TEXT("pair:") + Names[Both.Value]);
							Guessed[Both.Key].AddUnique(FString::Printf(TEXT("Mirrorable, %s's mirror image"), *Names[Both.Value]));
						}
					}
				}
			}
		}

		int32 Width = 0;
		for (const FString& Name : Names)
		{
			Width = FMath::Max(Width, Name.Len());
		}
		FString Out = FString::Printf(TEXT("// Imported from %s: a slot per static mesh, its name guessed from the mesh's, its size and"), *FString(From)) + Break;
		Out += TEXT("// pivot read from the mesh's bounds; what the import rules guessed of it said above it.") + Break;
		const double Modulus = GuessModulus(Widths);
		if (Modulus > 0.0)
		{
			Out += FString::Printf(TEXT("// Modulus guessed: %gcm -- four in five of the pieces are a whole number of it wide -- for a grammar's"), Modulus) + Break;
			Out += FString::Printf(TEXT("// header: Modulus = %gcm."), Modulus) + Break;
		}
		Out += TEXT("kit ") + Quote(Kit) + Break + TEXT("{") + Break;
		for (int32 Index = 0; Index < Meshes.Num(); ++Index)
		{
			FString More = Fields[Index];
			if (Mirrorable[Index])
			{
				More += TEXT(" Mirrorable = true;");
			}
			if (!Tags[Index].IsEmpty())
			{
				More += TEXT(" Tags = ") + Words(Tags[Index]) + TEXT(";");
			}
			Out += TEXT("    /// guessed: ") + FString::Join(Guessed[Index], TEXT("; ")) + Break;
			Out += TEXT("    ") + Names[Index] + FString::ChrN(Width - Names[Index].Len() + 1, TEXT(' '))
				+ FString::Printf(TEXT("{ Mesh = %s; Size = auto; Pivot = auto;%s }"), *Quote(Meshes[Index]), *More) + Break;
		}
		// The categories, in the rules' order; one named as a slot is would be no category, and is said instead.
		for (const FDreamCityKitImportRules::FRule& Category : Rules.Categories)
		{
			const TArray<FString>* Slots = Members.Find(Category.Name);
			if (!Slots)
			{
				continue;
			}
			Out += Break;
			if (Names.Contains(Category.Name))
			{
				Out += FString::Printf(TEXT("    // guessed category %s left out: a slot has that name"), *Category.Name) + Break;
				continue;
			}
			Out += TEXT("    /// guessed: the slots whose meshes ") + Category.Pattern + TEXT(" matches") + Break;
			Out += TEXT("    category ") + Category.Name + TEXT(" = { ") + FString::Join(*Slots, TEXT(", ")) + TEXT(" };") + Break;
		}
		Out += TEXT("}") + Break;
		return Out;
	}

	TArray<FDreamCityImportedKit> WriteCitySampleKits(const FStringView KitPrefix, const TConstArrayView<FString> Meshes, const FStringView From, const FStringView LineBreak)
	{
		const FString Break(LineBreak);
		// SM_BLDG_<City>_L<Level>_<Variant>_<Part>_<Index>_N<LOD>, the finest only.
		const FRegexPattern Pattern(TEXT("^BLDG_([A-Za-z]+)_L([0-9]+)_([A-Za-z0-9]+)_([A-Za-z]+)_([0-9]+)_N([0-9]+)$"), ERegexPatternFlags::CaseInsensitive);
		struct FPiece
		{
			FString Mesh;
			FString Slot;
			FString City;
			FString Level;
			FString Part;
		};
		TMap<FString, TArray<FPiece>> Kits;
		for (const FString& Mesh : Meshes)
		{
			FRegexMatcher Matcher(Pattern, RuleName(Mesh));
			if (!Matcher.FindNext() || Matcher.GetCaptureGroup(6) != TEXT("1"))
			{
				continue;
			}
			FPiece Piece;
			Piece.Mesh = Mesh;
			Piece.City = Matcher.GetCaptureGroup(1).ToUpper();
			Piece.Level = Matcher.GetCaptureGroup(2);
			Piece.Part = Matcher.GetCaptureGroup(4);
			Piece.Slot = FString::Printf(TEXT("L%s_%s_%s"), *Piece.Level, *Piece.Part, *Matcher.GetCaptureGroup(5));
			Kits.FindOrAdd(FString::Printf(TEXT("%s_%s_%s"), *FString(KitPrefix), *Piece.City, *Matcher.GetCaptureGroup(3))).Add(MoveTemp(Piece));
		}
		Kits.KeySort(TLess<FString>());

		TArray<FDreamCityImportedKit> Out;
		for (TPair<FString, TArray<FPiece>>& Each : Kits)
		{
			Each.Value.Sort([](const FPiece& A, const FPiece& B) { return A.Slot < B.Slot; });
			int32 Width = 0;
			TMap<FString, TArray<FString>> Parts;
			for (const FPiece& Piece : Each.Value)
			{
				Width = FMath::Max(Width, Piece.Slot.Len());
				Parts.FindOrAdd(Piece.Part).Add(Piece.Slot);
			}
			Parts.KeySort(TLess<FString>());
			FDreamCityImportedKit& Kit = Out.AddDefaulted_GetRef();
			Kit.Kit = Each.Key;
			Kit.Slots = Each.Value.Num();
			FString& Text = Kit.Text;
			Text = FString::Printf(TEXT("// City Sample's building meshes from %s, of one city and variant: a slot per mesh of the finest"), *FString(From)) + Break;
			Text += TEXT("// detail, named after its level, its part and its number, in a category per part. City Sample's content") + Break;
			Text += TEXT("// may be used in Unreal Engine projects only.") + Break;
			Text += TEXT("kit ") + Quote(Each.Key) + Break + TEXT("{") + Break;
			for (const FPiece& Piece : Each.Value)
			{
				const bool bCorner = Piece.Part.Equals(TEXT("CornerEx"), ESearchCase::IgnoreCase) || Piece.Part.Equals(TEXT("CornerIn"), ESearchCase::IgnoreCase);
				Text += TEXT("    ") + Piece.Slot + FString::ChrN(Width - Piece.Slot.Len() + 1, TEXT(' '))
					+ FString::Printf(TEXT("{ Mesh = %s; Size = auto; Pivot = auto;%s Tags = (%s, %s); }"), *Quote(Piece.Mesh), bCorner ? TEXT(" Mirrorable = true;") : TEXT(""),
						*Quote(TEXT("city:") + Piece.City), *Quote(TEXT("level:") + Piece.Level)) + Break;
			}
			for (const TPair<FString, TArray<FString>>& Part : Parts)
			{
				Text += Break + TEXT("    category ") + Part.Key + TEXT("s = { ") + FString::Join(Part.Value, TEXT(", ")) + TEXT(" };") + Break;
			}
			Text += TEXT("}") + Break;
		}
		return Out;
	}
}
