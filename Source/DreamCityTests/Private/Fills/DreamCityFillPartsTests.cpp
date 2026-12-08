// Copyright DreamMoon. All Rights Reserved.

// A fill's frame in a block round a hole and in a block of several parts: a ring of roads round a square in the block -- a
// hole -- grown from 60 m to 80 m moves no grid street away from it, turns none and renames none, nor reshapes any lot there
// or renames one but along a street it breaks in two, whichever junction has the smallest identity and whether the grid
// follows the ring or the block's own roads; and each part of a block apart from
// the rest has a frame of its own, its outline, anchor and identity, and a grid laid in it.

#include "DreamCityBlocks.h"
#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFills.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadNetwork.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFillPartsTests
{
	/** The ring's centre, off the block's, cm. */
	const FVector2D RingCentre(2000.0, 1000.0);

	/** A square of 620 by 540 m with a ring of roads named Name, Radius m across its middle, lying loose in it, filled with a
	 *  grid of 60 m cells along the block's roads, or turned to follow the ring. */
	FString Source(const FString& Name, const double Radius, const bool bFollow)
	{
		return FString::Printf(TEXT(R"DCT(
city Plaza(Seed = 7)
{
    Boundary = polygon((-300m, -260m), (320m, -260m), (320m, 280m), (-300m, 280m));

    network {
        %s = circle(Radius = %.0fm, Center = (20m, 10m), Segments = 48, Class = Collector);
        class Collector { Width = 14m; Sidewalk = 4m; Priority = 2; }
        class Local     { Width = 8m;  Sidewalk = 2m; Priority = 1; }
    }

    district Core {
        Fill = grid(Cell = (60m, 60m)%s, Class = Local);
        Lots = whole;
    }
}
)DCT"), *Name, Radius, bFollow ? TEXT(", Turn = follow(Collector)") : TEXT(""));
	}

	/** The grid's streets wholly beyond Beyond cm of the ring's centre, by identity, each its two ends to the centimetre: where
	 *  it runs. The junctions along it are where the streets crossing it, some running on near the ring, meet it. */
	TMap<FDreamCityId, TArray<FIntPoint>> FarStreets(const FDreamCityLayout& City, const double Beyond)
	{
		TMap<FDreamCityId, TArray<FIntPoint>> Streets;
		TSet<FDreamCityId> Near;
		for (const FDreamCitySubEdge& Edge : City.Network.SubEdges)
		{
			if (Edge.Class != TEXT("Local"))
			{
				continue;
			}
			TArray<FIntPoint>& Points = Streets.FindOrAdd(Edge.Parent);
			for (const FVector& Point : Edge.Points)
			{
				Points.Add(FIntPoint(FMath::RoundToInt32(Point.X), FMath::RoundToInt32(Point.Y)));
				if (FVector2D::Distance(FVector2D(Point), RingCentre) <= Beyond)
				{
					Near.Add(Edge.Parent);
				}
			}
		}
		for (const FDreamCityId& Id : Near)
		{
			Streets.Remove(Id);
		}
		for (TPair<FDreamCityId, TArray<FIntPoint>>& Street : Streets)
		{
			Street.Value.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
			Street.Value = { Street.Value[0], Street.Value.Last() };
		}
		return Streets;
	}

	/** The lots wholly beyond Beyond cm of the ring's centre, by identity, each its corners to the centimetre, sorted. */
	TMap<FDreamCityId, TArray<FIntPoint>> FarLots(const FDreamCityLayout& City, const double Beyond)
	{
		TMap<FDreamCityId, TArray<FIntPoint>> Lots;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			TArray<FIntPoint> Corners;
			bool bFar = true;
			for (const FVector2D& Point : Lot.Polygon)
			{
				Corners.Add(FIntPoint(FMath::RoundToInt32(Point.X), FMath::RoundToInt32(Point.Y)));
				bFar &= FVector2D::Distance(Point, RingCentre) > Beyond;
			}
			if (bFar)
			{
				// In order of place, not of the outline: a lot renamed may begin its outline at another corner.
				Corners.Sort([](const FIntPoint& A, const FIntPoint& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
				Lots.Add(Lot.Id, MoveTemp(Corners));
			}
		}
		return Lots;
	}

	bool Build(FAutomationTestBase& Test, const FString& Text, FDreamCityLayout& OutCity)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Text);
		if (Compiled.HasErrors())
		{
			for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
			{
				Test.AddError(Diagnostic.ToString());
			}
			return false;
		}
		OutCity = DreamCity::BuildCity(Compiled.City);
		return !OutCity.HasErrors();
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillHoleGrowsTest, "DreamCity.Fills.AGridRoundARingGrownLargerKeepsItsStreetsAwayFromIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillHoleGrowsTest::RunTest(const FString& Parameters)
{
	// The ring under several names, so its junction is the smallest identity round the block under some of them: there the
	// grid counted from it once, and shifted and renamed as it grew.
	int32 Compared = 0;
	for (const TCHAR* Name : { TEXT("Ring"), TEXT("Plaza"), TEXT("Circus"), TEXT("Rotary"), TEXT("Hub"), TEXT("Round") })
	{
		for (const bool bFollow : { false, true })
		{
			FDreamCityLayout Small;
			FDreamCityLayout Large;
			if (!TestTrue(FString::Printf(TEXT("%s (%s) builds at 60 m"), Name, bFollow ? TEXT("following it") : TEXT("along the block")), Build(*this, Source(Name, 60.0, bFollow), Small))
				|| !TestTrue(FString::Printf(TEXT("%s (%s) builds at 80 m"), Name, bFollow ? TEXT("following it") : TEXT("along the block")), Build(*this, Source(Name, 80.0, bFollow), Large)))
			{
				return false;
			}
			// Beyond the larger ring and a cell more: no street there is cut by either.
			const double Beyond = 8000.0 + 6000.0 + 1100.0;
			const TMap<FDreamCityId, TArray<FIntPoint>> Before = FarStreets(Small, Beyond);
			const TMap<FDreamCityId, TArray<FIntPoint>> After = FarStreets(Large, Beyond);
			TestTrue(FString::Printf(TEXT("%s (%s): the grid lays streets far from the ring (%d)"), Name, bFollow ? TEXT("following it") : TEXT("along the block"), Before.Num()),
				Before.Num() >= 6);
			int32 Same = 0;
			for (const TPair<FDreamCityId, TArray<FIntPoint>>& Street : Before)
			{
				const TArray<FIntPoint>* Again = After.Find(Street.Key);
				Same += Again && *Again == Street.Value ? 1 : 0;
				if (!(Again && *Again == Street.Value))
				{
					AddInfo(FString::Printf(TEXT("%s: %s %s, from (%d, %d) to (%d, %d)"), Name, *Street.Key.ToString(), Again ? TEXT("moved") : TEXT("gone"),
						Street.Value[0].X, Street.Value[0].Y, Street.Value.Last().X, Street.Value.Last().Y));
				}
			}
			TestEqual(FString::Printf(TEXT("%s (%s): every street far from the ring is where it was, by the same name"), Name, bFollow ? TEXT("following it") : TEXT("along the block")),
				Same, Before.Num());
			TestEqual(FString::Printf(TEXT("%s (%s): and no other is laid there"), Name, bFollow ? TEXT("following it") : TEXT("along the block")), After.Num(), Before.Num());

			// And every lot there, of the same shape; by the same name, but for one along a street the larger ring breaks in two,
			// whose far half -- a street of its own now -- has a name of its own, and so the lots along it: the lines it only
			// grazes are laid on beyond it, and the streets it cuts keep their names beyond it.
			const TMap<FDreamCityId, TArray<FIntPoint>> LotsBefore = FarLots(Small, Beyond);
			const TMap<FDreamCityId, TArray<FIntPoint>> LotsAfter = FarLots(Large, Beyond);
			TestTrue(FString::Printf(TEXT("%s (%s): lots far from the ring (%d)"), Name, bFollow ? TEXT("following it") : TEXT("along the block"), LotsBefore.Num()),
				LotsBefore.Num() >= 20);
			TSet<FDreamCityId> OldNames;
			for (const FDreamCitySubEdge& Edge : Small.Network.SubEdges)
			{
				OldNames.Add(Edge.Parent);
			}
			// Whether a lot lies along a street the larger ring broke off: a corner of it within a street's reach of one whose
			// name is new.
			const auto AlongANewStreet = [&Large, &OldNames](const TArray<FIntPoint>& Corners)
			{
				for (const FDreamCitySubEdge& Edge : Large.Network.SubEdges)
				{
					if (Edge.Class != TEXT("Local") || OldNames.Contains(Edge.Parent))
					{
						continue;
					}
					for (int32 Index = 1; Index < Edge.Points.Num(); ++Index)
					{
						const FVector2D A(Edge.Points[Index - 1]);
						const FVector2D B(Edge.Points[Index]);
						for (const FIntPoint& Corner : Corners)
						{
							const FVector2D Point(Corner.X, Corner.Y);
							const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, B - A) / FMath::Max((B - A).SizeSquared(), 1.0), 0.0, 1.0);
							if (FVector2D::Distance(Point, A + (B - A) * T) < 700.0)
							{
								return true;
							}
						}
					}
				}
				return false;
			};
			TSet<TArray<FIntPoint>> ShapesAfter;
			for (const TPair<FDreamCityId, TArray<FIntPoint>>& Lot : LotsAfter)
			{
				ShapesAfter.Add(Lot.Value);
			}
			int32 SameShapes = 0;
			int32 SameNames = 0;
			int32 Renamed = 0;
			for (const TPair<FDreamCityId, TArray<FIntPoint>>& Lot : LotsBefore)
			{
				const TArray<FIntPoint>* Again = LotsAfter.Find(Lot.Key);
				const bool bShape = ShapesAfter.Contains(Lot.Value);
				SameShapes += bShape ? 1 : 0;
				if (Again && *Again == Lot.Value)
				{
					++SameNames;
				}
				else if (bShape && AlongANewStreet(Lot.Value))
				{
					++Renamed;
				}
				else
				{
					AddInfo(FString::Printf(TEXT("%s: lot %s %s, at (%d, %d)"), Name, *Lot.Key.ToString(), bShape ? TEXT("renamed") : TEXT("reshaped or gone"), Lot.Value[0].X, Lot.Value[0].Y));
				}
			}
			AddInfo(FString::Printf(TEXT("%s (%s): of %d lots far from the ring, %d keep their names, %d are renamed with the street broken off beside them"),
				Name, bFollow ? TEXT("following it") : TEXT("along the block"), LotsBefore.Num(), SameNames, Renamed));
			TestEqual(FString::Printf(TEXT("%s (%s): every lot far from the ring is of the shape it was"), Name, bFollow ? TEXT("following it") : TEXT("along the block")),
				SameShapes, LotsBefore.Num());
			TestEqual(FString::Printf(TEXT("%s (%s): and no other lies there"), Name, bFollow ? TEXT("following it") : TEXT("along the block")), LotsAfter.Num(), LotsBefore.Num());
			TestEqual(FString::Printf(TEXT("%s (%s): each keeps its name, or is renamed with the street broken off beside it"), Name, bFollow ? TEXT("following it") : TEXT("along the block")),
				SameNames + Renamed, LotsBefore.Num());
			TestTrue(FString::Printf(TEXT("%s (%s): most keep their names (%d of %d)"), Name, bFollow ? TEXT("following it") : TEXT("along the block"), SameNames, LotsBefore.Num()),
				SameNames * 4 >= LotsBefore.Num() * 3);
			++Compared;
		}
	}
	return Compared == 12;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFillPartsFrameTest, "DreamCity.Fills.EachPartOfABlockHasAFrameOfItsOwnAndAGridLaidInIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFillPartsFrameTest::RunTest(const FString& Parameters)
{
	// Two squares of roads 100 m across, 100 m apart: two blocks, taken together as the two parts of one, as the union leaves a
	// block its roads pinch in two.
	TArray<FDreamCityRoad> Roads;
	for (int32 Square = 0; Square < 2; ++Square)
	{
		const double X = Square * 20000.0;
		const FVector2D Corners[4] = { FVector2D(X, 0), FVector2D(X + 10000.0, 0), FVector2D(X + 10000.0, 10000.0), FVector2D(X, 10000.0) };
		for (int32 Side = 0; Side < 4; ++Side)
		{
			FDreamCityRoad& Road = Roads.AddDefaulted_GetRef();
			Road.ParentEdge = FDreamCityId(EDreamCityIdKind::Edge, 0xA0 + Square * 4 + Side);
			Road.Points = { FVector(Corners[Side], 0.0), FVector(Corners[(Side + 1) % 4], 0.0) };
			Road.Class = TEXT("Local");
			Road.Width = 800.0;
			Road.Sidewalk = 200.0;
		}
	}
	const FDreamCityNetwork Network = DreamCity::BuildRoadNetwork(Roads, FDreamCityNetworkSettings()).Network;
	const FDreamCityBlocksResult Blocks = DreamCity::FindBlocks(Network);
	if (!TestEqual(TEXT("two blocks"), Blocks.Blocks.Num(), 2))
	{
		return false;
	}
	FDreamCityBlock Both = Blocks.Blocks[0];
	const FDreamCityBlock& Other = Blocks.Blocks[1];
	Both.Shape.Append(Other.Shape);
	Both.Sides.Append(Other.Sides);
	Both.Area += Other.Area;
	const FDreamCityId District(EDreamCityIdKind::District, 0xD157);
	const FDreamCityFillFrame First = DreamCity::FillFrameOf(Network, Both, District, 5, false, 0);
	const FDreamCityFillFrame Second = DreamCity::FillFrameOf(Network, Both, District, 5, false, 1);
	const FDreamCityFillFrame Alone = DreamCity::FillFrameOf(Network, Blocks.Blocks[0], District, 5, false);

	const auto Within = [](const FDreamCityArea& Shape, const FVector2D& Point)
	{
		const FBox2D Box(Shape.Outer.Points);
		return Box.ExpandBy(1.0).IsInside(Point);
	};
	TestTrue(TEXT("the first part's outline its own"), First.Polygon == Both.Shape[0].Outer.Points);
	TestTrue(TEXT("the second part's its own"), Second.Polygon == Both.Shape[1].Outer.Points);
	TestTrue(TEXT("each part's anchor on its own outline"), Within(Both.Shape[0], First.Anchor) && Within(Both.Shape[1], Second.Anchor));
	TestEqual(TEXT("the first part keeps the block's identity"), First.Face, Both.Id);
	TestTrue(TEXT("the second is a face of its own"), Second.Face != Both.Id);
	TestTrue(TEXT("with a seed of its own"), Second.Seed != First.Seed);
	TestTrue(TEXT("the first part counted as the block alone would be"), First.Anchor.Equals(Alone.Anchor, 0.01) && First.Axis.Equals(Alone.Axis, 1e-9));
	TestTrue(TEXT("each asked at its own outline's centre"), First.Centroid.Equals(FBox2D(Both.Shape[0].Outer.Points).GetCenter(), 1.0)
		&& Second.Centroid.Equals(FBox2D(Both.Shape[1].Outer.Points).GetCenter(), 1.0));

	// A grid laid in each part: its streets in that part alone, none named as the other's.
	FDreamCityGridSettings Grid;
	Grid.Cell = FVector2D(3000.0, 3000.0);
	Grid.Class = TEXT("Local");
	const FDreamCityFillResult InFirst = FillGrid(First, Grid);
	const FDreamCityFillResult InSecond = FillGrid(Second, Grid);
	TestTrue(FString::Printf(TEXT("the first part takes streets (%d)"), InFirst.Roads.Num()), InFirst.Roads.Num() >= 2);
	TestTrue(FString::Printf(TEXT("the second does too (%d)"), InSecond.Roads.Num()), InSecond.Roads.Num() >= 2);
	bool bOwn = true;
	TSet<FDreamCityId> Names;
	for (const FDreamCityFillRoad& Road : InFirst.Roads)
	{
		Names.Add(Road.ParentEdge);
		for (const FVector2D& Point : Road.Points)
		{
			bOwn &= Within(Both.Shape[0], Point);
		}
	}
	for (const FDreamCityFillRoad& Road : InSecond.Roads)
	{
		bOwn &= !Names.Contains(Road.ParentEdge);
		for (const FVector2D& Point : Road.Points)
		{
			bOwn &= Within(Both.Shape[1], Point);
		}
	}
	TestTrue(TEXT("each part's streets in it alone, under names of their own"), bOwn);
	return true;
}

}

#endif // WITH_DEV_AUTOMATION_TESTS
