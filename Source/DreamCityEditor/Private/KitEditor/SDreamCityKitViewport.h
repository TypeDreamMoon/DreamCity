// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityKit.h"
#include "DreamCityKitFit.h"
#include "SEditorViewport.h"

class FAdvancedPreviewScene;
class FDreamCityKitViewportClient;

/**
 * The kit editor's 3D view: one slot as the kit places it, or a fitted row of the kit's pieces, in a scope that is a
 * building's front face -- X along it, Y up and Z out of it, towards the viewer -- with the boxes, the pivots and the
 * scope's axes drawn over the meshes. What it shows is placed through the grammar's own placing, so a piece stands
 * here as it stands in a city. Orbit, pan and zoom as in any asset viewer; F frames what is shown.
 */
class SDreamCityKitViewport : public SEditorViewport
{
public:
	SLATE_BEGIN_ARGS(SDreamCityKitViewport) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** One slot of the kit at its own size, its box at the scope's origin; the camera frames it when it is new. */
	void ShowSlot(const FDreamCityKit& Kit, FName Slot);

	/** A fitted row, each piece in its cell as PlaceKitRow put it. */
	void ShowRow(const FDreamCityKit& Kit, const FDreamCityKitFit& Fit, const FDreamCityKitRow& Row);

	/** Nothing, and why. */
	void ShowNothing(const FText& Why);

protected:
	virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override;
	virtual void PopulateViewportOverlays(TSharedRef<SOverlay> Overlay) override;
	virtual void OnFocusViewportToSelection() override;

private:
	TSharedPtr<FAdvancedPreviewScene> PreviewScene;
	TSharedPtr<FDreamCityKitViewportClient> ViewportClient;
};
