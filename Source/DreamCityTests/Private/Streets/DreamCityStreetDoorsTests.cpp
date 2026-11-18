// Copyright DreamMoon. All Rights Reserved.

// The doors along a street (DreamCityDoors.h): each side of each road counts the doors met to it, by what they open into --
// a shop, a home -- and its garages' driveways, to 100 m of its street line; a door taken away changes its own side and
// nothing else; the asset keeps the counts, and a street profile reads them on the side its scope is on.

#include "DreamCityData.h"
#include "DreamCityDoors.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStreetDoorsTests
{
	using namespace DreamCityTests;

	/** A road along X, Y = 0, shops north of it and homes south, each building set back 5 m with a door and a garage's door
	 *  on its front -- none where lot.no_door says -- and a garage's door on its back facing away from any street. The road's
	 *  profile marks each sidewalk with a post where its side has shops' doors, else a tag. */
	FFileTable Files()
	{
		FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Doors.dct"), TEXT(R"DCT(import "@dreamcity/grammars/Garage.dcg";

city Doors(Seed = 3)
{
    Boundary = rect(Size = (200m, 80m), Center = (0m, 0m));
    network {
        Main = line((-110m, 0m), (110m, 0m), Class = Road);
        class Road { Width = 10m; Sidewalk = 3m; Profile = Marks; }
    }
    district North {
        Where   = block.y > 0m;
        Fill    = none;
        Lots    = subdivide(Frontage = 18m .. 22m, MaxDepth = 25m);
        Grammar = Garage;
        Use     = Shop;
    }
    district South {
        Where   = else;
        Fill    = none;
        Lots    = subdivide(Frontage = 18m .. 22m, MaxDepth = 25m);
        Grammar = Garage;
        Use     = Home;
    }
}
)DCT"));
		Files.Texts.Add(TEXT("Lib/grammars/Garage.dcg"), TEXT(R"DCG(grammar Garage(Kit = "@dreamcity/kits/Garage")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m) comp(Faces) { Front: Front  Back: Back }
    Front -> FrontDoor Garage
    FrontDoor when lot.no_door > 0 -> nil
    FrontDoor -> point("door", Place = 0.25)
    Garage -> point("drive", Place = 0.75)
    Back -> point("drive", Place = 0.5)
}

profile Marks(Kit = "@dreamcity/kits/Garage")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) when road.shop_doors > 0 -> split(Y) "[ShopMark]*"
    Walk -> split(Y) "[HomeMark]*"
    ShopMark(Size = 5m, Scalable) -> mesh(Kit.Post, Fit = Center)
    HomeMark(Size = 5m, Scalable) -> mesh(Kit.Tag, Fit = Center)
}
)DCG"));
		Files.Texts.Add(TEXT("Lib/kits/Garage.dck"), TEXT(R"DCK(kit "@dreamcity/kits/Garage"
{
    Post { Size = (20cm, 20cm, 100cm); }
    Tag  { Size = (20cm, 20cm, 50cm); }
}
)DCK"));
		return Files;
	}

	FDreamCityCompiledCity CompileDoors(FAutomationTestBase& Test)
	{
		const FFileTable Table = Files();
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Doors.dct"), SmallSources(Table));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	double MiddleY(const FDreamCityLot& Lot)
	{
		double Sum = 0.0;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point.Y / Lot.Polygon.Num();
		}
		return Sum;
	}

	/** The side of the road whose street line lies north of it, or south: a road may run either way along its line. */
	const FDreamCityStreetDoors* SideOf(const FDreamCityLayout& Layout, const bool bNorth)
	{
		for (const FDreamCityStreetDoors& Side : Layout.StreetDoors)
		{
			const int32 SubEdge = Layout.Network.FindSubEdge(Side.Road);
			if (!Layout.Streets.Roads.IsValidIndex(SubEdge))
			{
				continue;
			}
			const FDreamCityRoadStrip& Walk = Side.bRight ? Layout.Streets.Roads[SubEdge].RightSidewalk : Layout.Streets.Roads[SubEdge].LeftSidewalk;
			const TArray<FVector>& Line = Side.bRight ? Walk.Right : Walk.Left;
			if (!Line.IsEmpty() && (Line[0].Y > 0.0) == bNorth)
			{
				return &Side;
			}
		}
		return nullptr;
	}
}

