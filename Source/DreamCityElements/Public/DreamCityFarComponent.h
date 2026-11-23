// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Components/ActorComponent.h"
#include "DreamCityFar.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/ObjectKey.h"
#include "DreamCityFarComponent.generated.h"

class UDreamCityData;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;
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
			/** Its building's storey, cm: the bands' spacing. */
			Storey,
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

/** The project's far view (Far.md): whether the editor's viewports draw it too. A city's actor may say so for itself. */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Dream City Far View"))
class DREAMCITYELEMENTS_API UDreamCityFarSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Drawn in the editor's viewports as well as in play: off, so that editing is not slowed nor what is picked hidden. */
	UPROPERTY(Config, EditAnywhere, Category = "Far View")
	bool bDrawInEditor = false;
};

/**
 * A baked city's far view (Far.md): each building, out past the cells drawn now, as the few boxes of its masses
 * (UDreamCityData::FarMasses) -- or, of a city baked before they were kept, one box round its pieces -- drawn for the whole
 * city at once, the boxes in the cells drawn now hidden on the GPU. Held by the city's actor, loaded with it and never
 * streamed. Drawn in play; in the editor only where it or the project says (bDrawInEditor, UDreamCityFarSettings). Game
 * thread.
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

	/** How many boxes it draws, and of them roofs; how many cells' patches of ground. */
	int32 NumBoxes() const;
	int32 NumRoofs() const;
	int32 NumGroundPatches() const;

	/** The masses it draws now. */
	TConstArrayView<FDreamCityFarMass> GetMasses() const { return Masses; }

	/** Whether the boxes in a cell of its city are hidden now: the cell drawn, and for Warmup. */
	bool IsCellHidden(const FIntPoint& Cell) const;

	/** Whether it is still working out its boxes, of a city baked before its masses were kept. */
	bool IsWorking() const { return Pending.IsValid(); }

	/** Made again: as its city changes. */
	void Rebuild();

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
	void Clear();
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
	TObjectPtr<UTexture2D> DrawnCells;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GroundHeights;

	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> GroundKinds;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> Material;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> GroundMaterial;

	TWeakObjectPtr<const UDreamCityData> BuiltFor;
	/** Its city's revision as it was built: baked again since, made again. */
	int32 BuiltRevision = INDEX_NONE;
	TFuture<TArray<FDreamCityFarMass>> Pending;
	TArray<FDreamCityFarMass> Masses;
	double CellSize = DreamCity::Far::BakedCellSize;

	/** The grid of drawn cells: its first cell and its size; whether it hides at all (none past MostGrid). */
	FIntPoint GridMin = FIntPoint::ZeroValue;
	FIntPoint GridSize = FIntPoint::ZeroValue;
	TArray<uint8> Hidden;
	bool bHiding = false;

	/** Which drawers draw each cell of its city now, and since when, until it is hidden. */
	TMap<FIntPoint, TSet<FObjectKey>> DrawnBy;
	TMap<FIntPoint, double> Warming;

	FDelegateHandle DrawnHandle;
	FDelegateHandle GoneHandle;
	bool bShown = true;
};
