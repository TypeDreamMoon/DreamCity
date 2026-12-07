// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Components/ActorComponent.h"
#include "DreamCityFar.h"
#include "DreamCityFarLights.h"
#include "DreamCityFarMeasure.h"
#include "DreamCityFarQuality.h"
#include "DreamCityFarResident.h"
#include "DreamCityFarTraffic.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/ObjectKey.h"
#include "DreamCityFarComponent.generated.h"

class UDreamCityData;
class UPrimitiveComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
class UDreamCityRuntimeComponent;
class UTexture2D;
struct FDreamCityDrawnCell;

namespace DreamCity::Far
{
	/** The far view's master materials (made by the kit meshes commandlet), its buildings' and its ground's, and what they
	 *  are told. */
	inline constexpr const TCHAR* MasterPath = TEXT("/DreamCity/Materials/M_DreamCityFar.M_DreamCityFar");
	inline constexpr const TCHAR* GroundMasterPath = TEXT("/DreamCity/Materials/M_DreamCityFarGround.M_DreamCityFarGround");
	namespace Parameters
	{
		/** Which of the city's cells are drawn now, a texel each, 1 drawn: R8, GridWidth by GridHeight. */
		inline const FName DrawnCells(TEXT("DrawnCells"));
		inline const FName GridWidth(TEXT("GridWidth"));
		inline const FName GridHeight(TEXT("GridHeight"));
		/** The ground (UDreamCityData::FarGround): its corners' heights, R32F, and its squares' kinds, G8; where its grid starts,
		 *  world cm, its step, and its squares along X and Y. */
		inline const FName GroundHeights(TEXT("GroundHeights"));
		inline const FName GroundKinds(TEXT("GroundKinds"));
		inline const FName GroundOrigin(TEXT("GroundOrigin"));
		inline const FName GroundStep(TEXT("GroundStep"));
		inline const FName GroundSquares(TEXT("GroundSquares"));
		/** The city's runs of storeys (UDreamCityData::FarStoreys), RGBA32F, three texels a run, RunsPerRow along a row; and
		 *  its facades' cards (UDreamCityData::FarCards), G8, CardsPerRow along a row, and their texels along X and Y. */
		inline const FName Storeys(TEXT("Storeys"));
		inline const FName Cards(TEXT("Cards"));
		inline const FName CardsSize(TEXT("CardsSize"));
		/** How brightly a lit window glows far away, as the near windows' glass does. */
		inline const FName WindowGlow(TEXT("FarWindowGlow"));
		/** Its facades drawn: off, its boxes in bands alone (a static switch). */
		inline const FName Facades(TEXT("Facades"));
		/** How brightly a far light glows. */
		inline const FName LightGlow(TEXT("FarLightGlow"));
		/** The far traffic's: the tide of its day (DreamCity::Far::TideTableOf, R32F, 96 by 1), its vehicles a kilometre of
		 *  lane, where the vehicles about the players stand for it (from, to, cm), how brightly its lamps glow. */
		inline const FName TideTable(TEXT("TideTable"));
		inline const FName Density(TEXT("FarDensity"));
		inline const FName NearFrom(TEXT("FarNearFrom"));
		inline const FName NearTo(TEXT("FarNearTo"));
		inline const FName TrafficGlow(TEXT("FarTrafficGlow"));
		/** Which kinds of its lights are drawn, a bit each by EFarLightKind (DreamCity::Far::LightKindsAt). */
		inline const FName LightKinds(TEXT("FarLightKinds"));
	}

	/** How many squares along each side a cell's patch of ground is drawn with. */
	inline constexpr int32 PatchSquares = 16;

	/** What each box tells the material of itself, by index. */
	namespace Data
	{
		enum : int32
		{
			/** Its first cell, from the grid's first. */
			CellX,
			CellY,
			/** How many more cells it lies in along X and Y. */
			SpanX,
			SpanY,
			/** Its building's random, 0 to 1. */
			Random,
			/** Its building's storey, cm: the bands' spacing, or its facade's. */
			Storey,
			/** Half its size along its own X and Y, its height, cm, and how far it is turned, radians: what a pixel shader cannot
			 *  read of its instance's transform (it reads its primitive's). */
			HalfX,
			HalfY,
			Height,
			Yaw,
			/** Its facade (FDreamCityFarFacade): its first run of storeys in the city's (-1 where it has none) and how many, how
			 *  far in its windows are, its rise, what its storeys are for and its shops' hours. */
			First,
			Runs,
			Inset,
			RiseBase,
			Use,
			Hours,
			Count
		};
	}

