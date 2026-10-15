// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class ADreamCityActor;
class UDreamCityOverrides;
class UWorld;

// What follows a change to what hands keep -- an override edited, adopted, undone or redone -- is made at most once per
// city per frame. A change only marks the cities it touches; the end of the frame makes each city marked again once,
// however many changes marked it. Nothing is compiled in the callback of an edit or an undo.

#if WITH_EDITOR
namespace DreamCity::Reevaluation
{
	/** What making a city again is -- the editor module compiles it, and bakes it into cells again where it was --
	 *  replacing the one before, which is returned. */
	DREAMCITYELEMENTS_API TFunction<void(ADreamCityActor&)> SetHandler(TFunction<void(ADreamCityActor&)> Handler);

	/** Marks each city of an editor world that keeps its overrides in Overrides and is made again when they change. */
	DREAMCITYELEMENTS_API void MarkDirty(const UDreamCityOverrides& Overrides);

	DREAMCITYELEMENTS_API void MarkDirty(ADreamCityActor& City);

	/**
	 * Marks each city of World, an editor world, that read an actor at one of ActorPaths ("Folder/Label": where it is
	 * now, and where it was if it moved) and is made again when its level changes. A change still being dragged marks
	 * only the cities drawn as previews: one baked into cells waits for the drag's end. Returns how many it marked.
	 */
	DREAMCITYELEMENTS_API int32 MarkReaders(const UWorld& World, TConstArrayView<FString> ActorPaths, bool bInteractive);

	/**
	 * Marks each city of World, an editor world, that a zone belonging to City can reach -- every city when City is none,
	 * since a zone with no city named belongs to all -- and is made again when its level changes. A zone is read by no
	 * path: any city that has been compiled may hold one, so a zone drawn, moved, reshaped, ruled differently or deleted
	 * marks them all, not only those that read it before. A change still being dragged marks only the cities drawn as
	 * previews. Returns how many it marked.
	 */
	DREAMCITYELEMENTS_API int32 MarkZoneReaders(const UWorld& World, FName City, bool bInteractive);

	/** The cities marked and not yet made again. */
	DREAMCITYELEMENTS_API int32 NumDirty();

	/** Makes each city marked again, once, and forgets them: what the end of every frame does. A city marked while it
	 *  is made waits for the next. Returns how many were made. */
	DREAMCITYELEMENTS_API int32 Flush();
}
#endif
