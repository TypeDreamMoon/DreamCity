// Copyright DreamMoon. All Rights Reserved.

// Zoning, on the twin towns (DreamCityCityFixture.h): lots take their district, height, grammar and reservation from
// it; the same definition gives the same city to the bit; and changing a height expression changes no identity.

#include "DreamCityCity.h"
#include "Fixtures/DreamCityCityFixture.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityTests
{
	using namespace DreamCityTests;

	FVector2D CentroidOf(const FDreamCityLot& Lot)
	{
		FVector2D Sum = FVector2D::ZeroVector;
		for (const FVector2D& Point : Lot.Polygon)
		{
			Sum += Point / Lot.Polygon.Num();
		}
		return Sum;
	}
}

using namespace DreamCityCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoningTest, "DreamCity.City.LotsTakeTheirDistrictsHeightGrammarAndReservation",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoningTest::RunTest(const FString& Parameters)
{
	const FDreamCityDefinition Definition = TwinTowns();
	const FDreamCityLayout City = DreamCity::BuildCity(Definition);
	TestFalse(TEXT("no errors"), City.HasErrors());
	const FDreamCityId Id = DreamCity::CityId(TEXT("Twin"));
	TArray<FDreamCityId> Districts;
	for (const FDreamCityDistrictRules& Rules : Definition.Districts)
	{
		Districts.Add(DreamCity::DistrictId(Id, Rules.Name));
	}

	TMap<int32, int32> Count;
	int32 Markets = 0;
	int32 Parks = 0;
	int32 Misplaced = 0;
	int32 OutOfRange = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		const int32 District = Districts.IndexOfByKey(Lot.District);
		++Count.FindOrAdd(District);
		const FVector2D At = CentroidOf(Lot);
		const bool bReserved = Lot.Values.FindRef(DreamCity::LotValues::Reserved) == 1.0;
		const double Height = Lot.Values.FindRef(DreamCity::LotValues::Height);
		switch (District)
		{
		case OldDistrict:
			Misplaced += At.X < 20000 && At.Y > 15000 ? 0 : 1;
			OutOfRange += Height >= 600 && Height < 1000 ? 0 : 1;
			Markets += bReserved && Lot.Grammar == TEXT("Market") ? 1 : 0;
			Misplaced += bReserved || Lot.Grammar == TEXT("Kyoto") ? 0 : 1;
			break;
		case DenseDistrict:
		case SparseDistrict:
			Misplaced += At.X > 20000 && At.Y < 15000 ? 0 : 1;
			OutOfRange += District == DenseDistrict ? (Height >= 2000 && Height < 3000 ? 0 : 1) : (Height >= 800 && Height < 1200 ? 0 : 1);
			break;
		case NewDistrict:
			Misplaced += (At.X < 20000 && At.Y > 15000) || (At.X > 20000 && At.Y < 15000) ? 1 : 0;
			OutOfRange += Height >= 1200 && Height <= 4000 ? 0 : 1;
			Parks += bReserved && Lot.Grammar == TEXT("Park") ? 1 : 0;
			Misplaced += bReserved || Lot.Grammar == TEXT("NY_Tower") || Lot.Grammar == TEXT("Kyoto") ? 0 : 1;
			break;
		default:
			++Misplaced;
			break;
		}
	}
	TestTrue(FString::Printf(TEXT("lots in every district (old %d, dense %d, sparse %d, new %d)"), Count.FindRef(OldDistrict), Count.FindRef(DenseDistrict), Count.FindRef(SparseDistrict), Count.FindRef(NewDistrict)),
		Count.FindRef(OldDistrict) > 10 && Count.FindRef(DenseDistrict) > 0 && Count.FindRef(SparseDistrict) > 0 && Count.FindRef(NewDistrict) > 20);
	TestEqual(TEXT("no lot of the quarter itself: its patches are dense or sparse"), Count.FindRef(QuarterDistrict), 0);
	TestEqual(TEXT("every lot where and what its district says"), Misplaced, 0);
	TestEqual(TEXT("every height in its district's range"), OutOfRange, 0);
	TestEqual(TEXT("one market in the old town"), Markets, 1);
	TestTrue(FString::Printf(TEXT("parks in the new town (%d)"), Parks), Parks >= 1);

	DrawLayout(*this, TEXT("City_Twin"), City);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoningRepeatTest, "DreamCity.City.TheSameDefinitionGivesTheSameCityAndHeightsMoveNoIdentity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoningRepeatTest::RunTest(const FString& Parameters)
{
	const FDreamCityLayout First = DreamCity::BuildCity(TwinTowns());
	const FDreamCityLayout Again = DreamCity::BuildCity(TwinTowns());
	bool bSame = First.Lots.Num() == Again.Lots.Num();
	for (int32 Index = 0; bSame && Index < First.Lots.Num(); ++Index)
	{
		const FDreamCityLot& A = First.Lots[Index];
		const FDreamCityLot& B = Again.Lots[Index];
		bSame = A.Id == B.Id && A.Polygon == B.Polygon && A.Grammar == B.Grammar && A.Values.OrderIndependentCompareEqual(B.Values);
	}
	TestTrue(TEXT("twice the same city, to the bit"), bSame);

	// Taller new town: the same lots, by identity, only their heights move.
	const FDreamCityLayout Taller = DreamCity::BuildCity(TwinTowns(1500.0, 5000.0));
	bool bSameLots = First.Lots.Num() == Taller.Lots.Num();
	int32 Moved = 0;
	for (int32 Index = 0; bSameLots && Index < First.Lots.Num(); ++Index)
	{
		bSameLots = First.Lots[Index].Id == Taller.Lots[Index].Id && First.Lots[Index].Grammar == Taller.Lots[Index].Grammar;
		Moved += First.Lots[Index].Values.FindRef(DreamCity::LotValues::Height) != Taller.Lots[Index].Values.FindRef(DreamCity::LotValues::Height) ? 1 : 0;
	}
	TestTrue(TEXT("a height expression changes no lot"), bSameLots);
	TestTrue(FString::Printf(TEXT("only heights (%d moved)"), Moved), Moved > 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
