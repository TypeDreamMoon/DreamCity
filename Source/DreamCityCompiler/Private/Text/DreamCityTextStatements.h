// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Text/DreamCityTextSyntax.h"

// Files made of nested statements -- .dct and .dck -- and the parser that reads them. The parser knows only their
// shapes:
//
//     word [Name | "name"] [(args)] { statements }    a block: city, network, district, kit, a kit's slot
//     word Name = value;                             a declaration: area, category
//     Name = value;                                  a property
//     Name(args);                                    a call: a pipeline's operators
//
// A value is an expression or a braced set, { A: 3, B: 1 }. Which words, properties and calls may stand where is each
// language's checker's business.

namespace DreamCity::Text
{
	/** One entry of a braced set: Name, Name: value, or with arguments after either, as in Market: 1(Where = ...); or
	 *  "a string" in place of the name, with no arguments after it. */
	struct FSetItem
	{
		FString Name;
		/** The name was a string. */
		bool bQuoted = false;
		FSourcePos Pos;
		/** The source offset of the name. */
		int32 Offset = 0;
		/** The arguments after the name, as a call named after it; INDEX_NONE without. */
		int32 Args = INDEX_NONE;
		int32 Value = INDEX_NONE;
		/** The arguments after the value, as a call named after the entry; INDEX_NONE without. */
		int32 ValueArgs = INDEX_NONE;
	};

	enum class EStatement : uint8
	{
		Property,
		Block,
		Declaration,
		Call,
	};

	struct FStatement
	{
		EStatement Kind = EStatement::Property;
		FSourcePos Pos;

		/** Blocks and declarations: the word that opens them, such as district or area. */
		FString Keyword;

		/** A property's or a call's name, or the declared name; empty for a block without one, such as network. */
		FString Name;
		FSourcePos NamePos;

		/** The block's name was written as a string, as a kit names its package: kit "@studio/kits/Brick" { ... }. */
		bool bQuotedName = false;

		/** Blocks: the arguments after the name, as a call; calls: the call. */
		int32 Call = INDEX_NONE;

		/** Properties and declarations: an expression, or a braced set. */
		int32 Value = INDEX_NONE;
		bool bSet = false;
		TArray<FSetItem> Items;
		FSourcePos ValuePos;

		/** Blocks: their statements, by index into FStatementFile::Statements. */
		TArray<int32> Children;

		// Where the statement stands in the source, as offsets, so a tool can rewrite one part of it and leave every
		// other character alone.

		/** From the statement's first token to just past its ';' or its '}'. */
		int32 Begin = 0;
		int32 End = 0;

		/** Properties and declarations: from the value's first token to just past its last. */
		int32 ValueBegin = 0;
		int32 ValueEnd = 0;

		/** Blocks: the offsets of their braces; CloseBrace is INDEX_NONE for a block never closed. */
		int32 OpenBrace = INDEX_NONE;
		int32 CloseBrace = INDEX_NONE;
	};

	struct FStatementImport
	{
		FString Path;
		FSourcePos Pos;
	};

	struct FStatementFile : FAstExprs
	{
		TArray<FStatement> Statements;

		/** The statements at the top of the file. */
		TArray<int32> Top;

		TArray<FStatementImport> Imports;
	};

	/** Builds the syntax tree. Errors become diagnostics under Codes; the parser skips to the next statement and carries
	 *  on. */
	FStatementFile ParseStatements(TArray<FToken> Tokens, const FTextCodes& Codes, TArray<FDreamCityDiagnostic>& Diagnostics);
}
