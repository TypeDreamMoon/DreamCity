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
class UTexture2D;

// A city's fallen leaves as leaves of their own near the camera (Environment.md, Fallen leaves near): falling from the trees
// nearest it in their season, and lying on its ground round it where the bake's maps say they gather, the materials drawing
// them on to the distance. What each is drawn with is a Niagara system of the plugin's (/DreamCity/FX), made from DreamFX's
// text; DreamCity needs Niagara alone to draw them.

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

	/** The leaves on the ground: how many at most and how far round the view (cm); the window of the ground's maps -- the
	 *  texture, its smallest corner (cm, the world's), its side (cm), and the heights its first channel's 0 and 1 stand for
	 *  (cm, the world's, Base and Base plus Range) -- and how many fallen leaves lie and how much snow. */
	namespace Ground
	{
		inline const FName Budget(TEXT("Budget"));
		inline const FName Radius(TEXT("Radius"));
		inline const FName Map(TEXT("Map"));
		inline const FName MapOrigin(TEXT("MapOrigin"));
		inline const FName MapSize(TEXT("MapSize"));
		inline const FName MapBase(TEXT("MapBase"));
		inline const FName MapRange(TEXT("MapRange"));
		inline const FName Litter(TEXT("Litter"));
		inline const FName Snow(TEXT("Snow"));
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

	/** The ground's maps' window round View: the smallest of the 2 by 2 cells round the cells' corner nearest it, so the ground
	 *  within half a cell of View every way is in it. */
	DREAMCITYELEMENTS_API FIntPoint WindowOf(const FVector& View);

	/** A window's pixels a side: 2 by 2 cells. */
	inline constexpr int32 WindowPixels = 2 * DreamCity::GroundLeaves::Pixels;

	/** A window of the ground's maps as its leaves read it, row by row from its smallest corner, X fastest: each pixel's height
	 *  between Base and Base plus Range as 0 to 65535, and how many leaves gather there, 0 to 2 as 0 to 65535. A cell with no
	 *  map gathers none; where none gather, its height is 0. */
	struct FWindow
	{
		FIntPoint Cell = FIntPoint::ZeroValue;
		float Base = 0.0f;
		float Range = 0.0f;
		TArray<uint16> Heights;
		TArray<uint16> Litter;
	};

	/** The window of the 2 by 2 cells from Cell, of Maps: those of its cells among them, in any order; the rest gather none. */
	DREAMCITYELEMENTS_API FWindow MakeWindow(const FIntPoint& Cell, TConstArrayView<const FDreamCityGroundLeavesMap*> Maps);

	/** A tree of a point the bake marks one (DreamCity::PointTags::Tree): its kind's look, or Deciduous's for a kind the
	 *  library has none of, and its random from its identity. */
	DREAMCITYELEMENTS_API FDreamCityLeafTree TreeOf(const FVector& Root, const FVector2D& Crown, FName Kind, uint64 Identity);

	/** What each city's leaves in World draw now, a line each: how many trees it marks, of those within reach how many lose their
	 *  leaves now and from how many they fall, how many may; how many leaves lie on the ground and how far round the view, the
	 *  window of the ground's maps, how many of its four cells have maps, how many of the maps round it are read and how many are
	 *  being read; and the season and fallen leaves they are drawn at. DreamCity.Leaves.Report logs it. */
	DREAMCITYELEMENTS_API FString Report(UWorld& World);
}

