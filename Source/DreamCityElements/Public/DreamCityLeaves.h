// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "DreamCityGroundLeaves.h"
#include "DreamCityWeather.h"
#include "IO/IoBuffer.h"
#include "Serialization/BulkData.h"
#include "DreamCityLeaves.generated.h"

class UDreamCityData;
class UNiagaraComponent;
class UNiagaraSystem;

// A city's fallen leaves as leaves of their own near the camera (Environment.md, Fallen leaves near): falling from the trees
// nearest it in their season, and stirred up from its ground where something stirs them -- a gust, a vehicle going by, a
// person walking -- whirling, carried a little way and falling again, the ground's material drawing those that lie still.
// What each is drawn with is a Niagara system of the plugin's (/DreamCity/FX), made from DreamFX's text; DreamCity needs
// Niagara alone to draw them.

/** A tree the leaves fall from: where it stands, its crown, its kind's look and its own random. */
struct FDreamCityLeafTree
{
	FVector Root = FVector::ZeroVector;
	/** Its crown's width and height over its root, cm. */
	FVector2D Crown = FVector2D(400.0, 760.0);
	const FDreamCitySeasonLook* Look = nullptr;
	/** 0 to 1, from its identity: where in its kind's spread of seasons it turns. */
	float Random = 0.5f;
};

/** What stirs fallen leaves up: a gust, a vehicle going by, a person walking, anything else a source says, or a whirlwind --
 *  the leaves turned about it, risen and let go. */
enum class EDreamCityStirKind : uint8
{
	Gust,
	Vehicle,
	Person,
	Other,
	Whirl,
};

/** A gust's front another plugin moves over a city (DreamCity::Leaves::SetFrontSource): a point its line across the wind goes
 *  through, in the world; the way it goes, across the ground, unit; how fast, cm/s; and whether it goes on now. */
struct FDreamCityGustFront
{
	FVector2D At = FVector2D::ZeroVector;
	FVector2D Way = FVector2D(1.0, 0.0);
	double Speed = 0.0;
	bool bGoing = false;
};

/** Something stirring the fallen leaves at a point: where, in the world; the way it stirs them and how fast, cm/s, the world's;
 *  how hard, 0 to 1; what it is; and what stirs, a vehicle or a person, so that the same one stirs again only after its
 *  kind's cooldown. */
struct FDreamCityStir
{
	FVector At = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	float Strength = 1.0f;
	EDreamCityStirKind Kind = EDreamCityStirKind::Other;
	uint64 Key = 0;
};

namespace DreamCity::Leaves
{
	/** What the leaves are drawn with -- falling, stirred up, whirled -- and what each leaf is drawn in. A city with trees, or
	 *  maps of where its ground's fallen leaves lie, keeps them among its runtime assets, so that a game is cooked with them
	 *  (UDreamCityData::RebuildRuntimeAssets): the component's own references to them are no level's to save. */
	inline constexpr const TCHAR* FallingLeavesSystem = TEXT("/DreamCity/FX/NS_DreamCityFallingLeaves.NS_DreamCityFallingLeaves");
	inline constexpr const TCHAR* StirredLeavesSystem = TEXT("/DreamCity/FX/NS_DreamCityStirredLeaves.NS_DreamCityStirredLeaves");
	inline constexpr const TCHAR* WhirledLeavesSystem = TEXT("/DreamCity/FX/NS_DreamCityWhirledLeaves.NS_DreamCityWhirledLeaves");
	inline constexpr const TCHAR* LeafMaterial = TEXT("/DreamCity/Materials/M_DreamCityLeaf.M_DreamCityLeaf");

	/** The user parameters what the leaves are drawn with reads, as the component sets them (without "User."). A tree's
	 *  falling leaves: how many a second, their colour (linear), its crown's width and height (cm), the wind at it (cm/s, the
	 *  world's) and how gusty, and the height of the ground under it (cm, the world's). How wet they are their material reads
	 *  from the collection itself (M_DreamCityLeaf). */
	namespace Falling
	{
		inline const FName Rate(TEXT("LeafRate"));
		inline const FName Colour(TEXT("LeafColour"));
		inline const FName Crown(TEXT("Crown"));
		inline const FName Wind(TEXT("Wind"));
		inline const FName Gust(TEXT("Gust"));
		inline const FName Ground(TEXT("Ground"));
	}

