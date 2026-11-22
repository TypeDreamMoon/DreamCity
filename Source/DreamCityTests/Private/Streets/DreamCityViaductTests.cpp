// Copyright DreamMoon. All Rights Reserved.

// What holds a raised road up: a slab under its surfaces and piers down to the ground at its class's spacing, drawn as
// surfaces of the Viaduct kind; and where the city says, a panel of light on each face of each pier.

#include "Algo/MinElement.h"
#include "DreamCityData.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityGores.h"
#include "DreamCityLayout.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityViaductTests
{
	using namespace DreamCityTests;

	/** A layout of roads whose class Rail, if they have it, puts a pier at most Spacing cm apart. */
	FDreamCityLayoutInput RailInput(const TArray<FDreamCityRoad>& Roads, const double Spacing = 3000.0)
	{
		FDreamCityLayoutInput Input;
		Input.City = TEXT("Rail");
		Input.Seed = 5;
		Input.bRecordRecipes = true;
		Input.Lots = TownLotRules();
		Input.Streets.Classes.Add(TEXT("Rail")).PierSpacing = Spacing;
		Input.Roads = Roads;
		return Input;
	}

	/** A road of class Rail, 16 m wide with no sidewalk, from points in metres with their heights. */
	FDreamCityRoad RailRoad(const FStringView Name, const TConstArrayView<FVector> Points, const int32 Layer, const double Sidewalk = 0.0)
	{
		FDreamCityRoad Road = MakeRoad3D(Name, Points, 16.0, Sidewalk, Layer);
		Road.Class = TEXT("Rail");
		return Road;
	}

	/** How long the drawn deck of a road is, cm: the carriageway's first row to its last. */
	double DeckLength(const FDreamCityLayout& Layout, const int32 SubEdge)
	{
		const FDreamCityRoadStrip& Carriageway = Layout.Streets.Roads[SubEdge].Carriageway;
		return FVector2D::Distance(FVector2D(Carriageway.Left[0] + Carriageway.Right[0]) * 0.5, FVector2D(Carriageway.Left.Last() + Carriageway.Right.Last()) * 0.5);
	}

	int32 RaisedSubEdge(const FDreamCityLayout& Layout)
	{
		return Layout.Network.SubEdges.IndexOfByPredicate([](const FDreamCitySubEdge& SubEdge) { return SubEdge.Layer > 0; });
	}
}

namespace DreamCityViaductTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPiersSpacingTest, "DreamCity.Streets.Viaduct.PiersStandEvenlyAtMostASpacingApartUnderTheDeck",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPiersSpacingTest::RunTest(const FString& Parameters)
{
	const TArray<FDreamCityRoad> Roads = { RailRoad(TEXT("Rail"), { FVector(0, 0, 12), FVector(300, 0, 12) }, 1) };
	const FDreamCityLayout Layout = RunLayout(*this, RailInput(Roads), /*bAllowErrors=*/true);
	const int32 SubEdge = RaisedSubEdge(Layout);
	if (!TestTrue(TEXT("the rail is a road"), SubEdge != INDEX_NONE && !Layout.Streets.Roads[SubEdge].Carriageway.IsEmpty()))
	{
		return false;
	}
	TestEqual(TEXT("its class's spacing is on its surface"), Layout.Streets.Roads[SubEdge].PierSpacing, 3000.0);
	const double Length = DeckLength(Layout, SubEdge);
	TArray<FDreamCityPier> Piers = DreamCity::PlacePiers(Layout);
	const int32 Expected = FMath::CeilToInt32(Length / 3000.0);
	TestEqual(FString::Printf(TEXT("as many piers as a 30 m spacing asks of %.0f cm of deck"), Length), Piers.Num(), Expected);
	Piers.Sort([](const FDreamCityPier& A, const FDreamCityPier& B) { return A.Foot.X < B.Foot.X; });
	for (int32 Index = 0; Index < Piers.Num(); ++Index)
	{
		const FDreamCityPier& Pier = Piers[Index];
		TestTrue(TEXT("on the road"), Pier.SubEdge == Layout.Network.SubEdges[SubEdge].Id && FMath::IsNearlyZero(Pier.Foot.Y, 1.0));
		TestEqual(TEXT("on the ground, which is at 0"), Pier.Foot.Z, 0.0, 0.01);
		TestEqual(TEXT("under the deck, which is 12 m up and 1.2 m deep"), Pier.Top, 1080.0, 0.01);
		TestEqual(TEXT("the deck's width is the road's"), Pier.DeckWidth, 1600.0, 1.0);
		TestTrue(TEXT("along the road"), FMath::IsNearlyEqual(FMath::Abs(Pier.Along.X), 1.0, 1e-6));
		if (Index > 0)
		{
			TestTrue(FString::Printf(TEXT("no further than 30 m from the one before (%.1f)"), Pier.Foot.X - Piers[Index - 1].Foot.X),
				Pier.Foot.X - Piers[Index - 1].Foot.X <= 3000.0 + 1.0 && Pier.Foot.X - Piers[Index - 1].Foot.X > 1000.0);
		}
	}
	if (!Piers.IsEmpty())
	{
		const double Span = Length / Piers.Num();
		const FDreamCityRoadStrip& Carriageway = Layout.Streets.Roads[SubEdge].Carriageway;
		const double Start = FMath::Min(Carriageway.Left[0].X, Carriageway.Left.Last().X);
		TestEqual(TEXT("the first is half a span from the start of the deck"), Piers[0].Foot.X - Start, Span * 0.5, 1.0);
	}

