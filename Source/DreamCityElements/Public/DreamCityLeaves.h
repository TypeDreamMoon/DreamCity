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

/** What stirs fallen leaves up: a gust, a vehicle going by, a person walking, or anything else a source says. */
enum class EDreamCityStirKind : uint8
{
	Gust,
	Vehicle,
	Person,
	Other,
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
	 *  the height of the ground they lie on (cm, the world's), and the wind there (cm/s) and how gusty. */
	namespace Stirred
	{
		inline const FName Count(TEXT("Count"));
		inline const FName Direction(TEXT("Direction"));
		inline const FName Strength(TEXT("Strength"));
		inline const FName Ground(TEXT("Ground"));
		inline const FName Wind(TEXT("Wind"));
		inline const FName Gust(TEXT("Gust"));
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

	/** When and how much the leaves are stirred: as the console says (DreamCity.Leaves.Stir.*), these numbers unless it does. A
	 *  gust stirs once it rises over GustThreshold where the wind is at least GustMinSpeed (cm/s): GustPlacesAtOnce places as
	 *  it does, and GustRate a second while it stays over; a place stirred is not stirred again within PlaceCooldown seconds
	 *  and PlaceDistance cm. A vehicle stirs going at least VehicleMinSpeed (cm/s), each once in VehicleCooldown seconds; a
	 *  person once in PersonCooldown. Each stirs at most so many leaves at once, its kind's, as many as gather there say. */
	struct FStirRules
	{
		float GustThreshold = 0.45f;
		float GustMinSpeed = 300.0f;
		int32 GustPlacesAtOnce = 3;
		float GustRate = 1.0f;
		float PlaceCooldown = 2.0f;
		float PlaceDistance = 300.0f;
		float VehicleMinSpeed = 1500.0f / 3.6f;
		float VehicleCooldown = 0.5f;
		float PersonCooldown = 1.0f;
		int32 GustLeaves = 30;
		int32 VehicleLeaves = 20;
		int32 PersonLeaves = 3;
	};

	/** The rules, the console's over these where it says. */
	DREAMCITYELEMENTS_API FStirRules StirRulesNow();

	/** How many places a gust stirs this step of DeltaTime seconds: Gust now and the step before (WasGust), 0 to 1, the wind's
	 *  speed, cm/s. None where the wind is slower than GustMinSpeed or the gust under GustThreshold; GustPlacesAtOnce as it
	 *  rises over it; while it stays over, GustRate a second, Carry keeping the part of a place not yet stirred. */
	DREAMCITYELEMENTS_API int32 GustPlaces(float Gust, float WasGust, float WindSpeed, float DeltaTime, float& Carry, const FStirRules& Rules);

	/** One stirred lately: where, what, of what kind and when, seconds. */
	struct FStirred
	{
		FVector At = FVector::ZeroVector;
		uint64 Key = 0;
		EDreamCityStirKind Kind = EDreamCityStirKind::Other;
		double When = 0.0;
	};

	/** Whether Stir is let stir the leaves at Now, after those stirred lately: a gust's, or another's but a vehicle's or a
	 *  person's, not within PlaceCooldown and PlaceDistance of one stirred; a vehicle no slower than VehicleMinSpeed and not
	 *  again within VehicleCooldown; a person not again within PersonCooldown. */
	DREAMCITYELEMENTS_API bool LetStir(const FDreamCityStir& Stir, double Now, TConstArrayView<FStirred> Lately, const FStirRules& Rules);

	/** How many leaves Stir raises where Gathering of them gather (0 to 2) with Litter of the season's fallen leaves lying and
	 *  Snow over them, both 0 to 1: its kind's leaves times how hard it stirs, how many gather there -- as many as on a
	 *  sidewalk at 1 -- and the leaves lying and not under snow, PerPlace at most; none where none gather. A part of a leaf
	 *  is the chance of one more. */
	DREAMCITYELEMENTS_API float StirLeaves(const FDreamCityStir& Stir, float Gathering, float Litter, float Snow, int32 PerPlace, const FStirRules& Rules);

	/** Of places to stir At (in the world), those within what is free: at most Places of them, the nearest View first, the
	 *  farthest left out; indices into At, nearest first. */
	DREAMCITYELEMENTS_API TArray<int32> WithinBudget(TConstArrayView<FVector> At, const FVector& View, int32 Places);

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
 * what stirs within StirRadius of the view -- a gust in the wind (DreamCity::Wind::At) at places of the ground where leaves
 * gather, and what the world's stir sources say (DreamCity::Leaves::AddStirSource: a city's traffic and crowd) -- lets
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

	/** The ground's maps read now, by cell, and how many are being read; the cell the window round the view starts at. */
	const TMap<FIntPoint, FDreamCityGroundLeavesMap>& GroundMaps() const { return MapsRead; }
	int32 GroundMapsReading() const { return Reading.Num(); }
	FIntPoint GroundWindow() const { return WindowCell; }

	/** What the effects' quality makes of MaxTrees, StirPlaces, StirLeavesAtOnce and StirRadius where they are below 0, the
	 *  console's over the trees and the places where it says. */
	int32 TreesNow() const;
	int32 StirPlacesNow() const;
	int32 StirLeavesNow() const;
	float StirRadiusNow() const;

	/** Reads the season and moves what it draws, as a tick does once Interval has passed: View in the world, and the way it
	 *  looks (Facing; none, every way alike). */
	void Refresh(const FVector& View, const FVector& Facing = FVector::ZeroVector);

	/** Asks what stirs the leaves round View and stirs them, as a tick does once StirInterval has passed, DeltaTime seconds
	 *  after the last time. */
	void Stir(const FVector& View, float DeltaTime);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> Pool;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> StirPool;

	/** When each of StirPool's systems last stirred, on StirClock. */
	TArray<double> StirStarted;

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
	int32 Offered[4] = {};
	float WasGust = 0.0f;
	float GustCarry = 0.0f;
	double StirClock = 0.0;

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

	UDreamCityData* City() const;
	UNiagaraSystem* Load(const TSoftObjectPtr<UNiagaraSystem>& System, bool& bTried) const;
	UNiagaraComponent* MakeSystem(UNiagaraSystem* Asset);
	void ReadTrees();
	void FallFrom(const FVector& View, const FVector& Facing, float Season);
	/** Asks for the ground's maps of the 4 by 4 cells round the window from Cell where they are not read, and lets go those
	 *  out of them. */
	void ReadAround(UDreamCityData& Data, const FIntPoint& Cell);
};