	/** Leaves stirred up at a point, all at once: how many, the way they are flung and how fast (cm/s, the world's), how hard,
	 *  the height of the ground they lie on (cm, the world's), and the wind there (cm/s) and how gusty; how long after the
	 *  system starts they rise (seconds); and the patch they rise from, cm along the way they are flung and across it. */
	namespace Stirred
	{
		inline const FName Count(TEXT("Count"));
		inline const FName Direction(TEXT("Direction"));
		inline const FName Strength(TEXT("Strength"));
		inline const FName Ground(TEXT("Ground"));
		inline const FName Wind(TEXT("Wind"));
		inline const FName Gust(TEXT("Gust"));
		inline const FName Delay(TEXT("Delay"));
		inline const FName Along(TEXT("PatchAlong"));
		inline const FName Across(TEXT("PatchAcross"));
	}

	/** A whirlwind's leaves, taken up from the ground round it a few at a time as it gathers them: how many a second, the height
	 *  of the ground (cm, the world's), the wind there (cm/s) and how gusty, how long it holds them (seconds), how high it lifts
	 *  them (cm), and how it drifts on the wind (cm/s, the world's). */
	namespace Whirled
	{
		inline const FName Rate(TEXT("Rate"));
		inline const FName Ground(TEXT("Ground"));
		inline const FName Wind(TEXT("Wind"));
		inline const FName Gust(TEXT("Gust"));
		inline const FName Hold(TEXT("Whirl"));
		inline const FName Lift(TEXT("WhirlHeight"));
		inline const FName Drift(TEXT("Drift"));

		/** How long it gathers its leaves from the ground, seconds; how fast it drifts on the wind, of the wind's speed, and at
		 *  least and most, cm/s; how far short of what stands in its way it stops drifting, its top's width, cm. */
		inline constexpr float Gathers = 2.5f;
		inline constexpr float DriftOfWind = 0.25f;
		inline constexpr float DriftLeast = 100.0f;
		inline constexpr float DriftMost = 200.0f;
		inline constexpr float Clearance = 150.0f;
	}

	/** How fast a kind loses its leaves at its fastest, its leaves a season: its whole crown over the middle half of a season,
	 *  as the season's weights turn (DreamCity::Season::Weights), at the steepest of their smooth step. */
	inline constexpr float FastestFalling = 3.0f;

	/** How many of a tree's leaves fall a second at the world's Season, all through its autumn: at its own season
	 *  (DreamCity::Season::At), half of LeafRate times as many leaves as it still has, how much of autumn it is (its weight,
	 *  DreamCity::Season::Weights) and how much of its crown it loses from autumn to winter -- none for an evergreen -- and
	 *  half times how fast it loses them now, of the fastest (FallingAt), so more as it thins fastest; LeafRate at most, in
	 *  still air. Times how much of the season it takes (Seasoned); half again for every 5 m/s of WindSpeed, cm/s; none in
	 *  summer, nor in winter once bare. */
	DREAMCITYELEMENTS_API float FallRate(const FDreamCityLeafTree& Tree, float Season, float WindSpeed, float LeafRate);

	/** The colour its leaves fall in: its kind's leaves' own, times its tint at its own season, as the season's function
	 *  draws its crown. */
	DREAMCITYELEMENTS_API FLinearColor LeafColour(const FDreamCityLeafTree& Tree, float Season);

	/** The trees of Trees whose leaves fall (their Rates above 0), at most Count, nearest View across the ground within
	 *  Reach: those before it, or no farther behind it than Behind, first (DreamCity::Night::Nearest); indices into Trees. */
	DREAMCITYELEMENTS_API TArray<int32> Pick(TConstArrayView<FDreamCityLeafTree> Trees, TConstArrayView<float> Rates, const FVector& View,
		const FVector& Facing, int32 Count, double Reach, double Behind);

	/** The ground's maps round View the leaves read: the smallest of the 2 by 2 cells round the cells' corner nearest it, so
	 *  the ground within half a cell of View every way is in them, a ring of cells round them read ahead. */
	DREAMCITYELEMENTS_API FIntPoint WindowOf(const FVector& View);

