// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DreamCityTrailsRulesCpp.h"
#include "DreamCityTrailsShaders.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "DreamCityTrails.generated.h"

class APawn;
class FRDGBuilder;
class FRHITexture;
class UTextureRenderTarget2D;
namespace DreamCityTrailsPrivate { class FDreamCityTrailsViewExtension; }

// The ground trodden round the player (Environment.md, Trodden ground): a map, the same size and as far round wherever the
// player is, of when each spot of the ground was last trodden on and which way, and by how heavy a foot or wheel. The grass
// and the fallen leaves read it (MF_DreamCityTrails): what was trodden on just now is bent and pushed aside, what was trodden
// on a while ago has sprung back. Of a game's world only: the map is an asset the materials name, so the editor shows what
// play-in-editor left in it.
//
// Each cell keeps T, the game time it was last trodden on, seconds, and Push, which way it was trodden times how heavy:
// a person about 0.5, a wheel 1. The age a material reads is the collection's TrailsNow less T. A cell trodden on keeps its
// T as it is -- a frame only stamps the cells trodden on now, never adding to a time, so an age is exact however long the
// game runs -- and an older one's T is raised to Now - MaxAge, one band of the map's rows of eight a frame (the sweep), so
// two cells side by side never differ by much more than MaxAge and the map blends smoothly between them.
//
// The map wraps round: a world cell is kept at its texel, its cell modulo the map's size each way, so moving the map with
// the player moves nothing in it; a texel whose cell left the window holds the one that came in, never trodden on. A
// compute shader draws a frame of it, one dispatch, in place (DreamCityShaders, DreamCityTrails.usf), by the rules the
// CPU's twin here works it out by too (DreamCityTrailsRules.ush, the one copy).

/** A piece of what treads on the ground this frame: a foot or a wheel gone from From to To, cm, on the ground across Radius
 *  either side, Weight heavy, along Direction -- which way it goes, or for one standing still which way it faces -- at the
 *  height Z it treads at, cm, where its writer knows it (the map is flat: a piece on a bridge would tread on the street under
 *  it, so one far above or below the player's feet is left out). */
struct FDreamCityTrailStamp
{
	FVector2D From = FVector2D::ZeroVector;
	FVector2D To = FVector2D::ZeroVector;
	float Radius = 20.0f;
	float Weight = 0.5f;
	FVector2D Direction = FVector2D(1.0, 0.0);
	double Z = UnknownZ;

	static constexpr double UnknownZ = -1.0e30;
};

/** A cell of the map: when it was last trodden on, game seconds, and which way times how heavy. */
struct FDreamCityTrailCell
{
	float T = 0.0f;
	FVector2f Push = FVector2f::ZeroVector;

	bool operator==(const FDreamCityTrailCell& Other) const
	{
		return T == Other.T && Push == Other.Push;
	}
};

namespace DreamCity::Trails
{
	/** The map's asset, which the materials read (MF_DreamCityTrails) and the compute shader draws: RGBA32F, made for
	 *  unordered access, read wrapping round. */
	inline constexpr const TCHAR* MapPath = TEXT("/DreamCity/Materials/RT_DreamCityTrails.RT_DreamCityTrails");
	/** The function the ground's and the plants' materials read it with. */
	inline constexpr const TCHAR* FunctionPath = TEXT("/DreamCity/Materials/MF_DreamCityTrails.MF_DreamCityTrails");
	/** The function a plant's World Position Offset bends it over with, where it was trodden on. */
	inline constexpr const TCHAR* BendFunctionPath = TEXT("/DreamCity/Materials/MF_DreamCityTrailBend.MF_DreamCityTrailBend");

	/** The collection's (MPC_DreamCity): Trails, the map's centre (X, Y, cm), how far across (Z, cm) and on (W, 1) or off (0);
	 *  TrailsNow, the game time the map's T are of, seconds. */
	inline const FName Parameter(TEXT("Trails"));
	inline const FName NowParameter(TEXT("TrailsNow"));
	DREAMCITYELEMENTS_API FGuid ParameterId(FName Name);

	/** The map's cells across, cm across and the longest an age lasts, s, unless the console says otherwise
	 *  (DreamCity.Trails.Size, .Extent, .MaxAge). */
	inline constexpr int32 DefaultSize = 512;
	inline constexpr double DefaultExtent = 6400.0;
	inline constexpr float DefaultMaxAge = 120.0f;

