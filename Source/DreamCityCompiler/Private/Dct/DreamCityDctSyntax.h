// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Text/DreamCityTextSyntax.h"

// The .dct front end's syntax tree. A .dct file is nested statements, and the parser knows only their shapes:
//
//     word [Name] [(args)] { statements }      a block: city, network, class, district, patch, pipeline
//     word Name = value;                       a declaration: area
//     Name = value;                            a property
//     Name(args);                              a call: a pipeline's operators
//
// A value is an expression or a braced set, { A: 3, B: 1 }. Which words, properties and calls may stand where is the
// checker's business (DreamCityDctChecker.cpp).

namespace DreamCity::Dct
{
	using Text::EAstExpr;
	using Text::ETokenKind;
	using Text::FAstArg;
	using Text::FAstCall;
	using Text::FAstExpr;
	using Text::FLineTable;
	using Text::FSourcePos;
	using Text::FToken;
	using Text::AddDiagnostic;

	/** The codes the shared passes report under in .dct. */
	const Text::FTextCodes& TextCodeTable();

	/** One entry of a braced set: Name, Name: value, or with arguments after either, as in Market: 1(Where = ...). */
	struct FDctItem
	{
		FString Name;
		FSourcePos Pos;
		/** The arguments after the name, as a call named after it; INDEX_NONE without. */
		int32 Args = INDEX_NONE;
		int32 Value = INDEX_NONE;
		/** The arguments after the value, as a call named after the entry; INDEX_NONE without. */
		int32 ValueArgs = INDEX_NONE;
	};

	enum class EDctStatement : uint8
	{
		Property,
		Block,
		Declaration,
		Call,
	};

	struct FDctStatement
	{
		EDctStatement Kind = EDctStatement::Property;
		FSourcePos Pos;

		/** Blocks and declarations: the word that opens them, such as district or area. */
		FString Keyword;

		/** A property's or a call's name, or the declared name; empty for a block without one, such as network. */
		FString Name;
		FSourcePos NamePos;

		/** Blocks: the arguments after the name, as a call; calls: the call. */
		int32 Call = INDEX_NONE;

		/** Properties and declarations: an expression, or a braced set. */
		int32 Value = INDEX_NONE;
		bool bSet = false;
		TArray<FDctItem> Items;
		FSourcePos ValuePos;

		/** Blocks: their statements, by index into FDctFile::Statements. */
		TArray<int32> Children;
	};

	struct FDctImport
	{
		FString Path;
		FSourcePos Pos;
	};

	struct FDctFile : Text::FAstExprs
	{
		TArray<FDctStatement> Statements;

		/** The statements at the top of the file. */
		TArray<int32> Top;

		TArray<FDctImport> Imports;
	};

	/** Builds the syntax tree. Errors become diagnostics; the parser skips to the next statement and carries on. */
	FDctFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics);
}
