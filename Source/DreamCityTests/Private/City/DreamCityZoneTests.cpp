// Copyright DreamMoon. All Rights Reserved.

// Zones laid over a city, with the rules they say: which district a block is, whether it is reserved, built against its
// neighbours, and a lot's height, setbacks, coverage and grammar. A zone is heard where its ring takes a block's or a
// lot's centre in, over the district, and of two that overlap the one with the higher priority is; here they are put in
// a definition by hand, and the level's own are gathered in DreamCityLevelZoneTests.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityLots.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Fixtures/DreamCityLayoutBytes.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityZoneTests
{
	using DreamCity::LotValues::Coverage;
	using DreamCity::LotValues::RearSetback;
	using DreamCity::LotValues::SideSetback;
	using DreamCity::LotValues::StreetSetback;

	bool SameHeights(const TSet<int64>& A, const TSet<int64>& B)
	{
		return A.Num() == B.Num() && A.Includes(B);
	}

	/** Four primary blocks, one to a quarter: the roads cross at the middle. Town grids them into blocks; Old, which no
	 *  Where ever chooses, lays no street in its block and builds low and small. */
	const TCHAR* const QuartersTown = TEXT(R"DCT(city Zoned(Seed = 5)
{
    Boundary = rect(Size = (400m, 300m));

    network {
        Main  = line((-210m, 0m), (210m, 0m), Class = Lane);
        Cross = line((0m, -160m), (0m, 160m), Class = Lane);
        class Lane { Width = 8m; Sidewalk = 2m; }
    }

    district Old {
        Where   = block.x > 500000m;
        Fill    = none;
        Lots    = subdivide(Frontage = 6m .. 9m, MaxDepth = 14m);
        Height  = 6m .. 8m;
        Grammar = OldHouse;
    }

    district Town {
        Fill    = grid(Cell = (60m, 40m), Class = Lane);
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Height  = 10m .. 14m;
        Grammar = Plain;
        %TOWN%
    }
}
)DCT");

	/** The north-east quarter, wholly: its edges lie in the roads, so a block or a lot is in it or is not. */
	const FBox2D NorthEast(FVector2D(200.0, 200.0), FVector2D(20500.0, 15500.0));

	FDreamCityDefinition Compile(FAutomationTestBase& Test, const TCHAR* Town = TEXT(""))
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(FString(QuartersTown).Replace(TEXT("%TOWN%"), Town));
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			Test.AddInfo(Diagnostic.ToString());
		}
		Test.TestFalse(TEXT("the city compiles"), Compiled.HasErrors());
		return Compiled.City;
	}

	FDreamCityZone Zone(const TCHAR* Path, const FBox2D& Box, const int32 Priority = 0)
	{
		FDreamCityZone Made;
		Made.Path = Path;
		Made.Object = Path;
		Made.Priority = Priority;
		Made.Ring = { Box.Min, FVector2D(Box.Max.X, Box.Min.Y), Box.Max, FVector2D(Box.Min.X, Box.Max.Y) };
		return Made;
	}

	bool InNorthEast(const FVector2D& Point)
	{
		return NorthEast.IsInside(Point);
	}

	FVector2D CentreOf(const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point / Lot.Polygon.Num();
		}
		return Sum;
	}

	int32 BlocksIn(const FDreamCityLayout& Layout, const bool bInside)
	{
		int32 Count = 0;
		for (const FDreamCityBlock& Block : Layout.Blocks)
		{
			Count += InNorthEast(Block.Centroid) == bInside ? 1 : 0;
		}
		return Count;
	}

	FDreamCityZone HeightZone(const TCHAR* Path, const double Low, const double High, const int32 Priority = 0)
	{
		FDreamCityZone Made = Zone(Path, NorthEast, Priority);
		Made.Rules.bHeight = true;
		Made.Rules.Height = { Low, High };
		return Made;
	}
}

