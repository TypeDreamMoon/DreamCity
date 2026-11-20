// Copyright DreamMoon. All Rights Reserved.

#include "DreamCitySgdImport.h"

#include "Algo/Reverse.h"
#include "DreamCityDckPatch.h"
#include "DreamCityFit.h"

namespace DreamCity::Sgd
{
	namespace
	{
		// -------------------------------------------------------------- UE's fit strings

		enum class EUeKind : uint8
		{
			Root,
			Literal,
			Sequence,
			Priority,
			Stochastic,
		};

		/** UE's repetitions: a count, or one of these. */
		constexpr int32 RepeatAny = -1;
		constexpr int32 RepeatAtLeastOnce = -2;

		/** A module of UE's parse, as its parser builds it. */
		struct FUeNode
		{
			EUeKind Kind = EUeKind::Literal;
			FString Symbol;
			/** A literal's word in the source. */
			int32 Start = INDEX_NONE;
			int32 End = INDEX_NONE;
			int32 Repetitions = 1;
			int32 Weight = 1;
			int32 Parent = INDEX_NONE;
			TArray<int32> Children;
		};

		struct FUeToken
		{
			FString Text;
			int32 Start = 0;
			int32 End = 0;
		};

		bool IsUeDelimiter(const TCHAR Character)
		{
			return Character == TEXT(',') || Character == TEXT(':') || Character == TEXT('[') || Character == TEXT(']') || Character == TEXT('<')
				|| Character == TEXT('>') || Character == TEXT('{') || Character == TEXT('}') || Character == TEXT('*') || Character == TEXT('+');
		}

		/** UE's tokens: each delimiter alone, and the words between them and spaces. Line breaks are dropped, as UE drops them. */
		TArray<FUeToken> Tokenize(const FStringView Source)
		{
			TArray<FUeToken> Tokens;
			FUeToken Word;
			const auto Flush = [&Tokens, &Word]()
			{
				if (!Word.Text.IsEmpty())
				{
					Tokens.Add(MoveTemp(Word));
				}
				Word = FUeToken();
			};
			for (int32 Index = 0; Index < Source.Len(); ++Index)
			{
				const TCHAR Character = Source[Index];
				if (Character == TEXT('\r') || Character == TEXT('\n'))
				{
					continue;
				}
				if (Character == TEXT(' '))
				{
					Flush();
					continue;
				}
				if (IsUeDelimiter(Character))
				{
					Flush();
					Tokens.Add({ FString::ChrN(1, Character), Index, Index + 1 });
					continue;
				}
				if (Word.Text.IsEmpty())
				{
					Word.Start = Index;
				}
				Word.Text.AppendChar(Character);
				Word.End = Index + 1;
			}
			Flush();
			return Tokens;
		}

		/** Builds UE's modules from a fit string the way PCGGrammar::Parse does; Nodes[0] is the root. */
		bool ParseUe(const FStringView Source, TArray<FUeNode>& Nodes, TArray<FString>& Notes, FString& OutError)
		{
			Nodes.Reset();
			Nodes.AddDefaulted_GetRef().Kind = EUeKind::Root;
			int32 Current = 0;
			int32 Last = INDEX_NONE;
			bool bWeight = false;

			const auto Open = [&Nodes, &Current, &Last](const EUeKind Kind)
			{
				const int32 Index = Nodes.AddDefaulted();
				Nodes[Index].Kind = Kind;
				Nodes[Index].Parent = Current;
				Nodes[Current].Children.Add(Index);
				Current = Index;
				Last = INDEX_NONE;
			};
			const auto Close = [&Nodes, &Current, &Last, &OutError](const EUeKind Kind, const FUeToken& Token)
			{
				if (Nodes[Current].Kind != Kind)
				{
					OutError = FString::Printf(TEXT("'%s' at %d closes no group of its kind"), *Token.Text, Token.Start);
					return false;
				}
				Last = Current;
				Current = Nodes[Current].Parent;
				return true;
			};

			for (const FUeToken& Token : Tokenize(Source))
			{
				const FString& Text = Token.Text;
				if (Text == TEXT("["))
				{
					Open(EUeKind::Sequence);
				}
				else if (Text == TEXT("<"))
				{
					Open(EUeKind::Priority);
				}
				else if (Text == TEXT("{"))
				{
					Open(EUeKind::Stochastic);
				}
				else if (Text == TEXT("]") || Text == TEXT(">") || Text == TEXT("}"))
				{
					const EUeKind Kind = Text == TEXT("]") ? EUeKind::Sequence : Text == TEXT(">") ? EUeKind::Priority : EUeKind::Stochastic;
					if (!Close(Kind, Token))
					{
						return false;
					}
				}
				else if (Text == TEXT(","))
				{
					Last = INDEX_NONE;
				}
				else if (Text == TEXT(":"))
				{
					if (Last == INDEX_NONE || bWeight)
					{
						Notes.Add(FString::Printf(TEXT("the ':' at %d weighs no item and is skipped"), Token.Start));
					}
					bWeight |= Last != INDEX_NONE;
				}
				else if (Last == INDEX_NONE)
				{
					const int32 Index = Nodes.AddDefaulted();
					Nodes[Index].Kind = EUeKind::Literal;
					Nodes[Index].Symbol = Text;
					Nodes[Index].Start = Token.Start;
					Nodes[Index].End = Token.End;
					Nodes[Index].Parent = Current;
					Nodes[Current].Children.Add(Index);
					Last = Index;
				}
				else if (bWeight)
				{
					if (Text.IsNumeric())
					{
						Nodes[Last].Weight = static_cast<int8>(FCString::Atoi(*Text));
					}
					else
					{
						Notes.Add(FString::Printf(TEXT("the weight '%s' is no number and counts as 1"), *Text));
					}
					bWeight = false;
				}
				else if (Text == TEXT("*"))
				{
					Nodes[Last].Repetitions = RepeatAny;
				}
				else if (Text == TEXT("+"))
				{
					Nodes[Last].Repetitions = RepeatAtLeastOnce;
				}
				else if (Text.IsNumeric())
				{
					Nodes[Last].Repetitions = FCString::Atoi(*Text);
				}
				else
				{
					Notes.Add(FString::Printf(TEXT("'%s' follows an item with no ',' between them and is skipped"), *Text));
				}
			}
			if (Current != 0)
			{
				OutError = TEXT("a group is not closed");
				return false;
			}
			return true;
		}

		/** Leaves out what UE places nothing for: groups with nothing in them, and items repeated 0 times. */
		bool Prune(TArray<FUeNode>& Nodes, const int32 Index, TArray<FString>& Notes)
		{
			if (Nodes[Index].Kind != EUeKind::Root && Nodes[Index].Repetitions == 0)
			{
				Notes.Add(Nodes[Index].Kind == EUeKind::Literal
					? FString::Printf(TEXT("%s is repeated 0 times and left out"), *Nodes[Index].Symbol)
					: TEXT("a group repeated 0 times is left out"));
				return false;
			}
			if (Nodes[Index].Kind == EUeKind::Literal)
			{
				return true;
			}
			TArray<int32> Kept;
			for (const int32 Child : Nodes[Index].Children)
			{
				if (Prune(Nodes, Child, Notes))
				{
					Kept.Add(Child);
				}
			}
			Nodes[Index].Children = MoveTemp(Kept);
			if (Nodes[Index].Children.IsEmpty() && Nodes[Index].Kind != EUeKind::Root)
			{
				Notes.Add(TEXT("an empty group is left out"));
				return false;
			}
			return true;
		}

		/** A repetition as DreamCity's fitter spells it after a group: "", "*", "+" or a count. */
		FString RepeatText(const int32 Repetitions)
		{
			if (Repetitions == RepeatAtLeastOnce)
			{
				return TEXT("+");
			}
			if (Repetitions < 0)
			{
				return TEXT("*");
			}
			return Repetitions == 1 ? FString() : FString::FromInt(FMath::Min(Repetitions, DreamCity::Fit::MaxIterations));
		}

		FString WeightText(const double Weight)
		{
			return FString::Printf(TEXT("%g"), Weight);
		}

		void PrintUe(const TArray<FUeNode>& Nodes, const int32 Index, const bool bTop, const TFunctionRef<FString(const FString&)> Rename, FString& Out)
		{
			const FUeNode& Node = Nodes[Index];
			if (Node.Kind == EUeKind::Root)
			{
				for (const int32 Child : Node.Children)
				{
					PrintUe(Nodes, Child, true, Rename, Out);
				}
				return;
			}
			if (Node.Kind == EUeKind::Literal)
			{
				// DreamCity's fitter repeats groups only, and the top of a string is a row of groups.
				const FString Name = Rename(Node.Symbol);
				Out += bTop || Node.Repetitions != 1 ? TEXT("[") + Name + TEXT("]") + RepeatText(Node.Repetitions) : Name;
				return;
			}
			Out += Node.Kind == EUeKind::Sequence ? TEXT("[") : Node.Kind == EUeKind::Priority ? TEXT("<") : TEXT("{");
			for (int32 Child = 0; Child < Node.Children.Num(); ++Child)
			{
				if (Child > 0)
				{
					Out += TEXT(", ");
				}
				PrintUe(Nodes, Node.Children[Child], false, Rename, Out);
				if (Node.Kind == EUeKind::Stochastic)
				{
					Out += TEXT(": ") + WeightText(Nodes[Node.Children[Child]].Weight);
				}
			}
			Out += Node.Kind == EUeKind::Sequence ? TEXT("]") : Node.Kind == EUeKind::Priority ? TEXT(">") : TEXT("}");
			Out += RepeatText(Node.Repetitions);
		}

