// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavReach.h"

namespace DreamCityNavReachPrivate
{
	/** No piece of its tile yet. */
	constexpr uint16 Unflooded = MAX_uint16;

	/** The root of a piece among all the tiles', its path halved as it goes. */
	int32 RootOf(TArray<int32>& Parents, int32 Index)
	{
		while (Parents[Index] != Index)
		{
			Parents[Index] = Parents[Parents[Index]];
			Index = Parents[Index];
		}
		return Index;
	}
}

void FDreamCityNavReach::Changed()
{
	bWhole = false;
	bSweepAll = true;
}

bool FDreamCityNavReach::Update(const IDreamCityNavReachSource& Source, const int32 Budget, const int32 Sweep, const int32 CatchUp)
{
	const int32 Max = FMath::Max(Source.MaxTiles(), 0);
	if (Tiles.Num() != Max)
	{
		// A mesh of another size: none of it known.
		Tiles.Reset();
		Tiles.SetNum(Max);
		Dirty.Reset();
		Into.Reset();
		SweptTo = 0;
		bSweepAll = true;
		bWhole = false;
	}
	// The tiles made again or gone since each was flooded: of the next Sweep; or, owing a look at every tile, the next CatchUp
	// of them, until it has looked at all.
	if (bSweepAll)
	{
		SweepOwed = Max;
		bSweepAll = false;
	}
	const int32 Look = SweepOwed > 0 ? FMath::Min(SweepOwed, CatchUp < 0 ? Max : FMath::Max(CatchUp, 1)) : Sweep < 0 ? Max : FMath::Min(Sweep, Max);
	SweepOwed = FMath::Max(SweepOwed - Look, 0);
	for (int32 Step = 0; Step < Look; ++Step)
	{
		const int32 Tile = (SweptTo + Step) % Max;
		uint32 Salt = 0;
		int32 Polys = 0;
		const bool bThere = Source.TileAt(Tile, Salt, Polys);
		const FTile& Kept = Tiles[Tile];
		if (bThere != Kept.bThere || (bThere && (Salt != Kept.Salt || Polys != Kept.Local.Num())))
		{
			Dirty.Add(Tile, true);
		}
	}
	SweptTo = Max > 0 ? (SweptTo + Look) % Max : 0;
	if (!Dirty.IsEmpty())
	{
		bWhole = false;
		bChangedSinceJoin = true;
	}

	// Budget of them flooded again, the rest left for the next.
	for (int32 Done = 0; Done < FMath::Max(Budget, 1) && !Dirty.IsEmpty(); ++Done)
	{
		auto It = Dirty.CreateIterator();
		const int32 Tile = It.Key();
		const bool bMadeAgain = It.Value();
		It.RemoveCurrent();
		Flood(Source, Tile, bMadeAgain);
	}
	if (!Dirty.IsEmpty() || SweepOwed > 0)
	{
		bWhole = false;
		return false;
	}
	if (bChangedSinceJoin || !bWhole)
	{
		Join();
		bChangedSinceJoin = false;
	}
	bWhole = true;
	return true;
}

void FDreamCityNavReach::Flood(const IDreamCityNavReachSource& Source, const int32 Tile, const bool bMadeAgain)
{
	using namespace DreamCityNavReachPrivate;
	if (!Tiles.IsValidIndex(Tile))
	{
		return;
	}
	FTile& Kept = Tiles[Tile];
	// What it linked into, as last flooded: those tiles know it no more.
	for (const TPair<uint16, FDreamCityNavReachLink>& Each : Kept.Across)
	{
		if (TSet<int32>* Linked = Into.Find(Each.Value.Tile))
		{
			Linked->Remove(Tile);
		}
	}
	// Made again or gone: those that link into it hold links the mesh has made again, their salts as they were.
	if (bMadeAgain)
	{
		if (const TSet<int32>* Linking = Into.Find(Tile))
		{
			for (const int32 Other : *Linking)
			{
				if (Other != Tile && !Dirty.Contains(Other))
				{
					Dirty.Add(Other, false);
				}
			}
		}
	}
	Kept = FTile();
	++Flooded;
	uint32 Salt = 0;
	int32 Polys = 0;
	if (!Source.TileAt(Tile, Salt, Polys))
	{
		return;
	}
	Kept.bThere = true;
	Kept.Salt = Salt;
	// Its polygons joined through every link within it, either way -- a lift's link runs from where it is got on only.
	TArray<int32> Parents;
	Parents.SetNumUninitialized(Polys);
	for (int32 Poly = 0; Poly < Polys; ++Poly)
	{
		Parents[Poly] = Poly;
	}
	TArray<FDreamCityNavReachLink> Links;
	TArray<TPair<int32, FDreamCityNavReachLink>> Out;
	for (int32 Poly = 0; Poly < Polys; ++Poly)
	{
		Links.Reset();
		Source.LinksOf(Tile, Poly, Links);
		for (const FDreamCityNavReachLink& Link : Links)
		{
			if (Link.Tile == Tile)
			{
				if (Parents.IsValidIndex(Link.Poly))
				{
					const int32 A = RootOf(Parents, Poly);
					const int32 B = RootOf(Parents, Link.Poly);
					if (A != B)
					{
						Parents[FMath::Max(A, B)] = FMath::Min(A, B);
					}
				}
			}
			else if (Link.Tile != INDEX_NONE)
			{
				Out.Emplace(Poly, Link);
				Into.FindOrAdd(Link.Tile).Add(Tile);
			}
		}
	}
	// Each piece numbered from 0 by its root; a tile of more pieces than a uint16 holds, the rest one piece, which says yes of
	// more than it might.
	Kept.Local.Init(Unflooded, Polys);
	TArray<int32> OfRoot;
	OfRoot.Init(INDEX_NONE, Polys);
	for (int32 Poly = 0; Poly < Polys; ++Poly)
	{
		const int32 Root = RootOf(Parents, Poly);
		if (OfRoot[Root] == INDEX_NONE)
		{
			OfRoot[Root] = FMath::Min(Kept.Count, static_cast<int32>(Unflooded) - 1);
			Kept.Count = FMath::Min(Kept.Count + 1, static_cast<int32>(Unflooded));
		}
		Kept.Local[Poly] = static_cast<uint16>(OfRoot[Root]);
	}
	Kept.Across.Reserve(Out.Num());
	for (const TPair<int32, FDreamCityNavReachLink>& Each : Out)
	{
		Kept.Across.Emplace(Kept.Local[Each.Key], Each.Value);
	}
}

