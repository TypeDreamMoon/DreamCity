// Copyright DreamMoon. All Rights Reserved.

// What of a navigation mesh joins what (FDreamCityNavReach), over a mesh of a test's own: two platforms no way joins, apart;
// a lift between them, one; a tile made again without its bridge, apart again, and nothing said of it until it is flooded;
// a tile streamed in that joins two, never said to part them before it is worked out; and the work spread over updates.

#include "DreamCityNavReach.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNavReachTests
{
	/** A mesh of tiles in a row, each a few polygons, joined as a test says: a polygon's reference its tile, index and salt. */
	class FRow final : public IDreamCityNavReachSource
	{
	public:
		struct FTileOf
		{
			bool bThere = true;
			uint32 Salt = 1;
			int32 Polys = 4;
			/** Each polygon's links, to its tile's or another's. */
			TArray<TArray<FDreamCityNavReachLink>> Links;
		};
		TArray<FTileOf> Row;

		explicit FRow(const int32 Count)
		{
			Row.SetNum(Count);
			for (FTileOf& Tile : Row)
			{
				Tile.Links.SetNum(Tile.Polys);
				// Within a tile, its polygons a chain.
				for (int32 Poly = 0; Poly + 1 < Tile.Polys; ++Poly)
				{
					Tile.Links[Poly].Add({ INDEX_NONE, 0, Poly + 1 });
					Tile.Links[Poly + 1].Add({ INDEX_NONE, 0, Poly });
				}
			}
			for (int32 Tile = 0; Tile < Count; ++Tile)
			{
				for (TArray<FDreamCityNavReachLink>& Links : Row[Tile].Links)
				{
					for (FDreamCityNavReachLink& Link : Links)
					{
						Link.Tile = Link.Tile == INDEX_NONE ? Tile : Link.Tile;
						Link.Salt = Row[Tile].Salt;
					}
				}
			}
		}

		/** Joins tile A's last polygon to tile B's first, both ways -- as the mesh links the edge two tiles share. */
		void Join(const int32 A, const int32 B)
		{
			Row[A].Links.Last().Add({ B, Row[B].Salt, 0 });
			Row[B].Links[0].Add({ A, Row[A].Salt, Row[A].Polys - 1 });
		}

		/** Parts tile A from tile B, as a tile made again with no edge to the other. */
		void Part(const int32 A, const int32 B)
		{
			for (TArray<FDreamCityNavReachLink>& Links : Row[A].Links)
			{
				Links.RemoveAll([B](const FDreamCityNavReachLink& Link) { return Link.Tile == B; });
			}
			for (TArray<FDreamCityNavReachLink>& Links : Row[B].Links)
			{
				Links.RemoveAll([A](const FDreamCityNavReachLink& Link) { return Link.Tile == A; });
			}
		}

		/** A tile made again: a new salt, the links into it from beside it made again with it. */
		void MakeAgain(const int32 Tile)
		{
			++Row[Tile].Salt;
			for (FTileOf& Other : Row)
			{
				for (TArray<FDreamCityNavReachLink>& Links : Other.Links)
				{
					for (FDreamCityNavReachLink& Link : Links)
					{
						Link.Salt = Link.Tile == Tile ? Row[Tile].Salt : Link.Salt;
					}
				}
			}
		}

		NavNodeRef Ref(const int32 Tile, const int32 Poly) const
		{
			return (static_cast<NavNodeRef>(Row[Tile].Salt) << 40) | (static_cast<NavNodeRef>(Tile) << 16) | static_cast<NavNodeRef>(Poly);
		}

		virtual int32 MaxTiles() const override { return Row.Num(); }

		virtual bool TileAt(const int32 Tile, uint32& OutSalt, int32& OutPolys) const override
		{
			if (!Row.IsValidIndex(Tile) || !Row[Tile].bThere)
			{
				return false;
			}
			OutSalt = Row[Tile].Salt;
			OutPolys = Row[Tile].Polys;
			return true;
		}

		virtual void LinksOf(const int32 Tile, const int32 Poly, TArray<FDreamCityNavReachLink>& Out) const override
		{
			Out.Append(Row[Tile].Links[Poly]);
		}

		virtual bool Decode(const NavNodeRef Ref, int32& OutTile, int32& OutPoly, uint32& OutSalt) const override
		{
			OutSalt = static_cast<uint32>(Ref >> 40);
			OutTile = static_cast<int32>((Ref >> 16) & 0xffffff);
			OutPoly = static_cast<int32>(Ref & 0xffff);
			return Row.IsValidIndex(OutTile);
		}
	};

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavReachTest, "DreamCity.Navigation.Reach.TwoPiecesNoWayJoinsAreApartAndNothingIsSaidUntilWorkedOut",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavReachTest::RunTest(const FString& Parameters)
	{
		// Six tiles: 0-1-2 one platform, 3-4-5 another.
		FRow Mesh(6);
		Mesh.Join(0, 1);
		Mesh.Join(1, 2);
		Mesh.Join(3, 4);
		Mesh.Join(4, 5);
		FDreamCityNavReach Reach;
		TestTrue(TEXT("nothing known before it is worked out: maybe"), Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3)));
		TestTrue(TEXT("worked out whole"), Reach.Update(Mesh, 100));
		TestEqual(TEXT("two pieces"), Reach.NumPieces(), 2);
		TestFalse(TEXT("apart: no way"), Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3)));
		TestTrue(TEXT("on one platform, from end to end: maybe"), Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(2, 3)));

		// A lift from the one to the other: a link one way, from tile 2's last polygon to tile 3's first, its tile made again.
		Mesh.Row[2].Links.Last().Add({ 3, Mesh.Row[3].Salt, 0 });
		Mesh.MakeAgain(2);
		Reach.Changed();
		TestTrue(TEXT("told of a change: maybe, until worked out"), Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3)));
		Reach.Update(Mesh, 100);
		TestTrue(TEXT("a lift between them: one piece"), Reach.NumPieces() == 1 && Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3)));

		// Tile 3 made again with no way onto it from the lift, told of by nobody: apart again once the sweep finds it. A polygon
		// of it as it is now, of its new salt, is none it has flooded: nothing said of it until then.
		Mesh.Part(2, 3);
		Mesh.MakeAgain(3);
		TestEqual(TEXT("a polygon of the tile made again, before it is flooded: nothing said"), Reach.PieceOf(Mesh, Mesh.Ref(3, 1)), static_cast<int32>(INDEX_NONE));
		Reach.Update(Mesh, 100);
		TestFalse(TEXT("made again with no way onto it, found by the sweep untold: apart again"), Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3)));

		// A tile streamed in that joins the two, told of: never said to part them before it is worked out, one tile an update.
		Mesh.Row.AddDefaulted();
		FRow::FTileOf& Bridge = Mesh.Row.Last();
		Bridge.Links.SetNum(Bridge.Polys);
		for (TArray<FDreamCityNavReachLink>& Links : Bridge.Links)
		{
			Links.Add({ 6, Bridge.Salt, 0 });
		}
		Mesh.Join(2, 6);
		Mesh.Join(6, 3);
		Reach.Changed();
		int32 Updates = 0;
		bool bSaidApart = false;
		while (!Reach.Update(Mesh, 1) && Updates < 50)
		{
			++Updates;
			bSaidApart |= !Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3));
		}
		TestTrue(TEXT("worked out a tile an update, over more than one"), Updates > 1);
		TestFalse(TEXT("never said apart while it was worked out"), bSaidApart);
		TestTrue(TEXT("joined through the tile streamed in"), Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3)) && Reach.NumPieces() == 1);

		// Told of a change it does not know the place of, looking at two tiles an update: nothing said until it has looked at all
		// seven, whatever it finds.
		Reach.Changed();
		int32 Looks = 0;
		bool bSaidBeforeAll = false;
		while (!Reach.Update(Mesh, 100, 1, 2) && Looks < 50)
		{
			++Looks;
			bSaidBeforeAll |= Reach.IsWhole();
		}
		TestTrue(TEXT("looked at two tiles an update: whole after the fourth, not before"), Looks == 3 && !bSaidBeforeAll);

		// The bridge streamed out: apart again; and a polygon of the tile gone says nothing.
		const NavNodeRef OnBridge = Mesh.Ref(6, 0);
		Mesh.Row[6].bThere = false;
		Mesh.Part(2, 6);
		Mesh.Part(6, 3);
		Reach.Changed();
		Reach.Update(Mesh, 100);
		TestFalse(TEXT("the bridge gone: apart"), Reach.MayReach(Mesh, Mesh.Ref(0, 0), Mesh.Ref(5, 3)));
		TestEqual(TEXT("a polygon of a tile gone: nothing said"), Reach.PieceOf(Mesh, OnBridge), static_cast<int32>(INDEX_NONE));
		TestTrue(TEXT("its work counted"), Reach.NumFlooded() > 6 && Reach.NumJoined() >= 4);
		return true;
	}
}

#endif
