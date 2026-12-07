// Copyright DreamMoon. All Rights Reserved.

// A city's pieces that move, as they are hit: knocked over, a bench is given a body, set going, its seats put off, and comes
// to rest where it falls, drawn there; too slow for a lamp's Speed, nothing; a piece ahead of something fast is made ready, a
// body still in the way, and put back once nothing comes; hit unawares by a body, it goes all the same; bent, it is drawn with
// its bent mesh where it stands. Hit by how fast what hit it came, not by its bounce, at any frame's length, standing or made
// ready; and heard hit in a cell whose bodies were made on another thread, with a piece drawn with it taken up, or with one
// moved with it put back. What hit it weighed told, a light thing knocks over nothing heavy, and a piece is set going no
// faster than the two would go on together, nor than a thing thrown came. Each told among the agents' events.

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityNight.h"
#include "DreamCityPieceActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionMovingTests
{
	/** The first item of City's of its kit's slot Slot. */
	int32 FirstOf(const UDreamCityData& City, const FName Slot)
	{
		const FDreamCityInteractionData& Used = City.Interaction;
		for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
		{
			if (Used.Templates.IsValidIndex(Used.Items.Templates[Item]) && Used.Templates[Used.Items.Templates[Item]].Slot == Slot)
			{
				return Item;
			}
		}
		return INDEX_NONE;
	}

	/** A world with the used town drawn by a preview, its pieces as boxes, and what is told among its agents' events. */
	struct FTown
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;
		ADreamCityActor* CityActor = nullptr;
		TArray<FGameplayTag> Told;
		FDelegateHandle Hearing;

		explicit FTown(UDreamCityData& Data, const bool bPlayed = false)
			: World(bPlayed)
		{
			Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
			CityActor = World.Get().SpawnActor<ADreamCityActor>();
			CityActor->City = &Data;
			CityActor->Redraw();
			if (Agents)
			{
				Hearing = Agents->OnAgentEvent.AddLambda([this](const FDreamCityAgentEvent& Event)
				{
					if (Event.Payload.GetPtr<FDreamCityPieceEvent>())
					{
						Told.Add(Event.Tag);
					}
				});
			}
			Tick(0.1);
		}

		~FTown()
		{
			if (Agents)
			{
				Agents->OnAgentEvent.Remove(Hearing);
			}
		}

		void Tick(const double Seconds)
		{
			for (double Done = 0.0; Done < Seconds; Done += 1.0 / 60.0)
			{
				World.Tick(1.0f / 60.0f);
			}
		}

		/** A heavy box a car's length -- 1400 kg, 380 by 30 by 120 cm -- from Start, going Going, as nothing holds it down. */
		AStaticMeshActor* Throw(const FVector& Start, const FVector& Going) const
		{
			AStaticMeshActor* Thrown = World.Get().SpawnActor<AStaticMeshActor>(Start, FRotator::ZeroRotator);
			UStaticMeshComponent* Mesh = Thrown->GetStaticMeshComponent();
			Mesh->SetMobility(EComponentMobility::Movable);
			Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Thrown->SetActorScale3D(FVector(3.8, 0.3, 1.2));
			Mesh->SetSimulatePhysics(true);
			Mesh->SetEnableGravity(false);
			Mesh->SetMassOverrideInKg(NAME_None, 1400.0f, true);
			Mesh->SetNotifyRigidBodyCollision(true);
			Mesh->SetPhysicsLinearVelocity(Going);
			return Thrown;
		}

		bool IsHidden(const UDreamCityData& City, const FDreamCityId& Piece) const
		{
			UInstancedStaticMeshComponent* Component = nullptr;
			int32 Instance = INDEX_NONE;
			FTransform Drawn;
			return Interaction->FindDrawn(City, Piece, Component, Instance) && Component->GetInstanceTransform(Instance, Drawn, true) && Drawn.GetScale3D().IsNearlyZero();
		}
	};
}

namespace DreamCityInteractionMovingTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKnockTest, "DreamCity.Interact.Moving.ABenchKnockedOverLiesWhereItFalls",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKnockTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
	if (!TestTrue(TEXT("a bench of the town's"), Bench != INDEX_NONE))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
	const FTransform Baked = Data->Interaction.Items.TransformOf(Bench);
	// Across the walk, not along it into the bench beside it.
	TestTrue(TEXT("knocked at 10 m/s"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1000.0, 0.0)));
	ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	TestTrue(TEXT("given a body, loose"), Body && Body->IsLoose());
	TestTrue(TEXT("its original hidden"), Town.IsHidden(*Data, Piece));
	TestTrue(TEXT("told knocked"), Town.Told.Contains(DreamCity::Tags::PieceKnocked));
	TestEqual(TEXT("its seats put off"), Town.Interaction->StateOf(Town.Interaction->RefOf(*Data, Bench, 0)), EDreamCitySpotState::Off);
	Town.Tick(8.0);
	TestEqual(TEXT("come to rest, its body put away"), Town.Interaction->NumPromoted(), 0);
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("moved to where it lies"), State && State->Where == EDreamCityPieceWhere::Moved
		&& FVector::Dist2D(State->Transform.GetLocation(), Baked.GetLocation()) > 30.0);
	TestTrue(TEXT("drawn there"), Town.Interaction->NumMovedDrawn() == 1 && Town.IsHidden(*Data, Piece));
	TestTrue(TEXT("put back as it is unseen, by default"), State && State->Restore == EDreamCityPieceRestore::Unseen && State->RestoreAfter == 600.0);
	// In the way where it lies: a box of it told the agents.
	TArray<FDreamCityBlocker> Blockers;
	Town.Agents->GetBlockers(Blockers);
	TestTrue(TEXT("told in the way where it lies"), Blockers.Num() == 1 && State && FVector::Dist2D(Blockers[0].Where.GetLocation(), State->Transform.GetLocation()) < 200.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractKnockedBackTest, "DreamCity.Interact.Moving.ABenchKnockedOverAndPutBackHasItsSeatsAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractKnockedBackTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
	if (!TestTrue(TEXT("a bench of the town's"), Bench != INDEX_NONE))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
	const FDreamCitySpotRef Seat = Town.Interaction->RefOf(*Data, Bench, 0);
	Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1000.0, 0.0));
	Town.Tick(8.0);
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	if (!TestTrue(TEXT("fallen where it lies, its seats off"), State && (State->Off & DreamCity::Interaction::PieceOff::Knocked)
		&& Town.Interaction->StateOf(Seat) == EDreamCitySpotState::Off))
	{
		return false;
	}
	// Put back -- as the city tidies it away unseen, or a game says -- its seats are there to sit on again; and a save that had
	// it fallen puts them off again.
	TArray<FDreamCityPieceStateSaved> Saved;
	Town.Interaction->CapturePieces(*Data, Saved);
	TestTrue(TEXT("put back"), Town.Interaction->RestorePiece(*Data, Piece));
	TestEqual(TEXT("its seats free again"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Free);
	Town.Interaction->RestorePieces(*Data, Saved);
	TestEqual(TEXT("fallen again as the save had it, its seats off"), Town.Interaction->StateOf(Seat), EDreamCitySpotState::Off);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractFollowTest, "DreamCity.Interact.Moving.ABenchMovedUprightHasItsSeatsWhereItIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractFollowTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
	if (!TestTrue(TEXT("a bench of the town's"), Bench != INDEX_NONE))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
	const FDreamCitySpotRef Seat = Town.Interaction->RefOf(*Data, Bench, 0);
	FDreamCityFoundSpot Before;
	Town.Interaction->Resolve(Seat, Before);
	// Slid a metre across the walk and turned a little, upright still.
	FDreamCityPieceState Slid;
	Slid.Where = EDreamCityPieceWhere::Moved;
	const FTransform Baked = Data->Interaction.Items.TransformOf(Bench);
	Slid.Transform = FTransform(FQuat(FVector::UpVector, FMath::DegreesToRadians(10.0)) * Baked.GetRotation(), Baked.GetLocation() + FVector(0.0, 100.0, 0.0), Baked.GetScale3D());
	Town.Interaction->SetPieceState(*Data, Piece, Slid);
	FDreamCityFoundSpot After;
	TestTrue(TEXT("its seat found"), Town.Interaction->Resolve(Seat, After));
	const FVector Expected = Slid.Transform.GetLocation() + FQuat(FVector::UpVector, FMath::DegreesToRadians(10.0)).RotateVector(Before.Spot.Transform.GetLocation() - Baked.GetLocation());
	TestTrue(FString::Printf(TEXT("where the bench is now (%s against %s)"), *After.Spot.Transform.GetLocation().ToString(), *Expected.ToString()),
		After.Spot.Transform.GetLocation().Equals(Expected, 1.0));
	TestTrue(TEXT("free to sit on"), After.State == EDreamCitySpotState::Free);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractSpeedTest, "DreamCity.Interact.Moving.TooSlowForItsSpeedNothingMoves",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractSpeedTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Lamp];
	TestFalse(TEXT("at 3 m/s, under its 20 km/h, nothing"), Town.Interaction->Knock(*Data, Piece, FVector(300.0, 0.0, 0.0)));
	TestEqual(TEXT("no body"), Town.Interaction->NumPromoted(), 0);
	TestTrue(TEXT("at 15 m/s, knocked"), Town.Interaction->Knock(*Data, Piece, FVector(1500.0, 0.0, 0.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractReadyTest, "DreamCity.Interact.Moving.APieceAheadOfSomethingFastIsMadeReady",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractReadyTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
	if (!TestTrue(TEXT("a bench of the town's"), Bench != INDEX_NONE))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
	const FVector At = Data->Interaction.Items.TransformOf(Bench).GetLocation();
	// A car 4 m off, coming at it at 15 m/s: half a second's way reaches it.
	AActor* Car = Town.World.Get().SpawnActor<AActor>();
	FDreamCityMover Coming;
	Coming.Actor = Car;
	Coming.Ground = FTransform(At - FVector(400.0, 0.0, 0.0));
	Coming.HalfSize = FVector(220.0, 90.0, 70.0);
	Coming.Velocity = FVector(1500.0, 0.0, 0.0);
	Town.Agents->SetMovers(Car, { Coming });
	Town.Tick(0.4);
	ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	TestTrue(TEXT("made ready: a body, still"), Body && Body->IsTakenUp() && !Body->IsLoose());
	TestTrue(TEXT("its original hidden, the body in its place"), Town.IsHidden(*Data, Piece) && Body && Body->GetActorLocation().Equals(At, 1.0));
	TestNull(TEXT("nothing of it changed"), Town.Interaction->PieceStateOf(*Data, Piece));
	// Gone without reaching it: put back as it was.
	Town.Agents->SetMovers(Car, {});
	Town.Tick(1.6);
	TestNull(TEXT("its body put away"), Town.Interaction->FindPromoted(*Data, Piece));
	TestFalse(TEXT("its original there again"), Town.IsHidden(*Data, Piece));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractUnawaresTest, "DreamCity.Interact.Moving.HitUnawaresAPieceGoesAllTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractUnawaresTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
	if (!TestTrue(TEXT("a bench of the town's"), Bench != INDEX_NONE))
	{
		return false;
	}
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Bench];
	const FBox Box = DreamCity::Interaction::WorldBox(Data->Interaction, Bench);
	// A heavy box nobody said moves, thrown down onto it at 10 m/s.
	AStaticMeshActor* Thrown = Town.World.Get().SpawnActor<AStaticMeshActor>(FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Max.Z + 150.0), FRotator::ZeroRotator);
	UStaticMeshComponent* Mesh = Thrown->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable);
	Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Thrown->SetActorScale3D(FVector(0.6));
	Mesh->SetSimulatePhysics(true);
	Mesh->SetEnableGravity(false);
	Mesh->SetMassOverrideInKg(NAME_None, 400.0f, true);
	Mesh->SetNotifyRigidBodyCollision(true);
	Mesh->SetPhysicsLinearVelocity(FVector(0.0, 0.0, -1000.0));
	Town.Tick(0.5);
	ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	TestTrue(TEXT("hit, given a body and set going"), Body && Body->IsLoose());
	TestTrue(TEXT("told knocked"), Town.Told.Contains(DreamCity::Tags::PieceKnocked));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractBendTest, "DreamCity.Interact.Moving.BentAPieceIsDrawnWithItsBentMesh",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractBendTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	// Its kind bent when knocked, a cylinder its bent mesh.
	FDreamCityKitReact& React = Data->Interaction.Templates[Data->Interaction.Items.Templates[Lamp]].Interaction.React;
	React.Knock = EDreamCityPieceReaction::Bend;
	React.Bent = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	FTown Town(*Data);
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Lamp];
	TestTrue(TEXT("knocked at 15 m/s"), Town.Interaction->Knock(*Data, Piece, FVector(1500.0, 0.0, 0.0)));
	const FDreamCityPieceState* State = Town.Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("bent where it stands, its points off for it"), State && State->bReplaced && State->Where == EDreamCityPieceWhere::There
		&& (State->Off & DreamCity::Interaction::PieceOff::Bent) && State->Mesh.ToSoftObjectPath().ToString().Contains(TEXT("Cylinder")));
	TestTrue(TEXT("drawn bent, the original hidden"), Town.Interaction->NumMovedDrawn() == 1 && Town.IsHidden(*Data, Piece));
	TestEqual(TEXT("no body"), Town.Interaction->NumPromoted(), 0);
	TestTrue(TEXT("told bent"), Town.Told.Contains(DreamCity::Tags::PieceBent));
	TestFalse(TEXT("bent once"), Town.Interaction->Knock(*Data, Piece, FVector(1500.0, 0.0, 0.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractLampTest, "DreamCity.Interact.Moving.ALampKnockedOverPutsItsLightOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractLampTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	// Its light: the point of the city's that is its own, a light.
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	FDreamCityId Light;
	for (int32 Link = Items.FirstLinks[Lamp]; Items.FirstLinks[Lamp] != INDEX_NONE && Link < Items.FirstLinks[Lamp] + Items.LinkCounts[Lamp]; ++Link)
	{
		const FDreamCityPoint* Point = Data->Points.FindByPredicate([&](const FDreamCityPoint& Each) { return Each.Id == Items.Links[Link]; });
		Light = Point && Point->HasTag(DreamCity::PointTags::Light) ? Point->Id : Light;
	}
	if (!TestTrue(TEXT("its light"), Light.IsValid()))
	{
		return false;
	}
	FTown Town(*Data);
	UDreamCityNightComponent* Night = Town.CityActor->Night;
	const FDreamCityId Piece = Items.Pieces[Lamp];
	TestFalse(TEXT("lit as it stands"), Night->IsPointOff(Light));
	TestTrue(TEXT("knocked at 15 m/s"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1500.0, 0.0)));
	TestTrue(TEXT("its light out as it goes"), Night->IsPointOff(Light));
	for (int32 Second = 0; Second < 20 && Town.Interaction->NumPromoted() > 0; ++Second)
	{
		Town.Tick(1.0);
	}
	// Come to rest, or going still: out either way.
	TestTrue(TEXT("out still where it lies"), Night->IsPointOff(Light));
	TestTrue(TEXT("put back"), Town.Interaction->RestorePiece(*Data, Piece));
	TestFalse(TEXT("lit again"), Night->IsPointOff(Light));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractLampGoingTest, "DreamCity.Interact.Moving.ALampPutBackAsItFallsIsLitAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractLampGoingTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	FDreamCityId Light;
	for (int32 Link = Items.FirstLinks[Lamp]; Items.FirstLinks[Lamp] != INDEX_NONE && Link < Items.FirstLinks[Lamp] + Items.LinkCounts[Lamp]; ++Link)
	{
		const FDreamCityPoint* Point = Data->Points.FindByPredicate([&](const FDreamCityPoint& Each) { return Each.Id == Items.Links[Link]; });
		Light = Point && Point->HasTag(DreamCity::PointTags::Light) ? Point->Id : Light;
	}
	if (!TestTrue(TEXT("its light"), Light.IsValid()))
	{
		return false;
	}
	FTown Town(*Data);
	UDreamCityNightComponent* Night = Town.CityActor->Night;
	const FDreamCityId Piece = Items.Pieces[Lamp];
	// Knocked, and a moment on, falling still: nothing of it kept yet, its light out.
	TestTrue(TEXT("knocked at 15 m/s"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1500.0, 0.0)));
	Town.Tick(0.2);
	TestTrue(TEXT("going still"), Town.Interaction->NumPromoted() == 1 && !Town.Interaction->PieceStateOf(*Data, Piece));
	TestTrue(TEXT("out as it goes"), Night->IsPointOff(Light));
	// Put back as it falls: no body of its own, standing where it was baked, lit, and no more off for it to be sat at or used.
	TestTrue(TEXT("put back as it falls"), Town.Interaction->RestorePiece(*Data, Piece));
	TestEqual(TEXT("no body of its own"), Town.Interaction->NumPromoted(), 0);
	TestFalse(TEXT("its original shown"), Town.IsHidden(*Data, Piece));
	TestFalse(TEXT("lit again"), Night->IsPointOff(Light));
	Town.Tick(1.0);
	TestTrue(TEXT("and stays so"), Town.Interaction->NumPromoted() == 0 && !Town.Interaction->PieceStateOf(*Data, Piece) && !Night->IsPointOff(Light));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractFrameLengthTest, "DreamCity.Interact.Moving.ALampHitAsHardKnocksOverAtAnyFrameLength",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractFrameLengthTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	// A street lamp's: tipped over by what drives into it at 30 km/h or more.
	FDreamCityKitReact& React = Data->Interaction.Templates[Data->Interaction.Items.Templates[Lamp]].Interaction.React;
	React.Knock = EDreamCityPieceReaction::Tip;
	React.Mass = 250.0;
	React.Speed = 30.0 * 100000.0 / 3600.0;
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Lamp];
	const FBox Lit = DreamCity::Interaction::WorldBox(Data->Interaction, Lamp);
	// A heavy box a car's length driven into it at 90 km/h, its middle 80 cm up: what it is going as it leaves the lamp, its
	// bounce, is the frame's to say; the lamp goes over all the same, standing as it was baked or made ready for it.
	for (const bool bReady : { false, true })
	{
		for (const float Step : { 1.0f / 120.0f, 1.0f / 60.0f, 1.0f / 30.0f, 1.0f / 15.0f })
		{
			// Played: a body made ready is an actor of its own, told of its hits only in a world whose actors are begun.
			FTown Town(*Data, /*bPlayed*/ true);
			// Over what else stands by the street, its middle 3 m up: the first thing in its way, top to bottom, the lamp.
			// Made ready: from far enough off that half a second's way, as a car's, reaches the lamp before the box does.
			const FVector Start(Lit.Max.X + (bReady ? 1500.0 : 300.0), Lit.GetCenter().Y, Lit.Min.Z + 300.0);
			const FVector Going(-2500.0, 0.0, 0.0);
			bool bAhead = true;
			for (const double Up : { -55.0, 0.0, 55.0 })
			{
				FHitResult Ahead;
				const UDreamCityData* AheadCity = nullptr;
				FDreamCityId AheadPiece;
				const FVector From = Start + FVector(0.0, 0.0, Up);
				bAhead &= Town.World.Get().LineTraceSingleByChannel(Ahead, From, From + Going.GetSafeNormal() * 2000.0, ECC_WorldDynamic)
					&& Town.Interaction->ResolveHit(Ahead, AheadCity, AheadPiece) && AheadPiece == Piece;
			}
			if (!TestTrue(TEXT("the lamp the first thing in the box's way"), bAhead))
			{
				return false;
			}
			AStaticMeshActor* Thrown = Town.Throw(Start, Going);
			UStaticMeshComponent* Mesh = Thrown->GetStaticMeshComponent();
			bool bWasReady = false;
			for (float Done = 0.0f; Done < 1.2f; Done += Step)
			{
				if (bReady)
				{
					// Said among the city's movers where it is each frame, as a car of its traffic is: the lamp ahead made ready, a
					// body still, before it is hit.
					FDreamCityMover Coming;
					Coming.Actor = Thrown;
					Coming.Ground = FTransform(FVector(Thrown->GetActorLocation().X, Thrown->GetActorLocation().Y, Lit.Min.Z));
					Coming.HalfSize = FVector(190.0, 15.0, 60.0);
					Coming.Velocity = Mesh->GetPhysicsLinearVelocity();
					Town.Agents->SetMovers(Thrown, { Coming });
				}
				const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
				bWasReady |= Body && Body->IsTakenUp() && !Body->IsLoose();
				Town.World.Tick(Step);
			}
			const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
			const FString Case = FString::Printf(TEXT("%s, a frame of 1/%.0f s"), bReady ? TEXT("made ready") : TEXT("as baked"), 1.0f / Step);
			if (bReady)
			{
				TestTrue(FString::Printf(TEXT("%s: made ready before it is hit"), *Case), bWasReady);
			}
			TestTrue(FString::Printf(TEXT("%s: knocked over, going"), *Case), Body && Body->IsLoose() && Town.Told.Contains(DreamCity::Tags::PieceKnocked));
			Town.Agents->SetMovers(Thrown, {});
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractStreamedTest, "DreamCity.Interact.Moving.PiecesWhoseBodiesWereMadeOnAnotherThreadAreHeardHitAllTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractStreamedTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	FDreamCityKitReact& React = Data->Interaction.Templates[Data->Interaction.Items.Templates[Lamp]].Interaction.React;
	React.Knock = EDreamCityPieceReaction::Tip;
	React.Speed = 30.0 * 100000.0 / 3600.0;
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Lamp];
	const FBox Lit = DreamCity::Interaction::WorldBox(Data->Interaction, Lamp);
	const FVector Start(Lit.Max.X + 300.0, Lit.GetCenter().Y, Lit.Min.Z + 300.0);
	const FVector Going(-2500.0, 0.0, 0.0);
	FTown Town(*Data);
	UInstancedStaticMeshComponent* Drawn = nullptr;
	int32 Instance = INDEX_NONE;
	FPhysScene* Scene = Town.World.Get().GetPhysicsScene();
	if (!TestTrue(TEXT("the lamp drawn among the pieces that move, colliding"), Scene && Town.Interaction->FindDrawn(*Data, Piece, Drawn, Instance) && Drawn->IsPhysicsStateCreated()))
	{
		return false;
	}
	// Its cell streamed in, its bodies made on another thread: registered by the engine for none of its hits.
	Scene->UnRegisterForCollisionEvents(Drawn);
	AStaticMeshActor* First = Town.Throw(Start, Going);
	Town.Tick(0.3);
	TestFalse(TEXT("unregistered, a hit on it unheard"), Town.Told.Contains(DreamCity::Tags::PieceKnocked));
	First->Destroy();
	Town.Tick(0.1);
	// Its bodies made, as the engine says at the end of making them on another thread: heard again, and knocked over.
	Drawn->OnComponentPhysicsStateChanged.Broadcast(Drawn, EComponentPhysicsStateChange::Created);
	Town.Throw(Start, Going);
	Town.Tick(0.3);
	const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	TestTrue(TEXT("its bodies made: hit, heard and knocked over"), Body && Body->IsLoose() && Town.Told.Contains(DreamCity::Tags::PieceKnocked));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractGroupHeardTest, "DreamCity.Interact.Moving.APieceTakenUpLeavesTheOthersDrawnWithItHeardHit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractGroupHeardTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp and a bench of the town's"), Lamp != INDEX_NONE && Bench != INDEX_NONE))
	{
		return false;
	}
	FDreamCityKitReact& React = Data->Interaction.Templates[Data->Interaction.Items.Templates[Lamp]].Interaction.React;
	React.Knock = EDreamCityPieceReaction::Tip;
	React.Speed = 30.0 * 100000.0 / 3600.0;
	const FDreamCityId LampPiece = Data->Interaction.Items.Pieces[Lamp];
	const FDreamCityId BenchPiece = Data->Interaction.Items.Pieces[Bench];
	const FBox Lit = DreamCity::Interaction::WorldBox(Data->Interaction, Lamp);
	FTown Town(*Data);
	UInstancedStaticMeshComponent* LampDrawn = nullptr;
	UInstancedStaticMeshComponent* BenchDrawn = nullptr;
	int32 Instance = INDEX_NONE;
	if (!TestTrue(TEXT("the two drawn by one group of pieces that move"), Town.Interaction->FindDrawn(*Data, LampPiece, LampDrawn, Instance)
		&& Town.Interaction->FindDrawn(*Data, BenchPiece, BenchDrawn, Instance) && LampDrawn == BenchDrawn))
	{
		return false;
	}
	// The bench knocked over, given a body: its instance in the group drawn as nothing, its body let go by the engine.
	TestTrue(TEXT("the bench knocked over"), Town.Interaction->Knock(*Data, BenchPiece, FVector(0.0, 1500.0, 0.0)) && Town.IsHidden(*Data, BenchPiece));
	// The lamp drawn with it hit hard: heard all the same, and knocked over.
	Town.Throw(FVector(Lit.Max.X + 300.0, Lit.GetCenter().Y, Lit.Min.Z + 300.0), FVector(-2500.0, 0.0, 0.0));
	Town.Tick(0.3);
	const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, LampPiece);
	TestTrue(TEXT("the lamp hit, heard and knocked over"), Body && Body->IsLoose());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractMassTest, "DreamCity.Interact.Moving.ALightThingKnocksOverNoHeavyLampAndACarSetsItGoingSlowerThanItCame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractMassTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	// A street lamp's: 250 kg, tipped over by what drives into it at 30 km/h or more.
	FDreamCityKitReact& React = Data->Interaction.Templates[Data->Interaction.Items.Templates[Lamp]].Interaction.React;
	React.Knock = EDreamCityPieceReaction::Tip;
	React.Mass = 250.0;
	React.Speed = 30.0 * 100000.0 / 3600.0;
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Lamp];
	FTown Town(*Data);
	// A 5 kg box at 54 km/h: of it the lamp feels 2 * 5 / 255 -- 21 cm/s.
	TestFalse(TEXT("a light thing, however fast, knocks it over not"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1500.0, 0.0), nullptr, 5.0));
	TestEqual(TEXT("no body of its own"), Town.Interaction->NumPromoted(), 0);
	// A car of 1400 kg at the same: all of it felt, and the two going on together, the lamp at 1400 / 1650 of it.
	TestTrue(TEXT("a car knocks it over"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1500.0, 0.0), nullptr, 1400.0));
	const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
	const double Going = Body && Body->Body ? Body->Body->GetPhysicsLinearVelocity().Size2D() : 0.0;
	TestTrue(FString::Printf(TEXT("set going slower than the car came: %.0f cm/s"), Going), FMath::IsNearlyEqual(Going, 1500.0 * 1400.0 / 1650.0, 5.0));
	// Of no mass said, as before: as fast as it came.
	TestTrue(TEXT("put back"), Town.Interaction->RestorePiece(*Data, Piece));
	TestTrue(TEXT("of no mass said, knocked over"), Town.Interaction->Knock(*Data, Piece, FVector(0.0, 1500.0, 0.0)));
	Body = Town.Interaction->FindPromoted(*Data, Piece);
	const double AsFast = Body && Body->Body ? Body->Body->GetPhysicsLinearVelocity().Size2D() : 0.0;
	TestTrue(FString::Printf(TEXT("and set going as fast as it came: %.0f cm/s"), AsFast), FMath::IsNearlyEqual(AsFast, 1500.0, 5.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractFlungTest, "DreamCity.Interact.Moving.ALampHitByAThrownBoxGoesNoFasterThanTheBoxCame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractFlungTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp of the town's"), Lamp != INDEX_NONE))
	{
		return false;
	}
	FDreamCityKitReact& React = Data->Interaction.Templates[Data->Interaction.Items.Templates[Lamp]].Interaction.React;
	React.Knock = EDreamCityPieceReaction::Tip;
	React.Mass = 250.0;
	React.Speed = 30.0 * 100000.0 / 3600.0;
	const FDreamCityId Piece = Data->Interaction.Items.Pieces[Lamp];
	const FBox Lit = DreamCity::Interaction::WorldBox(Data->Interaction, Lamp);
	// A heavy box -- what a car does without one -- thrown into it at 40 km/h, at frames long enough that the solver pushes
	// the two apart hard: what the hit's impulse says it came at may be far more than it ever went.
	constexpr double Came = 40.0 * 100000.0 / 3600.0;
	for (const float Step : { 1.0f / 60.0f, 1.0f / 15.0f })
	{
		FTown Town(*Data, /*bPlayed*/ true);
		Town.Throw(FVector(Lit.Max.X + 300.0, Lit.GetCenter().Y, Lit.Min.Z + 300.0), FVector(-Came, 0.0, 0.0));
		// How fast it was set going: the first frame it goes, before it tips over its foot.
		double SetAt = 0.0;
		bool bKnocked = false;
		for (float Done = 0.0f; Done < 1.5f; Done += Step)
		{
			Town.World.Tick(Step);
			const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, Piece);
			if (!bKnocked && Body && Body->IsLoose() && Body->Body)
			{
				bKnocked = true;
				SetAt = Body->Body->GetPhysicsLinearVelocity().Size2D();
			}
		}
		const FString Case = FString::Printf(TEXT("a frame of 1/%.0f s"), 1.0f / Step);
		TestTrue(FString::Printf(TEXT("%s: knocked over"), *Case), bKnocked);
		TestTrue(FString::Printf(TEXT("%s: set going at most as fast as the box came, %.0f cm/s"), *Case, SetAt), SetAt <= Came * 1.05);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractMovedHeardTest, "DreamCity.Interact.Moving.APiecePutBackLeavesTheOthersMovedWithItHeardHit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractMovedHeardTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	const int32 Lamp = Data ? FirstOf(*Data, TEXT("Lamp")) : INDEX_NONE;
	const int32 Bench = Data ? FirstOf(*Data, TEXT("Bench")) : INDEX_NONE;
	if (!TestTrue(TEXT("a lamp and a bench of the town's"), Lamp != INDEX_NONE && Bench != INDEX_NONE))
	{
		return false;
	}
	FDreamCityKitReact& React = Data->Interaction.Templates[Data->Interaction.Items.Templates[Lamp]].Interaction.React;
	React.Knock = EDreamCityPieceReaction::Tip;
	React.Speed = 30.0 * 100000.0 / 3600.0;
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	const FDreamCityId LampPiece = Items.Pieces[Lamp];
	const FDreamCityId BenchPiece = Items.Pieces[Bench];
	const FBox Lit = DreamCity::Interaction::WorldBox(Data->Interaction, Lamp);
	FTown Town(*Data);
	// The bench, then the lamp, moved where they stand: drawn by the interaction's one group of pieces drawn moved.
	for (const int32 Item : { Bench, Lamp })
	{
		FDreamCityPieceState Moved;
		Moved.Where = EDreamCityPieceWhere::Moved;
		Moved.Transform = Items.TransformOf(Item);
		Moved.Restore = EDreamCityPieceRestore::Round;
		Town.Interaction->SetPieceState(*Data, Items.Pieces[Item], Moved);
	}
	UInstancedStaticMeshComponent* LampDrawn = nullptr;
	UInstancedStaticMeshComponent* BenchDrawn = nullptr;
	int32 Instance = INDEX_NONE;
	if (!TestTrue(TEXT("the two drawn moved by one group"), Town.Interaction->FindDrawn(*Data, LampPiece, LampDrawn, Instance)
		&& Town.Interaction->FindDrawn(*Data, BenchPiece, BenchDrawn, Instance) && LampDrawn == BenchDrawn && LampDrawn->GetInstanceCount() >= 2))
	{
		return false;
	}
	// The bench put back: its instance taken out of the group, the engine letting go of its body.
	TestTrue(TEXT("the bench put back"), Town.Interaction->RestorePiece(*Data, BenchPiece));
	Town.Tick(0.1);
	// The lamp drawn with it hit hard: heard all the same, and knocked over.
	Town.Throw(FVector(Lit.Max.X + 300.0, Lit.GetCenter().Y, Lit.Min.Z + 300.0), FVector(-2500.0, 0.0, 0.0));
	Town.Tick(0.3);
	const ADreamCityPieceActor* Body = Town.Interaction->FindPromoted(*Data, LampPiece);
	TestTrue(TEXT("the lamp hit, heard and knocked over"), Body && Body->IsLoose() && Town.Told.Contains(DreamCity::Tags::PieceKnocked));
	return true;
}
}

#endif

