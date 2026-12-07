// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "NavRelevantComponent.h"
#include "Subsystems/WorldSubsystem.h"
#include "UObject/ObjectKey.h"
#include "DreamCityNavigationRuntime.generated.h"

class AActor;
class UDreamCityData;
class UDreamCityInteractionSubsystem;
class UNavAreaBase;
struct FDreamCityDrawnCell;

// What of a city moves, marked on its navigation mesh as the game runs (Navigation.md, What moves): the pieces that stand
// in the way where they stand now, and each door's doorway by what its door lets through now -- over the mesh as it was
// built, which a city's map makes again only where its areas change (DynamicModifiersOnly).

/** A convex piece of the navigation marked with an area as the game runs: its outline, counter-clockwise, and the heights
 *  between which it marks, world cm. */
USTRUCT()
struct DREAMCITYINTERACTION_API FDreamCityRuntimeNavMark
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FVector2D> Points;

	UPROPERTY()
	double MinZ = 0.0;

	UPROPERTY()
	double MaxZ = 0.0;

	UPROPERTY()
	TSubclassOf<UNavAreaBase> Area;
};

/** What a drawn cell of a city marks with one area on the navigation as the game runs: its movers where they stand, its
 *  doorways by their doors. An element of the navigation of its own, made again where it changes; of one area alone, as
 *  the engine orders an element's modifiers by its first one's. */
UCLASS(ClassGroup = DreamCity)
class DREAMCITYINTERACTION_API UDreamCityRuntimeNavComponent : public UNavRelevantComponent
{
	GENERATED_BODY()

public:
	UDreamCityRuntimeNavComponent();

	UPROPERTY(VisibleAnywhere, Category = "Dream City")
	TArray<FDreamCityRuntimeNavMark> Marks;

	virtual void GetNavigationData(FNavigationRelevantData& Data) const override;
	virtual void CalcAndCacheBounds() const override;
};

/** How a doorway is marked: by nothing where its door stands open, else by what its door lets through (Navigation.md,
 *  Doors). */
enum class EDreamCityDoorwayMark : uint8
{
	None,
	Door,
	Locked,
	NotReady,
};

namespace DreamCity::Navigation
{
	/** The area a doorway so marked is marked with: none for an open door's. */
	DREAMCITYINTERACTION_API TSubclassOf<UNavAreaBase> AreaOfDoorway(EDreamCityDoorwayMark Mark);

	/** A doorway's mark on the navigation: the way through a door from where someone stands before it to where they stand
	 *  behind it, as wide as it opens, from DoorwayBelow under its feet to DoorwayAbove over them. */
	inline constexpr double DoorwayBelow = 50.0;
	inline constexpr double DoorwayAbove = 250.0;
	DREAMCITYINTERACTION_API FDreamCityRuntimeNavMark DoorwayMark(const FVector& Outside, const FVector& Inside, double Width, TSubclassOf<UNavAreaBase> Area);

	/** A mover's mark: the box it stands in, down ObstacleDown so it reaches the ground, and ObstacleGrow wider round -- half
	 *  an agent's radius, so no seam is let by along its edge -- marked with the engine's null area. */
	inline constexpr double ObstacleDown = 100.0;
	inline constexpr double ObstacleGrow = 17.0;

	/** How high over a mover's foot what it holds of the ground reaches, as a settle table's Headroom does (Grammar.md, Settle
	 *  tables): what hangs higher -- a lamp's arm, a sign, an awning -- marks nothing under it
	 *  (UDreamCityInteractionSubsystem::GroundOf, DreamCity::Agents::FootprintBelow). */
	inline constexpr double ObstacleHeadroom = 210.0;
	DREAMCITYINTERACTION_API FDreamCityRuntimeNavMark ObstacleMark(const FBox& Box);

	/** A blockade's mark (Navigation.md, Blockades): across the way at Location, Width wide -- its line square to Across -- and
	 *  BlockadeDepth deep along Across, from MinZ to MaxZ, marked with Area (UDreamCityNavAreaBlockade, where none is given). */
	inline constexpr double BlockadeDepth = 100.0;
	DREAMCITYINTERACTION_API FDreamCityRuntimeNavMark BlockadeMark(const FVector& Location, const FVector& Across, double Width, double MinZ, double MaxZ,
		TSubclassOf<UNavAreaBase> Area = nullptr);
}

/**
 * Keeps a city's navigation marked with what moves as the game runs (Navigation.md, What moves): for each cell drawn, an
 * element of the navigation (UDreamCityRuntimeNavComponent) of the pieces standing in the way in it where they stand now
 * (UDreamCityInteractionSubsystem::ForEachObstacle) and of the doorways of its swinging and sliding doors, by what each door
 * lets through now, as the public asks (IsDoorLocked, DoorOpenOf). A door that stands still -- a curtain, a shop front --
 * is geometry, and no doorway. Made again round what the interaction says moved (OnAreaChanged); doors asked again as it says
 * they changed (OnDoorAccessChanged), at most DoorsPerFrame a frame -- those it names first, a whole city's after. Game and
 * play-in-editor worlds; game thread.
 */
