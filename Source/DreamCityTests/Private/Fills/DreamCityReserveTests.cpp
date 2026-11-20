// Copyright DreamMoon. All Rights Reserved.

// Reserving blocks: the one castle goes to the best block and a tie to the smaller identity; shares come out at
// their share of the district; taking a block away moves only the cut-off; area limits hold; the seed decides; a block
// too big for a share is passed over, and a share of something has a block, the smallest, where each is too big.

#include "DreamCityReserve.h"
#include <limits>
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityReserveTests
{
	/** Count equal blocks, a hectare each, numbered from 1. */
	TArray<FDreamCityReserveCandidate> EqualBlocks(const int32 Count)
	{
		TArray<FDreamCityReserveCandidate> Blocks;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FDreamCityReserveCandidate& Block = Blocks.AddDefaulted_GetRef();
			Block.Block = FDreamCityId(EDreamCityIdKind::Face, 1000 + Index);
			Block.Area = 1e8;
		}
		return Blocks;
	}

	FDreamCityReservation Share(const TCHAR* Name, const double Value)
	{
		FDreamCityReservation Reservation;
		Reservation.Name = Name;
		Reservation.Share = Value;
		return Reservation;
	}

	FDreamCityReservation Count(const TCHAR* Name, const int32 Value)
	{
		FDreamCityReservation Reservation;
		Reservation.Name = Name;
		Reservation.Count = Value;
		return Reservation;
	}

	TSet<FDreamCityId> BlocksFor(const TArray<FDreamCityReserveCandidate>& Blocks, const TArray<FName>& Reserved, const FName Name)
	{
		TSet<FDreamCityId> Result;
		for (int32 Index = 0; Index < Blocks.Num(); ++Index)
		{
			if (Reserved[Index] == Name)
			{
				Result.Add(Blocks[Index].Block);
			}
		}
		return Result;
	}
}

