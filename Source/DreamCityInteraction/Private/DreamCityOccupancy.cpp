// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityOccupancy.h"

namespace DreamCityOccupancyPrivate
{
	/** Whether Holder stands in User's way at a point Holder has, or Holder may be put off it: true for in the way. */
	bool Withstands(const FDreamCityOccupant& Holder, const FDreamCitySpotUser& User)
	{
		return Holder.State == EDreamCitySpotState::Used || Holder.User.Priority() >= User.Priority();
	}
}

bool FDreamCityOccupancy::IsFreeFor(const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User, TArray<FDreamCitySpotRef>* OutBumped) const
{
	using namespace DreamCityOccupancyPrivate;
	if (const uint32* Reasons = Off.Find(TPair<int32, int32>(Spot.Source, Spot.Item)); Reasons && *Reasons != 0)
	{
		return false;
	}
	const auto Weigh = [&](const FDreamCitySpotRef& At) -> bool
	{
		const FDreamCityOccupant* Holder = Held.Find(At);
		if (!Holder || Holder->User == User)
		{
			return true;
		}
		if (Withstands(*Holder, User))
		{
			return false;
		}
		if (OutBumped)
		{
			OutBumped->AddUnique(At);
		}
		return true;
	};
	if (!Weigh(Spot))
	{
		return false;
	}
	if (const TArray<FDreamCitySpotRef, TInlineAllocator<2>>* Blockers = BlockedBy.Find(Spot))
	{
		for (const FDreamCitySpotRef& Blocker : *Blockers)
		{
			if (!Weigh(Blocker))
			{
				return false;
			}
		}
	}
	return true;
}

bool FDreamCityOccupancy::CanTake(const FDreamCitySpotRef& Spot, const TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User) const
{
	if (!Spot.IsValid() || !User.IsValid() || !IsFreeFor(Spot, User, nullptr))
	{
		return false;
	}
	for (const FDreamCitySpotRef& Block : Blocks)
	{
		if (!IsFreeFor(Block, User, nullptr))
		{
			return false;
		}
	}
	return true;
}

bool FDreamCityOccupancy::Take(const FDreamCitySpotRef& Spot, const TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User, const double Now,
	const double Until, const EDreamCitySpotClock Clock, const bool bUse, TArray<FDreamCitySpotLost>& OutLost)
{
	if (!Spot.IsValid() || !User.IsValid())
	{
		return false;
	}
	// Theirs already: held so again.
	if (FDreamCityOccupant* Mine = Held.Find(Spot); Mine && Mine->User == User)
	{
		if (const uint32* Reasons = Off.Find(TPair<int32, int32>(Spot.Source, Spot.Item)); Reasons && *Reasons != 0)
		{
			return false;
		}
		if (bUse)
		{
			Mine->State = EDreamCitySpotState::Used;
			Mine->Until = 0.0;
		}
		else if (Mine->State == EDreamCitySpotState::Reserved)
		{
			Mine->Until = Until;
		}
		Mine->Change = ++Change;
		return true;
	}
	TArray<FDreamCitySpotRef> Bumped;
	if (!IsFreeFor(Spot, User, &Bumped))
	{
		return false;
	}
	for (const FDreamCitySpotRef& Block : Blocks)
	{
		if (!IsFreeFor(Block, User, &Bumped))
		{
			return false;
		}
	}
	// Those put off, in the order of their points: the same whatever order they were come on in.
	Bumped.Sort();
	for (const FDreamCitySpotRef& Each : Bumped)
	{
		PutOut(Each, EDreamCitySpotLoss::Bumped, OutLost);
	}
	FDreamCityOccupant& Made = Held.Add(Spot);
	Made.User = User;
	Made.State = bUse ? EDreamCitySpotState::Used : EDreamCitySpotState::Reserved;
	Made.Since = Now;
	Made.Until = bUse ? 0.0 : Until;
	Made.Clock = Clock;
	for (const FDreamCitySpotRef& Block : Blocks)
	{
		if (Block != Spot)
		{
			Made.Blocking.AddUnique(Block);
			BlockedBy.FindOrAdd(Block).AddUnique(Spot);
		}
	}
	Made.Change = ++Change;
	Freed.Remove(Spot);
	return true;
}

bool FDreamCityOccupancy::Reserve(const FDreamCitySpotRef& Spot, const TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User, const double Now,
	const double Until, const EDreamCitySpotClock Clock, TArray<FDreamCitySpotLost>& OutLost)
{
	return Take(Spot, Blocks, User, Now, Until, Clock, false, OutLost);
}

