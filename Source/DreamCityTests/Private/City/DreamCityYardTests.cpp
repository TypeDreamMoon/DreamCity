// Copyright DreamMoon. All Rights Reserved.

// The ground round the buildings (City.md, Yards): a lot whose district dresses its yards is its building's ground, its ways
// out and its yards, meeting edge to edge; each yard is of its place round the building -- before it, beside it, behind it,
// at a corner -- and each edge says what lies across it; the land of a block no lot holds is a courtyard that knows the
// buildings round it. A district that dresses none is built as it was; a yard keeps its identity when the roads are nudged,
// and a door moved moves only the ground beside it. A zone says the yard grammar of what it covers in its district's place,
// and a landmark says its own.

#include "Curve/PolygonIntersectionUtils.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLayout.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCityYards.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include <cmath>

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityYardTests
{
	using FPolygon = UE::Geometry::FGeneralPolygon2d;

	/** Four blocks inside a ring road, quartered by two streets. The west two dress their yards; the east two do not. Lots go
	 *  22 m deep from each street, so each block keeps a courtyard; houses stand back from every line, a door at the front
	 *  and one at the back. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/House.dcg";
import "@dreamcity/grammars/Gardens.dcg";

city Yarded(Seed = 5)
{
    Boundary = rect(Size = (260m, 180m), Center = (120m, 80m));

    network {
        Ring  = polygon((0m, 0m), (240m, 0m), (240m, 160m), (0m, 160m), Class = Road);
        Main  = line((-10m, 80m), (250m, 80m), Class = Road);
        Cross = line((120m, -10m), (120m, 170m), Class = Road);
        class Road { Width = 8m; Sidewalk = 2m; }
    }

    district West {
        Where    = block.x < 120m;
        Fill     = none;
        Lots     = subdivide(Frontage = 16m .. 20m, MaxDepth = 22m, MinArea = 100m2, Inner = Courtyard);
        Height   = 7m .. 9m;
        Setback  = setback(Street = 4m, Sides = 2m, Rear = 4m);
        Coverage = 40% .. 60%;
        Grammar  = House;
        {Yard}
    }

    district East {
        Where    = else;
        Fill     = none;
        Lots     = subdivide(Frontage = 16m .. 20m, MaxDepth = 22m, MinArea = 100m2, Inner = Courtyard);
        Height   = 7m .. 9m;
        Setback  = setback(Street = 4m, Sides = 2m, Rear = 4m);
        Grammar  = House;
    }
}
)DCT");

	/** A house: a box of its height, a door in the middle of each front -- or as far along it as lot.door_at says -- and one at
	 *  each back. */
	const TCHAR* const House = TEXT(R"DCG(grammar House(Kit = "@dreamcity/kits/Box")
{
    Lot    -> extrude(lot.height) Mass
    Mass   -> comp(Faces) { Front: Facade  Side: Wall  Back: Rear  Top: Roof }
    Facade -> Wall Door
    Rear   -> Wall Back
    Wall   -> mesh(Kit.Panel, Fit = Stretch)
    Door   -> point("door", Place = lot.door_at > 0 ? lot.door_at : 0.5)
    Back   -> point("door")
    Roof   -> poly(Material = "/Game/M_Roof")
}
)DCG");

	/** The yards' grammar: grass over every yard. */
	const TCHAR* const Gardens = TEXT(R"DCG(grammar Gardens(Kit = "@dreamcity/kits/Box", Yard = true)
{
    FrontYard  -> Lawn
    SideYard   when yard.depth < 80cm -> nil
    SideYard   -> Lawn
    BackYard   -> Lawn
    CornerYard -> Lawn
    Courtyard  -> Lawn
    Spare      -> Lawn
    Door       -> nil
    Lawn       -> poly(Material = "/Game/M_Grass")
}
)DCG");

	DreamCityTests::FFileTable Files(const bool bYards)
	{
		DreamCityTests::FFileTable Table = DreamCityTests::SmallFiles();
		Table.Texts.Add(TEXT("Cities/Yarded.dct"), FString(Town).Replace(TEXT("{Yard}"), bYards ? TEXT("Yard     = Gardens;") : TEXT("")));
		Table.Texts.Add(TEXT("Lib/grammars/House.dcg"), House);
		Table.Texts.Add(TEXT("Lib/grammars/Gardens.dcg"), Gardens);
		return Table;
	}

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test, const bool bYards = true)
	{
		const DreamCityTests::FFileTable Table = Files(bYards);
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Yarded.dct"), DreamCityTests::SmallSources(Table));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	FPolygon PolygonOf(const TArray<FVector2D>& Ring)
	{
		FPolygon Polygon(Ring);
		if (Polygon.GetOuter().IsClockwise())
		{
			Polygon.Reverse();
		}
		return Polygon;
	}

	double AreaOf(const TArray<FPolygon>& Polygons)
	{
		double Area = 0.0;
		for (const FPolygon& Polygon : Polygons)
		{
			Area += Polygon.SignedArea();
		}
		return Area;
	}

	double AreaOf(const TArray<FVector2D>& Ring)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			Twice += FVector2D::CrossProduct(Ring[Index], Ring[(Index + 1) % Ring.Num()]);
		}
		return Twice * 0.5;
	}

	TArray<FPolygon> Meet(const TArray<FPolygon>& A, const TArray<FPolygon>& B)
	{
		TArray<FPolygon> Out;
		UE::Geometry::PolygonsIntersection(A, B, Out);
		return Out;
	}

	TArray<FPolygon> Less(const TArray<FPolygon>& A, const TArray<FPolygon>& B)
	{
		TArray<FPolygon> Out;
		UE::Geometry::PolygonsDifference(A, B, Out);
		return Out;
	}

	TArray<FPolygon> Join(const TArray<FPolygon>& A)
	{
		TArray<FPolygon> Out;
		UE::Geometry::PolygonsUnion(A, Out, /*bCopyInputOnFailure=*/false);
		return Out;
	}

	/** The building's ground on a lot: its masses' bottoms, on the lot. */
	TArray<FPolygon> BuildingOf(const FDreamCityBuiltCity& Built, const int32 Lot)
	{
		TArray<FPolygon> Footprints;
		for (const FDreamCityGrammarFootprint& Footprint : Built.Buildings[Lot].Footprints)
		{
			Footprints.Add(PolygonOf(Footprint.Points));
		}
		return Footprints.IsEmpty() ? TArray<FPolygon>() : Meet(Join(Footprints), { PolygonOf(Built.Layout.Lots[Lot].Polygon) });
	}

	TArray<const FDreamCityYard*> YardsOf(const FDreamCityLayout& Layout, const FDreamCityId& Lot)
	{
		TArray<const FDreamCityYard*> Out;
		for (const FDreamCityYard& Yard : Layout.Yards)
		{
			if (Yard.Lot == Lot)
			{
				Out.Add(&Yard);
			}
		}
		return Out;
	}

	bool IsWay(const FDreamCityYard& Yard)
	{
		return Yard.Kind == EDreamCityYardKind::Door || Yard.Kind == EDreamCityYardKind::Drive;
	}

	/** The middle of each edge of a yard, with the edge, for matching edges of two yards on one line. */
	bool EdgeAt(const FDreamCityYard& Yard, const FVector2D& Point, const FVector2D& Along, int32& OutEdge)
	{
		for (int32 Edge = 0; Edge < Yard.Polygon.Num(); ++Edge)
		{
			const FVector2D A = Yard.Polygon[Edge];
			const FVector2D B = Yard.Polygon[(Edge + 1) % Yard.Polygon.Num()];
			const FVector2D Ab = B - A;
			const double T = Ab.SizeSquared() > 0.0 ? FMath::Clamp(FVector2D::DotProduct(Point - A, Ab) / Ab.SizeSquared(), 0.0, 1.0) : 0.0;
			if (FVector2D::Distance(Point, A + Ab * T) < 0.01 && FMath::Abs(FVector2D::DotProduct(Ab.GetSafeNormal(), Along)) > 0.999)
			{
				OutEdge = Edge;
				return true;
			}
		}
		return false;
	}

	/** The yards' identities of each lot both layouts make. */
	void KeptYards(const FDreamCityLayout& Before, const FDreamCityLayout& After, int32& OutYards, int32& OutKept)
	{
		TSet<FDreamCityId> Lots;
		for (const FDreamCityLot& Lot : After.Lots)
		{
			Lots.Add(Lot.Id);
		}
		TSet<FDreamCityId> Made;
		for (const FDreamCityYard& Yard : After.Yards)
		{
			Made.Add(Yard.Id);
		}
		for (const FDreamCityYard& Yard : Before.Yards)
		{
			if (Yard.Lot.IsValid() && !Lots.Contains(Yard.Lot))
			{
				continue;
			}
			++OutYards;
			OutKept += Made.Contains(Yard.Id) ? 1 : 0;
		}
	}
}

