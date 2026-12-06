// Copyright DreamMoon. All Rights Reserved.

// Named streets (Layout.md, Named streets): the parent edges one name runs along. A road drawn by hand is a street of its own;
// the roads the fills laid run on into each other where they meet end to end, of one class, the straightest way on, turning
// no more than 30 degrees. A street's identity is its anchor's, so moving a road or adding a dead end keeps every street.

#include "DreamCityLayout.h"
#include "DreamCityNamedStreets.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNamedStreetTests
{
	using namespace DreamCityTests;

	/** A road as a fill lays it: no source of its own, its parent edge named for the test. */
	FDreamCityRoad FillRoad(const FStringView Name, const TConstArrayView<FVector2D> PointsInMetres, const FName Class = TEXT("Local"))
	{
		FDreamCityRoad Road = MakeRoad(Name, PointsInMetres, 8.0, 2.0, false, 0, Class);
		Road.Source = FGuid();
		Road.ParentEdge = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("test fill")).Text(FString(Name)).Build();
		return Road;
	}

	FDreamCityId FillOf(const FStringView Name)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("test fill")).Text(FString(Name)).Build();
	}

	/** The test town with a fill's line across its two lower-left blocks, at y = 50 m: west of V1 and east of it. */
	FDreamCityLayoutInput TownWithALine()
	{
		FDreamCityLayoutInput Input = TownInput();
		Input.Roads.Add(FillRoad(TEXT("West"), { FVector2D(0.0, 50.0), FVector2D(100.0, 50.0) }));
		Input.Roads.Add(FillRoad(TEXT("East"), { FVector2D(100.0, 50.0), FVector2D(200.0, 50.0) }));
		return Input;
	}

	/** The street a parent edge belongs to, by the parent edge's identity. */
	const FDreamCityNamedStreet* StreetWith(const FDreamCityLayout& Layout, const TArray<FDreamCityNamedStreet>& Streets, const FDreamCityId& Parent)
	{
		const int32 Index = Layout.Network.FindParentEdge(Parent);
		const int32 Street = DreamCity::NamedStreets::StreetOf(Streets, Index);
		return Streets.IsValidIndex(Street) ? &Streets[Street] : nullptr;
	}

	FDreamCityId StreetIdOf(const FDreamCityId& Anchor)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Street).Id(Anchor).Build();
	}
}

