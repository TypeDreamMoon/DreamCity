// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"
#include "EdMode.h"
#include "Roads/DreamCityRoadsEditing.h"

class ADreamCityActor;
class HHitProxy;

/**
 * Moves a city's roads by hand, writing what moved into its .dct (Docs/Overrides.md, Roads moved in the text): the city's
 * roads near the view are drawn over it, its junctions handles. Drag a junction to move it; click a road to pick it, then drag
 * one of its points, or a + between two, to bend it there -- a road the text draws, to move or add a point of its line; Delete
 * takes the point picked out, or the road a fill laid that is picked; Draw a Lane in the panel lays a small road point by point,
 * Enter to end it. Each is one step to undo, and the city is made again. Nothing is kept in the level.
 */
class FDreamCityRoadsMode final : public FEdMode
{
public:
	static const FEditorModeID Id;

	/** What a handle is. */
	enum class EHandle : uint8
	{
		None,
		/** A road: picks it. */
		Road,
		/** A junction of the network: Node. */
		Junction,
		/** A bend of the picked road's edit: Point. */
		Bend,
		/** Between two of the picked road's points, to bend it there. */
		BendAdd,
		/** A point of the picked road's line in the text: Point. */
		LinePoint,
		/** Between two points of its line, to add one before Point. */
		LineAdd,
	};

	struct FHandle
	{
		EHandle Kind = EHandle::None;
		FDreamCityId Road;
		int32 Node = INDEX_NONE;
		int32 Point = INDEX_NONE;
		FVector At = FVector::ZeroVector;
	};

	/** The class a lane drawn is of, for the panel to set. */
	FName LaneClass;

	/** Whether clicks lay a lane, point by point. */
	bool bDrawingLane = false;

	virtual void Enter() override;
	virtual void Exit() override;
	virtual bool UsesToolkits() const override
	{
		return true;
	}

	virtual bool InputKey(FEditorViewportClient* ViewportClient, FViewport* Viewport, FKey Key, EInputEvent Event) override;
	virtual bool MouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, int32 X, int32 Y) override;
	virtual bool CapturedMouseMove(FEditorViewportClient* ViewportClient, FViewport* Viewport, int32 X, int32 Y) override;
	virtual bool LostFocus(FEditorViewportClient* ViewportClient, FViewport* Viewport) override;

	/** A city made by a DreamCity that kept no record of the roads its fills laid (DreamCityEditor::Roads::HoldsNoFills) is made
	 *  again, once, saying so: until it is, none of those can be bent or taken out. And the viewport's map of what lies under
	 *  the cursor is drawn again whenever its handles are drawn from something else (DreamCityEditor::Roads::FHitProxies). */
	virtual void Tick(FEditorViewportClient* ViewportClient, float DeltaTime) override;
	virtual bool DisallowMouseDeltaTracking() const override
	{
		return bDragging;
	}
	virtual bool StartTracking(FEditorViewportClient* ViewportClient, FViewport* Viewport) override
	{
		return bDragging;
	}
	virtual bool EndTracking(FEditorViewportClient* ViewportClient, FViewport* Viewport) override
	{
		return bDragging;
	}
	virtual bool IsCompatibleWith(FEditorModeID OtherModeId) const override
	{
		return true;
	}
	/** A click that finds no handle picks nothing the city made -- a cell's buildings and streets, a lot's -- which a drag
	 *  of the gizmo would then carry off: what a click finds under a road is those. */
	virtual bool IsSelectionAllowed(AActor* InActor, bool bInSelection) const override;

	/** What a handle is drawn with for picking: a road's ranks under every point's -- a junction's, a bend's, a point's, a + --
	 *  so a click that finds one of those near the cursor takes it, whatever road runs over it. */
	static HHitProxy* NewHitProxy(const FHandle& Handle);

	/** The handle a click found, or null where it found none of the mode's. */
	static const FHandle* HandleOf(const HHitProxy* Hit);

	/** What the roads a fill laid are drawn in: dark where the view is lit, over a pale street; pale where it is unlit -- in
	 *  the Unlit view mode, or wireframe -- over a dark one. */
	static FLinearColor FillRoadColour(bool bLit);
	virtual void Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI) override;

	/** The city it moves the roads of: the one chosen, else the one selected, else the first in the level. */
	ADreamCityActor* Target() const;
	void SetTarget(ADreamCityActor* Actor);

	/** What it reads of the city now: read again when the city is made again or its text is written. */
	const DreamCityEditor::Roads::FIndex& Index() const;

	/** What the last step did, or why it did not. */
	FString Status;

	/** The road picked, a road a fill laid or one the text draws; none for none. */
	FDreamCityId Picked;

	/** Takes out what Delete takes: the point picked, else the road picked. */
	void DeletePicked();

	/** Ends the lane being drawn, writing it into the city's edits; or gives it up. */
	void FinishLane();
	void CancelLane();

	/** For the panel: takes an edit out of the city's edits -- a junction's or a road's, or a street added by name. */
	void RemoveEdit(const FDreamCityId& Of);
	void RemoveStreet(const FString& Name);

	/** Takes out every edit the city's last compile said meets nothing (DCT5210). */
	void RemoveUnmet();

	/** What the city's last compile said of an edit: DCT5210, DCT5211, DCT5212 or nothing, and its words. */
	FString StateOf(const FDreamCityId& Of, FString* OutMessage = nullptr) const;

private:
	TWeakObjectPtr<ADreamCityActor> Chosen;
	mutable DreamCityEditor::Roads::FIndex Cached;
	mutable TWeakObjectPtr<const ADreamCityActor> CachedFor;

	/** The asset last made again for keeping no record of what its fills laid: made again once, not every frame it still keeps none. */
	TWeakObjectPtr<const UDreamCityData> AskedToMake;

	/** The handle the button went down on, and where it is dragged to. */
	FHandle Held;
	bool bDragging = false;
	bool bMoved = false;
	FVector2D DragTo = FVector2D::ZeroVector;
	FIntPoint PressedAt = FIntPoint::ZeroValue;

	/** The point picked, for Delete. */
	FHandle PickedPoint;

	/** What each viewport's handles were drawn from, to draw its map of what lies under the cursor again when they change. */
	DreamCityEditor::Roads::FHitProxies HitProxies;

	/** The lane drawn so far, and where the cursor is. */
	TArray<FVector> Lane;
	FVector Cursor = FVector::ZeroVector;
	bool bCursor = false;

	/** Where the cursor's ray meets the level plane at Height, in plan. */
	bool Aim(FEditorViewportClient* ViewportClient, FViewport* Viewport, int32 X, int32 Y, double Height, FVector2D& OutPlan) const;

	/** Where the cursor points at in the level: what it hits, else the city's plane. */
	bool AimAtGround(FEditorViewportClient* ViewportClient, FViewport* Viewport, int32 X, int32 Y, FVector& OutPoint) const;

	/** The drag let go of: what it moved written into the city's text. */
	void Commit();

	/** Writes the text, one step named What; reads the city again. False, with Status saying why, where it could not. */
	bool WriteText(const FString& NewText, const FText& What);

	/** Writes an edit's result, or says why there is none. */
	bool WriteEdit(const FDreamCityDctEdit& Edit, const FText& What);

	/** City's file written outside since the city was made from it, Why: said, and the city made again from it and read
	 *  again before anything is written. */
	void MakeAgain(ADreamCityActor& City, const FString& Why);
};
