// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityBlockQuery.h"

#include "Algo/AllOf.h"
#include "Algo/AnyOf.h"
#include "Algo/BinarySearch.h"
#include "DreamCityBlocks.h"
#include "DreamCityData.h"
#include "DreamCityGeometry.h"
#include "Misc/ScopeLock.h"
#include "UObject/ObjectKey.h"

namespace DreamCityBlockQueryPrivate
{
	FIntPoint CellAt(const FVector2D& Point)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / FDreamCityBlockIndex::CellSize), FMath::FloorToInt32(Point.Y / FDreamCityBlockIndex::CellSize));
	}

	bool InArea(const FDreamCityArea& Area, const FVector2D& Point)
	{
		return Area.Outer.Points.Num() >= 3 && DreamCityGeometry::PointInRing(Point, Area.Outer.Points)
			&& !Area.Holes.ContainsByPredicate([&Point](const FDreamCityRing& Hole) { return Hole.Points.Num() >= 3 && DreamCityGeometry::PointInRing(Point, Hole.Points); });
	}

	bool InBlock(const FDreamCityBlock& Block, const FVector2D& Point)
	{
		return Block.Shape.ContainsByPredicate([&Point](const FDreamCityArea& Area) { return InArea(Area, Point); });
	}

	/** Whether any edge of Ring comes within Radius of Center. */
	bool RingNear(const TConstArrayView<FVector2D> Ring, const FVector2D& Center, const double Radius)
	{
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			double T = 0.0;
			if (DreamCityGeometry::DistanceToSegment(Center, Ring[Index], Ring[(Index + 1) % Ring.Num()], T) <= Radius)
			{
				return true;
			}
		}
		return false;
	}

	bool CircleMeets(const FDreamCityBlock& Block, const FVector2D& Center, const double Radius)
	{
		for (const FDreamCityArea& Area : Block.Shape)
		{
			// Its middle in the area, or an edge of the area -- outer or a hole's -- within reach of it.
			if (InArea(Area, Center) || RingNear(Area.Outer.Points, Center, Radius)
				|| Area.Holes.ContainsByPredicate([&](const FDreamCityRing& Hole) { return RingNear(Hole.Points, Center, Radius); }))
			{
				return true;
			}
		}
		return false;
	}

	bool PolygonMeets(const FDreamCityBlock& Block, const TConstArrayView<FVector2D> Polygon)
	{
		for (const FDreamCityArea& Area : Block.Shape)
		{
			if (Area.Outer.Points.Num() < 3 || !DreamCityGeometry::Overlaps(Area.Outer.Points, Polygon))
			{
				continue;
			}
			// Over the outer ring, and not wholly inside one of its holes.
			const bool bInAHole = Area.Holes.ContainsByPredicate([Polygon](const FDreamCityRing& Hole)
			{
				return Hole.Points.Num() >= 3 && Algo::AllOf(Polygon, [&Hole](const FVector2D& Point) { return DreamCityGeometry::PointInRing(Point, Hole.Points); })
					&& !Algo::AnyOf(Hole.Points, [Polygon](const FVector2D& Point) { return DreamCityGeometry::PointInRing(Point, Polygon); });
			});
			if (!bInAHole)
			{
				return true;
			}
		}
		return false;
	}

	/** The indices built, by city, kept while the city's blocks stay as they were. */
	struct FCache
	{
		FCriticalSection Lock;
		TMap<TObjectKey<UDreamCityData>, TSharedPtr<const FDreamCityBlockIndex>> Of;
	};

	FCache& Cache()
	{
		static FCache Made;
		return Made;
	}

	void SortById(const UDreamCityData& City, const TArray<int32>& Indices, TArray<FDreamCityId>& Out)
	{
		Out.Reset(Indices.Num());
		for (const int32 Index : Indices)
		{
			Out.Add(City.Blocks[Index].Id);
		}
		Out.Sort();
	}
}

FDreamCityBlockIndex::FDreamCityBlockIndex(const UDreamCityData& InCity)
	: City(&InCity)
	, Key(KeyOf(InCity))
{
	using namespace DreamCityBlockQueryPrivate;
	Bounds.Reserve(InCity.Blocks.Num());
	Corners.SetNum(InCity.Blocks.Num());
	const FDreamCityBlockCorners Finder(InCity.Network);
	for (int32 Index = 0; Index < InCity.Blocks.Num(); ++Index)
	{
		const FDreamCityBlock& Block = InCity.Blocks[Index];
		FBox2D Box(ForceInit);
		for (const FDreamCityArea& Area : Block.Shape)
		{
			for (const FVector2D& Point : Area.Outer.Points)
			{
				Box += Point;
			}
		}
		Bounds.Add(Box);
		ById.Add(Block.Id, Index);
		Corners[Index] = Finder.Of(Block);
		if (!Box.bIsValid)
		{
			continue;
		}
		const FIntPoint From = CellAt(Box.Min);
		const FIntPoint To = CellAt(Box.Max);
		for (int32 Y = From.Y; Y <= To.Y; ++Y)
		{
			for (int32 X = From.X; X <= To.X; ++X)
			{
				Cells.FindOrAdd(FIntPoint(X, Y)).Add(Index);
			}
		}
	}
}

