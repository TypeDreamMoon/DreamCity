// Copyright DreamMoon. All Rights Reserved.

// A lot's doors in order (DreamCity::DoorsOf): its doors for people alone, those that meet a street first, by the identity of
// the parent edge of the road each meets and along it the way it is drawn, then those that meet none, the westmost first; by
// where they are, not by their points' identities. Its main door is its first shop's door, else its first home's, else its
// first.

#include "DreamCityConnections.h"
#include "DreamCityRoadNetwork.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDoorsOfTests
{
	/** Two roads from the origin, each its own parent edge: Low the smaller identity, drawn east along X for 100 m; High the
	 *  larger, drawn south down Y from 100 m to the origin. */
	struct FRoads
	{
		FDreamCityNetwork Network;
		int32 Low = 0;
		int32 High = 1;
	};

	FRoads Roads()
	{
		FRoads Out;
		const FDreamCityId A = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("A")).Build();
		const FDreamCityId B = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("B")).Build();
		const FDreamCityId Low = A < B ? A : B;
		const FDreamCityId High = A < B ? B : A;
		for (int32 Index = 0; Index < 2; ++Index)
		{
			FDreamCityParentEdge& Edge = Out.Network.ParentEdges.AddDefaulted_GetRef();
			Edge.Id = Index == Out.Low ? Low : High;
			Edge.Points = Index == Out.Low ? TArray<FVector>{ FVector(0.0, 0.0, 0.0), FVector(10000.0, 0.0, 0.0) }
				: TArray<FVector>{ FVector(0.0, 10000.0, 0.0), FVector(0.0, 0.0, 0.0) };
			FDreamCitySubEdge& Sub = Out.Network.SubEdges.AddDefaulted_GetRef();
			Sub.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Id(Edge.Id).Text(TEXT("sub")).Build();
			Sub.Parent = Edge.Id;
			Sub.ParentIndex = Index;
			Sub.Points = Edge.Points;
		}
		return Out;
	}

	/** A way out of Lot meeting the road of sub-edge Road -- none, meeting no street -- where it crosses the street line, at
	 *  StreetLine; it starts there too. */
	FDreamCityConnection Door(const FDreamCityId& Lot, const EDreamCityDoorKind Kind, const FDreamCityId& Road, const FVector& StreetLine,
		const EDreamCityConnectionKind Way = EDreamCityConnectionKind::Foot)
	{
		FDreamCityConnection Out;
		Out.Lot = Lot;
		Out.Kind = Way;
		Out.Door = Kind;
		Out.bConnected = Road.IsValid();
		Out.Road = Road;
		Out.StreetLine = StreetLine;
		Out.From = StreetLine;
		Out.Source = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Id(Lot).Int(FMath::RoundToInt64(StreetLine.X)).Int(FMath::RoundToInt64(StreetLine.Y)).Build();
		return Out;
	}

	FString Joined(const TArray<int32>& Doors)
	{
		return FString::JoinBy(Doors, TEXT(" "), [](const int32 Each) { return FString::FromInt(Each); });
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDoorsOfOrderTest, "DreamCity.Addresses.Doors.ALotsDoorsAreOrderedByTheStreetTheyMeetAndWhereAlongIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDoorsOfOrderTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDoorsOfTests;
	const FRoads Made = Roads();
	const FDreamCityNetwork& Network = Made.Network;
	const FDreamCityId OnLow = Network.SubEdges[Made.Low].Id;
	const FDreamCityId OnHigh = Network.SubEdges[Made.High].Id;
	const FDreamCityId Lot = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("corner")).Build();
	const FDreamCityId Other = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("next door")).Build();

	// Listed out of order: the larger edge's doors first, and along each edge the far one first.
	TArray<FDreamCityConnection> Connections;
	Connections.Add(Door(Lot, EDreamCityDoorKind::Home, OnHigh, FVector(-300.0, 1000.0, 0.0)));                                  // 0: High, 90 m along it
	Connections.Add(Door(Lot, EDreamCityDoorKind::Shop, OnLow, FVector(3000.0, -300.0, 0.0)));                                   // 1: Low, 30 m
	Connections.Add(Door(Lot, EDreamCityDoorKind::Home, OnHigh, FVector(-300.0, 8000.0, 0.0)));                                  // 2: High, 20 m
	Connections.Add(Door(Lot, EDreamCityDoorKind::Other, OnLow, FVector(500.0, -300.0, 0.0), EDreamCityConnectionKind::Vehicle)); // 3: a garage's
	Connections.Add(Door(Lot, EDreamCityDoorKind::Home, OnLow, FVector(1000.0, -300.0, 0.0)));                                   // 4: Low, 10 m
	Connections.Add(Door(Lot, EDreamCityDoorKind::Other, FDreamCityId(), FVector(-5000.0, 0.0, 0.0)));                            // 5: meets none
	Connections.Add(Door(Lot, EDreamCityDoorKind::Other, FDreamCityId(), FVector(-6000.0, 1000.0, 0.0)));                         // 6: meets none, west of it
	Connections.Add(Door(Other, EDreamCityDoorKind::Shop, OnLow, FVector(2000.0, -300.0, 0.0)));                                 // 7: the lot next door's

	const TArray<int32> Got = DreamCity::DoorsOf(Network, Connections, Lot);
	const TArray<int32> Want = { 4, 1, 2, 0, 6, 5 };
	TestEqual(FString::Printf(TEXT("the smaller edge's doors along it, then the larger's the way it is drawn, then those meeting none from the west, and no garage's (%s)"),
		*Joined(Got)), Got, Want);

	// The same whatever its points are called.
	TArray<FDreamCityConnection> Renamed = Connections;
	for (int32 Index = 0; Index < Renamed.Num(); ++Index)
	{
		Renamed[Index].Source = FDreamCityIdBuilder(EDreamCityIdKind::Instance).Int(Renamed.Num() - Index).Build();
	}
	TestEqual(TEXT("in the same order whatever its points are called"), DreamCity::DoorsOf(Network, Renamed, Lot), Want);

	// Every lot's at once, as each alone.
	const TMap<FDreamCityId, TArray<int32>> ByLot = DreamCity::DoorsByLot(Network, Connections);
	TestTrue(TEXT("every lot's doors at once are each lot's alone"), ByLot.Num() == 2 && ByLot.FindRef(Lot) == Want && ByLot.FindRef(Other) == TArray<int32>{ 7 });
	TestTrue(TEXT("a lot with no door has none"), DreamCity::DoorsOf(Network, Connections, FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("empty")).Build()).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDoorsOfMainTest, "DreamCity.Addresses.Doors.ALotsMainDoorIsItsFirstShopsElseItsFirstHomesElseItsFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDoorsOfMainTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityDoorsOfTests;
	const FRoads Made = Roads();
	const FDreamCityId OnLow = Made.Network.SubEdges[Made.Low].Id;
	const FDreamCityId Lot = FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("lot")).Build();
	TArray<FDreamCityConnection> Connections;
	Connections.Add(Door(Lot, EDreamCityDoorKind::Other, OnLow, FVector(1000.0, -300.0, 0.0)));
	Connections.Add(Door(Lot, EDreamCityDoorKind::Home, OnLow, FVector(2000.0, -300.0, 0.0)));
	Connections.Add(Door(Lot, EDreamCityDoorKind::Shop, OnLow, FVector(3000.0, -300.0, 0.0)));
	Connections.Add(Door(Lot, EDreamCityDoorKind::Home, OnLow, FVector(4000.0, -300.0, 0.0)));
	const TArray<int32> Doors = DreamCity::DoorsOf(Made.Network, Connections, Lot);
	TestEqual(FString::Printf(TEXT("its doors along its street (%s)"), *Joined(Doors)), Doors, TArray<int32>{ 0, 1, 2, 3 });
	TestEqual(TEXT("the first shop's door, past a home's"), DreamCity::MainDoor(Connections, Doors), 2);

	Connections[2].Door = EDreamCityDoorKind::Other;
	TestEqual(TEXT("with no shop, the first home's"), DreamCity::MainDoor(Connections, Doors), 1);

	Connections[1].Door = EDreamCityDoorKind::Other;
	Connections[3].Door = EDreamCityDoorKind::Other;
	TestEqual(TEXT("with neither, the first"), DreamCity::MainDoor(Connections, Doors), 0);
	TestEqual(TEXT("none for a lot with no door"), DreamCity::MainDoor(Connections, TArray<int32>()), INDEX_NONE);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