	/** How many leaves gather at a point of the ground, 0 to 2, and how high the ground is there, cm -- of the map of its cell
	 *  among Maps, in the city's space; false, and nothing set, where there is none. */
	DREAMCITYELEMENTS_API bool GroundAt(const TMap<FIntPoint, FDreamCityGroundLeavesMap>& Maps, const FVector2D& At, float& Gathering, float& Height);

	/** A tree of a point the bake marks one (DreamCity::PointTags::Tree): its kind's look, or Deciduous's for a kind the
	 *  library has none of, and its random from its identity. */
	DREAMCITYELEMENTS_API FDreamCityLeafTree TreeOf(const FVector& Root, const FVector2D& Crown, FName Kind, uint64 Identity);

	/** What stirs the fallen leaves near a view: called with the world, the view and how far round it, adding to Out what stirs
	 *  there now. */
	using FStirSource = TFunction<void(const UWorld&, const FVector& View, double Radius, TArray<FDreamCityStir>& Out)>;

	/** A source of what stirs the leaves in World, by Name: a city's traffic and crowd each add theirs as they are registered
	 *  and remove them as they go; another plugin's -- a whirlwind, a blast -- the same way. Adding one by a name already
	 *  added puts it in that one's place. */
	DREAMCITYELEMENTS_API void AddStirSource(const UWorld* World, FName Name, FStirSource Source);
	DREAMCITYELEMENTS_API void RemoveStirSource(const UWorld* World, FName Name);

	/** What all of World's sources say stirs within Radius of View now. */
	DREAMCITYELEMENTS_API void StirsNear(const UWorld& World, const FVector& View, double Radius, TArray<FDreamCityStir>& Out);

	/** What says where a gust's front is in World, as another plugin moves it (DreamDynamicWorld's): true and Out set while it
	 *  has one. While a world has one its fronts are the leaves' own and none rise of the wind's gust; none, an empty one. */
	using FFrontSource = TFunction<bool(const UWorld&, FDreamCityGustFront& Out)>;
	DREAMCITYELEMENTS_API void SetFrontSource(const UWorld* World, FFrontSource Source);
	DREAMCITYELEMENTS_API bool FrontFromSource(const UWorld& World, FDreamCityGustFront& Out);

	/** Has the leaves in World drawn by another, by Source -- another plugin that draws its own, DreamDynamicWorld's by a bridge
	 *  to it -- or no longer (bElsewhere false): while any source says so the city's own fall, stir and whirl none, put away as
	 *  the ambience's keeping them off puts them away. Game thread. */
	DREAMCITYELEMENTS_API void SetDrawnElsewhere(const UWorld* World, FName Source, bool bElsewhere);
	DREAMCITYELEMENTS_API bool IsDrawnElsewhere(const UWorld* World);

	/**
	 * When and how much the leaves are stirred: as the console says (DreamCity.Leaves.Stir.*), these numbers unless it does.
	 *
	 * A gust sends a front across the view as it rises over GustThreshold where the wind is at least GustMinSpeed (cm/s): a
	 * line across the wind going with it at its speed, from FrontStart cm upwind of the view's ground -- FrontNear to FrontFar
	 * cm before it, within its field of view -- through to its far side, stopping as the gust falls under the threshold. Each
	 * FrontStep cm it goes it stirs a row of places, FrontSpacing cm apart, those in the view, FrontOutside of those outside it
	 * within FrontFar; each rising up to FrontDelay seconds after the front reaches it. A place stirred is not stirred again
	 * within PlaceCooldown seconds and PlaceDistance cm, but by the front that stirred it. A vehicle stirs going at least
	 * VehicleMinSpeed (cm/s), each once in VehicleCooldown seconds; a person once in PersonCooldown. Each stirs at most so many
	 * leaves at once, its kind's, as many as gather there say. A whirlwind rises, while bWhirl, where the wind is at least
	 * WhirlMinSpeed, WhirlPerMinute a minute on the whole, gathering leaves of its own (the component's WhirlLeavesNow, none
	 * of the places') and holding them WhirlFor seconds, a second either way, up to WhirlHeight cm, a metre either way.
	 * FrontStep and FrontSpacing are as the effects' quality says, unless the console says.
	 */
	struct FStirRules
	{
		float GustThreshold = 0.45f;
		float GustMinSpeed = 300.0f;
		float FrontStep = 250.0f;
		float FrontSpacing = 250.0f;
		float FrontNear = 500.0f;
		float FrontFar = 2500.0f;
		float FrontStart = 300.0f;
		float FrontOutside = 0.0f;
		float FrontDelay = 0.3f;
		float PlaceCooldown = 2.0f;
		float PlaceDistance = 300.0f;
		float VehicleMinSpeed = 1500.0f / 3.6f;
		float VehicleCooldown = 0.5f;
		float PersonCooldown = 1.0f;
		int32 GustLeaves = 30;
		int32 VehicleLeaves = 20;
		int32 PersonLeaves = 3;
		bool bWhirl = true;
		float WhirlMinSpeed = 500.0f;
		float WhirlPerMinute = 0.5f;
		float WhirlFor = 4.0f;
		float WhirlHeight = 300.0f;
	};

