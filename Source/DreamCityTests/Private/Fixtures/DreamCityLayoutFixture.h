// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityRoadFixture.h"

class FAutomationTestBase;

namespace DreamCityTests
{
	/** Finds a road of an input by name. */
	FDreamCityRoad* FindRoad(FDreamCityLayoutInput& Input, FStringView Name);

	/** Draws a layout's streets, lots and their fronts under Saved/DreamCity/Drawings/<Name>.svg, for a person to
	 *  look at. */
	void DrawLayout(FAutomationTestBase& Test, const FString& Name, const FDreamCityLayout& Layout);

	/** The test town (TownRoads) with its lot rules, recipes recorded. */
	FDreamCityLayoutInput TownInput();

	/** The town with something of everything: a long diagonal, a curved street, a dead end, a plaza ring, a
	 *  viaduct, and a boundary the street ends cross; lots build against each other. */
	FDreamCityLayoutInput MixedInput();

	/** The lot rules the town uses: 8 to 14 m frontages, the odd wide lot, 30 m deep, cuts within 2 degrees. */
	FDreamCityLotRules TownLotRules();

	/** Identities of one kind before and after an edit. */
	struct FIdDiff
	{
		TArray<FDreamCityId> Kept;
		TArray<FDreamCityId> Removed;
		TArray<FDreamCityId> Added;

		bool Unchanged() const
		{
			return Removed.IsEmpty() && Added.IsEmpty();
		}

		FString Describe() const;
	};

	struct FSurvival
	{
		FIdDiff ParentEdges;
		FIdDiff Nodes;
		FIdDiff SubEdges;
		FIdDiff Blocks;
		FIdDiff Lots;
	};

	FSurvival CompareLayouts(const FDreamCityLayout& Before, const FDreamCityLayout& After);

	/** Lots of one block, by identity. */
	TArray<FDreamCityId> LotsOfBlock(const FDreamCityLayout& Layout, const FDreamCityId& Block);

	/**
	 * How near the outline of a lot, sampled every 50 cm, comes to the deck of a raised road: the distance to its centreline
	 * less its half width and sidewalk, cm. Negative under a deck; a very large number where the layout has none.
	 */
	double ClosestApproachToDecks(const FDreamCityLayout& Layout, const FDreamCityLot& Lot);

	/**
	 * Whether every lot that appears or disappears sits at the end of its street's run of ordinals: what a
	 * frontage gaining or losing a lot does, and all that a geometric edit that keeps the topology may do.
	 */
	bool OnlyTrailingLotsDiffer(const FDreamCityLayout& Before, const FDreamCityLayout& After, FString& OutWhy);

	/** Runs the layout and reports a failure or an error diagnostic on the test. */
	FDreamCityLayout RunLayout(FAutomationTestBase& Test, const FDreamCityLayoutInput& Input, bool bAllowErrors = false);

	/**
	 * The layout as JSON: nodes, sub-edges, blocks, lots and diagnostic codes, each list by identity.
	 * Precision 0 writes every number with 17 significant digits, so two dumps are equal exactly when the
	 * layouts are equal to the bit; a positive precision writes that many decimals, for goldens.
	 */
	FString LayoutToJson(const FDreamCityLayout& Layout, int32 Precision);

	/** The first line where two texts differ, for messages. */
	FString FirstDifference(const FString& A, const FString& B);

	/** Tests/<Relative>.json under the plugin, compared within a tolerance; on a difference or with no
	 *  golden, the result is written as <name>.json.actual for review and the test fails. */
	bool CheckLayoutGolden(FAutomationTestBase& Test, const FString& Relative, const FDreamCityLayout& Layout);

	/** Tests/ under the plugin. */
	FString TestsDirectory();
}
