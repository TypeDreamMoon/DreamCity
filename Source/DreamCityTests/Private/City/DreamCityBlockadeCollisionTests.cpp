// Copyright DreamMoon. All Rights Reserved.

// What keeps the player out of a city's blockades closed (City.md, Regions; DreamCityBlockadeCollision.h): a box at each
// blockade the world's region state keeps closed, made again as it changes, blocking pawns and nothing else -- not the
// crowd's people, not a trace for what is seen -- and none at a row of fare gates, whose gates stop the way.

#include "DreamCityBlockadeCollision.h"
#include "DreamCityData.h"
#include "DreamCityId.h"
#include "DreamCityRegions.h"
#include "DreamCityRegionState.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "PhysicsEngine/BodySetup.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBlockadeCollisionTests
{
	/** A region state keeping closed the blockades it is told, every region open. */
	class FShut final : public IDreamCityRegionState
	{
	public:
		TSet<FDreamCityId> Closed;
		uint32 Version = 0;

		virtual bool IsRegionOpen(FName Region) const override
		{
			return true;
		}

		virtual uint32 GetRegionsVersion() const override
		{
			return Version;
		}

		virtual bool IsBlockadeClosed(const FDreamCityId& Blockade) const override
		{
			return Closed.Contains(Blockade);
		}
	};

	FDreamCityBlockade Blockade(const TCHAR* Name, const EDreamCityBlockadeKind Kind, const FVector& Location, const FVector2D& Across, const float Width)
	{
		FDreamCityBlockade Made;
		Made.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(Name).Build();
		Made.Kind = Kind;
		Made.Location = Location;
		Made.Across = Across;
		Made.Width = Width;
		Made.MinZ = Location.Z - DreamCity::Regions::BlockadeBelow;
		Made.MaxZ = Location.Z + DreamCity::Regions::BlockadeAbove;
		return Made;
	}

	/** Whether a line across Where, 1.5 m up, hits the blockades' boxes: as a pawn moving would, or as one of the crowd's
	 *  people -- blocking pawns alone -- or a trace for what is seen. */
	bool Hits(const UWorld& World, const FVector& Where, const FVector2D& Across, const ECollisionChannel Channel, const bool bAsPerson)
	{
		FCollisionResponseParams Responses(ECR_Block);
		if (bAsPerson)
		{
			Responses.CollisionResponse.SetAllChannels(ECR_Ignore);
			Responses.CollisionResponse.SetResponse(ECC_Pawn, ECR_Block);
			Responses.CollisionResponse.SetResponse(ECC_Visibility, ECR_Block);
		}
		const FVector Along(Across, 0.0);
		const FVector Up(0.0, 0.0, 150.0);
		FHitResult Hit;
		return World.LineTraceSingleByChannel(Hit, Where + Up - Along * 300.0, Where + Up + Along * 300.0, Channel, FCollisionQueryParams::DefaultQueryParam, Responses);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlockadeBoxesTest, "DreamCity.Regions.Collision.AClosedBlockadeStopsAPawnAndNeitherTheCrowdNorWhatIsSeen",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlockadeBoxesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityBlockadeCollisionTests;

	// The box of a road's blockade: a metre along the road, as wide as it, from a metre under it to four over it.
	const FDreamCityBlockade Road = Blockade(TEXT("road"), EDreamCityBlockadeKind::Road, FVector(0.0, 0.0, 0.0), FVector2D(1.0, 0.0), 1200.0f);
	const FKBoxElem Box = DreamCity::Blockades::BoxOf(Road);
	TestEqual(TEXT("a box along the road a blockade's depth"), static_cast<double>(Box.X), DreamCity::Regions::BlockadeDepth);
	TestEqual(TEXT("as wide as the blockade"), static_cast<double>(Box.Y), 1200.0);
	TestEqual(TEXT("as high as it stops the way"), static_cast<double>(Box.Z), DreamCity::Regions::BlockadeBelow + DreamCity::Regions::BlockadeAbove);
	TestEqual(TEXT("its middle halfway up"), Box.Center, FVector(0.0, 0.0, (DreamCity::Regions::BlockadeAbove - DreamCity::Regions::BlockadeBelow) * 0.5));
	const FDreamCityBlockade Turned = Blockade(TEXT("turned"), EDreamCityBlockadeKind::Fence, FVector(5000.0, 0.0, 0.0), FVector2D(0.0, 1.0), 800.0f);
	TestTrue(TEXT("turned to the way across it"), FMath::IsNearlyEqual(DreamCity::Blockades::BoxOf(Turned).Rotation.Yaw, 90.0, 1.0e-3));

	// A row of fare gates has none; the foot of a way out of a station with no gates has one.
	FDreamCityBlockade Gates = Blockade(TEXT("gates"), EDreamCityBlockadeKind::Gate, FVector(-5000.0, 0.0, 0.0), FVector2D(1.0, 0.0), 400.0f);
	Gates.Pieces.Add(FDreamCityIdBuilder(EDreamCityIdKind::Instance).Text(TEXT("flap")).Build());
	FDreamCityBlockade Foot = Gates;
	Foot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("foot")).Build();
	Foot.Pieces.Reset();
	TestFalse(TEXT("no box at a row of fare gates"), DreamCity::Blockades::HasBox(Gates));
	TestTrue(TEXT("a box at the foot of a way out"), DreamCity::Blockades::HasBox(Foot));

	// Where the project names no channel for them, its boxes are WorldDynamic, blocking pawns alone.
	TestTrue(TEXT("WorldDynamic without a channel of the project's"), DreamCity::Blockades::Channel() == ECC_WorldDynamic);

	DreamCityTests::FPhysicsWorld Physics;
	UWorld& World = Physics.Get();
	FShut Shut;
	DreamCity::Regions::SetState(World, &Shut);
	ON_SCOPE_EXIT
	{
		DreamCity::Regions::SetState(World, nullptr);
	};
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	Data->Blockades = { Road, Turned, Gates };
	AActor* Holder = World.SpawnActor<AActor>(FVector(700.0, -300.0, 20.0), FRotator(0.0, 30.0, 0.0));
	USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
	Holder->SetRootComponent(Root);
	Root->RegisterComponent();
	UDreamCityBlockadeComponent* Boxes = NewObject<UDreamCityBlockadeComponent>(Holder, TEXT("Blockades"));
	Boxes->City = Data;
	Boxes->SetupAttachment(Root);
	Boxes->RegisterComponent();
	Physics.Tick(0.016f);
	TestEqual(TEXT("none closed, no box"), Boxes->GetBoxed().Num(), 0);
	TestFalse(TEXT("an open road lets a pawn through"), Hits(World, Road.Location, Road.Across, ECC_Pawn, false));

	// Closed: a box at the road and none at the gates, where the world's region state says so, wherever it is attached.
	Shut.Closed = { Road.Id, Gates.Id };
	++Shut.Version;
	DreamCity::Regions::TellChanged(World);
	Physics.Tick(0.016f);
	TestTrue(TEXT("the closed road boxed alone"), Boxes->GetBoxed() == TArray<FDreamCityId>{ Road.Id });
	TestTrue(TEXT("a closed road stops a pawn"), Hits(World, Road.Location, Road.Across, ECC_Pawn, false));
	TestFalse(TEXT("but not the crowd's people"), Hits(World, Road.Location, Road.Across, ECC_Pawn, true));
	TestFalse(TEXT("nor a trace for what is seen"), Hits(World, Road.Location, Road.Across, ECC_Visibility, false));
	TestFalse(TEXT("nor the camera"), Hits(World, Road.Location, Road.Across, ECC_Camera, false));
	TestFalse(TEXT("an open fence lets a pawn through"), Hits(World, Turned.Location, Turned.Across, ECC_Pawn, false));
	TestFalse(TEXT("the gates' row has no box of its"), Hits(World, Gates.Location, Gates.Across, ECC_Pawn, false));
	TestTrue(TEXT("a box over the road, not beside it"), !Hits(World, Road.Location + FVector(0.0, 700.0, 0.0), Road.Across, ECC_Pawn, false));

	// More closed, then none: the boxes made again each time.
	Shut.Closed.Add(Turned.Id);
	++Shut.Version;
	DreamCity::Regions::TellChanged(World);
	Physics.Tick(0.016f);
	TestEqual(TEXT("the fence boxed too"), Boxes->GetBoxed().Num(), 2);
	TestTrue(TEXT("a closed fence stops a pawn"), Hits(World, Turned.Location, Turned.Across, ECC_Pawn, false));
	DreamCity::Regions::SetState(World, nullptr);
	Physics.Tick(0.016f);
	TestEqual(TEXT("no state, nothing closed, no box"), Boxes->GetBoxed().Num(), 0);
	TestFalse(TEXT("the road open again"), Hits(World, Road.Location, Road.Across, ECC_Pawn, false));
	TestFalse(TEXT("its body gone"), Boxes->GetBodyInstance() && Boxes->GetBodyInstance()->IsValidBodyInstance());
	return true;
}

#endif
