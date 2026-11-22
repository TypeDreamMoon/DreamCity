// Copyright DreamMoon. All Rights Reserved.

// comp(Faces) on footprints that are not rectangles: each side face takes its footprint edge's category and an
// ordinal counted counter-clockwise from the lot's anchor within that category; a corner lot has two fronts. Shared
// walls follow the ownership rules: the owner builds between PartyBottom and PartyTop, the neighbour leaves that
// interval out, and exposed parts above and below are each building's own Side faces. Identity and randomness hang off
// the party edge, so it is the same wall whichever lot builds it.

#include "DreamCityDcgCompiler.h"
#include "DreamCityLots.h"
#include "DreamCityRandom.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCompTests
{
	using namespace DreamCityTests::Grammar;

	/** Every face kind becomes a polygon whose material names the kind. */
	const TCHAR* const FacesSource = TEXT(R"DCG(grammar Faces
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: B  Party: P  Top: T }
    F -> poly(Material = "front")
    S -> poly(Material = "side")
    B -> poly(Material = "back")
    P -> { PA: 1, PB: 1 }
    PA -> poly(Material = "partyA")
    PB -> poly(Material = "partyB")
    T -> poly(Material = "top")
}

grammar NoParty
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: B }
    F -> poly(Material = "front")
    S -> poly(Material = "side")
    B -> poly(Material = "back")
}
)DCG");

	TArray<FString> PathsOf(const FDreamCityGrammarOutput& Output)
	{
		TArray<FString> Paths;
		for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			Paths.Add(Polygon.Path);
		}
		return Paths;
	}

	/** The polygons standing on the line x = X, with their lowest and highest Z. */
	struct FWallPiece
	{
		FString Material;
		FString Path;
		double Bottom = 0;
		double Top = 0;
		FDreamCityId Instance;
	};

	TArray<FWallPiece> PiecesOnLine(const FDreamCityGrammarOutput& Output, const double X)
	{
		TArray<FWallPiece> Pieces;
		for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			bool bOnLine = Polygon.Points.Num() >= 3;
			double Bottom = TNumericLimits<double>::Max();
			double Top = -TNumericLimits<double>::Max();
			for (const FVector& Point : Polygon.Points)
			{
				bOnLine &= FMath::IsNearlyEqual(Point.X, X, 1e-6);
				Bottom = FMath::Min(Bottom, Point.Z);
				Top = FMath::Max(Top, Point.Z);
			}
			if (bOnLine)
			{
				Pieces.Add({ Polygon.Material.ToString(), Polygon.Path, Bottom, Top, Polygon.Instance });
			}
		}
		return Pieces;
	}

	/** Two lots side by side, 8 m wide and 15 m deep, sharing the line x = 800: West's right edge, East's left. */
	struct FRow
	{
		FDreamCityLot West;
		FDreamCityLot East;
		bool bWestOwns = false;

		const FDreamCityLot& Owner() const
		{
			return bWestOwns ? West : East;
		}

		const FDreamCityLot& Other() const
		{
			return bWestOwns ? East : West;
		}
	};

	FRow MakeRow(const double WestHeight, const double EastHeight)
	{
		FRow Row;
		Row.West = MakeRectLot(TEXT("RowWest"), FVector2D(0, 0), 0, 800, 1500, WestHeight,
			{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Party, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side });
		Row.East = MakeRectLot(TEXT("RowEast"), FVector2D(800, 0), 0, 800, 1500, EastHeight,
			{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Party });
		Row.bWestOwns = Row.West.Id < Row.East.Id;
		const FDreamCityId Smaller = Row.bWestOwns ? Row.West.Id : Row.East.Id;
		const FDreamCityId Larger = Row.bWestOwns ? Row.East.Id : Row.West.Id;
		const FDreamCityId Party = FDreamCityIdBuilder(EDreamCityIdKind::Party).Id(Smaller).Id(Larger).Int(0).Build();
		const double PartyTop = FMath::Min(WestHeight, EastHeight);
		for (FDreamCityLotEdge* Edge : { &Row.West.Edges[1], &Row.East.Edges[3] })
		{
			Edge->Party = Party;
			Edge->PartySeed = DreamCity::SeedFor(CityRoot(), Party);
			Edge->PartyTop = PartyTop;
		}
		Row.West.Edges[1].Neighbor = Row.East.Id;
		Row.East.Edges[3].Neighbor = Row.West.Id;
		Row.West.Edges[1].bOwnsParty = Row.bWestOwns;
		Row.East.Edges[3].bOwnsParty = !Row.bWestOwns;
		return Row;
	}

	bool CompileFaces(FAutomationTestBase& Test, const TCHAR* Name, FDreamCityGrammarIR& Out)
	{
		return CompileGrammar(Test, FacesSource, Name, Out);
	}
}

