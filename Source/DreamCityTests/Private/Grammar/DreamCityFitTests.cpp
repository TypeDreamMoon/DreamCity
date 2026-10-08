// Copyright DreamMoon. All Rights Reserved.

// The one-dimensional fitter, on its own: every construct of the fit-string language, the Scalable remainder, the fit
// modes for a row that does not fill, the empty and too-short cases, Tile's equal division and Pitch's keep-or-drop
// rule. The numbers are small enough to check by hand.

#include "DreamCityFit.h"
#include "DreamCityRandom.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFitTests
{
	struct FSymbolSize
	{
		const TCHAR* Name;
		double Size;
		bool bScalable;
	};

	/** A = 100, B = 50, C = 30, P = 10 fixed; W = 100 and S = 300 scalable. */
	const FSymbolSize DefaultSizes[] =
	{
		{ TEXT("A"), 100.0, false },
		{ TEXT("B"), 50.0, false },
		{ TEXT("C"), 30.0, false },
		{ TEXT("P"), 10.0, false },
		{ TEXT("W"), 100.0, true },
		{ TEXT("S"), 300.0, true },
		{ TEXT("Z"), 0.0, false },
	};

	struct FFitCase
	{
		FDreamCityFitString Pattern;
		TArray<FDreamCityFitSymbol> Symbols;
	};

	bool PrepareCase(FAutomationTestBase& Test, const TCHAR* Text, FFitCase& Out, const TArrayView<const FSymbolSize> Sizes = DefaultSizes)
	{
		FString Error;
		int32 Offset = 0;
		if (!DreamCity::Fit::Parse(Text, Out.Pattern, Error, Offset))
		{
			Test.AddError(FString::Printf(TEXT("\"%s\" does not parse: %s at %d"), Text, *Error, Offset));
			return false;
		}
		Out.Symbols.Reset();
		for (const FName Symbol : Out.Pattern.Symbols)
		{
			FDreamCityFitSymbol& Fit = Out.Symbols.AddDefaulted_GetRef();
			for (const FSymbolSize& Size : Sizes)
			{
				if (Symbol == FName(Size.Name))
				{
					Fit.Size = Size.Size;
					Fit.bScalable = Size.bScalable;
				}
			}
		}
		return true;
	}

	FDreamCityFitResult SolveCase(const FFitCase& Case, const double Length, const EDreamCityFitMode Mode = EDreamCityFitMode::Start, const uint64 Seed = 42)
	{
		FDreamCityRandom Random(Seed);
		return DreamCity::Fit::Solve(Case.Pattern, Case.Symbols, Length, Mode, Random);
	}

	/** "A A B": the row's symbols in order. */
	FString RowOf(const FFitCase& Case, const FDreamCityFitResult& Result)
	{
		TArray<FString> Names;
		for (const FDreamCityFitPiece& Piece : Result.Pieces)
		{
			Names.Add(Case.Pattern.Symbols[Piece.Symbol].ToString());
		}
		return FString::Join(Names, TEXT(" "));
	}

	/** Places Text into Length and checks the row and the status. */
	void ExpectRow(FAutomationTestBase& Test, const TCHAR* Text, const double Length, const TCHAR* Expected, const EDreamCityFitStatus Status)
	{
		FFitCase Case;
		if (!PrepareCase(Test, Text, Case))
		{
			return;
		}
		const FDreamCityFitResult Result = SolveCase(Case, Length);
		Test.TestEqual(FString::Printf(TEXT("\"%s\" in %g"), Text, Length), RowOf(Case, Result), FString(Expected));
		Test.TestEqual(FString::Printf(TEXT("\"%s\" in %g: status"), Text, Length), static_cast<int32>(Result.Status), static_cast<int32>(Status));
	}
}

