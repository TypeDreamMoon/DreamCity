// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityFit.h"
#include "DreamCityKit.h"
#include "Widgets/SCompoundWidget.h"

class SHorizontalBox;

/**
 * The kit editor's fit preview: a fit string over the chosen kit's slots and a width in, the row of pieces the grammar's
 * own fitter makes of them out, drawn to scale with their sizes and scales.
 */
class SDreamCityKitFitPreview : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDreamCityKitFitPreview) {}
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** The kit to fit from now on, as it compiles; null when its file does not compile into it. */
	void SetKit(const FDreamCityKit* InKit);

private:
	TOptional<FDreamCityKit> Kit;

	FString Fit;
	double Width = 300.0;
	EDreamCityFitMode Mode = EDreamCityFitMode::Center;
	/** The symbols that absorb what is left, separated by commas or spaces. */
	FString Scalable;
	int32 Seed = 0;

	FText Status;
	bool bStatusIsError = false;
	FText Pieces;
	TSharedPtr<SHorizontalBox> Bar;

	/** Fits again, and redraws. */
	void Update();
};
