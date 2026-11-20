// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DreamCityWeather.generated.h"

class UWorld;

// The weather a city is drawn in, and the season. The library's materials read them from the collection they read the night
// from (DreamCity::Night::CollectionPath): how wet everything is, how much snow lies, how far the puddles have spread -- each 0
// to 1, and 0, dry and clear, unless something sets it -- and the season its plants are drawn in, 0 to 4 from the middle of
// spring, and how many fallen leaves lie on the ground, 0 to 1 -- the middle of summer and none unless something sets them.
// DreamCity sets none of it of its own: a game's weather sets the collection's parameters by these names, as SetWeather and
// SetSeason do (Environment.md, The weather it is drawn in; The season it is drawn in).

namespace DreamCity::Weather
{
	inline const FName Wetness(TEXT("Wetness"));
	inline const FName Snow(TEXT("Snow"));
	inline const FName Puddles(TEXT("Puddles"));

	/** The season the plants are drawn in, 0 to 4 and round again: 0 the middle of spring, 1 of summer, 2 of autumn, 3 of winter,
	 *  each held over the middle half of its season and turning into the next over the rest, as Ultra Dynamic Weather counts
	 *  them; 1 unless set. */
	inline const FName Season(TEXT("Season"));

	/** How many fallen leaves lie on the ground, 0 to 1: 0 unless set (SetSeason sets it from the season, LitterOf). */
	inline const FName Litter(TEXT("Litter"));

	/** The wind, a vector: X and Y the way it blows and how fast, m/s, in the world's axes; Z how gusty, 0 to 1; W unused. None
	 *  unless set: DreamCity sets none of its own, a game's weather does (SetWind) -- what the leaves' particles fall in. */
	inline const FName Wind(TEXT("Wind"));

	/** What the collection holds each at unless something sets it. */
	inline constexpr float DefaultSeason = 1.0f;

	/** The parameter's identity in the collection, by its name, the same every time the collection is made -- the masters read
	 *  it by its identity, as they read Night's -- and none for a name that is no weather's or season's. */
	DREAMCITYELEMENTS_API FGuid ParameterId(FName Parameter);

	/** Season made 0 to 4: a season of 4.5 is the middle of spring and half way to summer, as 0.5 is. */
	DREAMCITYELEMENTS_API float WrapSeason(float Season);

	/** How many fallen leaves lie in Season, as SetSeason leaves them: none until the start of autumn (1.6), all by its end (2.6),
	 *  fewer as winter sweeps and rots them (0.4 at its middle, 3), none again by the start of spring (3.6). */
	DREAMCITYELEMENTS_API float LitterOf(float Season);
}

/** The wind at a place, as what is drawn in it reads it. */
struct FDreamCityWindSample
{
	/** The way it blows and how fast, cm/s, in the world's axes. */
	FVector Velocity = FVector::ZeroVector;

	/** How gusty, 0 to 1. */
	float Gust = 0.0f;
};

// The one place a city's leaves and trees read the wind from: the collection's Wind, the same everywhere, unless something
// that knows it by place is set for the world -- another plugin's wind field, by a bridge to it. DreamCity depends on none.
namespace DreamCity::Wind
{
	/** What knows the wind at a place better than the collection: true and the wind at Position, cm/s, or false to leave it
	 *  to the collection there. */
	using FSource = TFunction<bool(const UWorld& World, const FVector& Position, FDreamCityWindSample& OutWind)>;

	/** The wind at Position in World: what the world's source says, where one is set and says, else the collection's Wind,
	 *  m/s made cm/s, the same everywhere; none for no world. */
	DREAMCITYELEMENTS_API FDreamCityWindSample At(const UWorld* World, const FVector& Position);

	/** Sets World's source of wind, one a world; none leaves it to the collection again. */
	DREAMCITYELEMENTS_API void SetSource(const UWorld* World, FSource Source);
}

/**
 * How a kind of plant follows the season (the season's function, MF_DreamCitySeason; Environment.md): in the middle of each
 * season its colour times a tint, linear, and as many of its leaves as Leaves says, 0 to 1 -- a masked material's, its
 * opacity -- each turning into the next over the season's rest. Shift moves the whole kind earlier (below 0) or later, in
 * seasons; Spread each piece by a random of its own, and ClumpSpread each clump of ClumpSize cm, so a street's trees turn one
 * by one and a crown in patches; Spread and ClumpSpread together under half a season keep the middle of each season as it is
 * said, every tree alike. LeafColour is its leaves' own colour before any tint -- the library's, linear -- the colour its
 * leaves fall in. The defaults change nothing.
 */
