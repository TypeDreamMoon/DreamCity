// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "DreamCityEnvironment.h"
#include "DreamCityId.h"
#include "GameFramework/Actor.h"
#include "UObject/ObjectKey.h"
#include "DreamCityActor.generated.h"

class UDreamCityBlockadeComponent;
class UDreamCityData;
class UDreamCityFarComponent;
class UDreamCityLeavesComponent;
class UDreamCityNightComponent;
class UDreamCityOverrides;
class UDreamCityTrafficDrawingComponent;
class UDynamicMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
struct FDreamCityCell;
struct FDreamCityInstanceGroup;

/** The pieces of one mesh made of the same materials in a square of a city's preview: the instanced mesh drawing them,
 *  and per instance, in the mesh's order, a fingerprint of where it stands and how it is tinted, and its identity. */
USTRUCT()
struct FDreamCityPreviewPieces
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Component;

	TArray<uint64> Drawn;
	TArray<FDreamCityId> Pieces;

	/** Its pieces are ones that move, drawn apart (DreamCity::Drawn::ApplyMoving). */
	bool bMoves = false;
	bool bTinted = false;
	bool bGrimed = false;
	bool bLit = false;
};

/** One square of a city's preview: its surfaces as one mesh and its decals -- the streets' paint -- as another, drawn as
 *  decals are, with a fingerprint of what they were drawn from; and its pieces by mesh and materials, the lots' apart from
 *  the streets'. */
USTRUCT()
struct FDreamCityPreviewCell
{
	GENERATED_BODY()

	UPROPERTY(Transient)
	TObjectPtr<UDynamicMeshComponent> Surfaces;

	UPROPERTY(Transient)
	TObjectPtr<UDynamicMeshComponent> Decals;

	UPROPERTY(Transient)
	TMap<FString, FDreamCityPreviewPieces> Pieces;

	uint64 SurfacesFingerprint = 0;
};

/** What drawing a city's preview did: the squares it holds, those whose surfaces it drew again, the pieces it added,
 *  took away and kept as they were, and the squares it took away. */
struct FDreamCityPreviewDraw
{
	int32 Squares = 0;
	int32 Surfaces = 0;
	int32 Added = 0;
	int32 Removed = 0;
	int32 Kept = 0;
	int32 SquaresRemoved = 0;
};

/**
 * A compiled city in a level: the .dct it comes from, its asset, and -- until it is baked into cells -- a preview of
 * it, in squares of PreviewCellSize: in each, the ground, streets and the grammars' polygons as one dynamic mesh, a
 * material per kind, the decals among them -- the streets' paint -- as another, drawn as decals are and as the bake
 * draws them, and the kit pieces -- the lots' and what the street profiles placed along the roads -- as an
 * instanced mesh per mesh, boxes where a slot has none. The preview is made from the asset when the actor is
 * registered, and whenever the asset is baked again only the squares whose contents changed are drawn again; none of
 * it is saved with the level. Baked into cells (ADreamCityCellActor), the city is in the level for good and the preview
 * is turned off. Given a UDreamCityRuntimeComponent, the city grows at run time instead, cell by cell, and a game draws
 * no preview.
 */
UCLASS()
class DREAMCITYELEMENTS_API ADreamCityActor : public AActor
{
	GENERATED_BODY()

public:
	ADreamCityActor();

	UPROPERTY(EditAnywhere, Category = "Dream City")
	TObjectPtr<UDreamCityData> City;

	/** The .dct the city is compiled from: a file relative to the project, or a package, "@dreamcity/cities/Island". */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	FString Source;

