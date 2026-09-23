// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Fixtures/DreamCityBaselineChain.h"

namespace DreamCityTests
{
	/** One road of a junction case, converted to centimetres. */
	struct FCaseRoad
	{
		FString Class;
		double Width = 0;
		bool bClosed = false;
		FPolygon2 Points;
	};

	/** A road layout where junction shaping goes wrong in a way seen in practice (Tests/Cases/Junctions.json). */
	struct FJunctionCase
	{
		FString Name;
		FString Summary;
		FString Expected;
		TArray<FCaseRoad> Roads;
	};

	bool LoadJunctionCases(TArray<FJunctionCase>& OutCases, FString& OutError);

	/** The case as baseline-chain input. The chain insets every block by one half width, 6 m, whatever the
	 *  roads' own widths: it records what stock elements do with the layout, not a shaped junction. Its golden
	 *  is Tests/Baseline/Cases/<Name>.json. */
	FBaselineInput ToBaselineInput(const FJunctionCase& Case);
}