namespace DreamCityYardTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsPartitionTest, "DreamCity.Yards.Cut.ALotIsItsBuildingsGroundItsWaysAndItsYardsWithNothingLeftOver",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsPartitionTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	int32 Laid = 0;
	int32 Crumbs = 0;
	for (int32 Index = 0; Index < Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& Lot = Layout.Lots[Index];
		const TArray<const FDreamCityYard*> Yards = YardsOf(Layout, Lot.Id);
		if (Yards.IsEmpty())
		{
			continue;
		}
		++Laid;
		const TArray<FPolygon> Land = { PolygonOf(Lot.Polygon) };
		const TArray<FPolygon> Building = BuildingOf(Built, Index);
		TArray<FPolygon> Pieces;
		for (const FDreamCityYard* Yard : Yards)
		{
			TestTrue(TEXT("a yard is wound counter-clockwise"), AreaOf(Yard->Polygon) > 0.0);
			TestEqual(TEXT("a yard has an edge for each corner"), Yard->Edges.Num(), Yard->Polygon.Num());
			const FPolygon Piece = PolygonOf(Yard->Polygon);
			TestTrue(FString::Printf(TEXT("yard %s lies on its lot"), *Yard->Id.ToString()), AreaOf(Less({ Piece }, Land)) <= 1.0);
			TestTrue(FString::Printf(TEXT("yard %s stands off its building"), *Yard->Id.ToString()), AreaOf(Meet({ Piece }, Building)) <= 1.0);
			for (const FPolygon& Other : Pieces)
			{
				TestTrue(FString::Printf(TEXT("yard %s overlaps no other of its lot"), *Yard->Id.ToString()), AreaOf(Meet({ Piece }, { Other })) <= 1.0);
			}
			Pieces.Add(Piece);
		}
		// What no yard and no way holds is the building's ground, and crumbs too thin to be yards: the lot's area is theirs.
		TArray<FPolygon> Taken = Pieces;
		Taken.Append(Building);
		double Left = 0.0;
		for (const FPolygon& Rest : Less(Land, Join(Taken)))
		{
			const double Area = Rest.SignedArea();
			const double Perimeter = Rest.GetOuter().Perimeter();
			Left += Area;
			if (Area <= 1.0)
			{
				continue;
			}
			++Crumbs;
			TestTrue(FString::Printf(TEXT("what lot %s leaves is a crumb thinner than a yard (%.1f cm2 over %.1f cm)"), *Lot.Id.ToString(), Area, Perimeter),
				2.0 * Area / FMath::Max(Perimeter, 1.0) < DreamCity::Yards::LeastWidth);
		}
		double Sum = AreaOf(Building) + Left;
		for (const FDreamCityYard* Yard : Yards)
		{
			Sum += AreaOf(Yard->Polygon);
		}
		TestTrue(FString::Printf(TEXT("lot %s is its building, its ways and its yards, to a square centimetre (%.2f cm2 apart)"), *Lot.Id.ToString(), AreaOf(Land) - Sum),
			FMath::Abs(AreaOf(Land) - Sum) <= 1.0);
	}
	TestTrue(FString::Printf(TEXT("the west's lots have yards (%d)"), Laid), Laid >= 10);
	AddInfo(FString::Printf(TEXT("%d lots laid out in yards, %d crumbs left to their buildings"), Laid, Crumbs));
	const FDreamCityId West = DreamCity::DistrictId(Layout.City, TEXT("West"));
	for (const FDreamCityYard& Yard : Layout.Yards)
	{
		const int32 Lot = Yard.Lot.IsValid() ? Layout.FindLot(Yard.Lot) : INDEX_NONE;
		TestTrue(TEXT("only the west's lots have yards"), !Yard.Lot.IsValid() || (Lot != INDEX_NONE && Layout.Lots[Lot].District == West));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsKindsTest, "DreamCity.Yards.Cut.EachYardIsOfItsPlaceRoundTheBuilding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsKindsTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	int32 Plain = 0;
	int32 Corners = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const TArray<const FDreamCityYard*> Yards = YardsOf(Layout, Lot.Id);
		if (Yards.IsEmpty())
		{
			continue;
		}
		TMap<EDreamCityYardKind, int32> Count;
		TSet<FDreamCityId> Streets;
		for (const FDreamCityYard* Yard : Yards)
		{
			++Count.FindOrAdd(Yard->Kind);
			if (Yard->Kind == EDreamCityYardKind::Front)
			{
				for (const FDreamCityLotEdge& Edge : Yard->Edges)
				{
					if (Edge.Category == EDreamCityEdgeCategory::Front && Edge.Neighbor.IsValid())
					{
						Streets.Add(Edge.Neighbor);
					}
				}
			}
		}
		// A corner lot faces two streets, or one round a corner of it: the ring road's corners are one road's.
		bool bTurns = false;
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Front && Lot.Edges[0].Category == EDreamCityEdgeCategory::Front)
			{
				const FVector2D First = (Lot.Polygon[1] - Lot.Polygon[0]).GetSafeNormal();
				const FVector2D This = (Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()] - Lot.Polygon[Edge]).GetSafeNormal();
				bTurns |= FVector2D::DotProduct(First, This) < FMath::Cos(FMath::DegreesToRadians(40.0));
			}
		}
		const bool bTwoStreets = Lot.Values.FindRef(DreamCity::LotValues::Corner) > 0.0;
		const bool bCorner = bTwoStreets || bTurns;
		if (!bCorner && !Lot.bInner)
		{
			// Before it, two gaps beside it and a yard behind: the door's path parts the front in two.
			++Plain;
			TestTrue(FString::Printf(TEXT("lot %s has a front yard"), *Lot.Id.ToString()), Count.FindRef(EDreamCityYardKind::Front) >= 1);
			TestEqual(FString::Printf(TEXT("lot %s has a gap each side"), *Lot.Id.ToString()), Count.FindRef(EDreamCityYardKind::Side), 2);
			TestTrue(FString::Printf(TEXT("lot %s has a yard behind"), *Lot.Id.ToString()), Count.FindRef(EDreamCityYardKind::Back) >= 1);
			TestEqual(FString::Printf(TEXT("lot %s has no corner"), *Lot.Id.ToString()), Count.FindRef(EDreamCityYardKind::Corner), 0);
			TestTrue(FString::Printf(TEXT("lot %s has its front door's way"), *Lot.Id.ToString()), Count.FindRef(EDreamCityYardKind::Door) >= 1);
		}
		else if (bCorner)
		{
			++Corners;
			TestEqual(FString::Printf(TEXT("corner lot %s has its corner"), *Lot.Id.ToString()), Count.FindRef(EDreamCityYardKind::Corner), 1);
			TestTrue(FString::Printf(TEXT("corner lot %s faces its streets from its front yards"), *Lot.Id.ToString()), Streets.Num() >= (bTwoStreets ? 2 : 1));
		}
	}
	TestTrue(FString::Printf(TEXT("plain lots looked at (%d)"), Plain), Plain >= 4);
	TestTrue(FString::Printf(TEXT("corner lots looked at (%d)"), Corners), Corners >= 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsEdgesTest, "DreamCity.Yards.Cut.EveryEdgeSaysWhatLiesAcrossIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsEdgesTest::RunTest(const FString& Parameters)
{
	namespace Tags = DreamCity::YardEdgeTags;
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TMap<FDreamCityId, const FDreamCityYard*> ById;
	for (const FDreamCityYard& Yard : Layout.Yards)
	{
		ById.Add(Yard.Id, &Yard);
	}
	int32 Shared = 0;
	int32 Walls = 0;
	for (const FDreamCityYard& Yard : Layout.Yards)
	{
		for (int32 Edge = 0; Edge < Yard.Edges.Num(); ++Edge)
		{
			const FDreamCityLotEdge& Line = Yard.Edges[Edge];
			if (Line.Category == EDreamCityEdgeCategory::Back)
			{
				++Walls;
				TestTrue(TEXT("a yard's back is a building"), Line.Tags.Contains(Tags::Building) && Layout.FindLot(Line.Neighbor) != INDEX_NONE);
			}
			if (Line.Tags.Contains(Tags::Seam))
			{
				const FDreamCityYard* const* Other = ById.Find(Line.Neighbor);
				TestTrue(TEXT("a seam is with another yard of the same lot"), Other && (*Other)->Lot == Yard.Lot && *Other != &Yard);
			}
			if (Line.Tags.Contains(Tags::Path) && !Line.Tags.Contains(Tags::Lot))
			{
				const FDreamCityYard* const* Way = ById.Find(Line.Neighbor);
				TestTrue(TEXT("a path is a way out"), Way && IsWay(**Way));
			}
			if (!Line.Tags.Contains(Tags::Lot) || !Yard.Lot.IsValid() || IsWay(Yard))
			{
				continue;
			}
			TestTrue(TEXT("across a lot's line is a lot"), Layout.FindLot(Line.Neighbor) != INDEX_NONE && Line.Neighbor != Yard.Lot);
			if (!Line.Tags.Contains(Tags::Yard))
			{
				TestTrue(TEXT("this side builds on a line no yard shares"), Line.Tags.Contains(Tags::Own));
				continue;
			}
			// The yard across, on the same line: one of the two builds on it.
			const FVector2D A = Yard.Polygon[Edge];
			const FVector2D B = Yard.Polygon[(Edge + 1) % Yard.Polygon.Num()];
			const FVector2D Middle = (A + B) * 0.5;
			bool bFound = false;
			for (const FDreamCityYard& Other : Layout.Yards)
			{
				int32 Across = INDEX_NONE;
				if (Other.Lot == Line.Neighbor && !IsWay(Other) && EdgeAt(Other, Middle, (B - A).GetSafeNormal(), Across))
				{
					bFound = true;
					++Shared;
					TestTrue(TEXT("one side of a shared line builds on it"), Line.Tags.Contains(Tags::Own) != Other.Edges[Across].Tags.Contains(Tags::Own));
					break;
				}
			}
			TestTrue(TEXT("the yard across is found"), bFound);
		}
	}
	TestTrue(FString::Printf(TEXT("shared lines looked at (%d)"), Shared), Shared >= 4);
	TestTrue(FString::Printf(TEXT("walls looked at (%d)"), Walls), Walls >= 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsCourtyardTest, "DreamCity.Yards.Courtyard.ABlocksLandNoLotHoldsIsACourtyardThatKnowsTheLotsRoundIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsCourtyardTest::RunTest(const FString& Parameters)
{
	namespace Tags = DreamCity::YardEdgeTags;
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	int32 Courtyards = 0;
	for (const FDreamCityYard& Yard : Layout.Yards)
	{
		// Open land along a street -- a scrap at a block's corner -- is spare; what the lots shut in is a courtyard.
		if (Yard.Lot.IsValid() || Yard.Kind != EDreamCityYardKind::Courtyard)
		{
			TestTrue(TEXT("spare land faces a street"), Yard.Lot.IsValid() || Yard.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; }));
			continue;
		}
		++Courtyards;
		TestTrue(TEXT("a courtyard is big"), Yard.Area > 400.0 * 10000.0);
		TSet<FDreamCityId> Round;
		for (const FDreamCityLotEdge& Edge : Yard.Edges)
		{
			TestTrue(TEXT("a courtyard faces no street"), Edge.Category != EDreamCityEdgeCategory::Front);
			if (Edge.Tags.Contains(Tags::Lot))
			{
				const int32 Lot = Layout.FindLot(Edge.Neighbor);
				TestTrue(TEXT("a courtyard's edge is along a lot of its block"), Lot != INDEX_NONE && Layout.Lots[Lot].Face == Yard.Block);
				Round.Add(Edge.Neighbor);
			}
		}
		TestTrue(FString::Printf(TEXT("a courtyard knows the lots round it (%d)"), Round.Num()), Round.Num() >= 6);
		// And they know it: their back yards' edges along it say so.
		int32 Facing = 0;
		for (const FDreamCityYard& Other : Layout.Yards)
		{
			if (Other.Block == Yard.Block && Other.Lot.IsValid())
			{
				Facing += Other.Edges.ContainsByPredicate([&Yard](const FDreamCityLotEdge& Edge) { return Edge.Neighbor == Yard.Id && Edge.Tags.Contains(Tags::Courtyard); }) ? 1 : 0;
			}
		}
		TestTrue(FString::Printf(TEXT("the yards round it face it (%d)"), Facing), Facing >= 4);
	}
	TestEqual(TEXT("the two west blocks keep a courtyard each"), Courtyards, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsWaysTest, "DreamCity.Yards.Ways.ADoorsWayIsCarvedOutOfItsYard",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsWaysTest::RunTest(const FString& Parameters)
{
	namespace Tags = DreamCity::YardEdgeTags;
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TMap<FDreamCityId, const FDreamCityConnection*> Ways;
	for (const FDreamCityConnection& Connection : Layout.Connections)
	{
		Ways.Add(Connection.Source, &Connection);
	}
	int32 Connected = 0;
	int32 Landings = 0;
	for (const FDreamCityYard& Way : Layout.Yards)
	{
		if (!IsWay(Way))
		{
			continue;
		}
		const FDreamCityConnection* const* Connection = Ways.Find(Way.Way);
		TestTrue(TEXT("a way is a way out's"), Connection != nullptr);
		if (!Connection)
		{
			continue;
		}
		TestEqual(TEXT("a way meets a street as its way out does"), Way.bConnected, (*Connection)->bConnected);
		TestTrue(TEXT("a way starts at its building"), Way.Edges.IsValidIndex(0) && Way.Edges[0].Category == EDreamCityEdgeCategory::Back);
		const double Length = (*Connection)->bConnected ? FVector2D::Distance(FVector2D((*Connection)->From), FVector2D((*Connection)->StreetLine)) : DreamCity::Yards::DoorLanding;
		TestTrue(FString::Printf(TEXT("way %s is as big as its strip (%.0f of %.0f cm2)"), *Way.Id.ToString(), Way.Area, Length * (*Connection)->Width),
			Way.Area > 0.5 * Length * (*Connection)->Width && Way.Area <= Length * (*Connection)->Width + 1.0);
		if (Way.bConnected)
		{
			++Connected;
			TestTrue(TEXT("a way that meets a street faces it"), Way.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; }));
		}
		else
		{
			++Landings;
		}
		// The yards of its lot are carved round it, and say so.
		const FPolygon Ground = PolygonOf(Way.Polygon);
		int32 Beside = 0;
		for (const FDreamCityYard& Yard : Layout.Yards)
		{
			if (&Yard == &Way || Yard.Lot != Way.Lot)
			{
				continue;
			}
			TestTrue(TEXT("no yard overlaps a way"), AreaOf(Meet({ PolygonOf(Yard.Polygon) }, { Ground })) <= 1.0);
			Beside += Yard.Edges.ContainsByPredicate([&Way](const FDreamCityLotEdge& Edge) { return Edge.Neighbor == Way.Id && Edge.Tags.Contains(Tags::Path); }) ? 1 : 0;
		}
		TestTrue(TEXT("the yards beside a way say it is there"), Beside >= 1);
	}
	TestTrue(FString::Printf(TEXT("front doors met to their streets (%d)"), Connected), Connected >= 10);
	TestTrue(FString::Printf(TEXT("back doors given landings (%d)"), Landings), Landings >= 10);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsUnchangedTest, "DreamCity.Yards.Unchanged.ADistrictWithNoYardIsBuiltAsBefore",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsUnchangedTest::RunTest(const FString& Parameters)
{
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(Compile(*this, false));
	const FDreamCityBuiltCity Yarded = DreamCity::Project::BuildCity(Compile(*this, true));
	TestEqual(TEXT("a city that dresses no yard lays none"), Plain.Layout.Yards.Num(), 0);
	TestTrue(TEXT("one that does lays some"), Yarded.Layout.Yards.Num() > 0);
	TestEqual(TEXT("the same lots"), Yarded.Layout.Lots.Num(), Plain.Layout.Lots.Num());
	if (Yarded.Layout.Lots.Num() != Plain.Layout.Lots.Num())
	{
		return true;
	}
	int32 Different = 0;
	for (int32 Index = 0; Index < Plain.Layout.Lots.Num(); ++Index)
	{
		const FDreamCityLot& A = Plain.Layout.Lots[Index];
		const FDreamCityLot& B = Yarded.Layout.Lots[Index];
		bool bSame = A.Id == B.Id && A.Polygon == B.Polygon && A.Values.OrderIndependentCompareEqual(B.Values) && A.Edges.Num() == B.Edges.Num();
		for (int32 Edge = 0; bSame && Edge < A.Edges.Num(); ++Edge)
		{
			bSame &= A.Edges[Edge].Category == B.Edges[Edge].Category && A.Edges[Edge].Neighbor == B.Edges[Edge].Neighbor && A.Edges[Edge].Tags == B.Edges[Edge].Tags;
		}
		const FDreamCityGrammarOutput& PlainBuilding = Plain.Buildings[Index];
		const FDreamCityGrammarOutput& YardedBuilding = Yarded.Buildings[Index];
		bSame &= PlainBuilding.Instances.Num() == YardedBuilding.Instances.Num() && PlainBuilding.Points.Num() == YardedBuilding.Points.Num();
		for (int32 Piece = 0; bSame && Piece < PlainBuilding.Instances.Num(); ++Piece)
		{
			bSame &= PlainBuilding.Instances[Piece].Instance == YardedBuilding.Instances[Piece].Instance
				&& PlainBuilding.Instances[Piece].Transform.Equals(YardedBuilding.Instances[Piece].Transform, 0.0);
		}
		Different += bSame ? 0 : 1;
	}
	TestEqual(TEXT("every lot and its building is as it was, to the bit"), Different, 0);
	TestEqual(TEXT("and every way out"), Yarded.Layout.Connections.Num(), Plain.Layout.Connections.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsPerturbationTest, "DreamCity.Yards.Perturbation.YardsKeepTheirIdentitiesNudgedEightWays",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsPerturbationTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Before = DreamCity::Project::BuildCity(City);
	const auto Nudged = [&City](const TFunctionRef<void(double&, double&)> Move)
	{
		FDreamCityCompiledCity Moved = City;
		for (FDreamCityRoad& Road : Moved.Definition.Roads)
		{
			for (FVector& Point : Road.Points)
			{
				Move(Point.X, Point.Y);
			}
		}
		return DreamCity::Project::BuildCity(Moved);
	};
	// By the last bit of each coordinate: the same yards, each the same.
	{
		FRandomStream Stream(3);
		const FDreamCityBuiltCity After = Nudged([&Stream](double& X, double& Y)
		{
			X = std::nextafter(X, Stream.FRand() < 0.5f ? -HUGE_VAL : HUGE_VAL);
			Y = std::nextafter(Y, Stream.FRand() < 0.5f ? -HUGE_VAL : HUGE_VAL);
		});
		TestEqual(TEXT("nudged by its last bits, as many yards"), After.Layout.Yards.Num(), Before.Layout.Yards.Num());
		int32 Same = 0;
		for (int32 Index = 0; Index < FMath::Min(After.Layout.Yards.Num(), Before.Layout.Yards.Num()); ++Index)
		{
			Same += After.Layout.Yards[Index].Id == Before.Layout.Yards[Index].Id && After.Layout.Yards[Index].Polygon.Num() == Before.Layout.Yards[Index].Polygon.Num() ? 1 : 0;
		}
		TestEqual(TEXT("and each the same"), Same, Before.Layout.Yards.Num());
	}
	// By a tenth of a millimetre, eight ways: the yards of the lots kept keep their identities, on average.
	int32 Yards = 0;
	int32 Kept = 0;
	for (int32 Way = 0; Way < 8; ++Way)
	{
		FRandomStream Stream(Way);
		const FDreamCityBuiltCity After = Nudged([&Stream](double& X, double& Y)
		{
			const double Angle = Stream.FRand() * UE_DOUBLE_TWO_PI;
			X += 0.01 * FMath::Cos(Angle);
			Y += 0.01 * FMath::Sin(Angle);
		});
		KeptYards(Before.Layout, After.Layout, Yards, Kept);
	}
	const double Share = Yards > 0 ? static_cast<double>(Kept) / Yards : 0.0;
	AddInfo(FString::Printf(TEXT("nudged a tenth of a millimetre eight ways, %d of %d yards of the lots kept keep their identities (%.1f%%)"), Kept, Yards, Share * 100.0));
	TestTrue(TEXT("the yards of the lots kept keep their identities"), Share >= 0.98);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsDoorTest, "DreamCity.Yards.Doors.MovingADoorChangesOnlyTheYardsBesideIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsDoorTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	const FDreamCityBuiltCity Before = DreamCity::Project::BuildCity(City);
	// A plain lot of the west, its door moved along its front.
	const FDreamCityLot* Moved = nullptr;
	for (const FDreamCityLot& Lot : Before.Layout.Lots)
	{
		if (!Lot.bInner && Lot.Values.FindRef(DreamCity::LotValues::Corner) == 0.0 && !YardsOf(Before.Layout, Lot.Id).IsEmpty())
		{
			Moved = &Lot;
			break;
		}
	}
	if (!TestNotNull(TEXT("a plain lot with yards"), Moved))
	{
		return false;
	}
	const TStrongObjectPtr<UDreamCityOverrides> Overrides(NewObject<UDreamCityOverrides>(GetTransientPackage()));
	Overrides->FindOrAddLot(Moved->Id).Values.Add(TEXT("door_at"), 0.25);
	const FDreamCityBuiltCity After = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides.Get());
	TSet<FDreamCityId> Beside = { Moved->Id };
	for (const FDreamCityLotEdge& Edge : Moved->Edges)
	{
		Beside.Add(Edge.Neighbor);
	}
	TMap<FDreamCityId, const FDreamCityYard*> Now;
	for (const FDreamCityYard& Yard : After.Layout.Yards)
	{
		Now.Add(Yard.Id, &Yard);
	}
	int32 Changed = 0;
	int32 ChangedElsewhere = 0;
	for (const FDreamCityYard& Yard : Before.Layout.Yards)
	{
		const FDreamCityYard* const* Found = Now.Find(Yard.Id);
		bool bSame = Found && (*Found)->Polygon == Yard.Polygon && (*Found)->Edges.Num() == Yard.Edges.Num();
		for (int32 Edge = 0; bSame && Edge < Yard.Edges.Num(); ++Edge)
		{
			bSame &= (*Found)->Edges[Edge].Tags == Yard.Edges[Edge].Tags && (*Found)->Edges[Edge].Neighbor == Yard.Edges[Edge].Neighbor;
		}
		if (bSame)
		{
			continue;
		}
		++Changed;
		ChangedElsewhere += Beside.Contains(Yard.Lot) ? 0 : 1;
	}
	TestTrue(TEXT("moving the door changes the ground beside it"), Changed > 0);
	TestEqual(TEXT("and nothing of any lot not beside it"), ChangedElsewhere, 0);
	TestEqual(TEXT("as many yards elsewhere"), After.Layout.Yards.Num() - YardsOf(After.Layout, Moved->Id).Num(), Before.Layout.Yards.Num() - YardsOf(Before.Layout, Moved->Id).Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsCompileTest, "DreamCity.Yards.Compile.AYardGrammarIsNamedAsADistrictsYardAndReadsYardValues",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsCompileTest::RunTest(const FString& Parameters)
{
	const auto Codes = [](const FDreamCityCompiledCity& City)
	{
		TArray<FString> Out;
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			Out.Add(Diagnostic.Code);
		}
		return Out;
	};
	const auto CompileWith = [](const FString& Yard, const FString& Grammar, const FString& YardGrammar)
	{
		DreamCityTests::FFileTable Table = Files(false);
		Table.Texts[TEXT("Cities/Yarded.dct")] = FString(Town).Replace(TEXT("{Yard}"), *Yard).Replace(TEXT("Grammar  = House;"), *FString::Printf(TEXT("Grammar  = %s;"), *Grammar));
		Table.Texts[TEXT("Lib/grammars/Gardens.dcg")] = YardGrammar;
		return DreamCity::Project::CompileCity(TEXT("Cities/Yarded.dct"), DreamCityTests::SmallSources(Table));
	};
	// As written: no error.
	{
		const FDreamCityCompiledCity City = Compile(*this);
		const FDreamCityGrammarIR* Grammar = City.Grammars.Find(TEXT("Gardens"));
		TestTrue(TEXT("a yard grammar is one"), Grammar && Grammar->bYard && Grammar->Start == INDEX_NONE);
		TestTrue(TEXT("and its district names it"), City.Definition.Districts.ContainsByPredicate([](const FDreamCityDistrictRules& District) { return District.Yard == TEXT("Gardens"); }));
	}
	// A district's Yard naming a building's grammar, or none an import holds.
	TestTrue(TEXT("a Yard that is no yard grammar is DCT2095"), Codes(CompileWith(TEXT("Yard = House;"), TEXT("House"), Gardens)).Contains(TEXT("DCT2095")));
	TestTrue(TEXT("a Yard no import holds is DCT2092"), Codes(CompileWith(TEXT("Yard = Nowhere;"), TEXT("House"), Gardens)).Contains(TEXT("DCT2092")));
	TestTrue(TEXT("lots built with a yard grammar is DCT2095"), Codes(CompileWith(TEXT(""), TEXT("Gardens"), Gardens)).Contains(TEXT("DCT2095")));
	// yard.* outside a yard grammar, and a yard grammar with no kind of ground.
	TestTrue(TEXT("yard.* in a building's grammar is DCG2040"), Codes(CompileWith(TEXT(""), TEXT("House"),
		TEXT("grammar Gardens(Kit = \"@dreamcity/kits/Box\")\n{\n    Lot when yard.depth > 1m -> nil\n    Lot -> nil\n}\n"))).Contains(TEXT("DCG2040")));
	TestTrue(TEXT("a yard grammar with no kind of ground is DCG2050"), Codes(CompileWith(TEXT("Yard = Gardens;"), TEXT("House"),
		TEXT("grammar Gardens(Kit = \"@dreamcity/kits/Box\", Yard = true)\n{\n    Lawn -> nil\n}\n"))).Contains(TEXT("DCG2050")));
	TestTrue(TEXT("a yard grammar has no MinFrontage"), Codes(CompileWith(TEXT("Yard = Gardens;"), TEXT("House"),
		TEXT("grammar Gardens(Kit = \"@dreamcity/kits/Box\", Yard = true, MinFrontage = 3m)\n{\n    FrontYard -> nil\n}\n"))).Contains(TEXT("DCG2006")));
	return true;
}
}

namespace DreamCityYardTests
{
	/** Yards dressed with a box in the middle of each, one laid 50 m off, a pot beside each door's way and one in its middle. */
	const TCHAR* const Boxes = TEXT(R"DCG(grammar Gardens(Kit = "@dreamcity/kits/Box", Yard = true)
{
    FrontYard  -> Lawn Middle Stray
    SideYard   -> Middle
    BackYard   -> Lawn Middle Stray
    CornerYard -> Middle
    Courtyard  -> Lawn Middle
    Door       -> Beside OnWay
    Lawn       -> poly(Material = "/Game/M_Grass")
    Middle     -> mesh(Kit.Panel, Fit = Stretch)
    Stray      -> mesh(Kit.Panel, Fit = None, Offset = (0, -50m, 0))
    Beside     -> mesh(Kit.Panel, Fit = None, Place = 0, Offset = (-3.2m, 30cm, 0))
    OnWay      -> mesh(Kit.Panel, Fit = Stretch)
}
)DCG");

	FDreamCityCompiledCity CompileDressed(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Table = Files(true);
		Table.Texts[TEXT("Lib/grammars/Gardens.dcg")] = Boxes;
		FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Yarded.dct"), DreamCityTests::SmallSources(Table));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		return City;
	}

	/** Where a piece of the box kit stands, as dressing ground judges it: the middle of its box. */
	FVector2D StandsAt(const FDreamCityGrammarInstance& Instance, const FDreamCityKit& Kit)
	{
		const int32 Slot = Kit.FindSlot(Instance.Slot);
		const FVector Size = Kit.Slots.IsValidIndex(Slot) ? Kit.Slots[Slot].Size : FVector(100.0);
		return FVector2D(Instance.Transform.TransformPosition(Size * 0.5));
	}

	bool InRing(const FVector2D& Point, const TArray<FVector2D>& Ring)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Previous];
			const FVector2D& B = Ring[Index];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < A.X + (Point.Y - A.Y) * (B.X - A.X) / (B.Y - A.Y))
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}
}

