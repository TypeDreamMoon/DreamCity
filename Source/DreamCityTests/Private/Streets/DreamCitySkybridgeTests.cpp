// Copyright DreamMoon. All Rights Reserved.

// Bridges between buildings across their streets: a district that asks for them has its lots facing each other across a
// street bridged, straight across it at a floor of theirs that both rise over and that stands clear of the street, no two
// along one street nearer than its spacing; each building told how many reach it and at what height; the same city the
// same bridges; none where nothing asks, the buildings are too low or the chance is nil; the bake draws them, their glass
// lit at night; and the .dct says what is wrong with a bridges(...) it cannot take.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCitySkybridges.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySkybridgeTests
{
	/** The fixture's small town, its buildings Height tall and its district's bridges as Bridges says ("" for none). */
	bool Make(FAutomationTestBase& Test, const TCHAR* Height, const TCHAR* Bridges, FDreamCityCompiledCity& OutCity, FDreamCityBuiltCity& OutBuilt, const bool bExpectErrors = false)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("Height  = 9m .. 15m;"), *FString::Printf(TEXT("Height  = %s;"), Height));
		if (*Bridges)
		{
			City = City.Replace(TEXT("        Grammar = Box;"), *FString::Printf(TEXT("        Grammar = Box;\n        Skybridges = %s;"), Bridges));
		}
		OutCity = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		if (bExpectErrors)
		{
			return OutCity.HasErrors();
		}
		for (const FDreamCityDiagnostic& Diagnostic : OutCity.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (OutCity.HasErrors())
		{
			return false;
		}
		OutBuilt = DreamCity::Project::BuildCity(OutCity);
		return true;
	}

	/** Where a bridge's middle lies along the road it crosses, how far it is from its centreline, and the road's height and
	 *  way there. */
	bool OnRoad(const FDreamCityLayout& Layout, const FDreamCitySkybridge& Bridge, double& OutStation, double& OutOff, double& OutZ, FVector2D& OutWay)
	{
		const int32 Road = Layout.Network.SubEdges.IndexOfByPredicate([&Bridge](const FDreamCitySubEdge& Edge) { return Edge.Id == Bridge.Road; });
		if (Road == INDEX_NONE)
		{
			return false;
		}
		const TArray<FVector>& Line = Layout.Network.SubEdges[Road].Points;
		const FVector2D Middle((Bridge.From + Bridge.To) * 0.5);
		OutOff = TNumericLimits<double>::Max();
		double Along = 0.0;
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D Segment = FVector2D(Line[Index + 1]) - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(Middle - A, Segment) / FMath::Max(Segment.SizeSquared(), 1.0), 0.0, 1.0);
			const double Off = FVector2D::Distance(A + Segment * T, Middle);
			if (Off < OutOff)
			{
				OutOff = Off;
				OutStation = Along + Segment.Size() * T;
				OutZ = FMath::Lerp(Line[Index].Z, Line[Index + 1].Z, T);
				OutWay = Segment.GetSafeNormal();
			}
			Along += Segment.Size();
		}
		return true;
	}
}

