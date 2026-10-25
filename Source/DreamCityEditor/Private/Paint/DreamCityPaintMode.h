// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "EdMode.h"

class ADreamCityPaintActor;

/**
 * Paints a Dream City Paint actor in the level: the left mouse button lays the chosen layer under the brush, Shift rubs
 * it out, each stroke one undoable edit; the paint is drawn over the level while the mode is on. A city that reads the
 * paint follows every stroke as it is made, as it follows a spline being dragged.
 */
class FDreamCityPaintMode final : public FEdMode
{
public:
	static const FEditorModeID Id;

	/** What the brush is, for the mode's panel to set. */
	double Radius = 1500.0;
	double Strength = 0.35;
	double Hardness = 0.5;
	int32 Layer = 0;

	/** What a layer of a field is painted to: an Amount layer's amount, 0 to 1; a Kind layer's kind, by its number. */
	double Value = 1.0;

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
	virtual bool DisallowMouseDeltaTracking() const override
	{
		return bPainting;
	}
	virtual bool StartTracking(FEditorViewportClient* ViewportClient, FViewport* Viewport) override
	{
		return bPainting;
	}
	virtual bool EndTracking(FEditorViewportClient* ViewportClient, FViewport* Viewport) override
	{
		return bPainting;
	}
	virtual bool IsCompatibleWith(FEditorModeID OtherModeId) const override
	{
		return true;
	}
	virtual void Render(const FSceneView* View, FViewport* Viewport, FPrimitiveDrawInterface* PDI) override;

	/** The paint the brush lays: the one chosen in the level, else the first there; null when the level has none. */
	ADreamCityPaintActor* Target() const;

	/** Makes Actor the paint the brush lays. */
	void SetTarget(ADreamCityPaintActor* Actor);

	/** A new Dream City Paint at the level's origin, with a first layer, as the target. */
	ADreamCityPaintActor* AddPaint();

private:
	TWeakObjectPtr<ADreamCityPaintActor> Chosen;
	FVector Brush = FVector::ZeroVector;
	bool bBrush = false;
	bool bPainting = false;
	bool bRubbing = false;

	/** Where the last dab fell in this stroke: the next waits until the brush has moved a quarter of its radius. */
	FVector LastDab = FVector::ZeroVector;

	/** Where the cursor is: on what it points at in the level, else where it meets the paint's plane. */
	void Aim(FEditorViewportClient* ViewportClient, FViewport* Viewport, int32 X, int32 Y);
	void Dab(bool bFirst);
	void EndStroke();
};