	// A closer spacing gives more; none, none; and the same layout gives the same piers.
	const FDreamCityLayout Closer = RunLayout(*this, RailInput(Roads, 2000.0), /*bAllowErrors=*/true);
	TestEqual(TEXT("at 20 m, more"), DreamCity::PlacePiers(Closer).Num(), FMath::CeilToInt32(DeckLength(Closer, RaisedSubEdge(Closer)) / 2000.0));
	const FDreamCityLayout None = RunLayout(*this, RailInput(Roads, 0.0), /*bAllowErrors=*/true);
	TestEqual(TEXT("a class with no spacing has no piers"), DreamCity::PlacePiers(None).Num(), 0);
	TestEqual(TEXT("and the same layout, the same piers"), DreamCity::PlacePiers(Layout).Num(), Piers.Num());

	// A deck lying on the ground needs none, and neither does a sunken road, nor one on the ground.
	const FDreamCityLayout Low = RunLayout(*this, RailInput({ RailRoad(TEXT("Rail"), { FVector(0, 0, 2), FVector(300, 0, 2) }, 1) }), /*bAllowErrors=*/true);
	TestEqual(TEXT("a deck 2 m up, its underside under a metre, has none"), DreamCity::PlacePiers(Low).Num(), 0);
	const FDreamCityLayout Sunken = RunLayout(*this, RailInput({ RailRoad(TEXT("Rail"), { FVector(0, 0, -8), FVector(300, 0, -8) }, -1) }), /*bAllowErrors=*/true);
	TestEqual(TEXT("a sunken road has none"), DreamCity::PlacePiers(Sunken).Num(), 0);
	const FDreamCityLayout Ground = RunLayout(*this, RailInput({ RailRoad(TEXT("Rail"), { FVector(0, 0, 12), FVector(300, 0, 12) }, 0) }), /*bAllowErrors=*/true);
	TestEqual(TEXT("a road on the ground has none, whatever its height"), DreamCity::PlacePiers(Ground).Num(), 0);
	return true;
}
}

namespace DreamCityViaductTests
{
	using namespace DreamCityTests;

	/** The piers' feet along the rail, x in cm, in order. */
	TArray<double> PierXs(const FDreamCityLayout& Layout)
	{
		TArray<double> Xs;
		for (const FDreamCityPier& Pier : DreamCity::PlacePiers(Layout))
		{
			Xs.Add(Pier.Foot.X);
		}
		Xs.Sort();
		return Xs;
	}
}

