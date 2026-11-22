// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityFit.h"

#include "DreamCityRandom.h"

namespace DreamCityFitPrivate
{
	/** Lengths are centimetres; anything closer than this counts as equal. */
	constexpr double Epsilon = 1e-6;

	// ------------------------------------------------------------------ parsing

	struct FTempNode
	{
		EDreamCityFitNodeKind Kind = EDreamCityFitNodeKind::Symbol;
		EDreamCityFitRepeat Repeat = EDreamCityFitRepeat::Once;
		int32 Count = 1;
		int32 Symbol = INDEX_NONE;
		double Weight = 1.0;
		TArray<FTempNode> Children;
	};

	class FParser
	{
	public:
		FParser(const FStringView InText, FDreamCityFitString& InOut)
			: Text(InText)
			, Out(InOut)
		{
		}

		bool Run(FTempNode& Root)
		{
			Root.Kind = EDreamCityFitNodeKind::Sequence;
			SkipSpace();
			if (AtEnd())
			{
				return Fail(TEXT("the fit string is empty"));
			}
			while (!AtEnd())
			{
				const TCHAR Character = Peek();
				if (Character != TEXT('[') && Character != TEXT('<') && Character != TEXT('{'))
				{
					return Fail(FString::Printf(TEXT("expected '[', '<' or '{' to start a group, found '%c'"), Character));
				}
				FTempNode Group;
				if (!ParseGroup(Group) || !ParseRepeat(Group))
				{
					return false;
				}
				Root.Children.Add(MoveTemp(Group));
				SkipSpace();
				if (!AtEnd() && Peek() == TEXT(','))
				{
					++Position;
					SkipSpace();
					if (AtEnd())
					{
						return Fail(TEXT("expected a group after ','"));
					}
				}
			}
			return true;
		}

		FString Error;
		int32 ErrorOffset = 0;

	private:
		bool AtEnd() const
		{
			return Position >= Text.Len();
		}

		TCHAR Peek() const
		{
			return Text[Position];
		}

		void SkipSpace()
		{
			while (!AtEnd() && (Peek() == TEXT(' ') || Peek() == TEXT('\t')))
			{
				++Position;
			}
		}

		bool Fail(const FString& Message)
		{
			Error = Message;
			ErrorOffset = Position;
			return false;
		}

		static bool IsSymbolStart(const TCHAR Character)
		{
			return (Character >= TEXT('A') && Character <= TEXT('Z')) || (Character >= TEXT('a') && Character <= TEXT('z')) || Character == TEXT('_');
		}

		static bool IsSymbolPart(const TCHAR Character)
		{
			return IsSymbolStart(Character) || (Character >= TEXT('0') && Character <= TEXT('9'));
		}

		static bool IsDigit(const TCHAR Character)
		{
			return Character >= TEXT('0') && Character <= TEXT('9');
		}

		bool ParseSymbol(FTempNode& Node)
		{
			const int32 Start = Position;
			// A name qualified by its groups, L00.Cell: a dot between two of its parts.
			while (!AtEnd() && (IsSymbolPart(Peek()) || (Peek() == TEXT('.') && Position + 1 < Text.Len() && IsSymbolStart(Text[Position + 1]))))
			{
				++Position;
			}
			const FString Written(Text.Mid(Start, Position - Start));
			// FName compares without case, but each spelling must reach the compiler's symbol check.
			int32 Index = WrittenSymbols.IndexOfByPredicate([&Written](const FString& Symbol)
			{
				return Symbol.Equals(Written, ESearchCase::CaseSensitive);
			});
			if (Index == INDEX_NONE)
			{
				Index = Out.Symbols.Add(FName(Written));
				WrittenSymbols.Add(Written);
				Out.SymbolOffsets.Add(Start);
			}
			Node.Kind = EDreamCityFitNodeKind::Symbol;
			Node.Symbol = Index;
			return true;
		}

