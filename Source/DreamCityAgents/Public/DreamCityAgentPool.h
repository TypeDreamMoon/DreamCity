// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** An agent in a pool: its slot, and which of the agents that slot has held it is, so that a handle to one gone finds nothing. */
struct FDreamCityAgentHandle
{
	int32 Index = INDEX_NONE;
	uint32 Serial = 0;

	bool IsValid() const
	{
		return Index != INDEX_NONE;
	}

	bool operator==(const FDreamCityAgentHandle& Other) const
	{
		return Index == Other.Index && Serial == Other.Serial;
	}

	friend uint32 GetTypeHash(const FDreamCityAgentHandle& Handle)
	{
		return HashCombine(::GetTypeHash(Handle.Index), ::GetTypeHash(Handle.Serial));
	}
};

/**
 * Agents of one kind in slots: a slot freed is the next taken, so the same adds and removes in the same order give every
 * agent the same slot, and walking the slots in order walks the agents the same way every time.
 */
template <typename T>
class TDreamCityAgentPool
{
public:
	FDreamCityAgentHandle Add(T Value)
	{
		int32 Index;
		if (!Free.IsEmpty())
		{
			Index = Free.Pop(EAllowShrinking::No);
			Items[Index] = MoveTemp(Value);
		}
		else
		{
			Index = Items.Add(MoveTemp(Value));
			Serials.Add(0);
			Alive.Add(false);
		}
		++Serials[Index];
		Alive[Index] = true;
		++Count;
		return { Index, Serials[Index] };
	}

	bool Remove(const FDreamCityAgentHandle& Handle)
	{
		if (!IsAlive(Handle))
		{
			return false;
		}
		Alive[Handle.Index] = false;
		Items[Handle.Index] = T();
		Free.Add(Handle.Index);
		--Count;
		return true;
	}

	bool IsAlive(const FDreamCityAgentHandle& Handle) const
	{
		return Items.IsValidIndex(Handle.Index) && Alive[Handle.Index] && Serials[Handle.Index] == Handle.Serial;
	}

	bool IsAlive(const int32 Index) const
	{
		return Items.IsValidIndex(Index) && Alive[Index];
	}

	T* Find(const FDreamCityAgentHandle& Handle)
	{
		return IsAlive(Handle) ? &Items[Handle.Index] : nullptr;
	}

	const T* Find(const FDreamCityAgentHandle& Handle) const
	{
		return IsAlive(Handle) ? &Items[Handle.Index] : nullptr;
	}

	/** The agent in a slot that holds one. */
	T& operator[](const int32 Index)
	{
		check(IsAlive(Index));
		return Items[Index];
	}

	const T& operator[](const int32 Index) const
	{
		check(IsAlive(Index));
		return Items[Index];
	}

	FDreamCityAgentHandle HandleOf(const int32 Index) const
	{
		return IsAlive(Index) ? FDreamCityAgentHandle{ Index, Serials[Index] } : FDreamCityAgentHandle();
	}

	/** How many agents there are, and how many slots, held or free. */
	int32 Num() const
	{
		return Count;
	}

	int32 Slots() const
	{
		return Items.Num();
	}

	/** Calls Visit(Index, Agent) for every agent, in slot order. */
	template <typename FVisit>
	void ForEach(FVisit&& Visit)
	{
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			if (Alive[Index])
			{
				Visit(Index, Items[Index]);
			}
		}
	}

	template <typename FVisit>
	void ForEach(FVisit&& Visit) const
	{
		for (int32 Index = 0; Index < Items.Num(); ++Index)
		{
			if (Alive[Index])
			{
				Visit(Index, Items[Index]);
			}
		}
	}

	void Reset()
	{
		Items.Reset();
		Serials.Reset();
		Alive.Reset();
		Free.Reset();
		Count = 0;
	}

	/**
	 * Writes every slot, held or free -- each agent by Item(Ar, Agent) -- and the order the free ones are taken in; or, loading,
	 * reads them back over what the pool held: the adds and removes after give the slots they would have. What does not hold
	 * together sets an error on Ar.
	 */
	template <typename FItem>
	void Serialize(FArchive& Ar, FItem&& Item)
	{
		int32 NumSlots = Items.Num();
		Ar << NumSlots;
		if (Ar.IsLoading())
		{
			if (NumSlots < 0 || NumSlots > MaxSlots)
			{
				Ar.SetError();
				return;
			}
			Reset();
			Items.SetNum(NumSlots);
			Serials.SetNumZeroed(NumSlots);
			Alive.Init(false, NumSlots);
		}
		for (int32 Index = 0; Index < NumSlots && !Ar.IsError(); ++Index)
		{
			bool bAlive = Alive[Index];
			Ar << bAlive << Serials[Index];
			if (bAlive)
			{
				Alive[Index] = true;
				Item(Ar, Items[Index]);
			}
		}
		Ar << Free;
		if (Ar.IsLoading())
		{
			Count = 0;
			for (int32 Index = 0; Index < NumSlots; ++Index)
			{
				Count += Alive[Index] ? 1 : 0;
			}
			for (const int32 Slot : Free)
			{
				if (!Items.IsValidIndex(Slot) || Alive[Slot])
				{
					Ar.SetError();
				}
			}
		}
	}

private:
	/** More slots than any city's agents take: what a save says past this is no pool. */
	static constexpr int32 MaxSlots = 1 << 20;

	TArray<T> Items;
	TArray<uint32> Serials;
	TBitArray<> Alive;
	TArray<int32> Free;
	int32 Count = 0;
};
