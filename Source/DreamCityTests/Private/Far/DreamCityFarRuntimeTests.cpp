// Copyright DreamMoon. All Rights Reserved.

// A city grown at run time and its far view (Far.md, Grown at run time): its buildings hidden in the cells its runtime
// component grows, each in its lot's cell, at that component's size; shown again the moment a cell is dropped; never a cell
// neither grown nor drawn far as it grows, is dropped and is grown again; the cells drawn kept as it is made again for a
// rebake; and the cells of a runtime component on another actor heard as well, of its city alone.

#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityFarComponent.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityBakedTown.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarRuntimeTests
{
	/** Where the town's growing is watched from: between its two cells (1, 1) and (2, 1) of 50 m. */
	const FVector Watched(10000.0, 7500.0, 0.0);

	/** A city actor of a play world growing its city at run time, its far view with it. */
	struct FRuntimeCity
	{
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = nullptr;
		UDreamCityRuntimeComponent* Runtime = nullptr;
		UDreamCityFarComponent* Far = nullptr;

		FRuntimeCity(UDreamCityData& City, const double CellSize)
		{
			CityActor = World.Get().SpawnActor<ADreamCityActor>();
			CityActor->City = &City;
			Far = CityActor->Far;
			AActor* Holder = CityActor;
			Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
			Runtime->City = &City;
			Runtime->CellSize = CellSize;
			Runtime->LoadingRange = 1.0;
			Runtime->LotsPerFrame = 4;
			Runtime->SetupAttachment(Holder->GetRootComponent());
			Runtime->RegisterComponent();
			Holder->AddInstanceComponent(Runtime);
			Runtime->SetSources({ Watched });
		}

		/** A frame: the world, what grows the city and its far view, each ticked -- a bare test world starts none of their
		 *  ticks. */
		void Step()
		{
			World.Tick(0.05f);
			Runtime->Update();
			if (Far)
			{
				Far->TickComponent(0.05f, LEVELTICK_All, nullptr);
			}
		}

		/** Frames until everything in range is grown and the far view built, its cells warmed: false if they never are. */
		bool Settle(FAutomationTestBase& Test)
		{
			Step();
			Runtime->WaitForAssets();
			for (int32 Frame = 0; Frame < 2000 && (!Runtime->IsSettled() || (Far && (Far->IsWorking() || Far->NumBoxes() == 0))); ++Frame)
			{
				Step();
				FPlatformProcess::Sleep(0.001f);
			}
			for (double Done = 0.0; Done < DreamCity::Far::Warmup + 0.2; Done += 0.05)
			{
				Step();
			}
			return Test.TestTrue(TEXT("the near cells grown, the far view built"), Runtime->IsSettled() && (!Far || Far->NumBoxes() > 0));
		}

		bool IsGrown(const FIntPoint& Cell) const
		{
			const FDreamCityRuntimeCell* Grown = Runtime->GetCells().Find(Cell);
			return Grown && Grown->IsGrown();
		}
	};

	/** The cell each of the town's lots grows in at CellSize. */
	TMap<FDreamCityId, FIntPoint> LotCells(const UDreamCityData& City, const double CellSize)
	{
		TMap<FDreamCityId, FIntPoint> Out;
		for (const FDreamCityLot& Lot : City.Lots)
		{
			Out.Add(Lot.Id, UDreamCityRuntimeComponent::CellOfLot(Lot, CellSize));
		}
		return Out;
	}

	/** Each of its buildings hidden where its lot is grown and nowhere else, each in its lot's cell: how many are wrong, and
	 *  how many are hidden. */
	int32 Wrong(const FRuntimeCity& Growing, const UDreamCityData& City, int32& Hidden)
	{
		const TMap<FDreamCityId, FIntPoint> Cells = LotCells(City, Growing.Runtime->CellSize);
		int32 Count = 0;
		Hidden = 0;
		for (const FDreamCityFarMass& Mass : Growing.Far->GetMasses())
		{
			const FIntPoint* Cell = Cells.Find(Mass.Lot);
			if (!Cell || Mass.Cell != *Cell || Mass.SpanX != 0 || Mass.SpanY != 0)
			{
				++Count;
				continue;
			}
			const bool bHidden = Growing.Far->IsCellHidden(*Cell);
			Hidden += bHidden ? 1 : 0;
			Count += bHidden == Growing.IsGrown(*Cell) ? 0 : 1;
		}
		return Count;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRuntimeHiddenTest, "DreamCity.Far.Runtime.TheCellsItGrowsHideTheirBuildingsEachInItsLotsCell",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarRuntimeHiddenTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FBakedTown Town;
		if (!Town.Make(*this))
		{
			return false;
		}
		FRuntimeCity Growing(*Town.Data, 5000.0);
		if (!TestNotNull(TEXT("the city's far view"), Growing.Far) || !Growing.Settle(*this))
		{
			return false;
		}
		TestEqual(TEXT("cut as its grower cuts the city"), Growing.Far->GetCellSize(), 5000.0);
		int32 Hidden = 0;
		TestEqual(TEXT("each building in its lot's cell, hidden where it is grown and nowhere else"), Wrong(Growing, *Town.Data, Hidden), 0);
		TestTrue(FString::Printf(TEXT("some hidden (%d), some not (%d)"), Hidden, Growing.Far->NumBoxes() - Hidden), Hidden > 0 && Hidden < Growing.Far->NumBoxes());
		TestTrue(TEXT("its build timed"), Growing.Far->GetBuildMs() > 0.0);

		// Dropped: its buildings shown at once, its far view not ticked.
		Growing.Runtime->SetSources({ FVector(1.0e7, 1.0e7, 0.0) });
		Growing.Runtime->Update();
		TestEqual(TEXT("dropped: none hidden at once"), Growing.Far->NumHiddenCells(), 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRuntimeCellSizeTest, "DreamCity.Far.Runtime.AnotherCellSizeCutsItsFarViewAgain",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarRuntimeCellSizeTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FBakedTown Town;
		if (!Town.Make(*this))
		{
			return false;
		}
		FRuntimeCity Growing(*Town.Data, 4000.0);
		if (!Growing.Settle(*this))
		{
			return false;
		}
		int32 Hidden = 0;
		TestTrue(TEXT("40 m cells: in its lots' cells, hidden where grown"), Growing.Far->GetCellSize() == 4000.0 && Wrong(Growing, *Town.Data, Hidden) == 0 && Hidden > 0);
		const int32 Builds = Growing.Far->GetBuilds();
		Growing.Runtime->CellSize = 6400.0;
		if (!Growing.Settle(*this))
		{
			return false;
		}
		TestTrue(TEXT("cut again once"), Growing.Far->GetBuilds() == Builds + 1 && Growing.Far->GetCellSize() == 6400.0);
		TestTrue(TEXT("64 m cells: in its lots' cells, hidden where grown"), Wrong(Growing, *Town.Data, Hidden) == 0 && Hidden > 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRuntimeSeamlessTest, "DreamCity.Far.Runtime.NoCellIsEverNeitherGrownNorDrawnFar",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarRuntimeSeamlessTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FBakedTown Town;
		if (!Town.Make(*this))
		{
			return false;
		}
		FRuntimeCity Growing(*Town.Data, 5000.0);
		const TMap<FDreamCityId, FIntPoint> Cells = LotCells(*Town.Data, 5000.0);
		int32 Frames = 0;
		int32 Holes = 0;
		// A building hidden far whose lot is not grown near: a hole.
		const auto Frame = [&]()
		{
			Growing.Step();
			++Frames;
			for (const FDreamCityFarMass& Mass : Growing.Far->GetMasses())
			{
				const FIntPoint* Cell = Cells.Find(Mass.Lot);
				Holes += Cell && Growing.Far->IsCellHidden(*Cell) && !Growing.IsGrown(*Cell) ? 1 : 0;
			}
		};
		const auto Run = [&Frame](const int32 Count)
		{
			for (int32 Each = 0; Each < Count; ++Each)
			{
				Frame();
				FPlatformProcess::Sleep(0.001f);
			}
		};
		Frame();
		Growing.Runtime->WaitForAssets();
		// Growing; walked along to other cells and back; its city baked again as it grows.
		Run(120);
		Growing.Runtime->SetSources({ FVector(17500.0, 7500.0, 0.0) });
		Run(60);
		Growing.Runtime->SetSources({ Watched });
		Run(60);
		++Town.Data->Revision;
		Frame();
		// Its meshes loaded again (a bare test world runs no loading of its own), grown again, then warmed.
		Growing.Runtime->WaitForAssets();
		Run(5);
		const auto GrownCells = [&Growing]()
		{
			int32 Count = 0;
			for (const TPair<FIntPoint, FDreamCityRuntimeCell>& Each : Growing.Runtime->GetCells())
			{
				Count += Each.Value.IsGrown() ? 1 : 0;
			}
			return Count;
		};
		for (int32 Each = 0; Each < 3000 && (!Growing.Runtime->IsSettled() || GrownCells() == 0); ++Each)
		{
			Frame();
			FPlatformProcess::Sleep(0.001f);
		}
		Run(FMath::CeilToInt32((DreamCity::Far::Warmup + 0.2) / 0.05));
		TestTrue(FString::Printf(TEXT("grown again (%d cells) and hidden (%d, of %d told drawn)"), GrownCells(), Growing.Far->NumHiddenCells(), Growing.Far->NumDrawnCells()),
			GrownCells() > 0 && Growing.Far->NumHiddenCells() > 0);
		TestEqual(FString::Printf(TEXT("no hole in %d frames"), Frames), Holes, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRuntimeKeptTest, "DreamCity.Far.Runtime.MadeAgainForARebakeItKeepsTheCellsDrawn",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarRuntimeKeptTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FBakedTown Town;
		if (!Town.Make(*this))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Town.Data.Get();
		UDreamCityFarComponent* Far = CityActor->Far;
		const auto Step = [&World, Far](const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.05)
			{
				World.Tick(0.05f);
				Far->TickComponent(0.05f, LEVELTICK_All, nullptr);
			}
		};
		Step(0.1);
		if (!TestTrue(TEXT("built"), Far->NumBoxes() > 0))
		{
			return false;
		}
		// A baked cell drawn, which tells of itself once: hidden.
		const FIntPoint Cell = Far->GetMasses()[0].Cell;
		ADreamCityCellActor* Drawer = World.Get().SpawnActor<ADreamCityCellActor>();
		FDreamCityDrawnCell Drawn;
		Drawn.City = Town.Data.Get();
		Drawn.Owner = Drawer;
		Drawn.Cell = Cell;
		DreamCity::Drawn::TellDrawn(Drawn);
		Step(DreamCity::Far::Warmup + 0.2);
		TestTrue(TEXT("hidden"), Far->IsCellHidden(Cell));
		// Its city baked again at the same cells' size: made again, the cell still drawn and hidden.
		const int32 Builds = Far->GetBuilds();
		++Town.Data->Revision;
		Step(0.1);
		TestTrue(TEXT("made again, still hidden"), Far->GetBuilds() == Builds + 1 && Far->IsCellHidden(Cell));
		// Another city: none of it kept.
		DreamCityTests::FBakedTown Other;
		if (!Other.Make(*this))
		{
			return false;
		}
		CityActor->City = Other.Data.Get();
		Step(0.1);
		TestFalse(TEXT("another city: not hidden"), Far->IsCellHidden(Cell));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRuntimeElsewhereTest, "DreamCity.Far.Runtime.ACityActorHearsItsCityGrownByAnotherActorAlone",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarRuntimeElsewhereTest::RunTest(const FString& Parameters)
	{
		DreamCityTests::FBakedTown Town;
		if (!Town.Make(*this))
		{
			return false;
		}
		// Grown by another actor, at the bake's cell size the city actor's far view then cuts it in: heard; of another city, not.
		const auto Heard = [this, &Town](UDreamCityData& Grown)
		{
			FRuntimeCity Growing(*Town.Data, DreamCity::Far::BakedCellSize);
			// The grower moved off the city actor: another actor grows Grown.
			Growing.Runtime->DestroyComponent();
			AActor* Holder = Growing.World.Get().SpawnActor<AActor>();
			USceneComponent* Root = NewObject<USceneComponent>(Holder);
			Holder->SetRootComponent(Root);
			Root->RegisterComponent();
			Growing.Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
			Growing.Runtime->City = &Grown;
			Growing.Runtime->CellSize = DreamCity::Far::BakedCellSize;
			Growing.Runtime->LoadingRange = 1.0;
			Growing.Runtime->SetupAttachment(Root);
			Growing.Runtime->RegisterComponent();
			Growing.Runtime->SetSources({ Watched });
			Growing.Settle(*this);
			return Growing.Far->NumDrawnCells();
		};
		TestTrue(TEXT("its city grown by another actor: its cells heard"), Heard(*Town.Data) > 0);
		DreamCityTests::FBakedTown Other;
		if (!Other.Make(*this))
		{
			return false;
		}
		TestEqual(TEXT("another city grown: none heard"), Heard(*Other.Data), 0);
		return true;
	}
}

#endif
