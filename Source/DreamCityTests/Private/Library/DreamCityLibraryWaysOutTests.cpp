// Copyright DreamMoon. All Rights Reserved.

// The library's buildings mark their ways out (City.md, Ways out): the medieval houses a door onto the street and one onto
// the yard behind, whose landing the yards lay out and dress; the island's towers a door on each front, and its
// machiya a door onto the street, one onto the garden behind and now and then a garage, each met to the street it faces.

#include "DreamCityConnections.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityYards.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryWaysOutTests
{
	/** What the buildings of one grammar open onto. */
	struct FWaysOut
	{
		/** Lots built with the grammar, each a building of its own, and of those the lots with a street front. */
		int32 Lots = 0;
		int32 OnStreets = 0;

		/** The lots with a street front and a door, and the lots with a door met to a street. */
		int32 WithDoor = 0;
		int32 Met = 0;

		int32 Doors = 0;
		int32 Drives = 0;
		int32 DrivesMet = 0;

		FString Describe(const TCHAR* Grammar) const
		{
			return FString::Printf(TEXT("%s: %d lots, %d on a street, %d of those with a door; %d with a door met to a street; %d doors, %d garages, %d of them met"),
				Grammar, Lots, OnStreets, WithDoor, Met, Doors, Drives, DrivesMet);
		}
	};

	FWaysOut WaysOutOf(const FDreamCityLayout& Layout, const FName Grammar)
	{
		FWaysOut Out;
		TSet<FDreamCityId> Built;
		TSet<FDreamCityId> OnStreets;
		for (const FDreamCityLot& Lot : Layout.Lots)
		{
			if (Lot.Grammar != Grammar || Lot.Building.IsValid())
			{
				continue;
			}
			Built.Add(Lot.Id);
			if (Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front && !Edge.Tags.Contains(TEXT("open")); }))
			{
				OnStreets.Add(Lot.Id);
			}
		}
		Out.Lots = Built.Num();
		Out.OnStreets = OnStreets.Num();
		TSet<FDreamCityId> WithDoor;
		TSet<FDreamCityId> Met;
		for (const FDreamCityConnection& Connection : Layout.Connections)
		{
			if (!Built.Contains(Connection.Lot))
			{
				continue;
			}
			if (Connection.Kind == EDreamCityConnectionKind::Vehicle)
			{
				++Out.Drives;
				Out.DrivesMet += Connection.bConnected ? 1 : 0;
				continue;
			}
			++Out.Doors;
			if (OnStreets.Contains(Connection.Lot))
			{
				WithDoor.Add(Connection.Lot);
			}
			if (Connection.bConnected)
			{
				Met.Add(Connection.Lot);
			}
		}
		Out.WithDoor = WithDoor.Num();
		Out.Met = Met.Num();
		return Out;
	}

	int32 CountSlot(const FDreamCityBuiltCity& Built, const FName Slot)
	{
		int32 Count = 0;
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			if (Street.Source != EDreamCityDressingSource::Yard)
			{
				continue;
			}
			for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
			{
				Count += Piece.Slot == Slot ? 1 : 0;
			}
		}
		return Count;
	}

	/** What a split of the library's building grammars says it could not fit (DCG5021). */
	int32 TooShort(const FDreamCityBuiltCity& Built)
	{
		int32 Count = 0;
		for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
		{
			Count += Diagnostic.Code == TEXT("DCG5021") && (Diagnostic.File.EndsWith(TEXT("Medieval.dcg")) || Diagnostic.File.EndsWith(TEXT("Kyoto.dcg"))
				|| Diagnostic.File.EndsWith(TEXT("NY_Tower.dcg"))) ? 1 : 0;
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryMedievalDoorsTest, "DreamCity.Library.Medieval.TheHousesOpenOntoTheStreetAndOntoTheYardBehind",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityLibraryMedievalDoorsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLibraryWaysOutTests;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval")));
	TestFalse(TEXT("the town compiles"), City.HasErrors());
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FWaysOut Houses = WaysOutOf(Built.Layout, TEXT("Medieval"));
	int32 Landings = 0;
	for (const FDreamCityYard& Yard : Built.Layout.Yards)
	{
		Landings += Yard.Kind == EDreamCityYardKind::Door && !Yard.bConnected ? 1 : 0;
	}
	const int32 Beds = CountSlot(Built, TEXT("Bed"));
	AddInfo(Houses.Describe(TEXT("Medieval")) + FString::Printf(TEXT("; %d landings behind the houses, %d beds beside their doors"), Landings, Beds));
	TestTrue(TEXT("the town has houses"), Houses.Lots >= 300);
	TestTrue(TEXT("nearly every house on a street has a door"), Houses.WithDoor >= Houses.OnStreets * 0.9);
	TestTrue(TEXT("met to its street"), Houses.Met >= Houses.Lots * 0.8);
	// Some three in ten: a back door on an arm of its lot narrower than a building goes with the arm (City.md, Setback).
	TestTrue(TEXT("and a door onto the yard behind it, its landing laid out"), Landings >= Houses.Lots * 3 / 10);
	TestTrue(TEXT("dressed with a bed either side"), Beds >= Landings);
	TestEqual(TEXT("no garages in a medieval town"), Houses.Drives, 0);
	TestEqual(TEXT("every doorway fits where it is put"), TooShort(Built), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryIslandDoorsTest, "DreamCity.Library.Island.TheTowersAndHousesOpenOntoTheirStreetsAndSomeHousesKeepAGarage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityLibraryIslandDoorsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLibraryWaysOutTests;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")));
	TestFalse(TEXT("the island compiles"), City.HasErrors());
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FWaysOut Towers = WaysOutOf(Built.Layout, TEXT("NY_Tower"));
	const FWaysOut Houses = WaysOutOf(Built.Layout, TEXT("Kyoto"));
	AddInfo(Towers.Describe(TEXT("NY_Tower")));
	AddInfo(Houses.Describe(TEXT("Kyoto")));
	TestTrue(TEXT("the island has towers and houses"), Towers.Lots >= 100 && Houses.Lots >= 50);
	TestTrue(TEXT("nearly every tower on a street has a door"), Towers.WithDoor >= Towers.OnStreets * 0.9);
	TestTrue(TEXT("most met to their street"), Towers.Met >= Towers.Lots * 0.75);
	TestEqual(TEXT("by doors, not garages"), Towers.Drives, 0);
	TestTrue(TEXT("nearly every house on a street has a door"), Houses.WithDoor >= Houses.OnStreets * 0.9);
	TestTrue(TEXT("most met to their street"), Houses.Met >= Houses.Lots * 0.75);
	TestTrue(TEXT("and one onto the garden behind"), Houses.Doors >= Houses.Lots * 3 / 2);
	TestTrue(TEXT("some keep a garage"), Houses.Drives >= Houses.Lots / 10);
	TestTrue(TEXT("most of their cars drive out onto the street"), Houses.DrivesMet >= Houses.Drives * 0.6);
	TestEqual(TEXT("every doorway fits where it is put"), TooShort(Built), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryMedievalGapWallsTest, "DreamCity.Library.Medieval.AHouseBuildsABlindWallOfItsOwnAlongAGapADownpipeAtEachEnd",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityLibraryMedievalGapWallsTest::RunTest(const FString& Parameters)
{
	// A house beside a gap between lots (edge.gap) builds its side or back along it as a wall of its own, with no doorway in it,
	// and a downpipe at each end; no other house has one.
	using namespace DreamCityLibraryWaysOutTests;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval")));
	TestFalse(TEXT("the town compiles"), City.HasErrors());
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	int32 Beside = 0;
	int32 Piped = 0;
	int32 Elsewhere = 0;
	int32 DoorsOnGaps = 0;
	for (int32 Index = 0; Index < Layout.Lots.Num() && Index < Built.Buildings.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Layout.Lots[Index];
		if (Lot.Grammar != TEXT("Medieval"))
		{
			continue;
		}
		// Its edges along a gap, as segments in plan.
		TArray<TPair<FVector2D, FVector2D>> Gaps;
		for (int32 Edge = 0; Edge < Lot.Edges.Num() && Edge < Lot.Polygon.Num(); ++Edge)
		{
			if (Lot.Edges[Edge].Tags.Contains(DreamCity::LotEdgeTags::Gap))
			{
				Gaps.Add({ Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()] });
			}
		}
		int32 Pipes = 0;
		for (const FDreamCityGrammarInstance& Piece : Built.Buildings[Index].Instances)
		{
			Pipes += Piece.Slot == TEXT("Downpipe") ? 1 : 0;
		}
		if (Gaps.IsEmpty())
		{
			Elsewhere += Pipes;
			continue;
		}
		++Beside;
		Piped += Pipes >= 2 ? 1 : 0;
		// No door stands on its walls along a gap: none within half a metre of one of those edges, in from it as the house is.
		for (const FDreamCityGrammarPoint& Point : Built.Buildings[Index].Points)
		{
			if (!Point.Tags.Contains(DreamCity::PointTags::Door))
			{
				continue;
			}
			const FVector2D At(Point.Transform.GetLocation());
			for (const TPair<FVector2D, FVector2D>& Gap : Gaps)
			{
				const FVector2D Nearest = FMath::ClosestPointOnSegment2D(At, Gap.Key, Gap.Value);
				DoorsOnGaps += FVector2D::Distance(At, Nearest) < 50.0 ? 1 : 0;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("%d houses beside a gap, %d of them with downpipes"), Beside, Piped));
	// But for one whose walls along a gap are all under a metre: no room for a downpipe either end.
	TestTrue(FString::Printf(TEXT("the houses beside a gap (%d) have downpipes down their walls along it, nine in ten at least (%d)"), Beside, Piped), Beside > 10 && Piped * 10 >= Beside * 9);
	TestEqual(TEXT("no other house has one"), Elsewhere, 0);
	TestEqual(TEXT("no doorway opens onto a gap"), DoorsOnGaps, 0);
	return true;
}

#endif