uint64 FDreamCityBlockIndex::KeyOf(const UDreamCityData& City)
{
	// The blocks' identities and areas, in order: baked again, another key, unless nothing of them changed.
	uint64 Made = 0x9e3779b97f4a7c15ull ^ static_cast<uint64>(City.Blocks.Num());
	for (const FDreamCityBlock& Block : City.Blocks)
	{
		uint64 Area = 0;
		FMemory::Memcpy(&Area, &Block.Area, sizeof(Area));
		Made = (Made ^ Block.Id.Value) * 0x100000001b3ull;
		Made = (Made ^ Area) * 0x100000001b3ull;
		Made = (Made ^ static_cast<uint64>(Block.Shape.Num())) * 0x100000001b3ull;
	}
	return Made;
}

void FDreamCityBlockIndex::Candidates(const FBox2D& Box, TArray<int32>& Out) const
{
	using namespace DreamCityBlockQueryPrivate;
	Out.Reset();
	const FIntPoint From = CellAt(Box.Min);
	const FIntPoint To = CellAt(Box.Max);
	TSet<int32> Seen;
	for (int32 Y = From.Y; Y <= To.Y; ++Y)
	{
		for (int32 X = From.X; X <= To.X; ++X)
		{
			if (const TArray<int32>* In = Cells.Find(FIntPoint(X, Y)))
			{
				for (const int32 Index : *In)
				{
					bool bSeen = false;
					Seen.Add(Index, &bSeen);
					if (!bSeen && Bounds[Index].Intersect(Box))
					{
						Out.Add(Index);
					}
				}
			}
		}
	}
	Out.Sort();
}

int32 FDreamCityBlockIndex::At(const FVector2D& Point) const
{
	using namespace DreamCityBlockQueryPrivate;
	const TArray<int32>* In = Cells.Find(CellAt(Point));
	if (!In)
	{
		return INDEX_NONE;
	}
	// The first of the city's order it is in: blocks share only their edges, on which a point may go either way.
	int32 Found = INDEX_NONE;
	for (const int32 Index : *In)
	{
		if ((Found == INDEX_NONE || Index < Found) && Bounds[Index].IsInside(Point) && InBlock(City->Blocks[Index], Point))
		{
			Found = Index;
		}
	}
	return Found;
}

void FDreamCityBlockIndex::Within(const FVector2D& Center, const double Radius, TArray<int32>& Out) const
{
	using namespace DreamCityBlockQueryPrivate;
	const double Reach = FMath::Max(Radius, 0.0);
	Candidates(FBox2D(Center - FVector2D(Reach), Center + FVector2D(Reach)), Out);
	Out.RemoveAll([this, &Center, Reach](const int32 Index) { return !CircleMeets(City->Blocks[Index], Center, Reach); });
}

void FDreamCityBlockIndex::In(const TConstArrayView<FVector2D> Polygon, TArray<int32>& Out) const
{
	using namespace DreamCityBlockQueryPrivate;
	Out.Reset();
	if (Polygon.Num() < 3)
	{
		return;
	}
	FBox2D Box(ForceInit);
	for (const FVector2D& Point : Polygon)
	{
		Box += Point;
	}
	Candidates(Box, Out);
	Out.RemoveAll([this, Polygon](const int32 Index) { return !PolygonMeets(City->Blocks[Index], Polygon); });
}

int32 FDreamCityBlockIndex::IndexOf(const FDreamCityId& Block) const
{
	const int32* Index = ById.Find(Block);
	return Index ? *Index : INDEX_NONE;
}

const TArray<FDreamCityId>& FDreamCityBlockIndex::CornersOf(const int32 Block) const
{
	static const TArray<FDreamCityId> None;
	return Corners.IsValidIndex(Block) ? Corners[Block] : None;
}

TSharedRef<const FDreamCityBlockIndex> DreamCity::Blocks::IndexOf(const UDreamCityData& City)
{
	using namespace DreamCityBlockQueryPrivate;
	const uint64 Key = FDreamCityBlockIndex::KeyOf(City);
	FCache& Kept = Cache();
	FScopeLock Locked(&Kept.Lock);
	TSharedPtr<const FDreamCityBlockIndex>& Index = Kept.Of.FindOrAdd(TObjectKey<UDreamCityData>(&City));
	if (!Index || Index->GetKey() != Key)
	{
		// Those of cities gone let go as another is built.
		for (auto It = Kept.Of.CreateIterator(); It; ++It)
		{
			if (!It.Key().ResolveObjectPtr() && It.Value().IsValid())
			{
				It.RemoveCurrent();
			}
		}
		TSharedPtr<const FDreamCityBlockIndex>& Again = Kept.Of.FindOrAdd(TObjectKey<UDreamCityData>(&City));
		Again = MakeShared<const FDreamCityBlockIndex>(City);
		return Again.ToSharedRef();
	}
	return Index.ToSharedRef();
}