struct FDreamCitySeasonLook
{
	FLinearColor SpringTint = FLinearColor::White;
	FLinearColor SummerTint = FLinearColor::White;
	FLinearColor AutumnTint = FLinearColor::White;
	FLinearColor WinterTint = FLinearColor::White;
	float SpringLeaves = 1.0f;
	float SummerLeaves = 1.0f;
	float AutumnLeaves = 1.0f;
	float WinterLeaves = 1.0f;
	float Shift = 0.0f;
	float Spread = 0.0f;
	float ClumpSpread = 0.0f;
	float ClumpSize = 40.0f;
	/** How much of the season it takes, 1 for all of it. */
	float Seasoned = 1.0f;
	FLinearColor LeafColour = FLinearColor::White;
};

// The library's kinds of plant, and the season's sums as the season's function works them out, for what draws the season off
// the materials -- the leaves' particles -- to draw it alike.
namespace DreamCity::Season
{
	/** The library's kinds, by name: Deciduous (a street tree's crown, rust and ochre in autumn, bare in winter), Gold (the
	 *  same going a dull gold, a little before the rest), Evergreen (a hedge, darker and greyer in winter, every leaf kept),
	 *  Grass (a lawn, straw in autumn and winter, in patches a few metres across). Tints for the library's own colours, a mid
	 *  green; a pack's leaves of another green take them as a start. */
	DREAMCITYELEMENTS_API TConstArrayView<TPair<FName, FDreamCitySeasonLook>> Looks();

	/** The library's kind of that name, as names are compared -- "deciduous" is Deciduous -- or none. */
	DREAMCITYELEMENTS_API const FDreamCitySeasonLook* Find(FName Name);

	/** The kind a slot's tags say a tree is: the first that names one of the library's, by its own name, else Deciduous. */
	DREAMCITYELEMENTS_API FName KindOf(TConstArrayView<FString> Tags);

	/** The season a piece of a kind is at, 0 to 4: the world's, the kind's Shift, the piece's Random (0 to 1; 0 for none,
	 *  counted as the middle) times Spread, and its clump's noise (-1 to 1) times half ClumpSpread -- as the function does. */
	DREAMCITYELEMENTS_API float At(float Season, const FDreamCitySeasonLook& Look, float Random = 0.5f, float Clump = 0.0f);

	/** The four seasons' weights at a season S, 0 to 4, spring first, together 1: each 1 over the middle half of its season --
	 *  within a quarter of a season of its whole number, exactly -- and turning smoothly into the next over the rest. */
	DREAMCITYELEMENTS_API FVector4f Weights(float S);

	/** A kind's tint at a season S, its seasons' tints weighed together. */
	DREAMCITYELEMENTS_API FLinearColor TintAt(const FDreamCitySeasonLook& Look, float S);

	/** How many of its leaves a kind keeps at a season S, 0 to 1. */
	DREAMCITYELEMENTS_API float LeavesAt(const FDreamCitySeasonLook& Look, float S);

	/** How fast a kind loses its leaves at a season S, its leaves per season, 0 where it keeps as many or gains: what its
	 *  falling leaves fall at. */
	DREAMCITYELEMENTS_API float FallingAt(const FDreamCitySeasonLook& Look, float S);
}

/**
 * How a carriageway says how far each of its points is from its kerbs, for fallen leaves to gather along them alone: its second
 * texture coordinates, cm, (-1 - the distance from its left edge, -1 - the distance from its right), as the bake writes them
 * across each road -- linear across it, so exact between its edges -- and far from both on a junction's face. Both below 0:
 * a mesh's own second coordinates (a pack's, a lightmap's), or a mesh with none read as its first, are 0 or above, and say
 * nothing of kerbs. The season's function reads them (MF_DreamCitySeason's Gutter).
 *
 * What second texture coordinates mean is each surface's own, as its material reads them: a cell's mesh has as many for every
 * section once one has them, so a section of none has them 0, and an ad's or a sign's face has the cell of its picture or its
 * word in an atlas there (Kits.md). Only a material with a Gutter -- a carriageway's -- reads them as kerbs.
 */