		/** A string DreamCity's fitter parsed, printed as PrintUe prints: to tell whether the two read it alike. */
		void PrintFit(const FDreamCityFitString& Fit, const int32 Index, const bool bTop, FString& Out)
		{
			const FDreamCityFitNode& Node = Fit.Nodes[Index];
			FString Repeat;
			switch (Node.Repeat)
			{
			case EDreamCityFitRepeat::ZeroOrMore:
				Repeat = TEXT("*");
				break;
			case EDreamCityFitRepeat::OneOrMore:
				Repeat = TEXT("+");
				break;
			case EDreamCityFitRepeat::Count:
				Repeat = Node.Count == 1 ? FString() : FString::FromInt(Node.Count);
				break;
			default:
				break;
			}
			if (Node.Kind == EDreamCityFitNodeKind::Symbol)
			{
				const FString Name = Fit.Symbols[Node.Symbol].ToString();
				Out += bTop || !Repeat.IsEmpty() ? TEXT("[") + Name + TEXT("]") + Repeat : Name;
				return;
			}
			if (Index == 0)
			{
				for (int32 Child = 0; Child < Node.NumChildren; ++Child)
				{
					PrintFit(Fit, Node.FirstChild + Child, true, Out);
				}
				return;
			}
			Out += Node.Kind == EDreamCityFitNodeKind::Sequence ? TEXT("[") : Node.Kind == EDreamCityFitNodeKind::Priority ? TEXT("<") : TEXT("{");
			for (int32 Child = 0; Child < Node.NumChildren; ++Child)
			{
				if (Child > 0)
				{
					Out += TEXT(", ");
				}
				PrintFit(Fit, Node.FirstChild + Child, false, Out);
				if (Node.Kind == EDreamCityFitNodeKind::Choice)
				{
					Out += TEXT(": ") + WeightText(Fit.Nodes[Node.FirstChild + Child].Weight);
				}
			}
			Out += Node.Kind == EDreamCityFitNodeKind::Sequence ? TEXT("]") : Node.Kind == EDreamCityFitNodeKind::Priority ? TEXT(">") : TEXT("}");
			Out += Repeat;
		}

		/** Whether Name can be a grammar's symbol and a fit string's: a letter or '_', then letters, digits and '_'. */
		bool IsSymbol(const FStringView Name)
		{
			return DreamCity::Dck::IsName(Name);
		}

		// -------------------------------------------------------------- writing

		/** A length as .dck and .dcg files write it, to a hundredth of a millimetre: "325cm", "0.5cm", "0". */
		FString Length(const double Centimetres)
		{
			const double Rounded = FMath::RoundToDouble(Centimetres * 1000.0) / 1000.0;
			if (Rounded == 0.0)
			{
				return TEXT("0");
			}
			FString Text = FString::Printf(TEXT("%.3f"), Rounded);
			while (Text.EndsWith(TEXT("0")))
			{
				Text.LeftChopInline(1);
			}
			Text.RemoveFromEnd(TEXT("."));
			return Text + TEXT("cm");
		}

		/** Metres for a comment: "30.525 m". */
		FString Metres(const double Centimetres)
		{
			FString Text = FString::Printf(TEXT("%.3f"), FMath::RoundToDouble(Centimetres * 10.0) / 1000.0);
			while (Text.EndsWith(TEXT("0")))
			{
				Text.LeftChopInline(1);
			}
			Text.RemoveFromEnd(TEXT("."));
			return Text + TEXT(" m");
		}

		/** The asset's own name: "/A/RULE_X.RULE_X" is "RULE_X". */
		FString AssetName(const FString& Path)
		{
			int32 Index = INDEX_NONE;
			FString Name = Path;
			if (Name.FindLastChar(TEXT('.'), Index) || Name.FindLastChar(TEXT('/'), Index))
			{
				Name.RightChopInline(Index + 1);
			}
			return Name;
		}

		FString VectorText(const FVector& Vector)
		{
			return FString::Printf(TEXT("(%s, %s, %s)"), *Length(Vector.X), *Length(Vector.Y), *Length(Vector.Z));
		}

		FVector AxisVector(const EAxis::Type Axis)
		{
			return Axis == EAxis::Y ? FVector::YAxisVector : Axis == EAxis::Z ? FVector::ZAxisVector : FVector::XAxisVector;
		}

		const TCHAR* AxisName(const EAxis::Type Axis)
		{
			return Axis == EAxis::Y ? TEXT("Y") : Axis == EAxis::Z ? TEXT("Z") : TEXT("X");
		}

		/** How far down the list of City Sample's outside corners a module's symbol is -- C_E, else C_CE -- or none. */
		int32 OutsideCornerRank(const FString& Symbol)
		{
			if (Symbol.Equals(TEXT("C_E"), ESearchCase::IgnoreCase))
			{
				return 0;
			}
			return Symbol.Equals(TEXT("C_CE"), ESearchCase::IgnoreCase) ? 1 : INDEX_NONE;
		}

		/** The same of its inside corners: C_I, else C_CI. */
		int32 InsideCornerRank(const FString& Symbol)
		{
			if (Symbol.Equals(TEXT("C_I"), ESearchCase::IgnoreCase))
			{
				return 0;
			}
			return Symbol.Equals(TEXT("C_CI"), ESearchCase::IgnoreCase) ? 1 : INDEX_NONE;
		}

		/** One slot of the kit: a mesh as one or more modules place it. */
		struct FKitSlot
		{
			FString Name;
			FString Mesh;
			bool bFound = false;
			double Length = 0;
			double Height = 0;
			FVector Pivot = FVector::ZeroVector;
			/** "Y", "-Y": the mesh's axis along the face; empty for the default, X. */
			FString Forward;
			/** Its modules, by level: "L01: W1, WS1". */
			TArray<TPair<FString, TArray<FString>>> Uses;
		};

		/** A grammar rule as written: symbol, its arguments and its tail. */
		struct FRuleLine
		{
			FString Symbol;
			FString Arguments;
			FString Tail;
			/** A level's first corner where its face begins at an inside corner: written as a rule of its own before this
			 *  one, taking the arguments, when edge.start_turn < 0deg. */
			FString InsideTail;
		};

		/** One level's rules: the level's own, then its modules'. */
		struct FLevelBlock
		{
			TArray<FRuleLine> Splits;
			TArray<FRuleLine> Terminals;
			TArray<FString> Comments;
		};

		void AppendAligned(FString& Out, const TArray<FRuleLine>& Lines, const FString& Break)
		{
			int32 SymbolWidth = 0;
			int32 HeadWidth = 0;
			for (const FRuleLine& Line : Lines)
			{
				SymbolWidth = FMath::Max(SymbolWidth, Line.Symbol.Len());
			}
			for (const FRuleLine& Line : Lines)
			{
				const int32 Pad = Line.Arguments.IsEmpty() ? 0 : SymbolWidth - Line.Symbol.Len();
				HeadWidth = FMath::Max(HeadWidth, Line.Symbol.Len() + Pad + Line.Arguments.Len());
			}
			for (const FRuleLine& Line : Lines)
			{
				FString Head = Line.Symbol;
				if (!Line.Arguments.IsEmpty())
				{
					Head += FString::ChrN(SymbolWidth - Line.Symbol.Len(), TEXT(' ')) + Line.Arguments;
				}
				if (!Line.InsideTail.IsEmpty())
				{
					// The inside corner first, then the rule for every other: the arguments are the first's.
					Out += TEXT("    ") + Head + TEXT(" when edge.start_turn < 0deg -> ") + Line.InsideTail + Break;
					Head = Line.Symbol;
				}
				Out += TEXT("    ") + Head + FString::ChrN(FMath::Max(HeadWidth - Head.Len(), 0), TEXT(' ')) + TEXT(" -> ") + Line.Tail + Break;
			}
		}

		/**
		 * A comment broken at spaces into lines of at most 120 characters, a word longer than that alone on its line:
		 * each line is Indent and Marker ("//", "///"), the first then Bullet ("- ") and the rest as many spaces.
		 */
		void AppendComment(FString& Out, const FString& Indent, const TCHAR* Marker, const TCHAR* Bullet, const FString& Text, const FString& Break)
		{
			constexpr int32 Width = 120;
			const FString First = Indent + Marker + TEXT(" ") + Bullet;
			const FString Rest = Indent + Marker + TEXT(" ") + FString::ChrN(FCString::Strlen(Bullet), TEXT(' '));
			TArray<FString> Words;
			Text.ParseIntoArrayWS(Words);
			FString Line = First;
			int32 Start = First.Len();
			for (const FString& Word : Words)
			{
				if (Line.Len() > Start && Line.Len() + 1 + Word.Len() > Width)
				{
					Out += Line + Break;
					Line = Rest;
					Start = Rest.Len();
				}
				Line += (Line.Len() > Start ? TEXT(" ") : TEXT("")) + Word;
			}
			Out += Line + Break;
		}

		/** Finds by symbol as UE does, without case. */
		template <typename ElementType>
		int32 FindBySymbol(const TArray<ElementType>& Elements, const FString& Symbol)
		{
			return Elements.IndexOfByPredicate([&Symbol](const ElementType& Element) { return Element.Symbol.Equals(Symbol, ESearchCase::IgnoreCase); });
		}
	}

