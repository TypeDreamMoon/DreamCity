// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarCodes.h"
#include "Text/DreamCityTextStatements.h"
#include "Text/DreamCityTextSyntax.h"

// The .dcg front end's syntax tree. The shared lexer turns text into tokens and the parser, built on the shared value
// parser, turns them into rules and grammars. Neither knows what a name means; the checker (DreamCityDcgChecker.cpp)
// does that and emits the IR.

namespace DreamCity::Dcg
{
	using Text::EAstExpr;
	using Text::ETokenKind;
	using Text::EUnit;
	using Text::FAstArg;
	using Text::FAstCall;
	using Text::FAstExpr;
	using Text::FAstItem;
	using Text::FLineTable;
	using Text::FSourcePos;
	using Text::FToken;
	using Text::AddDiagnostic;

	/** The codes the shared passes report under in .dcg. */
	const Text::FTextCodes& TextCodeTable();

	enum class EAstTail : uint8
	{
		None,
		Successors,
		Weighted,
		Comp,
		Split,
		Terminal,
		Nil,
		Scatter,
		Occupy,
		Lining,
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
		/** Qualified by the groups it is written in: L00.Cell for a rule of Cell written in L00 { ... }. */
		FString Symbol;
		/** The group it is written in, qualified -- L00, or L00.Bay -- or empty at the grammar's top. A name it reads is
		 *  looked for in its own symbol's group first, then in each group it is written in, inner first, then at the top. */
		FString Group;
		FSourcePos Pos;
		TArray<FAstAttr> Attrs;
		int32 Condition = INDEX_NONE;
		/** Calls of setback, extrude and the other operators, in order. */
		TArray<int32> Ops;
		EAstTail Tail = EAstTail::None;
		FSourcePos TailPos;
		/** Successors: the symbols. Weighted: the entries with their weights. Scatter: the symbol it strews. */
		TArray<FAstItem> Successors;
		/** Comp, Split, Scatter and Terminal: the call. */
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

	/** A grammar, or a street profile: profile blocks are written as grammar blocks are. */
	struct FAstGrammar
	{
		FString Name;
		FSourcePos Pos;
		bool bProfile = false;
		/** The header's named arguments, as a call named after the grammar. */
		int32 Header = INDEX_NONE;
		TArray<FAstConst> Consts;
		TArray<FAstRule> Rules;
	};

	/** A table of a file's own -- a settle table, a brands table, an adverts table -- its block's statements, read by the shared statement parser as
	 *  a .dct's are (Text/DreamCityTextStatements.h), the block itself the one statement at its top. */
	struct FAstTable
	{
		FString Name;
		FSourcePos Pos;
		Text::FStatementFile Statements;
	};

	/** preset Name { ... }: its statements, read as a .dct's are, and where its text between the braces lies. */
	struct FAstPreset
	{
		FString Name;
		FSourcePos Pos;
		Text::FStatementFile Statements;
		int32 BodyBegin = 0;
		int32 BodyEnd = 0;
		FSourcePos BodyPos;
	};

	struct FAstImport
	{
		FString Path;
		FSourcePos Pos;
	};

	struct FAstFile : Text::FAstExprs
	{
		TArray<FAstGrammar> Grammars;
		TArray<FAstTable> Settles;
		TArray<FAstTable> Brands;
		TArray<FAstTable> Adverts;
		TArray<FAstTable> Names;
		TArray<FAstPreset> Presets;
		TArray<FAstImport> Imports;
	};

	/** Builds the syntax tree. Errors become diagnostics; the parser skips to the next rule and carries on. */
	FAstFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics);

	/** The words that begin an operator, a tail or a terminal in a rule body, or a case of a switch. */
	bool IsBodyKeyword(FStringView Word);
}
