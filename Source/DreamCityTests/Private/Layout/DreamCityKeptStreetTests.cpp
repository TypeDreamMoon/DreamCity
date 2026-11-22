// Copyright DreamMoon. All Rights Reserved.

// Small roads kept: a block mostly where they were kept takes them, as they lay, when a road round it moves -- what lies
// inside left to the centimetre, each end that met the block's outline met to it again -- where a block filled again would
// lay them anew; a locked end stays and is said; and let go, the blocks are filled again as if nothing had been kept. Where
// nothing moved, kept or drawn by hand from the fills, they leave the city as it was to the last bit. A city that keeps any
// is told, once, that they are frozen and how to let them go.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityFills.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityKeptStreetTests
{
	/** A main road along X, a cross road from (200 m, -10 m) to (CrossTop m, 310 m), a grid of lanes square to each block's
	 *  main road. */
	FString Town(const double CrossTop)
	{
		return FString::Printf(TEXT(R"DCT(
city Kept(Seed = 4)
{
    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));
    network {
        Main  = line((-10m, 150m), (410m, 150m), Class = Avenue);
        Cross = line((200m, -10m), (%.1fm, 310m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 4m; }
        class Lane   { Width = 6m; Sidewalk = 2m; }
    }
    district All { Fill = grid(Cell = (60m, 45m), Class = Lane); }
}
)DCT"), CrossTop);
	}

	bool Compile(FAutomationTestBase& Test, const FString& Source, FDreamCityDefinition& Out)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Source);
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		Out = Compiled.City;
		return !Compiled.HasErrors();
	}

	const FDreamCityKeptStreet* Find(const FDreamCityLayout& Layout, const FDreamCityId& Id)
	{
		return Layout.Filled.FindByPredicate([&Id](const FDreamCityKeptStreet& Each) { return Each.Id == Id; });
	}

	double ToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D AB = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0);
		return FVector2D::Distance(Point, A + AB * T);
	}

	/** How far a point lies from the cross road, wherever it was drawn. */
	double FromCross(const FVector2D& Point, const double CrossTop)
	{
		return FMath::Min(ToSegment(Point, FVector2D(20000.0, -1000.0), FVector2D(20000.0, 31000.0)),
			ToSegment(Point, FVector2D(20000.0, -1000.0), FVector2D(CrossTop * 100.0, 31000.0)));
	}

	/** Of the roads laid first, how many lie in Then as they lay, but near the cross road: each point more than 20 m from it
	 *  found again to the centimetre in the road of its identity. */
	int32 Unmoved(const FDreamCityLayout& First, const FDreamCityLayout& Then, const double CrossTop)
	{
		int32 Count = 0;
		for (const FDreamCityKeptStreet& Street : First.Filled)
		{
			const FDreamCityKeptStreet* Again = Find(Then, Street.Id);
			bool bSame = Again != nullptr;
			for (int32 Index = 0; bSame && Index < Street.Points.Num(); ++Index)
			{
				const FVector2D& Point = Street.Points[Index];
				bSame &= FromCross(Point, CrossTop) <= 2000.0
					|| Again->Points.ContainsByPredicate([&Point](const FVector2D& Each) { return FVector2D::Distance(Each, Point) < 1.0; });
			}
			Count += bSame ? 1 : 0;
		}
		return Count;
	}
}

namespace DreamCityKeptStreetTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeptStreetsTest, "DreamCity.Layout.KeptStreets.KeptBlocksMeetTheirRoadsAsTheyMove",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeptStreetsTest::RunTest(const FString& Parameters)
{
	constexpr double Moved = 230.0;
	FDreamCityDefinition First;
	FDreamCityDefinition Then;
	if (!Compile(*this, Town(200.0), First) || !Compile(*this, Town(Moved), Then))
	{
		return false;
	}
	const FDreamCityLayout Laid = DreamCity::BuildCity(First);
	if (!TestTrue(FString::Printf(TEXT("the fills laid small roads (%d) in blocks (%d)"), Laid.Filled.Num(), Laid.FilledAreas.Num()), Laid.Filled.Num() > 8 && Laid.FilledAreas.Num() >= 4))
	{
		return false;
	}

