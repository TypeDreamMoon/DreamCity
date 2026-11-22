// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCitySpotUser.h"
#include "DreamCityOccupancy.generated.h"

/** How a point stands: nobody's; reserved for someone on their way to it; in use; taken with another point of its piece that
 *  takes it too -- a bench's seats as someone lies on it; or off, its piece or its component off for a reason of its own. */
UENUM(BlueprintType)
enum class EDreamCitySpotState : uint8
{
	Free,
	Reserved,
	Used,
	Blocked,
	Off,
};

/** The clock a reservation runs out by: the city's, which a crowd walks by and stands with it; or the world's, which a player
 *  walks by whatever the city's does. */
enum class EDreamCitySpotClock : uint8
{
	City,
	World,
};

/** Why someone no longer holds a point: they let it go, someone before them took what they only reserved, it went off -- its
 *  piece knocked over, its component gone -- or their reservation ran out. */
UENUM(BlueprintType)
enum class EDreamCitySpotLoss : uint8
{
	Released,
	Bumped,
	Lost,
	Expired,
};

/** Someone who held a point and does no more, and why. */
struct FDreamCitySpotLost
{
	FDreamCitySpotRef Spot;
	FDreamCitySpotUser User;
	EDreamCitySpotLoss Why = EDreamCitySpotLoss::Lost;

	/** It was in use, not only reserved. */
	bool bUsed = false;
};

/** Who holds a point, how, since when, until when, and what else of its piece it takes with it. */
struct FDreamCityOccupant
{
	FDreamCitySpotUser User;

	/** Reserved or Used. */
	EDreamCitySpotState State = EDreamCitySpotState::Reserved;

	/** When they took it and, reserved, when that runs out, on Clock's time. */
	double Since = 0.0;
	double Until = 0.0;
	EDreamCitySpotClock Clock = EDreamCitySpotClock::City;

	/** The other points of its piece it takes too (FDreamCityKitPoint::Blocks). */
	TArray<FDreamCitySpotRef, TInlineAllocator<4>> Blocking;

	/** The change it was last written at (FDreamCityOccupancy::GetChange). */
	uint64 Change = 0;
};

/**
 * Who holds which points: those someone holds and none more, so that nobody has what is everyone's. Reserved first -- on their
 * way, for a while -- then in use, until let go. One before another (FDreamCitySpotUser::Priority) takes a point the other only
 * reserved, never one in use. A point that takes others of its piece with it -- a bench lain on takes its seats -- is taken only
 * where none of those is someone else's, and holds them while it is held; a point that is is taken by nobody else. A piece
 * gone off, for any of its reasons, puts out whoever is at its points. Each change counts on, and each point held, or let go,
 * says the change it was at: what changed since a change is there to be sent on. Plain numbers and nothing of a world's, so
 * that it runs alike in a test; game thread.
 */
class DREAMCITYINTERACTION_API FDreamCityOccupancy
{
public:
	/** Whether User may take Spot, with Blocks, the points of its piece it takes too: it and each of those free or theirs, or
	 *  held by another only reserved and of a lower priority; and its piece not off. */
	bool CanTake(const FDreamCitySpotRef& Spot, TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User) const;

	/**
	 * Reserves Spot for User from Now until Until, on Clock's time, as CanTake lets them: whoever reserved what they take
	 * before them told in OutLost (Bumped). What User held already of Spot is held so again -- reserved anew, or still in use.
	 * False, and nothing changed, where they may not.
	 */
	bool Reserve(const FDreamCitySpotRef& Spot, TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User, double Now, double Until,
		EDreamCitySpotClock Clock, TArray<FDreamCitySpotLost>& OutLost);

	/** Spot in use by User: what they reserved, or taken now as Reserve would. False, and nothing changed, where they may not. */
	bool Occupy(const FDreamCitySpotRef& Spot, TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User, double Now,
		EDreamCitySpotClock Clock, TArray<FDreamCitySpotLost>& OutLost);

	/** Puts off when what User reserved of Spot runs out; false where it is not theirs, or in use. */
	bool Renew(const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User, double Until);

