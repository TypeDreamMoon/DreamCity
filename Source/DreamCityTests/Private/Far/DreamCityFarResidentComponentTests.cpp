// Copyright DreamMoon. All Rights Reserved.

// A baked city's far view drawing what is seen from all over it as it is (UDreamCityFarComponent, DreamCityFarResident.h): a
// tall building's lot by its own pieces and no box, a raised line's deck by its own surface; each hidden once its cell has been
// drawn a moment and shown again the moment it is gone, and not drawn while its buildings are not.

#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarResident.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarResidentComponentTests
{
	void Step(DreamCityTests::FPhysicsWorld& World, UDreamCityFarComponent& Far)
	{
		World.Tick(0.05f);
		Far.TickComponent(0.05f, LEVELTICK_All, nullptr);
	}

	void Tick(DreamCityTests::FPhysicsWorld& World, UDreamCityFarComponent& Far, const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 0.05)
		{
			Step(World, Far);
		}
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarResidentComponentTest, "DreamCity.Far.Resident.TheFarViewDrawsItsLandmarksAndRaisedLinesAsTheyAreHiddenInTheCellsDrawn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFarResidentComponentTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityFarResidentComponentTests;
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data || !TestTrue(TEXT("the town has buildings"), Data->FarMasses.Num() > 1))
	{
		return false;
	}
	// Its first building made a tower; a raised line's deck, 12 m up, across its second.
	FDreamCityFarMass& Tower = Data->FarMasses[0];
	Tower.Height = static_cast<float>(DreamCity::Far::LandmarkHeight + 1000.0);
	const FDreamCityId Landmark = Tower.Lot;
	int32 TowerPieces = 0;
	for (const FDreamCityInstanceGroup& Group : Data->Instances)
	{
		for (int32 Index = 0; Index < Group.Lots.Num(); ++Index)
		{
			TowerPieces += Group.Lots[Index] == Landmark && !Group.bDecal ? 1 : 0;
		}
	}
	const FVector2D Over(Data->FarMasses[1].Base.X, Data->FarMasses[1].Base.Y);
	FDreamCityRail& Line = Data->Transit.Lines.AddDefaulted_GetRef();
	Line.Layer = 1;
	Line.Points = { FVector(Over.X - 2000.0, Over.Y, 1200.0), FVector(Over.X + 2000.0, Over.Y, 1200.0) };
	FDreamCitySurfaceMesh& Deck = Data->Surfaces.AddDefaulted_GetRef();
	Deck.Kind = EDreamCitySurfaceKind::Viaduct;
	Deck.AddPolygon({ FVector(Over.X - 2000.0, Over.Y - 400.0, 1200.0), FVector(Over.X + 2000.0, Over.Y - 400.0, 1200.0), FVector(Over.X + 2000.0, Over.Y + 400.0, 1200.0),
		FVector(Over.X - 2000.0, Over.Y + 400.0, 1200.0) }, FVector::UpVector);

	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	UDreamCityFarComponent* Far = CityActor->Far;
	if (!TestNotNull(TEXT("the city's far view"), Far))
	{
		return false;
	}
	for (int32 Index = 0; Index < 200 && (Far->NumBoxes() == 0 || Far->NumRaisedCells() == 0); ++Index)
	{
		Step(World, *Far);
		FPlatformProcess::Sleep(0.02f);
	}
	if (!TestTrue(TEXT("it draws its raised line"), Far->NumRaisedCells() > 0))
	{
		return false;
	}
	TestTrue(TEXT("the tower is a landmark"), Far->GetLandmarks().Contains(Landmark));
	TestFalse(TEXT("with no box"), Far->GetMasses().ContainsByPredicate([&Landmark](const FDreamCityFarMass& Mass) { return Mass.Lot == Landmark; }));
	TestEqual(TEXT("every other building a box"), Far->NumBoxes(), Data->FarMasses.FilterByPredicate([&Landmark](const FDreamCityFarMass& Mass) { return Mass.Lot != Landmark; }).Num());
	TestTrue(FString::Printf(TEXT("drawn by its own pieces (%d of %d)"), Far->NumLandmarkPieces(), TowerPieces), TowerPieces > 0 && Far->NumLandmarkPieces() > 0 && Far->NumLandmarkPieces() <= TowerPieces);
	int32 Expected = 0;
	int32 Faces = 0;
	for (const DreamCity::Far::FResidentSurfaces& Each : DreamCity::Far::ResidentOf(*Data, Far->GetCellSize()).Raised)
	{
		for (const FDreamCitySurfaceMesh& Surface : Each.Surfaces)
		{
			Expected += Surface.Indices.Num() / 3;
			Faces += Surface.Kind == EDreamCitySurfaceKind::Building ? Surface.Indices.Num() / 3 : 0;
		}
	}
	TestEqual(TEXT("the deck and the tower's own faces drawn as they are"), Far->NumRaisedTriangles(), Expected);
	TestTrue(FString::Printf(TEXT("the deck's two triangles among them, and the tower's faces (%d)"), Faces), Expected - Faces == 2 && Faces > 0);
	TestTrue(TEXT("and counted with the buildings"), Far->CostOf(DreamCity::Far::EFarLayer::Buildings).Instances >= Far->NumBoxes() + Far->NumLandmarkPieces() + Far->NumRaisedCells());

	// The deck's cell drawn: hidden after a moment; gone, shown at once.
	const FIntPoint Cell = UDreamCityData::CellOf(FVector(Over, 1200.0), Far->GetCellSize());
	TestTrue(TEXT("shown while its cell is not drawn"), Far->IsResidentShown(Cell));
	ADreamCityCellActor* Drawer = World.Get().SpawnActor<ADreamCityCellActor>();
	Drawer->Cell = Cell;
	FDreamCityDrawnCell Drawn;
	Drawn.City = Data.Get();
	Drawn.Owner = Drawer;
	Drawn.Cell = Cell;
	DreamCity::Drawn::TellDrawn(Drawn);
	Tick(World, *Far, DreamCity::Far::Warmup + 0.2);
	TestFalse(TEXT("hidden once its cell has been drawn a moment"), Far->IsResidentShown(Cell));
	DreamCity::Drawn::TellGone(*Drawer, Cell);
	TestTrue(TEXT("shown the moment it is gone"), Far->IsResidentShown(Cell));

	// Its buildings not drawn: nor it.
	IConsoleVariable* Buildings = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Far.Buildings"));
	if (TestNotNull(TEXT("the switch of its buildings"), Buildings))
	{
		Buildings->Set(0, ECVF_SetByCode);
		Tick(World, *Far, 0.1);
		TestFalse(TEXT("not drawn while its buildings are not"), Far->IsResidentShown(Cell));
		Buildings->Set(1, ECVF_SetByCode);
		Tick(World, *Far, 0.1);
		TestTrue(TEXT("drawn again with them"), Far->IsResidentShown(Cell));
	}

	// Without it: the tower a box again.
	IConsoleVariable* Switch = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Far.Landmarks"));
	if (TestNotNull(TEXT("its own switch"), Switch))
	{
		Switch->Set(0, ECVF_SetByCode);
		Far->Rebuild();
		Tick(World, *Far, 0.3);
		TestEqual(TEXT("off, every building a box"), Far->NumBoxes(), Data->FarMasses.Num());
		TestEqual(TEXT("and nothing drawn as it is"), Far->NumResidentGroups(), 0);
		Switch->Set(1, ECVF_SetByCode);
	}
	return true;
}

#endif
