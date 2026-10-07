// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityFit.h"
#include "DreamCityKit.h"
#include "DreamCityKitFit.h"
#include "Widgets/SCompoundWidget.h"

class SHorizontalBox;

/**
 * The kit editor's fit preview: a fit string over the chosen kit's slots and a width in, the row of pieces the grammar's
 * own fitter makes of them out, drawn to scale with their sizes and scales, and placed in a face of a height as the
 * grammar's terminals place them, for the 3D view to show.
 */
class SDreamCityKitFitPreview : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDreamCityKitFitPreview) {}
		/** The string, the width or another input was changed by hand. */
		SLATE_EVENT(FSimpleDelegate, OnEdited)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** The kit to fit from now on, as it compiles; null when its file does not compile into it. */
	void SetKit(const FDreamCityKit* InKit);

	/** The row fitted, and its pieces placed; null when nothing was fitted. */
	const FDreamCityKitFit* GetFit() const;
	const FDreamCityKitRow& GetRow() const;

	/** What the preview says of the fit, or why there is none. */
	FText GetStatus() const;

private:
	TOptional<FDreamCityKit> Kit;
	FSimpleDelegate OnEdited;

	FString Fit;
	double Width = 300.0;
	EDreamCityFitMode Mode = EDreamCityFitMode::Center;
	/** The symbols that absorb what is left, separated by commas or spaces. */
	FString Scalable;
	int32 Seed = 0;
	/** The face the pieces are placed in: its height, 0 for the tallest piece's, and how each piece fills its cell. */
	double Height = 0.0;
	EDreamCityMeshFit MeshFit = EDreamCityMeshFit::Stretch;

	FDreamCityKitFit Fitted;
	FDreamCityKitRow Row;

	FText Status;
	bool bStatusIsError = false;
	FText Pieces;
	TSharedPtr<SHorizontalBox> Bar;

	/** Fits again, and redraws. */
	void Update();

	/** An input changed by hand: fits again and says so. */
	void Edited();
};