namespace DreamCityYardTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsDressTest, "DreamCity.Yards.Dress.WhatAYardPlacesStandsOnItsLotsYardsAndNowhereElse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsDressTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = CompileDressed(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityKit* Kit = City.Kits.Find(TEXT("@dreamcity/kits/Box"));
	if (!TestNotNull(TEXT("the box kit"), Kit))
	{
		return false;
	}
	int32 Dressings = 0;
	int32 Pieces = 0;
	int32 Off = 0;
	TMap<FName, int32> ByRule;
	for (const FDreamCityDressedStreet& Dressed : Built.Streets)
	{
		if (Dressed.Source != EDreamCityDressingSource::Yard)
		{
			continue;
		}
		++Dressings;
		const int32 Lot = Layout.FindLot(Dressed.Lot);
		for (const FDreamCityGrammarInstance& Instance : Dressed.Output.Instances)
		{
			++Pieces;
			++ByRule.FindOrAdd(Instance.Rule);
			const FVector2D At = StandsAt(Instance, *Kit);
			// On a yard of its lot -- or the block's land it dresses -- and on no building, way or other lot.
			bool bOn = false;
			for (const FDreamCityYard& Yard : Layout.Yards)
			{
				const bool bMine = Lot != INDEX_NONE ? Yard.Lot == Dressed.Lot && !IsWay(Yard) : Yard.Id == Dressed.Lot;
				bOn |= bMine && InRing(At, Yard.Polygon);
			}
			for (int32 Other = 0; bOn && Other < Layout.Lots.Num(); ++Other)
			{
				for (const FDreamCityGrammarFootprint& Footprint : Built.Buildings[Other].Footprints)
				{
					bOn &= !InRing(At, Footprint.Points);
				}
			}
			for (const FDreamCityYard& Way : Layout.Yards)
			{
				bOn &= !(IsWay(Way) && InRing(At, Way.Polygon));
			}
			Off += bOn ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the yards are dressed (%d)"), Dressings), Dressings >= 50);
	TestTrue(FString::Printf(TEXT("and place pieces (%d)"), Pieces), Pieces >= 50);
	TestEqual(TEXT("every piece stands on its lot's yards or its block's land, on no building, way or other lot"), Off, 0);
	TestEqual(TEXT("what was laid 50 m off is left out"), ByRule.FindRef(TEXT("Stray")), 0);
	TestEqual(TEXT("what was laid on a way is left out"), ByRule.FindRef(TEXT("OnWay")), 0);
	TestTrue(FString::Printf(TEXT("what was laid beside a way stands (%d)"), ByRule.FindRef(TEXT("Beside"))), ByRule.FindRef(TEXT("Beside")) >= 4);
	TestTrue(TEXT("the boxes stand in the yards"), ByRule.FindRef(TEXT("Middle")) >= 30);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsBakeTest, "DreamCity.Yards.Bake.AYardsPiecesAreBakedWithTheStreetsPiecesAndTheAssetKeepsTheYards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsBakeTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = CompileDressed(*this);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestEqual(TEXT("the asset keeps every yard"), Data->Yards.Num(), Built.Layout.Yards.Num());
	TSet<FDreamCityId> YardLots;
	int32 Placed = 0;
	for (const FDreamCityDressedStreet& Dressed : Built.Streets)
	{
		if (Dressed.Source == EDreamCityDressingSource::Yard)
		{
			YardLots.Add(Dressed.Lot);
			Placed += Dressed.Output.Instances.Num();
		}
	}
	int32 Baked = 0;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (const FDreamCityId& Lot : Group.Lots)
		{
			Baked += YardLots.Contains(Lot) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("the yards place pieces (%d)"), Placed), Placed > 0);
	TestEqual(TEXT("each is baked with the streets' pieces, under its lot"), Baked, Placed);
	const FDreamCitySurfaceMesh* Grass = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == TEXT("/Game/M_Grass"); });
	TestTrue(TEXT("their lawns drawn with the streets' pieces"), Grass && Grass->Kind == EDreamCitySurfaceKind::StreetPiece && !Grass->Indices.IsEmpty());
	return true;
}
}