	/** What hands changed, kept by identity across compiles; made when a hand edit is first adopted. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	TObjectPtr<UDreamCityOverrides> Overrides;

	/** Lights the city at night: its materials' Night, and lights at the street lights near the view (DreamCityNight.h). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityNightComponent> Night;

	/** Draws the city's fallen leaves near the view as leaves of their own: falling from its trees in their season, and lying on
	 *  its ground (DreamCityLeaves.h). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityLeavesComponent> Leaves;

	/** Draws a baked city's buildings far away, out past the cells drawn now, as the few boxes of their masses
	 *  (DreamCityFarComponent.h, Far.md). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityFarComponent> Far;

	/** Keeps the player out of the city's blockades closed in a game, a box at each (DreamCityBlockadeCollision.h). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dream City")
	TObjectPtr<UDreamCityBlockadeComponent> Blockades;

	/** Draws the city from its asset; turned off when the city is baked into cells. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bPreview = true;

	/** Compiles the city again -- and bakes it into cells again where it was -- when its overrides change: edited,
	 *  adopted, undone or redone. At most once a frame, however many change. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bRemakeWhenOverridesChange = true;

	/** Compiles the city again when what it reads of its level changes -- a spline moved, reshaped, renamed, added or
	 *  deleted where it reads them, its ground moved, a zone over it drawn, moved or ruled differently -- at most once a
	 *  frame while it is dragged. A city baked into
	 *  cells is baked again once the drag ends. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bRemakeWhenLevelChanges = true;

	/** Compiles the city again as soon as one of its sources -- its .dct, a grammar, a kit -- is written, while it is
	 *  drawn as a preview: what is saved in a text editor shows in the level. A city baked into cells is only said to
	 *  be out of date. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bRemakeWhenSourcesChange = true;

	/** Compiles and bakes the city for an offline render rather than a game: a surface tiled with a kit piece that names
	 *  a Flat material lays the pieces themselves, and those at its edge are cut out of their meshes. Grown at run time,
	 *  the city is a game's still. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bOffline = false;

	/** Compiles the city even where its anchors moved farther than their Tolerance from where the bake before put them, or
	 *  are bound to no lot: they are baked where they stand now, said as warnings. Off, such a compile stops, the city left
	 *  as it was (DreamCity::Project::AnchorsStopTheBake). For the one compile that should move them; off again after. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bAcceptAnchorMoves = false;

	/** How wide the squares are that the preview is drawn in: compiled again, the city draws again only the squares
	 *  whose contents changed. Smaller squares redraw less round a change, larger ones make fewer meshes. */
	UPROPERTY(EditAnywhere, AdvancedDisplay, Category = "Dream City", meta = (ClampMin = 1000, Units = "cm"))
	double PreviewCellSize = 10000.0;

#if WITH_EDITORONLY_DATA
	/** Draws over the city what moves along its streets is to move on: each lane the way traffic runs on it, with its stop
	 *  line, the ways through the junctions, and the walkways and crossings. */
	UPROPERTY(EditAnywhere, Category = "Dream City")
	bool bShowTraffic = false;

	/** What draws it. */
	UPROPERTY()
	TObjectPtr<UDreamCityTrafficDrawingComponent> TrafficDrawing;
#endif

	/** Draws the whole city again from its asset. */
	UFUNCTION(CallInEditor, BlueprintCallable, Category = "Dream City")
	void Rebuild();

#if WITH_EDITOR
	/** Compiles Source with this level's splines, bakes it into City -- a new asset under /Game/DreamCity when there is
	 *  none -- and draws it. What is said goes to the Dream City message log. */
	UFUNCTION(CallInEditor, Category = "Dream City")
	void Compile();

	/** Compiles the city as Compile does, then bakes it into cell actors in this level for good and turns the preview
	 *  off; save the level to keep them. */
	UFUNCTION(CallInEditor, Category = "Dream City")
	void BakeIntoCells();

	/** What Compile and BakeIntoCells do; the editor module sets them. */
	static TFunction<void(ADreamCityActor&)> CompileHandler;
	static TFunction<void(ADreamCityActor&)> BakeHandler;

	/** Writes the baked city into Landscape as LandscapeWrite says, in an edit layer of its own: the landscape under the
	 *  city's ground lies just under it, eases back to its own height beyond it, and is painted where the city has built.
	 *  What is said goes to the Dream City message log (Environment.md). */
	UFUNCTION(CallInEditor, Category = "Dream City|Landscape")
	void WriteToLandscape();

	/** What WriteToLandscape does; the editor module sets it. */
	static TFunction<void(ADreamCityActor&)> LandscapeHandler;

	/** Looks for where the baked city's surfaces fail to meet inside its boundary -- holes nothing is drawn under, drops
	 *  nothing stands across -- and lists them in the Dream City message log by the 20 m squares they lie in, each with a
	 *  link that moves the view there (City.md, Seams). */
	UFUNCTION(CallInEditor, Category = "Dream City")
	void FindSeams();

	/** What FindSeams does; the editor module sets it. */
	static TFunction<void(ADreamCityActor&)> SeamsHandler;


	/** Sets this partitioned map for the baked city's navigation and builds it, a chunk a cell, only where its cells changed
	 *  since the last build (Navigation.md, Building it): the map is saved first, the navigation built in a process of its
	 *  own, and the map loaded again after. */
	UFUNCTION(CallInEditor, Category = "Dream City|Navigation")
	void BuildNavigation();

	/** What BuildNavigation does; the editor module sets it. */
	static TFunction<void(ADreamCityActor&)> NavigationHandler;