	// The cross road leaned: filled again, the blocks either side lay their lanes anew; kept, they keep them.
	const FDreamCityLayout Plain = DreamCity::BuildCity(Then);
	FDreamCityDefinition Keeping = Then;
	Keeping.KeptStreets = Laid.Filled;
	Keeping.KeptAreas = Laid.FilledAreas;
	const FDreamCityLayout Kept = DreamCity::BuildCity(Keeping);
	const int32 PlainUnmoved = Unmoved(Laid, Plain, Moved);
	const int32 KeptUnmoved = Unmoved(Laid, Kept, Moved);
	TestTrue(FString::Printf(TEXT("filled again, some lanes move (%d of %d stay)"), PlainUnmoved, Laid.Filled.Num()), PlainUnmoved < Laid.Filled.Num());
	TestEqual(TEXT("kept, every lane lies as it did away from the road that moved"), KeptUnmoved, Laid.Filled.Num());

	// Each end that met its block's outline meets it again, where the outline now lies.
	int32 Ends = 0;
	int32 Unmet = 0;
	for (const FDreamCityKeptStreet& Street : Laid.Filled)
	{
		const FDreamCityKeptStreet* Again = Find(Kept, Street.Id);
		if (!Again)
		{
			continue;
		}
		Ends += (Street.bStartMet ? 1 : 0) + (Street.bEndMet ? 1 : 0);
		Unmet += (Street.bStartMet && !Again->bStartMet ? 1 : 0) + (Street.bEndMet && !Again->bEndMet ? 1 : 0);
	}
	TestTrue(FString::Printf(TEXT("ends that met their blocks' outlines (%d)"), Ends), Ends > 8);
	TestEqual(TEXT("each meets it again"), Unmet, 0);
	TestFalse(TEXT("nothing said"), Kept.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5802") || Each.Code == TEXT("DCT5803"); }));

	// A locked end the outline moved off stays, and is said: a lane west of the cross road, ending on it well north of the
	// main road, where the cross road now leans away east.
	FDreamCityDefinition Locked = Keeping;
	FDreamCityKeptStreet* Near = nullptr;
	FVector2D End = FVector2D::ZeroVector;
	for (FDreamCityKeptStreet& Street : Locked.KeptStreets)
	{
		for (const bool bStart : { true, false })
		{
			const FVector2D& Point = bStart ? Street.Points[0] : Street.Points.Last();
			const FVector2D& Inward = bStart ? Street.Points[1] : Street.Points.Last(1);
			if (!Near && !Street.bClosed && (bStart ? Street.bStartMet : Street.bEndMet) && FromCross(Point, 200.0) < 500.0 && Inward.X < Point.X - 100.0 && Point.Y > 18000.0)
			{
				Near = &Street;
				End = Point;
				(bStart ? Street.bStartLocked : Street.bEndLocked) = true;
			}
		}
	}
	if (TestNotNull(TEXT("a kept lane ending on the cross road"), Near))
	{
		const FDreamCityLayout Held = DreamCity::BuildCity(Locked);
		const FDreamCityKeptStreet* Again = Find(Held, Near->Id);
		TestTrue(TEXT("its end stays"), Again && Again->Points.ContainsByPredicate([&End](const FVector2D& Each) { return FVector2D::Distance(Each, End) < 1.0; }));
		TestTrue(TEXT("and is said"), Held.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5802"); }));
	}

	// Let go everywhere, the blocks are filled as if nothing had been kept.
	FDreamCityDefinition Released = Keeping;
	TestTrue(TEXT("letting go lets something go"), DreamCity::Kept::Replan(Released.KeptStreets, Released.KeptAreas, FBox2D(FVector2D(-1e9), FVector2D(1e9))) > 0);
	TestTrue(TEXT("nothing is left kept"), Released.KeptStreets.IsEmpty() && Released.KeptAreas.IsEmpty());
	const FDreamCityLayout Refilled = DreamCity::BuildCity(Released);
	bool bSame = Refilled.Filled.Num() == Plain.Filled.Num();
	for (int32 Index = 0; bSame && Index < Plain.Filled.Num(); ++Index)
	{
		bSame &= Refilled.Filled[Index].Id == Plain.Filled[Index].Id && Refilled.Filled[Index].Points == Plain.Filled[Index].Points;
	}
	TestTrue(TEXT("let go, filled as if never kept"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeptToTheBitTest, "DreamCity.Layout.KeptStreets.AKeptRoadWhoseBlockStayedComesBackToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeptToTheBitTest::RunTest(const FString& Parameters)
{
	// A block 200 m square, and a road kept in it: its points as a fill works them out, to no round figure, its last a hair past
	// the block's east road, where the fill met it.
	FDreamCityFillFrame Frame;
	Frame.Face = FDreamCityId(EDreamCityIdKind::Face, 0xFACE);
	Frame.Polygon = { FVector2D(0, 0), FVector2D(20000, 0), FVector2D(20000, 20000), FVector2D(0, 20000) };
	FDreamCityKeptStreet Street;
	Street.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("Kept")).Build();
	Street.Class = TEXT("Lane");
	Street.Points = { FVector2D(3000.1234567, 4000.7654321), FVector2D(9876.5432109, 11111.1111111), FVector2D(20000.4, 13579.2468) };
	Street.bEndMet = true;
	TArray<FDreamCityDiagnostic> Said;
	const TArray<FDreamCityFillRoad> Again = DreamCity::Kept::Adapt({ Street }, 0, Frame, Said);
	if (TestEqual(TEXT("one road"), Again.Num(), 1))
	{
		TestTrue(TEXT("its points as they were, to the bit"), Again[0].Points == Street.Points);
	}

	// A loop kept all round something, of as many points as its array holds room for.
	FDreamCityKeptStreet Loop;
	Loop.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("Loop")).Build();
	Loop.Class = TEXT("Lane");
	Loop.bClosed = true;
	Loop.Points = { FVector2D(6000, 6000), FVector2D(14000, 6000), FVector2D(14000, 14000), FVector2D(6000, 14000) };
	Loop.Points.Shrink();
	const TArray<FDreamCityFillRoad> Round = DreamCity::Kept::Adapt({ Loop }, 0, Frame, Said);
	TestTrue(TEXT("a loop comes back a loop, as it was"), Round.Num() == 1 && Round[0].bClosed && Round[0].Points == Loop.Points);
	TestEqual(TEXT("nothing said"), Said.Num(), 0);
	return true;
}
}

namespace DreamCityKeptStreetTests
{
	/** A main road along X through the origin, an avenue across it at a slant, a grid of streets turned to neither in each block,
	 *  ways on foot through the blocks those close, open ground reserved, and a tower whose ground the streets run along; and
	 *  the small roads of Exact/Streets drawn by hand. */
	const TCHAR* Exact = TEXT(R"DCT(
city Exact(Seed = 7)
{
    Boundary = rect(Size = (560m, 440m), Center = (0m, 0m));
    network {
        Main  = line((-290m, 0m), (290m, 0m), Class = Avenue);
        Cross = line((-60m, -230m), (70m, 230m), Class = Avenue);
        Hand  = streets("Exact/Streets", Class = Local);
        class Avenue  { Width = 18m; Sidewalk = 4m; }
        class Local   { Width = 10m; Sidewalk = 3m; }
        class Passage { Width = 3m; Sidewalk = 0m; Foot = true; }
    }
    district All {
        Fill    = grid(Cell = (110m, 80m), Turn = 17deg, Jitter = 0.05, Class = Local);
        Infill  = grid(Cell = (30m, 400m), Merge = 20%, Class = Passage);
        Lots    = subdivide(Frontage = 14m .. 24m, MaxDepth = 26m, MinArea = 100m2);
        Reserve = { Plaza: 6%, Square(Area = 400m2 .. 2500m2): 10% };
    }
    landmark Tower { Footprint = rect(Size = (30m, 30m), Center = (150m, 110m)); Height = 60m; Setback = 14m; }
}
)DCT");

	bool CompileExact(FAutomationTestBase& Test, const IDreamCityDctSplines& Splines, FDreamCityDefinition& Out)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Exact, &Splines);
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		Out = Compiled.City;
		return !Compiled.HasErrors();
	}

