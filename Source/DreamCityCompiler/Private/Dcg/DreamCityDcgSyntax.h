// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarCodes.h"

// The .dcg front end's first two passes: the lexer turns text into tokens, the parser turns tokens into a syntax
// tree. Neither knows what a name means; the checker (DreamCityDcgChecker.cpp) does that and emits the IR.

namespace DreamCity::Dcg
{
	struct FSourcePos
	{
		int32 Line = 0;
		int32 Column = 0;
	};

	/** Offsets to lines and columns, both 1-based. */
	class FLineTable
	{
	public:
		explicit FLineTable(FStringView Source);
		FSourcePos At(int32 Offset) const;

	private:
		TArray<int32> Starts;
	};

	enum class ETokenKind : uint8
	{
		End,
		Identifier,
		Number,
		String,
		Punct,
	};

	enum class EUnit : uint8
	{
		None,
		Meter,
		Centimeter,
		Millimeter,
		Degree,
		SquareMeter,
		Percent,
	};

	struct FToken
	{
		ETokenKind Kind = ETokenKind::End;
		/** Identifier name, punctuation, a number as written, or a string's contents with escapes resolved. */
		FString Text;
		double Number = 0;
		EUnit Unit = EUnit::None;
		FSourcePos Pos;
		/** Strings: the source offset of each character of Text, so a fit string's errors point into the file. */
		TArray<int32> SourceOffsets;
		/** Strings: the source offset just past the closing quote. */
		int32 EndOffset = 0;
	};

	/** Turns source text into tokens. Problems become diagnostics and the lexer carries on after them. */
	TArray<FToken> Lex(FStringView Source, const FLineTable& Lines, TArray<FDreamCityDiagnostic>& Diagnostics);

	// ------------------------------------------------------------------ syntax tree

	enum class EAstExpr : uint8
	{
		Number,
		Bool,
		String,
		Name,
		/** Children[0] . Text */
		Member,
		/** Call: an index into FAstFile::Calls. */
		Call,
		/** Text is the operator; Children[0]. */
		Unary,
		/** Text is the operator; Children[0], Children[1]. */
		Binary,
		/** Children: condition, then, else. */
		Ternary,
		/** Children: low, high, and the skew exponent when "~ skew(k)" is given. */
		Range,
		/** ( a, b, ... ) with two or more items. */
		Tuple,
	};

	struct FAstExpr
	{
		EAstExpr Kind = EAstExpr::Number;
		FSourcePos Pos;
		double Number = 0;
		EUnit Unit = EUnit::None;
		bool bBool = false;
		FString Text;
		TArray<int32> Children;
		int32 Call = INDEX_NONE;
	};

	/** One entry of a braced argument: a name alone ({ Side, Back }) or a name and a value ({ Sym: 45cm }). */
	struct FAstItem
	{
		FString Name;
		FSourcePos Pos;
		int32 Value = INDEX_NONE;
		bool bNil = false;
	};

	struct FAstArg
	{
		/** Empty for a positional argument. */
		FString Name;
		FSourcePos Pos;
		/** An expression, or INDEX_NONE for a braced value. */
		int32 Expr = INDEX_NONE;
		bool bBraced = false;
		TArray<FAstItem> Items;
	};

	struct FAstCall
	{
		FString Name;
		FSourcePos Pos;
		TArray<FAstArg> Args;
	};

	enum class EAstTail : uint8
	{
		None,
		Successors,
		Weighted,
		Comp,
		Split,
		Terminal,
		Nil,
	};

	struct FAstAttr
	{
		FString Name;
		FSourcePos Pos;
		int32 Value = INDEX_NONE;
		bool bAuto = false;
	};

	struct FAstRule
	{
		FString Symbol;
		FSourcePos Pos;
		TArray<FAstAttr> Attrs;
		int32 Condition = INDEX_NONE;
		/** Calls of setback, extrude and the other operators, in order. */
		TArray<int32> Ops;
		EAstTail Tail = EAstTail::None;
		FSourcePos TailPos;
		/** Successors: the symbols. Weighted: the entries with their weights. */
		TArray<FAstItem> Successors;
		/** Comp, Split and Terminal: the call. */
		int32 TailCall = INDEX_NONE;
		/** Split: the fit string. */
		FString Pattern;
		FSourcePos PatternPos;
		TArray<int32> PatternOffsets;
		int32 PatternEndOffset = 0;
		/** Comp: Category: Symbol entries. */
		TArray<FAstItem> CompEntries;
	};

	struct FAstConst
	{
		FString Name;
		FSourcePos Pos;
		int32 Value = INDEX_NONE;
	};

	struct FAstGrammar
	{
		FString Name;
		FSourcePos Pos;
		/** The header's named arguments, as a call named after the grammar. */
		int32 Header = INDEX_NONE;
		TArray<FAstConst> Consts;
		TArray<FAstRule> Rules;
	};

	struct FAstImport
	{
		FString Path;
		FSourcePos Pos;
	};

	struct FAstFile
	{
		TArray<FAstExpr> Exprs;
		TArray<FAstCall> Calls;
		TArray<FAstGrammar> Grammars;
		TArray<FAstImport> Imports;
	};

	/** Builds the syntax tree. Errors become diagnostics; the parser skips to the next rule and carries on. */
	FAstFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics);

	/** The words that begin an operator, a tail or a terminal in a rule body. */
	bool IsBodyKeyword(FStringView Word);

	void AddDiagnostic(TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, EDreamCityDiagnosticSeverity Severity, const FSourcePos& Pos, const FString& Message);
}