		bool ParseItem(FTempNode& Node)
		{
			SkipSpace();
			if (AtEnd())
			{
				return Fail(TEXT("the fit string ends inside a group"));
			}
			const TCHAR Character = Peek();
			if (IsSymbolStart(Character))
			{
				return ParseSymbol(Node);
			}
			if (Character == TEXT('[') || Character == TEXT('<') || Character == TEXT('{'))
			{
				return ParseGroup(Node) && ParseRepeat(Node);
			}
			return Fail(FString::Printf(TEXT("expected a symbol or a group, found '%c'"), Character));
		}

		bool ParseNumber(double& OutValue)
		{
			const int32 Start = Position;
			while (!AtEnd() && IsDigit(Peek()))
			{
				++Position;
			}
			if (!AtEnd() && Peek() == TEXT('.'))
			{
				++Position;
				const int32 Fraction = Position;
				while (!AtEnd() && IsDigit(Peek()))
				{
					++Position;
				}
				if (Position == Fraction)
				{
					return Fail(TEXT("expected digits after '.'"));
				}
			}
			if (Position == Start)
			{
				return Fail(TEXT("expected a weight"));
			}
			OutValue = FCString::Atod(*FString(Text.Mid(Start, Position - Start)));
			return true;
		}

		bool ParseGroup(FTempNode& Node)
		{
			const TCHAR Open = Peek();
			const TCHAR Close = Open == TEXT('[') ? TEXT(']') : Open == TEXT('<') ? TEXT('>') : TEXT('}');
			Node.Kind = Open == TEXT('[') ? EDreamCityFitNodeKind::Sequence : Open == TEXT('<') ? EDreamCityFitNodeKind::Priority : EDreamCityFitNodeKind::Choice;
			++Position;
			SkipSpace();
			if (!AtEnd() && Peek() == Close)
			{
				return Fail(FString::Printf(TEXT("an empty '%c%c' group"), Open, Close));
			}
			for (;;)
			{
				FTempNode Child;
				if (!ParseItem(Child))
				{
					return false;
				}
				if (Node.Kind == EDreamCityFitNodeKind::Choice)
				{
					SkipSpace();
					if (AtEnd() || Peek() != TEXT(':'))
					{
						return Fail(TEXT("expected ':' and a weight after a choice"));
					}
					++Position;
					SkipSpace();
					if (!ParseNumber(Child.Weight))
					{
						return false;
					}
				}
				Node.Children.Add(MoveTemp(Child));
				SkipSpace();
				if (AtEnd())
				{
					return Fail(FString::Printf(TEXT("expected '%c' to close the group"), Close));
				}
				if (Peek() == TEXT(','))
				{
					++Position;
					continue;
				}
				if (Peek() == Close)
				{
					++Position;
					return true;
				}
				return Fail(FString::Printf(TEXT("expected ',' or '%c', found '%c'"), Close, Peek()));
			}
		}

		bool ParseRepeat(FTempNode& Node)
		{
			if (AtEnd())
			{
				return true;
			}
			const TCHAR Character = Peek();
			if (Character == TEXT('*'))
			{
				Node.Repeat = EDreamCityFitRepeat::ZeroOrMore;
				++Position;
			}
			else if (Character == TEXT('+'))
			{
				Node.Repeat = EDreamCityFitRepeat::OneOrMore;
				++Position;
			}
			else if (IsDigit(Character))
			{
				const int32 Start = Position;
				while (!AtEnd() && IsDigit(Peek()))
				{
					++Position;
				}
				const int64 Count = FCString::Atoi64(*FString(Text.Mid(Start, Position - Start)));
				if (Count < 1 || Count > DreamCity::Fit::MaxIterations)
				{
					Position = Start;
					return Fail(FString::Printf(TEXT("a repeat count must be between 1 and %d"), DreamCity::Fit::MaxIterations));
				}
				Node.Repeat = EDreamCityFitRepeat::Count;
				Node.Count = static_cast<int32>(Count);
			}
			return true;
		}

		FStringView Text;
		FDreamCityFitString& Out;
		TArray<FString> WrittenSymbols;
		int32 Position = 0;
	};