	/** Less than this of a stamp's weight on a cell and the cell is not trodden on: its edge, fading (the rules'). */
	inline constexpr float TroddenLeast = DREAMCITY_TRAILS_TRODDEN_LEAST;

	/** Where the map lies: its cells across, how wide each, cm, and the cell its centre is the corner of -- its centre is
	 *  Origin * CellSize, and its cell (Size / 2, Size / 2) the one there. */
	struct FGrid
	{
		int32 Size = DefaultSize;
		double CellSize = DefaultExtent / DefaultSize;
		FIntPoint Origin = FIntPoint::ZeroValue;

		double Extent() const
		{
			return Size * CellSize;
		}

		FVector2D Centre() const
		{
			return FVector2D(Origin) * CellSize;
		}

		/** The middle of cell Index of the window, cm. */
		DREAMCITYELEMENTS_API FVector2D CellCentre(FIntPoint Index) const;

		/** The window's first cell, the world's: its corner. */
		FIntPoint WindowStart() const
		{
			return Origin - FIntPoint(Size / 2);
		}
	};

	/** The grid of Size cells across Extent cm round View: its centre on the corner of cells nearest View, so moving with the
	 *  player it moves by whole cells. */
	DREAMCITYELEMENTS_API FGrid GridAt(const FVector2D& View, int32 Size, double Extent);

	/** How much of Stamp is on a point, 0 to 1: all of it within half its radius of its path, none beyond its radius. */
	DREAMCITYELEMENTS_API float Coverage(const FVector2D& At, const FDreamCityTrailStamp& Stamp);

	/** The same, of a point a distance of Distance radii from the path: 1 to a half, 0 from 1 (the rules'). */
	DREAMCITYELEMENTS_API float CoverageOf(float Distance);

	/** A piece as the compute shader takes it: in cells from Grid's window's corner, its weight 0 to 1, its direction a unit. */
	DREAMCITYELEMENTS_API FDreamCityTrailsStampGPU LocalStamp(const FGrid& Grid, const FDreamCityTrailStamp& Stamp);

	/** Of Size's tiles (TileCells across), row by row, the pieces whose radius reaches a cell of it, in their order: each
	 *  tile's first of OutTileStamps and how many. */
	DREAMCITYELEMENTS_API void BuildTiles(int32 Size, TConstArrayView<FDreamCityTrailsStampGPU> Locals, TArray<FUintVector2>& OutRanges, TArray<uint32>& OutTileStamps);

	/** A map of Grid's cells, kept as the GPU keeps it: a world cell at its texel, wrapping round. */
	struct FMap
	{
		FGrid Grid;
		TArray<FDreamCityTrailCell> Cells;

		/** The cell at Index of the window, or null outside it. */
		DREAMCITYELEMENTS_API const FDreamCityTrailCell* At(FIntPoint Index) const;
	};

	/** Makes Map Grid's, nothing trodden on: every cell's T Now - MaxAge. A new game, a game loaded. */
	DREAMCITYELEMENTS_API void Reset(FMap& Map, const FGrid& Grid, float Now, float MaxAge);

	/** One frame of the map, as the compute shader draws it: its window moved to Grid's (what comes into it never trodden on),
	 *  Stamps stamped, at Now, the band Sweep of the rows raised to Now - MaxAge. */
	DREAMCITYELEMENTS_API void Step(FMap& Map, const FGrid& Grid, TConstArrayView<FDreamCityTrailStamp> Stamps, float Now, float MaxAge, int32 Sweep = 0);

	/** How long ago a cell was trodden on, s, as a material reads it at Now: MaxAge at most, as never. */
	DREAMCITYELEMENTS_API float AgeAt(const FDreamCityTrailCell& Cell, float Now, float MaxAge = DefaultMaxAge);

	/** What the ground's and the plants' materials make of a point trodden on (the rules', DreamCityTrailsRules.ush, which their
	 *  Custom nodes include): how far a plant is bent over, of its BendMax; how freshly a point was trodden on, 0 to 1; the
	 *  fallen leaves' cover there; a lawn's colour times Trampled. None changes anything where Fresh is 0. */
	DREAMCITYELEMENTS_API float Bend(float Age, float Weight, float ReboundTime, float Overshoot, float BendSteps);

	DREAMCITYELEMENTS_API float Fresh(float Age, float Weight, float Recover);
	DREAMCITYELEMENTS_API float TroddenCover(float Cover, float Fresh, float PileUp);
	DREAMCITYELEMENTS_API float Trampled(float Fresh, float Darken);