using namespace DreamCityStreetDoorsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetDoorsCountTest, "DreamCity.Streets.Doors.EachSideOfAStreetCountsTheDoorsMetToIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetDoorsCountTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = CompileDoors(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	// By hand: each door and garage that meets the street, on the side its way meets it -- north of the road the shops',
	// south the homes'.
	int32 NorthDoors = 0;
	int32 SouthDoors = 0;
	int32 NorthDrives = 0;
	int32 SouthDrives = 0;
	for (const FDreamCityConnection& Connection : Layout.Connections)
	{
		if (Connection.bConnected)
		{
			const bool bNorth = Connection.StreetLine.Y > 0.0;
			int32& Count = Connection.Kind == EDreamCityConnectionKind::Vehicle ? (bNorth ? NorthDrives : SouthDrives) : (bNorth ? NorthDoors : SouthDoors);
			++Count;
		}
	}
	if (!TestEqual(TEXT("the road's two sides"), Layout.StreetDoors.Num(), 2))
	{
		return false;
	}
	const FDreamCityStreetDoors* North = SideOf(Layout, true);
	const FDreamCityStreetDoors* South = SideOf(Layout, false);
	if (!TestTrue(TEXT("a side north of the road and one south"), North && South && North != South))
	{
		return false;
	}
	TestTrue(TEXT("each found by its road and side"), DreamCity::Doors::Along(Layout.StreetDoors, North->Road, North->bRight) == North
		&& DreamCity::Doors::Along(Layout.StreetDoors, South->Road, South->bRight) == South);
	TestTrue(FString::Printf(TEXT("doors both sides (%d north, %d south)"), NorthDoors, SouthDoors), NorthDoors >= 6 && SouthDoors >= 6);
	TestEqual(TEXT("each door that meets the north side a shop's"), North->Shop, NorthDoors);
	TestEqual(TEXT("no home's"), North->Home, 0);
	TestEqual(TEXT("each that meets the south side a home's"), South->Home, SouthDoors);
	TestEqual(TEXT("no shop's"), South->Shop, 0);
	TestEqual(TEXT("nothing else"), North->Other + South->Other, 0);
	TestEqual(TEXT("the garages that meet the north side"), North->Drives, NorthDrives);
	TestEqual(TEXT("and the south"), South->Drives, SouthDrives);
	int32 Lots = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		Lots += Lot.Polygon.Num() >= 3 ? 1 : 0;
	}
	TestTrue(TEXT("none of the garages at the back, which face away"), North->Drives + South->Drives <= Lots);
	// Its street line: the sidewalk's outer edge, the length of the road within the city.
	TestTrue(FString::Printf(TEXT("its street line as long as the road (%.0f cm)"), North->Length), North->Length > 18000.0 && North->Length < 22500.0);
	TestTrue(TEXT("to 100 m of it"), FMath::IsNearlyEqual(North->Per100m(North->Shop), North->Shop * 10000.0 / North->Length));

	// The asset keeps them, found as the layout's are.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCityStreetDoors* Kept = Data->DoorsAlong(North->Road, North->bRight);
	TestTrue(TEXT("the asset keeps each side's doors"), Data->StreetDoors.Num() == 2 && Kept && Kept->Shop == North->Shop && Kept->Drives == North->Drives);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetDoorsLocalTest, "DreamCity.Streets.Doors.ADoorTakenAwayChangesOnlyTheSideItMet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetDoorsLocalTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = CompileDoors(*this);
	const FDreamCityBuiltCity Before = DreamCity::Project::BuildCity(City);
	// A lot north of the road, its front door taken away.
	const FDreamCityLot* Shut = Before.Layout.Lots.FindByPredicate([](const FDreamCityLot& Lot) { return MiddleY(Lot) > 0.0; });
	if (!TestNotNull(TEXT("a lot north of the road"), Shut) || !TestEqual(TEXT("the road's two sides"), Before.Layout.StreetDoors.Num(), 2))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityOverrides> Overrides(NewObject<UDreamCityOverrides>(GetTransientPackage()));
	Overrides->FindOrAddLot(Shut->Id).Values.Add(TEXT("no_door"), 1.0);
	const FDreamCityBuiltCity After = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides.Get());
	const FDreamCityStreetDoors* NorthWas = SideOf(Before.Layout, true);
	const FDreamCityStreetDoors* NorthIs = SideOf(After.Layout, true);
	const FDreamCityStreetDoors* SouthWas = SideOf(Before.Layout, false);
	const FDreamCityStreetDoors* SouthIs = SideOf(After.Layout, false);
	if (!TestTrue(TEXT("both sides, before and after"), NorthWas && NorthIs && SouthWas && SouthIs))
	{
		return false;
	}
	TestEqual(TEXT("its side has one shop's door fewer"), NorthIs->Shop, NorthWas->Shop - 1);
	TestTrue(TEXT("and the rest of it as it was"), NorthIs->Home == NorthWas->Home && NorthIs->Other == NorthWas->Other && NorthIs->Drives == NorthWas->Drives
		&& NorthIs->Length == NorthWas->Length);
	TestTrue(TEXT("the other side as it was, to the bit"), SouthIs->Shop == SouthWas->Shop && SouthIs->Home == SouthWas->Home && SouthIs->Other == SouthWas->Other
		&& SouthIs->Drives == SouthWas->Drives && SouthIs->Length == SouthWas->Length);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetDoorsProfileTest, "DreamCity.Streets.Doors.AProfileReadsTheDoorsOfTheSideItsScopeIsOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetDoorsProfileTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = CompileDoors(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 ShopsNorth = 0;
	int32 ShopsSouth = 0;
	int32 HomesNorth = 0;
	int32 HomesSouth = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.Source != EDreamCityDressingSource::Street)
		{
			continue;
		}
		for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
		{
			const bool bNorth = Piece.Transform.GetLocation().Y > 0.0;
			if (Piece.Slot == TEXT("Post"))
			{
				(bNorth ? ShopsNorth : ShopsSouth) += 1;
			}
			else if (Piece.Slot == TEXT("Tag"))
			{
				(bNorth ? HomesNorth : HomesSouth) += 1;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the sidewalk on the shops' side reads their doors (%d)"), ShopsNorth), ShopsNorth >= 1);
	TestEqual(TEXT("the other reads none"), ShopsSouth, 0);
	TestTrue(FString::Printf(TEXT("and is marked as homes' (%d)"), HomesSouth), HomesSouth >= 1);
	TestEqual(TEXT("which the shops' side is not"), HomesNorth, 0);
	return true;
}

#endif
