// Copyright DreamMoon. All Rights Reserved.

// A city's far view by a game's round (Far.md, Rounds): a building of pieces some of which stand in some rounds alone boxed for
// each set of rounds it stands the same in; its landmarks' pieces those of the round; and the far view drawing what stands in
// the round now, made again as the round changes.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFar.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarResident.h"
#include "DreamCityKit.h"
#include "DreamCityRounds.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarRoundsTests
{
	/** A lot 20 m square about Middle, on the ground. */
	FDreamCityLot SquareLot(const uint64 Id, const FVector2D& Middle)
	{
		FDreamCityLot Lot;
		Lot.Id = FDreamCityId(EDreamCityIdKind::Lot, Id);
		Lot.Polygon = { Middle + FVector2D(-1000.0, -1000.0), Middle + FVector2D(1000.0, -1000.0), Middle + FVector2D(1000.0, 1000.0), Middle + FVector2D(-1000.0, 1000.0) };
		Lot.BaseZ = 0.0;
		return Lot;
	}

	/** A group of pieces a metre square, High tall, standing in Rounds, one at each of At on Lot. */
	FDreamCityInstanceGroup Pieces(const FDreamCityId& Lot, const TArray<FVector>& At, const uint8 Rounds)
	{
		FDreamCityInstanceGroup Group;
		Group.Rounds = Rounds;
		for (const FVector& Each : At)
		{
			Group.Transforms.Add(FTransform(Each));
			Group.Lots.Add(Lot);
		}
		return Group;
	}

	const FDreamCityFarMass* MassOf(const TArray<FDreamCityFarMass>& Masses, const FDreamCityId& Lot, const uint8 Rounds)
	{
		return Masses.FindByPredicate([&Lot, Rounds](const FDreamCityFarMass& Mass) { return Mass.Lot == Lot && Mass.Rounds == Rounds; });
	}

	void Step(DreamCityTests::FPhysicsWorld& World, UDreamCityFarComponent& Far)
	{
		World.Tick(0.05f);
		Far.TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRoundsMassesTest, "DreamCity.Far.Rounds.ABuildingOfPiecesIsABoxForEachSetOfRoundsItStandsTheSameIn",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityFarRoundsMassesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityFarRoundsTests;
	namespace Rounds = DreamCity::Rounds;
	const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	City->Lots = { SquareLot(1, FVector2D(0.0, 0.0)), SquareLot(2, FVector2D(5000.0, 0.0)), SquareLot(3, FVector2D(10000.0, 0.0)) };
	const FDreamCityId A = City->Lots[0].Id;
	const FDreamCityId B = City->Lots[1].Id;
	const FDreamCityId C = City->Lots[2].Id;
	// A: a low building every round, a tower over it in the third alone; B: the low one alone; C: something in the first alone.
	City->Instances = {
		Pieces(A, { FVector(-500.0, 0.0, 0.0), FVector(500.0, 0.0, 0.0) }, Rounds::Every),
		Pieces(A, { FVector(0.0, 0.0, 0.0) }, Rounds::Bit(EDreamCityRound::R3)),
		Pieces(B, { FVector(5000.0, 0.0, 0.0) }, Rounds::Every),
		Pieces(C, { FVector(10000.0, 0.0, 0.0) }, Rounds::Bit(EDreamCityRound::R1)),
	};
	const TArray<FBox> MeshBoxes = {
		FBox(FVector(-50.0, -50.0, 0.0), FVector(50.0, 50.0, 1000.0)),
		FBox(FVector(-50.0, -50.0, 0.0), FVector(50.0, 50.0, 3000.0)),
		FBox(FVector(-50.0, -50.0, 0.0), FVector(50.0, 50.0, 1000.0)),
		FBox(FVector(-50.0, -50.0, 0.0), FVector(50.0, 50.0, 800.0)),
	};
	const TArray<FDreamCityFarMass> Masses = DreamCity::Far::MassesRoundPieces(*City, MeshBoxes, 0.0);
	TestEqual(TEXT("a box for each set of rounds each stands the same in"), Masses.Num(), 4);
	const uint8 NotThird = Rounds::Bit(EDreamCityRound::R1) | Rounds::Bit(EDreamCityRound::R2) | Rounds::Bit(EDreamCityRound::Final);
	const FDreamCityFarMass* Low = MassOf(Masses, A, NotThird);
	const FDreamCityFarMass* Tower = MassOf(Masses, A, Rounds::Bit(EDreamCityRound::R3));
	if (TestNotNull(TEXT("the low building in every round but the third"), Low) && TestNotNull(TEXT("the tower in the third"), Tower))
	{
		TestEqual(TEXT("the low one its height"), Low->Height, 1000.0f, 1.0f);
		TestEqual(TEXT("the tower its"), Tower->Height, 3000.0f, 1.0f);
	}
	TestNotNull(TEXT("a building the same every round, one box for every round"), MassOf(Masses, B, Rounds::Every));
	TestNotNull(TEXT("one standing in one round alone, a box for it alone"), MassOf(Masses, C, Rounds::Bit(EDreamCityRound::R1)));
	TestTrue(TEXT("some stand in some rounds alone"), DreamCity::Far::AnyByRound(Masses));
	TestFalse(TEXT("none, where all stand every round"), DreamCity::Far::AnyByRound(TArray<FDreamCityFarMass>({ *MassOf(Masses, B, Rounds::Every) })));
	// What stands in each round.
	const TArray<FDreamCityFarMass> Third = DreamCity::Far::MassesIn(Masses, EDreamCityRound::R3);
	TestEqual(TEXT("in the third: the tower and the low one beside it"), Third.Num(), 2);
	TestTrue(TEXT("the tower among them"), Third.ContainsByPredicate([&A](const FDreamCityFarMass& Mass) { return Mass.Lot == A && Mass.Height > 2000.0f; }));
	TestEqual(TEXT("in the first: the low ones and the one of the first"), DreamCity::Far::MassesIn(Masses, EDreamCityRound::R1).Num(), 3);
	TestEqual(TEXT("in the last: the low ones"), DreamCity::Far::MassesIn(Masses, EDreamCityRound::Final).Num(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRoundsResidentTest, "DreamCity.Far.Rounds.ALandmarksPiecesAreThoseOfTheRound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityFarRoundsResidentTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityFarRoundsTests;
	namespace Rounds = DreamCity::Rounds;
	const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	City->Lots = { SquareLot(1, FVector2D(0.0, 0.0)) };
	const FDreamCityId Lot = City->Lots[0].Id;
	FDreamCityFarMass& Tall = City->FarMasses.AddDefaulted_GetRef();
	Tall.Lot = Lot;
	Tall.Height = static_cast<float>(DreamCity::Far::LandmarkHeight + 1000.0);
	City->Instances = {
		Pieces(Lot, { FVector(-500.0, 0.0, 0.0), FVector(500.0, 0.0, 0.0) }, Rounds::Every),
		Pieces(Lot, { FVector(0.0, 0.0, 0.0) }, Rounds::Bit(EDreamCityRound::R2)),
	};
	const auto PiecesIn = [&City](const EDreamCityRound Round)
	{
		int32 Count = 0;
		for (const DreamCity::Far::FResidentPieces& Each : DreamCity::Far::ResidentOf(*City, 12800.0, DreamCity::Far::LandmarkHeight, Round).Pieces)
		{
			Count += Each.Indices.Num();
		}
		return Count;
	};
	TestEqual(TEXT("in the first, those of every round"), PiecesIn(EDreamCityRound::R1), 2);
	TestEqual(TEXT("in the second, the second's too"), PiecesIn(EDreamCityRound::R2), 3);
	TestEqual(TEXT("in the last, those of every round"), PiecesIn(EDreamCityRound::Final), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarRoundsComponentTest, "DreamCity.Far.Rounds.TheFarViewDrawsWhatStandsInTheRoundNowMadeAgainAsItChanges",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFarRoundsComponentTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityFarRoundsTests;
	namespace Rounds = DreamCity::Rounds;
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
	if (!Data || !TestTrue(TEXT("the town has three buildings or more"), Data->FarMasses.Num() > 2))
	{
		return false;
	}
	// Its first building standing in the third round alone, its second in every round but the third.
	Data->FarMasses[0].Rounds = Rounds::Bit(EDreamCityRound::R3);
	Data->FarMasses[1].Rounds = static_cast<uint8>(Rounds::All & ~Rounds::Bit(EDreamCityRound::R3));
	const int32 All = Data->FarMasses.Num();
	const FVector3f Third = Data->FarMasses[0].Base;
	const FVector3f NotThird = Data->FarMasses[1].Base;

	DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data.Get();
	UDreamCityFarComponent* Far = CityActor->Far;
	UDreamCityRoundSubsystem* RoundsNow = UDreamCityRoundSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the city's far view"), Far) || !TestNotNull(TEXT("the world's rounds"), RoundsNow))
	{
		return false;
	}
	for (int32 Index = 0; Index < 200 && Far->NumBoxes() == 0; ++Index)
	{
		Step(World, *Far);
	}
	TestEqual(TEXT("built for the first round"), static_cast<int32>(Far->GetBuiltRound()), static_cast<int32>(EDreamCityRound::R1));
	TestEqual(TEXT("each building standing in it a box, not the third's"), Far->NumBoxes(), All - 1);
	TestFalse(TEXT("the third's building not among them"), Far->GetMasses().ContainsByPredicate([&Third](const FDreamCityFarMass& Mass) { return Mass.Base == Third; }));

	RoundsNow->SetRound(EDreamCityRound::R3);
	for (int32 Index = 0; Index < 200 && (Far->GetBuiltRound() != EDreamCityRound::R3 || Far->NumBoxes() == 0); ++Index)
	{
		Step(World, *Far);
	}
	TestEqual(TEXT("made again for the third"), static_cast<int32>(Far->GetBuiltRound()), static_cast<int32>(EDreamCityRound::R3));
	TestEqual(TEXT("its building there, the second's gone"), Far->NumBoxes(), All - 1);
	TestTrue(TEXT("the third's building among them"), Far->GetMasses().ContainsByPredicate([&Third](const FDreamCityFarMass& Mass) { return Mass.Base == Third; }));
	TestFalse(TEXT("the second's not"), Far->GetMasses().ContainsByPredicate([&NotThird](const FDreamCityFarMass& Mass) { return Mass.Base == NotThird; }));

	RoundsNow->SetRound(EDreamCityRound::Final);
	for (int32 Index = 0; Index < 200 && (Far->GetBuiltRound() != EDreamCityRound::Final || Far->NumBoxes() == 0); ++Index)
	{
		Step(World, *Far);
	}
	TestEqual(TEXT("and for the last, as the first"), Far->NumBoxes(), All - 1);
	return true;
}

#endif
