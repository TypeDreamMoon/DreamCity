// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityEnvironment.generated.h"

class UDreamCityData;
struct FDreamCityOpenCut;

// What a city is to what grows and lies round it -- trees and grass, a PCG ecology, a landscape: where the city has built,
// how far a place is from what it built and from its edge, and how high the ground it draws is, on a square grid over the
// city and round it. Baked with the city (UDreamCityData::Environment), so a tool that reads it needs nothing of DreamCity
// but the asset; Environment.md.

/** The city's environment at a place. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityEnvironmentSample
{
	GENERATED_BODY()

	/** How much of it the city has built on, 0 to 1: its roads, sidewalks and crossings, its plazas, its lots, its walls, the
	 *  decks and piers of its raised roads, its rail lines. Parks, open ground and water are not built. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float Occupancy = 0.0f;

	/** How far it is from the nearest of what the city built, cm: 0 on it. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float DistanceToBuilt = 0.0f;

	/** How far it is from the edge of the city's land -- its blocks, out to the middles of the roads round them -- cm:
	 *  negative inside, positive outside. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float DistanceToEdge = 0.0f;

	/** Whether the city draws ground there, and how high: the land of its blocks, parks and plazas, else the streets on it --
	 *  under a raised road the land under it, over a tunnel the land over it. */
	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	bool bGround = false;

	UPROPERTY(BlueprintReadOnly, Category = "Dream City")
	float GroundHeight = 0.0f;
};

/**
 * A city's environment on a square grid, a sample at the middle of each cell, row by row with X fastest: Origin is the
 * middle of the cell at the smallest X and Y. Beyond the grid there is nothing built and no ground of the city's, and the
 * distances go on growing.
 */
USTRUCT()
struct DREAMCITYELEMENTS_API FDreamCityEnvironment
{
	GENERATED_BODY()

	UPROPERTY()
	FVector2D Origin = FVector2D::ZeroVector;

	/** How wide a cell is, cm. */
	UPROPERTY()
	double Cell = 0.0;

	UPROPERTY()
	int32 Columns = 0;

	UPROPERTY()
	int32 Rows = 0;

	/** How much of each cell is built, 0 to 255. */
	UPROPERTY()
	TArray<uint8> Occupancy;

	/** How far each cell's middle is from what is built, dm, at most 65535. */
	UPROPERTY()
	TArray<uint16> ToBuilt;

	/** How far each cell's middle is from the edge of the city's land, dm, negative inside, within the range of an int16. */
	UPROPERTY()
	TArray<int16> ToEdge;

	/** Whether the city draws ground at each cell's middle, and how high, cm. */
	UPROPERTY()
	TArray<uint8> Ground;

	UPROPERTY()
	TArray<float> Height;

	bool IsSet() const;

	/** The environment at a point: between the samples of the four cells round it; ground only where some of them have it. */
	FDreamCityEnvironmentSample Sample(const FVector2D& Point) const;

	/** The rectangle the grid covers, cm: its smallest corner and its size. */
	FBox2D Area() const;
};

/** How a city is written into a landscape (ADreamCityActor::WriteToLandscape). */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityLandscapeWrite
{
	GENERATED_BODY()

	/** The landscape's edit layer the city is written into, made where it has none: one of the city's own, so the landscape's
	 *  other layers stay as they are, the city is written again over what it wrote before, and taking the layer away takes
	 *  the city out. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName EditLayer = TEXT("DreamCity");

	/** How far under the city's ground the landscape lies there, cm: the city draws its own ground over it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Units = "cm"))
	float Sink = 20.0f;

	/** Over how far beyond the city's ground the landscape eases back to its own height, cm. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (Units = "cm", ClampMin = "0"))
	float Blend = 3000.0f;

	/** A layer of the landscape's to paint where the city has built -- its roads, its lots -- as much as it has; none to
	 *  paint nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	FName PaintLayer;
};

/** The city's ground reached out from over an environment's grid: for each cell how far it is from the nearest where the
 *  city draws ground, cm, and how high that ground is. */
struct DREAMCITYELEMENTS_API FDreamCityGroundReach
{
	TArray<float> Distance;
	TArray<float> Height;
};

namespace DreamCity
{
	/** How far each cell of an environment is from the city's ground, along the grid, and that ground's height. */
	DREAMCITYELEMENTS_API FDreamCityGroundReach ReachOfGround(const FDreamCityEnvironment& Environment);

	/**
	 * The height a landscape should have at a point whose own height is Own (cm, world): Sink under the city's ground where
	 * the city draws it, easing back to Own over Blend beyond it, Own further off.
	 */
	DREAMCITYELEMENTS_API double LandscapeHeightAt(const FDreamCityEnvironment& Environment, const FDreamCityGroundReach& Reach, const FVector2D& Point, double Own,
		const FDreamCityLandscapeWrite& Write);

	/**
	 * Where the city opens the ground -- in a cutting a sunken road or line runs in, out to the outsides of its walls
	 * (UDreamCityData::Cuts) -- the height a landscape should have at a point there: Sink under the cutting's floor, its floor
	 * that of the nearest point of its outline; Height where that is lower, and outside every cutting.
	 */
	DREAMCITYELEMENTS_API double CutLandscapeAt(TConstArrayView<FDreamCityOpenCut> Cuts, const FVector2D& Point, double Height, const FDreamCityLandscapeWrite& Write);

	/** How wide an environment's cells are unless asked otherwise, cm. */
	inline constexpr double EnvironmentCell = 400.0;

	/** How far round what a city drew its environment reaches, cm: so what grows can thin out towards it. */
	inline constexpr double EnvironmentMargin = 20000.0;

	/** A baked city's environment, from what it drew -- its surfaces -- and its lots and blocks, on cells Cell wide. */
	DREAMCITYELEMENTS_API FDreamCityEnvironment MakeEnvironment(const UDreamCityData& City, double Cell = EnvironmentCell);
}