bool FDreamCityOccupancy::Occupy(const FDreamCitySpotRef& Spot, const TConstArrayView<FDreamCitySpotRef> Blocks, const FDreamCitySpotUser& User, const double Now,
	const EDreamCitySpotClock Clock, TArray<FDreamCitySpotLost>& OutLost)
{
	return Take(Spot, Blocks, User, Now, 0.0, Clock, true, OutLost);
}

bool FDreamCityOccupancy::Renew(const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User, const double Until)
{
	FDreamCityOccupant* Mine = Held.Find(Spot);
	if (!Mine || !(Mine->User == User) || Mine->State != EDreamCitySpotState::Reserved)
	{
		return false;
	}
	Mine->Until = Until;
	Mine->Change = ++Change;
	return true;
}

bool FDreamCityOccupancy::Release(const FDreamCitySpotRef& Spot, const FDreamCitySpotUser& User)
{
	const FDreamCityOccupant* Mine = Held.Find(Spot);
	if (!Mine || !(Mine->User == User))
	{
		return false;
	}
	Drop(Spot);
	return true;
}

int32 FDreamCityOccupancy::ReleaseWhere(const TFunctionRef<bool(const FDreamCitySpotUser&)> Which)
{
	return ReleaseIf([&Which](const FDreamCitySpotRef&, const FDreamCityOccupant& Holder) { return Which(Holder.User); });
}

int32 FDreamCityOccupancy::ReleaseIf(const TFunctionRef<bool(const FDreamCitySpotRef&, const FDreamCityOccupant&)> Which)
{
	TArray<FDreamCitySpotRef> Going;
	for (const TPair<FDreamCitySpotRef, FDreamCityOccupant>& Each : Held)
	{
		if (Which(Each.Key, Each.Value))
		{
			Going.Add(Each.Key);
		}
	}
	Going.Sort();
	for (const FDreamCitySpotRef& Spot : Going)
	{
		Drop(Spot);
	}
	return Going.Num();
}

void FDreamCityOccupancy::Expire(const double CityNow, const double WorldNow, TArray<FDreamCitySpotLost>& OutLost)
{
	TArray<FDreamCitySpotRef> Out;
	for (const TPair<FDreamCitySpotRef, FDreamCityOccupant>& Each : Held)
	{
		const FDreamCityOccupant& Holder = Each.Value;
		if (Holder.State == EDreamCitySpotState::Reserved && Holder.Until <= (Holder.Clock == EDreamCitySpotClock::City ? CityNow : WorldNow))
		{
			Out.Add(Each.Key);
		}
	}
	Out.Sort();
	for (const FDreamCitySpotRef& Spot : Out)
	{
		PutOut(Spot, EDreamCitySpotLoss::Expired, OutLost);
	}
}

void FDreamCityOccupancy::SetOff(const int32 Source, const int32 Item, const uint32 Reason, const bool bOff, TArray<FDreamCitySpotLost>& OutLost)
{
	SetOff(Source, MakeArrayView(&Item, 1), Reason, bOff, OutLost);
}

void FDreamCityOccupancy::SetOff(const int32 Source, const TConstArrayView<int32> Items, const uint32 Reason, const bool bOff, TArray<FDreamCitySpotLost>& OutLost)
{
	if (!bOff)
	{
		for (const int32 Item : Items)
		{
			const TPair<int32, int32> Key(Source, Item);
			if (uint32* Reasons = Off.Find(Key))
			{
				*Reasons &= ~Reason;
				if (*Reasons == 0)
				{
					Off.Remove(Key);
				}
			}
		}
		return;
	}
	if (Reason == 0 || Items.IsEmpty())
	{
		return;
	}
	TSet<int32> Now;
	Now.Reserve(Items.Num());
	for (const int32 Item : Items)
	{
		Off.FindOrAdd(TPair<int32, int32>(Source, Item)) |= Reason;
		Now.Add(Item);
	}
	TArray<FDreamCitySpotRef> Out;
	for (const TPair<FDreamCitySpotRef, FDreamCityOccupant>& Each : Held)
	{
		if (Each.Key.Source == Source && Now.Contains(Each.Key.Item))
		{
			Out.Add(Each.Key);
		}
	}
	Out.Sort();
	for (const FDreamCitySpotRef& Spot : Out)
	{
		PutOut(Spot, EDreamCitySpotLoss::Lost, OutLost);
	}
}

uint32 FDreamCityOccupancy::OffReasons(const int32 Source, const int32 Item) const
{
	const uint32* Reasons = Off.Find(TPair<int32, int32>(Source, Item));
	return Reasons ? *Reasons : 0;
}