	/** The rules, the console's over these where it says. */
	DREAMCITYELEMENTS_API FStirRules StirRulesNow();

	/** The view the leaves are stirred for: where, the way it looks across the ground (none: every way alike) and half its
	 *  field of view, degrees. */
	struct FStirView
	{
		FVector2D At = FVector2D::ZeroVector;
		FVector2D Facing = FVector2D::ZeroVector;
		float HalfAngle = 45.0f;
	};

	/** Whether Point is in View: within its half field of view of the way it looks (every way where it looks none) and, with
	 *  bBand, between FrontNear and FrontFar before it -- its ground a gust's front stirs; without, nearer than FrontFar. */
	DREAMCITYELEMENTS_API bool InView(const FVector2D& Point, const FStirView& View, const FStirRules& Rules, bool bBand);

	/** A gust's front: a line across the wind through Origin and Way times Travelled -- Way the way the wind blows, unit --
	 *  going at Speed (cm/s) until Travelled reaches Ends, while bOn; its own number (Key) so its places hold back none of its
	 *  own. */
	struct FGustFront
	{
		FVector2D Origin = FVector2D::ZeroVector;
		FVector2D Way = FVector2D(1.0, 0.0);
		double Travelled = 0.0;
		double Ends = 0.0;
		double Speed = 0.0;
		uint64 Key = 0;
		bool bOn = false;
	};

	/** A front as a gust rises with the wind blowing Wind (cm/s) over View: from FrontStart cm upwind of the most upwind of
	 *  the view's ground to its most downwind -- the whole round of FrontFar where FrontOutside is over 0 -- so one looking
	 *  downwind sees it start beside it. */
	DREAMCITYELEMENTS_API FGustFront StartFront(const FStirView& View, const FVector2D& Wind, const FStirRules& Rules);

	/** Moves Front on DeltaTime seconds as the gust is now (0 to 1) and the wind's speed (cm/s): on at its speed while the gust
	 *  is over GustThreshold and the wind at least GustMinSpeed, stopping for good as either falls under or it reaches its
	 *  end. Where it was before, along its way, cm. */
	DREAMCITYELEMENTS_API double AdvanceFront(FGustFront& Front, float Gust, float WindSpeed, float DeltaTime, const FStirRules& Rules);

	/** The places Front stirs going from From to To along its way: on each row it crosses -- every FrontStep from its Origin --
	 *  a place every FrontSpacing across, each moved up to a third of that either way (Random), those in View's ground and,
	 *  of those outside it within FrontFar, FrontOutside of them; in the world, across the ground. */
	DREAMCITYELEMENTS_API TArray<FVector2D> FrontPlaces(const FGustFront& Front, double From, double To, const FStirView& View, const FStirRules& Rules,
		FRandomStream& Random);

	/** Of the places a front crossed this step of DeltaTime seconds, those it stirs: as many a second as the budget's places at
	 *  once (Budget) come free again, each in the air InTheAir seconds, so every row of its way gets its share and not the
	 *  first rows all of it; the nearest View first. Carry keeps what is due and not yet taken -- a part of a place, or the
	 *  share of steps that crossed no row -- up to a second's share. Indices into Places. */
	DREAMCITYELEMENTS_API TArray<int32> PaceFront(TConstArrayView<FVector2D> Places, const FStirView& View, int32 Budget, double InTheAir, float DeltaTime, float& Carry);

