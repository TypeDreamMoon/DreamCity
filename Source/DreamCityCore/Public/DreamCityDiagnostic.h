// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "DreamCityDiagnostic.generated.h"

/** A place in a text source: its 1-based line and column, 0 where there is none. */
struct FDreamCitySourcePosition
{
	int32 Line = 0;
	int32 Column = 0;

	bool IsSet() const
	{
		return Line > 0;
	}
};

UENUM()
enum class EDreamCityDiagnosticSeverity : uint8
{
	Info,
	Warning,
	Error,
};

/**
 * One message for a person, from any part of DreamCity: the front ends, the layout, expanding a lot. The code says
 * what went wrong independently of the wording -- DCG for building grammars, DCT for cities, each module's page lists
 * its own. Line and column are 1-based and point into the source the message is about, or are 0 where there is no
 * source position; Ids are the entities it concerns.
 */
USTRUCT()
struct DREAMCITYCORE_API FDreamCityDiagnostic
{
	GENERATED_BODY()

	UPROPERTY()
	FString Code;

	UPROPERTY()
	EDreamCityDiagnosticSeverity Severity = EDreamCityDiagnosticSeverity::Error;

	UPROPERTY()
	FString Message;

	/** The source file Line and Column are in, when a compile reads more than one; empty otherwise. */
	UPROPERTY()
	FString File;

	UPROPERTY()
	int32 Line = 0;

	UPROPERTY()
	int32 Column = 0;

	/** Expansion reports a problem once per code and source position; this counts how often it happened in the lot. */
	UPROPERTY()
	int32 Count = 1;

	UPROPERTY()
	TArray<FDreamCityId> Ids;

	/** The object in a level the message is about -- a zone drawn there -- by its path name; empty when it is about a source. */
	UPROPERTY()
	FString Object;

	/** "Kyoto.dcg:12:5: error DCG2001: ...", without the file or the position where there is none. */
	FString ToString() const;

	static const TCHAR* SeverityName(EDreamCityDiagnosticSeverity Severity);
};