namespace DreamCityViaductTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPiersLanesTest, "DreamCity.Streets.Viaduct.APierNeverStandsOnTheLanesOfARoadUnderTheDeck",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPiersLanesTest::RunTest(const FString& Parameters)
{
	// A rail 300 m long, piers at most 30 m apart, and a street 8 m wide across it at x = 135 m: its carriageway is 4 m either
	// side of that, and a pier's column 2 m long along the rail.
	const FDreamCityRoad Rail = RailRoad(TEXT("Rail"), { FVector(0, 0, 12), FVector(300, 0, 12) }, 1);
	const auto Clear = [this](const TArray<double>& Xs, const double Middle, const double Half, const TCHAR* What)
	{
		for (const double X : Xs)
		{
			TestTrue(FString::Printf(TEXT("no pier on %s (x = %.0f)"), What, X), FMath::Abs(X - Middle) >= Half + 100.0 - 1.0);
		}
	};
	const auto Spaced = [this](const TArray<double>& Xs, const double Under, const double Over, const TCHAR* What)
	{
		for (int32 Index = 1; Index < Xs.Num(); ++Index)
		{
			const bool bSpans = Xs[Index - 1] < Under && Xs[Index] > Over;
			TestTrue(FString::Printf(TEXT("%s: piers at most 30 m apart but where the deck spans the road (%.0f to %.0f)"), What, Xs[Index - 1], Xs[Index]),
				bSpans || Xs[Index] - Xs[Index - 1] <= 3000.0 + 1.0);
		}
	};
	// Its sidewalks, 2 m each side of the carriageway, are walked: a pier stands off them too, just past the street line.
	const FDreamCityRoad Street = MakeRoad(TEXT("Street"), { FVector2D(135, -100), FVector2D(135, 100) }, 8.0, 2.0);
	const TArray<double> OverStreet = PierXs(RunLayout(*this, RailInput({ Street, Rail }), /*bAllowErrors=*/true));
	Clear(OverStreet, 13500.0, 400.0, TEXT("the street's carriageway"));
	Clear(OverStreet, 13500.0, 600.0, TEXT("the street's sidewalks"));
	Spaced(OverStreet, 13500.0, 13500.0, TEXT("over a street"));
	TestTrue(TEXT("one stands each side of the street, just past its sidewalk"), OverStreet.ContainsByPredicate([](const double X) { return X < 13500.0 && X > 13500.0 - 1000.0; })
		&& OverStreet.ContainsByPredicate([](const double X) { return X > 13500.0 && X < 13500.0 + 1000.0; }));

	// An avenue 120 m wide: the deck spans it, a pier at each side.
	const FDreamCityRoad Avenue = MakeRoad(TEXT("Avenue"), { FVector2D(135, -100), FVector2D(135, 100) }, 120.0, 2.0);
	const TArray<double> OverAvenue = PierXs(RunLayout(*this, RailInput({ Avenue, Rail }), /*bAllowErrors=*/true));
	Clear(OverAvenue, 13500.0, 6000.0, TEXT("the avenue's carriageway"));
	Spaced(OverAvenue, 13500.0, 13500.0, TEXT("over an avenue"));
	TestTrue(TEXT("one stands each side of the avenue"), OverAvenue.ContainsByPredicate([](const double X) { return X < 7500.0 && X > 6500.0; })
		&& OverAvenue.ContainsByPredicate([](const double X) { return X > 19500.0 && X < 20500.0; }));

	// Two streets 15 m apart, their carriageways 7 m apart: too near for a pier each side, one between.
	const FDreamCityRoad West = MakeRoad(TEXT("West"), { FVector2D(130, -100), FVector2D(130, 100) }, 8.0, 0.0);
	const FDreamCityRoad East = MakeRoad(TEXT("East"), { FVector2D(145, -100), FVector2D(145, 100) }, 8.0, 0.0);
	const TArray<double> OverTwo = PierXs(RunLayout(*this, RailInput({ West, East, Rail }), /*bAllowErrors=*/true));
	Clear(OverTwo, 13000.0, 400.0, TEXT("the west street"));
	Clear(OverTwo, 14500.0, 400.0, TEXT("the east street"));
	TestEqual(TEXT("one pier between the two"), OverTwo.FilterByPredicate([](const double X) { return X > 13400.0 && X < 14100.0; }).Num(), 1);
	Spaced(OverTwo, 13000.0, 14500.0, TEXT("over two streets"));
	return true;
}
}

namespace DreamCityViaductTests
{
	using namespace DreamCityTests;