	/** A frame of the map as the game thread hands it to the render thread: what trod on it, where it is, the time, the floor,
	 *  the sweep's band, and whether it is made anew (a new game, a game loaded, another size). */
	struct FFrameToDraw
	{
		TArray<FDreamCityTrailStamp> Stamps;
		FGrid Grid;
		float Now = 0.0f;
		float Floor = 0.0f;
		int32 Sweep = 0;
		bool bReset = false;
	};

	/** What the render thread keeps between frames: where the window was. */
	struct FRenderState
	{
		FIntPoint PreviousStart = FIntPoint::ZeroValue;
		bool bHasPrevious = false;
	};

	/** Adds Frame to Graph, drawn into Target (the map, RGBA32F, made for unordered access), the window as State says it was:
	 *  the pieces put in tiles and the compute pass added. Render thread. */
	DREAMCITYELEMENTS_API void RenderFrame(FRDGBuilder& Graph, FRHITexture* Target, const FFrameToDraw& Frame, FRenderState& State);

	/** What treads on the ground in World: called with the world and the map's centre and extent, adding to Out what treads
	 *  within it now -- its piece since it was last asked. A city's crowd and traffic add theirs; a game's horses, carts, the
	 *  same way (or UDreamCityTrailWriterComponent). Adding one by a name already added puts it in that one's place. */
	using FWriter = TFunction<void(const UWorld&, const FVector2D& Centre, double Extent, TArray<FDreamCityTrailStamp>& Out)>;
	DREAMCITYELEMENTS_API void AddWriter(const UWorld* World, FName Name, FWriter Writer);
	DREAMCITYELEMENTS_API void RemoveWriter(const UWorld* World, FName Name);

	/** What all of World's writers say treads within Extent round Centre now, by writer, at most Most in all, nearest Centre
	 *  first: of those whose Z is known, only those within Reach of Feet, where Feet is known (DreamCity.Trails.HeightReach). */
	DREAMCITYELEMENTS_API void StampsNear(const UWorld& World, const FVector2D& Centre, double Extent, int32 Most, TArray<FDreamCityTrailStamp>& Out,
		TArray<TPair<FName, int32>>* OutByWriter = nullptr, double Feet = FDreamCityTrailStamp::UnknownZ, double Reach = 300.0);

	/** The names of World's writers now. */
	DREAMCITYELEMENTS_API TArray<FName> WritersOf(const UWorld* World);

	/** A person walking at Place (its feet, the way it faces), Speed cm/s: its piece of the last Dt s, behind it along the way
	 *  it goes, 20 cm either side, weighing 0.5. */
	DREAMCITYELEMENTS_API FDreamCityTrailStamp WalkerStamp(const FTransform& Place, double Speed, double Dt);

	/** A vehicle Length by Width cm at Place (its middle on the road, the way it faces), Speed cm/s: its four wheels' pieces of
	 *  the last Dt s, a quarter of its length in from each end and 15 cm in from each side, 15 cm either side, weighing 1. */
	DREAMCITYELEMENTS_API void WheelStamps(const FTransform& Place, double Length, double Width, double Speed, double Dt, TArray<FDreamCityTrailStamp>& Out);

	/** What the console says of the crowd's and the traffic's writers: the most people and vehicles in a frame, nearest first,
	 *  and whether each writes at all (DreamCity.Trails.MaxPeople, .MaxVehicles, .Writers.Crowd, .Writers.Vehicles); and every
	 *  how many frames a person treads, each frame a share of them, a piece that many frames long (.Writers.CrowdEvery). */
	DREAMCITYELEMENTS_API int32 MaxPeople();
	DREAMCITYELEMENTS_API int32 MaxVehicles();
	DREAMCITYELEMENTS_API bool CrowdWrites();
	DREAMCITYELEMENTS_API int32 CrowdEvery();
	DREAMCITYELEMENTS_API bool VehiclesWrite();

	/** Of Candidates, at most Most, those nearest Centre, in the order they were. */
	DREAMCITYELEMENTS_API void KeepNearest(TArray<FDreamCityTrailStamp>& Candidates, const FVector2D& Centre, int32 Most);