using namespace DreamCityZoneTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneDistrictTest, "DreamCity.City.Zones.AZoneSetsTheDistrictAndFillOfTheBlocksItCovers",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneDistrictTest::RunTest(const FString& Parameters)
{
	const FDreamCityDefinition Plain = Compile(*this);
	FDreamCityDefinition Zoned = Plain;
	FDreamCityZone OldTown = Zone(TEXT("Zones/OldTown"), NorthEast);
	OldTown.Rules.bDistrict = true;
	OldTown.Rules.District = TEXT("Old");
	Zoned.Zones.Add(OldTown);

	const FDreamCityLayout Before = DreamCity::BuildCity(Plain);
	const FDreamCityLayout After = DreamCity::BuildCity(Zoned);
	if (!TestFalse(TEXT("both build"), Before.HasErrors() || After.HasErrors()))
	{
		return false;
	}
	const FDreamCityId City = DreamCity::CityId(Plain.City);
	const FDreamCityId Old = DreamCity::DistrictId(City, TEXT("Old"));
	const FDreamCityId Town = DreamCity::DistrictId(City, TEXT("Town"));

	int32 Inside = 0;
	int32 Outside = 0;
	for (const FDreamCityLot& Lot : After.Lots)
	{
		if (InNorthEast(CentreOf(Lot)))
		{
			++Inside;
			TestEqual(TEXT("a lot in the zone is Old's"), Lot.District, Old);
		}
		else
		{
			++Outside;
			TestEqual(TEXT("a lot beyond it is Town's"), Lot.District, Town);
		}
	}
	TestTrue(FString::Printf(TEXT("lots in the zone (%d) and beyond it (%d)"), Inside, Outside), Inside > 0 && Outside > 0);
	for (const FDreamCityLot& Lot : Before.Lots)
	{
		TestEqual(TEXT("without the zone every lot is Town's"), Lot.District, Town);
	}

	// Its fill is the zone's district's: Old lays no street, so the quarter is the one block, and Town's grid is cut in
	// the others as it was.
	TestTrue(FString::Printf(TEXT("Town's grid cut the quarter into blocks (%d)"), BlocksIn(Before, true)), BlocksIn(Before, true) > 1);
	TestEqual(TEXT("Old's fill, none, leaves it one"), BlocksIn(After, true), 1);
	TestEqual(TEXT("and the other quarters are as they were"), BlocksIn(After, false), BlocksIn(Before, false));

	// A zone that does not cover the middle of a primary block still moves the blocks it covers out of its district: their
	// lots are cut and zoned as Old's, though the grid that made them was Town's.
	FDreamCityDefinition Small = Plain;
	FBox2D Spot(ForceInit);
	for (const FDreamCityBlock& Block : Before.Blocks)
	{
		if (!InNorthEast(Block.Centroid) && Block.Centroid.X < 0 && Block.Centroid.Y < 0)
		{
			Spot = FBox2D(Block.Centroid - FVector2D(300.0, 300.0), Block.Centroid + FVector2D(300.0, 300.0));
			break;
		}
	}
	if (TestTrue(TEXT("a block of the south-west quarter to cover"), Spot.bIsValid))
	{
		FDreamCityZone Covers = Zone(TEXT("Zones/Spot"), Spot);
		Covers.Rules.bDistrict = true;
		Covers.Rules.District = TEXT("Old");
		Small.Zones.Add(Covers);
		const FDreamCityLayout Moved = DreamCity::BuildCity(Small);
		TestEqual(TEXT("the streets are Town's still"), Moved.Blocks.Num(), Before.Blocks.Num());
		TSet<FDreamCityId> Faces;
		int32 Became = 0;
		for (const FDreamCityLot& Lot : Moved.Lots)
		{
			if (Lot.District == Old)
			{
				++Became;
				Faces.Add(Lot.Face);
			}
		}
		TestTrue(FString::Printf(TEXT("lots of the blocks it covers are Old's (%d), and not all are"), Became), Became > 0 && Became < Moved.Lots.Num());
		for (const FDreamCityId& Face : Faces)
		{
			const int32 Index = Moved.FindBlock(Face);
			TestTrue(TEXT("and they lie in blocks whose centre is under the zone"), Index != INDEX_NONE && Spot.IsInside(Moved.Blocks[Index].Centroid));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneLotRulesTest, "DreamCity.City.Zones.ALotsHeightSetbacksCoverageAndGrammarComeFromTheZoneOverIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneLotRulesTest::RunTest(const FString& Parameters)
{
	const FDreamCityDefinition Plain = Compile(*this);
	FDreamCityDefinition Zoned = Plain;
	FDreamCityZone Tall = Zone(TEXT("Zones/Tall"), NorthEast);
	Tall.Rules.bHeight = true;
	Tall.Rules.Height = { 10000.0, 11000.0 };
	Tall.Rules.bSetback = true;
	Tall.Rules.Setback.Street = { 100.0, 100.0 };
	Tall.Rules.Setback.Sides = { 200.0, 300.0 };
	Tall.Rules.Setback.Rear = { 400.0, 400.0 };
	Tall.Rules.bCoverage = true;
	Tall.Rules.Coverage = { 30.0, 30.0 };
	Tall.Rules.bGrammar = true;
	Tall.Rules.Grammars = { { TEXT("Pinned"), 1.0 } };
	Zoned.Zones.Add(Tall);

	const FDreamCityLayout Before = DreamCity::BuildCity(Plain);
	const FDreamCityLayout After = DreamCity::BuildCity(Zoned);
	if (!TestFalse(TEXT("both build"), Before.HasErrors() || After.HasErrors()))
	{
		return false;
	}
	TestEqual(TEXT("lot rules cut nothing again: the same lots"), After.Lots.Num(), Before.Lots.Num());

	const FDreamCityId Town = DreamCity::DistrictId(DreamCity::CityId(Plain.City), TEXT("Town"));
	TSet<int64> Sides;
	int32 Inside = 0;
	int32 Outside = 0;
	for (int32 Index = 0; Index < After.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = After.Lots[Index];
		TestEqual(TEXT("the district is the same"), Lot.District, Town);
		if (InNorthEast(CentreOf(Lot)))
		{
			++Inside;
			const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
			TestTrue(FString::Printf(TEXT("a lot in the zone is drawn 100 m to 110 m high (%g)"), Height), Height >= 10000.0 && Height < 11000.0);
			TestEqual(TEXT("its street setback"), Lot.Values.FindRef(StreetSetback), 100.0);
			const double Side = Lot.Values.FindRef(SideSetback);
			TestTrue(FString::Printf(TEXT("its sides 2 m to 3 m (%g)"), Side), Side >= 200.0 && Side < 300.0);
			Sides.Add(FMath::RoundToInt64(Side));
			TestEqual(TEXT("its back"), Lot.Values.FindRef(RearSetback), 400.0);
			TestEqual(TEXT("its coverage"), Lot.Values.FindRef(Coverage), 0.3, 1e-9);
			TestEqual(TEXT("its grammar"), Lot.Grammar, FName(TEXT("Pinned")));
		}
		else
		{
			++Outside;
			const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
			TestTrue(FString::Printf(TEXT("a lot beyond it is Town's 10 m to 14 m (%g)"), Height), Height >= 1000.0 && Height < 1400.0);
			TestFalse(TEXT("with no setback"), Lot.Values.Contains(StreetSetback) || Lot.Values.Contains(SideSetback) || Lot.Values.Contains(RearSetback));
			TestFalse(TEXT("and no coverage"), Lot.Values.Contains(Coverage));
			TestEqual(TEXT("and its grammar"), Lot.Grammar, FName(TEXT("Plain")));
			// Exactly as it was without the zone.
			if (Before.Lots.IsValidIndex(Index) && Before.Lots[Index].Id == Lot.Id)
			{
				TestEqual(TEXT("its height is the one it drew before"), Lot.Values.FindRef(DreamCity::LotValues::Height), Before.Lots[Index].Values.FindRef(DreamCity::LotValues::Height));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("lots in the zone (%d) and beyond it (%d)"), Inside, Outside), Inside > 0 && Outside > 0);
	TestTrue(FString::Printf(TEXT("each lot draws its own sides (%d different)"), Sides.Num()), Sides.Num() > 1);

	// A zone that ticks in a grammar and names none leaves its lots without a building.
	FDreamCityDefinition Bare = Plain;
	FDreamCityZone Empty = Zone(TEXT("Zones/Empty"), NorthEast);
	Empty.Rules.bGrammar = true;
	Bare.Zones.Add(Empty);
	for (const FDreamCityLot& Lot : DreamCity::BuildCity(Bare).Lots)
	{
		TestEqual(TEXT("a grammar ticked in with none named: no building in the zone, Town's beyond it"), Lot.Grammar.IsNone(), InNorthEast(CentreOf(Lot)));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneReserveTest, "DreamCity.City.Zones.AZoneReservesTheBlocksInsideAsOpenGroundOrLeavesThemBuilt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneReserveTest::RunTest(const FString& Parameters)
{
	const FDreamCityDefinition Plain = Compile(*this);
	for (const EDreamCityZoneReserve Kind : { EDreamCityZoneReserve::Park, EDreamCityZoneReserve::Plaza, EDreamCityZoneReserve::Square })
	{
		FDreamCityDefinition Zoned = Plain;
		FDreamCityZone Open = Zone(TEXT("Zones/Open"), NorthEast);
		Open.Rules.bReserve = true;
		Open.Rules.Reserve = Kind;
		Zoned.Zones.Add(Open);
		const FDreamCityLayout City = DreamCity::BuildCity(Zoned);
		TestFalse(TEXT("it builds"), City.HasErrors());

		const FName Name = Kind == EDreamCityZoneReserve::Park ? FName(TEXT("Park")) : (Kind == EDreamCityZoneReserve::Plaza ? FName(TEXT("Plaza")) : FName(TEXT("Square")));
		const TArray<FDreamCityOpenArea>& Ground = Kind == EDreamCityZoneReserve::Park ? City.Parks : City.Plazas;
		const TArray<FDreamCityOpenArea>& Other = Kind == EDreamCityZoneReserve::Park ? City.Plazas : City.Parks;
		TestTrue(FString::Printf(TEXT("%s: open ground is drawn (%d)"), *Name.ToString(), Ground.Num()), Ground.Num() > 0);
		TestEqual(TEXT("and none of the other kind"), Other.Num(), 0);
		TSet<FDreamCityId> Blocks;
		for (const FDreamCityOpenArea& Area : Ground)
		{
			Blocks.Add(Area.Block);
			const int32 Index = City.FindBlock(Area.Block);
			TestTrue(TEXT("each lies in a block of the zone"), Index != INDEX_NONE && InNorthEast(City.Blocks[Index].Centroid));
		}
		TestEqual(TEXT("every block of the zone is reserved"), Blocks.Num(), BlocksIn(City, true));
		int32 Reserved = 0;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			const bool bReserved = Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0;
			Reserved += bReserved ? 1 : 0;
			TestEqual(TEXT("only the zone's blocks hold reserved lots, whose grammar is the kind"), bReserved, InNorthEast(CentreOf(Lot)) && Lot.Grammar == Name);
		}
		TestTrue(FString::Printf(TEXT("%s: lots reserved whole (%d)"), *Name.ToString(), Reserved), Reserved >= Blocks.Num());
	}

	// "Not reserved" leaves the district's own reservations out of the zone.
	const FDreamCityDefinition Reserving = Compile(*this, TEXT("Reserve = { Park: 100% };"));
	const FDreamCityLayout Parks = DreamCity::BuildCity(Reserving);
	TestEqual(TEXT("Town reserves all of its blocks"), Parks.Parks.Num() > 0, true);
	FDreamCityDefinition Kept = Reserving;
	FDreamCityZone Unreserved = Zone(TEXT("Zones/Built"), NorthEast);
	Unreserved.Rules.bReserve = true;
	Unreserved.Rules.Reserve = EDreamCityZoneReserve::None;
	Kept.Zones.Add(Unreserved);
	const FDreamCityLayout Mixed = DreamCity::BuildCity(Kept);
	for (const FDreamCityOpenArea& Area : Mixed.Parks)
	{
		const int32 Index = Mixed.FindBlock(Area.Block);
		TestTrue(TEXT("no park lies in the zone"), Index != INDEX_NONE && !InNorthEast(Mixed.Blocks[Index].Centroid));
	}
	int32 BuiltLots = 0;
	for (const FDreamCityLot& Lot : Mixed.Lots)
	{
		if (InNorthEast(CentreOf(Lot)))
		{
			BuiltLots += Lot.Values.Contains(DreamCity::LotValues::Reserved) ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("its lots are built (%d)"), BuiltLots), BuiltLots > 0);
	TestTrue(TEXT("and the other quarters are parks"), Mixed.Parks.Num() > 0 && Mixed.Parks.Num() < Parks.Parks.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZonePartyTest, "DreamCity.City.Zones.AZoneBuildsItsLotsAgainstEachOtherOrApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZonePartyTest::RunTest(const FString& Parameters)
{
	const auto SharedWalls = [](const FDreamCityLayout& City, const bool bInside)
	{
		int32 Count = 0;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			if (InNorthEast(CentreOf(Lot)) == bInside)
			{
				for (const FDreamCityLotEdge& Edge : Lot.Edges)
				{
					Count += Edge.Party.IsValid() ? 1 : 0;
				}
			}
		}
		return Count;
	};
	const FDreamCityDefinition Shared = Compile(*this, TEXT("Party = Shared;"));
	FDreamCityDefinition Apart = Shared;
	FDreamCityZone Detached = Zone(TEXT("Zones/Detached"), NorthEast);
	Detached.Rules.bParty = true;
	Detached.Rules.Party = EDreamCityZoneParty::None;
	Apart.Zones.Add(Detached);
	const FDreamCityLayout Before = DreamCity::BuildCity(Shared);
	const FDreamCityLayout After = DreamCity::BuildCity(Apart);
	TestTrue(FString::Printf(TEXT("Town builds against its neighbours (%d, %d)"), SharedWalls(Before, true), SharedWalls(Before, false)), SharedWalls(Before, true) > 0 && SharedWalls(Before, false) > 0);
	TestEqual(TEXT("a zone saying None stands every building apart"), SharedWalls(After, true), 0);
	TestEqual(TEXT("and leaves the other quarters as they were"), SharedWalls(After, false), SharedWalls(Before, false));

	// And the other way round.
	const FDreamCityDefinition Alone = Compile(*this);
	FDreamCityDefinition Together = Alone;
	FDreamCityZone Terraces = Zone(TEXT("Zones/Terraces"), NorthEast);
	Terraces.Rules.bParty = true;
	Together.Zones.Add(Terraces);
	const FDreamCityLayout Joined = DreamCity::BuildCity(Together);
	TestEqual(TEXT("Town builds apart"), SharedWalls(DreamCity::BuildCity(Alone), true), 0);
	TestTrue(TEXT("and a zone saying Shared builds the lots in it against each other"), SharedWalls(Joined, true) > 0 && SharedWalls(Joined, false) == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZonePriorityTest, "DreamCity.City.Zones.OverlappingZonesAreHeardByPriorityAndThenByPath",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZonePriorityTest::RunTest(const FString& Parameters)
{
	const FDreamCityDefinition Plain = Compile(*this);
	const auto HeightsIn = [](const FDreamCityLayout& City)
	{
		TSet<int64> Heights;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			if (InNorthEast(CentreOf(Lot)))
			{
				Heights.Add(FMath::RoundToInt64(Lot.Values.FindRef(DreamCity::LotValues::Height)));
			}
		}
		return Heights;
	};
	const auto Build = [&Plain](std::initializer_list<FDreamCityZone> Zones)
	{
		FDreamCityDefinition Definition = Plain;
		Definition.Zones = Zones;
		return DreamCity::BuildCity(Definition);
	};

	// The higher priority is heard, whichever is listed first.
	TSet<int64> Low = HeightsIn(Build({ HeightZone(TEXT("Zones/A"), 20000, 20000, 1), HeightZone(TEXT("Zones/B"), 30000, 30000, 0) }));
	TestTrue(TEXT("priority 1 over priority 0"), Low.Num() == 1 && Low.Contains(20000));
	TSet<int64> Same = HeightsIn(Build({ HeightZone(TEXT("Zones/B"), 30000, 30000, 0), HeightZone(TEXT("Zones/A"), 20000, 20000, 1) }));
	TestTrue(TEXT("whichever is listed first"), SameHeights(Same, Low));

	// Of equal priority the later by path is heard, and listing them the other way changes nothing.
	TSet<int64> ByPath = HeightsIn(Build({ HeightZone(TEXT("Zones/A"), 20000, 20000), HeightZone(TEXT("Zones/B"), 30000, 30000) }));
	TestTrue(TEXT("Zones/B over Zones/A"), ByPath.Num() == 1 && ByPath.Contains(30000));
	TestTrue(TEXT("however they are listed"), SameHeights(HeightsIn(Build({ HeightZone(TEXT("Zones/B"), 30000, 30000), HeightZone(TEXT("Zones/A"), 20000, 20000) })), ByPath));
	TestTrue(TEXT("a path that goes on from another is the later"), HeightsIn(Build({ HeightZone(TEXT("Zones/Z"), 20000, 20000), HeightZone(TEXT("Zones/Z/A"), 30000, 30000) })).Contains(30000));

	// And at equal path, by the actor's own name.
	FDreamCityZone First = HeightZone(TEXT("Zones/Same"), 20000, 20000);
	First.Object = TEXT("Level.ZoneActor_1");
	FDreamCityZone Second = HeightZone(TEXT("Zones/Same"), 30000, 30000);
	Second.Object = TEXT("Level.ZoneActor_2");
	TSet<int64> ByName = HeightsIn(Build({ First, Second }));
	TestTrue(TEXT("ZoneActor_2 over ZoneActor_1"), ByName.Num() == 1 && ByName.Contains(30000));

	// Each rule is heard on its own: the zone that wins the height need not win the grammar.
	FDreamCityZone Grammar = Zone(TEXT("Zones/Grammar"), NorthEast, 0);
	Grammar.Rules.bGrammar = true;
	Grammar.Rules.Grammars = { { TEXT("Pinned"), 1.0 } };
	const FDreamCityLayout Both = Build({ HeightZone(TEXT("Zones/Height"), 20000, 20000, 5), Grammar });
	int32 Seen = 0;
	for (const FDreamCityLot& Lot : Both.Lots)
	{
		if (InNorthEast(CentreOf(Lot)))
		{
			++Seen;
			TestEqual(TEXT("the height of the zone with the priority"), Lot.Values.FindRef(DreamCity::LotValues::Height), 20000.0);
			TestEqual(TEXT("the grammar of the one that says it"), Lot.Grammar, FName(TEXT("Pinned")));
		}
	}
	TestTrue(TEXT("lots in the overlap"), Seen > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneIgnoredTest, "DreamCity.City.Zones.AZoneNamingNoDistrictOfTheCityOrSayingNothingChangesNothing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneIgnoredTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	const FDreamCityDefinition Plain = Compile(*this);
	const uint64 Wanted = LayoutHash(DreamCity::BuildCity(Plain));

	FDreamCityDefinition Strangers = Plain;
	FDreamCityZone Unknown = HeightZone(TEXT("Zones/Unknown"), 20000, 20000);
	Unknown.Rules.bDistrict = true;
	Unknown.Rules.District = TEXT("Nowhere");
	Strangers.Zones.Add(Unknown);
	FDreamCityZone Silent = Zone(TEXT("Zones/Silent"), NorthEast);
	Strangers.Zones.Add(Silent);
	FDreamCityZone Thin = HeightZone(TEXT("Zones/Thin"), 20000, 20000);
	Thin.Ring.SetNum(2);
	Strangers.Zones.Add(Thin);
	TestEqual(TEXT("a zone naming a district the city lacks, one that ticks nothing in and one with no area are not heard"), LayoutHash(DreamCity::BuildCity(Strangers)), Wanted);

	FDreamCityDefinition Heard = Plain;
	Heard.Zones.Add(HeightZone(TEXT("Zones/Tall"), 20000, 20000));
	TestTrue(TEXT("one that says something is"), LayoutHash(DreamCity::BuildCity(Heard)) != Wanted);
	Heard.Zones.Reset();
	TestEqual(TEXT("and with it taken away the city is exactly what it was"), LayoutHash(DreamCity::BuildCity(Heard)), Wanted);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneDeterminismTest, "DreamCity.City.Zones.ACityWithZonesIsTheSameCityEveryTime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneDeterminismTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	FDreamCityDefinition Definition = Compile(*this, TEXT("Party = Shared;"));
	FDreamCityZone Old = Zone(TEXT("Zones/Old"), NorthEast);
	Old.Rules.bDistrict = true;
	Old.Rules.District = TEXT("Old");
	FDreamCityZone Tall = HeightZone(TEXT("Zones/Tall"), 9000, 12000, 2);
	Tall.Rules.bSetback = true;
	Tall.Rules.Setback.Sides = { 100, 300 };
	Tall.Rules.bCoverage = true;
	FDreamCityZone Garden = Zone(TEXT("Zones/Garden"), FBox2D(FVector2D(-20500.0, -15500.0), FVector2D(-200.0, -200.0)));
	Garden.Rules.bReserve = true;
	Garden.Rules.bParty = true;
	Garden.Rules.Party = EDreamCityZoneParty::None;
	Definition.Zones = { Old, Tall, Garden };

	const uint64 Hash = LayoutHash(DreamCity::BuildCity(Definition));
	TestEqual(TEXT("built again"), LayoutHash(DreamCity::BuildCity(Definition)), Hash);
	Definition.Zones = { Garden, Tall, Old };
	TestEqual(TEXT("and with the zones listed the other way round"), LayoutHash(DreamCity::BuildCity(Definition)), Hash);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZonePatchTest, "DreamCity.City.Zones.AZoneOverAPatchworkBlockOrItsPatchesNamesTheirDistrict",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZonePatchTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;
	// The twin towns' south-east quarter is a patchwork of dense and sparse patches, 200 m by 150 m.
	const FBox2D Quarter(FVector2D(20100.0, -2000.0), FVector2D(41000.0, 14900.0));
	const FDreamCityDefinition Plain = TwinTowns();
	const FDreamCityLayout Before = DreamCity::BuildCity(Plain);
	const uint64 Wanted = LayoutHash(Before);
	const FDreamCityId City = DreamCity::CityId(Plain.City);
	const auto LotsOf = [&Quarter](const FDreamCityLayout& Layout, const FDreamCityId& District)
	{
		int32 Count = 0;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			Count += Lot.District == District && Quarter.IsInside(CentreOf(Lot)) ? 1 : 0;
		}
		return Count;
	};
	TestTrue(TEXT("the quarter's patches are dense or sparse"), LotsOf(Before, DreamCity::DistrictId(City, Plain.Districts[DenseDistrict].Name)) > 0
		&& LotsOf(Before, DreamCity::DistrictId(City, Plain.Districts[SparseDistrict].Name)) > 0);

	// A zone that names the district the block already is leaves its patches to choose.
	FDreamCityDefinition Named = Plain;
	FDreamCityZone Itself = Zone(TEXT("Zones/Quarter"), Quarter);
	Itself.Rules.bDistrict = true;
	Itself.Rules.District = Plain.Districts[QuarterDistrict].Name;
	Named.Zones.Add(Itself);
	TestEqual(TEXT("naming the patchwork district itself changes nothing"), LayoutHash(DreamCity::BuildCity(Named)), Wanted);

	// One that names another takes the block, and the patchwork with it.
	FDreamCityDefinition Taken = Plain;
	FDreamCityZone Whole = Zone(TEXT("Zones/Whole"), Quarter);
	Whole.Rules.bDistrict = true;
	Whole.Rules.District = Plain.Districts[NewDistrict].Name;
	Taken.Zones.Add(Whole);
	const FDreamCityLayout Replaced = DreamCity::BuildCity(Taken);
	TestEqual(TEXT("the new town takes the quarter: no dense patch"), LotsOf(Replaced, DreamCity::DistrictId(City, Plain.Districts[DenseDistrict].Name)), 0);
	TestTrue(TEXT("and its lots are the new town's"), LotsOf(Replaced, DreamCity::DistrictId(City, Plain.Districts[NewDistrict].Name)) > 0);

	// Over the east half only, the patches whose sites lie there are the new town's and the others still choose.
	FDreamCityDefinition Partly = Plain;
	FDreamCityZone East = Zone(TEXT("Zones/East"), FBox2D(FVector2D(32000.0, -2000.0), FVector2D(41000.0, 14900.0)));
	East.Rules.bDistrict = true;
	East.Rules.District = Plain.Districts[NewDistrict].Name;
	Partly.Zones.Add(East);
	const FDreamCityLayout Split = DreamCity::BuildCity(Partly);
	TestTrue(TEXT("patches in the east half are the new town's"), LotsOf(Split, DreamCity::DistrictId(City, Plain.Districts[NewDistrict].Name)) > 0);
	TestTrue(TEXT("the others are dense or sparse as they were"), LotsOf(Split, DreamCity::DistrictId(City, Plain.Districts[DenseDistrict].Name))
		+ LotsOf(Split, DreamCity::DistrictId(City, Plain.Districts[SparseDistrict].Name)) > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneCacheTest, "DreamCity.City.Zones.AZoneEditCutsAndLaysOutAgainOnlyWhatItChanges",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneCacheTest::RunTest(const FString& Parameters)
{
	const FDreamCityDefinition Plain = Compile(*this, TEXT("Party = Shared;"));
	FDreamCityLotCache Lots;
	FDreamCityLayoutCache Layouts;
	const auto Build = [&Lots, &Layouts](const FDreamCityDefinition& Definition)
	{
		return DreamCity::BuildCity(Definition, nullptr, nullptr, nullptr, &Lots, &Layouts);
	};
	Build(Plain);
	TestTrue(TEXT("the first build lays the city out and cuts its blocks"), Layouts.LayoutsMade > 0 && Lots.Cut > 0);

	// A height changes no road and no block's rules: nothing is laid out or cut again.
	FDreamCityDefinition Edited = Plain;
	Edited.Zones.Add(HeightZone(TEXT("Zones/Tall"), 20000, 20000));
	Build(Edited);
	TestEqual(TEXT("a zone saying a height: no road network fused again"), Layouts.NetworksMade, 0);
	TestEqual(TEXT("no layout made again"), Layouts.LayoutsMade, 0);
	TestEqual(TEXT("no block cut again"), Lots.Cut, 0);
	Edited.Zones[0].Rules.Height = { 30000, 40000 };
	Build(Edited);
	TestEqual(TEXT("another height: no layout made again"), Layouts.LayoutsMade, 0);
	TestEqual(TEXT("no block cut again"), Lots.Cut, 0);

	// Whether its lots are built against each other changes how the blocks it covers are cut, and those alone.
	Edited.Zones[0].Rules.bParty = true;
	Edited.Zones[0].Rules.Party = EDreamCityZoneParty::None;
	Build(Edited);
	TestEqual(TEXT("a party rule: no layout made again"), Layouts.LayoutsMade, 0);
	TestTrue(FString::Printf(TEXT("the blocks of the zone are cut again (%d) and the others are not (%d kept)"), Lots.Cut, Lots.Kept), Lots.Cut > 0 && Lots.Kept > 0);

	// A district changes the fill that laid its blocks' streets.
	Edited.Zones[0].Rules.bDistrict = true;
	Edited.Zones[0].Rules.District = TEXT("Old");
	Build(Edited);
	TestTrue(FString::Printf(TEXT("a district: the streets are laid again (%d)"), Layouts.LayoutsMade), Layouts.LayoutsMade > 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
