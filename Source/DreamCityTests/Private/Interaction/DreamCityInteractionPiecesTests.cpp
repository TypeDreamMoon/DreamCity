// Copyright DreamMoon. All Rights Reserved.

// A city's pieces as they stand other than baked: each change numbered; a piece hidden -- nothing drawn, nothing to hit --
// hidden again as its cell is drawn again or first drawn; drawn moved, or with another mesh in its place, the original's
// custom data and all, a hit on it telling which piece it is; put back, by itself or with all its owner changed.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceStates.h"
#include "DreamCityRuntimeComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "HAL/PlatformProcess.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionPiecesTests
{
	/** The first of City's street pieces that moves, or that does not, and where it was placed. */
	bool FirstPiece(const UDreamCityData& City, const bool bMoves, FDreamCityId& OutPiece, FTransform& OutWhere)
	{
		const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(City.Interaction);
		for (const FDreamCityInstanceGroup& Group : City.StreetPieces)
		{
			for (int32 Index = 0; Index < Group.Instances.Num(); ++Index)
			{
				if (Moving.Contains(Group.Instances[Index]) == bMoves)
				{
					OutPiece = Group.Instances[Index];
					OutWhere = Group.Transforms[Index];
					return true;
				}
			}
		}
		return false;
	}

	/** What a ray down at Where hits: its component and instance. */
	FHitResult Down(const UWorld& World, const FVector& Where)
	{
		FHitResult Hit;
		World.LineTraceSingleByChannel(Hit, Where + FVector(0.0, 0.0, 1000.0), Where - FVector(0.0, 0.0, 10.0), ECC_WorldStatic);
		return Hit;
	}

	/** Whether the piece's original instance is hidden where its cell is drawn now. */
	bool IsHidden(UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const FDreamCityId& Piece)
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Instance = INDEX_NONE;
		FTransform Drawn;
		return Interaction.FindDrawn(City, Piece, Component, Instance) && Component->GetInstanceTransform(Instance, Drawn, true) && Drawn.GetScale3D().IsNearlyZero();
	}
}

using namespace DreamCityInteractionPiecesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractPieceStatesTest, "DreamCity.Interact.Pieces.TheTableNumbersEachChange",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractPieceStatesTest::RunTest(const FString& Parameters)
{
	FDreamCityPieceStates States;
	const FDreamCityId A(EDreamCityIdKind::Instance, 1);
	const FDreamCityId B(EDreamCityIdKind::Instance, 2);
	FDreamCityPieceState Hidden;
	Hidden.Where = EDreamCityPieceWhere::Hidden;
	States.Set(A, Hidden);
	States.Set(B, Hidden);
	const uint64 AfterBoth = States.GetSerial();
	TestTrue(TEXT("each change numbered in turn"), States.Find(A)->Serial == 1 && States.Find(B)->Serial == 2 && AfterBoth == 2);
	TestEqual(TEXT("the oldest the first changed"), States.Oldest([](const FDreamCityId&, const FDreamCityPieceState&) { return true; }), A);
	States.Remove(A);
	TArray<TPair<FDreamCityId, FDreamCityPieceState>> Changed;
	TArray<FDreamCityId> Removed;
	States.ChangedSince(0, Changed, Removed);
	TestTrue(TEXT("since the start: the one still changed, the one put back"), Changed.Num() == 1 && Changed[0].Key == B && Removed == TArray<FDreamCityId>{ A });
	States.ChangedSince(AfterBoth, Changed, Removed);
	TestTrue(TEXT("since both were changed: only the one put back"), Changed.IsEmpty() && Removed == TArray<FDreamCityId>{ A });
	States.Set(A, Hidden);
	States.ChangedSince(AfterBoth, Changed, Removed);
	TestTrue(TEXT("changed again: changed, not put back"), Changed.Num() == 1 && Changed[0].Key == A && Removed.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractPieceHideTest, "DreamCity.Interact.Pieces.AHiddenPieceIsGoneAndComesBack",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractPieceHideTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	FDreamCityId Post;
	FTransform Where;
	if (!Data || !TestTrue(TEXT("a post of the town's"), FirstPiece(*Data, false, Post, Where)))
	{
		return false;
	}
	static const FName Room(TEXT("Room.1"));
	{
		// Drawn by a preview: hidden at once, nothing there to hit; drawn again, hidden still; put back, there again.
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		CityActor->Redraw();
		World.Tick(0.02f);
		const FHitResult Before = Down(World.Get(), Where.GetLocation());
		const UDreamCityData* HitCity = nullptr;
		FDreamCityId HitPiece;
		TestTrue(TEXT("the post hit as it stands"), Interaction->ResolveHit(Before, HitCity, HitPiece) && HitPiece == Post);
		// What a lot's merged collision would be told of it: only as whether it is shown changes, and again as its cell is
		// drawn again hidden.
		TArray<TPair<FDreamCityId, bool>> Told;
		DreamCity::Drawn::SetPieceCollisionHook([&Told](const UDreamCityData&, const FDreamCityId& Piece, const bool bOn)
		{
			Told.Add({ Piece, bOn });
			return false;
		});
		ON_SCOPE_EXIT
		{
			DreamCity::Drawn::SetPieceCollisionHook(nullptr);
		};
		TestTrue(TEXT("hidden"), Interaction->HidePiece(*Data, Post, Room) && IsHidden(*Interaction, *Data, Post));
		TestTrue(TEXT("its collision told off as it is hidden"), Told.Num() == 1 && Told[0].Key == Post && !Told[0].Value);
		TestTrue(TEXT("hidden again"), Interaction->HidePiece(*Data, Post, Room));
		TestEqual(TEXT("hidden again, not told again"), Told.Num(), 1);
		World.Tick(0.02f);
		const FHitResult After = Down(World.Get(), Where.GetLocation());
		TestFalse(TEXT("nothing of it to hit"), Interaction->ResolveHit(After, HitCity, HitPiece) && HitPiece == Post);
		CityActor->Rebuild();
		TestTrue(TEXT("hidden still as its cell is drawn again"), IsHidden(*Interaction, *Data, Post));
		TestTrue(TEXT("its collision told off again as its cell is drawn again"), Told.Num() > 1 && Told.Last().Key == Post && !Told.Last().Value);
		const int32 BeforeBack = Told.Num();
		TestEqual(TEXT("what its owner changed put back"), Interaction->RestoreOwned(Room), 1);
		TestFalse(TEXT("there again"), IsHidden(*Interaction, *Data, Post));
		TestTrue(TEXT("its collision told on as it is put back"), Told.Num() == BeforeBack + 1 && Told.Last().Key == Post && Told.Last().Value);
		TestNull(TEXT("as it was baked, nothing of it kept"), Interaction->PieceStateOf(*Data, Post));
		AddExpectedMessage(TEXT("DCI1011"), EAutomationExpectedMessageFlags::Contains, 1);
		TestFalse(TEXT("no such piece to hide"), Interaction->HidePiece(*Data, FDreamCityId(EDreamCityIdKind::Instance, 12345), Room));
	}
	{
		// Hidden before its cell grows: hidden as it is drawn, and again as it grows again.
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityRuntimeComponent* Runtime = NewObject<UDreamCityRuntimeComponent>(Holder);
		Runtime->City = Data.Get();
		Runtime->CellSize = 5000.0;
		Runtime->LoadingRange = 1.0e6;
		Holder->SetRootComponent(Runtime);
		Runtime->RegisterComponent();
		TestTrue(TEXT("hidden before it is drawn"), Interaction->HidePiece(*Data, Post, Room));
		const auto Grow = [&](const FVector& At, const double Range)
		{
			Runtime->LoadingRange = Range;
			Runtime->SetSources({ At });
			Runtime->Update();
			Runtime->WaitForAssets();
			const double Started = FPlatformTime::Seconds();
			Runtime->Update();
			while (!Runtime->IsSettled() && FPlatformTime::Seconds() - Started < 60.0)
			{
				FPlatformProcess::Sleep(0.0005f);
				Runtime->Update();
			}
		};
		Grow(Where.GetLocation(), 1.0e6);
		TestTrue(TEXT("hidden as its cell grows"), IsHidden(*Interaction, *Data, Post));
		Grow(FVector(1.0e9, 1.0e9, 0.0), 1000.0);
		Grow(Where.GetLocation(), 1.0e6);
		TestTrue(TEXT("hidden as it grows again"), IsHidden(*Interaction, *Data, Post));
		TestTrue(TEXT("put back"), Interaction->RestorePiece(*Data, Post) && !IsHidden(*Interaction, *Data, Post));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractPieceReskinTest, "DreamCity.Interact.Pieces.APieceIsDrawnMovedOrWithAnotherMeshInItsPlace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractPieceReskinTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	FDreamCityId Post;
	FTransform Where;
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Data || !Cube || !TestTrue(TEXT("a post of the town's"), FirstPiece(*Data, false, Post, Where)))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	CityActor->Redraw();
	UInstancedStaticMeshComponent* Original = nullptr;
	int32 Instance = INDEX_NONE;
	Interaction->FindDrawn(*Data, Post, Original, Instance);
	if (!TestNotNull(TEXT("the post drawn"), Original))
	{
		return false;
	}
	const int32 Floats = Original->NumCustomDataFloats;
	const TArray<float> Custom(Original->PerInstanceSMCustomData.GetData() + Instance * Floats, Floats);

	// Another mesh in its place: the original hidden, the cube where it stands, drawn with the original's floats; hit, it is
	// the post still.
	static const FName Window(TEXT("Window.7"));
	TestTrue(TEXT("drawn with a cube in its place"), Interaction->ReskinPiece(*Data, Post, Cube, {}, Window));
	TestTrue(TEXT("its original hidden"), IsHidden(*Interaction, *Data, Post));
	TestEqual(TEXT("one piece drawn changed"), Interaction->NumMovedDrawn(), 1);
	World.Tick(0.02f);
	const FHitResult Hit = Down(World.Get(), Where.GetLocation());
	const UInstancedStaticMeshComponent* Drawn = Cast<UInstancedStaticMeshComponent>(Hit.GetComponent());
	TestTrue(TEXT("a cube where it stands"), Drawn && Drawn != Original && Drawn->GetStaticMesh() == Cube);
	if (Drawn)
	{
		FTransform At;
		Drawn->GetInstanceTransform(Hit.Item, At, true);
		TestTrue(TEXT("drawn where the post was baked"), At.Equals(Where, 0.5));
		TestTrue(TEXT("with the post's floats"), Drawn->NumCustomDataFloats == Floats
			&& TArray<float>(Drawn->PerInstanceSMCustomData.GetData() + Hit.Item * Floats, Floats) == Custom);
	}
	const UDreamCityData* HitCity = nullptr;
	FDreamCityId HitPiece;
	TestTrue(TEXT("a hit on the cube is on the post"), Interaction->ResolveHit(Hit, HitCity, HitPiece) && HitCity == Data.Get() && HitPiece == Post);

	// Moved 3 m along X: drawn there, the original hidden still; put back, the original there and nothing drawn of it.
	FDreamCityPieceState Moved = *Interaction->PieceStateOf(*Data, Post);
	Moved.Where = EDreamCityPieceWhere::Moved;
	Moved.Transform = Where * FTransform(FVector(300.0, 0.0, 0.0));
	Interaction->SetPieceState(*Data, Post, Moved);
	World.Tick(0.02f);
	TestFalse(TEXT("nothing where it was"), Interaction->ResolveHit(Down(World.Get(), Where.GetLocation()), HitCity, HitPiece) && HitPiece == Post);
	TestTrue(TEXT("hit where it was moved"), Interaction->ResolveHit(Down(World.Get(), Moved.Transform.GetLocation()), HitCity, HitPiece) && HitPiece == Post);
	TestEqual(TEXT("what its owner changed put back"), Interaction->RestoreOwned(Window), 1);
	TestFalse(TEXT("the original there again"), IsHidden(*Interaction, *Data, Post));
	TestEqual(TEXT("nothing drawn of it"), Interaction->NumMovedDrawn(), 0);
	return true;
}

#endif