namespace DreamCityYardTests
{
	/** Zones from a table, as a level's zone actors give them. */
	struct FZoneTable final : public IDreamCityZoneSource
	{
		TArray<FDreamCityZone> Zones;

		virtual void ReadZones(TArray<FDreamCityZone>& OutZones) const override
		{
			OutZones = Zones;
		}
	};

	/** The blocks north of the main street: west of the cross street, and east of it. */
	const FBox2D NorthWest(FVector2D(-1000.0, 8000.0), FVector2D(12000.0, 17000.0));
	const FBox2D NorthEast(FVector2D(12000.0, 8000.0), FVector2D(25000.0, 17000.0));

	FDreamCityZone YardZone(const FString& Path, const FBox2D& Box, const FName Yard)
	{
		FDreamCityZone Zone;
		Zone.Path = Path;
		Zone.Object = TEXT("/Temp/Zones.") + Path.Replace(TEXT("/"), TEXT("_"));
		Zone.Ring = { Box.Min, FVector2D(Box.Max.X, Box.Min.Y), Box.Max, FVector2D(Box.Min.X, Box.Max.Y) };
		Zone.Rules.bYard = true;
		Zone.Rules.Yard = Yard;
		return Zone;
	}

	FDreamCityCompiledCity CompileZoned(const TArray<FDreamCityZone>& Zones)
	{
		const DreamCityTests::FFileTable Table = Files(true);
		FZoneTable Source;
		Source.Zones = Zones;
		FDreamCityProjectSources Sources = DreamCityTests::SmallSources(Table);
		Sources.Zones = &Source;
		return DreamCity::Project::CompileCity(TEXT("Cities/Yarded.dct"), Sources);
	}

