// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPieceStates.h"

FDreamCityPieceState& FDreamCityPieceStates::Set(const FDreamCityId& Piece, const FDreamCityPieceState& State)
{
	if (const FDreamCityPieceState* Was = States.Find(Piece))
	{
		HeldTo -= IsHeldTo(*Was) ? 1 : 0;
	}
	HeldTo += IsHeldTo(State) ? 1 : 0;
	FDreamCityPieceState& Made = States.FindOrAdd(Piece);
	Made = State;
	Made.Serial = ++Serial;
	Removed.Remove(Piece);
	return Made;
}

bool FDreamCityPieceStates::Remove(const FDreamCityId& Piece, FDreamCityPieceState* OutWas)
{
	FDreamCityPieceState Was;
	if (!States.RemoveAndCopyValue(Piece, Was))
	{
		return false;
	}
	HeldTo -= IsHeldTo(Was) ? 1 : 0;
	if (OutWas)
	{
		*OutWas = MoveTemp(Was);
	}
	Removed.Add(Piece, ++Serial);
	return true;
}

void FDreamCityPieceStates::ChangedSince(const uint64 Since, TArray<TPair<FDreamCityId, FDreamCityPieceState>>& OutChanged, TArray<FDreamCityId>& OutRemoved) const
{
	OutChanged.Reset();
	OutRemoved.Reset();
	for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : States)
	{
		if (Each.Value.Serial > Since)
		{
			OutChanged.Emplace(Each.Key, Each.Value);
		}
	}
	OutChanged.Sort([](const TPair<FDreamCityId, FDreamCityPieceState>& A, const TPair<FDreamCityId, FDreamCityPieceState>& B) { return A.Value.Serial < B.Value.Serial; });
	TArray<TPair<uint64, FDreamCityId>> Gone;
	for (const TPair<FDreamCityId, uint64>& Each : Removed)
	{
		if (Each.Value > Since)
		{
			Gone.Emplace(Each.Value, Each.Key);
		}
	}
	Gone.Sort([](const TPair<uint64, FDreamCityId>& A, const TPair<uint64, FDreamCityId>& B) { return A.Key < B.Key; });
	for (const TPair<uint64, FDreamCityId>& Each : Gone)
	{
		OutRemoved.Add(Each.Value);
	}
}

FDreamCityId FDreamCityPieceStates::Oldest(const TFunctionRef<bool(const FDreamCityId&, const FDreamCityPieceState&)> Which) const
{
	FDreamCityId Found;
	uint64 Least = MAX_uint64;
	for (const TPair<FDreamCityId, FDreamCityPieceState>& Each : States)
	{
		if (Each.Value.Serial < Least && Which(Each.Key, Each.Value))
		{
			Least = Each.Value.Serial;
			Found = Each.Key;
		}
	}
	return Found;
}

void FDreamCityPieceStates::Reset()
{
	States.Reset();
	Removed.Reset();
	HeldTo = 0;
}