namespace DreamCity::KerbUV
{
	/** How far a junction's face, or anything with no kerb near, is said to be from one, cm: within what a half float holds,
	 *  as a mesh may keep its texture coordinates. */
	inline constexpr float Far = 50000.0f;

	inline FVector2f Of(const double FromLeft, const double FromRight)
	{
		return FVector2f(-1.0f - static_cast<float>(FMath::Max(FromLeft, 0.0)), -1.0f - static_cast<float>(FMath::Max(FromRight, 0.0)));
	}

	inline FVector2f None()
	{
		return Of(Far, Far);
	}

	/** How far from the nearer kerb a pair says a point is, cm; below 0 for a pair that says nothing of kerbs. */
	inline float DistanceOf(const FVector2f& UV)
	{
		return UV.X < 0.0f && UV.Y < 0.0f ? FMath::Min(-UV.X, -UV.Y) - 1.0f : -1.0f;
	}
}

/** How wet, snowy and flooded a city is drawn, each 0 to 1. */
USTRUCT(BlueprintType)
struct DREAMCITYELEMENTS_API FDreamCityWeather
{
	GENERATED_BODY()

	/** How wet what lies open to the sky is: darker, and glossy where it faces up. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Weather", meta = (ClampMin = 0, ClampMax = 1))
	float Wetness = 0.0f;

	/** How much snow lies on what faces up: the flattest first, and at the foot of what stands on the ground. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Weather", meta = (ClampMin = 0, ClampMax = 1))
	float Snow = 0.0f;

	/** How far each puddle has spread, from its deepest part out to the edge of the piece laid for it. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City|Weather", meta = (ClampMin = 0, ClampMax = 1))
	float Puddles = 0.0f;
};

/** Sets and reads the weather and the season the library's materials draw a world's city in. */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityWeatherLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Sets the season the collection draws plants in, in the world, made 0 to 4 (WrapSeason): 0 the middle of spring, 1 of
	 * summer, 2 of autumn, 3 of winter. With bLitter, the fallen leaves on the ground too, as many as the season leaves
	 * (DreamCity::Weather::LitterOf); else they are left as they are, for SetLitter. Changing the season changes which leaves are
	 * on the trees, and so the shadows they cast: set it in steps -- a hundredth of a season, or once a day -- not every frame,
	 * so the shadows are drawn again only as it moves. Console: DreamCity.Season Season [Litter].
	 */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static void SetSeason(const UObject* WorldContext, float Season, bool bLitter = true);

	/** Sets how many fallen leaves lie on the ground, in the world, held to 0 to 1. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static void SetLitter(const UObject* WorldContext, float Litter);

	/** The season the collection holds in the world: the middle of summer, 1, where nothing has set it. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static float GetSeason(const UObject* WorldContext);

	/** How many fallen leaves the collection holds in the world: none where nothing has set it. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static float GetLitter(const UObject* WorldContext);

	/** How many fallen leaves lie in a season, as SetSeason leaves them (DreamCity::Weather::LitterOf). */
	UFUNCTION(BlueprintPure, Category = "Dream City|Weather")
	static float LitterOfSeason(float Season);

	/** Sets the wind in the world's collection (DreamCity::Weather::Wind): Velocity the way it blows and how fast, m/s, in the
	 *  world's X and Y; Gust how gusty, 0 to 1. What the leaves' particles fall in; DreamCity sets none of its own. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static void SetWind(const UObject* WorldContext, FVector2D Velocity, float Gust = 0.0f);

	/** The wind the world's collection holds, m/s, and how gusty it is: none unless set. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static FVector2D GetWind(const UObject* WorldContext, float& OutGust);

	/** Sets the collection's weather in the world, each value held to 0 to 1. Console: DreamCity.Weather Wetness Snow Puddles. */
	UFUNCTION(BlueprintCallable, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static void SetWeather(const UObject* WorldContext, const FDreamCityWeather& Weather);

	/** The weather the collection holds in the world: all 0 where nothing has set it. */
	UFUNCTION(BlueprintPure, Category = "Dream City|Weather", meta = (WorldContext = "WorldContext"))
	static FDreamCityWeather GetWeather(const UObject* WorldContext);
};