/**
 * Draws a city's fallen leaves near the view as leaves of their own: on the city actor beside its night, as it does.
 *
 * Every Interval it reads the world's season, fallen leaves and weather from the collection, and the wind at each tree
 * (DreamCity::Wind::At), and sets them on what it draws as user parameters (DreamCity::Leaves::Falling, ::Ground). From the
 * trees nearest the view (the bake's tree points) whose leaves fall -- none in summer, none of an evergreen -- MaxTrees at most
 * within Reach, those before the view first, each has a FallingLeaves system of its own, its systems reused as the view
 * moves: their leaves in the world's space, each keeping the ground it falls to, so a system moved on to another tree lets
 * the leaves it had in the air fall still. On the ground round the view, within GroundRadius, GroundBudget leaves at most of
 * one GroundLeaves system, lying where the ground's maps say they gather (UDreamCityData::GroundLeaves): the 2 by 2 cells round
 * the view in a texture of its own, those round them read ahead, each read as it is needed and let go out of reach. The
 * ground's leaves take the city's actor as unturned and unscaled. Their counts follow the effects' quality unless set, and
 * the console's DreamCity.Leaves.Trees and .Ground, 0 or more, stand over both.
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

	/** What the leaves lying on the ground are drawn with. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves")
	TSoftObjectPtr<UNiagaraSystem> GroundLeaves;

	/** How many trees' leaves fall at once, those nearest the view; below 0 as the effects' quality says (4, 8, 12, 24). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = -1, ClampMax = 32))
	int32 MaxTrees = -1;

	/** How far from the view a tree's leaves fall, cm, across the ground. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = 0, Units = "cm"))
	float Reach = 4000.0f;

	/** How many leaves a second fall from a tree where its kind loses them fastest, in still air. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = 0))
	float LeafRate = 3.0f;

	/** How many leaves lie on the ground round the view at most; below 0 as the effects' quality says (none, 1500, 4000, 8000). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = -1))
	int32 GroundBudget = -1;

	/** How far round the view leaves lie on the ground, cm; below 0 as the effects' quality says (12, 12, 20, 30 m). */
	UPROPERTY(EditAnywhere, Category = "Dream City|Leaves", meta = (ClampMin = -1, Units = "cm"))
	float GroundRadius = -1.0f;

	/** How often it reads the season and moves what it draws, seconds. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City|Leaves", meta = (ClampMin = 0.05))
	float Interval = 0.25f;

	/** The trees as the city's data marks them, in the city's space: read again when the city is another or baked again. */
	const TArray<FDreamCityLeafTree>& Trees() const { return TreesRead; }

	/** How many trees' leaves fall now; how many leaves lie on the ground now at most, 0 while none are drawn; and the
	 *  ground's window's smallest cell. */
	int32 TreesFalling() const { return Falling; }
	/** How many trees within Reach lose their leaves now, whether or not theirs fall now. */
	int32 TreesLosingLeaves() const { return Losing; }
	int32 GroundLying() const { return Lying; }
	FIntPoint GroundWindow() const { return WindowCell; }

	/** The ground's maps read now, by cell, and how many are being read. */
	const TMap<FIntPoint, FDreamCityGroundLeavesMap>& GroundMaps() const { return MapsRead; }
	int32 GroundMapsReading() const { return Reading.Num(); }

	/** How many of the window's pixels leaves gather at, and how many leaves the ground's system holds now -- on the GPU, as
	 *  it last read their count back. */
	int32 GroundPixelsGathering() const { return WindowGathering; }
	int32 GroundParticles() const;

	/** What the effects' quality makes of MaxTrees, GroundBudget and GroundRadius where they are below 0, the console's over
	 *  the first two where it says. */
	int32 TreesNow() const;
	int32 GroundBudgetNow() const;
	float GroundRadiusNow() const;

	/** Reads the season and moves what it draws, as a tick does once Interval has passed: View in the world, and the way it
	 *  looks (Facing; none, every way alike). */
	void Refresh(const FVector& View, const FVector& Facing = FVector::ZeroVector);

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

protected:
	virtual void OnRegister() override;
	virtual void OnUnregister() override;

private:
	UPROPERTY(Transient)
	TArray<TObjectPtr<UNiagaraComponent>> Pool;

	UPROPERTY(Transient)
	TObjectPtr<UNiagaraComponent> Ground;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> WindowTexture;

	/** The tree each of Pool's systems draws, INDEX_NONE for none. */
	TArray<int32> PoolTree;

	TWeakObjectPtr<const UDreamCityData> TreesOf;
	int32 PointsRead = 0;
	TArray<FDreamCityLeafTree> TreesRead;
	int32 Falling = 0;
	int32 Losing = 0;
	int32 Lying = 0;
	int32 BudgetSet = -1;
	float SinceRefresh = 0.0f;
	bool bRefreshed = false;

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
	bool bWindowMade = false;
	/** The window made last, in the world: its smallest corner and its heights. */
	FVector2D WindowOrigin = FVector2D::ZeroVector;
	float WindowBase = 0.0f;
	float WindowRange = 0.0f;
	int32 WindowGathering = 0;

	/** Whether the systems were looked for: one missing is looked for again only when the component is registered again. */
	bool bFallingTried = false;
	bool bGroundTried = false;

	UDreamCityData* City() const;
	UNiagaraSystem* Load(const TSoftObjectPtr<UNiagaraSystem>& System, bool& bTried) const;
	UNiagaraComponent* MakeSystem(UNiagaraSystem* Asset);
	void ReadTrees();
	void FallFrom(const FVector& View, const FVector& Facing, float Season);
	void LieOnGround(const FVector& View, float Litter, float Snow);
	/** Asks for the ground's maps of the 4 by 4 cells round the window from Cell where they are not read, and lets go those
	 *  out of them; true where one of the window's own was read since it was last made. */
	bool ReadAround(UDreamCityData& Data, const FIntPoint& Cell);
	void StopGround();
};