using namespace DreamCitySkybridgeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySkybridgePlaceTest, "DreamCity.Streets.Skybridges.BuildingsFacingAcrossAStreetAreBridged",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySkybridgePlaceTest::RunTest(const FString& Parameters)
{
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!Make(*this, TEXT("30m"), TEXT("bridges(Chance = 100%, Floors = 2..3, Width = 4m, Spacing = 30m)"), City, Built))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Built.Layout;
	const TArray<FDreamCitySkybridge>& Bridges = Layout.Skybridges;
	TestTrue(FString::Printf(TEXT("bridges (%d)"), Bridges.Num()), Bridges.Num() >= 3);

	TSet<FDreamCityId> Ids;
	TMap<FDreamCityId, TArray<double>> Stations;
	int32 Crooked = 0;
	int32 Wrong = 0;
	for (const FDreamCitySkybridge& Bridge : Bridges)
	{
		Ids.Add(Bridge.Id);
		const int32 From = Layout.FindLot(Bridge.FromLot);
		const int32 To = Layout.FindLot(Bridge.ToLot);
		double Station = 0.0;
		double Off = 0.0;
		double RoadZ = 0.0;
		FVector2D Way;
		if (!TestTrue(TEXT("between two lots, over a road"), From != INDEX_NONE && To != INDEX_NONE && OnRoad(Layout, Bridge, Station, Off, RoadZ, Way)))
		{
			continue;
		}
		Stations.FindOrAdd(Bridge.Road).Add(Station);
		const FDreamCityLot& A = Layout.Lots[From];
		const FDreamCityLot& B = Layout.Lots[To];
		// Straight across the street, its middle over the carriageway, level, at a floor both buildings rise over.
		const FVector2D Across = FVector2D(Bridge.To - Bridge.From).GetSafeNormal();
		Crooked += FMath::Abs(FVector2D::DotProduct(Across, Way)) > 0.05 || Off > 500.0 || Bridge.From.Z != Bridge.To.Z ? 1 : 0;
		const double Base = FMath::Max(A.BaseZ, B.BaseZ);
		Wrong += Bridge.Floor < 2 || Bridge.Floor > 3 || !FMath::IsNearlyEqual(Bridge.From.Z, Base + Bridge.Floor * 350.0, 0.1)
			|| Bridge.From.Z - DreamCity::SkybridgeSlab - RoadZ < DreamCity::SkybridgeClearance
			|| Bridge.From.Z + DreamCity::SkybridgeHeadroom + DreamCity::SkybridgeRoof > FMath::Min(A.BaseZ + 3000.0, B.BaseZ + 3000.0) ? 1 : 0;
		// Each building told of it.
		for (const FDreamCityLot* Lot : { &A, &B })
		{
			TestTrue(TEXT("its buildings told a bridge reaches them"), Lot->Values.FindRef(DreamCity::LotValues::Bridges) >= 1.0);
			TestTrue(TEXT("and at what height, the lowest one's"), Lot->Values.FindRef(DreamCity::LotValues::BridgeFloor) <= Bridge.From.Z - Lot->BaseZ + 0.1);
		}
	}
	TestEqual(TEXT("each straight across its street and level"), Crooked, 0);
	TestEqual(TEXT("each at a floor of theirs, clear of the street and under their roofs"), Wrong, 0);
	TestEqual(TEXT("each its own"), Ids.Num(), Bridges.Num());
	int32 Crowded = 0;
	for (TPair<FDreamCityId, TArray<double>>& Road : Stations)
	{
		Road.Value.Sort();
		for (int32 Index = 1; Index < Road.Value.Num(); ++Index)
		{
			Crowded += Road.Value[Index] - Road.Value[Index - 1] < 3000.0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("none nearer its neighbour along a street than the spacing"), Crowded, 0);

	// The same city, the same bridges.
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City);
	bool bSame = Again.Layout.Skybridges.Num() == Bridges.Num();
	for (int32 Index = 0; bSame && Index < Bridges.Num(); ++Index)
	{
		bSame &= Again.Layout.Skybridges[Index].Id == Bridges[Index].Id && Again.Layout.Skybridges[Index].From.Equals(Bridges[Index].From);
	}
	TestTrue(TEXT("built again, the same bridges"), bSame);

	// Baked: a floor over each, a slab and a roof, and glass along both sides in the plugin's glazing.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Glass = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Glazing; });
	if (TestNotNull(TEXT("their glass"), Glass))
	{
		TestEqual(TEXT("two panes a side, each seen from both"), Glass->Indices.Num() / 3, Bridges.Num() * 2 * 2 * 2);
		TestEqual(TEXT("in the plugin's glazing"), DreamCity::SurfaceMaterialPath(*Glass), FString(TEXT("/DreamCity/Materials/Streets/MI_Glazing")));
	}

	// Walked across, each from its end at the one building to its end at the other, at its floor.
	int32 Walked = 0;
	for (const FDreamCitySkybridge& Bridge : Bridges)
	{
		Walked += Built.Layout.Traffic.Walkways.ContainsByPredicate([&Bridge](const FDreamCityWalkway& Walk)
		{
			return Walk.Kind == EDreamCityWalkwayKind::Bridge && Walk.Points.Num() == 2 && Walk.Points[0].Equals(Bridge.From, 0.1) && Walk.Points[1].Equals(Bridge.To, 0.1);
		}) ? 1 : 0;
	}
	TestEqual(TEXT("each bridge walked across, end to end, at its floor"), Walked, Bridges.Num());
	// A door into each building at each end, which people come to across the bridge.
	const FDreamCityWalkGraph Walks(Built.Layout.Traffic);
	const FDreamCityLaneGraph Lanes(Built.Layout.Traffic);
	const FDreamCityPlaces Places(*Data, Walks, Lanes);
	int32 Doors = 0;
	int32 Reached = 0;
	for (const FDreamCityPlace& Place : Places.GetPlaces())
	{
		const bool bAtBridge = Place.Tags.Contains(DreamCity::PointTags::Door) && Bridges.ContainsByPredicate([&Place](const FDreamCitySkybridge& Bridge)
		{
			return Place.Location.Equals(Bridge.From, 0.1) || Place.Location.Equals(Bridge.To, 0.1);
		});
		Doors += bAtBridge ? 1 : 0;
		Reached += bAtBridge && Walks.GetEdges().IsValidIndex(Place.WalkEdge) && Walks.GetEdges()[Place.WalkEdge].Kind == EDreamCityWalkwayKind::Bridge ? 1 : 0;
	}
	TestEqual(TEXT("a door at each end of each"), Doors, Bridges.Num() * 2);
	TestEqual(TEXT("each reached across its bridge"), Reached, Doors);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySkybridgeNoneTest, "DreamCity.Streets.Skybridges.NoneWhereNothingAsksOrTheBuildingsAreLow",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySkybridgeNoneTest::RunTest(const FString& Parameters)
{
	const struct FCase
	{
		const TCHAR* What;
		const TCHAR* Height;
		const TCHAR* Bridges;
	} Cases[] = {
		{ TEXT("a district that asks for none"), TEXT("30m"), TEXT("") },
		{ TEXT("one that says none"), TEXT("30m"), TEXT("none") },
		{ TEXT("a nil chance"), TEXT("30m"), TEXT("bridges(Chance = 0%)") },
		{ TEXT("buildings too low to rise over a bridge's roof"), TEXT("9m"), TEXT("bridges(Chance = 100%, Floors = 2..6)") },
	};
	for (const FCase& Case : Cases)
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		if (Make(*this, Case.Height, Case.Bridges, City, Built))
		{
			TestEqual(FString::Printf(TEXT("no bridge: %s"), Case.What), Built.Layout.Skybridges.Num(), 0);
			TestFalse(FString::Printf(TEXT("no building told of one: %s"), Case.What),
				Built.Layout.Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return Lot.Values.Contains(DreamCity::LotValues::Bridges); }));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySkybridgeWrongTest, "DreamCity.Streets.Skybridges.TheDctSaysWhatIsWrongWithThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySkybridgeWrongTest::RunTest(const FString& Parameters)
{
	for (const TCHAR* Wrong : { TEXT("bridges(Floors = 0..2)"), TEXT("bridges(Floors = 2.5..4)"), TEXT("bridges(Chance = 150%)"), TEXT("bridges(Width = 50cm)"), TEXT("towers(Chance = 10%)") })
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
		TestTrue(FString::Printf(TEXT("Skybridges = %s is refused"), Wrong), Make(*this, TEXT("30m"), Wrong, City, Built, true));
	}
	return true;
}

#endif