namespace DreamCityNamedStreetTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamedStreetsGridTest, "DreamCity.NamedStreets.AFillsLineRunsOnAcrossTheRoadItCrossesAsOneStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamedStreetsGridTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout Layout = RunLayout(*this, TownWithALine());
	const TArray<FDreamCityNamedStreet> Streets = DreamCity::NamedStreets::Chain(Layout.Network);
	const FDreamCityNamedStreet* West = StreetWith(Layout, Streets, FillOf(TEXT("West")));
	const FDreamCityNamedStreet* East = StreetWith(Layout, Streets, FillOf(TEXT("East")));
	if (!TestNotNull(TEXT("the line west of V1 is a street's"), West) || !TestNotNull(TEXT("and east of it"), East))
	{
		return false;
	}
	TestEqual(TEXT("one street, across V1"), West->Id, East->Id);
	TestEqual(TEXT("of two parent edges"), West->Parents.Num(), 2);
	TestFalse(TEXT("laid by a fill"), West->bDrawn);
	TestEqual(TEXT("known by the smaller of them"), West->Anchor, FMath::Min(FillOf(TEXT("West")), FillOf(TEXT("East"))));
	TestEqual(TEXT("its identity is its anchor's"), West->Id, StreetIdOf(West->Anchor));
	TestTrue(TEXT("it starts at the end nearer the city's origin"), West->Start.Equals(FVector2D(0.0, 5000.0), 1.0));
	TestEqual(TEXT("and runs west to east"), Layout.Network.ParentEdges[West->Parents[0]].Id, FillOf(TEXT("West")));
	TestTrue(TEXT("200 m long"), FMath::IsNearlyEqual(West->Length, 20000.0, 1.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamedStreetsDrawnTest, "DreamCity.NamedStreets.ARoadDrawnByHandIsAStreetOfItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamedStreetsDrawnTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownWithALine();
	// A fill's road going on straight from the end of H0, beyond the town's east edge.
	Input.Roads.Add(FillRoad(TEXT("Beyond"), { FVector2D(320.0, 0.0), FVector2D(400.0, 0.0) }, TEXT("Collector")));
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	const TArray<FDreamCityNamedStreet> Streets = DreamCity::NamedStreets::Chain(Layout.Network);
	for (const TCHAR* Name : { TEXT("H0"), TEXT("H1"), TEXT("H2"), TEXT("V0"), TEXT("V1"), TEXT("V2"), TEXT("V3") })
	{
		const FDreamCityNamedStreet* Street = StreetWith(Layout, Streets, ParentOf(Name));
		if (!TestNotNull(FString::Printf(TEXT("%s is a street's"), Name), Street))
		{
			continue;
		}
		TestTrue(FString::Printf(TEXT("%s is drawn by hand"), Name), Street->bDrawn);
		TestEqual(FString::Printf(TEXT("%s is a street of its own"), Name), Street->Parents.Num(), 1);
		TestEqual(FString::Printf(TEXT("%s: its identity is its road's"), Name), Street->Id, StreetIdOf(ParentOf(Name)));
	}
	const FDreamCityNamedStreet* Beyond = StreetWith(Layout, Streets, FillOf(TEXT("Beyond")));
	TestTrue(TEXT("a fill's road going on from one drawn by hand is a street of its own"), Beyond && Beyond->Parents.Num() == 1 && !Beyond->bDrawn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamedStreetsBreakTest, "DreamCity.NamedStreets.AStreetEndsWhereItsClassChangesOrItTurnsMoreThan30Degrees",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamedStreetsBreakTest::RunTest(const FString& Parameters)
{
	// Three lines from V1 into the block east of it, each going on from one west of V1: of another class; turning 40 degrees;
	// turning 20 degrees.
	const auto Run = [this](const FName EastClass, const double Degrees)
	{
		FDreamCityLayoutInput Input = TownInput();
		Input.Roads.Add(FillRoad(TEXT("West"), { FVector2D(0.0, 50.0), FVector2D(100.0, 50.0) }));
		const double Rise = 40.0 * FMath::Tan(FMath::DegreesToRadians(Degrees));
		Input.Roads.Add(FillRoad(TEXT("East"), { FVector2D(100.0, 50.0), FVector2D(140.0, 50.0 + Rise) }, EastClass));
		const FDreamCityLayout Layout = RunLayout(*this, Input);
		const TArray<FDreamCityNamedStreet> Streets = DreamCity::NamedStreets::Chain(Layout.Network);
		const FDreamCityNamedStreet* West = StreetWith(Layout, Streets, FillOf(TEXT("West")));
		const FDreamCityNamedStreet* East = StreetWith(Layout, Streets, FillOf(TEXT("East")));
		return West && East && West->Id == East->Id;
	};
	TestFalse(TEXT("of another class, the street ends"), Run(TEXT("Lane"), 0.0));
	TestFalse(TEXT("turning 40 degrees, it ends"), Run(TEXT("Local"), 40.0));
	TestTrue(TEXT("turning 20 degrees, it runs on"), Run(TEXT("Local"), 20.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamedStreetsThreeTest, "DreamCity.NamedStreets.AtAJunctionOfThreeTheStraightestPairRunsOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamedStreetsThreeTest::RunTest(const FString& Parameters)
{
	FDreamCityLayoutInput Input = TownInput();
	// In the lower-left block: a line from V0 to its middle, and two going on from there, one straight, one turning 20 degrees.
	Input.Roads.Add(FillRoad(TEXT("In"), { FVector2D(0.0, 50.0), FVector2D(50.0, 50.0) }));
	Input.Roads.Add(FillRoad(TEXT("Straight"), { FVector2D(50.0, 50.0), FVector2D(100.0, 50.0) }));
	Input.Roads.Add(FillRoad(TEXT("Bent"), { FVector2D(50.0, 50.0), FVector2D(80.0, 50.0 + 30.0 * FMath::Tan(FMath::DegreesToRadians(20.0))) }));
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	const TArray<FDreamCityNamedStreet> Streets = DreamCity::NamedStreets::Chain(Layout.Network);
	const FDreamCityNamedStreet* In = StreetWith(Layout, Streets, FillOf(TEXT("In")));
	const FDreamCityNamedStreet* Straight = StreetWith(Layout, Streets, FillOf(TEXT("Straight")));
	const FDreamCityNamedStreet* Bent = StreetWith(Layout, Streets, FillOf(TEXT("Bent")));
	if (!TestTrue(TEXT("all three are streets'"), In && Straight && Bent))
	{
		return false;
	}
	TestEqual(TEXT("the straight way on runs on"), In->Id, Straight->Id);
	TestNotEqual(TEXT("the bent one is a street of its own"), In->Id, Bent->Id);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamedStreetsKeptTest, "DreamCity.NamedStreets.MovingADrawnRoadOrAddingADeadEndKeepsEveryStreetsIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamedStreetsKeptTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayoutInput Input = TownWithALine();
	const FDreamCityLayout Before = RunLayout(*this, Input);
	const TArray<FDreamCityNamedStreet> Was = DreamCity::NamedStreets::Chain(Before.Network);

	FDreamCityLayoutInput Edited = Input;
	// V1 dragged 3 m east where it crosses H1, and a dead end off H2.
	FDreamCityRoad* V1 = FindRoad(Edited, TEXT("V1"));
	if (!TestNotNull(TEXT("the town has V1"), V1))
	{
		return false;
	}
	V1->Points[1].X += 300.0;
	Edited.Roads.Add(FillRoad(TEXT("DeadEnd"), { FVector2D(250.0, 200.0), FVector2D(250.0, 170.0) }));
	const FDreamCityLayout After = RunLayout(*this, Edited);
	const TArray<FDreamCityNamedStreet> Now = DreamCity::NamedStreets::Chain(After.Network);
	for (const FDreamCityNamedStreet& Street : Was)
	{
		TestTrue(FString::Printf(TEXT("street %s is still there"), *Street.Id.ToString()),
			Now.ContainsByPredicate([&Street](const FDreamCityNamedStreet& Other) { return Other.Id == Street.Id && Other.Parents.Num() == Street.Parents.Num(); }));
	}
	TestEqual(TEXT("and the dead end is one more"), Now.Num(), Was.Num() + 1);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