	FVector2D MiddleOf(const TArray<FVector2D>& Ring)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Ring)
		{
			Sum += Point / FMath::Max(Ring.Num(), 1);
		}
		return Sum;
	}
}

namespace DreamCityYardTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsZoneTest, "DreamCity.Yards.Zones.AZoneSaysTheYardOfTheLotsAndTheBlockLandItCoversInTheDistrictsPlace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsZoneTest::RunTest(const FString& Parameters)
{
	// The west dresses its yards and the east does not; a zone over the north-west takes them away, one over the north-east
	// gives them.
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(CompileZoned({}));
	const FDreamCityCompiledCity City = CompileZoned({ YardZone(TEXT("Zones/Bare"), NorthWest, NAME_None), YardZone(TEXT("Zones/Gardened"), NorthEast, TEXT("Gardens")) });
	TestEqual(TEXT("both zones are heard"), City.Definition.Zones.Num(), 2);
	TestEqual(TEXT("nothing said"), City.Diagnostics.Num(), 0);
	const FDreamCityBuiltCity Zoned = DreamCity::Project::BuildCity(City);
	int32 Wrong = 0;
	for (const FDreamCityLot& Lot : Zoned.Layout.Lots)
	{
		const FVector2D Middle = MiddleOf(Lot.Polygon);
		const FName Expected = NorthWest.IsInside(Middle) ? NAME_None : NorthEast.IsInside(Middle) || Middle.X < 12000.0 ? FName(TEXT("Gardens")) : NAME_None;
		Wrong += Lot.Yard != Expected ? 1 : 0;
	}
	TestEqual(TEXT("each lot's yard grammar is its zone's, else its district's"), Wrong, 0);