using namespace DreamCityFitTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitConstructsTest, "DreamCity.Grammar.Fit.EachConstructPlacesWhatItSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitConstructsTest::RunTest(const FString& Parameters)
{
	ExpectRow(*this, TEXT("[A]"), 1000, TEXT("A"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("[A]3"), 1000, TEXT("A A A"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("[A]*"), 350, TEXT("A A A"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("[A]*"), 300, TEXT("A A A"), EDreamCityFitStatus::Filled);
	ExpectRow(*this, TEXT("[A]+"), 250, TEXT("A A"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("[A, B]*"), 400, TEXT("A B A B"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("[A][B]"), 150, TEXT("A B"), EDreamCityFitStatus::Filled);
	ExpectRow(*this, TEXT("[A], [B]"), 150, TEXT("A B"), EDreamCityFitStatus::Filled);

	// Priority: the first option that fits.
	ExpectRow(*this, TEXT("<A, B, C>"), 120, TEXT("A"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("<A, B, C>"), 60, TEXT("B"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("<A, B, C>"), 40, TEXT("C"), EDreamCityFitStatus::Gap);
	// Two A's while they fit, then B's.
	ExpectRow(*this, TEXT("<[A, A], [B]>*"), 330, TEXT("A A B B"), EDreamCityFitStatus::Gap);

	// Groups nest, and an inner repetition fills what the outer group leaves it.
	ExpectRow(*this, TEXT("[A, [B]*]"), 260, TEXT("A B B B"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("[[C]2, A]"), 160, TEXT("C C A"), EDreamCityFitStatus::Filled);

	// A choice with all its weight on one option always takes it.
	ExpectRow(*this, TEXT("{A: 1, B: 0}3"), 300, TEXT("A A A"), EDreamCityFitStatus::Filled);

	FFitCase Case;
	if (PrepareCase(*this, TEXT("[C][A]*[C]"), Case))
	{
		TestEqual(TEXT("the minimum of [C][A]*[C] is the two Cs"), DreamCity::Fit::MinimumLength(Case.Pattern, Case.Symbols), 60.0);
	}
	if (PrepareCase(*this, TEXT("<A, B>{A: 1, C: 0}"), Case))
	{
		TestEqual(TEXT("the minimum takes a priority's smallest option and leaves out zero weights"), DreamCity::Fit::MinimumLength(Case.Pattern, Case.Symbols), 150.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitReservesTest, "DreamCity.Grammar.Fit.RepetitionLeavesRoomForWhatFollows",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitReservesTest::RunTest(const FString& Parameters)
{
	// A's repetition stops while both Cs still fit: 290 - 30 - 30 leaves room for two As.
	ExpectRow(*this, TEXT("[C][A]*[C]"), 290, TEXT("C A A C"), EDreamCityFitStatus::Gap);
	ExpectRow(*this, TEXT("[C][A]*[C]"), 260, TEXT("C A A C"), EDreamCityFitStatus::Filled);
	// The first of two repetitions takes everything it can; the second gets what is left.
	ExpectRow(*this, TEXT("[A]*[B]*"), 380, TEXT("A A A B"), EDreamCityFitStatus::Gap);
	// A required repetition count reserves its later occurrences too.
	ExpectRow(*this, TEXT("[A]*[B]2"), 300, TEXT("A A B B"), EDreamCityFitStatus::Filled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitWeightsTest, "DreamCity.Grammar.Fit.AWeightedChoiceFollowsItsWeights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitWeightsTest::RunTest(const FString& Parameters)
{
	const FSymbolSize Equal[] = { { TEXT("A"), 10.0, false }, { TEXT("B"), 10.0, false } };
	FFitCase Case;
	if (!PrepareCase(*this, TEXT("{A: 2, B: 1}*"), Case, Equal))
	{
		return false;
	}
	const FDreamCityFitResult Result = SolveCase(Case, 30000);
	TestEqual(TEXT("3000 draws fill the length"), Result.Pieces.Num(), 3000);
	int32 Counts[2] = { 0, 0 };
	for (const FDreamCityFitPiece& Piece : Result.Pieces)
	{
		++Counts[Piece.Symbol];
	}
	TestTrue(FString::Printf(TEXT("2 : 1 comes out near 2000 : 1000 (%d : %d)"), Counts[0], Counts[1]), FMath::Abs(Counts[0] - 2000) < 150);

	const FDreamCityFitResult Again = SolveCase(Case, 30000);
	TestEqual(TEXT("one seed, one row"), RowOf(Case, Again), RowOf(Case, Result));
	const FDreamCityFitResult Other = SolveCase(Case, 30000, EDreamCityFitMode::Start, 43);
	TestNotEqual(TEXT("another seed, another row"), RowOf(Case, Other), RowOf(Case, Result));

	// Default modes draw among the options that still fit, so a small option keeps a repetition going.
	const FSymbolSize Mixed[] = { { TEXT("A"), 100.0, false }, { TEXT("B"), 10.0, false } };
	if (PrepareCase(*this, TEXT("{A: 1000, B: 1}*"), Case, Mixed))
	{
		const FDreamCityFitResult Filled = SolveCase(Case, 115);
		TestEqual(TEXT("A, then only B still fits"), RowOf(Case, Filled), FString(TEXT("A B")));
		const FDreamCityFitResult Small = SolveCase(Case, 35);
		TestEqual(TEXT("only B fits at all"), RowOf(Case, Small), FString(TEXT("B B B")));
	}

	// A string without choices never draws.
	if (PrepareCase(*this, TEXT("[A]*"), Case))
	{
		FDreamCityRandom Random(7);
		FDreamCityRandom Untouched(7);
		DreamCity::Fit::Solve(Case.Pattern, Case.Symbols, 1000, EDreamCityFitMode::Center, Random);
		TestEqual(TEXT("the stream is where it was"), Random.Fraction(), Untouched.Fraction());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitScalableTest, "DreamCity.Grammar.Fit.ScalableSymbolsAbsorbTheRemainder",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitScalableTest::RunTest(const FString& Parameters)
{
	FFitCase Case;
	if (PrepareCase(*this, TEXT("[P][W]+[P]"), Case))
	{
		// P + 4 W + P = 420; a fifth W would need 520. The four Ws share the remaining 50.
		const FDreamCityFitResult Result = SolveCase(Case, 470, EDreamCityFitMode::Center);
		TestEqual(TEXT("row"), RowOf(Case, Result), FString(TEXT("P W W W W P")));
		TestEqual(TEXT("filled"), static_cast<int32>(Result.Status), static_cast<int32>(EDreamCityFitStatus::Filled));
		const double Starts[] = { 0, 10, 122.5, 235, 347.5, 460 };
		const double Sizes[] = { 10, 112.5, 112.5, 112.5, 112.5, 10 };
		for (int32 Index = 0; Index < Result.Pieces.Num() && Index < 6; ++Index)
		{
			TestEqual(FString::Printf(TEXT("piece %d starts"), Index), Result.Pieces[Index].Start, Starts[Index], 1e-9);
			TestEqual(FString::Printf(TEXT("piece %d size"), Index), Result.Pieces[Index].Size, Sizes[Index], 1e-9);
		}
		TestEqual(TEXT("a W is scaled by 1.125"), Result.Pieces[1].Scale, 1.125, 1e-12);
		TestEqual(TEXT("a P keeps its size"), Result.Pieces[0].Scale, 1.0);
	}
	if (PrepareCase(*this, TEXT("[W][S]"), Case))
	{
		// 200 more to share between a 100 and a 300: in proportion, 50 and 150.
		const FDreamCityFitResult Result = SolveCase(Case, 600);
		TestEqual(TEXT("W grows in proportion"), Result.Pieces[0].Size, 150.0, 1e-9);
		TestEqual(TEXT("S grows in proportion"), Result.Pieces[1].Size, 450.0, 1e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitGapTest, "DreamCity.Grammar.Fit.WithoutAScalableSymbolTheGapIsPlacedByTheFitMode",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitGapTest::RunTest(const FString& Parameters)
{
	FFitCase Case;
	if (!PrepareCase(*this, TEXT("[A]*"), Case))
	{
		return false;
	}
	const struct
	{
		EDreamCityFitMode Mode;
		const TCHAR* Name;
		double First;
	} Modes[] =
	{
		{ EDreamCityFitMode::Center, TEXT("Center"), 25.0 },
		{ EDreamCityFitMode::Start, TEXT("Start"), 0.0 },
		{ EDreamCityFitMode::End, TEXT("End"), 50.0 },
	};
	for (const auto& Mode : Modes)
	{
		const FDreamCityFitResult Result = SolveCase(Case, 350, Mode.Mode);
		TestEqual(FString::Printf(TEXT("%s: a gap"), Mode.Name), static_cast<int32>(Result.Status), static_cast<int32>(EDreamCityFitStatus::Gap));
		TestEqual(FString::Printf(TEXT("%s: 50 left"), Mode.Name), Result.Leftover, 50.0, 1e-9);
		TestEqual(FString::Printf(TEXT("%s: the first piece"), Mode.Name), Result.Pieces[0].Start, Mode.First, 1e-9);
		TestEqual(FString::Printf(TEXT("%s: the pieces stay together"), Mode.Name), Result.Pieces[2].Start, Mode.First + 200.0, 1e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitEmptyTest, "DreamCity.Grammar.Fit.AnEmptyLengthPlacesNothingAndATooShortOneIsReported",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitEmptyTest::RunTest(const FString& Parameters)
{
	FFitCase Case;
	if (PrepareCase(*this, TEXT("[A]*"), Case))
	{
		const FDreamCityFitResult Zero = SolveCase(Case, 0);
		TestEqual(TEXT("[A]* in nothing: empty"), static_cast<int32>(Zero.Status), static_cast<int32>(EDreamCityFitStatus::Empty));
		TestEqual(TEXT("[A]* in nothing: no pieces"), Zero.Pieces.Num(), 0);
		const FDreamCityFitResult Short = SolveCase(Case, 50);
		TestEqual(TEXT("[A]* where no A fits: empty"), static_cast<int32>(Short.Status), static_cast<int32>(EDreamCityFitStatus::Empty));
		TestEqual(TEXT("[A]* where no A fits: all of it left"), Short.Leftover, 50.0);
		const FDreamCityFitResult Pitched = SolveCase(Case, 0, EDreamCityFitMode::Pitch);
		TestEqual(TEXT("Pitch in nothing: empty"), static_cast<int32>(Pitched.Status), static_cast<int32>(EDreamCityFitStatus::Empty));
	}
	if (PrepareCase(*this, TEXT("[A]"), Case))
	{
		const FDreamCityFitResult Zero = SolveCase(Case, 0);
		TestEqual(TEXT("a required A in nothing: too short"), static_cast<int32>(Zero.Status), static_cast<int32>(EDreamCityFitStatus::TooShort));
		TestEqual(TEXT("it needs 100"), Zero.Required, 100.0);
	}
	if (PrepareCase(*this, TEXT("[P][W]+[P]"), Case))
	{
		const FDreamCityFitResult Short = SolveCase(Case, 100);
		TestEqual(TEXT("P W P in 100: too short"), static_cast<int32>(Short.Status), static_cast<int32>(EDreamCityFitStatus::TooShort));
		TestEqual(TEXT("it needs 120"), Short.Required, 120.0);
		TestEqual(TEXT("and places nothing"), Short.Pieces.Num(), 0);
	}
	if (PrepareCase(*this, TEXT("[A][Z]"), Case))
	{
		const FDreamCityFitResult Invalid = SolveCase(Case, 1000);
		TestEqual(TEXT("a symbol without size: invalid"), static_cast<int32>(Invalid.Status), static_cast<int32>(EDreamCityFitStatus::Invalid));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitTileTest, "DreamCity.Grammar.Fit.TileDividesIntoEqualPiecesWithoutHysteresis",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitTileTest::RunTest(const FString& Parameters)
{
	const FDreamCityTileResult Long = DreamCity::Fit::Tile(1000, 91);
	TestEqual(TEXT("1000 / 91 rounds to 11 pieces"), Long.Count, 11);
	TestEqual(TEXT("each 1000 / 11"), Long.Spacing, 1000.0 / 11.0, 1e-12);
	TestEqual(TEXT("scaled to the spacing"), Long.Scale, (1000.0 / 11.0) / 91.0, 1e-12);
	TestEqual(TEXT("less than half a piece is still one piece"), DreamCity::Fit::Tile(40, 91).Count, 1);
	TestEqual(TEXT("one piece stretched over all of it"), DreamCity::Fit::Tile(40, 91).Spacing, 40.0);
	TestEqual(TEXT("nothing to tile"), DreamCity::Fit::Tile(0, 91).Count, 0);

	// The count is a function of the length alone: sweeping up and back down gives the same counts, and the count
	// changes exactly where length / piece crosses a half.
	TArray<int32> Up;
	TArray<int32> Down;
	for (int32 Length = 100; Length <= 2000; ++Length)
	{
		Up.Add(DreamCity::Fit::Tile(Length, 91).Count);
	}
	for (int32 Length = 2000; Length >= 100; --Length)
	{
		Down.Insert(DreamCity::Fit::Tile(Length, 91).Count, 0);
	}
	TestTrue(TEXT("no memory of the direction of change"), Up == Down);
	bool bRule = true;
	for (int32 Length = 100; Length <= 2000; ++Length)
	{
		bRule &= Up[Length - 100] == FMath::Max(1, FMath::FloorToInt(Length / 91.0 + 0.5));
	}
	TestTrue(TEXT("n = max(1, round(length / piece)) throughout"), bRule);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitPitchTest, "DreamCity.Grammar.Fit.PitchKeepsOrDropsTheLastPieceByTheSmallerScale",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitPitchTest::RunTest(const FString& Parameters)
{
	FFitCase Case;
	if (PrepareCase(*this, TEXT("[A]*"), Case))
	{
		// 1040: ten As stretched by 1.04 (|log| 0.039) beat eleven compressed by 0.945 (|log| 0.056).
		const FDreamCityFitResult Stretched = SolveCase(Case, 1040, EDreamCityFitMode::Pitch);
		TestEqual(TEXT("1040: ten pieces"), Stretched.Pieces.Num(), 10);
		TestFalse(TEXT("1040: the overflowing piece is dropped"), Stretched.bKeptOverflow);
		TestEqual(TEXT("1040: scaled by 1.04"), Stretched.Scale, 1.04, 1e-12);
		TestEqual(TEXT("1040: each 104"), Stretched.Pieces[9].Size, 104.0, 1e-9);
		TestEqual(TEXT("1040: the last ends at the end"), Stretched.Pieces[9].Start + Stretched.Pieces[9].Size, 1040.0, 1e-9);

		// 1060: eleven compressed by 0.964 (|log| 0.037) beat ten stretched by 1.06 (|log| 0.058).
		const FDreamCityFitResult Compressed = SolveCase(Case, 1060, EDreamCityFitMode::Pitch);
		TestEqual(TEXT("1060: eleven pieces"), Compressed.Pieces.Num(), 11);
		TestTrue(TEXT("1060: the overflowing piece is kept"), Compressed.bKeptOverflow);
		TestEqual(TEXT("1060: scaled by 1060 / 1100"), Compressed.Scale, 1060.0 / 1100.0, 1e-12);

		// 60: without the overflowing piece there is no row at all, so it is kept.
		const FDreamCityFitResult Single = SolveCase(Case, 60, EDreamCityFitMode::Pitch);
		TestEqual(TEXT("60: one piece"), Single.Pieces.Num(), 1);
		TestEqual(TEXT("60: compressed to 60"), Single.Pieces[0].Size, 60.0, 1e-9);
	}
	if (PrepareCase(*this, TEXT("[W]*"), Case))
	{
		const FDreamCityFitResult Result = SolveCase(Case, 1040, EDreamCityFitMode::Pitch);
		TestEqual(TEXT("Scalable is ignored: ten pieces of 104, not ten of 100 and a stretched one"), Result.Pieces[0].Size, 104.0, 1e-9);
	}
	if (PrepareCase(*this, TEXT("[B][S]*[B]"), Case))
	{
		// Required ends scale with everything else: 1100 holds B S S S B at 1.1.
		const FDreamCityFitResult Result = SolveCase(Case, 1100, EDreamCityFitMode::Pitch);
		TestEqual(TEXT("row"), RowOf(Case, Result), FString(TEXT("B S S S B")));
		TestEqual(TEXT("the ends are scaled too"), Result.Pieces[0].Size, 55.0, 1e-9);
		TestEqual(TEXT("the middle"), Result.Pieces[1].Size, 330.0, 1e-9);
		const FDreamCityFitResult Exact = SolveCase(Case, 1000, EDreamCityFitMode::Pitch);
		TestEqual(TEXT("1000 fits B S S S B exactly"), Exact.Scale, 1.0, 1e-12);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitRepeatBudgetTest, "DreamCity.Grammar.Fit.NestedCountsShareTheRepetitionBudget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitRepeatBudgetTest::RunTest(const FString& Parameters)
{
	const int32 Limit = DreamCity::Fit::MaxIterations;
	FFitCase Case;
	const FString Boundary = FString::Printf(TEXT("[A]%d"), Limit);
	if (PrepareCase(*this, *Boundary, Case))
	{
		const FDreamCityFitResult Result = SolveCase(Case, Limit * 100.0);
		TestFalse(TEXT("a single count at the limit is allowed"), Result.bTooManyRepeats);
		TestEqual(TEXT("every required piece at the limit is placed"), Result.Pieces.Num(), Limit);
		TestEqual(TEXT("the boundary row fills its length"), Result.Status, EDreamCityFitStatus::Filled);
	}

	// Each count is legal, but their product exceeds the shared budget. Keep the uncapped row modest so a
	// regression fails assertions instead of exhausting the test process's memory.
	for (const TCHAR* Pattern : { TEXT("[[A]65]65"), TEXT("[[A]64]*") })
	{
		if (!PrepareCase(*this, Pattern, Case))
		{
			continue;
		}
		for (const EDreamCityFitMode Mode : { EDreamCityFitMode::Start, EDreamCityFitMode::Pitch })
		{
			const FString Label = FString::Printf(TEXT("%s, %s"), Pattern, Mode == EDreamCityFitMode::Pitch ? TEXT("Pitch") : TEXT("Start"));
			const FDreamCityFitResult Result = SolveCase(Case, 1000000.0, Mode);
			TestTrue(Label + TEXT(": nested iterations stop at the cap"), Result.bTooManyRepeats);
			TestTrue(Label + TEXT(": the row is nonempty and bounded"), Result.Pieces.Num() > 0 && Result.Pieces.Num() <= Limit);
			const FDreamCityFitResult Again = SolveCase(Case, 1000000.0, Mode);
			TestEqual(Label + TEXT(": deterministic row"), RowOf(Case, Again), RowOf(Case, Result));
			TestEqual(Label + TEXT(": deterministic scale"), Again.Scale, Result.Scale);
		}
	}

	if (PrepareCase(*this, TEXT("[[A]65]65"), Case))
	{
		const FDreamCityFitResult Short = SolveCase(Case, 100.0);
		TestTrue(TEXT("a too-short length also bounds required-count expansion"), Short.bTooManyRepeats);
		TestEqual(TEXT("a too-short required row places nothing"), Short.Status, EDreamCityFitStatus::TooShort);
		TestTrue(TEXT("no partial row escapes TooShort"), Short.Pieces.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitParseTest, "DreamCity.Grammar.Fit.FitStringsThatDoNotParseSayWhere",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitParseTest::RunTest(const FString& Parameters)
{
	const struct
	{
		const TCHAR* Text;
		int32 Offset;
	} Bad[] =
	{
		{ TEXT(""), 0 },
		{ TEXT("A"), 0 },
		{ TEXT("[A"), 2 },
		{ TEXT("[]"), 1 },
		{ TEXT("{A}"), 2 },
		{ TEXT("[A]0"), 3 },
		{ TEXT("[A]x"), 3 },
		{ TEXT("[A,]"), 3 },
		{ TEXT("{A: }"), 4 },
	};
	for (const auto& Case : Bad)
	{
		FDreamCityFitString Pattern;
		FString Error;
		int32 Offset = -1;
		const bool bParsed = DreamCity::Fit::Parse(Case.Text, Pattern, Error, Offset);
		TestFalse(FString::Printf(TEXT("\"%s\" does not parse"), Case.Text), bParsed);
		TestEqual(FString::Printf(TEXT("\"%s\" fails at %d (%s)"), Case.Text, Case.Offset, *Error), Offset, Case.Offset);
	}

	FDreamCityFitString Pattern;
	FString Error;
	int32 Offset = 0;
	if (TestTrue(TEXT("a well-formed string parses"), DreamCity::Fit::Parse(TEXT("[A, B]2 <C, [D]*> {A: 2.5, E: 1}+"), Pattern, Error, Offset)))
	{
		TestEqual(TEXT("five distinct symbols"), Pattern.Symbols.Num(), 5);
		TestEqual(TEXT("in order of first appearance"), Pattern.Symbols[3], FName(TEXT("D")));
		TestEqual(TEXT("where E first appears"), Pattern.SymbolOffsets[4], 27);
		TestEqual(TEXT("the root holds three groups"), Pattern.Nodes[0].NumChildren, 3);
		const FDreamCityFitNode& Choice = Pattern.Nodes[Pattern.Nodes[0].FirstChild + 2];
		TestEqual(TEXT("the third is a choice"), Choice.Kind, EDreamCityFitNodeKind::Choice);
		TestEqual(TEXT("repeated at least once"), Choice.Repeat, EDreamCityFitRepeat::OneOrMore);
		TestEqual(TEXT("its first weight"), Pattern.Nodes[Choice.FirstChild].Weight, 2.5);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