namespace DreamCityCompTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompCornerTest, "DreamCity.Grammar.Comp.ACornerLotHasTwoFrontsCountedFromTheAnchor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompCornerTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileFaces(*this, TEXT("Faces"), Grammar))
	{
		return false;
	}
	// A corner lot: its anchor front on one street, the next edge on another, two back edges and a side.
	const FDreamCityLot Lot = MakeLot(TEXT("Corner"),
		{ FVector2D(0, 0), FVector2D(1200, 0), FVector2D(1200, 800), FVector2D(500, 1000), FVector2D(0, 900) },
		{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side }, 600);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	TestEqual(TEXT("no diagnostics"), DescribeDiagnostics(Output.Diagnostics), FString(TEXT("(no diagnostics)")));

	const TArray<FString> Expected =
	{
		TEXT("Lot/Mass/F[front.0]/poly[0]"),
		TEXT("Lot/Mass/F[front.1]/poly[0]"),
		TEXT("Lot/Mass/B[back.0]/poly[0]"),
		TEXT("Lot/Mass/B[back.1]/poly[0]"),
		TEXT("Lot/Mass/S[side.0]/poly[0]"),
		TEXT("Lot/Mass/T[top.0]/poly[0]"),
	};
	TestEqual(TEXT("faces in edge order, numbered within their category"), FString::Join(PathsOf(Output), TEXT(" ")), FString::Join(Expected, TEXT(" ")));
	if (Output.Polygons.Num() == Expected.Num())
	{
		TestTrue(TEXT("the first front faces the first street"), Output.Polygons[0].Normal.Equals(FVector(0, -1, 0), 1e-9));
		TestTrue(TEXT("the second front faces the second street"), Output.Polygons[1].Normal.Equals(FVector(1, 0, 0), 1e-9));
		for (const FVector& Point : Output.Polygons[1].Points)
		{
			TestEqual(TEXT("the second front stands on its edge"), Point.X, 1200.0, 1e-9);
		}
		TestTrue(TEXT("the top looks up"), Output.Polygons[5].Normal.Equals(FVector::UpVector, 1e-9));
		TestEqual(TEXT("the top is the whole footprint"), Output.Polygons[5].Points.Num(), 5);
	}

	// lot.corner sees the two streets.
	FDreamCityGrammarIR Corner;
	if (CompileGrammar(*this, TEXT("grammar K { Lot when lot.corner -> poly(Material = \"corner\")  Lot -> poly(Material = \"plain\") }"), TEXT("K"), Corner))
	{
		const FDreamCityGrammarOutput Marked = ExpandForTest(Lot, Corner, FDreamCityKit());
		TestTrue(TEXT("lot.corner holds with two streets"), Marked.Polygons.Num() == 1 && Marked.Polygons[0].Material == FName(TEXT("corner")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompPentagonTest, "DreamCity.Grammar.Comp.APentagonGivesFiveSideFacesOfItsCategories",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompPentagonTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileFaces(*this, TEXT("Faces"), Grammar))
	{
		return false;
	}
	TArray<FVector2D> Pentagon;
	for (int32 Index = 0; Index < 5; ++Index)
	{
		const double Angle = 2.0 * UE_DOUBLE_PI * Index / 5 - UE_DOUBLE_PI / 2.0 - UE_DOUBLE_PI / 5.0;
		Pentagon.Emplace(5000 + 600 * FMath::Cos(Angle), -3000 + 600 * FMath::Sin(Angle));
	}
	const FDreamCityLot Lot = MakeLot(TEXT("Pentagon"), Pentagon,
		{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side }, 450);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	const TArray<FString> Expected =
	{
		TEXT("Lot/Mass/F[front.0]/poly[0]"),
		TEXT("Lot/Mass/S[side.0]/poly[0]"),
		TEXT("Lot/Mass/B[back.0]/poly[0]"),
		TEXT("Lot/Mass/B[back.1]/poly[0]"),
		TEXT("Lot/Mass/S[side.1]/poly[0]"),
		TEXT("Lot/Mass/T[top.0]/poly[0]"),
	};
	TestEqual(TEXT("five walls and a top"), FString::Join(PathsOf(Output), TEXT(" ")), FString::Join(Expected, TEXT(" ")));
	for (int32 Index = 0; Index < 5 && Index < Output.Polygons.Num(); ++Index)
	{
		const FDreamCityGrammarPolygon& Wall = Output.Polygons[Index];
		TestEqual(FString::Printf(TEXT("wall %d is a rectangle"), Index), Wall.Points.Num(), 4);
		TestEqual(FString::Printf(TEXT("wall %d is level"), Index), Wall.Normal.Z, 0.0, 1e-12);
		// The outward normal points away from the pentagon's centre.
		const FVector Middle = (Wall.Points[0] + Wall.Points[1]) * 0.5;
		TestTrue(FString::Printf(TEXT("wall %d faces out"), Index), FVector::DotProduct(Wall.Normal, Middle - FVector(5000, -3000, 0)) > 0);
		TestEqual(FString::Printf(TEXT("wall %d is as tall as the lot"), Index), FMath::Abs(Wall.Points[2].Z - Wall.Points[1].Z), 450.0, 1e-9);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompPartyOwnedTest, "DreamCity.Grammar.Comp.AnOwnedPartyWallIsBuiltOnceAndTheNeighbourBuildsNothing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompPartyOwnedTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileFaces(*this, TEXT("Faces"), Grammar))
	{
		return false;
	}
	FRow Row = MakeRow(900, 900);
	const FDreamCityGrammarOutput Owner = ExpandForTest(Row.Owner(), Grammar, FDreamCityKit());
	const FDreamCityGrammarOutput Other = ExpandForTest(Row.Other(), Grammar, FDreamCityKit());
	TestEqual(TEXT("the owner has no diagnostics"), DescribeDiagnostics(Owner.Diagnostics), FString(TEXT("(no diagnostics)")));

	const TArray<FWallPiece> OwnerPieces = PiecesOnLine(Owner, 800);
	const TArray<FWallPiece> OtherPieces = PiecesOnLine(Other, 800);
	if (TestEqual(TEXT("the owner builds one wall on the shared line"), OwnerPieces.Num(), 1))
	{
		TestTrue(TEXT("it is the shared wall"), OwnerPieces[0].Material.StartsWith(TEXT("party")));
		TestEqual(TEXT("from the ground"), OwnerPieces[0].Bottom, 0.0, 1e-9);
		TestEqual(TEXT("to PartyTop"), OwnerPieces[0].Top, 900.0, 1e-9);
		TestTrue(TEXT("hung off the party edge, not the building"), OwnerPieces[0].Path.Contains(TEXT("/P[party]/")));
	}
	TestEqual(TEXT("the neighbour builds nothing on it"), OtherPieces.Num(), 0);

	// The shared edge keeps a Side ordinal of its own, so the owner's other side face is side.1 whether or not anything
	// of the shared edge is built as Side.
	const bool bWestOwns = Row.bWestOwns;
	const FString OwnerSide = bWestOwns ? TEXT("Lot/Mass/S[side.1]/poly[0]") : TEXT("Lot/Mass/S[side.0]/poly[0]");
	TestTrue(FString::Printf(TEXT("the owner's own side face is %s"), *OwnerSide), PathsOf(Owner).Contains(OwnerSide));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompPartyTopTest, "DreamCity.Grammar.Comp.APartyWallAboveTheNeighbourIsAnOrdinarySideFace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompPartyTopTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileFaces(*this, TEXT("Faces"), Grammar))
	{
		return false;
	}

	for (const bool bOwnerTaller : { false, true })
	{
		// Find which lot owns, then make the owner (or the other) the taller one.
		FRow Probe = MakeRow(900, 900);
		const bool bWestOwns = Probe.bWestOwns;
		const bool bWestTaller = bWestOwns == bOwnerTaller;
		FRow Row = MakeRow(bWestTaller ? 1200 : 900, bWestTaller ? 900 : 1200);
		const FString Case = bOwnerTaller ? TEXT("the owner is taller") : TEXT("the neighbour is taller");

		const TArray<FWallPiece> OwnerPieces = PiecesOnLine(ExpandForTest(Row.Owner(), Grammar, FDreamCityKit()), 800);
		const TArray<FWallPiece> OtherPieces = PiecesOnLine(ExpandForTest(Row.Other(), Grammar, FDreamCityKit()), 800);

		const TArray<FWallPiece>& Taller = bOwnerTaller ? OwnerPieces : OtherPieces;
		const TArray<FWallPiece>& Lower = bOwnerTaller ? OtherPieces : OwnerPieces;
		int32 Shared = 0;
		int32 Upper = 0;
		for (const FWallPiece& Piece : OwnerPieces)
		{
			if (Piece.Material.StartsWith(TEXT("party")))
			{
				++Shared;
				TestEqual(Case + TEXT(": the shared wall stops at the lower roof"), Piece.Top, 900.0, 1e-9);
			}
		}
		for (const FWallPiece& Piece : Taller)
		{
			if (Piece.Material == TEXT("side"))
			{
				++Upper;
				TestEqual(Case + TEXT(": the taller building's own wall starts at PartyTop"), Piece.Bottom, 900.0, 1e-9);
				TestEqual(Case + TEXT(": and runs to its roof"), Piece.Top, 1200.0, 1e-9);
			}
		}
		TestEqual(Case + TEXT(": one shared wall, built by the owner"), Shared, 1);
		TestEqual(Case + TEXT(": one wall above it, built by the taller building"), Upper, 1);
		for (const FWallPiece& Piece : Lower)
		{
			TestFalse(Case + TEXT(": the lower building builds nothing above PartyTop"), Piece.Material == TEXT("side"));
		}
		if (!bOwnerTaller)
		{
			TestEqual(Case + TEXT(": the owner builds only the shared wall"), OwnerPieces.Num(), 1);
		}
		else
		{
			TestEqual(Case + TEXT(": the neighbour builds nothing on the line"), OtherPieces.Num(), 0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompPartyElevationTest, "DreamCity.Grammar.Comp.PartyWallsKeepEveryExposedFaceAtDifferentBaseHeights",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompPartyElevationTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileFaces(*this, TEXT("Faces"), Grammar))
	{
		return false;
	}
	struct FCase
	{
		const TCHAR* Name;
		double OwnerBase;
		double OwnerHeight;
		double OtherBase;
		double OtherHeight;
	};
	for (const FCase& Case : TArray<FCase>{
		{ TEXT("owner lower"), 0, 1000, 300, 1000 },
		{ TEXT("owner higher"), 300, 1000, 0, 1000 },
		{ TEXT("owner surrounds neighbour"), 0, 1500, 300, 600 },
		{ TEXT("neighbour surrounds owner"), 300, 600, 0, 1500 },
		{ TEXT("separate heights"), 1200, 1000, 0, 1000 },
		{ TEXT("touching heights"), 1000, 1000, 0, 1000 } })
	{
		FRow Row = MakeRow(1000, 1000);
		FDreamCityLot& Owner = Row.bWestOwns ? Row.West : Row.East;
		FDreamCityLot& Other = Row.bWestOwns ? Row.East : Row.West;
		Owner.BaseZ = Case.OwnerBase;
		Owner.Values.Add(DreamCity::LotValues::Height, Case.OwnerHeight);
		Other.BaseZ = Case.OtherBase;
		Other.Values.Add(DreamCity::LotValues::Height, Case.OtherHeight);
		TArray<FDreamCityLot> Lots = { Owner, Other };
		Lots.Sort([](const FDreamCityLot& A, const FDreamCityLot& B) { return A.Id < B.Id; });
		DreamCity::ResolvePartyTops(Lots);
		const double SharedBottom = FMath::Max(Case.OwnerBase, Case.OtherBase);
		const double SharedTop = FMath::Min(Case.OwnerBase + Case.OwnerHeight, Case.OtherBase + Case.OtherHeight);
		const bool bOverlap = SharedTop > SharedBottom;
		for (const FDreamCityLot& Lot : Lots)
		{
			const bool bOwner = Lot.Id == Owner.Id;
			const FString Label = FString(Case.Name) + (bOwner ? TEXT(" owner") : TEXT(" neighbour"));
			const double Roof = Lot.BaseZ + Lot.Values.FindChecked(DreamCity::LotValues::Height);
			const FDreamCityLotEdge* Edge = Lot.Edges.FindByPredicate([](const FDreamCityLotEdge& Each) { return Each.Category == EDreamCityEdgeCategory::Party; });
			TestEqual(Label + TEXT(" lower bound"), Edge->PartyBottom, bOverlap ? SharedBottom - Lot.BaseZ : 0.0);
			TestEqual(Label + TEXT(" upper bound"), Edge->PartyTop, bOverlap ? SharedTop - Lot.BaseZ : 0.0);
			const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
			TestFalse(Label + TEXT(" expands without errors"), Output.HasErrors());
			const TArray<FWallPiece> Pieces = PiecesOnLine(Output, 800);
			TSet<FDreamCityId> Instances;
			for (const FWallPiece& Piece : Pieces)
			{
				Instances.Add(Piece.Instance);
			}
			TestEqual(Label + TEXT(" fragments have distinct identities"), Instances.Num(), Pieces.Num());
			int32 Expected = 0;
			const auto Expect = [&](const double Bottom, const double Top, const bool bParty)
			{
				++Expected;
				TestTrue(Label + FString::Printf(TEXT(" covers %.0f to %.0f as %s"), Bottom, Top, bParty ? TEXT("Party") : TEXT("Side")),
					Pieces.ContainsByPredicate([&](const FWallPiece& Piece)
					{
						return FMath::IsNearlyEqual(Piece.Bottom, Bottom, 1e-6) && FMath::IsNearlyEqual(Piece.Top, Top, 1e-6)
							&& (bParty ? Piece.Material.StartsWith(TEXT("party")) : Piece.Material == TEXT("side"));
					}));
			};
			if (!bOverlap)
			{
				Expect(Lot.BaseZ, Roof, false);
			}
			else
			{
				if (SharedBottom > Lot.BaseZ)
				{
					Expect(Lot.BaseZ, SharedBottom, false);
				}
				if (bOwner)
				{
					Expect(SharedBottom, SharedTop, true);
				}
				if (Roof > SharedTop)
				{
					Expect(SharedTop, Roof, false);
				}
			}
			TestEqual(Label + TEXT(" draws only the expected fragments"), Pieces.Num(), Expected);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompPartyFlipTest, "DreamCity.Grammar.Comp.APartyWallKeepsItsIdentityWhenOwnershipFlips",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompPartyFlipTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileFaces(*this, TEXT("Faces"), Grammar))
	{
		return false;
	}
	FRow Row = MakeRow(900, 900);
	const TArray<FWallPiece> Before = PiecesOnLine(ExpandForTest(Row.Owner(), Grammar, FDreamCityKit()), 800);

	// The other lot is re-issued with a smaller identity and takes the wall over.
	for (FDreamCityLot* Lot : { &Row.West, &Row.East })
	{
		for (FDreamCityLotEdge& Edge : Lot->Edges)
		{
			if (Edge.Category == EDreamCityEdgeCategory::Party)
			{
				Edge.bOwnsParty = !Edge.bOwnsParty;
			}
		}
	}
	const TArray<FWallPiece> After = PiecesOnLine(ExpandForTest(Row.Other(), Grammar, FDreamCityKit()), 800);
	const TArray<FWallPiece> Former = PiecesOnLine(ExpandForTest(Row.Owner(), Grammar, FDreamCityKit()), 800);

	if (TestEqual(TEXT("one wall before"), Before.Num(), 1) && TestEqual(TEXT("one wall after, from the new owner"), After.Num(), 1))
	{
		TestEqual(TEXT("the same instance identity"), After[0].Instance, Before[0].Instance);
		TestEqual(TEXT("the same random pick"), After[0].Material, Before[0].Material);
		TestEqual(TEXT("the same path below the party edge"), After[0].Path, Before[0].Path);
	}
	TestEqual(TEXT("the former owner builds nothing there now"), Former.Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompNoPartyTest, "DreamCity.Grammar.Comp.WithoutAPartyEntryBothLotsBuildTheSharedEdgeAsSide",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompNoPartyTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Grammar;
	if (!CompileFaces(*this, TEXT("NoParty"), Grammar))
	{
		return false;
	}
	FRow Row = MakeRow(900, 1200);
	const FDreamCityGrammarOutput Owner = ExpandForTest(Row.Owner(), Grammar, FDreamCityKit());
	const FDreamCityGrammarOutput Other = ExpandForTest(Row.Other(), Grammar, FDreamCityKit());
	const TArray<FWallPiece> OwnerPieces = PiecesOnLine(Owner, 800);
	const TArray<FWallPiece> OtherPieces = PiecesOnLine(Other, 800);
	if (TestEqual(TEXT("the owner builds a full wall"), OwnerPieces.Num(), 1) && TestEqual(TEXT("so does the neighbour"), OtherPieces.Num(), 1))
	{
		TestEqual(TEXT("as Side"), OwnerPieces[0].Material, FString(TEXT("side")));
		TestEqual(TEXT("from the ground"), OtherPieces[0].Bottom, 0.0, 1e-9);
	}
	TestTrue(TEXT("and each is told the wall is built twice"), HasDiagnostic(Owner.Diagnostics, DreamCity::GrammarCodes::PartyBuiltTwice)
		&& HasDiagnostic(Other.Diagnostics, DreamCity::GrammarCodes::PartyBuiltTwice));
	return true;
}
}

namespace DreamCityCompTests
{
	/** Bays of 5 m along every front, each a wall polygon and a box laid in it; Straight makes a face of every edge. */
	const TCHAR* const BendSource = TEXT(R"DCG(grammar Bent
{
    Lot  -> extrude(10m) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: S }
    F -> split(X, Fit = Pitch) "[Bay]*"
    Bay(Size = 5m) -> Wall Pane
    Wall -> poly(Material = "bay")
    Pane -> mesh("/Engine/BasicShapes/Cube", Fit = Stretch)
    S -> poly(Material = "side")
}

grammar Straight
{
    Lot  -> extrude(10m) Mass
    Mass -> comp(Faces, Bend = 0deg) { Front: F  Side: S  Back: S }
    F -> split(X, Fit = Pitch) "[Bay]*"
    Bay(Size = 5m) -> Wall Pane
    Wall -> poly(Material = "bay")
    Pane -> mesh("/Engine/BasicShapes/Cube", Fit = Stretch)
    S -> poly(Material = "side")
}
)DCG");

	/** A lot fronting a street that curves round 40 degrees of a 25 m circle, drawn as six edges, 15 m deep. */
	FDreamCityLot CurvedLot(TArray<FVector2D>& OutFront)
	{
		constexpr double Radius = 2500.0;
		constexpr double Depth = 1500.0;
		const auto On = [](const double Distance, const double Degrees)
		{
			const double Radians = FMath::DegreesToRadians(Degrees);
			return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians)) * Distance;
		};
		TArray<FVector2D> Polygon;
		TArray<EDreamCityEdgeCategory> Categories;
		for (int32 Step = 0; Step <= 6; ++Step)
		{
			Polygon.Add(On(Radius, 250.0 + Step * 40.0 / 6.0));
			Categories.Add(Step < 6 ? EDreamCityEdgeCategory::Front : EDreamCityEdgeCategory::Side);
		}
		OutFront = Polygon;
		Polygon.Add(On(Radius - Depth, 290.0));
		Categories.Add(EDreamCityEdgeCategory::Back);
		Polygon.Add(On(Radius - Depth, 250.0));
		Categories.Add(EDreamCityEdgeCategory::Side);
		FDreamCityLot Lot = MakeLot(TEXT("Curved"), Polygon, Categories, 1000.0);
		// One street along the whole front.
		const FDreamCityId Street = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("curved street")).Build();
		for (int32 Edge = 0; Edge < 6; ++Edge)
		{
			Lot.Edges[Edge].Neighbor = Street;
		}
		return Lot;
	}

	/** How far a point is from the front, in plan. */
	double FromFront(const TArray<FVector2D>& Front, const FVector& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Front.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point.X, Point.Y, 0.0), FVector(Front[Index], 0.0), FVector(Front[Index + 1], 0.0));
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Closest, Point));
		}
		return Nearest;
	}

	/** The scope a piece's path ends in, without what the terminal adds: ".../Bay[2]/Wall/poly[0]" is ".../Bay[2]". */
	FString BayOf(const FString& Path)
	{
		const int32 At = Path.Find(TEXT("/Bay["));
		const int32 End = At == INDEX_NONE ? INDEX_NONE : Path.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, At);
		return End == INDEX_NONE ? FString() : Path.Left(End + 1);
	}
}