UCLASS()
class DREAMCITYINTERACTION_API UDreamCityNavigationSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDreamCityNavigationSubsystem* Get(const UObject* Context);

	/** How many doors are asked again a frame at most. */
	static constexpr int32 DoorsPerFrame = 200;

	/** How many doors wait to be asked again. */
	int32 DoorsWaiting() const { return Named.Num() + Whole.Num(); }

	/** Told the box where what it marks changed -- a cell drawn or gone with its part of the navigation, its marks made again
	 *  -- as it is told the navigation: what a way found or not found there before may no longer be. */
	TMulticastDelegate<void(const FBox& Where)> OnMarksChanged;

	/**
	 * Marks the world's navigation as the game runs with Marks for Source, in place of what it marked before (Navigation.md,
	 * Blockades): a blockade shut (UDreamCityNavAreaBlockade), an opening locked with no door to lock it
	 * (UDreamCityNavAreaDoorLocked), what is no way at all (the engine's null area) -- each by every drawn cell its middle
	 * stands in, as it is drawn. One whose middle no drawn cell stands over -- a stretch of road no piece of a cell's is over, a
	 * city that draws no pieces -- by the world's own element, so that none is lost. None given, Source's taken away.
	 */
	void SetShutMarks(const UObject* Source, TArray<FDreamCityRuntimeNavMark> Marks);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	using FCellKey = TPair<FObjectKey, FIntPoint>;
	using FDoorKey = TPair<FObjectKey, int32>;

	/** The areas a cell marks with, an element each: nothing (its obstacles, its doors not ready), a door's, a locked door's, a
	 *  blockade's. */
	static constexpr int32 NumAreas = 4;

	/** Which of a cell's elements marks with Area. */
	static int32 SlotOf(const UClass* Area);

	/** What each source shuts (SetShutMarks). */
	TMap<TObjectKey<UObject>, TArray<FDreamCityRuntimeNavMark>> ShutMarks;

	struct FCell
	{
		TWeakObjectPtr<const UDreamCityData> City;
		FBox Bounds = FBox(ForceInit);
		TMap<int32, EDreamCityDoorwayMark> Doors;
		TArray<FBox> Obstacles;
		/** Whether of a piece of its obstacles it could read no mesh -- one drawn by a cell not drawn yet -- and took its box. */
		bool bGuessed = false;
		TWeakObjectPtr<AActor> Actor;
		TWeakObjectPtr<UDreamCityRuntimeNavComponent> Components[NumAreas];
		/** Whether more marks than the budget were said of it (DCF1006), once. */
		bool bSaidOver = false;
	};

	void CellDrawn(const FDreamCityDrawnCell& Cell, const FBox& Bounds);
	void CellGone(FObjectKey Owner, const FIntPoint& Cell);
	void AreaChanged(const UDreamCityData& City, const FBox& Before, const FBox& After);
	/** The cells gathered as many places were told made again, each once. */
	void AreasTold();
	/** Its obstacles found again and its marks made again, the navigation told where they changed. */
	void Refind(FCell& Cell);
	void DoorAccessChanged(const UDreamCityData* City, TConstArrayView<int32> Items);

	/** A door's mark now, as the public asks. */
	EDreamCityDoorwayMark MarkOf(const UDreamCityData& City, int32 Item) const;
	void FindObstacles(FCell& Cell);
	/** Its marks made again, each element told the navigation only where its own changed: the box where they changed, empty
	 *  where none did. */
	FBox Remark(FCell& Cell);
	/** Cell's elements marking with Marks, each told the navigation only where its own changed: the box where they changed. */
	FBox Apply(FCell& Cell, TArray<FDreamCityRuntimeNavMark> (&Marks)[NumAreas], const UObject* Of);
	/** The shut marks no drawn cell stands over, marked by Loose: told the navigation where they changed. */
	void RemarkLoose();

	TMap<FCellKey, FCell> Cells;
	/** The world's own element of what is shut where no cell drawn stands (SetShutMarks), its city none. */
	FCell Loose;
	/** The cells each door is in. */
	TMap<FDoorKey, TArray<FCellKey>> CellsOfDoor;
	/** Doors to ask again: those told by name, and those of whole cities. */
	TArray<FDoorKey> Named;
	TArray<FDoorKey> Whole;
	TMap<FObjectKey, TWeakObjectPtr<const UDreamCityData>> Cities;
	FDelegateHandle DrawnHandle, GoneHandle, AreaHandle, DoorHandle, ToldHandle;
	/** The cells a place told meets, gathered as the interaction tells many (IsTellingAreas). */
	TSet<FCellKey> Stale;
	TWeakObjectPtr<UDreamCityInteractionSubsystem> Teller;
};