	int32 InBare = 0;
	int32 NorthEastLand = 0;
	int32 NotGardens = 0;
	TSet<FDreamCityId> NorthEastLots;
	for (const FDreamCityYard& Yard : Zoned.Layout.Yards)
	{
		const FVector2D Middle = MiddleOf(Yard.Polygon);
		InBare += NorthWest.IsInside(Middle) ? 1 : 0;
		if (NorthEast.IsInside(Middle))
		{
			if (Yard.Lot.IsValid())
			{
				NorthEastLots.Add(Yard.Lot);
			}
			else
			{
				++NorthEastLand;
			}
		}
		NotGardens += Yard.Grammar != TEXT("Gardens") ? 1 : 0;
	}
	TestEqual(TEXT("the zone that says none leaves its lots and its block's land as they are"), InBare, 0);
	TestTrue(FString::Printf(TEXT("the one that names a yard grammar lays out its lots' yards (%d lots)"), NorthEastLots.Num()), NorthEastLots.Num() >= 8);
	TestTrue(FString::Printf(TEXT("and its block's courtyard (%d)"), NorthEastLand), NorthEastLand >= 1);
	TestEqual(TEXT("each yard dressed with the grammar it was laid for"), NotGardens, 0);
	TSet<FDreamCityId> DressedLots;
	for (const FDreamCityDressedStreet& Street : Zoned.Streets)
	{
		if (Street.Source == EDreamCityDressingSource::Yard && NorthEastLots.Contains(Street.Lot))
		{
			DressedLots.Add(Street.Lot);
		}
	}
	TestEqual(TEXT("and dressed with it"), DressedLots.Num(), NorthEastLots.Num());

