// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityGrammarIR.h"
#include "DreamCityGrammarOutput.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
#include "DreamCityLot.h"

class FAutomationTestBase;

// What the grammar tests share: lots and kits built in code, compiling a source and expanding it, and comparing two
// expansions to the bit.

namespace DreamCityTests::Grammar
{
	/** Tests/Grammar under the plugin. */
	FString GrammarDirectory();

	/** Reads Tests/Grammar/<FileName>. */
	bool LoadSource(FAutomationTestBase& Test, const FString& FileName, FString& OutSource);

	/** Compiles Source and takes the grammar named Grammar; any error fails the test with the diagnostics. */
	bool CompileGrammar(FAutomationTestBase& Test, const FString& Source, FName Grammar, FDreamCityGrammarIR& OutGrammar, const FDreamCityKit* Kit = nullptr);

	/** The test city's seed root for a seed. */
	uint64 CityRoot(int64 Seed = 1337);

	/**
	 * A lot named Name (its identity is derived from the name), its footprint counter-clockwise from the start of its
	 * front anchor edge, one category per edge, and lot.height. Front edges get a road neighbour each.
	 */
	FDreamCityLot MakeLot(const FString& Name, const TArray<FVector2D>& Polygon, const TArray<EDreamCityEdgeCategory>& Categories, double Height, int64 Seed = 1337);

	/** A Width x Depth rectangle whose front edge starts at Origin and runs along Angle degrees; the categories go
	 *  front, right side, back, left side unless given. */
	FDreamCityLot MakeRectLot(const FString& Name, const FVector2D& Origin, double AngleDegrees, double Width, double Depth, double Height,
		const TArray<EDreamCityEdgeCategory>& Categories = {}, int64 Seed = 1337);

	/** The kit Kyoto.dcg is written against. */
	FDreamCityKit KyotoKit();

	/** The kit NY_Tower.dcg is written against. */
	FDreamCityKit NyKit();

	struct FNamedLot
	{
		FString Name;
		FDreamCityLot Lot;
	};

	/** Hand-made lots for Kyoto: a narrow one (flat roof), a standard one turned 30 degrees whose storeys leave a gap,
	 *  and a corner lot with two fronts. */
	TArray<FNamedLot> KyotoLots();

	/** Hand-made lots for NY_Tower: a block turned -15 degrees and a corner trapezoid with two fronts. */
	TArray<FNamedLot> NyLots();

	/** Expands with paths and scopes recorded, and the test city's seed root. */
	FDreamCityGrammarOutput ExpandForTest(const FDreamCityLot& Lot, const FDreamCityGrammarIR& Grammar, const FDreamCityKit& Kit, int64 Seed = 1337);

	/** Every instance, polygon, roof line and diagnostic equal to the bit, in the same order. */
	bool AreBitIdentical(const FDreamCityGrammarOutput& A, const FDreamCityGrammarOutput& B, FString& OutDifference);

	bool HasDiagnostic(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code, int32 Line = 0, int32 Column = 0);

	FString DescribeDiagnostics(const TArray<FDreamCityDiagnostic>& Diagnostics);
}
