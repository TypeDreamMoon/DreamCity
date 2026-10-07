// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Text/DreamCityTextStatements.h"

// The .dct front end's syntax tree: the shared statement file (Text/DreamCityTextStatements.h), read with .dct's codes.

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

	using FDctItem = Text::FSetItem;
	using EDctStatement = Text::EStatement;
	using FDctStatement = Text::FStatement;
	using FDctImport = Text::FStatementImport;
	using FDctFile = Text::FStatementFile;

	/** The codes the shared passes report under in .dct. */
	const Text::FTextCodes& TextCodeTable();

	/** Builds the syntax tree. Errors become diagnostics; the parser skips to the next statement and carries on. */
	FDctFile Parse(TArray<FToken> Tokens, TArray<FDreamCityDiagnostic>& Diagnostics);
}