void FDreamCityOccupancy::RemoveSource(const int32 Source, TArray<FDreamCitySpotLost>& OutLost)
{
	TArray<FDreamCitySpotRef> Out;
	for (const TPair<FDreamCitySpotRef, FDreamCityOccupant>& Each : Held)
	{
		if (Each.Key.Source == Source)
		{
			Out.Add(Each.Key);
		}
	}
	Out.Sort();
	for (const FDreamCitySpotRef& Spot : Out)
	{
		PutOut(Spot, EDreamCitySpotLoss::Lost, OutLost);
	}
	for (auto It = Off.CreateIterator(); It; ++It)
	{
		if (It.Key().Key == Source)
		{
			It.RemoveCurrent();
		}
	}
	for (auto It = Freed.CreateIterator(); It; ++It)
	{
		if (It.Key().Source == Source)
		{
			It.RemoveCurrent();
		}
	}
}

EDreamCitySpotState FDreamCityOccupancy::StateOf(const FDreamCitySpotRef& Spot) const
{
	if (OffReasons(Spot.Source, Spot.Item) != 0)
	{
		return EDreamCitySpotState::Off;
	}
	if (const FDreamCityOccupant* Holder = Held.Find(Spot))
	{
		return Holder->State;
	}
	return BlockedBy.Contains(Spot) ? EDreamCitySpotState::Blocked : EDreamCitySpotState::Free;
}

const FDreamCityOccupant* FDreamCityOccupancy::Find(const FDreamCitySpotRef& Spot) const
{
	return Held.Find(Spot);
}

TArray<FDreamCitySpotRef> FDreamCityOccupancy::HeldBy(const FDreamCitySpotUser& User) const
{
	TArray<FDreamCitySpotRef> Spots;
	for (const TPair<FDreamCitySpotRef, FDreamCityOccupant>& Each : Held)
	{
		if (Each.Value.User == User)
		{
			Spots.Add(Each.Key);
		}
	}
	Spots.Sort();
	return Spots;
}

void FDreamCityOccupancy::ForEach(const TFunctionRef<void(const FDreamCitySpotRef&, const FDreamCityOccupant&)> Visit) const
{
	for (const TPair<FDreamCitySpotRef, FDreamCityOccupant>& Each : Held)
	{
		Visit(Each.Key, Each.Value);
	}
}

TArray<FDreamCitySpotRef> FDreamCityOccupancy::ChangedSince(const uint64 After) const
{
	TArray<FDreamCitySpotRef> Spots;
	for (const TPair<FDreamCitySpotRef, FDreamCityOccupant>& Each : Held)
	{
		if (Each.Value.Change > After)
		{
			Spots.Add(Each.Key);
		}
	}
	for (const TPair<FDreamCitySpotRef, uint64>& Each : Freed)
	{
		if (Each.Value > After)
		{
			Spots.Add(Each.Key);
		}
	}
	Spots.Sort();
	return Spots;
}

void FDreamCityOccupancy::Reset()
{
	TArray<FDreamCitySpotRef> All;
	Held.GetKeys(All);
	All.Sort();
	for (const FDreamCitySpotRef& Spot : All)
	{
		Drop(Spot);
	}
	Off.Reset();
}

void FDreamCityOccupancy::Drop(const FDreamCitySpotRef& Spot)
{
	FDreamCityOccupant Gone;
	if (!Held.RemoveAndCopyValue(Spot, Gone))
	{
		return;
	}
	for (const FDreamCitySpotRef& Block : Gone.Blocking)
	{
		if (TArray<FDreamCitySpotRef, TInlineAllocator<2>>* Blockers = BlockedBy.Find(Block))
		{
			Blockers->Remove(Spot);
			if (Blockers->IsEmpty())
			{
				BlockedBy.Remove(Block);
			}
		}
	}
	Freed.Add(Spot, ++Change);
}

void FDreamCityOccupancy::PutOut(const FDreamCitySpotRef& Spot, const EDreamCitySpotLoss Why, TArray<FDreamCitySpotLost>& OutLost)
{
	const FDreamCityOccupant* Holder = Held.Find(Spot);
	if (!Holder)
	{
		return;
	}
	FDreamCitySpotLost& Lost = OutLost.AddDefaulted_GetRef();
	Lost.Spot = Spot;
	Lost.User = Holder->User;
	Lost.Why = Why;
	Lost.bUsed = Holder->State == EDreamCitySpotState::Used;
	Drop(Spot);
}