	/** Lets go what User holds of Spot; false where it is not theirs. */
	bool Release(const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User);

	/** Lets go all that those Which takes hold: someone gone, a crowd made again. How many let go. */
	int32 ReleaseWhere(TFunctionRef<bool(const FDreamCitySpotUser&)> Which);

	/** Lets go each point Which takes, held as it is. How many let go. */
	int32 ReleaseIf(TFunctionRef<bool(const FDreamCitySpotRef&, const FDreamCityOccupant&)> Which);

	/** Lets go the reservations run out by now -- CityNow and WorldNow, on their clocks -- told in OutLost (Expired). */
	void Expire(double CityNow, double WorldNow, TArray<FDreamCitySpotLost>& OutLost);

	/**
	 * Puts a piece off for Reason -- a bit of its own -- or on again for it: Source and Item its points'. Off for any reason,
	 * its points are nobody's to take, and whoever held one of them is put out, told in OutLost (Lost).
	 */
	void SetOff(int32 Source, int32 Item, uint32 Reason, bool bOff, TArray<FDreamCitySpotLost>& OutLost);

	/** As SetOff, of many of a source's pieces at once: those put out told in the order of their points. */
	void SetOff(int32 Source, TConstArrayView<int32> Items, uint32 Reason, bool bOff, TArray<FDreamCitySpotLost>& OutLost);

	/** The reasons a piece is off for; 0 for on. */
	uint32 OffReasons(int32 Source, int32 Item) const;

	/** How many pieces are off. */
	int32 NumOff() const
	{
		return Off.Num();
	}

	/** What all of Source's points are, gone -- a city baked again, a component gone: whoever held one put out, told in OutLost
	 *  (Lost); its pieces on again. */
	void RemoveSource(int32 Source, TArray<FDreamCitySpotLost>& OutLost);

	/** How Spot stands now; and who holds it, null for nobody. */
	EDreamCitySpotState StateOf(const FDreamCitySpotRef& Spot) const;
	const FDreamCityOccupant* Find(const FDreamCitySpotRef& Spot) const;

	/** The points User holds, in their order. */
	TArray<FDreamCitySpotRef> HeldBy(const FDreamCitySpotUser& User) const;

	/** Each point held and who holds it, in no order. */
	void ForEach(TFunctionRef<void(const FDreamCitySpotRef&, const FDreamCityOccupant&)> Visit) const;

	/** How many points are held, not counting those only blocked. */
	int32 Num() const
	{
		return Held.Num();
	}

	/** The changes there have been: every take, use, renewal and letting go counts one. */
	uint64 GetChange() const
	{
		return Change;
	}

	/** The points held or let go since change After, in their order: what to send of them. */
	TArray<FDreamCitySpotRef> ChangedSince(uint64 After) const;

	/** Lets go of everything, the counts as they are. */
	void Reset();

private:
	/** Who stands in the way of User taking Spot: its holder, and those who take it with a point of theirs. */
	bool IsFreeFor(const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User, TArray<FDreamCitySpotRef>* OutBumped) const;
	bool Take(const FDreamCitySpotRef& Spot, TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User, double Now, double Until,
		EDreamCitySpotClock Clock, bool bUse, TArray<FDreamCitySpotLost>& OutLost);
	void Drop(const FDreamCitySpotRef& Spot);
	void PutOut(const FDreamCitySpotRef& Spot, EDreamCitySpotLoss Why, TArray<FDreamCitySpotLost>& OutLost);

	TMap<FDreamCitySpotRef, FDreamCityOccupant> Held;

	/** The points taken with another, by whose: each a point held whose Blocking it is in. */
	TMap<FDreamCitySpotRef, TArray<FDreamCitySpotRef, TInlineAllocator<2>>> BlockedBy;

	/** The pieces off, by source and item, and for what. */
	TMap<TPair<int32, int32>, uint32> Off;

	/** The points let go, and the change each was let go at; until held again. */
	TMap<FDreamCitySpotRef, uint64> Freed;

	uint64 Change = 0;
};
