// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityKit.h"

class FAutomationTestBase;

// What the grammar tests share: kits built in code, reading and compiling sources, and describing diagnostics.

namespace DreamCityTests::Grammar
{
	/** Tests/Grammar under the plugin. */
	FString GrammarDirectory();

	/** Reads Tests/Grammar/<FileName>. */
	bool LoadSource(FAutomationTestBase& Test, const FString& FileName, FString& OutSource);

	/** Compiles Source and takes the grammar named Grammar; any error fails the test with the diagnostics. */
	bool CompileGrammar(FAutomationTestBase& Test, const FString& Source, FName Grammar, FDreamCityGrammarIR& OutGrammar, const FDreamCityKit* Kit = nullptr);

	/** The kit Kyoto.dcg is written against. */
	FDreamCityKit KyotoKit();

	/** The kit NY_Tower.dcg is written against. */
	FDreamCityKit NyKit();

	bool HasDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, int32 Line = 0, int32 Column = 0);

	FString DescribeDiagnostics(const TArray<FDreamCityDiagnostic>& Diagnostics);
}