FDreamCityId DreamCity::Blocks::BlockAt(const UDreamCityData& City, const FVector2D& Point)
{
	const int32 Index = IndexOf(City)->At(Point);
	return Index != INDEX_NONE ? City.Blocks[Index].Id : FDreamCityId();
}

void DreamCity::Blocks::BlocksWithin(const UDreamCityData& City, const FVector2D& Center, const double Radius, TArray<FDreamCityId>& Out)
{
	TArray<int32> Indices;
	IndexOf(City)->Within(Center, Radius, Indices);
	DreamCityBlockQueryPrivate::SortById(City, Indices, Out);
}

void DreamCity::Blocks::BlocksIn(const UDreamCityData& City, const TConstArrayView<FVector2D> Polygon, TArray<FDreamCityId>& Out)
{
	TArray<int32> Indices;
	IndexOf(City)->In(Polygon, Indices);
	DreamCityBlockQueryPrivate::SortById(City, Indices, Out);
}

const FDreamCityBlock* DreamCity::Blocks::FindBlock(const UDreamCityData& City, const FDreamCityId& Block)
{
	const int32 Index = Block.IsValid() ? IndexOf(City)->IndexOf(Block) : INDEX_NONE;
	return Index != INDEX_NONE ? &City.Blocks[Index] : nullptr;
}

FName DreamCity::Blocks::RegionOf(const UDreamCityData& City, const FDreamCityId& Block)
{
	const FDreamCityBlock* Found = FindBlock(City, Block);
	return Found ? Found->Region : NAME_None;
}

FDreamCityBlockPrint DreamCity::Blocks::PrintOf(const UDreamCityData& City, const FDreamCityBlock& Block)
{
	FDreamCityBlockPrint Print;
	Print.Id = Block.Id;
	Print.Centroid = Block.Centroid;
	Print.Area = Block.Area;
	Print.Region = Block.Region;
	Print.Parents = Block.Parents;
	Print.Parents.Sort();
	const TSharedRef<const FDreamCityBlockIndex> Index = IndexOf(City);
	const int32 At = City.Blocks.GetData() <= &Block && &Block < City.Blocks.GetData() + City.Blocks.Num()
		? static_cast<int32>(&Block - City.Blocks.GetData()) : Index->IndexOf(Block.Id);
	Print.Corners = Index->CornersOf(At);
	return Print;
}

const FDreamCityBlock* DreamCity::Blocks::Follow(const UDreamCityData& City, const FDreamCityBlockPrint& Print, bool* bOutById)
{
	if (bOutById)
	{
		*bOutById = false;
	}
	if (const FDreamCityBlock* Same = FindBlock(City, Print.Id))
	{
		if (bOutById)
		{
			*bOutById = true;
		}
		return Same;
	}
	const TSharedRef<const FDreamCityBlockIndex> Built = IndexOf(City);
	TArray<int32> Near;
	Built->Within(Print.Centroid, FollowWithin, Near);
	const FDreamCityBlock* Best = nullptr;
	int32 BestShared = -1;
	int32 BestCorners = -1;
	double BestDistance = TNumericLimits<double>::Max();
	for (const int32 Index : Near)
	{
		const FDreamCityBlock& Block = City.Blocks[Index];
		const double Distance = FVector2D::Distance(Block.Centroid, Print.Centroid);
		if (Block.Region != Print.Region || Distance > FollowWithin || Print.Area <= 0.0
			|| Block.Area < Print.Area / FollowAreaRatio || Block.Area > Print.Area * FollowAreaRatio)
		{
			continue;
		}
		int32 Shared = 0;
		for (const FDreamCityId& Parent : Block.Parents)
		{
			Shared += Algo::BinarySearch(Print.Parents, Parent) != INDEX_NONE ? 1 : 0;
		}
		int32 Corners = 0;
		for (const FDreamCityId& Corner : Built->CornersOf(Index))
		{
			Corners += Algo::BinarySearch(Print.Corners, Corner) != INDEX_NONE ? 1 : 0;
		}
		const bool bBetter = Shared != BestShared ? Shared > BestShared
			: Corners != BestCorners ? Corners > BestCorners
			: Distance != BestDistance ? Distance < BestDistance
			: Best && Block.Id < Best->Id;
		if (bBetter)
		{
			Best = &Block;
			BestShared = Shared;
			BestCorners = Corners;
			BestDistance = Distance;
		}
	}
	return Best;
}