	void Flatten(const FTempNode& Temp, TArray<FDreamCityFitNode>& Nodes, const int32 Index)
	{
		FDreamCityFitNode& Node = Nodes[Index];
		Node.Kind = Temp.Kind;
		Node.Repeat = Temp.Repeat;
		Node.Count = Temp.Count;
		Node.Symbol = Temp.Symbol;
		Node.Weight = Temp.Weight;
		Node.NumChildren = Temp.Children.Num();
		if (Temp.Children.IsEmpty())
		{
			return;
		}
		const int32 First = Nodes.Num();
		Nodes[Index].FirstChild = First;
		Nodes.AddDefaulted(Temp.Children.Num());
		for (int32 Child = 0; Child < Temp.Children.Num(); ++Child)
		{
			Flatten(Temp.Children[Child], Nodes, First + Child);
		}
	}

	// ------------------------------------------------------------------ solving

	class FSolver
	{
	public:
		FSolver(const FDreamCityFitString& InPattern, const TArrayView<const FDreamCityFitSymbol> InSymbols, FDreamCityRandom* InRandom, const bool bInPitch)
			: Pattern(InPattern)
			, Symbols(InSymbols)
			, Random(InRandom)
			, bPitch(bInPitch)
		{
			MinOnce.Init(-1.0, Pattern.Nodes.Num());
		}

		double SymbolSize(const int32 Symbol) const
		{
			return Symbols.IsValidIndex(Symbol) ? Symbols[Symbol].Size : 0.0;
		}

		static int32 Times(const FDreamCityFitNode& Node)
		{
			switch (Node.Repeat)
			{
			case EDreamCityFitRepeat::Count:
				return Node.Count;
			case EDreamCityFitRepeat::ZeroOrMore:
				return 0;
			default:
				return 1;
			}
		}

		/** The shortest one occurrence of the node can be, ignoring its repetition. */
		double MinimumOnce(const int32 Index)
		{
			if (MinOnce[Index] >= 0)
			{
				return MinOnce[Index];
			}
			const FDreamCityFitNode& Node = Pattern.Nodes[Index];
			double Result = 0;
			switch (Node.Kind)
			{
			case EDreamCityFitNodeKind::Symbol:
				Result = SymbolSize(Node.Symbol);
				break;
			case EDreamCityFitNodeKind::Sequence:
				for (int32 Child = 0; Child < Node.NumChildren; ++Child)
				{
					Result += Minimum(Node.FirstChild + Child);
				}
				break;
			case EDreamCityFitNodeKind::Priority:
			case EDreamCityFitNodeKind::Choice:
			{
				bool bAny = false;
				for (int32 Child = 0; Child < Node.NumChildren; ++Child)
				{
					const int32 ChildIndex = Node.FirstChild + Child;
					if (Node.Kind == EDreamCityFitNodeKind::Choice && Pattern.Nodes[ChildIndex].Weight <= 0)
					{
						continue;
					}
					const double ChildMinimum = Minimum(ChildIndex);
					Result = bAny ? FMath::Min(Result, ChildMinimum) : ChildMinimum;
					bAny = true;
				}
				break;
			}
			}
			MinOnce[Index] = Result;
			return Result;
		}

		double Minimum(const int32 Index)
		{
			return MinimumOnce(Index) * Times(Pattern.Nodes[Index]);
		}

		/** Places the node with its repetition into Out within Budget; required parts are placed even when they do not
		 *  fit. Returns the length placed. */
		double ExpandNode(const int32 Index, const double Budget, TArray<int32>& Out)
		{
			const FDreamCityFitNode& Node = Pattern.Nodes[Index];
			switch (Node.Repeat)
			{
			case EDreamCityFitRepeat::Once:
				return ExpandOnce(Index, Budget, Out);
			case EDreamCityFitRepeat::Count:
			{
				// Each occurrence leaves room for the minimum of the ones still to come, as a sequence does.
				const double Each = MinimumOnce(Index);
				double Used = 0;
				for (int32 Occurrence = 0; Occurrence < Node.Count; ++Occurrence)
				{
					// Nested counts share the same budget as optional repetitions; limiting each count alone
					// still permits their product to allocate an unbounded row before TooShort is checked.
					if (bTooManyRepeats || ++Iterations > DreamCity::Fit::MaxIterations)
					{
						bTooManyRepeats = true;
						break;
					}
					Used += ExpandOnce(Index, Budget - Used - Each * (Node.Count - Occurrence - 1), Out);
				}
				return Used;
			}
			case EDreamCityFitRepeat::OneOrMore:
			{
				const double First = ExpandOnce(Index, Budget, Out);
				return First + Repeat(Index, Budget - First, Out);
			}
			case EDreamCityFitRepeat::ZeroOrMore:
				return Repeat(Index, Budget, Out);
			}
			return 0;
		}

