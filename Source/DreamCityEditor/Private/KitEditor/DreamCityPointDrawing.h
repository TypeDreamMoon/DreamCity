// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FPrimitiveDrawInterface;

namespace DreamCity::KitEditor
{
	/** How a point someone uses is shown, in the kit editor's view and on a point component in a level: its room and its way
	 *  across, and the sides it is come to from. */
	inline const FLinearColor PointColor(0.56f, 0.62f, 0.64f);
	inline const FLinearColor EnterColor(0.48f, 0.52f, 0.46f);

	/**
	 * A point as the kit editor shows it: its room, flat -- across its width a hand deep, or a body's length lying -- about
	 * Where, Ahead the way someone there faces and Up up; an arrow the way they face; and a dashed line out of each side it is
	 * come to from.
	 */
	void DrawPoint(FPrimitiveDrawInterface* PDI, FName Kind, const FVector& Where, const FVector& Ahead, const FVector& Up, TConstArrayView<FVector> Enter,
		double Width, double Length, const FLinearColor& Color = PointColor, const FLinearColor& Ways = EnterColor);
}
