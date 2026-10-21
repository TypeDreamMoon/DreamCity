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
#include "DreamCityPolygon.h"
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySkybridgeDrawnTest, "DreamCity.Streets.Skybridges.ABridgeDrawnByHandJoinsTheBuildingsItsEndsAreIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySkybridgeDrawnTest::RunTest(const FString& Parameters)
{
	// Two buildings facing each other across a street, in a town whose districts bridge nothing.
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!Make(*this, TEXT("30m"), TEXT(""), City, Built))
	{
		return false;
	}
	TestEqual(TEXT("nothing bridged by the districts"), Built.Layout.Skybridges.Num(), 0);
	const TArray<FDreamCityLotsAcross> Across = DreamCity::LotsAcross(Built.Layout, [](const FDreamCityLot&) { return 400.0; });
	if (!TestTrue(TEXT("two buildings across a street"), !Across.IsEmpty()))
	{
		return false;
	}
	const FDreamCityLot& First = Built.Layout.Lots[Across[0].First];
	const FDreamCityLot& Second = Built.Layout.Lots[Across[0].Second];
	// A point a little in from each one's front.
	const FVector2D InFirst = Across[0].OnFirst - Across[0].FirstOut * 300.0;
	const FVector2D InSecond = Across[0].OnSecond - Across[0].SecondOut * 300.0;
	const auto Point = [](const FVector2D& At) { return FString::Printf(TEXT("(%.3fcm, %.3fcm)"), At.X, At.Y); };

	// Drawn between them, a bridge at the third floor, a post every 2 m or so down the middle of its floor; and one with an
	// end in no lot.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Lib/grammars/BridgeWalk.dcg"), TEXT("profile BridgeWalk(Kit = \"@dreamcity/kits/Street\")\n{\n    Section -> split(Y) \"[Gap, Post]*[Gap]\"\n    Gap(Size = 2m, Scalable) -> nil\n    Post(Size = auto) -> mesh(Kit.Post, Fit = Center, Place = 0.5)\n}\n"));
	Files.Texts.Add(TEXT("Lib/kits/Street.dck"), DreamCityTests::StreetKit);
	FString& Text = Files.Texts[TEXT("Cities/Small.dct")];
	Text = Text.Replace(TEXT("import \"@dreamcity/grammars/Box.dcg\";"), TEXT("import \"@dreamcity/grammars/Box.dcg\";\nimport \"@dreamcity/grammars/BridgeWalk.dcg\";"));
	Text = Text.Replace(TEXT("Height  = 9m .. 15m;"), TEXT("Height  = 30m;"));
	Text = Text.Replace(TEXT("    district All {"), *FString::Printf(TEXT("    skybridge Hand { From = %s; To = %s; Floor = 3; Width = 3m; Profile = BridgeWalk; }\n    skybridge Nowhere { From = (-500m, -500m); To = %s; }\n    district All {"),
		*Point(InFirst), *Point(InSecond), *Point(InSecond)));
	const FDreamCityCompiledCity Drawn = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : Drawn.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	if (Drawn.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Bridged = DreamCity::Project::BuildCity(Drawn);
	const FDreamCitySkybridge* Hand = Bridged.Layout.Skybridges.FindByPredicate([](const FDreamCitySkybridge& Bridge)
	{
		return Bridge.Id == FDreamCityIdBuilder(EDreamCityIdKind::Lot).Text(TEXT("skybridge")).Text(TEXT("Hand")).Build();
	});
	if (!TestNotNull(TEXT("the bridge drawn"), Hand))
	{
		return false;
	}
	TestTrue(TEXT("between the two buildings"), Hand->FromLot == First.Id && Hand->ToLot == Second.Id);
	const double Floor = FMath::Max(First.BaseZ, Second.BaseZ) + 3.0 * 350.0;
	TestTrue(FString::Printf(TEXT("at the third floor: %.1f, not %.1f"), Hand->From.Z, Floor), FMath::IsNearlyEqual(Hand->From.Z, Floor, 0.1) && FMath::IsNearlyEqual(Hand->To.Z, Floor, 0.1));
	TestEqual(TEXT("as wide as drawn"), Hand->Width, 300.0);
	// Its ends in the buildings, past their street lines by their setbacks, and over the street between them.
	TestTrue(TEXT("from inside the one"), DreamCity::Polygon::Contains(First.Polygon, FVector2D(Hand->From)) && DreamCity::Polygon::Contains(Second.Polygon, FVector2D(Hand->To)));
	TestTrue(TEXT("over the street"), Hand->Road == Built.Layout.Network.SubEdges[Across[0].Road].Id);
	TestTrue(TEXT("and walked"), Bridged.Layout.Traffic.Walkways.ContainsByPredicate([Hand](const FDreamCityWalkway& Walk)
	{
		return Walk.Kind == EDreamCityWalkwayKind::Bridge && Walk.Points.Num() == 2 && Walk.Points[0].Equals(Hand->From, 0.1);
	}));
	// Its floor dressed: posts down its middle, standing on it, along it from end to end.
	const int32 HandIndex = static_cast<int32>(Hand - Bridged.Layout.Skybridges.GetData());
	const FDreamCityDressedStreet* Dressed = Bridged.Streets.FindByPredicate([HandIndex](const FDreamCityDressedStreet& Street) { return Street.Bridge == HandIndex; });
	if (TestNotNull(TEXT("its floor dressed"), Dressed))
	{
		const double Length = FVector::Dist(Hand->From, Hand->To);
		int32 Off = 0;
		for (const FDreamCityGrammarInstance& Post : Dressed->Output.Instances)
		{
			const FVector At = Post.Transform.TransformPosition(FVector(15.0, 15.0, 0.0));
			Off += FMath::PointDistToSegment(At, Hand->From, Hand->To) > 5.0 || !FMath::IsNearlyEqual(At.Z, Hand->From.Z, 1.0) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("a post every 2 m or so (%d over %.0f m)"), Dressed->Output.Instances.Num(), Length / 100.0),
			FMath::Abs(Dressed->Output.Instances.Num() - FMath::FloorToInt32(Length / 230.0)) <= 1);
		TestEqual(TEXT("each down the middle of its floor"), Off, 0);
	}

	// The one with an end in no lot: left out, and said.
	TestEqual(TEXT("only the one that can be built"), Bridged.Layout.Skybridges.Num(), 1);
	TestTrue(TEXT("the other said"), Bridged.Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT5305") && Diagnostic.Message.Contains(TEXT("Nowhere"));
	}));

	// What the .dct must say of one.
	for (const TCHAR* Wrong : { TEXT("    skybridge Half { From = (1m, 1m); }\n"), TEXT("    skybridge Odd { From = (1m, 1m); To = (2m, 2m); Floor = 0; }\n"),
		TEXT("    skybridge Odd { From = (1m, 1m); To = (2m, 2m); Height = 3m; }\n"), TEXT("    skybridge Odd { From = (1m, 1m); To = (2m, 2m); Profile = Nothing; }\n") })
	{
		DreamCityTests::FFileTable Bad = DreamCityTests::SmallFiles();
		Bad.Texts[TEXT("Cities/Small.dct")] = Bad.Texts[TEXT("Cities/Small.dct")].Replace(TEXT("    district All {"), *(FString(Wrong) + TEXT("    district All {")));
		TestTrue(FString::Printf(TEXT("wrong: %s"), Wrong), DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Bad)).HasErrors());
	}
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