using namespace DreamCityReserveTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReserveCountTest, "DreamCity.Reserve.OneOfAKindGoesToTheBestBlockATieToTheSmallerIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityReserveCountTest::RunTest(const FString& Parameters)
{
	// Castle by height, market by centrality: block 1002 and 1001 tie for the castle; the market's best is 1001.
	TArray<FDreamCityReserveCandidate> Blocks = EqualBlocks(5);
	const double Castle[] = { 3, 7, 7, 1, -std::numeric_limits<double>::infinity() };
	const double Market[] = { 2, 9, 5, 8, 4 };
	for (int32 Index = 0; Index < Blocks.Num(); ++Index)
	{
		Blocks[Index].Scores = { Castle[Index], Market[Index] };
	}
	const TArray<FName> Reserved = ReserveBlocks(Blocks, { Count(TEXT("Castle"), 1), Count(TEXT("Market"), 1) }, 1337);
	TestEqual(TEXT("the castle on the smaller of the two best"), Reserved[1], FName(TEXT("Castle")));
	TestEqual(TEXT("the market on the best block left"), Reserved[3], FName(TEXT("Market")));
	TestEqual(TEXT("nothing else"), BlocksFor(Blocks, Reserved, NAME_None).Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReserveShareTest, "DreamCity.Reserve.SharesComeOutAtTheirShareAndMoveOnlyAtTheCutOff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityReserveShareTest::RunTest(const FString& Parameters)
{
	TArray<FDreamCityReserveCandidate> Blocks = EqualBlocks(100);
	const TArray<FDreamCityReservation> Reservations = { Share(TEXT("Temple"), 0.12), Share(TEXT("Plaza"), 0.07) };
	const TArray<FName> Reserved = ReserveBlocks(Blocks, Reservations, 1337);
	const TSet<FDreamCityId> Temples = BlocksFor(Blocks, Reserved, TEXT("Temple"));
	TestEqual(TEXT("12% temples"), Temples.Num(), 12);
	TestEqual(TEXT("7% plazas"), BlocksFor(Blocks, Reserved, TEXT("Plaza")).Num(), 7);
	TestEqual(TEXT("the same every time"), ReserveBlocks(Blocks, Reservations, 1337), Reserved);
	const TSet<FDreamCityId> Reseeded = BlocksFor(Blocks, ReserveBlocks(Blocks, Reservations, 7), TEXT("Temple"));
	TestFalse(TEXT("another seed, another draw"), Reseeded.Num() == Temples.Num() && Reseeded.Includes(Temples));

	// Take away an ordinary block: the temples are the same ones, but for the last at the cut-off.
	const int32 Ordinary = Reserved.IndexOfByKey(NAME_None);
	TArray<FDreamCityReserveCandidate> Fewer = Blocks;
	Fewer.RemoveAt(Ordinary);
	const TSet<FDreamCityId> After = BlocksFor(Fewer, ReserveBlocks(Fewer, Reservations, 1337), TEXT("Temple"));
	TestTrue(FString::Printf(TEXT("%d of the %d temples stay, and no new one comes"), After.Num(), Temples.Num()), Temples.Includes(After) && After.Num() >= Temples.Num() - 1);

	// Area limits: no temple on a block over two hectares.
	for (int32 Index = 0; Index < 20; ++Index)
	{
		Blocks[Index].Area = 5e8;
	}
	TArray<FDreamCityReservation> Small = Reservations;
	Small[0].MaxArea = 2e8;
	const TArray<FName> Limited = ReserveBlocks(Blocks, Small, 1337);
	bool bSmall = true;
	for (int32 Index = 0; Index < 20; ++Index)
	{
		bSmall &= Limited[Index] != FName(TEXT("Temple"));
	}
	TestTrue(TEXT("no temple on a big block"), bSmall);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityReserveOvershootTest, "DreamCity.Reserve.AShareOfSomethingHasABlockThoughTheFirstDrawnCarriesItPast",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityReserveOvershootTest::RunTest(const FString& Parameters)
{
	// One block: 8% of the district is less than half of it, so the block carries the share further past than it was short --
	// yet a share of something has it; a share of nothing, not.
	const TArray<FDreamCityReserveCandidate> One = EqualBlocks(1);
	TestEqual(TEXT("one block and 8%: a plaza"), ReserveBlocks(One, { Share(TEXT("Plaza"), 0.08) }, 1337)[0], FName(TEXT("Plaza")));
	TestEqual(TEXT("one block and nothing: none"), ReserveBlocks(One, { Share(TEXT("Plaza"), 0.0) }, 1337)[0], FName());

	// Three blocks of five hectares and three of one: 8% of eighteen is a small one and no more. Whichever is drawn first, a big
	// one is passed over, not stopped at: one small block, every seed.
	TArray<FDreamCityReserveCandidate> Mixed = EqualBlocks(6);
	for (int32 Index = 0; Index < 3; ++Index)
	{
		Mixed[Index].Area = 5e8;
	}
	// 13% is two small ones and no more: a big one drawn before the second is passed over, not stopped at.
	for (const TPair<double, int32>& Asked : { TPair<double, int32>(0.08, 1), TPair<double, int32>(0.13, 2) })
	{
		int32 Wrong = 0;
		for (uint64 Seed = 1; Seed <= 20; ++Seed)
		{
			const TArray<FName> Reserved = ReserveBlocks(Mixed, { Share(TEXT("Plaza"), Asked.Key) }, Seed);
			int32 Big = 0;
			int32 Small = 0;
			for (int32 Index = 0; Index < Mixed.Num(); ++Index)
			{
				(Index < 3 ? Big : Small) += Reserved[Index] == FName(TEXT("Plaza")) ? 1 : 0;
			}
			Wrong += Big == 0 && Small == Asked.Value ? 0 : 1;
		}
		TestEqual(*FString::Printf(TEXT("%.0f%%: a big one passed over, %d small, every seed"), Asked.Key * 100.0, Asked.Value), Wrong, 0);
	}

	// Every block carrying it past: the one carrying it least far, the smallest.
	TArray<FDreamCityReserveCandidate> Large = EqualBlocks(3);
	Large[0].Area = 5e8;
	Large[1].Area = 3e8;
	Large[2].Area = 4e8;
	const TArray<FName> Least = ReserveBlocks(Large, { Share(TEXT("Plaza"), 0.08) }, 1337);
	TestTrue(TEXT("each too big: the smallest"), Least[1] == FName(TEXT("Plaza")) && Least[0].IsNone() && Least[2].IsNone());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
