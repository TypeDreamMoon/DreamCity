// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityId.h"

class ADreamCityCellActor;
class UDreamCityOverrides;
class UWorld;

enum class EDreamCityHandEdit : uint8
{
	/** A piece is not where the bake put it. */
	Moved,
	/** A piece the bake put there is gone. */
	Removed,
	/** A piece is there the bake did not put: it has no identity, so it can be kept only by letting its lot go. */
	Added,
	/** A piece's instanced mesh draws another mesh. */
	MeshChanged,
};

/** A change made by hand to a baked cell, found by comparing it with what the bake left there. */
struct FDreamCityHandEdit
{
	TWeakObjectPtr<ADreamCityCellActor> Cell;

	/** Which of the cell's instanced meshes, and which of its baked pieces; INDEX_NONE for a piece that was added. */
	int32 Pieces = INDEX_NONE;
	int32 Piece = INDEX_NONE;
	/** Current component index; distinguishes added pieces even when their transforms are identical. */
	int32 NowIndex = INDEX_NONE;

	EDreamCityHandEdit Kind = EDreamCityHandEdit::Moved;

	/** The piece's identity and its lot; invalid for one that was added. */
	FDreamCityId Instance;
	FDreamCityId Lot;

	/** World space: where the bake put it, and where it is now. */
	FTransform Baked = FTransform::Identity;
	FTransform Now = FTransform::Identity;

	/** For a changed mesh, the mesh it draws now. */
	FString Mesh;
};

namespace DreamCity::HandEdits
{
	/**
	 * Every hand edit in the cells of the city whose asset is at CityPath. A cell's pieces are matched in order: the
	 * same count, piece by piece; fewer, the ones still where they were baked are kept and the rest removed; more, the
	 * extra ones added. Positions within Tolerance (cm) of the bake are where it put them.
	 */
	DREAMCITYELEMENTS_API TArray<FDreamCityHandEdit> Find(UWorld& World, const FString& CityPath, double Tolerance = 0.1);

	/**
	 * Keeps edits as overrides, so the next compile makes them again: a moved piece gets the offset that takes where
	 * the city grows it to where it is now, a removed one is hidden, one whose mesh changed gets that mesh. Added pieces
	 * cannot be kept this way: they stay edits, to revert or to let their lot go. Only selected edits update the baked
	 * baseline; unselected edits remain pending. Returns how many were kept.
	 */
	DREAMCITYELEMENTS_API int32 Adopt(TConstArrayView<FDreamCityHandEdit> Edits, UDreamCityOverrides& Overrides);

	/** Puts only the selected edits back as the bake left them, preserving other edits in the same cells. */
	DREAMCITYELEMENTS_API void Revert(TConstArrayView<FDreamCityHandEdit> Edits);

	/** Adopts the edits, and lets the lots they are on go: the next compile grows each into a lot actor of its own. */
	DREAMCITYELEMENTS_API void LetGo(TConstArrayView<FDreamCityHandEdit> Edits, UDreamCityOverrides& Overrides);
}
