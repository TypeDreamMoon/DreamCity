// Copyright DreamMoon. All Rights Reserved.

// A world's zones (Navigation.md, Regions): the world's region state as it begins, every region open until a game says which
// are; then those alone, and a block of no region always; told once to whatever keeps shut by them, the version moved on
// first, and not told again for the same.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityNavigation.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityRegionState.h"
#include "DreamCityRegions.h"
#include "DreamCityZonesSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityZonesTests
{
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZonesTest, "DreamCity.Navigation.Regions.AWorldsZonesOpenWhatAGameSaysAndTellWhatKeepsShutByThem",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityZonesTest::RunTest(const FString& Parameters)
	{
		{
			DreamCityTests::FPhysicsWorld World;
			const UWorld& Of = World.Get();
			UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(&Of);
			if (!TestNotNull(TEXT("the world's zones"), Zones))
			{
				return false;
			}
			TestTrue(TEXT("the world's region state"), DreamCity::Regions::StateOf(Of) == Zones);
			TestTrue(TEXT("every region open until a game says"), Zones->AreAllOpen() && DreamCity::Regions::IsOpen(Of, TEXT("R2")));

			int32 Told = 0;
			uint32 SeenVersion = 0;
			const FDelegateHandle Hearing = DreamCity::Regions::OnChanged().AddLambda([&](const UWorld& Changed)
			{
				if (&Changed == &Of)
				{
					++Told;
					SeenVersion = DreamCity::Regions::StateOf(Of) ? DreamCity::Regions::StateOf(Of)->GetRegionsVersion() : 0;
				}
			});
			const uint32 Before = Zones->GetRegionsVersion();
			Zones->SetOpenZones({ TEXT("R1"), TEXT("Hub") });
			TestEqual(TEXT("told once"), Told, 1);
			TestTrue(TEXT("the version moved on before it was told"), SeenVersion == Before + 1);
			TestTrue(TEXT("those said open"), DreamCity::Regions::IsOpen(Of, TEXT("R1")) && DreamCity::Regions::IsOpen(Of, TEXT("Hub")));
			TestFalse(TEXT("another shut"), DreamCity::Regions::IsOpen(Of, TEXT("R2")));
			TestTrue(TEXT("a block of no region open"), DreamCity::Regions::IsOpen(Of, NAME_None));
			TestEqual(TEXT("open, sorted"), Zones->GetOpenZones(), TArray<FName>{ TEXT("Hub"), TEXT("R1") });
			Zones->SetOpenZones({ TEXT("Hub"), TEXT("R1") });
			TestEqual(TEXT("the same again: not told"), Told, 1);
			Zones->OpenAllZones();
			TestTrue(TEXT("all open again, told"), Told == 2 && DreamCity::Regions::IsOpen(Of, TEXT("R2")));
			DreamCity::Regions::OnChanged().Remove(Hearing);
		}
		return true;
	}

	/** How many of the world's drawn cells' marks are of Area. */
	int32 MarksOf(const UWorld& World, const UClass* Area)
	{
		int32 Count = 0;
		for (const UDreamCityRuntimeNavComponent* Component : TObjectRange<UDreamCityRuntimeNavComponent>())
		{
			if (Component->GetWorld() == &World && Component->IsRegistered())
			{
				Count += Component->Marks.FilterByPredicate([Area](const FDreamCityRuntimeNavMark& Mark) { return Mark.Area.Get() == Area; }).Num();
			}
		}
		return Count;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZonesBlockadesTest, "DreamCity.Navigation.Regions.ABlockadeIsClosedUnlessBothItsRegionsAreOpenAndMarkedSo",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityZonesBlockadesTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || !TestTrue(TEXT("blocks and lots"), Data->Blocks.Num() > 1 && !Data->Lots.IsEmpty()))
		{
			return false;
		}
		// Two regions split at the town's middle, and a blockade between them where its first lot stands, as a .dct would give them.
		double MiddleX = 0.0;
		for (const FDreamCityBlock& Block : Data->Blocks)
		{
			MiddleX += Block.Centroid.X / Data->Blocks.Num();
		}
		FDreamCityRegion West;
		West.Id = TEXT("West");
		FDreamCityRegion East;
		East.Id = TEXT("East");
		for (FDreamCityBlock& Block : Data->Blocks)
		{
			FDreamCityRegion& Of = Block.Centroid.X < MiddleX ? West : East;
			Block.Region = Of.Id;
			Of.Blocks.Add(Block.Id);
			Of.Outline.Append(Block.Shape);
		}
		Data->Regions = { East, West };
		FVector2D LotMiddle = FVector2D::ZeroVector;
		for (const FVector2D& Point : Data->Lots[0].Polygon)
		{
			LotMiddle += Point / Data->Lots[0].Polygon.Num();
		}
		FDreamCityBlockade Blockade;
		Blockade.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot, Data->Lots[0].Id).Text(TEXT("test-blockade")).Build();
		Blockade.Inside = TEXT("West");
		Blockade.Outside = TEXT("East");
		Blockade.Location = FVector(LotMiddle, Data->Lots[0].BaseZ);
		Blockade.Across = FVector2D(1.0, 0.0);
		Blockade.Width = 800.0f;
		Blockade.MinZ = Data->Lots[0].BaseZ - 50.0f;
		Blockade.MaxZ = Data->Lots[0].BaseZ + 250.0f;
		Data->Blockades = { Blockade };

		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Redraw();
		UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(&World.Get());
		if (!TestNotNull(TEXT("the world's zones"), Zones))
		{
			return false;
		}
		const UClass* Area = UDreamCityNavAreaBlockade::StaticClass();
		const UWorld& Of = World.Get();
		TestFalse(TEXT("every region open: not closed"), DreamCity::Regions::IsBlockadeClosed(Of, Blockade.Id));
		const double AllFarthest = Zones->FarthestOpenFrom(FVector::ZeroVector);
		TestTrue(TEXT("all open: the whole town's outline"), AllFarthest > 0.0 && Zones->GetOpenOutline().Num() == West.Outline.Num() + East.Outline.Num());

		// West alone open: closed, its way shut on the navigation; the outline the west's alone.
		Zones->SetOpenZones({ TEXT("West") });
		TestTrue(TEXT("one side shut: closed"), DreamCity::Regions::IsBlockadeClosed(Of, Blockade.Id));
		TestEqual(TEXT("closed, listed"), Zones->GetClosedBlockades().Num(), 1);
		TestEqual(TEXT("closed, marked once"), MarksOf(Of, Area), 1);
		TestEqual(TEXT("the open outline the west's"), Zones->GetOpenOutline().Num(), West.Outline.Num());
		const FVector InWest(FVector2D(Data->Blocks.FindByPredicate([](const FDreamCityBlock& Block) { return Block.Region == TEXT("West"); })->Centroid), 0.0);
		const FVector InEast(FVector2D(Data->Blocks.FindByPredicate([](const FDreamCityBlock& Block) { return Block.Region == TEXT("East"); })->Centroid), 0.0);
		TestTrue(TEXT("a place in the west open"), Zones->IsOpenAt(InWest, NAME_None));
		TestFalse(TEXT("one in the east shut"), Zones->IsOpenAt(InEast, NAME_None));
		TestTrue(TEXT("the farthest open no farther than the whole town's"), Zones->FarthestOpenFrom(FVector::ZeroVector) <= AllFarthest);

		// Both open: open, unmarked. Neither: closed, lest a way round goes through it.
		Zones->SetOpenZones({ TEXT("West"), TEXT("East") });
		TestFalse(TEXT("both open: open"), DreamCity::Regions::IsBlockadeClosed(Of, Blockade.Id));
		TestEqual(TEXT("open, unmarked"), MarksOf(Of, Area), 0);
		Zones->SetOpenZones({ TEXT("North") });
		TestTrue(TEXT("neither open: closed"), DreamCity::Regions::IsBlockadeClosed(Of, Blockade.Id));
		TestEqual(TEXT("nothing open: no outline"), Zones->GetOpenOutline().Num(), 0);
		Zones->OpenAllZones();
		TestFalse(TEXT("all open again: open"), DreamCity::Regions::IsBlockadeClosed(Of, Blockade.Id));
		TestEqual(TEXT("all open again: unmarked"), MarksOf(Of, Area), 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZonesNoneTest, "DreamCity.Navigation.Regions.TheGroundOfNoRegionOpensInItsRoundAndWhatStandsOnItKeepsToIt",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityZonesNoneTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || !TestTrue(TEXT("blocks and lots"), Data->Blocks.Num() > 2 && !Data->Lots.IsEmpty()))
		{
			return false;
		}
		// West opening in round 1, East in round 2, the easternmost block of none; the ground of no region opening in round 2,
		// with East, as the bake keeps it of a .dct whose East alone is beside it.
		double MiddleX = 0.0;
		int32 Easternmost = 0;
		for (int32 Index = 0; Index < Data->Blocks.Num(); ++Index)
		{
			MiddleX += Data->Blocks[Index].Centroid.X / Data->Blocks.Num();
			Easternmost = Data->Blocks[Index].Centroid.X > Data->Blocks[Easternmost].Centroid.X ? Index : Easternmost;
		}
		FDreamCityRegion West;
		West.Id = TEXT("West");
		West.Opens = 1;
		FDreamCityRegion East;
		East.Id = TEXT("East");
		East.Opens = 2;
		for (int32 Index = 0; Index < Data->Blocks.Num(); ++Index)
		{
			FDreamCityBlock& Block = Data->Blocks[Index];
			if (Index == Easternmost)
			{
				Block.Region = NAME_None;
				continue;
			}
			FDreamCityRegion& Of = Block.Centroid.X < MiddleX ? West : East;
			Block.Region = Of.Id;
			Of.Blocks.Add(Block.Id);
			Of.Outline.Append(Block.Shape);
		}
		Data->Regions = { East, West };
		Data->NoneOpens = 2;
		// Three blockades on the ground of no region where the first lot stands: into East from it, as a .dct would give one;
		// into West, which none would, to tell the ground's own round apart; and a station's gates out of West, whose none is
		// the paid side, not the ground.
		FVector2D LotMiddle = FVector2D::ZeroVector;
		for (const FVector2D& Point : Data->Lots[0].Polygon)
		{
			LotMiddle += Point / Data->Lots[0].Polygon.Num();
		}
		const auto Make = [&Data, &LotMiddle](const TCHAR* Name, const EDreamCityBlockadeKind Kind, const FName Inside, const FName Outside)
		{
			FDreamCityBlockade Blockade;
			Blockade.Id = FDreamCityIdBuilder(EDreamCityIdKind::Lot, Data->Lots[0].Id).Text(Name).Build();
			Blockade.Kind = Kind;
			Blockade.Inside = Inside;
			Blockade.Outside = Outside;
			Blockade.Location = FVector(LotMiddle, Data->Lots[0].BaseZ);
			Blockade.Across = FVector2D(1.0, 0.0);
			Blockade.Width = 800.0f;
			Blockade.MinZ = Data->Lots[0].BaseZ - 50.0f;
			Blockade.MaxZ = Data->Lots[0].BaseZ + 250.0f;
			return Blockade;
		};
		const FDreamCityBlockade IntoEast = Make(TEXT("into-east"), EDreamCityBlockadeKind::Fence, NAME_None, TEXT("East"));
		const FDreamCityBlockade IntoWest = Make(TEXT("into-west"), EDreamCityBlockadeKind::Road, NAME_None, TEXT("West"));
		const FDreamCityBlockade Gates = Make(TEXT("gates"), EDreamCityBlockadeKind::Gate, TEXT("West"), NAME_None);
		Data->Blockades = { IntoEast, IntoWest, Gates };

		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Redraw();
		UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(&World.Get());
		if (!TestNotNull(TEXT("the world's zones"), Zones))
		{
			return false;
		}
		const UWorld& Of = World.Get();
		const auto Closed = [&Of](const FDreamCityBlockade& Blockade) { return DreamCity::Regions::IsBlockadeClosed(Of, Blockade.Id); };
		const FVector OnNone(FVector2D(Data->Blocks[Easternmost].Centroid), 0.0);
		TestTrue(TEXT("every region open: the ground of none open"), Zones->IsNoneOpen(*Data));
		TestFalse(TEXT("every region open: none closed"), Closed(IntoEast) || Closed(IntoWest) || Closed(Gates));

		// Round 1, West alone: the ground of none not yet open, what stands on it closed; a station's gates out of West open.
		Zones->SetOpenZones({ TEXT("West") });
		TestFalse(TEXT("round 1: the ground of none shut"), Zones->IsNoneOpen(*Data));
		TestTrue(TEXT("round 1: into West from it closed"), Closed(IntoWest));
		TestTrue(TEXT("round 1: into East from it closed"), Closed(IntoEast));
		TestFalse(TEXT("round 1: West's gates open"), Closed(Gates));
		TestFalse(TEXT("round 1: a place on it shut"), Zones->IsOpenAt(OnNone, NAME_None));
		TestTrue(TEXT("round 1: a world's block of no region still open to its doors"), DreamCity::Regions::IsOpen(Of, NAME_None));

		// Round 2, both: open, and every blockade with it.
		Zones->SetOpenZones({ TEXT("West"), TEXT("East") });
		TestTrue(TEXT("round 2: the ground of none open"), Zones->IsNoneOpen(*Data));
		TestFalse(TEXT("round 2: none closed"), Closed(IntoEast) || Closed(IntoWest) || Closed(Gates));
		TestTrue(TEXT("round 2: a place on it open"), Zones->IsOpenAt(OnNone, NAME_None));

		// East alone, West shut again: the rounds have come to it, it is open; into West from it closed by West.
		Zones->SetOpenZones({ TEXT("East") });
		TestTrue(TEXT("East alone: the ground of none open"), Zones->IsNoneOpen(*Data));
		TestTrue(TEXT("East alone: into West closed, by West"), Closed(IntoWest) && Closed(Gates));
		TestFalse(TEXT("East alone: into East open"), Closed(IntoEast));

		// A city baked before the round was kept: its ground of none open from the first, as before.
		Data->NoneOpens = INDEX_NONE;
		Zones->SetOpenZones({ TEXT("West") });
		TestTrue(TEXT("no round kept: the ground of none open"), Zones->IsNoneOpen(*Data));
		TestFalse(TEXT("no round kept: into West from it open"), Closed(IntoWest));
		Zones->OpenAllZones();
		return true;
	}
}

#endif