namespace DreamCityCompTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompBendTest, "DreamCity.Grammar.Comp.AFrontRoundABendIsOneFacadeLaidOnTheCurve",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompBendTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Bent;
	FDreamCityGrammarIR Straight;
	if (!CompileGrammar(*this, BendSource, TEXT("Bent"), Bent) || !CompileGrammar(*this, BendSource, TEXT("Straight"), Straight))
	{
		return false;
	}
	TArray<FVector2D> Front;
	const FDreamCityLot Lot = CurvedLot(Front);
	double Arc = 0;
	for (int32 Index = 0; Index + 1 < Front.Num(); ++Index)
	{
		Arc += FVector2D::Distance(Front[Index], Front[Index + 1]);
	}

	const FDreamCityGrammarOutput BentOut = ExpandForTest(Lot, Bent, FDreamCityKit());
	const FDreamCityGrammarOutput StraightOut = ExpandForTest(Lot, Straight, FDreamCityKit());
	TestFalse(TEXT("the curved front expands"), BentOut.HasErrors());

	// One facade round the bend, its bays fitted to the whole curve: 17.4 m is four bays of 4.36 m, nearer 5 m than three
	// of 5.81 m, not six edges of one bay each.
	TSet<FString> BentBays;
	TSet<FString> BentFaces;
	double BayArea = 0;
	for (const FDreamCityGrammarPolygon& Polygon : BentOut.Polygons)
	{
		if (Polygon.Material != TEXT("bay"))
		{
			continue;
		}
		BentBays.Add(BayOf(Polygon.Path));
		BentFaces.Add(Polygon.Path.Left(Polygon.Path.Find(TEXT("/Bay["))));
		FVector Twice = FVector::ZeroVector;
		for (int32 Index = 1; Index + 1 < Polygon.Points.Num(); ++Index)
		{
			Twice += FVector::CrossProduct(Polygon.Points[Index] - Polygon.Points[0], Polygon.Points[Index + 1] - Polygon.Points[0]);
		}
		BayArea += Twice.Size() * 0.5;
		// Every part of a bay stands on the front itself, the curve's edges.
		for (const FVector& Point : Polygon.Points)
		{
			if (!TestTrue(TEXT("a bay's wall stands on the front"), FromFront(Front, Point) < 1e-3))
			{
				break;
			}
		}
		TestTrue(TEXT("and faces out of the lot, level"), FMath::Abs(Polygon.Normal.Z) < 1e-9 && FVector2D::DotProduct(FVector2D(Polygon.Normal), FVector2D(Polygon.Points[0]).GetSafeNormal()) > 0.9);
	}
	TestEqual(TEXT("one front face"), BentFaces.Num(), 1);
	TestEqual(TEXT("four bays round the bend"), BentBays.Num(), 4);
	TestEqual(TEXT("the walls cover the curved front exactly"), BayArea, Arc * 1000.0, 1.0);

	// Where a bay's wall is cut at a corner of the curve, its texture runs on across the cut.
	const auto UVAt = [](const FDreamCityGrammarPolygon& Polygon, const FVector& Point)
	{
		return FVector2D(FVector::DotProduct(Polygon.UAxis, Point - Polygon.UVOrigin), FVector::DotProduct(Polygon.VAxis, Point - Polygon.UVOrigin)) + Polygon.UVOffset;
	};
	int32 Shared = 0;
	for (int32 A = 0; A < BentOut.Polygons.Num(); ++A)
	{
		for (int32 B = A + 1; B < BentOut.Polygons.Num(); ++B)
		{
			const FDreamCityGrammarPolygon& First = BentOut.Polygons[A];
			const FDreamCityGrammarPolygon& Second = BentOut.Polygons[B];
			if (First.Material != TEXT("bay") || First.Path != Second.Path)
			{
				continue;
			}
			for (const FVector& Point : First.Points)
			{
				if (Second.Points.ContainsByPredicate([&Point](const FVector& Other) { return FVector::Dist(Point, Other) < 1e-3; }))
				{
					++Shared;
					TestTrue(TEXT("the texture runs on across a cut"), UVAt(First, Point).Equals(UVAt(Second, Point), 1e-3));
				}
			}
		}
	}
	TestTrue(TEXT("the bays are cut where the curve turns"), Shared > 0);

	// Each bay's box lies on the chord between where the curve is at its ends, turned along it.
	TArray<const FDreamCityGrammarInstance*> Panes;
	for (const FDreamCityGrammarInstance& Instance : BentOut.Instances)
	{
		Panes.Add(&Instance);
	}
	if (TestEqual(TEXT("a box in every bay"), Panes.Num(), 4))
	{
		TSet<int32> Headings;
		for (const FDreamCityGrammarInstance* Pane : Panes)
		{
			const FVector Along = Pane->Transform.GetUnitAxis(EAxis::X);
			TestTrue(TEXT("a box lies level"), FMath::Abs(Along.Z) < 1e-9);
			TestTrue(TEXT("and on the curve"), FromFront(Front, Pane->Transform.GetLocation()) < 60.0);
			Headings.Add(FMath::RoundToInt(FMath::RadiansToDegrees(FMath::Atan2(Along.Y, Along.X))));
		}
		TestEqual(TEXT("each turned its own way round the bend"), Headings.Num(), 4);
	}

	// Bend = 0 keeps a face per edge: six fronts, a bay each.
	TSet<FString> StraightBays;
	for (const FDreamCityGrammarPolygon& Polygon : StraightOut.Polygons)
	{
		if (Polygon.Material == TEXT("bay"))
		{
			StraightBays.Add(BayOf(Polygon.Path));
		}
	}
	TestEqual(TEXT("with Bend = 0 every edge is a front of its own"), StraightBays.Num(), 6);

	// Edges facing two streets are two fronts however little they turn.
	FDreamCityLot TwoStreets = Lot;
	TwoStreets.Edges[3].Neighbor = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("another street")).Build();
	TwoStreets.Edges[4].Neighbor = TwoStreets.Edges[3].Neighbor;
	TwoStreets.Edges[5].Neighbor = TwoStreets.Edges[3].Neighbor;
	TSet<FString> TwoFaces;
	for (const FDreamCityGrammarPolygon& Polygon : ExpandForTest(TwoStreets, Bent, FDreamCityKit()).Polygons)
	{
		if (Polygon.Material == TEXT("bay"))
		{
			TwoFaces.Add(Polygon.Path.Left(Polygon.Path.Find(TEXT("/Bay["))));
		}
	}
	TestEqual(TEXT("a front per street"), TwoFaces.Num(), 2);

	// Bend takes an angle.
	FDreamCityDcgResult Wrong = DreamCity::Dcg::Compile(TEXT("grammar G { Lot -> extrude(3m) M  M -> comp(Faces, Bend = 3m) { Front: F }  F -> poly(Material = \"f\") }"));
	TestTrue(TEXT("Bend is an angle"), Wrong.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; }));
	return true;
}
}