void FDreamCityNavReach::Join()
{
	using namespace DreamCityNavReachPrivate;
	int32 Total = 0;
	for (FTile& Tile : Tiles)
	{
		Tile.First = Total;
		Total += Tile.Count;
	}
	TArray<int32> Parents;
	Parents.SetNumUninitialized(Total);
	for (int32 Index = 0; Index < Total; ++Index)
	{
		Parents[Index] = Index;
	}
	// Each tile's pieces joined to those its links reach, in tiles as they were flooded.
	for (const FTile& Tile : Tiles)
	{
		for (const TPair<uint16, FDreamCityNavReachLink>& Each : Tile.Across)
		{
			const FDreamCityNavReachLink& Link = Each.Value;
			if (!Tiles.IsValidIndex(Link.Tile))
			{
				continue;
			}
			const FTile& Other = Tiles[Link.Tile];
			if (!Other.bThere || Other.Salt != Link.Salt || !Other.Local.IsValidIndex(Link.Poly) || Other.Local[Link.Poly] == Unflooded)
			{
				continue;
			}
			const int32 A = RootOf(Parents, Tile.First + Each.Key);
			const int32 B = RootOf(Parents, Other.First + Other.Local[Link.Poly]);
			if (A != B)
			{
				Parents[FMath::Max(A, B)] = FMath::Min(A, B);
			}
		}
	}
	// Each piece numbered by its root, from 0.
	Labels.SetNumUninitialized(Total);
	TArray<int32> OfRoot;
	OfRoot.Init(INDEX_NONE, Total);
	Pieces = 0;
	for (int32 Index = 0; Index < Total; ++Index)
	{
		const int32 Root = RootOf(Parents, Index);
		if (OfRoot[Root] == INDEX_NONE)
		{
			OfRoot[Root] = Pieces++;
		}
		Labels[Index] = OfRoot[Root];
	}
	++Joined;
}

int32 FDreamCityNavReach::PieceOf(const IDreamCityNavReachSource& Source, const NavNodeRef Poly) const
{
	using namespace DreamCityNavReachPrivate;
	int32 Tile = INDEX_NONE;
	int32 Index = INDEX_NONE;
	uint32 Salt = 0;
	if (!bWhole || !Source.Decode(Poly, Tile, Index, Salt) || !Tiles.IsValidIndex(Tile))
	{
		return INDEX_NONE;
	}
	const FTile& Kept = Tiles[Tile];
	if (!Kept.bThere || Kept.Salt != Salt || !Kept.Local.IsValidIndex(Index) || Kept.Local[Index] == Unflooded)
	{
		return INDEX_NONE;
	}
	const int32 At = Kept.First + Kept.Local[Index];
	return Labels.IsValidIndex(At) ? Labels[At] : INDEX_NONE;
}

bool FDreamCityNavReach::MayReach(const IDreamCityNavReachSource& Source, const NavNodeRef From, const NavNodeRef To) const
{
	const int32 A = PieceOf(Source, From);
	const int32 B = PieceOf(Source, To);
	return A == INDEX_NONE || B == INDEX_NONE || A == B;
}