	/** Whether two layouts are the same city to the last bit: every road the network was given, every lot. */
	bool SameToTheBit(const FDreamCityLayout& A, const FDreamCityLayout& B, FString& OutWhy)
	{
		if (A.Network.ParentEdges.Num() != B.Network.ParentEdges.Num())
		{
			OutWhy = FString::Printf(TEXT("%d roads and %d"), A.Network.ParentEdges.Num(), B.Network.ParentEdges.Num());
			return false;
		}
		for (int32 Index = 0; Index < A.Network.ParentEdges.Num(); ++Index)
		{
			const FDreamCityParentEdge& Road = A.Network.ParentEdges[Index];
			const FDreamCityParentEdge& Other = B.Network.ParentEdges[Index];
			if (Road.Id != Other.Id || Road.Points != Other.Points)
			{
				OutWhy = FString::Printf(TEXT("road %s lies otherwise"), *Road.Id.ToString());
				return false;
			}
		}
		if (A.Lots.Num() != B.Lots.Num())
		{
			OutWhy = FString::Printf(TEXT("%d lots and %d"), A.Lots.Num(), B.Lots.Num());
			return false;
		}
		TMap<FDreamCityId, const FDreamCityLot*> Of;
		for (const FDreamCityLot& Lot : B.Lots)
		{
			Of.Add(Lot.Id, &Lot);
		}
		for (const FDreamCityLot& Lot : A.Lots)
		{
			const FDreamCityLot* const* Other = Of.Find(Lot.Id);
			if (!Other || (*Other)->Polygon != Lot.Polygon)
			{
				OutWhy = FString::Printf(TEXT("lot %s %s"), *Lot.Id.ToString(), Other ? TEXT("is cut otherwise") : TEXT("is gone"));
				return false;
			}
		}
		return true;
	}
}