	/** A pawn's piece of the ground from where it was (From) to where it is: on its capsule's 0.6 of its radius either side, as
	 *  heavy as Weight, the way it goes or else faces, at its feet -- none (false) where it is not on the ground. */
	DREAMCITYELEMENTS_API bool PawnStamp(const APawn& Pawn, const FVector& From, float Weight, FDreamCityTrailStamp& Out);
}

/**
 * Treads on the trodden ground where its actor goes (Environment.md, Trodden ground): a game's horse, cart or person of its own,
 * anything that walks or rolls and is not the player, the city's crowd or its traffic. Its actor's piece of the ground each
 * frame, from where it was to where it is, Radius either side, as heavy as Weight, at its feet -- the bottom of its bounds --
 * while it is on the ground there (bOnGround: the ground within 50 cm under it; off, always).
 */
UCLASS(ClassGroup = DreamCity, meta = (BlueprintSpawnableComponent, DisplayName = "Dream City Trail Writer"))
class DREAMCITYELEMENTS_API UDreamCityTrailWriterComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = 1, Units = "cm"))
	float Radius = 20.0f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City", meta = (ClampMin = 0, ClampMax = 1))
	float Weight = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dream City")
	bool bOnGround = true;

	virtual void OnRegister() override;
	virtual void OnUnregister() override;

	/** Its piece now, from where it was when last asked; none (false) where its actor is off the ground. Asked again in the
	 *  same frame, its actor where it was, the same piece: the map and any other reader of the world's writers each have it. */
	bool Stamp(FDreamCityTrailStamp& Out);

private:
	bool Tread(FDreamCityTrailStamp& Out);

	FName WriterName;
	FVector Was = FVector::ZeroVector;
	bool bWas = false;
	/** What it last said, in which frame, its actor where. */
	FDreamCityTrailStamp Said;
	FVector SaidAt = FVector::ZeroVector;
	uint64 SaidFrame = MAX_uint64;
	bool bSaid = false;
};

/**
 * The trodden ground of a game's world, drawn round its first local player each frame: what its writers say trod on it handed
 * to the render thread, and drawn there by a view extension of the world's into the frame's own graph, before the scene, one
 * compute pass into the map the materials read (RT_DreamCityTrails, RGBA32F: T, Push). The collection's Trails and TrailsNow
 * say where it is and when. Off (DreamCity.Trails 0), or on a device that cannot draw it (DCR1002), nothing is drawn and the
 * collection's Trails W is 0, so every material draws as with no trails at all.
 */
UCLASS()
class DREAMCITYELEMENTS_API UDreamCityTrailsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void OnWorldBeginPlay(UWorld& World) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Paused, the game's time stands still and nothing treads: drawn on only where DreamCity.Trails.TickWhenPaused says,
	 *  as a measure that pauses the game to measure it needs (DreamCity.Far.Measure). */
	virtual bool IsTickableWhenPaused() const override;

	/** Makes the map nothing trodden on: a new game, a game loaded. The map is made so by itself when the game's time goes
	 *  back. */
	void Reset();

	/** The map's grid now, and what was stamped this frame, by writer. */
	const DreamCity::Trails::FGrid& GetGrid() const
	{
		return Grid;
	}
	const TArray<TPair<FName, int32>>& GetLastStamps() const
	{
		return LastStamps;
	}

	/** The time the map is of, s: the world's game time, as a float. */
	float GetNow() const
	{
		return Now;
	}

	/** Draws the frame handed over last now, in a graph of its own: for a world no view draws, a test's. */
	void DrawPendingNow();

private:
	bool Ready();
	void SetCollection(bool bOn);
	FVector2D View() const;

	UPROPERTY(Transient)
	TObjectPtr<UTextureRenderTarget2D> Map;

	TSharedPtr<DreamCityTrailsPrivate::FDreamCityTrailsViewExtension, ESPMode::ThreadSafe> Extension;
	uint32 Sweeps = 0;
	FLinearColor LastWhere = FLinearColor::Transparent;
	bool bSetWhere = false;
	bool bSaidUnsupported = false;

	DreamCity::Trails::FGrid Grid;
	TArray<TPair<FName, int32>> LastStamps;
	float Now = 0.0f;
	bool bStarted = false;
	bool bResetDue = true;
	bool bSaidMissing = false;
	bool bSaidDrawing = false;
	bool bSaidTrodden = false;
	/** The player's pawn where it was the frame before. */
	TWeakObjectPtr<APawn> Walker;
	FVector WalkerWas = FVector::ZeroVector;
	FDelegateHandle DebugDraw;
};