	// Where no zone lies, the yards are as they were.
	const auto SouthWest = [](const FDreamCityLayout& Layout)
	{
		TMap<FDreamCityId, const FDreamCityYard*> Out;
		for (const FDreamCityYard& Yard : Layout.Yards)
		{
			const FVector2D Middle = MiddleOf(Yard.Polygon);
			if (Middle.X < 12000.0 && Middle.Y < 8000.0)
			{
				Out.Add(Yard.Id, &Yard);
			}
		}
		return Out;
	};
	const TMap<FDreamCityId, const FDreamCityYard*> Before = SouthWest(Plain.Layout);
	const TMap<FDreamCityId, const FDreamCityYard*> After = SouthWest(Zoned.Layout);
	int32 Same = 0;
	for (const TPair<FDreamCityId, const FDreamCityYard*>& Was : Before)
	{
		const FDreamCityYard* const* Is = After.Find(Was.Key);
		Same += Is && (*Is)->Polygon == Was.Value->Polygon && (*Is)->Edges.Num() == Was.Value->Edges.Num() ? 1 : 0;
	}
	TestTrue(TEXT("the south-west has yards"), Before.Num() >= 20);
	TestEqual(TEXT("and the zones leave them as they were"), Same, Before.Num());
	TestEqual(TEXT("no more, no fewer"), After.Num(), Before.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsWrongZoneTest, "DreamCity.Yards.Zones.AZoneWhoseYardIsNoYardGrammarIsLeftOut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsWrongZoneTest::RunTest(const FString& Parameters)
{
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(CompileZoned({}));
	const FDreamCityZone Housed = YardZone(TEXT("Zones/House"), NorthEast, TEXT("House"));
	const FDreamCityZone Nowhere = YardZone(TEXT("Zones/Nowhere"), NorthEast, TEXT("Nowhere"));
	FDreamCityZone Built = YardZone(TEXT("Zones/Built"), NorthWest, NAME_None);
	Built.Rules.bYard = false;
	Built.Rules.bGrammar = true;
	Built.Rules.Grammars = { { TEXT("Gardens"), 1.0 } };
	const FDreamCityCompiledCity City = CompileZoned({ Housed, Nowhere, Built });
	TestFalse(TEXT("a zone left out is a warning"), City.HasErrors());
	TestEqual(TEXT("and all three are left out"), City.Definition.Zones.Num(), 0);
	const auto Said = [&City](const TCHAR* Code, const FDreamCityZone& Zone)
	{
		return City.Diagnostics.ContainsByPredicate([Code, &Zone](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code && Diagnostic.Object == Zone.Object; });
	};
	TestTrue(TEXT("a zone whose Yard is a building's grammar (DCT7004)"), Said(DreamCity::DctCodes::ZoneYardNotFound, Housed));
	TestTrue(TEXT("or a grammar no import holds (DCT7004)"), Said(DreamCity::DctCodes::ZoneYardNotFound, Nowhere));
	TestTrue(TEXT("a zone that builds its lots with a yard grammar (DCT7002)"), Said(DreamCity::DctCodes::ZoneGrammarNotFound, Built));
	TestEqual(TEXT("and the city is laid out as with none"), DreamCity::Project::BuildCity(City).Layout.Yards.Num(), Plain.Layout.Yards.Num());
	return true;
}
}

namespace DreamCityYardTests
{
	/** A hall standing six metres in from each edge of its footprint, its door to the front. */
	const TCHAR* const Hall = TEXT(R"DCG(
grammar Hall(Kit = "@dreamcity/kits/Box")
{
    Lot    -> offset(-6m) extrude(12m) Mass
    Mass   -> comp(Faces) { Front: Facade  Side: Wall  Back: Wall  Top: Roof }
    Facade -> Wall Door
    Wall   -> mesh(Kit.Panel, Fit = Stretch)
    Door   -> point("door")
    Roof   -> poly(Material = "/Game/M_Roof")
}
)DCG");

