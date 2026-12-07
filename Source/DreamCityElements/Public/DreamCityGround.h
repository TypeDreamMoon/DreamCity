// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Engine/EngineTypes.h"
#include "Engine/HitResult.h"
#include "DreamCityGround.generated.h"

class UDreamCityData;
class UWorld;
enum class EDreamCitySurfaceKind : uint8;

/** Whether what a world draws of its cities collides under a point yet (DreamCity::Ground::CollisionAt). */
UENUM(BlueprintType)
enum class EDreamCityGroundCollision : uint8
{
	/** A cell drawn there, its ground colliding. */
	Ready,
	/** A cell drawn there, its ground not colliding yet: cooked as it is drawn, on another thread, and done a few frames on. */
	Cooking,
	/** No cell of any city drawn there: not loaded yet, or no city there. */
	NotDrawn,
};

/** How a city's ground is made to collide (Project Settings, Dream City Ground). */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Ground"))
class DREAMCITYELEMENTS_API UDreamCityGroundSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/**
	 * In a game's world, the ground of a cell drawn as the game runs -- a city grown or drawn as it plays -- made to collide in
	 * the frame it is drawn, not cooked on another thread and colliding a few frames on: what is dropped there, or looked down
	 * at, finds it at once, at the cost of the cooking in that frame. A baked cell's ground collides as it streams in
	 * either way. Off, ask DreamCity::Ground::CollisionAt before trusting a ray there, and HeightAt meanwhile.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Ground")
	bool bCollideAtOnce = false;

	virtual FName GetCategoryName() const override
	{
		return TEXT("Plugins");
	}
};

/** One layer of a city's ground over a point (DreamCity::Ground::HeightsAt): how high it is there, cm, and what it is. */
struct FDreamCityGroundLayer
{
	double Z = 0.0;
	EDreamCitySurfaceKind Kind{};
};

/** How DreamCity::Ground::Trace looks down. */
struct FDreamCityGroundTrace
{
	/** The channel a ray down is traced on where it may hit anything, not the ground alone. */
	ECollisionChannel Channel = ECC_Visibility;

	/** Only a city's ground, as HeightsAt has its layers: its cells' surfaces traced down past what of them is no ground -- a
	 *  roof, a wire over the street -- and nothing else, not a bench, a bin or a piece standing on it; else anything on
	 *  Channel. */
	bool bGroundOnly = true;

	/** From how high down to how low it looks, cm: under a raised road or a platform, Top below it finds the ground there. */
	double Top = 1.0e6;
	double Bottom = -1.0e6;
};

namespace DreamCity::Ground
{
	/**
	 * Whether a world's cities' ground collides under Point yet: a cell drawn there -- a baked cell's actor streamed in, a
	 * cell grown as the game runs, a city's preview drawn in a game -- whose ground collides now; one whose ground is still
	 * cooking; or none drawn there. A ray down at a point not Ready may miss the ground: HeightAt has it meanwhile. Game thread.
	 */
	DREAMCITYELEMENTS_API EDreamCityGroundCollision CollisionAt(const UWorld& World, const FVector2D& Point);

	/** Whether a surface of Kind is ground someone stands on, as HeightAt and HeightsAt take it: its faces up, not a
	 *  building's, a wall's or a pier's, a lamp, a wire, glass, rails or lettering. */
	DREAMCITYELEMENTS_API bool IsGround(EDreamCitySurfaceKind Kind);

	/**
	 * Every layer of City's ground over Point, from its asset's surfaces (UDreamCityData::Surfaces) whether a cell is drawn
	 * there or not, highest first: a raised road over a street over a sunken one. Layers less than a centimetre apart are
	 * one. Its triangles are found by a grid made the first time a city is asked of and kept beside it. Any thread.
	 */
	DREAMCITYELEMENTS_API void HeightsAt(const UDreamCityData& City, const FVector2D& Point, TArray<FDreamCityGroundLayer>& Out);

	/** The highest layer of City's ground over Point no higher than Below: false where there is none. What a ray down from
	 *  Below finds once the cell there collides, to two centimetres, but for a piece standing on it. Any thread. */
	DREAMCITYELEMENTS_API bool HeightAt(const UDreamCityData& City, const FVector2D& Point, double& OutZ, double Below = TNumericLimits<double>::Max());

	/** A ray down at Point, as Options says: false where it hits nothing, or (bGroundOnly) no city's ground drawn and
	 *  colliding there. Game thread. */
	DREAMCITYELEMENTS_API bool Trace(const UWorld& World, const FVector2D& Point, const FDreamCityGroundTrace& Options, FHitResult& Out);
}