namespace DreamCityCompTests
{
	/** Every side face a polygon; Wrapped carries each on 20 cm past a convex corner. */
	const TCHAR* const WrapSource = TEXT(R"DCG(grammar Plain
{
    Lot  -> extrude(10m) Mass
    Mass -> comp(Faces) { Front: F  Side: F  Back: F  Party: P }
    F -> poly(Material = "face")
    P -> poly(Material = "party")
}

grammar Wrapped
{
    Lot  -> extrude(10m) Mass
    Mass -> comp(Faces, Wrap = 20cm) { Front: F  Side: F  Back: F  Party: P }
    F -> poly(Material = "face")
    P -> poly(Material = "party")
}
)DCG");

	/** The widths of the polygons in a material, as their areas over their 10 m height, rounded to a millimetre. */
	TArray<double> WidthsOf(const FDreamCityGrammarOutput& Output, const TCHAR* Material)
	{
		TArray<double> Widths;
		for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			if (Polygon.Material != Material)
			{
				continue;
			}
			FVector Twice = FVector::ZeroVector;
			for (int32 Index = 1; Index + 1 < Polygon.Points.Num(); ++Index)
			{
				Twice += FVector::CrossProduct(Polygon.Points[Index] - Polygon.Points[0], Polygon.Points[Index + 1] - Polygon.Points[0]);
			}
			Widths.Add(FMath::RoundToDouble(Twice.Size() * 0.5 / 1000.0 * 10.0) / 10.0);
		}
		Widths.Sort();
		return Widths;
	}
}

