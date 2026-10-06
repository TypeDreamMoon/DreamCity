// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

// Drawings for people: a few layers of polygons, lines and points written as an SVG file, north up, so a result
// can be looked at rather than only measured. Nothing compares against these files.

namespace DreamCityTests
{
	struct FSvgLayer
	{
		FString Fill = TEXT("none");
		FString Stroke = TEXT("#333333");
		double StrokeWidth = 1.0; // in drawing pixels, whatever the scale
		double Opacity = 1.0;
		TArray<TArray<FVector2D>> Polygons;
		TArray<TArray<FVector2D>> Lines;
		TArray<FVector2D> Points;
	};

	/** Writes the layers, bottom first, fitted into Size pixels with Margin centimetres around the drawing. */
	bool WriteSvg(const FString& Path, const TArray<FSvgLayer>& Layers, double Size = 800.0, double Margin = 300.0);

	/** Saved/DreamCity/Drawings/<Name>.svg in the project. */
	FString DrawingPath(const FString& Name);
}
