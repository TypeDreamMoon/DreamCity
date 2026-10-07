// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"

class FAutomationTestBase;

namespace DreamCityTests
{
	/** The twin towns' districts, by their index in the definition. */
	enum ETwinDistrict
	{
		OldDistrict,
		QuarterDistrict,
		DenseDistrict,
		SparseDistrict,
		NewDistrict,
	};

	/**
	 * A city of four districts on two levels, 400 m by 300 m inside a boundary, quartered by two arterials. The old
	 * town is wherever the named old-town area is: organic lanes, low Kyoto houses and one market block. The south-east
	 * quarter is a patchwork whose patches are dense or sparse by the noise field, each with a grid of its own.
	 * Everything else is the new town: a grid, heights that drift with noise from NewLow to NewHigh (cm), a share of
	 * park.
	 */
	FDreamCityDefinition TwinTowns(double NewLow = 1200.0, double NewHigh = 4000.0);

	/** Splines by path, as the editor reads them from the level. */
	class FDctSplineTable final : public IDreamCityDctSplines
	{
	public:
		TMap<FString, TArray<FDreamCityDctSpline>> Paths;
		TMap<FString, FDreamCityPaint> Paints;

		void Add(const FString& Path, const FGuid& Guid, const TArray<FVector>& Points, bool bClosed = false);
		virtual bool Read(const FString& Path, TArray<FDreamCityDctSpline>& OutSplines) const override;
		virtual bool ReadPaint(const FString& Path, FDreamCityPaint& OutPaint) const override;
	};

	/** The splines Island.dct reads, as the level holds them: Island/Coast, a closed wobbly ring 300 m across, and the
	 *  arterials Island/A, west to east, and Island/B, south to north, each a gentle wave; their ids are NameGuid of
	 *  Coast, A and B. */
	FDctSplineTable IslandSplines();

	/** Reads Tests/City/<FileName>. */
	bool LoadCitySource(FAutomationTestBase& Test, const FString& FileName, FString& OutSource);

	/** The twin towns written as a .dct. It compiles to TwinTowns() except for the boundary's source GUID: the text
	 *  draws the boundary, and so names it Boundary where TwinTowns() calls it Edge. */
	const TCHAR* TwinTownsSource();
}