		/** The optional part of a repetition: one more occurrence as long as it fits. */
		double Repeat(const int32 Index, const double Budget, TArray<int32>& Out)
		{
			double Used = 0;
			for (;;)
			{
				if (++Iterations > DreamCity::Fit::MaxIterations)
				{
					bTooManyRepeats = true;
					break;
				}
				TArray<int32> Attempt;
				++Tentative;
				const double Length = ExpandOnce(Index, Budget - Used, Attempt);
				--Tentative;
				if (Length <= Epsilon)
				{
					// An occurrence that places nothing would repeat forever.
					break;
				}
				if (Used + Length > Budget + Epsilon)
				{
					// Pitch keeps the first occurrence that overflowed, for the keep-or-drop decision. Only one written
					// straight into the final row counts: an attempt inside another attempt may itself be dropped.
					if (bPitch && !bHasOverflow && Tentative == 0)
					{
						bHasOverflow = true;
						OverflowAt = Out.Num();
						Overflow = MoveTemp(Attempt);
					}
					break;
				}
				Out.Append(Attempt);
				Used += Length;
			}
			return Used;
		}

		double ExpandOnce(const int32 Index, const double Budget, TArray<int32>& Out)
		{
			const FDreamCityFitNode& Node = Pattern.Nodes[Index];
			switch (Node.Kind)
			{
			case EDreamCityFitNodeKind::Symbol:
				Out.Add(Node.Symbol);
				return SymbolSize(Node.Symbol);

			case EDreamCityFitNodeKind::Sequence:
			{
				// Each child leaves room for the minimum of the children after it, so "[A]*[B]" keeps space for B.
				double Rest = 0;
				for (int32 Child = 0; Child < Node.NumChildren; ++Child)
				{
					Rest += Minimum(Node.FirstChild + Child);
				}
				double Used = 0;
				for (int32 Child = 0; Child < Node.NumChildren; ++Child)
				{
					const int32 ChildIndex = Node.FirstChild + Child;
					Rest -= Minimum(ChildIndex);
					Used += ExpandNode(ChildIndex, Budget - Used - Rest, Out);
				}
				return Used;
			}

			case EDreamCityFitNodeKind::Priority:
			{
				int32 Smallest = INDEX_NONE;
				for (int32 Child = 0; Child < Node.NumChildren; ++Child)
				{
					const int32 ChildIndex = Node.FirstChild + Child;
					const double ChildMinimum = Minimum(ChildIndex);
					if (ChildMinimum <= Budget + Epsilon)
					{
						return ExpandNode(ChildIndex, Budget, Out);
					}
					if (Smallest == INDEX_NONE || ChildMinimum < Minimum(Smallest))
					{
						Smallest = ChildIndex;
					}
				}
				// Nothing fits: the group is still required, so its smallest option goes in and overflows.
				return Smallest == INDEX_NONE ? 0.0 : ExpandNode(Smallest, Budget, Out);
			}

			case EDreamCityFitNodeKind::Choice:
			{
				// Default modes draw among the options that fit, so a repetition keeps going while a small option
				// does; Pitch draws among all of them, since it fills greedily to the first overflow.
				TArray<int32, TInlineAllocator<8>> Options;
				TArray<double, TInlineAllocator<8>> Weights;
				for (int32 Pass = 0; Pass < 2 && Options.IsEmpty(); ++Pass)
				{
					for (int32 Child = 0; Child < Node.NumChildren; ++Child)
					{
						const int32 ChildIndex = Node.FirstChild + Child;
						const double Weight = Pattern.Nodes[ChildIndex].Weight;
						if (Weight <= 0)
						{
							continue;
						}
						if (Pass == 0 && !bPitch && Minimum(ChildIndex) > Budget + Epsilon)
						{
							continue;
						}
						Options.Add(ChildIndex);
						Weights.Add(Weight);
					}
				}
				if (Options.IsEmpty() || !Random)
				{
					return 0;
				}
				const int32 Pick = Random->Weighted(Weights);
				return Pick == INDEX_NONE ? 0.0 : ExpandNode(Options[Pick], Budget, Out);
			}
			}
			return 0;
		}