	/** How long a cell is drawn before the boxes in it are hidden, s: as Nanite streams what it draws in. */
	inline constexpr double Warmup = 0.5;

	/** How many cells along either axis the grid of drawn cells holds at most. */
	inline constexpr int32 MostGrid = 256;

	/** The size of a city's cells as a bake makes them, cm, where its masses do not say. */
	inline constexpr double BakedCellSize = 12800.0;

	/** The storey the bands are drawn at where nothing says, cm. */
	inline constexpr double Storey = 350.0;
}

/** The project's far view (Far.md, Its settings): its quality and how far out the players' cells are drawn in full, where the
 *  game does not say; whether the editor's viewports draw it too. A city's actor may say so for itself. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Far View"))
class DREAMCITYELEMENTS_API UDreamCityFarSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Drawn in the editor's viewports as well as in play: off, so that editing is not slowed nor what is picked hidden. */
	UPROPERTY(Config, EditAnywhere, Category = "Far View")
	bool bDrawInEditor = false;

	/** Its quality where the game does not say (DreamCity.Far.Quality): -1 as the engine's view distance quality is (0 and 1
	 *  light, 2 full, 3 graded), else 0 none, 1 light, 2 full, 3 graded (as full until its grades are made). */
	UPROPERTY(Config, EditAnywhere, Category = "Far View", meta = (ClampMin = "-1", ClampMax = "3"))
	int32 DefaultQuality = -1;

	/** How far about each player the cells of a city are drawn in full, m, where the game does not say
	 *  (DreamCity.Far.NearRange): 0 as far as the map loads them. More costs memory and loading as the player moves (Far.md). */
	UPROPERTY(Config, EditAnywhere, Category = "Far View", meta = (ClampMin = "0", Units = "Meters"))
	float NearRange = 0.0f;

	/** How near a tall building leaves its aviation lights dark to a taller one lit, m, where the game does not say
	 *  (DreamCity.Far.AviationShield): a cluster of tall ones lit at its tallest, as real ones are; 0 lights every one. */
	UPROPERTY(Config, EditAnywhere, Category = "Far View", meta = (ClampMin = "0", Units = "Meters"))
	float AviationShield = 200.0f;
};

/**
 * A baked city's far view (Far.md): each building, out past the cells drawn now, as the few boxes of its masses
 * (UDreamCityData::FarMasses) -- or, of a city baked before they were kept, one box round its pieces -- drawn for the whole
 * city at once, the boxes in the cells drawn now hidden on the GPU -- its baked cells (ADreamCityCellActor) or, where it
 * grows at run time, the cells its UDreamCityRuntimeComponent grows, of that component's CellSize. Held by the city's
 * actor, loaded with it and never streamed: a runtime component on another actor has no far view of its own. Drawn in
 * play; in the editor only where it or the project says (bDrawInEditor, UDreamCityFarSettings). Game thread.
 */
