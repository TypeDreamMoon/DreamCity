// Copyright DreamMoon. All Rights Reserved.

// A baked city's far view (UDreamCityFarComponent): each building drawn as a box -- of a city baked before its masses were
// kept, round its pieces -- the boxes in a cell hidden once it has been drawn a moment, shown again the moment it is gone,
// whoever else still draws it; told of its own city's baked cells alone; and drawn in the editor only where it is asked to.

#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityFarComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarComponentTests
{
	/** Ticks until the far view has its boxes, five seconds at most: whether it has. */
	/** A step of the world, the far view ticked with it: a bare test world starts none of its components' ticks. */
	void Step(DreamCityTests::FPhysicsWorld& World, UDreamCityFarComponent& Far)
	{
		World.Tick(0.05f);
		Far.TickComponent(0.05f, LEVELTICK_All, nullptr);
	}

	bool Built(DreamCityTests::FPhysicsWorld& World, UDreamCityFarComponent& Far)
	{
		for (int32 Index = 0; Index < 200 && (Far.IsWorking() || Far.NumBoxes() == 0); ++Index)
		{
			Step(World, Far);
			FPlatformProcess::Sleep(0.02f);
		}
		return !Far.IsWorking() && Far.NumBoxes() > 0;
	}

	void Tick(DreamCityTests::FPhysicsWorld& World, UDreamCityFarComponent& Far, const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 0.05)
		{
			Step(World, Far);
		}
	}

	/** A drawer of World's telling a cell of City drawn: a baked cell's actor, that tells nothing of itself. */
	ADreamCityCellActor* DrawCell(UWorld& World, const UDreamCityData& City, const FIntPoint& At)
	{
		ADreamCityCellActor* Cell = World.SpawnActor<ADreamCityCellActor>();
		Cell->Cell = At;
		FDreamCityDrawnCell Drawn;
		Drawn.City = &City;
		Drawn.Owner = Cell;
		Drawn.Cell = At;
		DreamCity::Drawn::TellDrawn(Drawn);
		return Cell;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarComponentTest, "DreamCity.Far.Component.EachBuildingIsABoxHiddenInTheCellsDrawn",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarComponentTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data)
		{
			return false;
		}
		Data->FarMasses.Reset();
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityFarComponent* Far = CityActor->Far;
		if (!TestNotNull(TEXT("the city's far view"), Far) || !TestTrue(TEXT("its buildings round their pieces"), Built(World, *Far)))
		{
			return false;
		}
		TestEqual(TEXT("a box a building"), Far->NumBoxes(), Far->GetMasses().Num());
		TestEqual(TEXT("no roof of a city baked before its masses"), Far->NumRoofs(), 0);
		for (const FDreamCityFarMass& Mass : Far->GetMasses())
		{
			const FDreamCityLot* Lot = Data->Lots.FindByPredicate([&Mass](const FDreamCityLot& Each) { return Each.Id == Mass.Lot; });
			TestTrue(TEXT("each a lot's, standing on its ground"), Lot && FMath::Abs(Mass.Base.Z - Lot->BaseZ) < 300.0f && Mass.Height > 200.0f);
		}

		// A cell drawn: its boxes hidden after a moment, not at once.
		const FIntPoint Cell = Far->GetMasses()[0].Cell;
		ADreamCityCellActor* First = DrawCell(World.Get(), *Data, Cell);
		Tick(World, *Far, 0.2);
		TestFalse(TEXT("not hidden the moment it is drawn"), Far->IsCellHidden(Cell));
		Tick(World, *Far, DreamCity::Far::Warmup);
		TestTrue(TEXT("hidden once it has been drawn a moment"), Far->IsCellHidden(Cell));
		// Drawn by two; gone from one, still hidden; gone from both, shown at once.
		ADreamCityCellActor* Second = DrawCell(World.Get(), *Data, Cell);
		DreamCity::Drawn::TellGone(*First, Cell);
		TestTrue(TEXT("still drawn by another: hidden"), Far->IsCellHidden(Cell));
		DreamCity::Drawn::TellGone(*Second, Cell);
		TestFalse(TEXT("drawn by none: shown at once"), Far->IsCellHidden(Cell));

		// Told of by what is no baked cell of its city: nothing.
		AActor* Other = World.Get().SpawnActor<AActor>();
		FDreamCityDrawnCell Drawn;
		Drawn.City = Data.Get();
		Drawn.Owner = Other;
		Drawn.Cell = Cell;
		DreamCity::Drawn::TellDrawn(Drawn);
		const TStrongObjectPtr<UDreamCityData> Elsewhere(NewObject<UDreamCityData>());
		DrawCell(World.Get(), *Elsewhere, Cell);
		Tick(World, *Far, DreamCity::Far::Warmup + 0.2);
		TestFalse(TEXT("not hidden by what is no baked cell of its city"), Far->IsCellHidden(Cell));

		// Its city gone: nothing drawn.
		CityActor->City = nullptr;
		Tick(World, *Far, 0.1);
		TestEqual(TEXT("no city, no boxes"), Far->NumBoxes(), 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarDrawnBeforeTest, "DreamCity.Far.Component.ACellDrawnBeforeTheFarViewBeganIsHiddenToo",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarDrawnBeforeTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || !TestTrue(TEXT("its masses kept"), !Data->FarMasses.IsEmpty()))
		{
			return false;
		}
		// The cell round the player drawn as the map loads, before the city's actor -- and its far view -- begins.
		DreamCityTests::FPhysicsWorld World;
		const FIntPoint Cell = UDreamCityData::CellOf(FVector(Data->FarMasses[0].Base), DreamCity::Far::BakedCellSize);
		ADreamCityCellActor* Early = DrawCell(World.Get(), *Data, Cell);
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityFarComponent* Far = CityActor->Far;
		if (!TestNotNull(TEXT("the city's far view"), Far) || !TestTrue(TEXT("built"), Built(World, *Far)))
		{
			return false;
		}
		Tick(World, *Far, DreamCity::Far::Warmup + 0.2);
		TestTrue(TEXT("the cell drawn before it began: hidden"), Far->IsCellHidden(Cell));
		DreamCity::Drawn::TellGone(*Early, Cell);
		TestFalse(TEXT("and shown again the moment it is gone"), Far->IsCellHidden(Cell));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarEditorTest, "DreamCity.Far.Component.TheEditorDrawsItOnlyWhereAsked",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarEditorTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data)
		{
			return false;
		}
		Data->FarMasses.Reset();
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
		ADreamCityActor* CityActor = World->SpawnActor<ADreamCityActor>();
		CityActor->bPreview = false;
		CityActor->City = Data.Get();
		UDreamCityFarComponent* Far = CityActor->Far;
		Far->Rebuild();
		TestTrue(TEXT("the editor draws none, unasked"), !Far->IsWorking() && Far->NumBoxes() == 0);
		Far->bDrawInEditor = true;
		Far->Rebuild();
		for (int32 Step = 0; Step < 100 && (Far->IsWorking() || Far->NumBoxes() == 0); ++Step)
		{
			Far->TickComponent(0.05f, LEVELTICK_All, nullptr);
			FPlatformProcess::Sleep(0.05f);
		}
		TestTrue(TEXT("asked, it draws its buildings"), Far->NumBoxes() > 0);
		World->DestroyWorld(false);
		return true;
	}
}

#endif
