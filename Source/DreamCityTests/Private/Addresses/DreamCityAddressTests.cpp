// Copyright DreamMoon. All Rights Reserved.

// The addresses of a city's doors (City.md, Addresses): a door s along its street on the odd side numbered 2 * floor(s / Step)
// + 1, on the even side + 2, so the numbers of lots wider than a step leave numbers between them; a door whose number a door
// before it on its side has takes the next, and where that is had too, the number shared, 12-1 after 12. A corner lot's doors
// are numbered on each street they meet; a lot with no door by its front, and one reaching no street shares the number of the
// nearest that has one. A door taken away leaves the others' numbers as they were. Four doors sharing a number are said.

#include "DreamCityAddresses.h"
#include "DreamCityConnections.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAddressTests
{
	using namespace DreamCityTests;

	const TCHAR* const CityFile = TEXT("Cities/Numbered.dct");

	/**
	 * A road along X, Y = 0, from x = -110 m to 110 m -- its ends as far from the origin, so it starts at its west end and its
	 * left is north -- 10 m of carriageway and 3 m of sidewalk each side; lots both sides, each building set back 5 m with a
	 * door in the middle of each face on a street; the street named Main Road from table Plain, whose Numbers are Numbers.
	 * Roads more, Lots and Grammar the city's own where given.
	 */
	FFileTable Files(const TCHAR* Numbers, const TCHAR* Roads = TEXT(""), const TCHAR* Lots = TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"),
		const TCHAR* Grammar = TEXT("Doors"), const TCHAR* Names = TEXT("Names = Plain;"))
	{
		FFileTable Files;
		Files.Texts.Add(CityFile, FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Doors.dcg";

city Numbered(Seed = 3)
{
    %s
    Boundary = rect(Size = (200m, 80m), Center = (0m, 0m));
    network {
        Main = line((-110m, 0m), (110m, 0m), Class = Road);
        %s
        class Road { Width = 10m; Sidewalk = 3m; }
    }
    district All {
        Fill    = none;
        Lots    = %s;
        Grammar = %s;
    }
}
)DCT"), Names, Roads, Lots, Grammar));
		Files.Texts.Add(TEXT("Lib/grammars/Doors.dcg"), FString::Printf(TEXT(R"DCG(grammar Doors(Kit = "@dreamcity/kits/Doors")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m) comp(Faces) { Front: Front }
    Front -> point("door", Place = 0.5)
}

grammar Blind(Kit = "@dreamcity/kits/Doors")
{
    Lot   -> setback(5m, 1m, 1m) extrude(6m)
}

names Plain
{
    Stems = { "Main", "Cross" };
    Formats { Road = "{stem} Road"; }
    Numbers { %s }
}
)DCG"), Numbers));
		Files.Texts.Add(TEXT("Lib/kits/Doors.dck"), TEXT(R"DCK(kit "@dreamcity/kits/Doors"
{
    Post { Size = (20cm, 20cm, 100cm); }
}
)DCK"));
		return Files;
	}

	struct FNumbered
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
	};

	FNumbered Build(FAutomationTestBase& Test, const FFileTable& Table)
	{
		FNumbered Out;
		Out.City = DreamCity::Project::CompileCity(CityFile, SmallSources(Table));
		for (const FDreamCityDiagnostic& Diagnostic : Out.City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (!Out.City.HasErrors())
		{
			Out.Built = DreamCity::Project::BuildCity(Out.City);
		}
		return Out;
	}

	/** The street of the main road: the one starting on Y = 0, west of the origin. */
	int32 MainStreet(const FDreamCityLayout& Layout)
	{
		for (int32 Index = 0; Index < Layout.NamedStreets.Num(); ++Index)
		{
			const FDreamCityNamedStreet& Street = Layout.NamedStreets[Index];
			if (FMath::Abs(Street.Start.Y) < 1.0 && Street.Start.X < -5000.0)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	FString StreetsOf(const FDreamCityLayout& Layout)
	{
		return FString::JoinBy(Layout.NamedStreets, TEXT("; "), [](const FDreamCityNamedStreet& Each)
		{
			return FString::Printf(TEXT("%s \"%s\" from (%.1f, %.1f) m, %.1f m"), *Each.Class.ToString(), *Each.Name, Each.Start.X / 100.0, Each.Start.Y / 100.0, Each.Length / 100.0);
		});
	}

	/** An address as it is written for a message: 12, or 12-1. */
	FString Written(const FDreamCityAddress& Address)
	{
		return Address.Sub > 0 ? FString::Printf(TEXT("%d-%d"), Address.Number, Address.Sub) : FString::FromInt(Address.Number);
	}

	/** The addresses of doors on Street, in order along it. */
	TArray<const FDreamCityAddress*> DoorsAlong(const FDreamCityLayout& Layout, const int32 Street)
	{
		TArray<const FDreamCityAddress*> Out;
		for (const FDreamCityAddress& Address : Layout.Addresses)
		{
			if (Address.Street == Street && Address.Connection != INDEX_NONE)
			{
				Out.Add(&Address);
			}
		}
		Out.Sort([](const FDreamCityAddress& A, const FDreamCityAddress& B) { return A.Along < B.Along; });
		return Out;
	}
}

using namespace DreamCityTests;
using namespace DreamCityAddressTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressDistanceTest, "DreamCity.Addresses.Numbers.ADoorIsNumberedByHowFarAlongItsStreetItIsOddOnOneSideEvenOnTheOther",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressDistanceTest::RunTest(const FString& Parameters)
{
	const FNumbered Numbered = Build(*this, Files(TEXT("Odd = Left; Step = 10m;")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout& Layout = Numbered.Built.Layout;
	const int32 Main = MainStreet(Layout);
	if (!TestTrue(FString::Printf(TEXT("the main road is a street, starting at its west end (%s)"), *StreetsOf(Layout)), Main != INDEX_NONE))
	{
		return false;
	}
	TestEqual(TEXT("numbered as its table says"), Layout.NamedStreets[Main].Numbering.Table, FName(TEXT("Plain")));

	// Every door meeting the street has an address; north odd, south even; its number its place along the street.
	int32 Doors = 0;
	for (const FDreamCityConnection& Connection : Layout.Connections)
	{
		Doors += Connection.Kind == EDreamCityConnectionKind::Foot && Connection.bConnected ? 1 : 0;
	}
	const TArray<const FDreamCityAddress*> Along = DoorsAlong(Layout, Main);
	TestTrue(FString::Printf(TEXT("an address for every door meeting a street (%d doors, %d addresses)"), Doors, Along.Num()), Doors >= 16 && Along.Num() == Doors);
	int32 Wrong = 0;
	int32 Skipped = 0;
	TMap<bool, int32> Last;
	for (const FDreamCityAddress* Address : Along)
	{
		const FDreamCityConnection& Door = Layout.Connections[Address->Connection];
		const bool bNorth = Door.From.Y > 0.0;
		const int32 Want = 2 * FMath::FloorToInt32(Address->Along / 1000.0) + (bNorth ? 1 : 2);
		if (Address->Number != Want || Address->Sub != 0 || Address->bOdd != bNorth)
		{
			++Wrong;
			AddInfo(FString::Printf(TEXT("the door %.1f m along, %s, numbered %s, not %d"), Address->Along / 100.0, bNorth ? TEXT("north") : TEXT("south"), *Written(*Address), Want));
		}
		// Lots wider than a step leave numbers between them.
		if (const int32* Before = Last.Find(bNorth))
		{
			Skipped += Address->Number - *Before > 2 ? 1 : 0;
		}
		Last.Add(bNorth, Address->Number);
	}
	TestEqual(TEXT("each door numbered by how far along it is, odd on its left"), Wrong, 0);
	TestTrue(FString::Printf(TEXT("numbers no door has between lots wider than a step (%d)"), Skipped), Skipped > 0);

	// Each lot's address is its door's.
	int32 Lots = 0;
	int32 Own = 0;
	for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Layout.Lots[Index];
		if (!Layout.Addresses.IsValidIndex(Lot.Address))
		{
			continue;
		}
		++Lots;
		const FDreamCityAddress& Address = Layout.Addresses[Lot.Address];
		Own += Address.Lot == Lot.Id && (Address.Connection == INDEX_NONE || Layout.Connections[Address.Connection].Lot == Lot.Id) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("each lot with a door has an address (%d), its own (%d)"), Lots, Own), Lots >= 16 && Own == Lots);

	// The same where the city names no table: 10 m a pair of numbers, the odd on the left.
	const FNumbered Plain = Build(*this, Files(TEXT("Odd = Left; Step = 10m;"), TEXT(""), TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"), TEXT("Doors"), TEXT("")));
	if (!Plain.City.HasErrors())
	{
		const int32 Street = MainStreet(Plain.Built.Layout);
		TestTrue(TEXT("a city naming no table numbers its streets the same"), Street != INDEX_NONE && Plain.Built.Layout.NamedStreets[Street].Numbering.Table.IsNone()
			&& Plain.Built.Layout.Addresses.Num() == Layout.Addresses.Num());
		bool bSame = Plain.Built.Layout.Addresses.Num() == Layout.Addresses.Num();
		for (int32 Index = 0; bSame && Index < Layout.Addresses.Num(); ++Index)
		{
			bSame = Plain.Built.Layout.Addresses[Index].Number == Layout.Addresses[Index].Number && Plain.Built.Layout.Addresses[Index].Id == Layout.Addresses[Index].Id;
		}
		TestTrue(TEXT("with the same numbers"), bSame);
	}

	// Odd on the right where the table says.
	const FNumbered Right = Build(*this, Files(TEXT("Odd = Right; Step = 10m;")));
	if (!Right.City.HasErrors())
	{
		const int32 Street = MainStreet(Right.Built.Layout);
		int32 South = 0;
		int32 Odd = 0;
		for (const FDreamCityAddress* Address : DoorsAlong(Right.Built.Layout, Street))
		{
			const bool bSouth = Right.Built.Layout.Connections[Address->Connection].From.Y < 0.0;
			South += bSouth ? 1 : 0;
			Odd += bSouth == Address->bOdd ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("Odd = Right numbers the south side odd (%d of %d doors as they should be)"), Odd, DoorsAlong(Right.Built.Layout, Street).Num()),
			South > 0 && Odd == DoorsAlong(Right.Built.Layout, Street).Num());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressShareTest, "DreamCity.Addresses.Numbers.ADoorInAStepADoorBeforeItHasTakesTheNextNumberNoDoorStandsAtElseSharesTheLast",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressShareTest::RunTest(const FString& Parameters)
{
	// 50 m a pair of numbers, with lots 18 m to 22 m wide: two or three doors to a step on each side.
	const FNumbered Numbered = Build(*this, Files(TEXT("Odd = Left; Step = 50m;")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout& Layout = Numbered.Built.Layout;
	const int32 Main = MainStreet(Layout);
	const TArray<const FDreamCityAddress*> Along = DoorsAlong(Layout, Main);
	TSet<FString> Seen;
	int32 Twice = 0;
	int32 Next = 0;
	int32 Shared = 0;
	int32 Wrong = 0;
	TMap<bool, TPair<int32, int32>> Last;
	for (const FDreamCityAddress* Address : Along)
	{
		const bool bNorth = Layout.Connections[Address->Connection].From.Y > 0.0;
		const FString Key = FString::Printf(TEXT("%d-%d"), Address->Number, Address->Sub);
		Twice += Seen.Contains(Key) ? 1 : 0;
		Seen.Add(Key);
		const int32 Cell = 2 * FMath::FloorToInt32(Address->Along / 5000.0) + (bNorth ? 1 : 2);
		// Its own number, the next on its side, or a number before it shared, a sub after the subs before it.
		if (Address->Sub == 0 && Address->Number == Cell + 2)
		{
			++Next;
		}
		else if (Address->Sub > 0)
		{
			++Shared;
		}
		Wrong += (Address->Sub == 0 && Address->Number != Cell && Address->Number != Cell + 2) || Address->bOdd != bNorth ? 1 : 0;
		if (const TPair<int32, int32>* Before = Last.Find(bNorth))
		{
			// Along a side the numbers never go back, nor a number's subs.
			Wrong += Address->Number < Before->Key || (Address->Number == Before->Key && Address->Sub <= Before->Value) ? 1 : 0;
		}
		Last.Add(bNorth, { Address->Number, Address->Sub });
	}
	TestEqual(TEXT("no two doors of the street with one address"), Twice, 0);
	AddInfo(FString::Printf(TEXT("%d doors take the next number on their side"), Next));
	TestTrue(FString::Printf(TEXT("doors in a step share a number (%d)"), Shared), Shared > 0);
	TestEqual(TEXT("each number its own, the next or shared, rising along each side"), Wrong, 0);

	// Exactly, along one street of a layout made by hand: 10 m a pair of numbers, doors on its left at 2, 6, 25, 27, 31 and
	// 33 m. The second in the first step takes 3, as no door stands in the second; the second in the third shares 5, as one
	// stands in the fourth at 7; the second in the fourth takes 9, as none stands in the fifth.
	FDreamCityLayout Made;
	FDreamCityParentEdge& Edge = Made.Network.ParentEdges.AddDefaulted_GetRef();
	Edge.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("street")).Build();
	Edge.Points = { FVector(0.0, 0.0, 0.0), FVector(20000.0, 0.0, 0.0) };
	FDreamCitySubEdge& Sub = Made.Network.SubEdges.AddDefaulted_GetRef();
	Sub.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Id(Edge.Id).Text(TEXT("sub")).Build();
	Sub.Parent = Edge.Id;
	Sub.ParentIndex = 0;
	Sub.Points = Edge.Points;
	FDreamCityNamedStreet& Street = Made.NamedStreets.AddDefaulted_GetRef();
	Street.Id = FDreamCityIdBuilder(EDreamCityIdKind::Street).Id(Edge.Id).Build();
	Street.Anchor = Edge.Id;
	Street.Parents = { 0 };
	Street.Forward = { true };
	Street.Length = 20000.0;
	Street.Numbering.Step = 1000.0;
	const TArray<double> Metres = { 2.0, 6.0, 25.0, 27.0, 31.0, 33.0 };
	for (int32 Index = 0; Index < Metres.Num(); ++Index)
	{
		FDreamCityLot& Lot = Made.Lots.AddDefaulted_GetRef();
		Lot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Int(Index).Build();
		FDreamCityConnection& Door = Made.Connections.AddDefaulted_GetRef();
		Door.Lot = Lot.Id;
		Door.Kind = EDreamCityConnectionKind::Foot;
		Door.bConnected = true;
		Door.Road = Sub.Id;
		Door.StreetLine = FVector(Metres[Index] * 100.0, 300.0, 0.0);
		Door.From = FVector(Metres[Index] * 100.0, 800.0, 0.0);
		Door.Source = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Int(Index).Build();
	}
	Made.Lots.Sort([](const FDreamCityLot& A, const FDreamCityLot& B) { return A.Id < B.Id; });
	const auto NumbersOf = [](FDreamCityLayout& Layout)
	{
		DreamCity::Addresses::Number(Layout);
		TArray<FString> Out;
		for (const FDreamCityConnection& Door : Layout.Connections)
		{
			const FDreamCityAddress* Address = Layout.Addresses.FindByPredicate([&Door, &Layout](const FDreamCityAddress& Each)
			{
				return Each.Connection != INDEX_NONE && Layout.Connections[Each.Connection].Source == Door.Source;
			});
			Out.Add(Address ? Written(*Address) : TEXT("none"));
		}
		return FString::Join(Out, TEXT(" "));
	};
	TestEqual(TEXT("the doors at 2, 6, 25, 27, 31 and 33 m"), NumbersOf(Made), FString(TEXT("1 3 5 5-1 7 9")));
	// The door at 27 m taken away: the rest as they were.
	Made.Connections.RemoveAt(3);
	TestEqual(TEXT("and with the one at 27 m taken away"), NumbersOf(Made), FString(TEXT("1 3 5 7 9")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressCornerTest, "DreamCity.Addresses.Numbers.ACornerLotsDoorsAreNumberedOnEachStreetTheyMeet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressCornerTest::RunTest(const FString& Parameters)
{
	// A cross street, north to south through x = 0.
	const FNumbered Numbered = Build(*this, Files(TEXT("Odd = Left; Step = 10m;"), TEXT("Cross = line((0m, -50m), (0m, 50m), Class = Road);")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout& Layout = Numbered.Built.Layout;
	// Of each lot, the streets its doors' addresses are on.
	TMap<FDreamCityId, TSet<int32>> StreetsOf;
	for (const FDreamCityAddress& Address : Layout.Addresses)
	{
		if (Address.Connection != INDEX_NONE)
		{
			StreetsOf.FindOrAdd(Address.Lot).Add(Address.Street);
		}
	}
	int32 Corners = 0;
	int32 OnBoth = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		TSet<FDreamCityId> Fronts;
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			if (Edge.Category == EDreamCityEdgeCategory::Front)
			{
				Fronts.Add(Edge.Neighbor);
			}
		}
		if (Fronts.Num() < 2)
		{
			continue;
		}
		++Corners;
		const TSet<int32>* Streets = StreetsOf.Find(Lot.Id);
		OnBoth += Streets && Streets->Num() >= 2 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("the corner lots (%d) have a number on each of their streets (%d)"), Corners, OnBoth), Corners >= 4 && OnBoth == Corners);
	// The lot's own address is its main door's: the first of its doors, on the street of the smaller identity.
	int32 Main = 0;
	int32 Right = 0;
	const TMap<FDreamCityId, TArray<int32>> Doors = DreamCity::DoorsByLot(Layout.Network, Layout.Connections);
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const TArray<int32>* Own = Doors.Find(Lot.Id);
		if (!Own || !Layout.Addresses.IsValidIndex(Lot.Address))
		{
			continue;
		}
		++Main;
		Right += Layout.Addresses[Lot.Address].Connection == DreamCity::MainDoor(Layout.Connections, *Own) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("each lot's address its main door's (%d of %d)"), Right, Main), Main > 0 && Right == Main);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressDoorlessTest, "DreamCity.Addresses.Numbers.ALotWithNoDoorIsNumberedByItsFrontAndOneReachingNoStreetSharesItsNearest",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressDoorlessTest::RunTest(const FString& Parameters)
{
	// No door on any building, and lots no deeper than 15 m: the land behind them is cut into lots reaching no street.
	const FNumbered Numbered = Build(*this, Files(TEXT("Odd = Left; Step = 10m;"), TEXT(""), TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 15m, MinArea = 60m2)"),
		TEXT("Blind")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout& Layout = Numbered.Built.Layout;
	TestTrue(TEXT("no doors"), !Layout.Connections.ContainsByPredicate([](const FDreamCityConnection& Each) { return Each.Kind == EDreamCityConnectionKind::Foot; }));
	int32 Fronting = 0;
	int32 ByFront = 0;
	int32 Inner = 0;
	int32 Sharing = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const bool bFront = Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; });
		const FDreamCityAddress* Address = Layout.Addresses.IsValidIndex(Lot.Address) ? &Layout.Addresses[Lot.Address] : nullptr;
		if (bFront)
		{
			++Fronting;
			ByFront += Address && Address->Lot == Lot.Id && Address->Connection == INDEX_NONE && Address->Sub == 0 ? 1 : 0;
			continue;
		}
		++Inner;
		if (!Address)
		{
			continue;
		}
		// The number of a lot fronting the street, shared.
		const bool bShares = Address->Sub > 0 && Layout.Addresses.ContainsByPredicate([Address](const FDreamCityAddress& Other)
		{
			return &Other != Address && Other.Street == Address->Street && Other.Number == Address->Number && Other.Sub == 0;
		});
		Sharing += bShares ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("each lot facing the street numbered by its front (%d of %d)"), ByFront, Fronting), Fronting >= 8 && ByFront == Fronting);
	TestTrue(FString::Printf(TEXT("each lot reaching no street shares a number of a lot that does (%d of %d)"), Sharing, Inner), Inner > 0 && Sharing == Inner);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressKeptTest, "DreamCity.Addresses.Numbers.ADoorTakenAwayLeavesTheOthersTheirNumbers",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressKeptTest::RunTest(const FString& Parameters)
{
	const FNumbered Numbered = Build(*this, Files(TEXT("Odd = Left; Step = 10m;")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	// The door in the middle of the north side taken away, and the city numbered again.
	FDreamCityLayout Layout = Numbered.Built.Layout;
	const TArray<const FDreamCityAddress*> Along = DoorsAlong(Layout, MainStreet(Layout));
	TArray<const FDreamCityAddress*> North = Along.FilterByPredicate([&Layout](const FDreamCityAddress* Each) { return Layout.Connections[Each->Connection].From.Y > 0.0; });
	if (!TestTrue(TEXT("doors along the north side"), North.Num() >= 5))
	{
		return false;
	}
	const FDreamCityId Gone = Layout.Connections[North[North.Num() / 2]->Connection].Source;
	TMap<FDreamCityId, FString> Before;
	for (const FDreamCityAddress& Address : Layout.Addresses)
	{
		if (Address.Connection != INDEX_NONE)
		{
			Before.Add(Layout.Connections[Address.Connection].Source, Written(Address));
		}
	}
	Layout.Connections.RemoveAll([&Gone](const FDreamCityConnection& Each) { return Each.Source == Gone; });
	DreamCity::Addresses::Number(Layout);
	int32 Kept = 0;
	int32 Changed = 0;
	for (const FDreamCityAddress& Address : Layout.Addresses)
	{
		if (Address.Connection == INDEX_NONE)
		{
			continue;
		}
		const FString* Was = Before.Find(Layout.Connections[Address.Connection].Source);
		(Was && *Was == Written(Address) ? Kept : Changed) += 1;
	}
	TestTrue(FString::Printf(TEXT("every other door keeps its number (%d kept, %d changed)"), Kept, Changed), Kept == Before.Num() - 1 && Changed == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressCrowdedTest, "DreamCity.Addresses.Numbers.FourDoorsSharingANumberAreSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressCrowdedTest::RunTest(const FString& Parameters)
{
	// 200 m a pair of numbers: every door on a side in one step.
	const FNumbered Wide = Build(*this, Files(TEXT("Odd = Left; Step = 200m;")));
	const FNumbered Narrow = Build(*this, Files(TEXT("Odd = Left; Step = 10m;")));
	if (Wide.City.HasErrors() || Narrow.City.HasErrors())
	{
		return false;
	}
	const auto Said = [](const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		return Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DctCodes::NumbersCrowded; });
	};
	const TArray<FDreamCityDiagnostic> Crowded = Said(Wide.Built.Diagnostics);
	TestEqual(TEXT("a step too wide said, once for the street"), Crowded.Num(), 1);
	if (Crowded.Num() == 1)
	{
		AddInfo(Crowded[0].ToString());
		const int32 Street = MainStreet(Wide.Built.Layout);
		TestTrue(TEXT("a warning naming the street"), Street != INDEX_NONE && Crowded[0].Severity == EDreamCityDiagnosticSeverity::Warning
			&& Crowded[0].Message.Contains(Wide.Built.Layout.NamedStreets[Street].Name) && Crowded[0].Ids.Contains(Wide.Built.Layout.NamedStreets[Street].Id));
	}
	TestEqual(TEXT("and nothing said of a step the doors fit"), Said(Narrow.Built.Diagnostics).Num(), 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