		const FDreamCityFitString& Pattern;
		TArrayView<const FDreamCityFitSymbol> Symbols;
		FDreamCityRandom* Random;
		bool bPitch;
		TArray<double> MinOnce;

		int32 Iterations = 0;
		int32 Tentative = 0;
		bool bTooManyRepeats = false;
		bool bHasOverflow = false;
		int32 OverflowAt = 0;
		TArray<int32> Overflow;
	};

	double TotalOf(const TArray<int32>& Row, const TArrayView<const FDreamCityFitSymbol> Symbols)
	{
		double Total = 0;
		for (const int32 Symbol : Row)
		{
			Total += Symbols[Symbol].Size;
		}
		return Total;
	}

	bool SymbolsAreValid(const FDreamCityFitString& Pattern, const TArrayView<const FDreamCityFitSymbol> Symbols)
	{
		if (Pattern.Nodes.IsEmpty() || Symbols.Num() < Pattern.Symbols.Num())
		{
			return false;
		}
		for (int32 Index = 0; Index < Pattern.Symbols.Num(); ++Index)
		{
			if (!(Symbols[Index].Size > 0) || !FMath::IsFinite(Symbols[Index].Size))
			{
				return false;
			}
		}
		return true;
	}
}

namespace DreamCity::Fit
{
	bool Parse(const FStringView Text, FDreamCityFitString& Out, FString& OutError, int32& OutErrorOffset)
	{
		using namespace DreamCityFitPrivate;
		Out = FDreamCityFitString();
		Out.Text = FString(Text);
		FTempNode Root;
		FParser Parser(Text, Out);
		if (!Parser.Run(Root))
		{
			OutError = Parser.Error;
			OutErrorOffset = Parser.ErrorOffset;
			Out.Nodes.Reset();
			return false;
		}
		Out.Nodes.AddDefaulted(1);
		Flatten(Root, Out.Nodes, 0);
		return true;
	}

	double MinimumLength(const FDreamCityFitString& Pattern, const TArrayView<const FDreamCityFitSymbol> Symbols)
	{
		using namespace DreamCityFitPrivate;
		if (Pattern.Nodes.IsEmpty())
		{
			return 0;
		}
		FSolver Solver(Pattern, Symbols, nullptr, false);
		return Solver.Minimum(0);
	}