UCLASS(ClassGroup = DreamCity)
class DREAMCITYELEMENTS_API UDreamCityFarComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDreamCityFarComponent();

	/** Drawn in the editor's viewports as well as in play, whatever the project says. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Far View")
	bool bDrawInEditor = false;

	/** The highest quality its city is drawn at, whatever the game says (DreamCity::Far::Quality): a small town's might be 1. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Far View", meta = (ClampMin = "0", ClampMax = "3"))
	int32 MaxQuality = DreamCity::Far::Quality::Most;

	/** The quality it is drawn at now (DreamCity::Far::QualityOf, under MaxQuality); the game's, the project's and the engine's
	 *  as they are now. */
	int32 GetQuality() const { return Applied; }
	int32 WantedQuality() const;

	/** How many boxes it draws, and of them roofs; how many cells' patches of ground. */
	int32 NumBoxes() const;
	int32 NumRoofs() const;
	int32 NumGroundPatches() const;

	/** How many of its city's facades' cards it draws from. */
	int32 NumCards() const;

	/** How many bands of its lanes it draws (DreamCity::Far::BandsOf); where the vehicles about the players stand for them,
	 *  from and to, cm, and how many a kilometre, as its world's traffic says (UDreamCityTrafficComponent). */
	int32 NumBands() const;
	FVector2D GetTrafficNear() const { return TrafficNear; }
	float GetTrafficDensity() const { return TrafficDensity; }

	/** How many lights it draws (DreamCity::Far::LightsOf), and of each kind. */
	int32 NumLights() const;
	int32 NumLightsOf(DreamCity::Far::EFarLightKind Kind) const;

	/** The masses it draws now. */
	TConstArrayView<FDreamCityFarMass> GetMasses() const { return Masses; }

	/** The game's round it was built for (UDreamCityShownSubsystem::GetRound; Far.md, Rounds): the round changed, made again. */
	EDreamCityRound GetBuiltRound() const { return BuiltRound; }

	/** What it draws as it is (DreamCityFarResident.h): its landmarks' lots, which have no boxes; how many of their pieces it
	 *  draws and in how many groups; in how many cells it draws its raised lines, and how many triangles. */
	TConstArrayView<FDreamCityId> GetLandmarks() const { return Landmarks; }
	int32 NumLandmarkPieces() const { return LandmarkPieces; }
	int32 NumResidentGroups() const { return Resident.Num(); }
	int32 NumRaisedCells() const { return RaisedCells; }
	int32 NumRaisedTriangles() const { return RaisedTriangles; }

	/** Whether what it draws as it is in a cell is shown now: its buildings shown, and the cell not hidden. */
	bool IsResidentShown(const FIntPoint& Cell) const;

	/** Of each layer it draws: its instances and the memory it holds, as it was last built (stat DreamCityFar, Far.md). */
	DreamCity::Far::FFarLayerCost CostOf(DreamCity::Far::EFarLayer Layer) const;

	/** Whether a layer is shown now; the material its boxes are drawn with now; how many times it has been built. */
	bool IsLayerShown(DreamCity::Far::EFarLayer Layer) const;
	const UMaterialInterface* GetBoxMaterial() const;
	int32 GetBuilds() const { return Builds; }

	/** How long it took the game thread to build, ms, the last time it was built; the size of the cells it hides its proxies in,
	 *  cm: its grower's (UDreamCityRuntimeComponent::CellSize) where its city grows at run time, else the cell bake's. */
	double GetBuildMs() const { return BuildMs; }
	double GetCellSize() const { return CellSize; }

	/** How many of its city's cells are drawn now, and how many of them its boxes are hidden in. */
	int32 NumDrawnCells() const { return DrawnBy.Num(); }
	int32 NumHiddenCells() const { return HiddenCount; }

	/** Its game thread's time a frame, ms, smoothed over the last few seconds. */
	double GetTickMs() const { return TickMs; }

	/** Whether the boxes in a cell of its city are hidden now: the cell drawn, and for Warmup. */
	bool IsCellHidden(const FIntPoint& Cell) const;

	/** Whether it is still working out its boxes, of a city baked before its masses were kept. */
	bool IsWorking() const { return Pending.IsValid(); }

	/** Made again: as its city changes. Keeping what it was told of the cells drawn, where its city is baked again at the same
	 *  cells' size: a cell grown again and told drawn before it is made again is hidden as it is made. */
	void Rebuild(bool bKeepDrawn = false);

	virtual void OnRegister() override;
	virtual void OnUnregister() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif

