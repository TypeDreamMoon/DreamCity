// Copyright DreamMoon. All Rights Reserved.

// comp(Faces) on footprints that are not rectangles: each side face takes its footprint edge's category and an
// ordinal counted counter-clockwise from the lot's anchor within that category; a corner lot has two fronts. Shared
// walls follow the ownership rules: the owner builds the wall up to PartyTop, the neighbour builds nothing below it,
// and whatever stands above it is the taller building's own Side face. The wall's identity and randomness hang off
// the party edge, so it is the same wall whichever lot builds it.

#include "DreamCityDcgCompiler.h"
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

using namespace DreamCityCompTests;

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

#endif // WITH_DEV_AUTOMATION_TESTS