	FDreamCityFitResult Solve(const FDreamCityFitString& Pattern, const TArrayView<const FDreamCityFitSymbol> Symbols, const double Length,
		const EDreamCityFitMode Mode, FDreamCityRandom& Random)
	{
		using namespace DreamCityFitPrivate;
		FDreamCityFitResult Result;
		if (!SymbolsAreValid(Pattern, Symbols) || !FMath::IsFinite(Length))
		{
			Result.Status = EDreamCityFitStatus::Invalid;
			return Result;
		}

		const bool bPitch = Mode == EDreamCityFitMode::Pitch;
		FSolver Solver(Pattern, Symbols, &Random, bPitch);
		TArray<int32> Row;
		const double Budget = FMath::Max(Length, 0.0);
		Solver.ExpandOnce(0, Budget, Row);
		Result.bTooManyRepeats = Solver.bTooManyRepeats;

		// The row's pieces at their nominal sizes, then scaled or shifted below.
		const auto Emit = [&Result, Symbols](const TArray<int32>& Pieces)
		{
			double At = 0;
			for (const int32 Symbol : Pieces)
			{
				FDreamCityFitPiece& Piece = Result.Pieces.AddDefaulted_GetRef();
				Piece.Symbol = Symbol;
				Piece.Start = At;
				Piece.Size = Symbols[Symbol].Size;
				At += Piece.Size;
			}
		};

		if (bPitch)
		{
			if (Length <= Epsilon)
			{
				Result.Status = EDreamCityFitStatus::Empty;
				return Result;
			}
			const double Dropped = TotalOf(Row, Symbols);
			TArray<int32> Chosen = Row;
			double Total = Dropped;
			if (Solver.bHasOverflow)
			{
				TArray<int32> Kept = Row;
				Kept.Insert(Solver.Overflow, Solver.OverflowAt);
				const double KeptTotal = TotalOf(Kept, Symbols);
				// Compressing and stretching cost the same: compare |log s|. A row that would be empty without the
				// overflowing piece keeps it.
				const bool bKeep = Row.IsEmpty() || FMath::Abs(FMath::Loge(Length / KeptTotal)) <= FMath::Abs(FMath::Loge(Length / Dropped));
				if (bKeep)
				{
					Chosen = MoveTemp(Kept);
					Total = KeptTotal;
					Result.bKeptOverflow = true;
				}
			}
			if (Chosen.IsEmpty() || Total <= Epsilon)
			{
				Result.Status = EDreamCityFitStatus::Empty;
				return Result;
			}
			Result.Scale = Length / Total;
			Emit(Chosen);
			double At = 0;
			for (FDreamCityFitPiece& Piece : Result.Pieces)
			{
				Piece.Start = At;
				Piece.Size *= Result.Scale;
				Piece.Scale = Result.Scale;
				At += Piece.Size;
			}
			Result.Status = EDreamCityFitStatus::Filled;
			return Result;
		}

		const double Total = TotalOf(Row, Symbols);
		if (Total > Length + Epsilon)
		{
			Result.Status = EDreamCityFitStatus::TooShort;
			Result.Required = Total;
			return Result;
		}
		if (Row.IsEmpty())
		{
			Result.Status = EDreamCityFitStatus::Empty;
			Result.Leftover = Budget;
			return Result;
		}

		Emit(Row);
		const double Extra = Length - Total;
		double ScalableTotal = 0;
		for (const FDreamCityFitPiece& Piece : Result.Pieces)
		{
			ScalableTotal += Symbols[Piece.Symbol].bScalable ? Piece.Size : 0.0;
		}

		if (Extra > Epsilon && ScalableTotal > Epsilon)
		{
			// Scalable pieces share the remainder in proportion to their nominal sizes.
			const double Factor = 1.0 + Extra / ScalableTotal;
			double At = 0;
			for (FDreamCityFitPiece& Piece : Result.Pieces)
			{
				Piece.Start = At;
				if (Symbols[Piece.Symbol].bScalable)
				{
					Piece.Size *= Factor;
					Piece.Scale = Factor;
				}
				At += Piece.Size;
			}
			Result.Status = EDreamCityFitStatus::Filled;
			return Result;
		}

		if (Extra > Epsilon)
		{
			const double Shift = Mode == EDreamCityFitMode::Start ? 0.0 : Mode == EDreamCityFitMode::End ? Extra : Extra * 0.5;
			for (FDreamCityFitPiece& Piece : Result.Pieces)
			{
				Piece.Start += Shift;
			}
			Result.Status = EDreamCityFitStatus::Gap;
			Result.Leftover = Extra;
			return Result;
		}

		Result.Status = EDreamCityFitStatus::Filled;
		return Result;
	}

	FDreamCityTileResult Tile(const double Length, const double Piece)
	{
		using namespace DreamCityFitPrivate;
		FDreamCityTileResult Result;
		if (!(Length > Epsilon) || !(Piece > Epsilon))
		{
			return Result;
		}
		Result.Count = FMath::Max(1, FMath::RoundToInt(Length / Piece));
		Result.Spacing = Length / Result.Count;
		Result.Scale = Result.Spacing / Piece;
		return Result;
	}
}