	/** The town with two halls in the east, which dresses no yards: one north of the main street that names its yard grammar
	 *  -- or says YardOfHall in its place -- and one south of it that names none. */
	FDreamCityCompiledCity CompileHalls(const FString& YardOfHall = TEXT("Yard = Gardens;"))
	{
		DreamCityTests::FFileTable Table = Files(true);
		Table.Texts[TEXT("Lib/grammars/House.dcg")] = FString(House) + Hall;
		const FString Halls = FString::Printf(TEXT("\n    landmark Hall { Footprint = rect(Size = (40m, 30m), Center = (180m, 101m)); Grammar = Hall; %s }\n")
			TEXT("    landmark Annex { Footprint = rect(Size = (40m, 30m), Center = (180m, 59m)); Grammar = Hall; }\n"), *YardOfHall);
		FString& Text = Table.Texts[TEXT("Cities/Yarded.dct")];
		Text = Text.LeftChop(2) + Halls + TEXT("}\n");
		return DreamCity::Project::CompileCity(TEXT("Cities/Yarded.dct"), DreamCityTests::SmallSources(Table));
	}
}

namespace DreamCityYardTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsLandmarkTest, "DreamCity.Yards.Landmarks.ALandmarksYardsAreTheGroundOfItsFootprintItsBuildingLeaves",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsLandmarkTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = CompileHalls();
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	const FDreamCityLandmark* Named = City.Definition.Landmarks.FindByPredicate([](const FDreamCityLandmark& Landmark) { return Landmark.Name == TEXT("Hall"); });
	TestTrue(TEXT("a landmark names its yard grammar"), Named && Named->Yard == TEXT("Gardens"));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const int32 HallLot = Layout.FindLot(DreamCity::LandmarkId(Layout.City, TEXT("Hall")));
	const int32 AnnexLot = Layout.FindLot(DreamCity::LandmarkId(Layout.City, TEXT("Annex")));
	if (!TestTrue(TEXT("each hall has its lot"), HallLot != INDEX_NONE && AnnexLot != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityLot& Lot = Layout.Lots[HallLot];
	TestEqual(TEXT("its lot is dressed with it"), Lot.Yard, FName(TEXT("Gardens")));
	const TArray<const FDreamCityYard*> Yards = YardsOf(Layout, Lot.Id);
	TArray<FPolygon> Ground;
	TSet<EDreamCityYardKind> Kinds;
	int32 NotGardens = 0;
	for (const FDreamCityYard* Yard : Yards)
	{
		Ground.Add(PolygonOf(Yard->Polygon));
		Kinds.Add(Yard->Kind);
		NotGardens += Yard->Grammar != TEXT("Gardens") ? 1 : 0;
	}
	const TArray<FPolygon> Building = BuildingOf(Built, HallLot);
	const double LotArea = AreaOf(Lot.Polygon);
	TestTrue(TEXT("the hall stands on its ground"), AreaOf(Building) > 0.3 * LotArea);
	TestTrue(TEXT("a yard before it, behind it, beside it, and its door's way"), Kinds.Contains(EDreamCityYardKind::Front) && Kinds.Contains(EDreamCityYardKind::Back)
		&& Kinds.Contains(EDreamCityYardKind::Side) && Kinds.Contains(EDreamCityYardKind::Door));
	TestEqual(TEXT("all dressed with its yard grammar"), NotGardens, 0);
	TestTrue(FString::Printf(TEXT("its footprint is its hall's ground and its yards, nothing left over (%.0f of %.0f cm2)"), AreaOf(Building) + AreaOf(Ground), LotArea),
		FMath::Abs(AreaOf(Building) + AreaOf(Ground) - LotArea) < 10000.0);
	TestTrue(TEXT("its yards all on its footprint"), FMath::Abs(AreaOf(Meet(Join(Ground), { PolygonOf(Lot.Polygon) })) - AreaOf(Ground)) < 100.0);
	TestTrue(TEXT("a landmark that names none has none"), YardsOf(Layout, Layout.Lots[AnnexLot].Id).IsEmpty());
	int32 Dressed = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		Dressed += Street.Source == EDreamCityDressingSource::Yard && Street.Lot == Lot.Id && !Street.Output.Polygons.IsEmpty() ? 1 : 0;
	}
	TestTrue(TEXT("its yards are dressed, as its lot's"), Dressed >= 3);

	// Naming a building's grammar is an error; one no import holds, a warning.
	const auto Says = [](const FDreamCityCompiledCity& Said, const TCHAR* Code)
	{
		return Said.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; });
	};
	TestTrue(TEXT("a landmark's Yard that is no yard grammar is DCT2095"), Says(CompileHalls(TEXT("Yard = House;")), TEXT("DCT2095")));
	TestTrue(TEXT("one no import holds is DCT2092"), Says(CompileHalls(TEXT("Yard = Nowhere;")), TEXT("DCT2092")));
	TestTrue(TEXT("and none says nothing"), CompileHalls(TEXT("Yard = none;")).Diagnostics.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsLibraryTest, "DreamCity.Library.Medieval.TheOldTownsYardsAndCourtyardsAreDressedWithTheLibrarysYards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsLibraryTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval")));
	TestFalse(TEXT("the town compiles"), City.HasErrors());
	const FDreamCityGrammarIR* Yards = City.Grammars.Find(TEXT("Yards"));
	TestTrue(TEXT("with the library's yards"), Yards && Yards->bYard && City.Kits.Contains(TEXT("@dreamcity/kits/Yard")));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TMap<EDreamCityYardKind, int32> Kinds;
	for (const FDreamCityYard& Yard : Built.Layout.Yards)
	{
		++Kinds.FindOrAdd(Yard.Kind);
	}
	int32 Dressed = 0;
	int32 Pieces = 0;
	int32 Polygons = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.Source == EDreamCityDressingSource::Yard)
		{
			++Dressed;
			Pieces += Street.Output.Instances.Num();
			Polygons += Street.Output.Polygons.Num();
		}
	}
	int32 Said = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		Said += Diagnostic.File.EndsWith(TEXT("Yards.dcg")) ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d yards: %d behind the houses, %d courtyards, %d spare; %d dressed with %d pieces and %d polygons"), Built.Layout.Yards.Num(),
		Kinds.FindRef(EDreamCityYardKind::Back), Kinds.FindRef(EDreamCityYardKind::Courtyard), Kinds.FindRef(EDreamCityYardKind::Spare), Dressed, Pieces, Polygons));
	TestTrue(TEXT("the houses have yards behind them"), Kinds.FindRef(EDreamCityYardKind::Back) >= 100);
	TestTrue(TEXT("the blocks have courtyards"), Kinds.FindRef(EDreamCityYardKind::Courtyard) >= 20);
	TestTrue(TEXT("they are dressed"), Dressed >= 100 && Polygons >= 100);
	TestEqual(TEXT("and the library's yards have nothing to say of them"), Said, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsGapTest, "DreamCity.Library.Medieval.AGapBetweenLotsIsDressedAsAGap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsGapTest::RunTest(const FString& Parameters)
{
	// The old town's gaps between its lots (EDreamCityOpenLandWhy::Gap) are yards of their own, Gap, and no other land the lots
	// leave is; the yards of the lots beside them say so on their edges along them; and the library's yards lay gravel in them.
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval")));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	TArray<FPolygon> Gaps;
	for (const FDreamCityOpenLand& Open : Layout.OpenLand)
	{
		if (Open.Why == EDreamCityOpenLandWhy::Gap)
		{
			Gaps.Add(PolygonOf(Open.Ring));
		}
	}
	const auto OnGaps = [&Gaps](const TArray<FVector2D>& Ring)
	{
		const TArray<FPolygon> Piece = { PolygonOf(Ring) };
		return AreaOf(Meet(Piece, Gaps)) * 2.0 >= AreaOf(Piece);
	};
	int32 GapYards = 0;
	int32 Wrong = 0;
	int32 Beside = 0;
	TArray<TArray<FVector2D>> GapRings;
	for (const FDreamCityYard& Yard : Layout.Yards)
	{
		if (Yard.Lot.IsValid())
		{
			Beside += Yard.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Tags.Contains(DreamCity::YardEdgeTags::Gap); }) ? 1 : 0;
			continue;
		}
		const bool bGap = Yard.Kind == EDreamCityYardKind::Gap;
		GapYards += bGap ? 1 : 0;
		Wrong += bGap != OnGaps(Yard.Polygon) ? 1 : 0;
		if (bGap)
		{
			GapRings.Add(Yard.Polygon);
		}
	}
	TestTrue(FString::Printf(TEXT("its gaps (%d) are yards of their own (%d), and no other land the lots leave is (%d wrong)"), Gaps.Num(), GapYards, Wrong),
		Gaps.Num() > 0 && GapYards > 0 && Wrong == 0);
	TestTrue(FString::Printf(TEXT("the lots' yards beside them say so (%d)"), Beside), Beside > 0);

	// Gravel in them: what the yards dressed, of stone, standing in a gap.
	int32 Gravel = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.Source != EDreamCityDressingSource::Yard)
		{
			continue;
		}
		for (const FDreamCityGrammarPolygon& Polygon : Street.Output.Polygons)
		{
			if (Polygon.Material != FName(TEXT("/DreamCity/Kits/Materials/MI_Stone")) || Polygon.Points.Num() < 3)
			{
				continue;
			}
			FVector2D Middle = FVector2D::ZeroVector;
			for (const FVector& Point : Polygon.Points)
			{
				Middle += FVector2D(Point) / Polygon.Points.Num();
			}
			Gravel += GapRings.ContainsByPredicate([&Middle](const TArray<FVector2D>& Ring) { return PolygonOf(Ring).Contains(Middle); }) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("gravel laid in them (%d)"), Gravel), Gravel > 0);

	// A yard grammar of gaps alone is a yard grammar.
	const FDreamCityDcgResult Gapped = DreamCity::Dcg::Compile(TEXT("grammar Gaps(Yard = true)\n{\n    GapYard -> poly(Material = \"/Game/M_Gravel\")\n}\n"), TEXT("Gaps.dcg"));
	TestTrue(TEXT("a yard grammar with a rule for gaps alone compiles"), Gapped.Grammars.Num() == 1 && !Gapped.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Severity == EDreamCityDiagnosticSeverity::Error;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityYardsIslandTest, "DreamCity.Library.Island.TheHomesYardsAndGardensAreDressedWithTheLibrarysYards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FDreamCityYardsIslandTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island")));
	TestFalse(TEXT("the island compiles"), City.HasErrors());
	const FDreamCityGrammarIR* Yards = City.Grammars.Find(TEXT("Yards"));
	TestTrue(TEXT("with the library's yards"), Yards && Yards->bYard && City.Kits.Contains(TEXT("@dreamcity/kits/Yard")));
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	TMap<EDreamCityYardKind, int32> Kinds;
	TSet<FDreamCityId> Homes;
	int32 NotHomes = 0;
	for (const FDreamCityYard& Yard : Built.Layout.Yards)
	{
		++Kinds.FindOrAdd(Yard.Kind);
		const int32 Lot = Yard.Lot.IsValid() ? Built.Layout.FindLot(Yard.Lot) : INDEX_NONE;
		if (Lot != INDEX_NONE)
		{
			const bool bHome = Built.Layout.Lots[Lot].Grammar == TEXT("Kyoto");
			NotHomes += bHome ? 0 : 1;
			if (bHome)
			{
				Homes.Add(Yard.Lot);
			}
		}
	}
	int32 HomeLots = 0;
	for (const FDreamCityLot& Lot : Built.Layout.Lots)
	{
		HomeLots += Lot.Grammar == TEXT("Kyoto") && !Lot.Building.IsValid() ? 1 : 0;
	}
	int32 Dressed = 0;
	int32 Pieces = 0;
	int32 Polygons = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.Source == EDreamCityDressingSource::Yard)
		{
			++Dressed;
			Pieces += Street.Output.Instances.Num();
			Polygons += Street.Output.Polygons.Num();
		}
	}
	int32 Said = 0;
	for (const FDreamCityDiagnostic& Diagnostic : Built.Diagnostics)
	{
		Said += Diagnostic.File.EndsWith(TEXT("Yards.dcg")) ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d yards of %d of the %d homes: %d behind them, %d beside them, %d ways out, %d spare; %d dressed with %d pieces and %d polygons"),
		Built.Layout.Yards.Num(), Homes.Num(), HomeLots, Kinds.FindRef(EDreamCityYardKind::Back), Kinds.FindRef(EDreamCityYardKind::Side),
		Kinds.FindRef(EDreamCityYardKind::Door) + Kinds.FindRef(EDreamCityYardKind::Drive), Kinds.FindRef(EDreamCityYardKind::Spare), Dressed, Pieces, Polygons));
	TestTrue(TEXT("nearly every home has its yards"), Homes.Num() >= HomeLots * 0.9);
	TestEqual(TEXT("and the towers have none"), NotHomes, 0);
	TestTrue(TEXT("most with a garden behind"), Kinds.FindRef(EDreamCityYardKind::Back) >= Homes.Num() * 3 / 4);
	TestTrue(TEXT("they are dressed"), Dressed >= Homes.Num() && Polygons >= Homes.Num());
	TestEqual(TEXT("and the library's yards have nothing to say of them"), Said, 0);
	return true;
}
}

#endif
