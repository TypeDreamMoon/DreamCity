// Copyright DreamMoon. All Rights Reserved.

// What a city's cells mark on its navigation mesh (Navigation.md, What each part is): triangles as few convex pieces, none
// rising more than a metre across itself; a cell's roads, its crossings over them and its railways' tracks; each lot with
// bodies closed over its ground floor to over its top, but round a way that goes over it; its lifts in the cell their
// middles are in; each kind of mark a component of its own, telling the mesh its areas; and a cell's components made again
// only where its marks changed.

#include "AI/Navigation/NavAreaBase.h"
#include "AI/Navigation/NavigationElement.h"
#include "AI/Navigation/NavigationRelevantData.h"
#include "AI/NavigationModifier.h"
#include "DreamCityCollision.h"
#include "DreamCityData.h"
#include "DreamCityNavMarks.h"
#include "DreamCityTraffic.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNavMarksTests
{
	/** A strip of Quads squares of Side cm along X from the origin, rising Rise cm from end to end, as triangles' corners. */
	TArray<FVector> Strip(const int32 Quads, const double Side, const double Rise)
	{
		TArray<FVector> Corners;
		for (int32 Index = 0; Index < Quads; ++Index)
		{
			const double X0 = Index * Side;
			const double X1 = X0 + Side;
			const double Z0 = Rise * Index / Quads;
			const double Z1 = Rise * (Index + 1) / Quads;
			Corners.Append({ FVector(X0, 0.0, Z0), FVector(X1, 0.0, Z1), FVector(X1, Side, Z1) });
			Corners.Append({ FVector(X0, 0.0, Z0), FVector(X1, Side, Z1), FVector(X0, Side, Z0) });
		}
		return Corners;
	}

	double LoopArea(const TArray<FVector>& Loop)
	{
		double Twice = 0.0;
		for (int32 Index = 0; Index < Loop.Num(); ++Index)
		{
			const FVector& A = Loop[Index];
			const FVector& B = Loop[(Index + 1) % Loop.Num()];
			Twice += A.X * B.Y - B.X * A.Y;
		}
		return Twice * 0.5;
	}

	bool IsConvex(const TArray<FVector>& Loop)
	{
		for (int32 Index = 0; Index < Loop.Num(); ++Index)
		{
			const FVector& A = Loop[(Index + Loop.Num() - 1) % Loop.Num()];
			const FVector& B = Loop[Index];
			const FVector& C = Loop[(Index + 1) % Loop.Num()];
			if ((B.X - A.X) * (C.Y - A.Y) - (B.Y - A.Y) * (C.X - A.X) < -1e-3)
			{
				return false;
			}
		}
		return true;
	}

	double RiseOf(const TArray<FVector>& Loop)
	{
		double Low = TNumericLimits<double>::Max();
		double High = TNumericLimits<double>::Lowest();
		for (const FVector& Point : Loop)
		{
			Low = FMath::Min(Low, Point.Z);
			High = FMath::Max(High, Point.Z);
		}
		return High - Low;
	}

	/** A surface of Kind of Corners, three a triangle. */
	FDreamCitySurfaceMesh SurfaceOf(const EDreamCitySurfaceKind Kind, const TArray<FVector>& Corners)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.Kind = Kind;
		for (const FVector& Corner : Corners)
		{
			Surface.Indices.Add(Surface.Positions.Add(FVector3f(Corner)));
		}
		return Surface;
	}

	/** Corners moved by Offset. */
	TArray<FVector> Moved(TArray<FVector> Corners, const FVector& Offset)
	{
		for (FVector& Corner : Corners)
		{
			Corner += Offset;
		}
		return Corners;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavPiecesTest, "DreamCity.Navigation.Marks.TrianglesAreFewConvexPiecesNoneRisingMoreThanAMetre",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavPiecesTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::Navigation;
		// A flat strip of ten squares: one piece, its four corners, its whole area.
		{
			TArray<TArray<FVector>> Pieces;
			ConvexPieces(Strip(10, 400.0, 0.0), Pieces);
			if (TestEqual(TEXT("a flat strip one piece"), Pieces.Num(), 1))
			{
				TestEqual(TEXT("of four corners"), Pieces[0].Num(), 4);
				TestEqual(TEXT("of the strip's whole area"), LoopArea(Pieces[0]), 10.0 * 400.0 * 400.0, 1.0);
			}
		}
		// The same strip rising 4 m end to end: pieces each rising no more than a metre, all of it covered.
		{
			TArray<TArray<FVector>> Pieces;
			ConvexPieces(Strip(10, 400.0, 400.0), Pieces);
			TestTrue(TEXT("a ramp several pieces"), Pieces.Num() >= 4);
			double Area = 0.0;
			bool bLow = true;
			for (const TArray<FVector>& Piece : Pieces)
			{
				Area += LoopArea(Piece);
				bLow &= RiseOf(Piece) <= MostRise + 1e-6;
			}
			TestTrue(TEXT("none rising more than a metre"), bLow);
			TestEqual(TEXT("all of it covered"), Area, 10.0 * 400.0 * 400.0, 1.0);
		}
		// An L of three squares: convex pieces, more than one, of its whole area, counter-clockwise from above.
		{
			TArray<FVector> Corners = Strip(2, 400.0, 0.0);
			Corners.Append(Moved(Strip(1, 400.0, 0.0), FVector(0.0, 400.0, 0.0)));
			TArray<TArray<FVector>> Pieces;
			ConvexPieces(Corners, Pieces);
			TestTrue(TEXT("an L more than one piece"), Pieces.Num() >= 2);
			double Area = 0.0;
			bool bConvex = true;
			for (const TArray<FVector>& Piece : Pieces)
			{
				Area += LoopArea(Piece);
				bConvex &= IsConvex(Piece) && LoopArea(Piece) > 0.0;
			}
			TestTrue(TEXT("each convex, counter-clockwise"), bConvex);
			TestEqual(TEXT("of the L's whole area"), Area, 3.0 * 400.0 * 400.0, 1.0);
		}
		// Triangles turned either way, and one of no area, are pieces as well as any.
		{
			TArray<FVector> Corners = { FVector(0, 0, 0), FVector(0, 400, 0), FVector(400, 0, 0), FVector(0, 0, 0), FVector(10, 0, 0), FVector(20, 0, 0) };
			TArray<TArray<FVector>> Pieces;
			ConvexPieces(Corners, Pieces);
			TestTrue(TEXT("a triangle the other way turned, the flat one dropped"), Pieces.Num() == 1 && LoopArea(Pieces[0]) > 0.0);
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavCellMarksTest, "DreamCity.Navigation.Marks.ACellMarksItsRoadsCrossingsWhatIsClosedAndItsLifts",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavCellMarksTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::Navigation;
		const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), TEXT("MarkedCity"), RF_Transient));
		const FBox2D Rect(FVector2D(0.0), FVector2D(12800.0));
		FDreamCityCell Cell;

		// A road along the cell's south, a crossing over it -- its walkway 4 m wide from sidewalk to sidewalk, its bars painted
		// with gaps between them -- one whose middle is in the next cell, and a railway's track beside it.
		Cell.Surfaces.Add(SurfaceOf(EDreamCitySurfaceKind::Carriageway, Strip(8, 800.0, 0.0)));
		for (int32 Bar = 0; Bar < 5; ++Bar)
		{
			Cell.Surfaces.Add(SurfaceOf(EDreamCitySurfaceKind::Crossing, Moved(Strip(1, 50.0, 0.0), FVector(1200.0 + Bar * 80.0, 100.0, 2.0))));
		}
		FDreamCityWalkway& Over = City->Traffic.Walkways.AddDefaulted_GetRef();
		Over.Kind = EDreamCityWalkwayKind::Crossing;
		Over.Width = 400.0f;
		Over.Points = { FVector(1400, -100, 15), FVector(1400, 900, 15) };
		FDreamCityWalkway& OverNext = City->Traffic.Walkways.AddDefaulted_GetRef();
		OverNext.Kind = EDreamCityWalkwayKind::Crossing;
		OverNext.Width = 400.0f;
		OverNext.Points = { FVector(13400, -100, 15), FVector(13400, 900, 15) };
		Cell.Surfaces.Add(SurfaceOf(EDreamCitySurfaceKind::Trackbed, Moved(Strip(4, 800.0, 0.0), FVector(0.0, 1000.0, 0.0))));
		// A tram line's rails along the road and over the crossing, 7 cm wide, 2.5 cm over it, 1.435 m apart: no bed under them.
		for (const double Y : { 328.25, 471.75 })
		{
			Cell.Surfaces.Add(SurfaceOf(EDreamCitySurfaceKind::Rail, { FVector(0.0, Y, 2.5), FVector(6400.0, Y, 2.5), FVector(6400.0, Y + 7.0, 2.5),
				FVector(0.0, Y, 2.5), FVector(6400.0, Y + 7.0, 2.5), FVector(0.0, Y + 7.0, 2.5) }));
		}
		// A lot to the north, built ten metres high, a deck over it at 6 m.
		FDreamCityLot& Lot = City->Lots.AddDefaulted_GetRef();
		Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, 7);
		Lot.BaseZ = 0.0;
		Lot.Polygon = { FVector2D(2000, 4000), FVector2D(4000, 4000), FVector2D(4000, 6000), FVector2D(2000, 6000) };
		Cell.Surfaces.Add(SurfaceOf(EDreamCitySurfaceKind::Sidewalk, Moved(Strip(1, 500.0, 0.0), FVector(2500.0, 4500.0, 600.0))));
		FDreamCityLotBody Body;
		Body.Table.Lot = Lot.Id;
		FKBoxElem Building(2000.0f, 2000.0f, 1000.0f);
		Building.Center = FVector(3000.0, 5000.0, 500.0);
		Body.Shapes.BoxElems.Add(Building);
		// A lift in the cell, and one whose middle is in the next.
		FDreamCityWalkway& In = City->Traffic.Walkways.AddDefaulted_GetRef();
		In.Kind = EDreamCityWalkwayKind::Lift;
		In.Points = { FVector(5000, 5000, 0), FVector(5000, 5000, 1200) };
		FDreamCityWalkway& Out = City->Traffic.Walkways.AddDefaulted_GetRef();
		Out.Kind = EDreamCityWalkwayKind::Lift;
		Out.Points = { FVector(13000, 5000, 0), FVector(13000, 5000, 1200) };

		const FDreamCityCellNavigation Marks = MarksOf(*City, Cell, Rect, TArrayView<const FDreamCityLotBody>(&Body, 1), FTransform::Identity);
		const TArray<FDreamCityNavMark>& Roads = Marks.Of(EDreamCityNavMarkKind::Road);
		if (TestEqual(TEXT("the straight road one mark"), Roads.Num(), 1))
		{
			TestTrue(TEXT("reaching a metre over and under it"), FMath::IsNearlyEqual(Roads[0].MinZ, -Reach) && FMath::IsNearlyEqual(Roads[0].MaxZ, Reach));
		}
		const TArray<FDreamCityNavMark>& Crossings = Marks.Of(EDreamCityNavMarkKind::Crossing);
		if (TestEqual(TEXT("the crossing one mark, not one a bar, and the next cell's none"), Crossings.Num(), 1))
		{
			const FBox2D Box(Crossings[0].Points);
			TestTrue(TEXT("whole: sidewalk to sidewalk, 4 m wide"), Box.Min.Equals(FVector2D(1200.0, -100.0), 0.5) && Box.Max.Equals(FVector2D(1600.0, 900.0), 0.5));
			TestTrue(TEXT("a metre over and under its line"), FMath::IsNearlyEqual(Crossings[0].MinZ, 15.0 - Reach) && FMath::IsNearlyEqual(Crossings[0].MaxZ, 15.0 + Reach));
		}

		// Closed: the track, and the lot from 2.5 m to 6 m less a metre, and from 6 m and 2.5 m to 10 m and 3 m -- not the
		// tram's rails in the road.
		int32 Tracks = 0;
		int32 InTheRoad = 0;
		TArray<TPair<double, double>> Spans;
		for (const FDreamCityNavMark& Mark : Marks.Of(EDreamCityNavMarkKind::Closed))
		{
			const FBox2D Box(Mark.Points);
			if (Box.Max.Y <= 801.0)
			{
				++InTheRoad;
			}
			else if (Box.Min.Y >= 999.0 && Box.Max.Y <= 1801.0)
			{
				++Tracks;
			}
			else
			{
				TestTrue(TEXT("what is closed of the lot within it"), Box.Min.X >= 1999.0 && Box.Max.X <= 4001.0 && Box.Min.Y >= 3999.0 && Box.Max.Y <= 6001.0);
				Spans.AddUnique(TPair<double, double>(Mark.MinZ, Mark.MaxZ));
			}
		}
		TestEqual(TEXT("the track closed, one mark"), Tracks, 1);
		TestEqual(TEXT("the tram's rails, no bed under them, closing nothing of the road or the crossing"), InTheRoad, 0);
		Spans.Sort([](const TPair<double, double>& A, const TPair<double, double>& B) { return A.Key < B.Key; });
		if (TestEqual(TEXT("the lot closed twice, round the deck"), Spans.Num(), 2))
		{
			TestTrue(TEXT("from its ground floor up to a metre under the deck"), FMath::IsNearlyEqual(Spans[0].Key, GroundFloor) && FMath::IsNearlyEqual(Spans[0].Value, 600.0 - UnderWay));
			TestTrue(TEXT("from over the deck to over its top"), FMath::IsNearlyEqual(Spans[1].Key, 600.0 + OverWay) && FMath::IsNearlyEqual(Spans[1].Value, 1000.0 + ClosedOverTop));
		}
		if (TestEqual(TEXT("the lift in the cell, not the one in the next"), Marks.Lifts.Num(), 1))
		{
			TestTrue(TEXT("from one end to the other"), Marks.Lifts[0].Left == In.Points[0] && Marks.Lifts[0].Right == In.Points.Last());
		}

		// Each kind a component of its own on a cell, telling the mesh its areas; made again only where they changed.
		DreamCityTests::FPhysicsWorld World;
		AActor* Owner = World.Get().SpawnActor<AActor>();
		TArray<TObjectPtr<UDreamCityCellNavComponent>> Components;
		SetMarks(*Owner, nullptr, Components, Marks);
		TestEqual(TEXT("a component a kind"), Components.Num(), 4);
		TestTrue(TEXT("holding the marks as they are"), HasMarks(Components, Marks));
		const TArray<TObjectPtr<UDreamCityCellNavComponent>> Before = Components;
		SetMarks(*Owner, nullptr, Components, Marks);
		TestTrue(TEXT("the same marks, the same components"), Components == Before);
		for (const TObjectPtr<UDreamCityCellNavComponent>& Component : Components)
		{
			FNavigationRelevantData Data(MakeShared<const FNavigationElement>(static_cast<const INavRelevantInterface&>(*Component.Get())));
			Component->GetNavigationData(Data);
			switch (Component->Kind)
			{
			case EDreamCityNavMarkKind::Road:
				TestTrue(TEXT("the road's mark of the road's area"), Data.Modifiers.GetAreas().Num() == Roads.Num() && Data.Modifiers.GetAreas()[0].GetAreaClass() == AreaOf(EDreamCityNavMarkKind::Road));
				break;
			case EDreamCityNavMarkKind::Crossing:
				TestTrue(TEXT("the crossing's over the road's alone"), Data.Modifiers.GetAreas().Num() == 1 && Data.Modifiers.GetAreas()[0].GetAreaClassToReplace() == AreaOf(EDreamCityNavMarkKind::Road));
				break;
			case EDreamCityNavMarkKind::Closed:
				TestTrue(TEXT("what is closed of the null area"), Data.Modifiers.GetAreas().Num() == Marks.Of(EDreamCityNavMarkKind::Closed).Num() && Data.Modifiers.GetAreas()[0].GetAreaClass() == AreaOf(EDreamCityNavMarkKind::Closed) && AreaOf(EDreamCityNavMarkKind::Closed)->GetFName() == TEXT("NavArea_Null"));
				break;
			case EDreamCityNavMarkKind::Lift:
				TestTrue(TEXT("the lift a link"), Data.Modifiers.GetSimpleLinks().Num() == 1 && Data.Modifiers.GetSimpleLinks()[0].Links.Num() == 1);
				break;
			}
		}
		TestTrue(TEXT("the areas given as the agents' module started"), AreaOf(EDreamCityNavMarkKind::Road) && AreaOf(EDreamCityNavMarkKind::Crossing) && AreaOf(EDreamCityNavMarkKind::Lift));

		// The lift gone: its component taken away, the rest made again.
		FDreamCityCellNavigation Fewer = Marks;
		Fewer.Lifts.Reset();
		TestFalse(TEXT("marks that changed are not as they are"), HasMarks(Components, Fewer));
		SetMarks(*Owner, nullptr, Components, Fewer);
		TestTrue(TEXT("three components, the lift's gone"), Components.Num() == 3 && HasMarks(Components, Fewer));
		return true;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