	bool TranslateFitString(const FStringView Source, const TFunctionRef<FString(const FString&)> Rename, FFitString& Out, FString& OutError)
	{
		Out = FFitString();
		TArray<FUeNode> Nodes;
		if (!ParseUe(Source, Nodes, Out.Notes, OutError))
		{
			return false;
		}
		Prune(Nodes, 0, Out.Notes);
		if (Nodes[0].Children.IsEmpty())
		{
			OutError = TEXT("the fit string places nothing");
			return false;
		}

		// The symbols, in order, each renamed into one a .dcg can write.
		TArray<int32> Literals;
		TFunction<void(int32)> Collect = [&Nodes, &Literals, &Collect](const int32 Index)
		{
			if (Nodes[Index].Kind == EUeKind::Literal)
			{
				Literals.Add(Index);
			}
			for (const int32 Child : Nodes[Index].Children)
			{
				Collect(Child);
			}
		};
		Collect(0);
		for (const int32 Literal : Literals)
		{
			const FString& Symbol = Nodes[Literal].Symbol;
			const FString Renamed = Rename(Symbol);
			if (!IsSymbol(Renamed))
			{
				OutError = FString::Printf(TEXT("%s cannot be a symbol here: a letter or '_', then letters, digits and '_'"), *Symbol);
				return false;
			}
			if (!Out.Symbols.ContainsByPredicate([&Symbol](const FString& Seen) { return Seen.Equals(Symbol, ESearchCase::IgnoreCase); }))
			{
				Out.Symbols.Add(Symbol);
			}
		}

		FString Canonical;
		PrintUe(Nodes, 0, true, Rename, Canonical);

		// As written, symbols renamed, when the fitter reads that as UE does.
		FString AsWritten;
		int32 From = 0;
		TArray<int32> InSource = Literals;
		InSource.Sort([&Nodes](const int32 A, const int32 B) { return Nodes[A].Start < Nodes[B].Start; });
		for (const int32 Literal : InSource)
		{
			AsWritten += Source.Mid(From, Nodes[Literal].Start - From);
			AsWritten += Rename(Nodes[Literal].Symbol);
			From = Nodes[Literal].End;
		}
		AsWritten += Source.Mid(From);
		FDreamCityFitString Fit;
		FString FitError;
		int32 FitOffset = 0;
		FString Reread;
		if (DreamCity::Fit::Parse(AsWritten, Fit, FitError, FitOffset))
		{
			PrintFit(Fit, 0, true, Reread);
		}
		Out.Text = Reread.Equals(Canonical, ESearchCase::CaseSensitive) ? AsWritten.TrimStartAndEnd() : Canonical;
		return true;
	}

	FString GuessSlotName(const FStringView Mesh)
	{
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

		TArray<FString> Words;
		FString(Name).ParseIntoArray(Words, TEXT("_"));
		const auto IsDigits = [](const FStringView Text)
		{
			if (Text.IsEmpty())
			{
				return false;
			}
			for (const TCHAR Character : Text)
			{
				if (!FChar::IsDigit(Character))
				{
					return false;
				}
			}
			return true;
		};
		// A level part, "L01"; a LOD part, "N1" or "LOD0".
		const auto IsLevel = [&IsDigits](const FString& Word) { return Word.Len() > 1 && (Word[0] == TEXT('L') || Word[0] == TEXT('l')) && IsDigits(FStringView(Word).Mid(1)); };
		const auto IsLod = [&IsDigits](const FString& Word)
		{
			return (Word.Len() > 1 && (Word[0] == TEXT('N') || Word[0] == TEXT('n')) && IsDigits(FStringView(Word).Mid(1)))
				|| (Word.StartsWith(TEXT("LOD"), ESearchCase::IgnoreCase) && (Word.Len() == 3 || IsDigits(FStringView(Word).Mid(3))));
		};

		if (Words.Num() > 1 && (Words[0].Equals(TEXT("SM"), ESearchCase::IgnoreCase) || Words[0].Equals(TEXT("S"), ESearchCase::IgnoreCase)))
		{
			Words.RemoveAt(0);
		}
		if (Words.Num() > 1 && IsLod(Words.Last()))
		{
			Words.Pop();
		}
		const int32 Level = Words.FindLastByPredicate(IsLevel);
		if (Level != INDEX_NONE)
		{
			// What follows the level, but the variant after it: "A" in SM_BLDG_CHA_L01_A_Wall_01. A name that ends in its
			// level keeps what comes before it.
			TArray<FString> After(Words.GetData() + Level + 1, Words.Num() - Level - 1);
			if (After.Num() > 1 && After[0].Len() == 1 && FChar::IsAlpha(After[0][0]))
			{
				After.RemoveAt(0);
			}
			if (After.IsEmpty())
			{
				Words.SetNum(Level);
			}
			else
			{
				Words = MoveTemp(After);
			}
		}

		FString Out;
		for (const FString& Word : Words)
		{
			FString Clean;
			for (const TCHAR Character : Word)
			{
				if (FChar::IsAlnum(Character) && Character < 128)
				{
					Clean.AppendChar(Character);
				}
			}
			if (!Clean.IsEmpty())
			{
				Out += (Out.IsEmpty() ? TEXT("") : TEXT("_")) + Clean;
			}
		}
		return Out;
	}

	namespace
	{
		// -------------------------------------------------------------- street profiles

		/** Symbol as a .dcg can write it: its letters, digits and '_', every other character a '_'. */
		FString SymbolOf(const FString& Symbol)
		{
			FString Out;
			for (const TCHAR Character : Symbol)
			{
				Out.AppendChar(FChar::IsAlnum(Character) || Character == TEXT('_') ? Character : TEXT('_'));
			}
			return Out;
		}

		/** A signed axis as a .dck writes it: "X", "-Y". */
		FString SignedAxis(const FVector& Axis)
		{
			const TCHAR* Name = FMath::Abs(Axis.X) > 0.5 ? TEXT("X") : FMath::Abs(Axis.Y) > 0.5 ? TEXT("Y") : TEXT("Z");
			return FString::Printf(TEXT("%s%s"), Axis.X + Axis.Y + Axis.Z < 0.0 ? TEXT("-") : TEXT(""), Name);
		}

		/** A number as a .dcg writes a share: "0.84". */
		FString Share(const double Value)
		{
			FString Text = FString::Printf(TEXT("%.4f"), FMath::RoundToDouble(Value * 10000.0) / 10000.0);
			while (Text.EndsWith(TEXT("0")))
			{
				Text.LeftChopInline(1);
			}
			Text.RemoveFromEnd(TEXT("."));
			return Text == TEXT("-0") ? TEXT("0") : Text;
		}

		/**
		 * What a profile's kit names a mesh's slot: as GuessSlotName says, or where that is a single word of small letters and
		 * digits -- a scanned asset's, "uh4ocfafa_LOD0" -- the name of the folder the mesh is in, "Fire_Hydrant_02".
		 */
		FString ProfileSlotName(const FString& Mesh)
		{
			const FString Guess = SymbolOf(GuessSlotName(Mesh));
			const bool bWord = !Guess.IsEmpty() && !Guess.Contains(TEXT("_")) && Guess.ToLower().Equals(Guess, ESearchCase::CaseSensitive);
			TArray<FString> Folders;
			Mesh.ParseIntoArray(Folders, TEXT("/"));
			if (bWord && Folders.Num() >= 2)
			{
				const FString Folder = SymbolOf(Folders[Folders.Num() - 2]);
				if (!Folder.IsEmpty() && FChar::IsAlpha(Folder[0]) && !Folder.Equals(TEXT("Mesh"), ESearchCase::IgnoreCase) && !Folder.Equals(TEXT("Meshes"), ESearchCase::IgnoreCase))
				{
					return Folder;
				}
			}
			return Guess;
		}

		/** One slot of a profile's kit: a mesh as one or more modules place it, in a road's section's axes -- X across, Y
		 *  along, Z up. */
		struct FProfileSlot
		{
			FString Name;
			FString Mesh;
			bool bFound = false;
			/** Across, along and up; up below 0 leaves it to the mesh's bounds. */
			FVector Size = FVector::ZeroVector;
			FVector Pivot = FVector::ZeroVector;
			FString Forward;
			FString Up;
			/** Its modules, by the rule that places them: "Right_Sidewalk_R2: A". */
			TArray<TPair<FString, TArray<FString>>> Uses;
		};

		/** Whether a slot holds a curb: one of its rules named for one, as City Sample's are. */
		bool HoldsCurb(const FDreamCitySgdDefinition& Definition, const FDreamCitySgdSlot& Slot)
		{
			return Slot.Rules.ContainsByPredicate([&Definition](const int32 Rule)
			{
				return Definition.Rules.IsValidIndex(Rule) && AssetName(Definition.Rules[Rule].Path).Contains(TEXT("Curb"), ESearchCase::IgnoreCase);
			});
		}