	/** Whether a whirlwind rises in a step of DeltaTime seconds with the wind at WindSpeed (cm/s): while bWhirl, the wind at
	 *  least WhirlMinSpeed, as likely each step as makes WhirlPerMinute a minute; Random, 0 to 1, under that chance. */
	DREAMCITYELEMENTS_API bool WhirlDue(float WindSpeed, float DeltaTime, float Random, const FStirRules& Rules);

	/** Whether a place is open enough for a whirlwind: of the rays sent round it, level, at least three in four went clear
	 *  (Clear) -- a square's, a crossing's, outside a building's corner. */
	DREAMCITYELEMENTS_API bool IsOpen(TConstArrayView<bool> Clear);

	/** One stirred lately: where, what, of what kind and when, seconds. */
	struct FStirred
	{
		FVector At = FVector::ZeroVector;
		uint64 Key = 0;
		EDreamCityStirKind Kind = EDreamCityStirKind::Other;
		double When = 0.0;
	};

	/** Whether Stir is let stir the leaves at Now, after those stirred lately: a gust's, or another's but a vehicle's or a
	 *  person's, not within PlaceCooldown and PlaceDistance of one stirred -- but of its own front's (the same Key, not 0); a
	 *  vehicle no slower than VehicleMinSpeed and not again within VehicleCooldown; a person not again within PersonCooldown. */
	DREAMCITYELEMENTS_API bool LetStir(const FDreamCityStir& Stir, double Now, TConstArrayView<FStirred> Lately, const FStirRules& Rules);

	/** How many leaves Stir raises where Gathering of them gather (0 to 2) with Litter of the season's fallen leaves lying and
	 *  Snow over them, both 0 to 1: its kind's leaves times how hard it stirs, how many gather there -- as many as on a
	 *  sidewalk at 1 -- and the leaves lying and not under snow, PerPlace at most; none where none gather. A part of a leaf
	 *  is the chance of one more. */
	DREAMCITYELEMENTS_API float StirLeaves(const FDreamCityStir& Stir, float Gathering, float Litter, float Snow, int32 PerPlace, const FStirRules& Rules);

	/** Places to stir At (in the world) in the order the budget takes them: those in View's sight first (InView, without its
	 *  band), then those outside it, each the nearest first; indices into At. */
	DREAMCITYELEMENTS_API TArray<int32> RankStirs(TConstArrayView<FVector> At, const FStirView& View, const FStirRules& Rules);

	/** Of places to stir At (in the world), those within what is free: at most Places of them, as RankStirs takes them, the last
	 *  -- outside the view, the farthest -- left out; indices into At. */
	DREAMCITYELEMENTS_API TArray<int32> WithinBudget(TConstArrayView<FVector> At, const FStirView& View, const FStirRules& Rules, int32 Places);

	/** What each city's leaves in World draw now, a line each: how many trees it marks, of those within reach how many lose their
	 *  leaves now and from how many they fall, how many may; how many places were stirred in the last second, by what, how many
	 *  stir now and how many leaves they hold, how many may; how many of the ground's maps round the view are read and how many
	 *  being read; and the season and fallen leaves they are drawn at. DreamCity.Leaves.Report logs it. */
	DREAMCITYELEMENTS_API FString Report(UWorld& World);
}

/**
 * Draws a city's fallen leaves near the view as leaves of their own: on the city actor beside its night, as it does.
 *
 * Every Interval it reads the world's season and fallen leaves from the collection, and the wind at each tree
 * (DreamCity::Wind::At), and sets them on what it draws as user parameters (DreamCity::Leaves::Falling). From the trees
 * nearest the view (the bake's tree points) whose leaves fall -- none in summer, none of an evergreen -- MaxTrees at most
 * within Reach, those before the view first, each has a FallingLeaves system of its own, its systems reused as the view
 * moves: their leaves in the world's space, each keeping the ground it falls to, so a system moved on to another tree lets
 * the leaves it had in the air fall still.
 *
 * The leaves lying on the ground the ground's material draws; these draw only those stirred up. Every StirInterval it asks
 * what stirs within StirRadius of the view -- a gust's front sweeping the ground the view sees as the wind's gust rises
 * (DreamCity::Wind::At; DreamCity::Leaves::StartFront, or another plugin's front, DreamCity::Leaves::SetFrontSource), now and
 * then a whirlwind at an open place of it where the wind blows hard, in a game's world, and what the world's stir sources say
 * (DreamCity::Leaves::AddStirSource: a city's traffic and crowd) -- lets
 * through what the rules let (DreamCity::Leaves::StirRulesNow), and stirs each at a StirLeaves system of its own, as many
 * leaves as gather there (the ground's maps, UDreamCityData::GroundLeaves, read round the view as they are needed), at most
 * StirPlaces with leaves in the air at once, the nearest first, and four times as many holding leaves lying still; a system
 * whose leaves are all gone is used again. Their counts follow the effects' quality
 * unless set, and the console's DreamCity.Leaves.Trees and DreamCity.Leaves.Stir, 0 or more, stand over them.
 */
