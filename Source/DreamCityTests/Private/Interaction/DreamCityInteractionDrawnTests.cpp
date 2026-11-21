// Copyright DreamMoon. All Rights Reserved.

// The cells a city draws tell the world's interaction where each of their pieces is: a preview's squares and a city grown as
// the game runs alike, drawn and gone. Any piece is found by its identity, drawn where the city placed it; a hit on one tells
// which it is. The pieces that move -- that react, are carried, are doors -- are drawn apart, movable, no part of the
// navigation, told what hits them.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionDrawnTests
{
	/** A piece of City's and where it was placed. */
	struct FPlaced
	{
		FDreamCityId Piece;
		FTransform Where;
	};

	/** The first of City's street pieces that moves, or that does not: one of its items that reacts, or a post. */
	bool FirstPiece(const UDreamCityData& City, const bool bMoves, FPlaced& Out)
	{
		const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(City.Interaction);
		for (const FDreamCityInstanceGroup& Group : City.StreetPieces)
		{
			for (int32 Index = 0; Index < Group.Instances.Num(); ++Index)
			{
				if (Moving.Contains(Group.Instances[Index]) == bMoves)
				{
					Out = { Group.Instances[Index], Group.Transforms[Index] };
					return true;
				}
			}
		}
		return false;
	}

	/** Whether a piece is drawn where it was placed, by an instanced mesh of pieces that move or not, as bMoves says; said of
	 *  What. */
	bool DrawnAsPlaced(FAutomationTestBase& Test, UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const FPlaced& Piece, const bool bMoves,
		const TCHAR* What)
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Instance = INDEX_NONE;
		if (!Test.TestTrue(FString::Printf(TEXT("%s: found by its identity"), What), Interaction.FindDrawn(City, Piece.Piece, Component, Instance)))
		{
			return false;
		}
		FTransform Drawn;
		Component->GetInstanceTransform(Instance, Drawn, /*bWorldSpace*/ true);
		bool bRight = Test.TestTrue(FString::Printf(TEXT("%s: drawn where it was placed (%s against %s)"), What, *Drawn.GetLocation().ToString(), *Piece.Where.GetLocation().ToString()),
			Drawn.GetLocation().Equals(Piece.Where.GetLocation(), 1.0));
		if (bMoves)
		{
			bRight &= Test.TestTrue(FString::Printf(TEXT("%s: of pieces that move, movable"), What), Component->Mobility == EComponentMobility::Movable);
			bRight &= Test.TestFalse(FString::Printf(TEXT("%s: no part of the navigation"), What), Component->CanEverAffectNavigation());
			bRight &= Test.TestTrue(FString::Printf(TEXT("%s: told what hits it"), What), Component->BodyInstance.bNotifyRigidBodyCollision);
		}
		else
		{
			bRight &= Test.TestTrue(FString::Printf(TEXT("%s: with the rest, a part of the navigation"), What), Component->CanEverAffectNavigation());
		}
		return bRight;
	}
}

using namespace DreamCityInteractionDrawnTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDrawnPreviewTest, "DreamCity.Interact.Drawn.APreviewTellsWhereItDrawsEachPiece",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractDrawnPreviewTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FPlaced Moving;
	FPlaced Still;
	if (!TestTrue(TEXT("a piece of the town's that moves, and one that does not"), FirstPiece(*Data, true, Moving) && FirstPiece(*Data, false, Still)))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction))
	{
		return false;
	}
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	CityActor->Redraw();
	TestTrue(FString::Printf(TEXT("its squares told drawn (%d)"), Interaction->NumDrawnCells()), Interaction->NumDrawnCells() == CityActor->GetPreviewCells().Num()
		&& Interaction->NumDrawnCells() > 0);
	DrawnAsPlaced(*this, *Interaction, *Data, Moving, true, TEXT("a piece that moves"));
	DrawnAsPlaced(*this, *Interaction, *Data, Still, false, TEXT("a piece that does not"));

	// A ray down onto the piece that moves tells which it is.
	World.Tick(0.02f);
	const FVector At = Moving.Where.GetLocation();
	FHitResult Hit;
	World.Get().LineTraceSingleByChannel(Hit, At + FVector(0.0, 0.0, 1000.0), At - FVector(0.0, 0.0, 10.0), ECC_WorldStatic);
	const UDreamCityData* HitCity = nullptr;
	FDreamCityId HitPiece;
	bool bMoves = false;
	TestTrue(TEXT("a hit on it tells which piece of which city it is, one that moves"), Interaction->ResolveHit(Hit, HitCity, HitPiece, &bMoves)
		&& HitCity == Data.Get() && HitPiece == Moving.Piece && bMoves);

	// Drawn again as it was, it is told again, and found as before; its drawing taken away, its squares gone.
	CityActor->Redraw();
	DrawnAsPlaced(*this, *Interaction, *Data, Moving, true, TEXT("drawn again"));
	CityActor->City = nullptr;
	CityActor->Redraw();
	TestEqual(TEXT("its squares gone as its drawing goes"), Interaction->NumDrawnCells(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractDrawnGrownTest, "DreamCity.Interact.Drawn.ACityGrownAsTheGameRunsTellsWhereItDrawsEachPiece",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractDrawnGrownTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	FPlaced Moving;
	FPlaced Still;
	if (!TestTrue(TEXT("a piece of the town's that moves, and one that does not"), FirstPiece(*Data, true, Moving) && FirstPiece(*Data, false, Still)))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityRuntimeComponent* Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
	Runtime->City = Data.Get();
	Runtime->CellSize = 5000.0;
	Runtime->LoadingRange = 1.0e6;
	Holder->SetRootComponent(Runtime);
	Runtime->RegisterComponent();
	Runtime->SetSources({ Moving.Where.GetLocation() });
	Runtime->Update();
	Runtime->WaitForAssets();
	const double Started = FPlatformTime::Seconds();
	Runtime->Update();
	while (!Runtime->IsSettled() && FPlatformTime::Seconds() - Started < 60.0)
	{
		FPlatformProcess::Sleep(0.0005f);
		Runtime->Update();
	}
	if (!TestTrue(TEXT("the town grows"), Runtime->IsSettled() && Interaction))
	{
		return false;
	}
	TestEqual(TEXT("every cell grown told drawn"), Interaction->NumDrawnCells(), Runtime->GetCells().Num());
	DrawnAsPlaced(*this, *Interaction, *Data, Moving, true, TEXT("a piece that moves, grown"));
	DrawnAsPlaced(*this, *Interaction, *Data, Still, false, TEXT("a piece that does not, grown"));

	// Out of range, its cells gone.
	Runtime->SetSources({ FVector(1.0e9, 1.0e9, 0.0) });
	Runtime->LoadingRange = 1000.0;
	Runtime->Update();
	TestEqual(TEXT("its cells gone as they are dropped"), Interaction->NumDrawnCells(), 0);
	return true;
}

#endif
