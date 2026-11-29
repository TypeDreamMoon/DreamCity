// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "AI/Navigation/NavigationTypes.h"
#include "CoreMinimal.h"

// What of a navigation mesh joins what (Navigation.md, What reaches what): each polygon's piece of the mesh, worked out tile by
// tile as the mesh changes, so that a search between two pieces that never join is failed at once rather than opening every
// node it may (a city's mesh grows larger than a search's nodes; Xindu's centre, joined, is 95756 polygons).

/** A link from a polygon to another, in another tile or its own: the other's tile, the salt that tile had as the link was
 *  read, and its polygon's index in it. */
struct FDreamCityNavReachLink
{
	int32 Tile = INDEX_NONE;
	uint32 Salt = 0;
	int32 Poly = INDEX_NONE;
};

/** A mesh as FDreamCityNavReach reads it: its tiles, each polygon's links, and a polygon's tile, index and salt by its
 *  reference. A Detour mesh's (ADreamCityRecastNavMesh), or a test's. */
class IDreamCityNavReachSource
{
public:
	virtual ~IDreamCityNavReachSource() = default;

	/** How many tiles it may hold, each by its index from 0. */
	virtual int32 MaxTiles() const = 0;

	/** Whether a tile is there now; if so its salt -- changed each time it is made again -- and how many polygons it has. */
	virtual bool TileAt(int32 Tile, uint32& OutSalt, int32& OutPolys) const = 0;

	/** Each link of a tile's polygon, into Out after what is there: to polygons of its tile and of the tiles beside it, off-mesh
	 *  links -- a lift -- among them. */
	virtual void LinksOf(int32 Tile, int32 Poly, TArray<FDreamCityNavReachLink>& Out) const = 0;

	/** A polygon's tile, its index in it and the tile's salt as the reference was made; false of no polygon. */
	virtual bool Decode(NavNodeRef Ref, int32& OutTile, int32& OutPoly, uint32& OutSalt) const = 0;
};

/**
 * Which piece of a navigation mesh each polygon is of: two polygons of different pieces join by no way at all; of the same
 * one, maybe -- a filter may still keep a search off what joins them (the road, a locked door), so a search is made as
 * ever. Each tile's polygons are flooded through the links within it into its own pieces, and the tiles' pieces joined
 * through the links between tiles, a lift's and a door's among them: whatever is on the mesh is walked, but for none.
 *
 * As the mesh changes -- a tile made again, a chunk streamed in or out -- what is told changed (Changed), and what a sweep
 * of the tiles finds changed, is flooded again, Budget tiles an Update; the whole is joined again once none is left. Until
 * then, and of a polygon of a tile it has not flooded as it is, it knows nothing: MayReach says yes, as a search would be
 * made without it. So it never says no of two places a way joins.
 */
class DREAMCITYINTERACTION_API FDreamCityNavReach
{
public:
	/** Tells it the mesh changed, where it does not know: it knows nothing until it has swept and joined again. */
	void Changed();

	/** Works out what changed, at most Budget tiles flooded, Sweep tiles looked at for a change no one told of (all, under 0)
	 *  -- CatchUp of them while it owes a look at every tile, told of a change it does not know the place of (all, under 0);
	 *  the whole joined once nothing is left. Whether it knows the whole now. */
	bool Update(const IDreamCityNavReachSource& Source, int32 Budget, int32 Sweep = -1, int32 CatchUp = -1);

	/** Whether it knows the whole mesh as it was at its last Update, nothing changed since that it was told of. */
	bool IsWhole() const { return bWhole; }

	/** A polygon's piece; INDEX_NONE where it does not know -- not whole, or a polygon of a tile it has not flooded as it is. */
	int32 PieceOf(const IDreamCityNavReachSource& Source, NavNodeRef Poly) const;

	/** False only where both polygons' pieces are known and differ: no way joins them. */
	bool MayReach(const IDreamCityNavReachSource& Source, NavNodeRef From, NavNodeRef To) const;

	/** How many pieces the whole mesh is in, as last joined; 0 not whole. */
	int32 NumPieces() const { return bWhole ? Pieces : 0; }

	/** How many tiles it has flooded since it began, and how many times joined the whole -- what it has cost. */
	int64 NumFlooded() const { return Flooded; }
	int64 NumJoined() const { return Joined; }

private:
	/** A tile as it was flooded: its salt, each polygon's piece of the tile, how many pieces, the first of them among all the
	 *  tiles' pieces as last joined, and its links to other tiles, by piece. */
	struct FTile
	{
		bool bThere = false;
		uint32 Salt = 0;
		TArray<uint16> Local;
		int32 Count = 0;
		int32 First = 0;
		TArray<TPair<uint16, FDreamCityNavReachLink>> Across;
	};

	/** Floods a tile again as it is now; one made again or gone, the tiles that link into it as well, whose links to it the
	 *  mesh has made again without their salts changing. */
	void Flood(const IDreamCityNavReachSource& Source, int32 Tile, bool bMadeAgain);
	void Join();

	TArray<FTile> Tiles;
	/** The tiles to flood again, and whether each was made again (or is gone) rather than linked into one that was. */
	TMap<int32, bool> Dirty;
	/** Each tile's tiles that link into it, as last flooded. */
	TMap<int32, TSet<int32>> Into;
	int32 SweptTo = 0;
	bool bSweepAll = true;
	/** How many tiles it still owes a look at before it may know the whole again. */
	int32 SweepOwed = 0;
	bool bWhole = false;
	bool bChangedSinceJoin = true;
	TArray<int32> Labels;
	int32 Pieces = 0;
	int64 Flooded = 0;
	int64 Joined = 0;
};