		FDreamCitySgdImport WriteProfile(const FDreamCitySgdDefinition& Definition, const FStringView KitPackage, const FStringView ProfileName, const FString& Break,
			const EDreamCitySgdPart Asked)
		{
			FDreamCitySgdImport Import;
			Import.bProfile = true;
			const FString Source = AssetName(Definition.Path);
			const auto Fail = [&Import](const FString& Error)
			{
				Import.Errors.Add(Error);
			};
			if (!IsSymbol(ProfileName))
			{
				Fail(FString::Printf(TEXT("%.*s cannot name a profile: a letter or '_', then letters, digits and '_'"), ProfileName.Len(), ProfileName.GetData()));
				return Import;
			}
			for (int32 Slot = 0; Slot < Definition.Slots.Num(); ++Slot)
			{
				if (FindBySymbol(Definition.Slots, Definition.Slots[Slot].Symbol) != Slot)
				{
					Fail(FString::Printf(TEXT("%s has two slots %s"), *Source, *Definition.Slots[Slot].Symbol));
				}
			}

			// The slots across, as the main grammar lays them, or each once.
			const FString Main = Definition.bUseGrammar ? Definition.MainGrammar
				: FString::JoinBy(Definition.Slots, TEXT(", "), [](const FDreamCitySgdSlot& Slot) { return Slot.Symbol; });
			FFitString Row;
			FString Error;
			if (Main.TrimStartAndEnd().IsEmpty())
			{
				Fail(FString::Printf(TEXT("%s has no main grammar and no slots to lay"), *Source));
			}
			else if (!TranslateFitString(Main, [](const FString& Symbol) { return TEXT("Road_") + SymbolOf(Symbol); }, Row, Error))
			{
				Fail(FString::Printf(TEXT("%s's main grammar: %s"), *Source, *Error));
			}
			TArray<int32> Laid;
			for (const FString& Symbol : Row.Symbols)
			{
				const int32 Slot = FindBySymbol(Definition.Slots, Symbol);
				if (Slot == INDEX_NONE)
				{
					Fail(FString::Printf(TEXT("%s's main grammar names %s, and no slot is called that"), *Source, *Symbol));
					continue;
				}
				Laid.AddUnique(Slot);
			}
			if (!Import.IsValid())
			{
				return Import;
			}
			for (const FString& Note : Row.Notes)
			{
				Import.LeftOut.Add(FString::Printf(TEXT("In the main grammar, %s."), *Note));
			}
			for (int32 Slot = 0; Slot < Definition.Slots.Num(); ++Slot)
			{
				if (!Laid.Contains(Slot))
				{
					Import.LeftOut.Add(FString::Printf(TEXT("Slot %s is not in the main grammar: it is left out, with its rules."), *Definition.Slots[Slot].Symbol));
				}
			}

			const bool bSidewalk = Asked == EDreamCitySgdPart::Sidewalk
				|| (Asked == EDreamCitySgdPart::Auto && Laid.ContainsByPredicate([&Definition](const int32 Slot) { return HoldsCurb(Definition, Definition.Slots[Slot]); }));
			Import.Part = bSidewalk ? EDreamCitySgdPart::Sidewalk : EDreamCitySgdPart::Road;

			// A sidewalk's slots from the street line to the kerb: as the definition lists them where it runs its spline
			// reversed, the other way round where not; those past the last that holds a curb lie on the carriageway.
			const bool bFlipped = bSidewalk && !Definition.bReverseSpline;
			TArray<int32> Across = Laid;
			if (bSidewalk)
			{
				const bool bPlain = !Main.Contains(TEXT("*")) && !Main.Contains(TEXT("+")) && !Main.Contains(TEXT("{")) && !Main.Contains(TEXT("<"))
					&& Laid.Num() == Row.Symbols.Num();
				if (!bPlain)
				{
					Fail(FString::Printf(TEXT("%s's main grammar, %s, is not a plain row of slots each once, which a sidewalk is laid across as"), *Source, *Main));
					return Import;
				}
				if (bFlipped)
				{
					Algo::Reverse(Across);
				}
				int32 Kerb = Across.Num() - 1;
				for (int32 Index = Across.Num() - 1; Index >= 0; --Index)
				{
					if (HoldsCurb(Definition, Definition.Slots[Across[Index]]))
					{
						Kerb = Index;
						break;
					}
				}
				for (int32 Index = Kerb + 1; Index < Across.Num(); ++Index)
				{
					Import.LeftOut.Add(FString::Printf(TEXT("Slot %s lies past the kerb, on the carriageway, and is left out with its rules: DreamCity lays its own parking and parks its own cars."),
						*Definition.Slots[Across[Index]].Symbol));
				}
				Across.SetNum(Kerb + 1);
			}
			// The widest of a sidewalk's slots takes up what its width leaves over where none says it does.
			int32 Widest = INDEX_NONE;
			if (bSidewalk && !Across.ContainsByPredicate([&Definition](const int32 Slot) { return Definition.Slots[Slot].bScalable; }))
			{
				for (const int32 Slot : Across)
				{
					Widest = Widest == INDEX_NONE || Definition.Slots[Slot].Size > Definition.Slots[Widest].Size ? Slot : Widest;
				}
				Import.LeftOut.Add(FString::Printf(TEXT("No slot of the sidewalk is scalable: %s, the widest, takes up what the sidewalk's width leaves over."),
					*Definition.Slots[Widest].Symbol));
			}
			// What the heights are measured from: the sidewalk's top, the highest of its slots, or the carriageway, its lowest.
			double Ground = bSidewalk ? TNumericLimits<double>::Lowest() : TNumericLimits<double>::Max();
			for (const int32 Slot : Across)
			{
				Ground = bSidewalk ? FMath::Max(Ground, Definition.Slots[Slot].Offset.Z) : FMath::Min(Ground, Definition.Slots[Slot].Offset.Z);
			}

			struct FSide
			{
				const TCHAR* Prefix;
				bool bLeft;
			};
			const TArray<FSide> Sides = bSidewalk ? TArray<FSide>{ { TEXT("Right"), false }, { TEXT("Left"), true } } : TArray<FSide>{ { TEXT("Road"), false } };
			const TArray<FString> Own = { TEXT("Section"), TEXT("Road"), TEXT("RightWalk"), TEXT("LeftWalk") };
			TSet<FString> Symbols;
			Symbols.Append(Own);
			TArray<FProfileSlot> Kit;
			TMap<FString, int32> KitByKey;
			TSet<FString> KitNames;
			TArray<FLevelBlock> Blocks;
			TArray<FString> RulesSaid;
			TArray<FString> Walk[2];
			bool bPropsUnmeasured = false;
			for (const FSide& Side : Sides)
			{
				for (const int32 SlotIndex : Across)
				{
					const FDreamCitySgdSlot& Slot = Definition.Slots[SlotIndex];
					if (Slot.Size <= 0.0)
					{
						Fail(FString::Printf(TEXT("%s's slot %s has no width"), *Source, *Slot.Symbol));
						continue;
					}
					if (Slot.bCorner && !Side.bLeft)
					{
						Import.LeftOut.Add(FString::Printf(TEXT("%s is a corner slot, laid along the road as any other: its corners are a corner profile's to dress."), *Slot.Symbol));
					}
					const FString Cell = FString::Printf(TEXT("%s_%s"), Side.Prefix, *SymbolOf(Slot.Symbol));
					if (Symbols.Contains(Cell))
					{
						Fail(FString::Printf(TEXT("%s would be written twice"), *Cell));
						continue;
					}
					Symbols.Add(Cell);
					Walk[Side.bLeft ? 1 : 0].Add(Cell);
					++Import.Levels;
					// Laid the other way from the definition's, its pieces mirrored and their places across their slot too.
					const bool bTurned = bFlipped != Side.bLeft;
					const bool bMirror = bTurned != Slot.bMirror;
					const double Rise = Slot.Offset.Z - Ground;

					FLevelBlock& Block = Blocks.AddDefaulted_GetRef();
					FRuleLine& Level = Block.Splits.AddDefaulted_GetRef();
					Level.Symbol = Cell;
					Level.Arguments = FString::Printf(TEXT("(Size = %s%s)"), *Length(Slot.Size), Slot.bScalable || SlotIndex == Widest ? TEXT(", Scalable") : TEXT(""));
					Level.Tail = TEXT("nil");
					TArray<FString> Successors;
					TArray<FRuleLine> Parts;
					for (int32 Part = 0; Part < Slot.Rules.Num(); ++Part)
					{
						if (!Definition.Rules.IsValidIndex(Slot.Rules[Part]))
						{
							Fail(FString::Printf(TEXT("%s's slot %s names a rule that is not there"), *Source, *Slot.Symbol));
							continue;
						}
						const FDreamCitySgdRule& Rule = Definition.Rules[Slot.Rules[Part]];
						const FString RuleName = AssetName(Rule.Path);
						const FString Prefix = Slot.Rules.Num() > 1 ? FString::Printf(TEXT("%s_R%d"), *Cell, Part + 1) : Cell;
						const auto Rename = [&Prefix](const FString& Symbol) { return Prefix + TEXT("_") + SymbolOf(Symbol); };
						const FString& String = Rule.bOverrideGrammar ? Rule.Grammar : Definition.RuleGrammar;
						FFitString Along;
						if (String.TrimStartAndEnd().IsEmpty())
						{
							Fail(FString::Printf(TEXT("%s has no grammar%s"), *RuleName, Rule.bOverrideGrammar ? TEXT("") : TEXT(", and the definition no rule grammar")));
							continue;
						}
						if (!TranslateFitString(String, Rename, Along, Error))
						{
							Fail(FString::Printf(TEXT("%s's grammar: %s"), *RuleName, *Error));
							continue;
						}
						if (Slot.Rules.Num() > 1)
						{
							Successors.Add(Prefix);
							Parts.Add({ Prefix, FString(), FString::Printf(TEXT("split(Y) \"%s\""), *Along.Text) });
						}
						else
						{
							Level.Tail = FString::Printf(TEXT("split(Y) \"%s\""), *Along.Text);
						}
						const bool bSay = !RulesSaid.Contains(RuleName);
						RulesSaid.AddUnique(RuleName);
						if (bSay)
						{
							for (const FString& Note : Along.Notes)
							{
								Import.LeftOut.Add(FString::Printf(TEXT("In %s's grammar, %s."), *RuleName, *Note));
							}
							TArray<FString> Extras;
							if (Rule.bUseUpVector)
							{
								Extras.Add(TEXT("up vector"));
							}
							if (!Rule.RandomPosition.IsNearlyZero() || !Rule.RandomRotation.IsNearlyZero() || !Rule.RandomScale.IsNearlyZero())
							{
								Extras.Add(TEXT("random ranges"));
							}
							if (Rule.bSplineMesh)
							{
								Extras.Add(TEXT("spline meshes"));
							}
							if (!Extras.IsEmpty())
							{
								Import.LeftOut.Add(FString::Printf(TEXT("%s's %s %s left out."), *RuleName, *FString::Join(Extras, TEXT(", ")), Extras.Num() > 1 ? TEXT("are") : TEXT("is")));
							}
						}

						// The modules: a kit slot for each mesh, and a terminal for each symbol the string names.
						TArray<FString> Seen;
						for (const FDreamCitySgdModule& Module : Rule.Modules)
						{
							if (Seen.ContainsByPredicate([&Module](const FString& Symbol) { return Symbol.Equals(Module.Symbol, ESearchCase::IgnoreCase); }))
							{
								continue;
							}
							Seen.Add(Module.Symbol);
							const bool bInString = Along.Symbols.ContainsByPredicate([&Module](const FString& Symbol) { return Symbol.Equals(Module.Symbol, ESearchCase::IgnoreCase); });
							if (!bInString)
							{
								continue;
							}
							// Along the road and across it, in the mesh's axes: across is the one that, with up, makes along.
							const FVector AlongAxis = AxisVector(Module.ForwardAxis) * (Module.bFlipForward ? -1.0 : 1.0);
							const FVector AcrossAxis = FVector::CrossProduct(AlongAxis, FVector::ZAxisVector);
							double ModuleLength = Module.Size;
							double Centre = -FVector::DotProduct(Module.PivotOffset, AlongAxis);
							if (Module.bGuessSize || (Module.bGuessPivotOffset && !Module.Mesh.IsEmpty()))
							{
								if (!Module.bMeshFound)
								{
									Fail(FString::Printf(TEXT("%s's module %s is measured from its mesh, which is not in the project"), *RuleName, *Module.Symbol));
									continue;
								}
								const double A = FVector::DotProduct(Module.Bounds.Min, AlongAxis);
								const double B = FVector::DotProduct(Module.Bounds.Max, AlongAxis);
								ModuleLength = Module.bGuessSize ? FMath::Abs(B - A) : ModuleLength;
								Centre = Module.bGuessPivotOffset ? (A + B) * 0.5 : Centre;
							}
							if (ModuleLength <= 0.0)
							{
								Fail(FString::Printf(TEXT("%s's module %s has no length"), *RuleName, *Module.Symbol));
								continue;
							}
							FRuleLine Terminal;
							Terminal.Symbol = Rename(Module.Symbol);
							Terminal.Arguments = FString::Printf(TEXT("(Size = %s%s)"), *Length(ModuleLength), Module.bScalable ? TEXT(", Scalable") : TEXT(""));
							if (Module.Mesh.IsEmpty())
							{
								Terminal.Tail = TEXT("nil");
								Block.Terminals.Add(MoveTemp(Terminal));
								continue;
							}
							if (Module.ForwardAxis == EAxis::Z)
							{
								Fail(FString::Printf(TEXT("%s's module %s is modelled along Z, and what a road's section lays stands on Z"), *RuleName, *Module.Symbol));
								continue;
							}
							// Its own size, scaled as the rule says, where its mesh is in the project; else, standing in, the slot's
							// width and the module's length.
							FProfileSlot Candidate;
							Candidate.Mesh = Module.Mesh;
							Candidate.bFound = Module.bMeshFound && Module.Bounds.IsValid;
							const FVector Scale = Rule.Scale;
							const FVector Min = Candidate.bFound ? Module.Bounds.Min * Scale : FVector::ZeroVector;
							const FVector Max = Candidate.bFound ? Module.Bounds.Max * Scale : FVector::ZeroVector;
							const double Width = Candidate.bFound ? FMath::Abs(FVector::DotProduct(Max - Min, AcrossAxis)) : Slot.Size;
							const double Long = Candidate.bFound ? FMath::Abs(FVector::DotProduct(Max - Min, AlongAxis)) : ModuleLength;
							const double Tall = Candidate.bFound ? FMath::Abs(Max.Z - Min.Z) : -1.0;
							// Where the module puts the mesh's origin: Place of the way across its slot and the pivot offset from
							// there, at the middle of its length.
							const double Place = Rule.PositionOnSlot;
							const double Off = FVector::DotProduct(Module.PivotOffset, AcrossAxis);
							const bool bFill = Module.bScalable;
							Candidate.Size = bFill ? FVector(Slot.Size, ModuleLength, Tall) : FVector(Width, Long, Tall);
							bPropsUnmeasured |= !bFill && !Candidate.bFound;
							Candidate.Pivot = FVector((bFill ? Slot.Size : Width) * Place + Off, ModuleLength * 0.5 - Centre, Module.PivotOffset.Z);
							Candidate.Forward = SignedAxis(AcrossAxis);
							Candidate.Up = SignedAxis(AlongAxis);
							const FString Key = FString::Printf(TEXT("%s|%s|%s|%s|%s"), *Candidate.Mesh, *VectorText(Candidate.Size), *VectorText(Candidate.Pivot), *Candidate.Forward, *Candidate.Up);
							int32 KitIndex = INDEX_NONE;
							if (const int32* Found = KitByKey.Find(Key))
							{
								KitIndex = *Found;
							}
							else
							{
								const FString Guess = ProfileSlotName(Candidate.Mesh);
								FString Name = Guess.IsEmpty() || !FChar::IsAlpha(Guess[0]) ? SymbolOf(Slot.Symbol) + TEXT("_") + SymbolOf(Module.Symbol) : Guess;
								const FString Stem = Name;
								for (int32 Suffix = 2; KitNames.Contains(Name); ++Suffix)
								{
									Name = FString::Printf(TEXT("%s_%d"), *Stem, Suffix);
								}
								if (!DreamCity::Dck::IsName(Name))
								{
									Fail(FString::Printf(TEXT("%s's module %s would name a kit slot %s, which a .dck cannot write"), *RuleName, *Module.Symbol, *Name));
									continue;
								}
								KitNames.Add(Name);
								Candidate.Name = Name;
								KitIndex = Kit.Add(MoveTemp(Candidate));
								KitByKey.Add(Key, KitIndex);
							}
							FProfileSlot& KitSlot = Kit[KitIndex];
							TPair<FString, TArray<FString>>* Use = KitSlot.Uses.FindByPredicate([&Prefix](const TPair<FString, TArray<FString>>& Each) { return Each.Key == Prefix; });
							(Use ? *Use : KitSlot.Uses.Emplace_GetRef(Prefix, TArray<FString>())).Value.AddUnique(Module.Symbol);

							// Laid the other way, across the slot from its other side; its offsets as the rule says, over its slot's height.
							const FVector Offset((bTurned ? -1.0 : 1.0) * Rule.PositionOffset.Y, Rule.PositionOffset.X, Rise + Rule.PositionOffset.Z);
							FString Tail = FString::Printf(TEXT("mesh(Kit.%s"), *KitSlot.Name);
							Tail += bFill ? TEXT(", Fit = Deform") : FString::Printf(TEXT(", Fit = None, Place = %s"), *Share(bMirror ? 1.0 - Place : Place));
							Tail += bMirror ? TEXT(", Mirror = true") : TEXT("");
							Tail += Offset.IsNearlyZero() ? FString() : FString::Printf(TEXT(", Offset = %s"), *VectorText(Offset));
							Terminal.Tail = Tail + TEXT(")");
							Block.Terminals.Add(MoveTemp(Terminal));
						}
						for (const FString& Symbol : Along.Symbols)
						{
							if (!Seen.ContainsByPredicate([&Symbol](const FString& Each) { return Each.Equals(Symbol, ESearchCase::IgnoreCase); }))
							{
								Fail(FString::Printf(TEXT("%s's grammar names %s, and no module of it is called that"), *RuleName, *Symbol));
							}
						}
						Block.Comments.AddUnique(RuleName);
					}
					if (!Successors.IsEmpty())
					{
						Level.Tail = FString::Join(Successors, TEXT(" "));
					}
					Block.Splits.Append(MoveTemp(Parts));
				}
			}
			for (const FLevelBlock& Block : Blocks)
			{
				for (const FRuleLine& Line : Block.Splits)
				{
					if (Line.Symbol != Block.Splits[0].Symbol && Symbols.Contains(Line.Symbol))
					{
						Fail(FString::Printf(TEXT("%s would be written twice"), *Line.Symbol));
					}
					Symbols.Add(Line.Symbol);
				}
				for (const FRuleLine& Line : Block.Terminals)
				{
					if (Symbols.Contains(Line.Symbol))
					{
						Fail(FString::Printf(TEXT("%s would be written twice"), *Line.Symbol));
					}
					Symbols.Add(Line.Symbol);
				}
			}
			if (!Import.IsValid())
			{
				return Import;
			}
			if (Definition.bReverseSpline && !bSidewalk)
			{
				Import.LeftOut.Add(TEXT("The definition runs its spline reversed: here the carriageway is laid across from its right as the main grammar runs."));
			}
			if (bPropsUnmeasured)
			{
				Import.LeftOut.Add(TEXT("Some pieces' meshes are not in the project: their kit slots stand in with their slot's width and their module's length. Run the import again once they are brought in, for the pieces' own sizes and their places across their slots."));
			}

			// The kit.
			{
				int32 Width = 0;
				for (const FProfileSlot& Slot : Kit)
				{
					Width = FMath::Max(Width, Slot.Name.Len());
				}
				FString& Out = Import.Kit;
				AppendComment(Out, FString(), TEXT("//"), TEXT(""), FString::Printf(TEXT("Imported from %s: a slot per mesh its slots' modules place, in a road's section's ")
					TEXT("axes -- X across, Y along, Z up. Size is the piece's own -- a strip's, its slot's width and its module's length -- or, where its mesh was not in the project, those standing in; ")
					TEXT("Pivot puts the mesh's origin where the module does. The meshes keep the license of the project they come from."), *Definition.Path), Break);
				Out += TEXT("kit ") + DreamCity::Dck::Quote(KitPackage) + Break + TEXT("{") + Break;
				for (const FProfileSlot& Slot : Kit)
				{
					const FString Uses = FString::JoinBy(Slot.Uses, TEXT("; "), [](const TPair<FString, TArray<FString>>& Use)
					{
						return Use.Key + TEXT(": ") + FString::Join(Use.Value, TEXT(", "));
					});
					const FString Size = Slot.Size.Z < 0.0 ? FString::Printf(TEXT("(%s, %s)"), *Length(Slot.Size.X), *Length(Slot.Size.Y)) : VectorText(Slot.Size);
					Out += TEXT("    /// ") + Uses + Break;
					Out += TEXT("    ") + Slot.Name + FString::ChrN(Width - Slot.Name.Len() + 1, TEXT(' ')) + FString::Printf(TEXT("{ Mesh = %s; Size = %s; Pivot = %s; Forward = %s; Up = %s; }"),
						*DreamCity::Dck::Quote(Slot.Mesh), *Size, *VectorText(Slot.Pivot), *Slot.Forward, *Slot.Up) + Break;
					if (!Slot.bFound)
					{
						Import.MissingMeshes.AddUnique(Slot.Mesh);
					}
				}
				Out += TEXT("}") + Break;
				Import.Slots = Kit.Num();
			}

			// The profile.
			{
				FString& Out = Import.Grammar;
				AppendComment(Out, FString(), TEXT("//"), TEXT(""), FString::Printf(TEXT("Imported from %s, a shape grammar definition, with its rules: its slots are laid ")
					TEXT("across %s and split along the road as their rules say. Module symbols carry their slot's and side's names; a module without a mesh is a gap."),
					*Definition.Path, bSidewalk ? TEXT("each sidewalk, from the street line to the kerb,") : TEXT("the carriageway as its main grammar says,")), Break);
				if (!Import.LeftOut.IsEmpty())
				{
					Out += TEXT("//") + Break + TEXT("// Left out:") + Break;
					for (const FString& Note : Import.LeftOut)
					{
						AppendComment(Out, FString(), TEXT("//"), TEXT("- "), Note, Break);
					}
				}
				if (!Definition.Description.TrimStartAndEnd().IsEmpty())
				{
					AppendComment(Out, FString(), TEXT("///"), TEXT(""), Definition.Description, Break);
				}
				Out += FString::Printf(TEXT("profile %.*s(Kit = %s"), ProfileName.Len(), ProfileName.GetData(), *DreamCity::Dck::Quote(KitPackage));
				if (!bSidewalk && Definition.MinimumSize > 0.0)
				{
					Out += TEXT(", MinWidth = ") + Length(Definition.MinimumSize);
				}
				Out += TEXT(")") + Break + TEXT("{") + Break;
				const auto Bracketed = [](const TArray<FString>& Cells)
				{
					return FString::JoinBy(Cells, TEXT(""), [](const FString& Cell) { return TEXT("[") + Cell + TEXT("]"); });
				};
				TArray<FString> LeftCells = Walk[1];
				Algo::Reverse(LeftCells);
				AppendAligned(Out, {
					{ TEXT("Section"), FString(), TEXT("split(X) \"[RightWalk][Road][LeftWalk]\"") },
					{ TEXT("RightWalk"), TEXT("(Size = road.sidewalk)"), bSidewalk ? FString::Printf(TEXT("split(X) \"%s\""), *Bracketed(Walk[0])) : TEXT("nil") },
					{ TEXT("Road"), TEXT("(Size = road.width, Scalable)"), bSidewalk ? TEXT("nil") : FString::Printf(TEXT("split(X) \"%s\""), *Row.Text) },
					{ TEXT("LeftWalk"), TEXT("(Size = road.sidewalk)"), bSidewalk ? FString::Printf(TEXT("split(X) \"%s\""), *Bracketed(LeftCells)) : TEXT("nil") },
				}, Break);
				Out += Break;
				AppendComment(Out, TEXT("    "), TEXT("//"), TEXT(""), bSidewalk
					? TEXT("Each slot of each sidewalk, split along the road by each of its rules; the left one's laid the other way round, mirrored.")
					: TEXT("Each slot across the carriageway, split along the road by each of its rules."), Break);
				TArray<FRuleLine> Cells;
				for (const FLevelBlock& Block : Blocks)
				{
					Cells.Append(Block.Splits);
				}
				AppendAligned(Out, Cells, Break);
				for (const FLevelBlock& Block : Blocks)
				{
					if (Block.Terminals.IsEmpty())
					{
						continue;
					}
					Out += Break;
					AppendComment(Out, TEXT("    "), TEXT("//"), TEXT(""), Block.Splits[0].Symbol + TEXT(": ") + FString::Join(Block.Comments, TEXT(", ")), Break);
					AppendAligned(Out, Block.Terminals, Break);
				}
				Out += TEXT("}") + Break;
			}
			return Import;
		}
	}