private:
	bool ShouldDraw() const;
	void Start();
	void Build(const UDreamCityData& City, TConstArrayView<FDreamCityFarMass> Masses, double CellSize);
	/** Its ground's patches, a cell each that has ground, and their textures; the cells, for the grid of drawn cells. */
	void BuildGround(const UDreamCityData& City, const TSet<FIntPoint>& Cells);
	/** Its lights, a point each, hidden in the cells drawn as its boxes are. */
	void BuildLights(TConstArrayView<DreamCity::Far::FFarLight> Lights);
	/** Its traffic, a band each, faded in past the vehicles about the players. */
	void BuildTraffic(const UDreamCityData& City, TConstArrayView<DreamCity::Far::FFarBand> Bands);
	/** What it draws as it is: its landmarks' pieces and its raised lines' surfaces, a group each a cell, hidden as the cell is. */
	void BuildResident(const UDreamCityData& City, DreamCity::Far::FResident&& Made);
	/** Its groups in a cell shown or hidden as the cell and its buildings are. */
	void ShowResident(const FIntPoint& Cell);
	/** Where its world's traffic has its vehicles about the players, and how many: true where it says. */
	bool ReadTraffic();
	void Clear(bool bKeepDrawn = false);
	/** What each layer holds, counted as it is built. */
	void CountCosts();
	/** Its groups shown, its boxes' material and its lights' kinds as Quality and the console's switches say. */
	void ApplyQuality(int32 Quality);
	void HearDrawn(const FDreamCityDrawnCell& Cell);
	void HearGone(const UObject& Owner, const FIntPoint& Cell);
	void SetHidden(const FIntPoint& Cell, bool bHidden);

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Boxes;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Roofs;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Ground;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Lights;

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Traffic;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> TideTable;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> TrafficMaterial;

	/** Where the vehicles about the players stand for its traffic, and how many; whether its world's traffic said so yet. */
	FVector2D TrafficNear = FVector2D(DreamCity::Far::NearFrom, DreamCity::Far::NearTo);
	float TrafficDensity = DreamCity::Far::LaneDensity;
	bool bTrafficRead = false;
	/** The vehicles' component's class, found by its name: none where its module is not loaded. */
	TWeakObjectPtr<UClass> TrafficClass;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DrawnCells;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GroundHeights;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GroundKinds;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Storeys;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> Cards;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	/** Its boxes' at the light quality: the light instance of their master, told what Material is. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LiteMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GroundMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> LightsMaterial;

	/** How many lights of each kind it draws. */
	int32 LightCounts[DreamCity::Far::FarLightKinds] = {};

	/** What it draws as it is, a group each a cell, and the cell each is in; its landmarks' lots; whether its buildings are
	 *  shown, and so they; worked out off the game thread. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UPrimitiveComponent>> Resident;
	TArray<FIntPoint> ResidentCells;
	TMultiMap<FIntPoint, int32> ResidentIn;
	TArray<FDreamCityId> Landmarks;
	int32 LandmarkPieces = 0;
	int32 RaisedCells = 0;
	int32 RaisedTriangles = 0;
	int64 ResidentBytes = 0;
	bool bResidentShown = true;
	TFuture<DreamCity::Far::FResident> PendingResident;

	TWeakObjectPtr<const UDreamCityData> BuiltFor;
	/** What grows its city at run time, on its actor: its cells are those it hides its proxies in; and the cell each lot of
	 *  its city grows in whole there, by which its buildings and the lights on its lots are hidden. */
	TWeakObjectPtr<const UDreamCityRuntimeComponent> Grower;
	TMap<FDreamCityId, FIntPoint> LotCells;
	/** The cell a light is hidden in: its lot's where its city grows at run time, else where it stands. */
	FIntPoint LightCellOf(const DreamCity::Far::FFarLight& Light) const;
	/** Its city's revision as it was built: baked again since, made again. */
	int32 BuiltRevision = INDEX_NONE;
	EDreamCityRound BuiltRound = EDreamCityRound::R1;
	/** The game's round now in its world: the first where none says. */
	EDreamCityRound RoundNow() const;
	TFuture<TArray<FDreamCityFarMass>> Pending;
	TArray<FDreamCityFarMass> Masses;
	double CellSize = DreamCity::Far::BakedCellSize;
	int32 CardCount = 0;

	/** The grid of drawn cells: its first cell and its size; whether it hides at all (none past MostGrid). */
	FIntPoint GridMin = FIntPoint::ZeroValue;
	FIntPoint GridSize = FIntPoint::ZeroValue;
	TArray<uint8> Hidden;
	int32 HiddenCount = 0;
	bool bHiding = false;

	/** Which drawers draw each cell of its city now, and since when, until it is hidden. */
	TMap<FIntPoint, TSet<FObjectKey>> DrawnBy;
	TMap<FIntPoint, double> Warming;

	FDelegateHandle DrawnHandle;
	FDelegateHandle GoneHandle;
	/** The quality its groups were last shown at, none yet. */
	int32 Applied = INDEX_NONE;

	DreamCity::Far::FFarLayerCost Costs[DreamCity::Far::FarLayers];
	double TickMs = 0.0;
	int32 Builds = 0;
	double BuildBegan = 0.0;
	double BuildMs = 0.0;
};
