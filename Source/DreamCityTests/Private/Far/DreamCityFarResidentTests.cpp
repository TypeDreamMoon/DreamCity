// Copyright DreamMoon. All Rights Reserved.

// What a city's far view draws as it is (DreamCityFarResident.h): its landmarks' lots -- tall, named by an anchor, its stations'
// halls -- their pieces by the cell they stand in, and their own faces, a grammar's poly(...), by the cell they lie in; its
// raised lines' decks, piers, beds, rails and platforms by the cell their triangles lie in, and nothing of the streets under
// them; the far ground under a raised line its land, not its deck.

#include "DreamCityAnchors.h"
#include "DreamCityData.h"
#include "DreamCityFar.h"
#include "DreamCityFarResident.h"
#include "DreamCityTransit.h"
#include "DreamCityViaducts.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarResidentTests
{
	FDreamCityId Lot(const uint64 Value)
	{
		return FDreamCityId(EDreamCityIdKind::Lot, Value);
	}

	/** A quad of a surface, flat at Z, from Min to Max. */
	void AddQuad(FDreamCitySurfaceMesh& Surface, const FVector2D& Min, const FVector2D& Max, const double Z)
	{
		Surface.AddPolygon({ FVector(Min.X, Min.Y, Z), FVector(Max.X, Min.Y, Z), FVector(Max.X, Max.Y, Z), FVector(Min.X, Max.Y, Z) }, FVector::UpVector);
	}

	/** A city with a line raised 12 m along y = 0 from x = 0 to 400 m: its deck, a pier under it, a platform on it and a street
	 *  crossing under it; a road deck 100 m off it; a 50 m tower, a 20 m block, a lot an anchor names a landmark and a
	 *  station's hall, each with two pieces, one of them 200 m east of the other. */
	UDreamCityData* Make()
	{
		UDreamCityData* City = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		FDreamCityRail& Line = City->Transit.Lines.AddDefaulted_GetRef();
		Line.Layer = 1;
		Line.Points = { FVector(0.0, 0.0, 1200.0), FVector(20000.0, 0.0, 1200.0), FVector(40000.0, 0.0, 1200.0) };
		FDreamCitySurfaceMesh& Viaduct = City->Surfaces.AddDefaulted_GetRef();
		Viaduct.Kind = EDreamCitySurfaceKind::Viaduct;
		AddQuad(Viaduct, FVector2D(0.0, -450.0), FVector2D(40000.0, 450.0), 1200.0);
		// A pier's face, upright under the deck.
		Viaduct.AddPolygon({ FVector(10000.0, -100.0, 0.0), FVector(10000.0, 100.0, 0.0), FVector(10000.0, 100.0, 1080.0), FVector(10000.0, -100.0, 1080.0) }, FVector::ForwardVector);
		// A road's deck 100 m to the north.
		AddQuad(Viaduct, FVector2D(0.0, 10000.0), FVector2D(40000.0, 10900.0), 800.0);
		FDreamCitySurfaceMesh& Pavement = City->Surfaces.AddDefaulted_GetRef();
		Pavement.Kind = EDreamCitySurfaceKind::Sidewalk;
		// A platform on the deck, and a street's pavement crossing under it.
		AddQuad(Pavement, FVector2D(15000.0, 450.0), FVector2D(24000.0, 800.0), 1310.0);
		AddQuad(Pavement, FVector2D(30000.0, -2000.0), FVector2D(30300.0, 2000.0), 0.0);
		FDreamCitySurfaceMesh& Ground = City->Surfaces.AddDefaulted_GetRef();
		Ground.Kind = EDreamCitySurfaceKind::Ground;
		AddQuad(Ground, FVector2D(-2000.0, -2000.0), FVector2D(42000.0, 2000.0), 0.0);
		FDreamCitySurfaceMesh& Faces = City->Surfaces.AddDefaulted_GetRef();
		Faces.Kind = EDreamCitySurfaceKind::Building;
		// A grammar's poly(...): a face of the lots standing at the origin, 30 m up, and one of a building's 200 m off.
		AddQuad(Faces, FVector2D(100.0, 100.0), FVector2D(300.0, 300.0), 3000.0);
		AddQuad(Faces, FVector2D(5000.0, 20000.0), FVector2D(5400.0, 20400.0), 500.0);

		const auto Mass = [City](const uint64 Of, const double Height)
		{
			FDreamCityFarMass& Each = City->FarMasses.AddDefaulted_GetRef();
			Each.Lot = Lot(Of);
			Each.Half = FVector2f(500.0f, 500.0f);
			Each.Height = static_cast<float>(Height);
		};
		Mass(1, 5000.0);
		Mass(2, 2000.0);
		Mass(3, 1500.0);
		Mass(4, 1000.0);
		FDreamCityAnchor& Anchor = City->Anchors.AddDefaulted_GetRef();
		Anchor.Id = TEXT("CLOCK");
		Anchor.Kind = EDreamCityAnchorKind::Landmark;
		Anchor.Lot = Lot(3);
		FDreamCityStation& Station = City->Transit.Stations.AddDefaulted_GetRef();
		Station.HallLots = { Lot(4) };
		FDreamCityInstanceGroup& Group = City->Instances.AddDefaulted_GetRef();
		Group.Mesh = TEXT("/Engine/BasicShapes/Cube");
		for (uint64 Of = 1; Of <= 4; ++Of)
		{
			for (const double X : { 100.0, 20100.0 })
			{
				Group.Transforms.Add(FTransform(FVector(X, -30000.0 - Of * 1000.0, 0.0)));
				Group.Lots.Add(Lot(Of));
			}
		}
		return City;
	}

	int32 Triangles(TConstArrayView<FDreamCitySurfaceMesh> Surfaces, const EDreamCitySurfaceKind Kind)
	{
		int32 Count = 0;
		for (const FDreamCitySurfaceMesh& Surface : Surfaces)
		{
			Count += Surface.Kind == Kind ? Surface.Indices.Num() / 3 : 0;
		}
		return Count;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarResidentLandmarksAndRaisedLinesTest, "DreamCity.Far.Resident.ItsLandmarksPiecesAndItsRaisedLinesSurfacesByTheCellTheyLieIn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityFarResidentLandmarksAndRaisedLinesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityFarResidentTests;
	const TStrongObjectPtr<UDreamCityData> City(Make());
	TestTrue(TEXT("its landmarks: the tall one, the one an anchor names, the station's hall"), DreamCity::Far::LandmarkLotsOf(*City) == TArray<FDreamCityId>({ Lot(1), Lot(3), Lot(4) }));

	const DreamCity::Far::FRaisedLines Raised(City->Transit.Lines);
	TestTrue(TEXT("a deck on the line is of it"), Raised.Holds(EDreamCitySurfaceKind::Viaduct, FVector(5000.0, 0.0, 1200.0)));
	TestTrue(TEXT("and a pier under it"), Raised.Holds(EDreamCitySurfaceKind::Viaduct, FVector(10000.0, 0.0, 500.0)));
	TestTrue(TEXT("and a platform on it"), Raised.Holds(EDreamCitySurfaceKind::Sidewalk, FVector(18000.0, 600.0, 1310.0)));
	TestFalse(TEXT("not a pavement under it"), Raised.Holds(EDreamCitySurfaceKind::Sidewalk, FVector(30100.0, 0.0, 0.0)));
	TestFalse(TEXT("nor a deck 100 m off"), Raised.Holds(EDreamCitySurfaceKind::Viaduct, FVector(5000.0, 10400.0, 800.0)));
	TestFalse(TEXT("nor ground under it"), Raised.Holds(EDreamCitySurfaceKind::Ground, FVector(5000.0, 0.0, 0.0)));
	TestFalse(TEXT("nor anything past its end"), Raised.Holds(EDreamCitySurfaceKind::Viaduct, FVector(45000.0, 0.0, 1200.0)));

	const double CellSize = 12800.0;
	const DreamCity::Far::FResident Resident = DreamCity::Far::ResidentOf(*City, CellSize);
	TestTrue(TEXT("its landmarks are those"), Resident.Lots == TArray<FDreamCityId>({ Lot(1), Lot(3), Lot(4) }));
	TestEqual(TEXT("their pieces in two cells"), Resident.Pieces.Num(), 2);
	int32 Pieces = 0;
	bool bInCell = true;
	for (const DreamCity::Far::FResidentPieces& Each : Resident.Pieces)
	{
		Pieces += Each.Indices.Num();
		for (const int32 Index : Each.Indices)
		{
			bInCell &= UDreamCityData::CellOf(City->Instances[Each.Group].Transforms[Index].GetLocation(), CellSize) == Each.Cell;
			bInCell &= City->Instances[Each.Group].Lots[Index] != Lot(2);
		}
	}
	TestEqual(TEXT("two pieces each of three lots"), Pieces, 6);
	TestTrue(TEXT("each in the cell it stands in, none the lower block's"), bInCell);

	TSet<FIntPoint> Through;
	for (const FDreamCitySurfaceMesh& Surface : City->Surfaces)
	{
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			const FVector Middle = FVector(Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0;
			if (Raised.Holds(Surface.Kind, Middle))
			{
				Through.Add(UDreamCityData::CellOf(Middle, CellSize));
			}
		}
	}
	TestEqual(TEXT("its raised line in the cells it runs through"), Resident.Raised.Num(), Through.Num());
	TestTrue(TEXT("more than one"), Through.Num() > 1);
	int32 Decks = 0;
	int32 Platforms = 0;
	int32 Faces = 0;
	bool bWhereTheyLie = true;
	for (const DreamCity::Far::FResidentSurfaces& Each : Resident.Raised)
	{
		Decks += Triangles(Each.Surfaces, EDreamCitySurfaceKind::Viaduct);
		Platforms += Triangles(Each.Surfaces, EDreamCitySurfaceKind::Sidewalk);
		Faces += Triangles(Each.Surfaces, EDreamCitySurfaceKind::Building);
		TestEqual(TEXT("no ground"), Triangles(Each.Surfaces, EDreamCitySurfaceKind::Ground), 0);
		for (const FDreamCitySurfaceMesh& Surface : Each.Surfaces)
		{
			for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
			{
				const FVector Middle = FVector(Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0;
				bWhereTheyLie &= UDreamCityData::CellOf(Middle, CellSize) == Each.Cell && FMath::Abs(Middle.Y) < 1000.0;
			}
		}
	}
	TestEqual(TEXT("its deck and its pier, not the road's deck"), Decks, 4);
	TestEqual(TEXT("its platform, not the pavement under it"), Platforms, 2);
	TestEqual(TEXT("a landmark's own face, not another building's"), Faces, 2);
	TestTrue(TEXT("each triangle in its cell, on the line"), bWhereTheyLie);

	// The far ground: under the line, its land; the deck only where nothing raised is left out.
	const FBox2D Bounds(FVector2D(-2000.0, -2000.0), FVector2D(42000.0, 2000.0));
	const FDreamCityFarGround With = DreamCity::Far::GroundOf(City->Surfaces, Bounds, 800.0);
	const FDreamCityFarGround Without = DreamCity::Far::GroundOf(City->Surfaces, Bounds, 800.0, City->Transit.Lines);
	// The corner at (52, 4) m and the square round (56, 0) m, both under the deck.
	const int32 X = 9;
	const int32 Y = 3;
	TestEqual(TEXT("its deck is the far ground's top, raised lines kept in"), With.HeightAt(X, Y), 1200.0f);
	TestEqual(TEXT("its land, left out"), Without.HeightAt(X, Y), 0.0f);
	TestEqual(TEXT("a road from afar, raised lines kept in"), static_cast<int32>(With.KindAt(X, Y - 1)), static_cast<int32>(EDreamCityFarGroundKind::Road));
	TestEqual(TEXT("bare earth, left out"), static_cast<int32>(Without.KindAt(X, Y - 1)), static_cast<int32>(EDreamCityFarGroundKind::Earth));
	return true;
}

#endif
