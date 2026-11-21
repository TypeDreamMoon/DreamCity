// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimSequence;
class USkeleton;

/**
 * Poses of the host's mannequins at a point someone uses, made by code: the host has no animation of anyone sitting, leaning
 * or lying, and keeps no content of its own. One frame each, its root at the point's reference as the city's poses are
 * (Interaction.md): sat on a seat, thighs level and shins down; leant back against a rail; lying on the back, the head the
 * way the point faces. Placeholders, to see that what sits sits where it should -- not to look like anyone sitting.
 */
namespace DreamCityTestPoses
{
	/** The skeleton the host's mannequins share. */
	inline const TCHAR* const SkeletonPath = TEXT("/Game/Characters/Mannequins/Meshes/SK_Mannequin.SK_Mannequin");

	/** Each bone of Skeleton's where a pose for a kind of point -- seat, lean or lie -- has it, as its parent has it; false for
	 *  another kind. */
	bool PoseOf(const USkeleton& Skeleton, FName Kind, TArray<FTransform>& OutLocal);

	/** That pose made a one-frame sequence in Outer; null for another kind, or outside the editor, which alone makes
	 *  animations. */
	UAnimSequence* Make(USkeleton& Skeleton, FName Kind, UObject* Outer);
}
