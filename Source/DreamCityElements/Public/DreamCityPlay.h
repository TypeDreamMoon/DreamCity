// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityCity.h"
#include "DreamCityId.h"

struct FDreamCityDressedStreet;
struct FDreamCityKitSlot;
struct FDreamCityLayout;

// The city's rules of play (City.md, Rules of play), each where it acts: Open as the lots are laid out, before anything grows on
// them; Cover as the dressing is gathered, before it is settled, so the rest gives way to what it lays; Lower once it is
// settled. What hands change of a lot or a piece is applied after all of them.

/** What a rule of play did. */
struct DREAMCITYELEMENTS_API FDreamCityPlayReport
{
	/** Open: the lots it kept open, and those hands keep as they changed them. */
	int32 Opened = 0;
	int32 Held = 0;

	/** Cover: the stretches of a side that had a piece of cover, those it laid one in, and of those how many were kept once the
	 *  dressing was settled; the stretches its slot could not be laid in. */
	int32 Covered = 0;
	int32 Laid = 0;
	int32 Kept = 0;
	int32 Unlaid = 0;

	/** Lower: the pieces it took away. */
	int32 Lowered = 0;

	FString Summary(const FDreamCityPlayRule& Rule) const;
};

namespace DreamCity::Play
{
	/** The lots each Open rule keeps open -- a lot whose footprint lies wholly in its Area, and no hand changed -- left with no
	 *  grammar, no use and no height: nothing grows on them, so no door opens from them and nothing is for them. */
	DREAMCITYELEMENTS_API void OpenLots(FDreamCityLayout& Layout, TConstArrayView<FDreamCityPlayRule> Rules, const TSet<FDreamCityId>& HeldByHand,
		TArray<FDreamCityPlayReport>& Reports);

	/**
	 * For each Cover rule, along each side of each piece of its road a profile dressed: the stretches Every long from where the
	 * road starts, and in each that holds no piece tagged its Cover -- by its slot or its rule -- the slot Lay of the road's kit
	 * laid in the stretch's middle, Offset onto the sidewalk from the kerb, facing the road. What it lays is a piece of dressing
	 * of its own (EDreamCityDressingSource::Rule), each piece its identity H(the road, "rule/<name>/<side>/<stretch>"), settled
	 * as an anchor: the rest gives way to it, and it slides no farther than a third of its stretch.
	 */
	DREAMCITYELEMENTS_API void LayCover(TArray<FDreamCityDressedStreet>& Streets, const FDreamCityLayout& Layout, TConstArrayView<FDreamCityPlayRule> Rules,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf, TArray<FDreamCityPlayReport>& Reports);

	/** Once the dressing is settled: how much of what each Cover rule laid was kept. */
	DREAMCITYELEMENTS_API void CountCover(TConstArrayView<FDreamCityDressedStreet> Streets, TConstArrayView<FDreamCityPlayRule> Rules, TArray<FDreamCityPlayReport>& Reports);

	/** Each piece of the settled dressing in a Lower rule's Area -- of its tags, where it names any -- whose top stands higher
	 *  over its ground than the rule's Height, taken away with what was said of it for settling. */
	DREAMCITYELEMENTS_API void Lower(TArray<FDreamCityDressedStreet>& Streets, TConstArrayView<FDreamCityPlayRule> Rules,
		TFunctionRef<const FDreamCityKitSlot*(FName Profile, FName Slot)> SlotOf, TArray<FDreamCityPlayReport>& Reports);
}
