// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityWhereIndex.h"

#include "DreamCityData.h"

namespace DreamCityWhereIndexPrivate
{
	FIntPoint CellOf(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / FDreamCityWhereIndex::Cell), FMath::FloorToInt32(Point.Y / FDreamCityWhereIndex::Cell));
	}

	/** Whether Ring takes Point in, even-odd. */
	bool InRing(const FVector2D& Point, const TConstArrayView<FVector2D> Ring)
	{
		bool bIn = false;
		for (int32 Index = 0, Last = Ring.Num() - 1; Index < Ring.Num(); Last = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	FBox2D BoundsOf(const TConstArrayView<FVector2D> Ring)
	{
		FBox2D Bounds(ForceInit);
		for (const FVector2D& Point : Ring)
		{
			Bounds += Point;
		}
		return Bounds;
	}

	/** Adds Index to every square Bounds overlaps. */
	void Enter(TMap<FIntPoint, TArray<int32>>& Grid, const FBox2D& Bounds, const int32 Index)
	{
		if (!Bounds.bIsValid)
		{
			return;
		}
		const FIntPoint Low = CellOf(Bounds.Min);
		const FIntPoint High = CellOf(Bounds.Max);
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			for (int32 X = Low.X; X <= High.X; ++X)
			{
				Grid.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}
}

FDreamCityWhereIndex::FDreamCityWhereIndex(const UDreamCityData& InCity)
	: City(&InCity)
	, Revision(InCity.Revision)
{
	using namespace DreamCityWhereIndexPrivate;
	LotBounds.Reserve(InCity.Lots.Num());
	for (int32 Index = 0; Index < InCity.Lots.Num(); ++Index)
	{
		LotBounds.Add(BoundsOf(InCity.Lots[Index].Polygon));
		Enter(LotsIn, LotBounds.Last(), Index);
	}
	BlockBounds.Reserve(InCity.Blocks.Num());
	for (int32 Index = 0; Index < InCity.Blocks.Num(); ++Index)
	{
		FBox2D Bounds(ForceInit);
		for (const FDreamCityArea& Part : InCity.Blocks[Index].Shape)
		{
			Bounds += BoundsOf(Part.Outer.Points);
		}
		BlockBounds.Add(Bounds);
		Enter(BlocksIn, Bounds, Index);
	}
}

int32 FDreamCityWhereIndex::LotAt(const FVector& Location) const
{
	using namespace DreamCityWhereIndexPrivate;
	const FVector2D Point(Location);
	const TArray<int32>* Candidates = LotsIn.Find(CellOf(Point));
	if (!Candidates)
	{
		return INDEX_NONE;
	}
	int32 Best = INDEX_NONE;
	for (const int32 Index : *Candidates)
	{
		const FDreamCityLot& Lot = City->Lots[Index];
		if (!LotBounds[Index].IsInsideOrOn(Point) || !InRing(Point, Lot.Polygon))
		{
			continue;
		}
		if (Best == INDEX_NONE)
		{
			Best = Index;
			continue;
		}
		const double Under = Location.Z + 100.0;
		const double BestZ = City->Lots[Best].BaseZ;
		const bool bBestUnder = BestZ <= Under;
		const bool bUnder = Lot.BaseZ <= Under;
		// Of those under it the highest; of none under it the lowest; ties to the first, as the lots are sorted.
		if ((bUnder && (!bBestUnder || Lot.BaseZ > BestZ)) || (!bUnder && !bBestUnder && Lot.BaseZ < BestZ))
		{
			Best = Index;
		}
	}
	return Best;
}

int32 FDreamCityWhereIndex::BlockAt(const FVector2D& Point) const
{
	using namespace DreamCityWhereIndexPrivate;
	const TArray<int32>* Candidates = BlocksIn.Find(CellOf(Point));
	if (!Candidates)
	{
		return INDEX_NONE;
	}
	for (const int32 Index : *Candidates)
	{
		if (!BlockBounds[Index].IsInsideOrOn(Point))
		{
			continue;
		}
		for (const FDreamCityArea& Part : City->Blocks[Index].Shape)
		{
			if (!InRing(Point, Part.Outer.Points))
			{
				continue;
			}
			const bool bInHole = Part.Holes.ContainsByPredicate([&Point](const FDreamCityRing& Hole) { return InRing(Point, Hole.Points); });
			if (!bInHole)
			{
				return Index;
			}
		}
	}
	return INDEX_NONE;
}

SIZE_T FDreamCityWhereIndex::GetAllocatedSize() const
{
	SIZE_T Size = LotsIn.GetAllocatedSize() + BlocksIn.GetAllocatedSize() + LotBounds.GetAllocatedSize() + BlockBounds.GetAllocatedSize();
	for (const TPair<FIntPoint, TArray<int32>>& Square : LotsIn)
	{
		Size += Square.Value.GetAllocatedSize();
	}
	for (const TPair<FIntPoint, TArray<int32>>& Square : BlocksIn)
	{
		Size += Square.Value.GetAllocatedSize();
	}
	return Size;
}