UCLASS(ClassGroup = "Dream City", meta = (BlueprintSpawnableComponent))
class DREAMCITYELEMENTS_API UDreamCityLeavesComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UDreamCityLeavesComponent();

	/** What a tree's falling leaves are drawn with. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves")
	TSoftObjectPtr<UNiagaraSystem> FallingLeaves;

	/** What leaves stirred up from the ground are drawn with. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves")
	TSoftObjectPtr<UNiagaraSystem> StirredLeaves;

	/** What a whirlwind's leaves are drawn with. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves")
	TSoftObjectPtr<UNiagaraSystem> WhirledLeaves;

	/** How many trees' leaves fall at once, those nearest the view; below 0 as the effects' quality says (4, 8, 12, 24). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = -1, ClampMax = 32))
	int32 MaxTrees = -1;

	/** How far from the view a tree's leaves fall, cm, across the ground. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = 0, Units = "cm"))
	float Reach = 4000.0f;

	/** How many leaves a second fall from a tree where its kind loses them fastest, in still air. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = 0))
	float LeafRate = 3.0f;

	/** How many places leaves are stirred up at once; below 0 as the effects' quality says (none, 4, 8, 16). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = -1, ClampMax = 64))
	int32 StirPlaces = -1;

	/** How many leaves a place stirs up at most; below 0 as the effects' quality says (none, 12, 20, 30). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = -1, ClampMax = 64))
	int32 StirLeavesAtOnce = -1;

	/** How far round the view leaves are stirred, cm; below 0 as the effects' quality says (15, 15, 20, 30 m). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = -1, Units = "cm"))
	float StirRadius = -1.0f;

	/** How often it reads the season and moves what it draws, seconds. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City|Leaves", meta = (ClampMin = 0.05))
	float Interval = 0.25f;

	/** How often it asks what stirs the leaves, seconds. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City|Leaves", meta = (ClampMin = 0.02))
	float StirInterval = 0.1f;

	/** The trees as the city's data marks them, in the city's space: read again when the city is another or baked again. */
	const TArray<FDreamCityLeafTree>& Trees() const { return TreesRead; }

	/** How many trees' leaves fall now, and how many within Reach lose their leaves now, whether or not theirs fall now. */
	int32 TreesFalling() const { return Falling; }
	int32 TreesLosingLeaves() const { return Losing; }

	/** The places stirred in the last second, of each kind (EDreamCityStirKind); how many stir now -- their leaves stirred
	 *  within the last three seconds, in the air, counted against StirPlaces -- and how many more hold leaves lying still; and
	 *  the leaves all of them hold. */
	int32 StirredLately(EDreamCityStirKind Kind) const;
	/** How many of each kind the gusts and the world's sources offered the last time it asked, before the rules. */
	int32 StirsOffered(EDreamCityStirKind Kind) const { return Offered[static_cast<int32>(Kind)]; }
	int32 Stirring() const;
	int32 StirredLying() const;
	int32 StirredLeavesHeld() const;

	/** The places stirred in the last second, of every kind, where and when. */
	const TArray<DreamCity::Leaves::FStirred>& StirredInTheLastSecond() const { return StirredLastSecond; }

	/** The gust's front going now, if one is (bOn); how many whirlwinds rose in the last minute, and how many of their systems
	 *  hold leaves now. */
	const DreamCity::Leaves::FGustFront& GustFront() const { return Front; }
	int32 WhirlsLately() const;
	int32 Whirling() const;

	/** How many of its particle systems are active now, of every kind: none while the ambience keeps the leaves off. */
	int32 SystemsActive() const;

	/** The ground's maps read now, by cell, and how many are being read; the cell the window round the view starts at. */
	const TMap<FIntPoint, FDreamCityGroundLeavesMap>& GroundMaps() const { return MapsRead; }
	int32 GroundMapsReading() const { return Reading.Num(); }
	FIntPoint GroundWindow() const { return WindowCell; }

	/** What the effects' quality makes of MaxTrees, StirPlaces, StirLeavesAtOnce and StirRadius where they are below 0, the
	 *  console's over the trees and the places where it says; and how many leaves a whirlwind gathers, as the console says or
	 *  else the effects' quality (none, 40, 80, 120), the places' budget none of its. */
	int32 TreesNow() const;
	int32 StirPlacesNow() const;
	int32 StirLeavesNow() const;
	float StirRadiusNow() const;
	int32 WhirlLeavesNow() const;

	/** Reads the season and moves what it draws, as a tick does once Interval has passed: View in the world, and the way it
	 *  looks (Facing; none, every way alike). */
	void Refresh(const FVector& View, const FVector& Facing = FVector::ZeroVector);

	/** Asks what stirs the leaves round View and stirs them, as a tick does once StirInterval has passed, DeltaTime seconds
	 *  after the last time. */
	void Stir(const FVector& View, float DeltaTime, const FVector& Facing = FVector::ZeroVector, float FieldOfView = 90.0f);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	/** Puts away every system at once and what stirred, the ambience keeping the leaves off; whether it has, until on again. */
	void PutAway();
	bool bPutAway = false;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> Pool;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> StirPool;

	/** Until when, on StirClock, each of StirPool's systems has leaves in the air. */
	TArray<double> StirAirUntil;

	/** The whirlwinds' systems, two at most: one may rise while the last one's leaves still lie. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> WhirlPool;

	/** The tree each of Pool's systems draws, INDEX_NONE for none. */
	TArray<int32> PoolTree;

	TWeakObjectPtr<const UDreamCityData> TreesOf;
	int32 PointsRead = 0;
	TArray<FDreamCityLeafTree> TreesRead;
	int32 Falling = 0;
	int32 Losing = 0;
	float SinceRefresh = 0.0f;
	float SinceStir = 0.0f;
	bool bRefreshed = false;

	/** What stirred lately, the gust a step ago and the part of a gust's place not yet stirred, and when each place was stirred
	 *  of what kind, for the report; the time, seconds, the component has stirred for. */
	TArray<DreamCity::Leaves::FStirred> Lately;
	TArray<DreamCity::Leaves::FStirred> StirredLastSecond;
	int32 Offered[5] = {};
	float WasGust = 0.0f;
	double StirClock = 0.0;

	/** The gust's front going now, the next front's number, where another plugin's front was last time it said (along its
	 *  way, from its first point), when the whirlwinds of the last minute rose, and the randoms the fronts and whirlwinds draw. */
	DreamCity::Leaves::FGustFront Front;
	float FrontCarry = 0.0f;
	uint64 FrontsMade = 0;
	bool bSourceFront = false;
	TArray<double> WhirlTimes;
	FRandomStream StirRandom;

	/** The ground's maps read, by cell, and those being read. */
	TWeakObjectPtr<const UDreamCityData> MapsOf;
	TMap<FIntPoint, FDreamCityGroundLeavesMap> MapsRead;
	struct FReading
	{
		FIoBuffer Buffer;
		FBulkDataBatchRequest Request;
	};
	TMap<FIntPoint, TUniquePtr<FReading>> Reading;
	FIntPoint WindowCell = FIntPoint(MAX_int32, MAX_int32);

	/** Whether the systems were looked for: one missing is looked for again only when the component is registered again. */
	bool bFallingTried = false;
	bool bStirredTried = false;
	bool bWhirledTried = false;

	UDreamCityData* City() const;
	UNiagaraSystem* Load(const TSoftObjectPtr<UNiagaraSystem>& System, bool& bTried) const;
	UNiagaraComponent* MakeSystem(UNiagaraSystem* Asset);
	void ReadTrees();
	void FallFrom(const FVector& View, const FVector& Facing, float Season);
	/** Asks for the ground's maps of the 4 by 4 cells round the window from Cell where they are not read, and lets go those
	 *  out of them. */
	void ReadAround(UDreamCityData& Data, const FIntPoint& Cell);
};
