// Copyright DreamMoon. All Rights Reserved.

// A city's blockades' props shown while their blockade is closed and hidden while it is open (City.md, Regions;
// DreamCityBlockadeProps.h): as the world's region state says and tells; a station's flaps left alone; a piece another has
// hidden left to it; hidden again after a new round puts every piece back.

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

	/** Whether Piece is hidden by the blockades' props. */
	bool HiddenByProps(const UDreamCityInteractionSubsystem& Interaction, const UDreamCityData& City, const FDreamCityId& Piece)
	{
		const FDreamCityPieceState* State = Interaction.PieceStateOf(City, Piece);
		return State && State->Where == EDreamCityPieceWhere::Hidden && State->Owner == UDreamCityBlockadePropsSubsystem::Owner;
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
	TestNull(TEXT("the flap left alone"), Interaction->PieceStateOf(*Data, Flap));
	TestFalse(TEXT("the barrier shown still"), IsHidden(*Interaction, *Data, Barrier));

	// The barrier hidden by another while its road is closed; the road open and closed again: left to it, hidden still.
	static const FName Room(TEXT("Room.1"));
	TestTrue(TEXT("hidden by another"), Interaction->HidePiece(*Data, Barrier, Room));
	Shut.Closed.Reset();
	DreamCity::Regions::TellChanged(World.Get());
	Shut.Closed = { Road.Id };
	DreamCity::Regions::TellChanged(World.Get());
	const FDreamCityPieceState* Kept = Interaction->PieceStateOf(*Data, Barrier);
	TestTrue(TEXT("another's hidden piece left to it"), Kept && Kept->Where == EDreamCityPieceWhere::Hidden && Kept->Owner == Room);
	Interaction->RestoreOwned(Room);
	TestFalse(TEXT("put back by its owner, shown"), IsHidden(*Interaction, *Data, Barrier));

	// A new round puts every piece back: the board hidden again the frame after.
	Agents->ResetRound();
	World.Tick(0.02f);
	World.Tick(0.02f);
	TestTrue(TEXT("hidden again after a new round"), HiddenByProps(*Interaction, *Data, Board) && IsHidden(*Interaction, *Data, Board));

	// Closed again: shown. No state at all, every blockade open: every prop hidden.
	Shut.Closed = { Road.Id, Gates.Id };
	DreamCity::Regions::TellChanged(World.Get());
	TestFalse(TEXT("closed again, the board shown"), IsHidden(*Interaction, *Data, Board));
	TestNull(TEXT("as it was baked, nothing of it kept"), Interaction->PieceStateOf(*Data, Board));
	DreamCity::Regions::SetState(World.Get(), nullptr);
	TestTrue(TEXT("no state, the barrier hidden"), HiddenByProps(*Interaction, *Data, Barrier));
	TestTrue(TEXT("no state, the board hidden"), HiddenByProps(*Interaction, *Data, Board));
	TestNull(TEXT("no state, the flap left alone"), Interaction->PieceStateOf(*Data, Flap));
	return true;
}

#endif