namespace DreamCityKeptStreetTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeptEverywhereTest, "DreamCity.Layout.KeptStreets.KeptOrDrawnWhereNothingMovedTheCityIsTheSameToTheBit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeptEverywhereTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FDctSplineTable Empty;
	FDreamCityDefinition First;
	if (!CompileExact(*this, Empty, First))
	{
		return false;
	}
	const FDreamCityLayout Laid = DreamCity::BuildCity(First);
	const int32 Infilled = Laid.Filled.FilterByPredicate([](const FDreamCityKeptStreet& Each) { return Each.Pass == 2; }).Num();
	const int32 Along = Laid.Filled.FilterByPredicate([](const FDreamCityKeptStreet& Each) { return Each.Along.IsValid(); }).Num();
	if (!TestTrue(FString::Printf(TEXT("the fills laid streets (%d), ways on foot through the blocks they closed (%d) and streets along the tower's ground (%d)"),
		Laid.Filled.Num(), Infilled, Along), Laid.Filled.Num() > 20 && Infilled > 4 && Along > 0))
	{
		return false;
	}

	// Every block kept, every road of the fills with it.
	FDreamCityDefinition Keeping = First;
	Keeping.KeptStreets = Laid.Filled;
	Keeping.KeptAreas = Laid.FilledAreas;
	FString Why;
	const bool bKept = SameToTheBit(Laid, DreamCity::BuildCity(Keeping), Why);
	TestTrue(FString::Printf(TEXT("kept, the city as it was to the bit%s%s"), bKept ? TEXT("") : TEXT(": "), *Why), bKept);

	// Every road but the streets along the tower's ground drawn as a spline, its points where the road's lie; those streets
	// kept, as Draw Small Roads As Splines does.
	DreamCityTests::FDctSplineTable Splines;
	FDreamCityDefinition Drawn;
	for (const FDreamCityKeptStreet& Street : Laid.Filled)
	{
		if (Street.Along.IsValid())
		{
			Drawn.KeptStreets.Add(Street);
			continue;
		}
		TArray<FVector> Points;
		for (const FVector2D& Point : Street.Points)
		{
			Points.Add(FVector(Point, 0.0));
		}
		Splines.Add(TEXT("Exact/Streets"), DreamCity::Kept::DrawnGuid(Street), Points, Street.bClosed);
		// Of its road's class, as Draw Small Roads As Splines draws it.
		FDreamCityDctSpline& Spline = Splines.Paths[TEXT("Exact/Streets")].Last();
		Spline.Road.bClass = true;
		Spline.Road.Class = Street.Class;
	}
	const TArray<FDreamCityKeptStreet> Kept = Drawn.KeptStreets;
	if (!CompileExact(*this, Splines, Drawn))
	{
		return false;
	}
	Drawn.KeptStreets = Kept;
	Drawn.KeptAreas = Laid.FilledAreas;
	const bool bDrawn = SameToTheBit(Laid, DreamCity::BuildCity(Drawn), Why);
	TestTrue(FString::Printf(TEXT("drawn, the city as it was to the bit%s%s"), bDrawn ? TEXT("") : TEXT(": "), *Why), bDrawn);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKeptFrozenTest, "DreamCity.Layout.KeptStreets.ACityThatKeepsSmallRoadsIsToldOnceTheyAreFrozenAndHowToLetThemGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKeptFrozenTest::RunTest(const FString& Parameters)
{
	FDreamCityDefinition First;
	if (!Compile(*this, Town(200.0), First))
	{
		return false;
	}
	const FDreamCityLayout Laid = DreamCity::BuildCity(First);
	if (!TestTrue(TEXT("the fills laid small roads in more than one block"), Laid.Filled.Num() > 1 && Laid.FilledAreas.Num() > 1))
	{
		return false;
	}
	const auto Told = [](const FDreamCityDefinition& Definition)
	{
		return DreamCity::BuildCity(Definition).Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT5214"); });
	};
	TestEqual(TEXT("nothing kept: nothing told"), Told(First).Num(), 0);

	// Every road and block kept: told once for the city, a warning that says how many and how to let them go.
	FDreamCityDefinition Keeping = First;
	Keeping.KeptStreets = Laid.Filled;
	Keeping.KeptAreas = Laid.FilledAreas;
	const TArray<FDreamCityDiagnostic> Kept = Told(Keeping);
	if (TestEqual(TEXT("kept: told once"), Kept.Num(), 1))
	{
		const FString Counts = FString::Printf(TEXT("%d small roads in %d blocks"), Laid.Filled.Num(), Laid.FilledAreas.Num());
		TestTrue(*FString::Printf(TEXT("a warning that says how many, and how to let them go (%s)"), *Kept[0].Message),
			Kept[0].Severity == EDreamCityDiagnosticSeverity::Warning && Kept[0].Message.Contains(Counts) && Kept[0].Message.Contains(TEXT("Let Kept Small Roads Go"))
			&& Kept[0].Message.Contains(TEXT("edits { }")));
	}

	// Blocks kept and no roads -- their roads drawn as splines -- or roads and no blocks: told all the same.
	FDreamCityDefinition Blocks = First;
	Blocks.KeptAreas = Laid.FilledAreas;
	TestEqual(TEXT("blocks kept, no roads: told"), Told(Blocks).Num(), 1);
	FDreamCityDefinition Roads = First;
	Roads.KeptStreets = Laid.Filled;
	TestEqual(TEXT("roads kept, no blocks: told"), Told(Roads).Num(), 1);

	// A road drawn by hand is the level's, not kept: nothing told.
	FDreamCityDefinition Drawn = First;
	FDreamCityKeptStreet& Hand = Drawn.DrawnStreets.Add_GetRef(Laid.Filled[0]);
	Hand.bDrawn = true;
	TestEqual(TEXT("a road drawn by hand: nothing told"), Told(Drawn).Num(), 0);

	// Let go everywhere: nothing told.
	FDreamCityDefinition Released = Keeping;
	DreamCity::Kept::Replan(Released.KeptStreets, Released.KeptAreas, FBox2D(FVector2D(-1e9), FVector2D(1e9)));
	TestEqual(TEXT("let go: nothing told"), Told(Released).Num(), 0);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