namespace DreamCityCompTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompWrapTest, "DreamCity.Grammar.Comp.WrapCarriesAFacePastAConvexCorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompWrapTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Plain;
	FDreamCityGrammarIR Wrapped;
	if (!CompileGrammar(*this, WrapSource, TEXT("Plain"), Plain) || !CompileGrammar(*this, WrapSource, TEXT("Wrapped"), Wrapped))
	{
		return false;
	}
	// A 10 m by 8 m lot: four convex corners, each face carried on 20 cm past its end.
	const FDreamCityLot Lot = MakeRectLot(TEXT("Wrap"), FVector2D::ZeroVector, 0.0, 1000.0, 800.0, 1000.0);
	TestEqual(TEXT("without Wrap the faces are the edges"), WidthsOf(ExpandForTest(Lot, Plain, FDreamCityKit()), TEXT("face")), TArray<double>{ 800.0, 800.0, 1000.0, 1000.0 });
	TestEqual(TEXT("with Wrap each runs on past its corner"), WidthsOf(ExpandForTest(Lot, Wrapped, FDreamCityKit()), TEXT("face")), TArray<double>{ 820.0, 820.0, 1020.0, 1020.0 });

	// An L: its inner corner is concave, and the faces meeting there are not carried on.
	const FDreamCityLot Ell = MakeLot(TEXT("Ell"), { FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 400), FVector2D(500, 400), FVector2D(500, 800), FVector2D(0, 800) },
		{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side }, 1000.0);
	TestEqual(TEXT("an L's concave corner is left as it is"), WidthsOf(ExpandForTest(Ell, Wrapped, FDreamCityKit()), TEXT("face")),
		TArray<double>{ 420.0, 420.0, 500.0, 520.0, 820.0, 1020.0 });

	// A face whose corner turns onto a shared wall is not carried on: the neighbour's front goes on there.
	FDreamCityLot Row = Lot;
	Row.Edges[1].Category = EDreamCityEdgeCategory::Party;
	Row.Edges[1].bOwnsParty = true;
	Row.Edges[1].Party = FDreamCityIdBuilder(EDreamCityIdKind::Party).Text(TEXT("wrap party")).Build();
	Row.Edges[1].PartyTop = 1000.0;
	TestEqual(TEXT("not onto a shared wall, nor a shared wall itself"), WidthsOf(ExpandForTest(Row, Wrapped, FDreamCityKit()), TEXT("face")),
		TArray<double>{ 820.0, 1000.0, 1020.0 });
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
