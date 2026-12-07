// Copyright DreamMoon. All Rights Reserved.

// A city's blockades' props shown while their blockade is closed and hidden while it is open (City.md, Regions;
// DreamCityBlockadeProps.h): as the world's region state says and tells, withheld from being drawn and hit, not changed -- no
// state of theirs kept or counted; a station's flaps left alone; a piece another has hidden left to it; one moved put back as
// it is withheld; withheld through a new round.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityBlockadeProps.h"
#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "DreamCityId.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityPieceStates.h"
#include "DreamCityRegions.h"
#include "DreamCityRegionState.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBlockadePropsTests
{
	/** A region state keeping closed the blockades it is told, every region open. */
	class FShut final : public IDreamCityRegionState
	{
	public:
		TSet<FDreamCityId> Closed;

		virtual bool IsRegionOpen(FName Region) const override
		{
			return true;
		}

		virtual uint32 GetRegionsVersion() const override
		{
			return 0;
		}

		virtual bool IsBlockadeClosed(const FDreamCityId& Blockade) const override
		{
			return Closed.Contains(Blockade);
		}
	};

	/** Whether Piece's instance is hidden where its cell is drawn now. */
	bool IsHidden(UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const FDreamCityId& Piece)
	{
		UInstancedStaticMeshComponent* Component = nullptr;
		int32 Instance = INDEX_NONE;
		FTransform Drawn;
		return Interaction.FindDrawn(City, Piece, Component, Instance) && Component->GetInstanceTransform(Instance, Drawn, true) && Drawn.GetScale3D().IsNearlyZero();
	}

	/** Whether Piece is withheld by the blockades' props: no state of its own for it, none of the city's counted. */
	bool HiddenByProps(const UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const FDreamCityId& Piece)
	{
		return Interaction.IsPieceWithheld(City, Piece) && !Interaction.PieceStateOf(City, Piece);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlockadePropsTest, "DreamCity.Interact.Blockades.APropIsShownWhileItsBlockadeIsClosedAndHiddenWhileItIsOpen",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlockadePropsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityBlockadePropsTests;
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, /*bBoxes*/ true));
	if (!Data)
	{
		return false;
	}
	// Three of the town's street pieces that stand still: the first a road's barrier, the second a station's board, each owned
	// by its blockade as the bake owns what a blockade's profile dresses it with; the third the station's flap, of its lot.
	const TSet<FDreamCityId> Moving = DreamCity::Drawn::MovingPieces(Data->Interaction);
	TArray<TPair<int32, int32>> Still;
	for (int32 Group = 0; Group < Data->StreetPieces.Num() && Still.Num() < 3; ++Group)
	{
		const FDreamCityInstanceGroup& Each = Data->StreetPieces[Group];
		for (int32 Index = 0; Index < Each.Instances.Num() && Index < Each.Lots.Num() && Still.Num() < 3; ++Index)
		{
			if (!Moving.Contains(Each.Instances[Index]))
			{
				Still.Add({ Group, Index });
			}
		}
	}
	if (!TestEqual(TEXT("three still street pieces"), Still.Num(), 3))
	{
		return false;
	}
	const auto PieceAt = [&Data](const TPair<int32, int32>& At) { return Data->StreetPieces[At.Key].Instances[At.Value]; };
	const FDreamCityId Barrier = PieceAt(Still[0]);
	const FDreamCityId Board = PieceAt(Still[1]);
	const FDreamCityId Flap = PieceAt(Still[2]);
	FDreamCityBlockade Road;
	Road.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("road")).Build();
	Road.Kind = EDreamCityBlockadeKind::Road;
	Road.Pieces = { Barrier };
	FDreamCityBlockade Gates;
	Gates.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("gates")).Build();
	Gates.Kind = EDreamCityBlockadeKind::Gate;
	Gates.Pieces = { Flap, Board };
	Data->Blockades = { Road, Gates };
	Data->StreetPieces[Still[0].Key].Lots[Still[0].Value] = Road.Id;
	Data->StreetPieces[Still[1].Key].Lots[Still[1].Value] = Gates.Id;

	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityBlockadePropsSubsystem* Props = UDreamCityBlockadePropsSubsystem::Get(&World.Get());
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's interaction"), Interaction) || !TestNotNull(TEXT("the blockades' props"), Props) || !TestNotNull(TEXT("the world's agents"), Agents))
	{
		return false;
	}
	// What each piece's share of its lot's collision was last told.
	TMap<FDreamCityId, bool> Colliding;
	DreamCity::Drawn::SetPieceCollisionHook([&Colliding](const UDreamCityData&, const FDreamCityId& Piece, const bool bOn)
	{
		Colliding.Add(Piece, bOn);
		return true;
	});
	ON_SCOPE_EXIT
	{
		DreamCity::Drawn::SetPieceCollisionHook(nullptr);
	};
	const auto Collides = [&Colliding](const FDreamCityId& Piece) { return !Colliding.Contains(Piece) || Colliding[Piece]; };
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	CityActor->Redraw();
	World.Tick(0.02f);
	const TMap<FDreamCityId, TArray<FDreamCityId>>& Owned = Props->PropsOf(*Data);
	TestTrue(TEXT("the barrier the road's prop"), Owned.Contains(Road.Id) && Owned[Road.Id] == TArray<FDreamCityId>{ Barrier });
	TestTrue(TEXT("the board the gates' prop, not their flap"), Owned.Contains(Gates.Id) && Owned[Gates.Id] == TArray<FDreamCityId>{ Board });

	// Both closed: every prop shown.
	FShut Shut;
	Shut.Closed = { Road.Id, Gates.Id };
	DreamCity::Regions::SetState(World.Get(), &Shut);
	ON_SCOPE_EXIT
	{
		DreamCity::Regions::SetState(World.Get(), nullptr);
	};
	TestFalse(TEXT("closed, the barrier shown"), IsHidden(*Interaction, *Data, Barrier));
	TestFalse(TEXT("closed, the board shown"), IsHidden(*Interaction, *Data, Board));

	// The gates open: their board hidden, their flap left alone; the road's barrier shown still.
	Shut.Closed = { Road.Id };
	DreamCity::Regions::TellChanged(World.Get());
	TestTrue(TEXT("open, the board hidden"), HiddenByProps(*Interaction, *Data, Board) && IsHidden(*Interaction, *Data, Board));
	TestFalse(TEXT("open, the board to hit no more"), Collides(Board));
	const FDreamCityPieceStates* States = Interaction->PieceStatesOf(*Data);
	TestTrue(TEXT("open, no piece changed for it"), !States || States->Num() == 0);
	TestEqual(TEXT("open, one withheld"), Interaction->NumWithheld(*Data), 1);
	TestNull(TEXT("the flap left alone"), Interaction->PieceStateOf(*Data, Flap));
	TestFalse(TEXT("the barrier shown still"), IsHidden(*Interaction, *Data, Barrier));

	// Its cell drawn again: hidden again in it.
	CityActor->Redraw();
	World.Tick(0.02f);
	TestTrue(TEXT("drawn again, the board hidden still"), HiddenByProps(*Interaction, *Data, Board) && IsHidden(*Interaction, *Data, Board));
	TestFalse(TEXT("drawn again, the board to hit no more still"), Collides(Board));

	// The barrier hidden by another while its road is closed; the road open and closed again: left to it, hidden still.
	static const FName Room(TEXT("Room.1"));
	TestTrue(TEXT("hidden by another"), Interaction->HidePiece(*Data, Barrier, Room));
	Shut.Closed.Reset();
	DreamCity::Regions::TellChanged(World.Get());
	Shut.Closed = { Road.Id };
	DreamCity::Regions::TellChanged(World.Get());
	const FDreamCityPieceState* Kept = Interaction->PieceStateOf(*Data, Barrier);
	TestTrue(TEXT("another's hidden piece left to it"), Kept && Kept->Where == EDreamCityPieceWhere::Hidden && Kept->Owner == Room);
	TestTrue(TEXT("hidden by it still"), IsHidden(*Interaction, *Data, Barrier));
	Interaction->RestoreOwned(Room);
	TestFalse(TEXT("put back by its owner, shown"), IsHidden(*Interaction, *Data, Barrier));
	TestTrue(TEXT("put back by its owner, there to hit"), Collides(Barrier));

	// Hidden by another, the road opened, put back by its owner while the road is open: withheld still, hidden; shown as the
	// road closes, where it was baked.
	UInstancedStaticMeshComponent* Component = nullptr;
	int32 Instance = INDEX_NONE;
	FTransform Baked;
	TestTrue(TEXT("the barrier drawn"), Interaction->FindDrawn(*Data, Barrier, Component, Instance) && Component->GetInstanceTransform(Instance, Baked, true));
	TestTrue(TEXT("hidden by another again"), Interaction->HidePiece(*Data, Barrier, Room));
	Shut.Closed.Reset();
	DreamCity::Regions::TellChanged(World.Get());
	Interaction->RestoreOwned(Room);
	TestTrue(TEXT("put back by its owner as the road is open, withheld still"), HiddenByProps(*Interaction, *Data, Barrier) && IsHidden(*Interaction, *Data, Barrier));
	TestFalse(TEXT("withheld still, to hit no more"), Collides(Barrier));
	Shut.Closed = { Road.Id };
	DreamCity::Regions::TellChanged(World.Get());
	FTransform Shown;
	TestTrue(TEXT("the road closed, shown where it was baked"), Interaction->FindDrawn(*Data, Barrier, Component, Instance)
		&& Component->GetInstanceTransform(Instance, Shown, true) && Shown.Equals(Baked, 0.01));
	TestTrue(TEXT("the road closed, there to hit"), Collides(Barrier));

	// Moved by somebody while its road is closed, the road opened: put back as it was baked as it goes, nothing of it kept.
	FDreamCityPieceState Pushed;
	Pushed.Where = EDreamCityPieceWhere::Moved;
	Pushed.Transform = Baked * FTransform(FVector(80.0, 0.0, 0.0));
	Interaction->SetPieceState(*Data, Barrier, Pushed);
	TestTrue(TEXT("moved"), IsHidden(*Interaction, *Data, Barrier));
	Shut.Closed.Reset();
	DreamCity::Regions::TellChanged(World.Get());
	TestTrue(TEXT("the road opened, the moved barrier withheld, nothing of it kept"), HiddenByProps(*Interaction, *Data, Barrier) && IsHidden(*Interaction, *Data, Barrier));
	Shut.Closed = { Road.Id };
	DreamCity::Regions::TellChanged(World.Get());
	TestTrue(TEXT("the road closed, shown where it was baked"), Interaction->FindDrawn(*Data, Barrier, Component, Instance)
		&& Component->GetInstanceTransform(Instance, Shown, true) && Shown.Equals(Baked, 0.01));

	// A new round puts every piece back: the board withheld through it.
	Agents->ResetRound();
	World.Tick(0.02f);
	TestTrue(TEXT("hidden through a new round"), HiddenByProps(*Interaction, *Data, Board) && IsHidden(*Interaction, *Data, Board));

	// Hidden as a state of its own by what hid props before, as a save from then may have it: let go of, withheld.
	TestTrue(TEXT("hidden as it once was"), Interaction->HidePiece(*Data, Board, UDreamCityBlockadePropsSubsystem::Owner));
	Props->Refresh();
	TestTrue(TEXT("let go of, withheld"), HiddenByProps(*Interaction, *Data, Board) && IsHidden(*Interaction, *Data, Board));

	// Closed again: shown. No state at all, every blockade open: every prop hidden.
	Shut.Closed = { Road.Id, Gates.Id };
	DreamCity::Regions::TellChanged(World.Get());
	TestFalse(TEXT("closed again, the board shown"), IsHidden(*Interaction, *Data, Board));
	TestTrue(TEXT("closed again, the board there to hit"), Collides(Board));
	TestNull(TEXT("as it was baked, nothing of it kept"), Interaction->PieceStateOf(*Data, Board));
	TestFalse(TEXT("closed again, withheld no more"), Interaction->IsPieceWithheld(*Data, Board));
	DreamCity::Regions::SetState(World.Get(), nullptr);
	TestTrue(TEXT("no state, the barrier hidden"), HiddenByProps(*Interaction, *Data, Barrier));
	TestTrue(TEXT("no state, the board hidden"), HiddenByProps(*Interaction, *Data, Board));
	TestNull(TEXT("no state, the flap left alone"), Interaction->PieceStateOf(*Data, Flap));
	return true;
}

#endif