	/** How far a point lies from a line in plan, cm. */
	double DistanceToLine(const FVector2D& Point, TConstArrayView<FVector> Line)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D A(Line[Index]);
			const FVector2D B(Line[Index + 1]);
			const FVector2D AB = B - A;
			const double T = AB.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0) : 0.0;
			Best = FMath::Min(Best, FVector2D::Distance(Point, A + AB * T));
		}
		return Best;
	}

	/** Every pier of Layout -- its raised roads', its decks' -- against every way people walk on the ground under them: a
	 *  road's pier stands off the walkway's whole width, its column's narrowest half clear of it; a way on foot's slender
	 *  column off its line, 60 cm either side. */
	void ExpectWalkwaysClear(FAutomationTestBase& Test, const FDreamCityLayout& Layout, const TCHAR* What, int32& OutPiers)
	{
		TMap<FDreamCityId, int32> LayerOf;
		for (const FDreamCitySubEdge& Sub : Layout.Network.SubEdges)
		{
			LayerOf.Add(Sub.Id, Sub.Layer);
		}
		TArray<FDreamCityPier> Piers = DreamCity::PlacePiers(Layout);
		Piers.Append(DreamCity::PlaceDeckColumns(Layout));
		OutPiers += Piers.Num();
		for (const FDreamCityPier& Pier : Piers)
		{
			// A column is 150 cm across at the narrowest, a way on foot's 40 cm square.
			const double Half = Pier.bFoot ? 20.0 : 75.0;
			for (const FDreamCityWalkway& Walk : Layout.Traffic.Walkways)
			{
				const int32* Layer = LayerOf.Find(Walk.SubEdge);
				const bool bOnFoot = Walk.Kind == EDreamCityWalkwayKind::Sidewalk || Walk.Kind == EDreamCityWalkwayKind::Corner || Walk.Kind == EDreamCityWalkwayKind::Crossing;
				if (!bOnFoot || !Layer || *Layer != 0 || Walk.Points.Num() < 2)
				{
					continue;
				}
				const double Distance = DistanceToLine(FVector2D(Pier.Foot), Walk.Points);
				const double Kept = Pier.bFoot ? 60.0 : FMath::Max(Walk.Width * 0.5, 60.0);
				Test.TestTrue(FString::Printf(TEXT("%s: the pier at %s stands off the %s %s (%.0f cm from its line, %.0f wide)"), What, *FVector2D(Pier.Foot).ToString(),
					*StaticEnum<EDreamCityWalkwayKind>()->GetNameStringByValue(static_cast<int64>(Walk.Kind)), *Walk.Id.ToString(), Distance, Walk.Width),
					Distance >= Kept + Half - 1.0);
			}
		}
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPiersWalkwaysTest, "DreamCity.Streets.Viaduct.NoWayPeopleWalkRunsThroughAPier",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPiersWalkwaysTest::RunTest(const FString& Parameters)
{
	// A rail 300 m long, 12 m up, over: a street with 2 m sidewalks; a street joining it under the deck's edge, its corners
	// near the piers; an avenue; and a junction of four streets right under the deck, its corners and crossings round it.
	const FDreamCityRoad Rail = RailRoad(TEXT("Rail"), { FVector(0, 0, 12), FVector(300, 0, 12) }, 1);
	const FDreamCityRoad Street = MakeRoad(TEXT("Street"), { FVector2D(135, -100), FVector2D(135, 100) }, 8.0, 2.0);
	const FDreamCityRoad Joining = MakeRoad(TEXT("Joining"), { FVector2D(135, -12), FVector2D(220, -12) }, 8.0, 3.0);
	const FDreamCityRoad Avenue = MakeRoad(TEXT("Avenue"), { FVector2D(60, -100), FVector2D(60, 100) }, 20.0, 4.0);
	const FDreamCityRoad NorthSouth = MakeRoad(TEXT("NorthSouth"), { FVector2D(240, -100), FVector2D(240, 100) }, 8.0, 2.0);
	const FDreamCityRoad EastWest = MakeRoad(TEXT("EastWest"), { FVector2D(200, 2), FVector2D(290, 2) }, 8.0, 2.0);
	int32 Piers = 0;
	ExpectWalkwaysClear(*this, RunLayout(*this, RailInput({ Street, Rail }), /*bAllowErrors=*/true), TEXT("over a street"), Piers);
	ExpectWalkwaysClear(*this, RunLayout(*this, RailInput({ Street, Joining, Rail }), /*bAllowErrors=*/true), TEXT("over a street and one joining it"), Piers);
	ExpectWalkwaysClear(*this, RunLayout(*this, RailInput({ Avenue, Rail }), /*bAllowErrors=*/true), TEXT("over an avenue"), Piers);
	ExpectWalkwaysClear(*this, RunLayout(*this, RailInput({ NorthSouth, EastWest, Rail }), /*bAllowErrors=*/true), TEXT("over a junction"), Piers);
	TestTrue(FString::Printf(TEXT("piers were placed (%d)"), Piers), Piers > 12);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityViaductBakeTest, "DreamCity.Streets.Viaduct.ARaisedRoadIsBakedAsASlabAndPiersOfItsOwnKind",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityViaductBakeTest::RunTest(const FString& Parameters)
{
	const TArray<FDreamCityRoad> Roads = { RailRoad(TEXT("Rail"), { FVector(0, 0, 12), FVector(300, 0, 12) }, 1) };
	const auto Baked = [this](const FDreamCityLayoutInput& Input, TArray<FDreamCitySurfaceMesh>& OutSurfaces)
	{
		const FDreamCityLayout Layout = RunLayout(*this, Input, /*bAllowErrors=*/true);
		DreamCity::BakeStreets(Layout, OutSurfaces);
		return Layout;
	};
	TArray<FDreamCitySurfaceMesh> Surfaces;
	const FDreamCityLayout Layout = Baked(RailInput(Roads), Surfaces);
	const FDreamCitySurfaceMesh* Viaduct = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	if (!TestNotNull(TEXT("a surface of the viaduct kind"), Viaduct))
	{
		return false;
	}
	TestTrue(TEXT("with triangles"), Viaduct->Indices.Num() > 3 * 100);
	TestEqual(TEXT("whose material, none being given, is the plugin's"), DreamCity::SurfaceMaterialPath(*Viaduct), FString(TEXT("/DreamCity/Materials/Streets/MI_Viaduct")));
	float Lowest = TNumericLimits<float>::Max();
	float Highest = TNumericLimits<float>::Lowest();
	for (const FVector3f& Position : Viaduct->Positions)
	{
		Lowest = FMath::Min(Lowest, Position.Z);
		Highest = FMath::Max(Highest, Position.Z);
	}
	TestEqual(TEXT("piers stand into the ground a little"), static_cast<double>(Lowest), -50.0, 0.1);
	TestEqual(TEXT("and the slab's edges reach the surface of the deck, parapets standing 1.1 m above it"), static_cast<double>(Highest), 1310.0, 0.1);

	// With no piers, the slab alone, its underside 1.2 m below the deck.
	TArray<FDreamCitySurfaceMesh> Slab;
	Baked(RailInput(Roads, 0.0), Slab);
	const FDreamCitySurfaceMesh* Only = Slab.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	if (TestNotNull(TEXT("the slab is drawn without piers"), Only))
	{
		float Under = TNumericLimits<float>::Max();
		for (const FVector3f& Position : Only->Positions)
		{
			Under = FMath::Min(Under, Position.Z);
		}
		TestEqual(TEXT("its underside"), static_cast<double>(Under), 1080.0, 0.1);
		TestTrue(TEXT("and fewer triangles than with piers"), Only->Indices.Num() < Viaduct->Indices.Num());
	}

	// A city with no raised road bakes no surface of the kind: its bake is as it was.
	TArray<FDreamCitySurfaceMesh> Town;
	DreamCity::BakeStreets(RunLayout(*this, TownInput()), Town);
	TestFalse(TEXT("no viaduct without a raised road"), Town.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPierLightsTest, "DreamCity.Streets.Viaduct.WhereTheCitySaysEachPierCarriesAPanelOfLightOnEachFace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPierLightsTest::RunTest(const FString& Parameters)
{
	const TArray<FDreamCityRoad> Roads = { RailRoad(TEXT("Rail"), { FVector(0, 0, 12), FVector(300, 0, 12) }, 1) };
	FDreamCityLayout Layout = RunLayout(*this, RailInput(Roads), /*bAllowErrors=*/true);
	const TArray<FDreamCityPier> Piers = DreamCity::PlacePiers(Layout);
	TArray<FDreamCitySurfaceMesh> Dark;
	DreamCity::BakeStreets(Layout, Dark);
	TestFalse(TEXT("no panels where the city says nothing"), Dark.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::LightPanel; }));

	Layout.bPierLights = true;
	TArray<FDreamCitySurfaceMesh> Lit;
	DreamCity::BakeStreets(Layout, Lit);
	const FDreamCitySurfaceMesh* Panels = Lit.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::LightPanel; });
	if (!TestNotNull(TEXT("a surface of panels of light"), Panels) || !TestTrue(TEXT("under piers"), Piers.Num() > 3))
	{
		return false;
	}
	TestEqual(TEXT("whose material, none being given, is the plugin's"), DreamCity::SurfaceMaterialPath(*Panels), FString(TEXT("/DreamCity/Materials/Streets/MI_LightPanel")));
	TestEqual(TEXT("a panel on each of a column's four faces, two triangles each"), Panels->Indices.Num() / 3, Piers.Num() * 4 * 2);
	// Each corner just proud of its pier's column, between a little above the ground and a little below the cap.
	int32 Astray = 0;
	for (const FVector3f& Corner : Panels->Positions)
	{
		const FDreamCityPier* Nearest = Algo::MinElementBy(Piers, [&Corner](const FDreamCityPier& Pier) { return FVector::DistSquared2D(FVector(Corner), Pier.Foot); });
		const double Off = FVector::Dist2D(FVector(Corner), Nearest->Foot);
		const bool bHigh = Corner.Z >= Nearest->Foot.Z + DreamCity::PierLightFoot - 0.1 && Corner.Z <= Nearest->Top - 80.0 - DreamCity::PierLightHead + 0.1;
		Astray += Off < 400.0 && bHigh ? 0 : 1;
	}
	TestEqual(TEXT("every corner on its pier's column"), Astray, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityViaductGoreTest, "DreamCity.Streets.Viaduct.ARampPartsFromItsRoadAsOneDeckOutToTheGoresNose",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityViaductGoreTest::RunTest(const FString& Parameters)
{
	// Two raised roads 16 m wide leaving a node at x = 100 m, one on along X, the other parting from it 9.5 degrees to the
	// left: their facing edges are 3 m apart at x = 215 m and meet at x = 197 m. Between, the gore is paved at the decks'
	// height, its slab under it; past its nose, the gap between them is open.
	const TArray<FDreamCityRoad> Roads = { RailRoad(TEXT("Main"), { FVector(0, 0, 12), FVector(100, 0, 12), FVector(300, 0, 12) }, 1),
		RailRoad(TEXT("Ramp"), { FVector(100, 0, 12), FVector(250, 25, 12) }, 1) };
	const FDreamCityLayout Layout = RunLayout(*this, RailInput(Roads, 0.0), /*bAllowErrors=*/true);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(Layout, Surfaces);
	const FDreamCitySurfaceMesh* Viaduct = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	const FDreamCitySurfaceMesh* Carriageway = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Carriageway; });
	if (!TestNotNull(TEXT("a surface of the viaduct kind"), Viaduct) || !TestNotNull(TEXT("a carriageway"), Carriageway))
	{
		return false;
	}
	// The highest face of a surface facing Way over a point, cm; -1 where none is.
	const auto FaceAt = [](const FDreamCitySurfaceMesh& Surface, const FVector2D& Point, const double Way)
	{
		double Top = -1.0;
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector A(Surface.Positions[Surface.Indices[Index]]);
			const FVector B(Surface.Positions[Surface.Indices[Index + 1]]);
			const FVector C(Surface.Positions[Surface.Indices[Index + 2]]);
			const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
			if (FMath::Abs(Area) < 1e-6 || FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z * Way < 0.9)
			{
				continue;
			}
			const double W0 = ((B.X - Point.X) * (C.Y - Point.Y) - (C.X - Point.X) * (B.Y - Point.Y)) / Area;
			const double W1 = ((C.X - Point.X) * (A.Y - Point.Y) - (A.X - Point.X) * (C.Y - Point.Y)) / Area;
			if (W0 >= -1e-6 && W1 >= -1e-6 && 1.0 - W0 - W1 >= -1e-6)
			{
				Top = FMath::Max(Top, W0 * A.Z + W1 * B.Z + (1.0 - W0 - W1) * C.Z);
			}
		}
		return Top;
	};
	// Halfway across the gap between the two edges, where it is about 1.4 m wide, and where it is 5 m wide.
	const auto Gap = [](const double X)
	{
		const double Ramp = (X - 10000.0) * 25.0 / 150.0 - 800.0 / FMath::Cos(FMath::Atan(25.0 / 150.0));
		return FVector2D(X, (800.0 + Ramp) * 0.5);
	};
	const double Paved = FaceAt(*Carriageway, Gap(20600.0), 1.0);
	TestTrue(FString::Printf(TEXT("the gore is paved at the decks' height (%.0f cm)"), Paved), FMath::IsNearlyEqual(Paved, 1200.0, 2.0));
	const double Under = FaceAt(*Viaduct, Gap(20600.0), -1.0);
	TestTrue(FString::Printf(TEXT("its slab under it (%.0f cm)"), Under), FMath::IsNearlyEqual(Under, 1200.0 - DreamCity::DeckThickness, 2.0));
	TestEqual(TEXT("and open past its nose"), FaceAt(*Carriageway, Gap(22500.0), 1.0), -1.0);
	TestEqual(TEXT("nothing under it there"), FaceAt(*Viaduct, Gap(22500.0), -1.0), -1.0);

	// The same two roads on the ground: a street forking, the sliver between them the block's ground, no gore.
	const TArray<FDreamCityRoad> Streets = { RailRoad(TEXT("Main"), { FVector(0, 0, 0), FVector(100, 0, 0), FVector(300, 0, 0) }, 0),
		RailRoad(TEXT("Ramp"), { FVector(100, 0, 0), FVector(250, 25, 0) }, 0) };
	TestEqual(TEXT("no gore where two streets part"), DreamCity::Gores(RunLayout(*this, RailInput(Streets, 0.0), /*bAllowErrors=*/true)).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityViaductBendTest, "DreamCity.Streets.Viaduct.ABendsParapetsShowNothingThroughWhereTheyMeet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityViaductBendTest::RunTest(const FString& Parameters)
{
	// A raised road turning 45 degrees: along each edge its parapet's pieces meet at the bend, and on the inside of the turn
	// their inner faces part there. Seen from above, the parapet's top still runs on round the bend on either side.
	const TArray<FDreamCityRoad> Roads = { RailRoad(TEXT("Bend"), { FVector(0, 0, 12), FVector(100, 0, 12), FVector(170, 70, 12) }, 1) };
	const FDreamCityLayout Layout = RunLayout(*this, RailInput(Roads, 0.0), /*bAllowErrors=*/true);
	TArray<FDreamCitySurfaceMesh> Surfaces;
	DreamCity::BakeStreets(Layout, Surfaces);
	const FDreamCitySurfaceMesh* Viaduct = Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	const int32 SubEdge = RaisedSubEdge(Layout);
	if (!TestNotNull(TEXT("a surface of the viaduct kind"), Viaduct) || !TestTrue(TEXT("the raised road"), Layout.Streets.Roads.IsValidIndex(SubEdge)))
	{
		return false;
	}
	// The highest top facing up over a point, cm; -1 where none is.
	const auto TopAt = [Viaduct](const FVector2D& Point)
	{
		double Top = -1.0;
		for (int32 Index = 0; Index + 2 < Viaduct->Indices.Num(); Index += 3)
		{
			const FVector A(Viaduct->Positions[Viaduct->Indices[Index]]);
			const FVector B(Viaduct->Positions[Viaduct->Indices[Index + 1]]);
			const FVector C(Viaduct->Positions[Viaduct->Indices[Index + 2]]);
			const double Area = (B.X - A.X) * (C.Y - A.Y) - (C.X - A.X) * (B.Y - A.Y);
			if (FMath::Abs(Area) < 1e-6 || FVector::CrossProduct(B - A, C - A).GetSafeNormal().Z < 0.9)
			{
				continue;
			}
			const double W0 = ((B.X - Point.X) * (C.Y - Point.Y) - (C.X - Point.X) * (B.Y - Point.Y)) / Area;
			const double W1 = ((C.X - Point.X) * (A.Y - Point.Y) - (A.X - Point.X) * (C.Y - Point.Y)) / Area;
			if (W0 >= -1e-6 && W1 >= -1e-6 && 1.0 - W0 - W1 >= -1e-6)
			{
				Top = FMath::Max(Top, W0 * A.Z + W1 * B.Z + (1.0 - W0 - W1) * C.Z);
			}
		}
		return Top;
	};
	const FVector2D Bend(10000.0, 0.0);
	const FDreamCityRoadStrip& Carriageway = Layout.Streets.Roads[SubEdge].Carriageway;
	for (const TArray<FVector>* Edge : { &Carriageway.Left, &Carriageway.Right })
	{
		// The edge's corner at the bend, and a point half the parapet's thickness in from it, toward the bend's middle.
		const FVector* Corner = Algo::MinElementBy(*Edge, [&Bend](const FVector& Point) { return FVector2D::Distance(FVector2D(Point), Bend); });
		if (!TestNotNull(TEXT("the edge's corner at the bend"), Corner))
		{
			continue;
		}
		const FVector2D Inside = FVector2D(*Corner) + (Bend - FVector2D(*Corner)).GetSafeNormal() * 12.0;
		TestEqual(FString::Printf(TEXT("the parapet's top over (%.0f, %.0f)"), Inside.X, Inside.Y), TopAt(Inside), 1310.0, 1.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPiersDctTest, "DreamCity.City.Dct.AClassSaysHowFarApartItsRaisedRoadsPiersStand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPiersDctTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Result = DreamCity::Dct::Compile(TEXT("city A {\n  network {\n    class Rail { Width = 16m; Sidewalk = 0m; Piers = 25m; }\n    class Quiet { Piers = 0m; }\n    class Plain { Width = 8m; }\n  }\n  surfaces { Viaduct = \"/Game/City/MI_Concrete\"; }\n}"));
	TestFalse(TEXT("it compiles"), Result.HasErrors());
	const auto SpacingOf = [&Result](const TCHAR* Name)
	{
		const FDreamCityRoadClass* Class = Result.City.Classes.FindByPredicate([Name](const FDreamCityRoadClass& Each) { return Each.Name == FName(Name); });
		return Class ? Class->Street.PierSpacing : -1.0;
	};
	TestEqual(TEXT("a class says 25 m"), SpacingOf(TEXT("Rail")), 2500.0);
	TestEqual(TEXT("or none"), SpacingOf(TEXT("Quiet")), 0.0);
	TestEqual(TEXT("and says 30 m when it says nothing"), SpacingOf(TEXT("Plain")), 3000.0);
	const FDreamCityStreetMaterial* Concrete = Result.City.StreetMaterials.Find(TEXT("Viaduct"));
	if (TestNotNull(TEXT("the viaduct has a material of the city's"), Concrete))
	{
		TestEqual(TEXT("the one it names"), Concrete->Material, FString(TEXT("/Game/City/MI_Concrete")));
	}

	const FDreamCityDctResult TooClose = DreamCity::Dct::Compile(TEXT("city A {\n  network {\n    class Rail { Piers = 2m; }\n  }\n}"));
	TestTrue(TEXT("piers 2 m apart is an error"), TooClose.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Message.Contains(TEXT("Piers"));
	}));

	// A city says its piers carry panels of light, true or false, and nothing else; and gives the panels a material.
	TestFalse(TEXT("no lights unless the city says"), Result.City.bPierLights);
	const FDreamCityDctResult Lit = DreamCity::Dct::Compile(TEXT("city A {\n  PierLights = true;\n  surfaces { LightPanel = \"/Game/City/MI_Glow\"; }\n}"));
	TestTrue(TEXT("lights where it says"), Lit.City.bPierLights && !Lit.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; }));
	TestTrue(TEXT("the panels' material its own"), Lit.City.StreetMaterials.Contains(TEXT("LightPanel")));
	const FDreamCityDctResult Wrong = DreamCity::Dct::Compile(TEXT("city A {\n  PierLights = 3;\n}"));
	TestTrue(TEXT("PierLights = 3 is an error"), Wrong.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Message.Contains(TEXT("PierLights"));
	}));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
