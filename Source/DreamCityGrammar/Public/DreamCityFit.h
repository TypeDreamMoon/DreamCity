// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityFit.generated.h"

class FDreamCityRandom;

/**
 * The one-dimensional fitter: a fit string such as "[Post][Lattice]+[Post]" and a length in, a row of pieces out.
 *
 * The fit-string language is the one UE's PCG shape grammar uses, spelled the same way:
 *   [A]          A once                     [A]3       A exactly three times
 *   [A]*         A as often as it fits      [A]+       A once, then as often as it fits
 *   [A, B]*      A then B, as a group       <A, B, C>  the first of A, B, C that fits
 *   {A: 2, B: 1} one of A or B, drawn by weight
 * Groups nest, and any group takes a repetition. The top level is a row of groups.
 *
 * This is the only fitting implementation in DreamCity: the grammar's split, the kit editor's preview and any
 * other tool call it, so what a preview shows is what a build makes. Docs/Grammar.md spells out its exact rules.
 */

UENUM()
enum class EDreamCityFitNodeKind : uint8
{
	/** One symbol. */
	Symbol,
	/** [ ... ]: the children in order. */
	Sequence,
	/** < ... >: the first child that fits. */
	Priority,
	/** { ... }: one child, drawn by weight. */
	Choice,
};

UENUM()
enum class EDreamCityFitRepeat : uint8
{
	Once,
	/** Exactly Count times. */
	Count,
	/** '*': as often as it fits, possibly never. */
	ZeroOrMore,
	/** '+': once, then as often as it fits. */
	OneOrMore,
};

USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityFitNode
{
	GENERATED_BODY()

	UPROPERTY()
	EDreamCityFitNodeKind Kind = EDreamCityFitNodeKind::Symbol;

	UPROPERTY()
	EDreamCityFitRepeat Repeat = EDreamCityFitRepeat::Once;

	UPROPERTY()
	int32 Count = 1;

	/** Symbol nodes: an index into FDreamCityFitString::Symbols. */
	UPROPERTY()
	int32 Symbol = INDEX_NONE;

	/** A child of a Choice: its weight. */
	UPROPERTY()
	double Weight = 1.0;

	/** Groups: the children are Nodes[FirstChild .. FirstChild + NumChildren - 1]. */
	UPROPERTY()
	int32 FirstChild = INDEX_NONE;

	UPROPERTY()
	int32 NumChildren = 0;
};

/** A parsed fit string. Nodes[0] is the root: a Sequence, placed once, whose children are the top-level groups. */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityFitString
{
	GENERATED_BODY()

	/** The distinct case-sensitive spellings, in order of first appearance. FNames may compare equal; use indices. */
	UPROPERTY()
	TArray<FName> Symbols;

	/** Per symbol, the character offset of its first appearance in Text. */
	UPROPERTY()
	TArray<int32> SymbolOffsets;

	UPROPERTY()
	TArray<FDreamCityFitNode> Nodes;

	/** The string as written. */
	UPROPERTY()
	FString Text;
};

UENUM()
enum class EDreamCityFitMode : uint8
{
	/** Scalable pieces absorb what is left; without any, the row is centred and the gap reported. */
	Center,
	/** As Center, but an unfilled row starts at the beginning. */
	Start,
	/** As Center, but an unfilled row ends at the end. */
	End,
	/**
	 * Every piece is scaled by one factor so the row fills the length exactly. Greedy filling stops at the first
	 * piece that does not fit; the row keeps it and compresses, or drops it and stretches, whichever scale is
	 * closer to 1 (the smaller |log s|). Scalable marks are ignored.
	 */
	Pitch,
};

/** What the fitter needs to know about one symbol of the string. */
struct FDreamCityFitSymbol
{
	/** Nominal length along the fitted axis, cm. Must be positive. */
	double Size = 0;
	bool bScalable = false;
};

struct FDreamCityFitPiece
{
	/** An index into FDreamCityFitString::Symbols. */
	int32 Symbol = INDEX_NONE;
	/** Where the piece starts and how long it is, cm from the start of the length. */
	double Start = 0;
	double Size = 0;
	/** Size over the symbol's nominal size. */
	double Scale = 1;
};

enum class EDreamCityFitStatus : uint8
{
	/** The pieces fill the length. */
	Filled,
	/** The pieces are shorter than the length and nothing could absorb the rest: Leftover cm are unfilled. */
	Gap,
	/** The pieces the string requires are longer than the length (Required cm): nothing is placed. */
	TooShort,
	/** Nothing to place: a zero length, or a string whose every part is optional and none fits. */
	Empty,
	/** A symbol has no positive size, or the string is malformed. Nothing is placed. */
	Invalid,
};

struct FDreamCityFitResult
{
	EDreamCityFitStatus Status = EDreamCityFitStatus::Empty;
	TArray<FDreamCityFitPiece> Pieces;
	/** Gap: the unfilled length. */
	double Leftover = 0;
	/** TooShort: the length the required pieces need. */
	double Required = 0;
	/** Pitch: the factor every piece was scaled by. */
	double Scale = 1;
	/** Pitch: whether the piece that overflowed was kept (and the row compressed) rather than dropped. */
	bool bKeptOverflow = false;
	/** A repetition ran into the iteration cap; what was placed until then is kept. */
	bool bTooManyRepeats = false;
};

/** n = max(1, round(Length / Piece)) pieces of Length / n each: equal division, a pure function of its inputs. */
struct FDreamCityTileResult
{
	int32 Count = 0;
	double Spacing = 0;
	/** Spacing over the nominal piece length. */
	double Scale = 0;
};

namespace DreamCity::Fit
{
	/** A repetition stops after this many iterations, whatever still fits. */
	inline constexpr int32 MaxIterations = 4096;

	/** Parses a fit string. On failure OutErrorOffset is the character offset the problem was found at. */
	DREAMCITYGRAMMAR_API bool Parse(FStringView Text, FDreamCityFitString& Out, FString& OutError, int32& OutErrorOffset);

	/** The shortest length the string can be placed in: required pieces only, the smallest option of each choice. */
	DREAMCITYGRAMMAR_API double MinimumLength(const FDreamCityFitString& Pattern, TArrayView<const FDreamCityFitSymbol> Symbols);

	/**
	 * Fits the string into Length. Sizes are indexed like Pattern.Symbols. Choices draw from Random; nothing else
	 * does, and a string without choices never touches it.
	 */
	DREAMCITYGRAMMAR_API FDreamCityFitResult Solve(const FDreamCityFitString& Pattern, TArrayView<const FDreamCityFitSymbol> Symbols,
		double Length, EDreamCityFitMode Mode, FDreamCityRandom& Random);

	/** Equal division for Fit = Tile. A zero length or piece gives zero pieces. */
	DREAMCITYGRAMMAR_API FDreamCityTileResult Tile(double Length, double Piece);
}