	FDreamCitySgdImport Write(const FDreamCitySgdDefinition& Definition, const FStringView KitPackage, const FStringView GrammarName, const FStringView LineBreak,
		const EDreamCitySgdPart Part)
	{
		FDreamCitySgdImport Import;
		const FString Break(LineBreak);
		const FString Source = AssetName(Definition.Path);
		const auto Fail = [&Import](const FString& Error)
		{
			Import.Errors.Add(Error);
		};

		// A road's cross-section is a street profile.
		if (Definition.Orientation == EDreamCitySgdOrientation::Horizontal)
		{
			return WriteProfile(Definition, KitPackage, GrammarName, Break, Part);
		}
		if (!IsSymbol(GrammarName))
		{
			Fail(FString::Printf(TEXT("%.*s cannot name a grammar: a letter or '_', then letters, digits and '_'"), GrammarName.Len(), GrammarName.GetData()));
			return Import;
		}

		// The rules this file writes itself; a slot of the same name would be a second definition.
		const TArray<FString> Own = { TEXT("Lot"), TEXT("Mass"), TEXT("Wall"), TEXT("Roof") };
		TSet<FString> Symbols;
		Symbols.Append(Own);

		// The levels: the main grammar, or every slot once.
		for (int32 Slot = 0; Slot < Definition.Slots.Num(); ++Slot)
		{
			const FString& Symbol = Definition.Slots[Slot].Symbol;
			if (FindBySymbol(Definition.Slots, Symbol) != Slot)
			{
				Fail(FString::Printf(TEXT("%s has two slots %s"), *Source, *Symbol));
			}
			else if (Own.Contains(Symbol))
			{
				Fail(FString::Printf(TEXT("%s's slot %s has the name of a rule the grammar writes itself"), *Source, *Symbol));
			}
		}
		FString Main = Definition.MainGrammar;
		if (!Definition.bUseGrammar)
		{
			Main = FString::JoinBy(Definition.Slots, TEXT(", "), [](const FDreamCitySgdSlot& Slot) { return Slot.Symbol; });
		}
		FFitString Stack;
		FString Error;
		if (Main.TrimStartAndEnd().IsEmpty())
		{
			Fail(FString::Printf(TEXT("%s has no main grammar and no slots to stack"), *Source));
		}
		else if (!TranslateFitString(Main, [](const FString& Symbol) { return Symbol; }, Stack, Error))
		{
			Fail(FString::Printf(TEXT("%s's main grammar: %s"), *Source, *Error));
		}
		if (!Import.IsValid())
		{
			return Import;
		}
		for (const FString& Note : Stack.Notes)
		{
			Import.LeftOut.Add(FString::Printf(TEXT("In the main grammar, %s."), *Note));
		}
		TArray<bool> Used;
		Used.SetNumZeroed(Definition.Slots.Num());
		for (const FString& Symbol : Stack.Symbols)
		{
			const int32 Slot = FindBySymbol(Definition.Slots, Symbol);
			if (Slot == INDEX_NONE)
			{
				Fail(FString::Printf(TEXT("%s's main grammar names %s, and no slot is called that"), *Source, *Symbol));
				continue;
			}
			Used[Slot] = true;
		}

		// The kit's slots, and each level's rules.
		TArray<FKitSlot> Kit;
		TMap<FString, int32> KitByKey;
		TSet<FString> KitNames;
		TArray<FLevelBlock> Blocks;
		TArray<FString> RulesUsed;
		for (int32 SlotIndex = 0; SlotIndex < Definition.Slots.Num(); ++SlotIndex)
		{
			const FDreamCitySgdSlot& Slot = Definition.Slots[SlotIndex];
			if (!Used[SlotIndex])
			{
				Import.LeftOut.Add(FString::Printf(TEXT("Slot %s is not in the main grammar: it is left out, with its rules."), *Slot.Symbol));
				continue;
			}
			if (!Slot.Offset.IsNearlyZero())
			{
				Import.LeftOut.Add(FString::Printf(TEXT("%s's offset %s is left out."), *Slot.Symbol, *VectorText(Slot.Offset)));
			}
			if (Slot.bCorner)
			{
				Import.LeftOut.Add(FString::Printf(TEXT("%s is a corner slot: corners are left to its strings' first and last modules."), *Slot.Symbol));
			}
			if (Slot.Size <= 0.0)
			{
				Fail(FString::Printf(TEXT("%s's slot %s has no height"), *Source, *Slot.Symbol));
				continue;
			}
			if (Slot.Rules.IsEmpty())
			{
				Fail(FString::Printf(TEXT("%s's slot %s names no rule"), *Source, *Slot.Symbol));
				continue;
			}
			Symbols.Add(Slot.Symbol);
			++Import.Levels;

			FLevelBlock& Block = Blocks.AddDefaulted_GetRef();
			FRuleLine& Level = Block.Splits.AddDefaulted_GetRef();
			Level.Symbol = Slot.Symbol;
			Level.Arguments = FString::Printf(TEXT("(Size = %s%s)"), *Length(Slot.Size), Slot.bScalable ? TEXT(", Scalable") : TEXT(""));

			TArray<FString> Successors;
			TArray<FRuleLine> Parts;
			for (int32 RuleIndex = 0; RuleIndex < Slot.Rules.Num(); ++RuleIndex)
			{
				if (!Definition.Rules.IsValidIndex(Slot.Rules[RuleIndex]))
				{
					Fail(FString::Printf(TEXT("%s's slot %s names a rule that is not there"), *Source, *Slot.Symbol));
					continue;
				}
				const FDreamCitySgdRule& Rule = Definition.Rules[Slot.Rules[RuleIndex]];
				const FString RuleName = AssetName(Rule.Path);
				const FString Prefix = Slot.Rules.Num() > 1 ? FString::Printf(TEXT("%s_R%d"), *Slot.Symbol, RuleIndex + 1) : Slot.Symbol;
				const auto Rename = [&Prefix](const FString& Symbol) { return Prefix + TEXT("_") + Symbol; };

				const FString& String = Rule.bOverrideGrammar ? Rule.Grammar : Definition.RuleGrammar;
				FFitString Row;
				if (String.TrimStartAndEnd().IsEmpty())
				{
					Fail(FString::Printf(TEXT("%s has no grammar%s"), *RuleName, Rule.bOverrideGrammar ? TEXT("") : TEXT(", and the definition no rule grammar")));
					continue;
				}
				if (!TranslateFitString(String, Rename, Row, Error))
				{
					Fail(FString::Printf(TEXT("%s's grammar: %s"), *RuleName, *Error));
					continue;
				}
				for (const FString& Note : Row.Notes)
				{
					Import.LeftOut.Add(FString::Printf(TEXT("In %s's grammar, %s."), *RuleName, *Note));
				}
				if (Slot.Rules.Num() > 1)
				{
					Successors.Add(Prefix);
					Symbols.Add(Prefix);
					Parts.Add({ Prefix, FString(), FString::Printf(TEXT("split(X) \"%s\""), *Row.Text) });
				}
				else
				{
					Level.Tail = FString::Printf(TEXT("split(X) \"%s\""), *Row.Text);
				}

				// What a building grammar has no place for.
				if (!RulesUsed.Contains(RuleName))
				{
					RulesUsed.Add(RuleName);
					TArray<FString> Extras;
					if (!FMath::IsNearlyEqual(Rule.PositionOnSlot, 0.5))
					{
						Extras.Add(FString::Printf(TEXT("position on the slot (%g)"), Rule.PositionOnSlot));
					}
					if (Rule.bUseUpVector)
					{
						Extras.Add(TEXT("up vector"));
					}
					if (!Rule.RandomPosition.IsNearlyZero() || !Rule.RandomRotation.IsNearlyZero() || !Rule.RandomScale.IsNearlyZero())
					{
						Extras.Add(TEXT("random ranges"));
					}
					if (!Rule.PositionOffset.IsNearlyZero())
					{
						Extras.Add(TEXT("position offset"));
					}
					if (!Rule.Scale.Equals(FVector::OneVector))
					{
						Extras.Add(TEXT("scale"));
					}
					if (Rule.bSplineMesh)
					{
						Extras.Add(TEXT("spline meshes"));
					}
					if (!Extras.IsEmpty())
					{
						Import.LeftOut.Add(FString::Printf(TEXT("%s's %s %s left out."), *RuleName, *FString::Join(Extras, TEXT(", ")), Extras.Num() > 1 ? TEXT("are") : TEXT("is")));
					}
				}

				// The modules: a kit slot for each mesh, and a terminal for each symbol the string names.
				TArray<FString> NotInString;
				TArray<FString> Seen;
				TMap<FString, FDreamCityFitSymbol> Sizes;
				// The rule's outside corner, as the terminal that places it: the first corner of the row is that piece.
				int32 CornerRank = INDEX_NONE;
				FString CornerTail;
				int32 InsideRank = INDEX_NONE;
				FString InsideTail;
				for (const FDreamCitySgdModule& Module : Rule.Modules)
				{
					if (Seen.ContainsByPredicate([&Module](const FString& Symbol) { return Symbol.Equals(Module.Symbol, ESearchCase::IgnoreCase); }))
					{
						Import.LeftOut.Add(FString::Printf(TEXT("%s has two modules %s: the first is kept."), *RuleName, *Module.Symbol));
						continue;
					}
					Seen.Add(Module.Symbol);
					const bool bInString = Row.Symbols.ContainsByPredicate([&Module](const FString& Symbol) { return Symbol.Equals(Module.Symbol, ESearchCase::IgnoreCase); });
					if (!bInString)
					{
						NotInString.Add(Module.Symbol);
					}
					// A problem with a module the string does not name keeps it out of the kit; with one it names, the import.
					const auto Problem = [&](const FString& Message)
					{
						if (bInString)
						{
							Fail(Message);
						}
						else
						{
							Import.LeftOut.Add(Message + TEXT(": it is left out of the kit."));
						}
					};

					// Its length along the face, and where along it the mesh's origin sits: from the module's centre by
					// its pivot offset, or the centre of the mesh's bounds.
					const FVector Forward = AxisVector(Module.ForwardAxis) * (Module.bFlipForward ? -1.0 : 1.0);
					double Along = Module.Size;
					double Centre = -FVector::DotProduct(Module.PivotOffset, Forward);
					if (Module.bGuessSize || (Module.bGuessPivotOffset && !Module.Mesh.IsEmpty()))
					{
						if (!Module.bMeshFound)
						{
							Problem(FString::Printf(TEXT("%s's module %s is measured from its mesh, which is not in the project"), *RuleName, *Module.Symbol));
							continue;
						}
						const FVector Min = Module.Bounds.Min;
						const FVector Max = Module.Bounds.Max;
						const double A = FVector::DotProduct(Min, Forward);
						const double B = FVector::DotProduct(Max, Forward);
						if (Module.bGuessSize)
						{
							Along = FMath::Abs(B - A);
						}
						if (Module.bGuessPivotOffset)
						{
							Centre = (A + B) * 0.5;
						}
					}
					if (Along <= 0.0)
					{
						Problem(FString::Printf(TEXT("%s's module %s has no length"), *RuleName, *Module.Symbol));
						continue;
					}
					Sizes.Add(Rename(Module.Symbol), { Along, Module.bScalable });

					FString Tail;
					FString Arguments;
					if (Module.Mesh.IsEmpty())
					{
						Arguments = FString::Printf(TEXT("(Size = %s%s)"), *Length(Along), Module.bScalable ? TEXT(", Scalable") : TEXT(""));
						Tail = TEXT("nil");
					}
					else
					{
						if (Module.ForwardAxis == EAxis::Z)
						{
							Problem(FString::Printf(TEXT("%s's module %s is modelled along Z, and a facade piece stands on Z"), *RuleName, *Module.Symbol));
							continue;
						}
						FKitSlot Candidate;
						Candidate.Mesh = Module.Mesh;
						Candidate.bFound = Module.bMeshFound;
						Candidate.Length = Along;
						Candidate.Height = Slot.Size;
						const FVector Up = FVector::ZAxisVector;
						const FVector Out = FVector::CrossProduct(Forward, Up);
						Candidate.Pivot = FVector(Along * 0.5 - Centre, FVector::DotProduct(Module.PivotOffset, Up), FVector::DotProduct(Module.PivotOffset, Out));
						if (Module.bGuessPivotOffset)
						{
							Candidate.Pivot.Y = 0.0;
							Candidate.Pivot.Z = 0.0;
						}
						Candidate.Forward = Module.ForwardAxis == EAxis::X && !Module.bFlipForward
							? FString()
							: FString::Printf(TEXT("%s%s"), Module.bFlipForward ? TEXT("-") : TEXT(""), AxisName(Module.ForwardAxis));

						const FString Key = FString::Printf(TEXT("%s|%s|%s|%s|%s"), *Candidate.Mesh, *Length(Candidate.Length), *Length(Candidate.Height),
							*VectorText(Candidate.Pivot), *Candidate.Forward);
						int32 KitIndex = INDEX_NONE;
						if (const int32* Found = KitByKey.Find(Key))
						{
							KitIndex = *Found;
						}
						else
						{
							// Named after its level and its mesh; told apart by its module's symbol, then by number.
							const FString Guess = GuessSlotName(Candidate.Mesh);
							FString Name = Slot.Symbol + TEXT("_") + (Guess.IsEmpty() ? Module.Symbol : Guess);
							if (KitNames.Contains(Name))
							{
								Name += TEXT("_") + Module.Symbol;
							}
							const FString Stem = Name;
							for (int32 Suffix = 2; KitNames.Contains(Name); ++Suffix)
							{
								Name = FString::Printf(TEXT("%s_%d"), *Stem, Suffix);
							}
							if (!DreamCity::Dck::IsName(Name))
							{
								Problem(FString::Printf(TEXT("%s's module %s would name a kit slot %s, which a .dck cannot write"), *RuleName, *Module.Symbol, *Name));
								continue;
							}
							KitNames.Add(Name);
							Candidate.Name = Name;
							KitIndex = Kit.Add(MoveTemp(Candidate));
							KitByKey.Add(Key, KitIndex);
						}
						FKitSlot& KitSlot = Kit[KitIndex];
						TPair<FString, TArray<FString>>* Use = KitSlot.Uses.FindByPredicate([&Prefix](const TPair<FString, TArray<FString>>& Each) { return Each.Key == Prefix; });
						if (!Use)
						{
							Use = &KitSlot.Uses.Emplace_GetRef(Prefix, TArray<FString>());
						}
						Use->Value.Add(Module.Symbol);

						Arguments = FString::Printf(TEXT("(Size = auto%s)"), Module.bScalable ? TEXT(", Scalable") : TEXT(""));
						Tail = FString::Printf(TEXT("mesh(Kit.%s%s)"), *KitSlot.Name, Slot.bMirror ? TEXT(", Mirror = true") : TEXT(""));
						const int32 Rank = OutsideCornerRank(Module.Symbol);
						if (Rank != INDEX_NONE && (CornerRank == INDEX_NONE || Rank < CornerRank))
						{
							CornerRank = Rank;
							CornerTail = FString::Printf(TEXT("mesh(Kit.%s, Fit = None, Place = 0%s)"), *KitSlot.Name, Slot.bMirror ? TEXT(", Mirror = true") : TEXT(""));
						}
						const int32 Inner = InsideCornerRank(Module.Symbol);
						if (Inner != INDEX_NONE && (InsideRank == INDEX_NONE || Inner < InsideRank))
						{
							InsideRank = Inner;
							InsideTail = FString::Printf(TEXT("mesh(Kit.%s, Fit = None, Place = 0%s)"), *KitSlot.Name, Slot.bMirror ? TEXT(", Mirror = true") : TEXT(""));
						}
					}
					if (bInString)
					{
						Block.Terminals.Add({ Rename(Module.Symbol), Arguments, Tail });
					}
				}
				// A level's first corner is where City Sample places the footprint's corner there: one face begins at each, so one
				// piece each, and the last corner stays a gap. A slot's second rule grows over the same face and leaves it be.
				// Where the face begins at an inside corner, the rule's inside corner piece instead, where it has one.
				if ((!CornerTail.IsEmpty() || !InsideTail.IsEmpty()) && RuleIndex == 0)
				{
					FRuleLine* FirstCorner = Block.Terminals.FindByPredicate([&Rename](const FRuleLine& Line)
					{
						return Line.Symbol.Equals(Rename(TEXT("FC")), ESearchCase::IgnoreCase) && Line.Tail == TEXT("nil");
					});
					if (FirstCorner)
					{
						FirstCorner->Tail = CornerTail.IsEmpty() ? FirstCorner->Tail : CornerTail;
						FirstCorner->InsideTail = InsideTail;
					}
				}
				for (const FString& Symbol : Row.Symbols)
				{
					if (!Seen.ContainsByPredicate([&Symbol](const FString& Each) { return Each.Equals(Symbol, ESearchCase::IgnoreCase); }))
					{
						Fail(FString::Printf(TEXT("%s's grammar names %s, and no module of it is called that"), *RuleName, *Symbol));
					}
				}
				// How wide a face the string needs: on a narrower one the level places nothing.
				FDreamCityFitString Fit;
				FString FitError;
				int32 FitOffset = 0;
				if (DreamCity::Fit::Parse(Row.Text, Fit, FitError, FitOffset))
				{
					TArray<FDreamCityFitSymbol> Each;
					for (const FName& Symbol : Fit.Symbols)
					{
						const FDreamCityFitSymbol* Size = Sizes.Find(Symbol.ToString());
						Each.Add(Size ? *Size : FDreamCityFitSymbol{ 0.0, false });
					}
					const double Needs = DreamCity::Fit::MinimumLength(Fit, Each);
					if (Needs > Import.WidestFace)
					{
						Import.WidestFace = Needs;
						Import.WidestLevel = Slot.Symbol;
					}
				}
				Block.Comments.Add(NotInString.IsEmpty()
					? RuleName
					: FString::Printf(TEXT("%s; in the kit, not in its string: %s"), *RuleName, *FString::Join(NotInString, TEXT(", "))));
			}
			if (!Successors.IsEmpty())
			{
				Level.Tail = FString::Join(Successors, TEXT(" "));
			}
			Block.Splits.Append(MoveTemp(Parts));
		}

		// Every rule symbol once, whatever its case.
		for (const FLevelBlock& Block : Blocks)
		{
			for (const FRuleLine& Line : Block.Terminals)
			{
				if (Symbols.Contains(Line.Symbol))
				{
					Fail(FString::Printf(TEXT("%s would be written twice"), *Line.Symbol));
				}
				Symbols.Add(Line.Symbol);
			}
		}
		if (!Import.IsValid())
		{
			return Import;
		}

		// How tall: the levels that always stand, and as many of those that repeat as come nearest the lot's height,
		// so the levels fill the walls and the roof sits on the last of them.
		FDreamCityFitString StackFit;
		int32 Offset = 0;
		if (!DreamCity::Fit::Parse(Stack.Text, StackFit, Error, Offset))
		{
			Fail(FString::Printf(TEXT("%s's main grammar is written as %s, which does not parse: %s"), *Source, *Stack.Text, *Error));
			return Import;
		}
		TArray<FDreamCityFitSymbol> Heights;
		bool bScalable = false;
		for (const FName& Symbol : StackFit.Symbols)
		{
			const FDreamCitySgdSlot& Slot = Definition.Slots[FindBySymbol(Definition.Slots, Symbol.ToString())];
			Heights.Add({ Slot.Size, Slot.bScalable });
			bScalable |= Slot.bScalable;
		}
		const double Fixed = DreamCity::Fit::MinimumLength(StackFit, Heights);
		TArray<double> Steps;
		bool bOtherRepeats = false;
		for (int32 Index = 1; Index < StackFit.Nodes.Num(); ++Index)
		{
			const FDreamCityFitNode& Node = StackFit.Nodes[Index];
			if (Node.Repeat != EDreamCityFitRepeat::ZeroOrMore && Node.Repeat != EDreamCityFitRepeat::OneOrMore)
			{
				continue;
			}
			const bool bTop = Node.FirstChild != INDEX_NONE && Node.NumChildren == 1 && StackFit.Nodes[Node.FirstChild].Kind == EDreamCityFitNodeKind::Symbol
				&& StackFit.Nodes[0].FirstChild <= Index && Index < StackFit.Nodes[0].FirstChild + StackFit.Nodes[0].NumChildren;
			if (bTop)
			{
				Steps.Add(Heights[StackFit.Nodes[Node.FirstChild].Symbol].Size);
			}
			else
			{
				bOtherRepeats = true;
			}
		}
		bool bOneStep = !Steps.IsEmpty() && !bOtherRepeats && !bScalable;
		for (const double Step : Steps)
		{
			bOneStep &= FMath::IsNearlyEqual(Step, Steps[0]);
		}
		FString Height;
		FString HeightComment;
		if (bOneStep)
		{
			Height = FString::Printf(TEXT("%s + max(0, round((lot.height - %s) / %s)) * %s"), *Length(Fixed), *Length(Fixed), *Length(Steps[0]), *Length(Steps[0]));
			HeightComment = FString::Printf(TEXT("As tall as the levels that always stand, %s, and as many of the %s levels that repeat as come nearest the lot's height: the levels fill the walls and the roof sits on the last."),
				*Metres(Fixed), *Metres(Steps[0]));
		}
		else if (Steps.IsEmpty() && !bOtherRepeats && !bScalable)
		{
			Height = Length(Fixed);
			HeightComment = FString::Printf(TEXT("As tall as its levels, %s, whatever the lot's height."), *Metres(Fixed));
		}
		else
		{
			Height = FString::Printf(TEXT("max(lot.height, %s)"), *Length(Fixed));
			HeightComment = FString::Printf(TEXT("The lot's height, and never lower than the levels that always stand, %s."), *Metres(Fixed));
		}

		if (Definition.bReverseSpline)
		{
			Import.LeftOut.Add(TEXT("The definition runs its spline reversed: here a face's modules run as split(X) runs them, from the right as seen from outside."));
		}

		// The kit.
		{
			int32 Width = 0;
			for (const FKitSlot& Slot : Kit)
			{
				Width = FMath::Max(Width, Slot.Name.Len());
			}
			FString& Out = Import.Kit;
			AppendComment(Out, FString(), TEXT("//"), TEXT(""), FString::Printf(TEXT("Imported from %s: a slot per mesh its levels' modules place, named after the level and the ")
				TEXT("mesh. Size is a module's length along the face and its level's height up it; Pivot puts the mesh's origin where the module does, on ")
				TEXT("the face at the level's foot. The meshes keep the license of the project they come from."), *Definition.Path), Break);
			Out += TEXT("kit ") + DreamCity::Dck::Quote(KitPackage) + Break + TEXT("{") + Break;
			for (const FKitSlot& Slot : Kit)
			{
				const FString Uses = FString::JoinBy(Slot.Uses, TEXT("; "), [](const TPair<FString, TArray<FString>>& Use)
				{
					return Use.Key + TEXT(": ") + FString::Join(Use.Value, TEXT(", "));
				});
				FString Properties = FString::Printf(TEXT("Mesh = %s; Size = (%s, %s); Pivot = %s;"), *DreamCity::Dck::Quote(Slot.Mesh), *Length(Slot.Length), *Length(Slot.Height), *VectorText(Slot.Pivot));
				if (!Slot.Forward.IsEmpty())
				{
					Properties += FString::Printf(TEXT(" Forward = %s;"), *Slot.Forward);
				}
				Out += TEXT("    /// ") + Uses + Break;
				Out += TEXT("    ") + Slot.Name + FString::ChrN(Width - Slot.Name.Len() + 1, TEXT(' ')) + TEXT("{ ") + Properties + TEXT(" }") + Break;
				if (!Slot.bFound)
				{
					Import.MissingMeshes.AddUnique(Slot.Mesh);
				}
			}
			Out += TEXT("}") + Break;
			Import.Slots = Kit.Num();
		}

		// The grammar.
		{
			FString& Out = Import.Grammar;
			AppendComment(Out, FString(), TEXT("//"), TEXT(""), FString::Printf(TEXT("Imported from %s, a shape grammar definition, with its rules: its slots are the levels, ")
				TEXT("stacked up the walls as its main grammar says and split along them as their rules say. Module symbols carry their level's name, so ")
				TEXT("one symbol on two levels stays two symbols; a module without a mesh is a gap."), *Definition.Path), Break);
			if (!Import.LeftOut.IsEmpty())
			{
				Out += TEXT("//") + Break + TEXT("// Left out:") + Break;
				for (const FString& Note : Import.LeftOut)
				{
					AppendComment(Out, FString(), TEXT("//"), TEXT("- "), Note, Break);
				}
			}
			if (!Definition.Description.TrimStartAndEnd().IsEmpty())
			{
				AppendComment(Out, FString(), TEXT("///"), TEXT(""), Definition.Description, Break);
			}
			Out += FString::Printf(TEXT("grammar %.*s(Kit = %s"), GrammarName.Len(), GrammarName.GetData(), *DreamCity::Dck::Quote(KitPackage));
			if (Definition.MinimumSize > 0.0)
			{
				Out += TEXT(", MinFrontage = ") + Length(Definition.MinimumSize);
			}
			Out += TEXT(")") + Break + TEXT("{") + Break;

			AppendComment(Out, TEXT("    "), TEXT("//"), TEXT(""), HeightComment, Break);
			AppendAligned(Out, {
				{ TEXT("Lot"), FString(), FString::Printf(TEXT("extrude(%s) Mass"), *Height) },
				{ TEXT("Mass"), FString(), TEXT("comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }") },
				{ TEXT("Roof"), FString(), TEXT("poly()") },
			}, Break);
			Out += Break;
			AppendComment(Out, TEXT("    "), TEXT("//"), TEXT(""), TEXT("The main grammar, ") + Main, Break);
			AppendAligned(Out, { { TEXT("Wall"), FString(), FString::Printf(TEXT("split(Y) \"%s\""), *Stack.Text) } }, Break);
			Out += Break;

			AppendComment(Out, TEXT("    "), TEXT("//"), TEXT(""), FString::Printf(TEXT("Each level is split along the face as its rule says. %s's string needs the widest ")
				TEXT("face, %s; on a face narrower than its string a level places nothing."), *Import.WidestLevel, *Metres(Import.WidestFace)), Break);
			TArray<FRuleLine> Levels;
			for (const FLevelBlock& Block : Blocks)
			{
				Levels.Append(Block.Splits);
			}
			AppendAligned(Out, Levels, Break);
			for (const FLevelBlock& Block : Blocks)
			{
				if (Block.Terminals.IsEmpty())
				{
					continue;
				}
				Out += Break;
				for (const FString& Comment : Block.Comments)
				{
					AppendComment(Out, TEXT("    "), TEXT("//"), TEXT(""), Comment, Break);
				}
				AppendAligned(Out, Block.Terminals, Break);
			}
			Out += TEXT("}") + Break;
		}
		return Import;
	}
}
