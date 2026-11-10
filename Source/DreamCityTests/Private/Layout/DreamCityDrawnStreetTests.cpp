// Copyright DreamMoon. All Rights Reserved.

// Small roads drawn by hand: the splines a .dct reads with streets(). Drawn from the roads the fills laid, each holding its
// road's identity, they leave the city as it was, lot for lot; drawn new across a block, the fill lays its own round it and
// its ends meet the block's roads; and one moved off where the fill would lay it again leaves no two roads one identity.

#include "Algo/Reverse.h"
#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityKeptStreets.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDrawnStreetTests
{
	/** A main road along X, a cross road along Y, a grid of lanes in each block; and the small roads of Streets drawn by hand. */
	const TCHAR* Town = TEXT(R"DCT(
city Drawn(Seed = 4)
{
    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));
    network {
        Main  = line((-10m, 150m), (410m, 150m), Class = Avenue);
        Cross = line((200m, -10m), (200m, 310m), Class = Avenue);
        Hand  = streets("Drawn/Streets", Class = Lane);
        class Avenue { Width = 12m; Sidewalk = 4m; }
        class Lane   { Width = 6m; Sidewalk = 2m; }
    }
    district All { Fill = grid(Cell = (60m, 45m), Class = Lane); }
}
)DCT");

	bool Compile(FAutomationTestBase& Test, const IDreamCityDctSplines& Splines, FDreamCityDefinition& Out)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Town, &Splines);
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

	/** Two layouts with the same lots: each identity, on the same outline to the centimetre. */
	bool SameLots(const FDreamCityLayout& A, const FDreamCityLayout& B, FString& OutWhy)
	{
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
			if (!Other || (*Other)->Polygon.Num() != Lot.Polygon.Num())
			{
				OutWhy = FString::Printf(TEXT("lot %s %s"), *Lot.Id.ToString(), Other ? TEXT("is cut otherwise") : TEXT("is gone"));
				return false;
			}
			for (int32 Index = 0; Index < Lot.Polygon.Num(); ++Index)
			{
				if (FVector2D::Distance(Lot.Polygon[Index], (*Other)->Polygon[Index]) > 1.0)
				{
					OutWhy = FString::Printf(TEXT("lot %s moved"), *Lot.Id.ToString());
					return false;
				}
			}
		}
		return true;
	}

	double ToPolyline(const FVector2D& Point, const TArray<FVector2D>& Line)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D AB = Line[Index + 1] - Line[Index];
			const double T = FMath::Clamp(FVector2D::DotProduct(Point - Line[Index], AB) / AB.SizeSquared(), 0.0, 1.0);
			Best = FMath::Min(Best, FVector2D::Distance(Point, Line[Index] + AB * T));
		}
		return Best;
	}
}

using namespace DreamCityDrawnStreetTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDrawnFromFillsTest, "DreamCity.Layout.DrawnStreets.SmallRoadsDrawnFromTheFillsLeaveTheCityAsItWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDrawnFromFillsTest::RunTest(const FString& Parameters)
{
	// Nothing drawn yet: the folder is empty, and that is no error.
	DreamCityTests::FDctSplineTable Empty;
	FDreamCityDefinition First;
	if (!Compile(*this, Empty, First))
	{
		return false;
	}
	TestTrue(TEXT("nothing drawn"), First.DrawnStreets.IsEmpty());
	const FDreamCityLayout Laid = DreamCity::BuildCity(First);
	if (!TestTrue(FString::Printf(TEXT("the fills laid small roads (%d)"), Laid.Filled.Num()), Laid.Filled.Num() > 8))
	{
		return false;
	}

	// Every one of them drawn as a spline holding its identity and its fill, and their blocks kept.
	DreamCityTests::FDctSplineTable Splines;
	for (const FDreamCityKeptStreet& Street : Laid.Filled)
	{
		TArray<FVector> Points;
		for (const FVector2D& Point : Street.Points)
		{
			Points.Add(FVector(Point, 0.0));
		}
		Splines.Add(TEXT("Drawn/Streets"), DreamCity::Kept::DrawnGuid(Street), Points, Street.bClosed);
	}
	FDreamCityDefinition Drawn;
	if (!Compile(*this, Splines, Drawn))
	{
		return false;
	}
	TestEqual(TEXT("each read as a small road drawn by hand"), Drawn.DrawnStreets.Num(), Laid.Filled.Num());
	bool bSameIds = Drawn.DrawnStreets.Num() == Laid.Filled.Num();
	for (int32 Index = 0; bSameIds && Index < Laid.Filled.Num(); ++Index)
	{
		const FDreamCityKeptStreet& Read = Drawn.DrawnStreets[Index];
		const FDreamCityKeptStreet& From = Laid.Filled[Index];
		bSameIds &= Read.Id == From.Id && Read.Pass == From.Pass && Read.bStartMet == From.bStartMet && Read.bEndMet == From.bEndMet && Read.bDrawn && !Read.bMeetsNear;
	}
	TestTrue(TEXT("each with the identity, the fill and the ends of the road it was drawn from"), bSameIds);
	Drawn.KeptAreas = Laid.FilledAreas;
	// Read in whatever order the level holds them.
	Algo::Reverse(Drawn.DrawnStreets);
	const FDreamCityLayout FromSplines = DreamCity::BuildCity(Drawn);
	FString Why;
	const bool bSame = SameLots(Laid, FromSplines, Why);
	if (!bSame)
	{
		// Which roads lie otherwise.
		TMap<FDreamCityId, TArray<FVector>> Before;
		TMap<FDreamCityId, TArray<FVector>> After;
		for (const FDreamCitySubEdge& Edge : Laid.Network.SubEdges)
		{
			Before.FindOrAdd(Edge.Parent).Append(Edge.Points);
		}
		for (const FDreamCitySubEdge& Edge : FromSplines.Network.SubEdges)
		{
			After.FindOrAdd(Edge.Parent).Append(Edge.Points);
		}
		for (const TPair<FDreamCityId, TArray<FVector>>& Each : Before)
		{
			const TArray<FVector>* Other = After.Find(Each.Key);
			if (!Other || *Other != Each.Value)
			{
				AddInfo(FString::Printf(TEXT("road %s: %d points before (%.0f,%.0f)..(%.0f,%.0f), %s"), *Each.Key.ToString(), Each.Value.Num(), Each.Value[0].X, Each.Value[0].Y, Each.Value.Last().X, Each.Value.Last().Y,
					Other ? *FString::Printf(TEXT("%d after (%.0f,%.0f)..(%.0f,%.0f)"), Other->Num(), (*Other)[0].X, (*Other)[0].Y, Other->Last().X, Other->Last().Y) : TEXT("gone")));
			}
		}
		for (const TPair<FDreamCityId, TArray<FVector>>& Each : After)
		{
			if (!Before.Contains(Each.Key))
			{
				AddInfo(FString::Printf(TEXT("road %s new: (%.0f,%.0f)..(%.0f,%.0f)"), *Each.Key.ToString(), Each.Value[0].X, Each.Value[0].Y, Each.Value.Last().X, Each.Value.Last().Y));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the city as it was, lot for lot%s%s"), bSame ? TEXT("") : TEXT(": "), *Why), bSame);
	TestTrue(TEXT("roads drawn by hand are not the fills' to keep"), FromSplines.Filled.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDrawnNewTest, "DreamCity.Layout.DrawnStreets.TheFillLaysItsRoadsRoundAStreetDrawnByHand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDrawnNewTest::RunTest(const FString& Parameters)
{
	// Drawn across the north-east block, 7 m short of the cross road at its west end and of the boundary at its east.
	const FGuid Guid(1, 2, 3, 4);
	const TArray<FVector2D> Line = { FVector2D(20700.0, 20000.0), FVector2D(30000.0, 23000.0), FVector2D(39300.0, 22000.0) };
	DreamCityTests::FDctSplineTable Splines;
	Splines.Add(TEXT("Drawn/Streets"), Guid, { FVector(Line[0], 0.0), FVector(Line[1], 0.0), FVector(Line[2], 0.0) });
	FDreamCityDefinition City;
	if (!Compile(*this, Splines, City) || !TestEqual(TEXT("one small road drawn"), City.DrawnStreets.Num(), 1))
	{
		return false;
	}
	const FDreamCityId Id = DreamCity::Kept::DrawnId(Guid);
	TestEqual(TEXT("its identity from its spline's"), City.DrawnStreets[0].Id, Id);
	TestEqual(TEXT("laid with the blocks' own fill"), City.DrawnStreets[0].Pass, 0);
	TestTrue(TEXT("its ends meeting the roads they come near"), City.DrawnStreets[0].bMeetsNear);
	const FDreamCityLayout Laid = DreamCity::BuildCity(City);

	// It is a road of the city, its west end on the cross road.
	double West = TNumericLimits<double>::Max();
	bool bFound = false;
	for (const FDreamCitySubEdge& Edge : Laid.Network.SubEdges)
	{
		if (Edge.Parent == Id)
		{
			bFound = true;
			for (const FVector& Point : Edge.Points)
			{
				West = FMath::Min(West, Point.X);
			}
		}
	}
	TestTrue(TEXT("a road of the city"), bFound);
	TestTrue(FString::Printf(TEXT("its end met to the cross road (%.0f cm)"), West), FMath::Abs(West - 20000.0) < 100.0);

	// The fill lays none of its own along it.
	int32 Along = 0;
	for (const FDreamCityKeptStreet& Street : Laid.Filled)
	{
		int32 Near = 0;
		for (const FVector2D& Point : Street.Points)
		{
			Near += ToPolyline(Point, Line) < 300.0 ? 1 : 0;
		}
		Along += Street.Points.Num() >= 2 && Near == Street.Points.Num() ? 1 : 0;
	}
	TestEqual(TEXT("no road of the fill along it"), Along, 0);

	// Lots face it.
	int32 Facing = 0;
	for (const FDreamCityLot& Lot : Laid.Lots)
	{
		Facing += Lot.FrontageEdge == Id ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("lots face it (%d)"), Facing), Facing > 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDrawnMovedTest, "DreamCity.Layout.DrawnStreets.AStreetDrawnFromTheFillMovedLeavesNoTwoRoadsOneIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDrawnMovedTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FDctSplineTable Empty;
	FDreamCityDefinition First;
	if (!Compile(*this, Empty, First))
	{
		return false;
	}
	const FDreamCityLayout Laid = DreamCity::BuildCity(First);
	const FDreamCityKeptStreet* Straight = Laid.Filled.FindByPredicate([](const FDreamCityKeptStreet& Each) { return !Each.bClosed && Each.Points.Num() >= 2 && Each.Pass == 0; });
	if (!TestNotNull(TEXT("a road of the fill"), Straight))
	{
		return false;
	}
	// Drawn from it, then moved 12 m aside, its block not kept: the fill would lay it again where it was.
	const FVector2D Way = (Straight->Points.Last() - Straight->Points[0]).GetSafeNormal();
	const FVector2D Aside = FVector2D(-Way.Y, Way.X) * 1200.0;
	TArray<FVector> Points;
	for (const FVector2D& Point : Straight->Points)
	{
		Points.Add(FVector(Point + Aside, 0.0));
	}
	DreamCityTests::FDctSplineTable Splines;
	Splines.Add(TEXT("Drawn/Streets"), DreamCity::Kept::DrawnGuid(*Straight), Points);
	FDreamCityDefinition Moved;
	if (!Compile(*this, Splines, Moved))
	{
		return false;
	}
	const FDreamCityLayout Again = DreamCity::BuildCity(Moved);
	int32 Holding = 0;
	for (const FDreamCityParentEdge& Edge : Again.Network.ParentEdges)
	{
		Holding += Edge.Id == Straight->Id ? 1 : 0;
	}
	TestEqual(TEXT("one road holds its identity"), Holding, 1);
	TestFalse(TEXT("and the fill keeps none of it"), Again.Filled.ContainsByPredicate([Straight](const FDreamCityKeptStreet& Each) { return Each.Id == Straight->Id; }));
	return true;
}

#endif
