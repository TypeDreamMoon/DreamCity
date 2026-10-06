// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.generated.h"

UENUM()
enum class EDreamCityDiagnosticSeverity : uint8
{
	Info,
	Warning,
	Error,
};

/**
 * One message from the .dcg front end or from expanding a lot. The code says what went wrong independently of the
 * wording: DCG1xxx for lexing and parsing, DCG2xxx for meaning, DCG5xxx for geometry found while expanding. Line and
 * column are 1-based and point into the .dcg source; expansion reports the position of the rule, operator or
 * terminal that ran into the problem.
 */
USTRUCT()
struct DREAMCITYGRAMMAR_API FDreamCityDiagnostic
{
	GENERATED_BODY()

	UPROPERTY()
	FString Code;

	UPROPERTY()
	EDreamCityDiagnosticSeverity Severity = EDreamCityDiagnosticSeverity::Error;

	UPROPERTY()
	FString Message;

	UPROPERTY()
	int32 Line = 0;

	UPROPERTY()
	int32 Column = 0;

	/** Expansion reports a problem once per code and source position; this counts how often it happened in the lot. */
	UPROPERTY()
	int32 Count = 1;

	/** "12:5: error DCG2001: ..." */
	FString ToString() const;

	static const TCHAR* SeverityName(EDreamCityDiagnosticSeverity Severity);
};

/** The codes, so tests and tools name them instead of repeating strings. Docs/Grammar.md lists what each means. */
namespace DreamCity::GrammarCodes
{
	// Lexing and parsing.
	inline const TCHAR* const UnknownCharacter = TEXT("DCG1001");
	inline const TCHAR* const UnterminatedString = TEXT("DCG1002");
	inline const TCHAR* const UnterminatedComment = TEXT("DCG1003");
	inline const TCHAR* const BadNumber = TEXT("DCG1004");
	inline const TCHAR* const BadEscape = TEXT("DCG1005");
	inline const TCHAR* const Expected = TEXT("DCG1010");
	inline const TCHAR* const UnexpectedToken = TEXT("DCG1011");
	inline const TCHAR* const NothingMayFollow = TEXT("DCG1012");
	inline const TCHAR* const BadFitString = TEXT("DCG1020");

	// Meaning.
	inline const TCHAR* const UnknownSymbol = TEXT("DCG2001");
	inline const TCHAR* const DuplicateName = TEXT("DCG2002");
	inline const TCHAR* const UnknownName = TEXT("DCG2003");
	inline const TCHAR* const UnknownArgument = TEXT("DCG2004");
	inline const TCHAR* const MissingArgument = TEXT("DCG2005");
	inline const TCHAR* const WrongArgument = TEXT("DCG2006");
	inline const TCHAR* const DuplicateArgument = TEXT("DCG2007");
	inline const TCHAR* const Dimension = TEXT("DCG2010");
	inline const TCHAR* const UnreachableRule = TEXT("DCG2020");
	inline const TCHAR* const SymbolCase = TEXT("DCG2021");
	inline const TCHAR* const MissingSize = TEXT("DCG2030");
	inline const TCHAR* const AutoOnNonTerminal = TEXT("DCG2031");
	inline const TCHAR* const ConflictingSize = TEXT("DCG2032");
	inline const TCHAR* const OverrideNotInPattern = TEXT("DCG2033");
	inline const TCHAR* const NotConstant = TEXT("DCG2040");
	inline const TCHAR* const NoStartSymbol = TEXT("DCG2050");
	inline const TCHAR* const BadComp = TEXT("DCG2060");
	inline const TCHAR* const UnknownKitSlot = TEXT("DCG2070");
	inline const TCHAR* const Reserved = TEXT("DCG2080");
	inline const TCHAR* const ImportNotResolved = TEXT("DCG2090");

	// Expanding a lot.
	inline const TCHAR* const BadLot = TEXT("DCG5001");
	inline const TCHAR* const NotApplicable = TEXT("DCG5002");
	inline const TCHAR* const PolygonCollapsed = TEXT("DCG5010");
	inline const TCHAR* const PartySetBack = TEXT("DCG5011");
	inline const TCHAR* const PartyBuiltTwice = TEXT("DCG5012");
	inline const TCHAR* const SplitGap = TEXT("DCG5020");
	inline const TCHAR* const SplitTooShort = TEXT("DCG5021");
	inline const TCHAR* const BadSize = TEXT("DCG5022");
	inline const TCHAR* const TooManyRepeats = TEXT("DCG5023");
	inline const TCHAR* const RoofConcave = TEXT("DCG5030");
	inline const TCHAR* const RoofNoPitch = TEXT("DCG5031");
	inline const TCHAR* const DepthExceeded = TEXT("DCG5040");
	inline const TCHAR* const BudgetExceeded = TEXT("DCG5041");
	inline const TCHAR* const MissingKitSlot = TEXT("DCG5050");
	inline const TCHAR* const MissingLotValue = TEXT("DCG5051");
	inline const TCHAR* const BadValue = TEXT("DCG5060");
}