	/** Lets the small roads its overrides keep go -- kept as they were by a DreamCity that kept them, their blocks never filled
	 *  again -- where whatever else is selected in the level stands, the box of it in plan, or, with nothing else selected,
	 *  everywhere: those blocks are filled again, round a kept road that crosses the box's edge, and the city's roads are moved
	 *  in its text from then on, with edits { } (Overrides.md, Small roads kept). */
	UFUNCTION(CallInEditor, Category = "Dream City|Small Roads")
	void LetKeptSmallRoadsGo();

	/** What LetKeptSmallRoadsGo does; the editor module sets it. */
	static TFunction<void(ADreamCityActor&)> LetGoRoadsHandler;
#endif

#if WITH_EDITORONLY_DATA
	/** The landscape WriteToLandscape writes the city into. */
	UPROPERTY(EditAnywhere, Category = "Dream City|Landscape", meta = (AllowedClasses = "/Script/Landscape.Landscape"))
	TObjectPtr<AActor> Landscape;

	UPROPERTY(EditAnywhere, Category = "Dream City|Landscape")
	FDreamCityLandscapeWrite LandscapeWrite;
#endif

	virtual void PostRegisterAllComponents() override;

#if WITH_EDITOR
	virtual void PreEditChange(FProperty* PropertyAboutToChange) override;
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
	virtual void PreEditUndo() override;
	virtual void PostEditUndo() override;
	virtual void PostEditUndo(TSharedPtr<ITransactionObjectAnnotation> TransactionAnnotation) override;
#endif

	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void BeginDestroy() override;

	/**
	 * Draws again what of the city changed since it was last drawn: in each square of the preview its surfaces where
	 * they differ, and of its pieces only those no longer there and those new -- so a city compiled again while a spline
	 * is dragged redraws what moved, not the whole city. Another asset than the one drawn last is drawn whole.
	 *
	 * Pieces are drawn without collision at first: making a piece's body in the physics scene costs twenty times drawing
	 * it. Once the city has stopped changing for a moment, the pieces get theirs a few thousand a frame
	 * (SettleCollision); in a game they get it at once.
	 */
	void Redraw();

	/** What the last draw did. */
	const FDreamCityPreviewDraw& GetLastDraw() const
	{
		return LastDraw;
	}

	/** The preview's squares as drawn. */
	const TMap<FIntPoint, FDreamCityPreviewCell>& GetPreviewCells() const
	{
		return PreviewCells;
	}

	/** Every mesh the preview draws with: each square's surfaces and its instanced pieces. */
	TArray<UActorComponent*> GetDrawingComponents() const;

	/** Gives collision to the instanced meshes drawn without it, until about Budget pieces have theirs; how many
	 *  pieces it gave it. */
	int32 SettleCollision(int32 Budget);

	/** Whether every piece drawn has its collision. */
	bool HasCollision() const
	{
		return Unsettled.IsEmpty();
	}

private:
	UPROPERTY(Transient, NonTransactional)
	TMap<FIntPoint, FDreamCityPreviewCell> PreviewCells;

	/** The materials the preview draws its surfaces and boxes with, by kind and path, made once. */
	UPROPERTY(Transient, NonTransactional)
	TMap<FString, TObjectPtr<UMaterialInterface>> PreviewMaterials;

	/** What was drawn last: the asset and its revision. */
	UPROPERTY(Transient)
	TObjectPtr<UDreamCityData> Drawn;

	int32 DrawnRevision = INDEX_NONE;
	double DrawnCellSize = 0;
	FDreamCityPreviewDraw LastDraw;

	/** The instanced meshes drawn or changed without collision, and when the city was last drawn; what gives them their
	 *  collision a little at a time. */
	TArray<TWeakObjectPtr<UInstancedStaticMeshComponent>> Unsettled;
	double LastDrawn = 0;
	FTSTicker::FDelegateHandle Settling;
	void ScheduleSettling();

#if WITH_EDITOR
	/** The overrides the city had before an undo or a redo put its properties back. */
	FObjectKey OverridesBeforeUndo;

	/** After an undo or a redo: a city whose overrides were put back is made again. */
	void OverridesUndone();
#endif

	void Clear();
	/** A square's surfaces drawn again, where what they draw (Fingerprint, DreamCity::SurfacesContentFingerprint) changed. */
	void DrawSurfaces(const FDreamCityCell& Cell, uint64 Fingerprint, FDreamCityPreviewCell& Out);
	void DrawPieces(const FDreamCityInstanceGroup& Group, FDreamCityPreviewPieces& Out, bool bMoves);

	/** Each square of the preview told drawn (DreamCity::Drawn), in a game; or gone. */
	void TellDrawn() const;
	void TellGone(const FIntPoint& Square) const;
	UMaterialInterface* PreviewMaterial(uint8 Kind, const FString& Material);
};
