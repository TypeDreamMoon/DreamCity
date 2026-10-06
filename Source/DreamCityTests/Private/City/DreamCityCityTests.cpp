// Copyright DreamMoon. All Rights Reserved.

// Zoning: a city of four districts on two levels. The old town is wherever the named old-town area is: organic
// lanes, low Kyoto houses and one market block. The south-east quarter is a patchwork whose patches are dense or
// sparse by the noise field, each with a grid of its own. Everything else is the new town: a grid, heights that
// drift with noise, a share of park. Lots take their district, height, grammar and reservation from it; the same
// definition gives the same city to the bit; and changing a height expression changes no identity.

#include "DreamCityCity.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCitySvg.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityTests
{
	using namespace DreamCityTests;

	enum EDistrict
	{
		OldDistrict,
		QuarterDistrict,
		DenseDistrict,
		SparseDistrict,
		NewDistrict,
	};

	FDreamCityRoadClass RoadClass(const TCHAR* Name, const double Width, const double Sidewalk, const int32 Rank, const double Corner)
	{
		FDreamCityRoadClass Class;
		Class.Name = Name;
		Class.Width = Width;
		Class.Sidewalk = Sidewalk;
		Class.Street.Rank = Rank;
		Class.Street.CornerRadius = Corner;
		return Class;
	}

	FDreamCityLotRules Lots(const double FrontageMin, const double FrontageMax, const double Depth)
	{
		FDreamCityLotRules Rules;
		Rules.FrontageMin = FrontageMin;
		Rules.FrontageMax = FrontageMax;
		Rules.MaxDepth = Depth;
		Rules.MinArea = 40.0 * 1.0e4;
		Rules.Angle = 2.0;
		return Rules;
	}

	/** 400 m by 300 m inside a boundary, quartered by two arterials. */
	FDreamCityDefinition TwinTowns(const double NewLow = 1200.0, const double NewHigh = 4000.0)
	{
		FDreamCityDefinition City;
		City.City = TEXT("Twin");
		City.Seed = 11;
		City.Roads.Add(MakeBoundary(TEXT("Edge"), { FVector2D(0, 0), FVector2D(400, 0), FVector2D(400, 300), FVector2D(0, 300) }));
		City.Roads.Add(MakeRoad(TEXT("Cross"), { FVector2D(-20, 150), FVector2D(420, 150) }, 18.0, 4.0, false, 0, TEXT("Arterial")));
		City.Roads.Add(MakeRoad(TEXT("Spine"), { FVector2D(200, -20), FVector2D(200, 320) }, 18.0, 4.0, false, 0, TEXT("Arterial")));
		City.Classes = { RoadClass(TEXT("Arterial"), 1800, 400, 3, 900), RoadClass(TEXT("Local"), 900, 250, 2, 600), RoadClass(TEXT("Lane"), 600, 150, 1, 300) };
		City.Areas.Add(TEXT("OldTown"), { FVector2D(0, 15000), FVector2D(20000, 15000), FVector2D(20000, 30000), FVector2D(0, 30000) });

		FDreamCityExprBuilder Build(City.Expressions);
		City.Districts.SetNum(5);

		FDreamCityDistrictRules& OldTown = City.Districts[OldDistrict];
		OldTown.Name = TEXT("Old");
		OldTown.Where = Build.Named(EDreamCityExprOp::Inside, TEXT("OldTown"));
		OldTown.Fill.Kind = EDreamCityFillKind::Organic;
		OldTown.Fill.Organic.Spacing = 3500;
		OldTown.Fill.Organic.Drop = 0.15;
		OldTown.Fill.Organic.Class = TEXT("Lane");
		OldTown.Lots = Lots(600, 1000, 1800);
		OldTown.Height = Build.Range(600, 1000);
		OldTown.Grammars = { { TEXT("Kyoto"), 1.0 } };
		FDreamCityReservation Market;
		Market.Name = TEXT("Market");
		Market.Count = 1;
		OldTown.Reserve = { Market };
		OldTown.ReserveScores = { Build.Named(EDreamCityExprOp::BlockValue, TEXT("area")) };

		FDreamCityDistrictRules& QuarterRules = City.Districts[QuarterDistrict];
		QuarterRules.Name = TEXT("Quarter");
		QuarterRules.Where = Build.Op(EDreamCityExprOp::And,
			Build.Op(EDreamCityExprOp::Greater, Build.Named(EDreamCityExprOp::BlockValue, TEXT("x")), Build.Constant(20000)),
			Build.Op(EDreamCityExprOp::Less, Build.Named(EDreamCityExprOp::BlockValue, TEXT("y")), Build.Constant(15000)));
		QuarterRules.Fill.Kind = EDreamCityFillKind::Patchwork;
		QuarterRules.Fill.Patchwork.Spacing = 8000;
		QuarterRules.Fill.Patchwork.Class = TEXT("Local");
		QuarterRules.PatchDistricts = { DenseDistrict, SparseDistrict };
		QuarterRules.Lots = Lots(1000, 1600, 2500);

		FDreamCityDistrictRules& DenseRules = City.Districts[DenseDistrict];
		DenseRules.Name = TEXT("Dense");
		DenseRules.Where = Build.Op(EDreamCityExprOp::Greater, Build.Noise(12000), Build.Constant(0.5));
		DenseRules.Fill.Kind = EDreamCityFillKind::Grid;
		DenseRules.Fill.Grid.Cell = FVector2D(4000, 3000);
		DenseRules.Fill.Grid.Class = TEXT("Lane");
		DenseRules.Lots = Lots(800, 1200, 2000);
		DenseRules.Height = Build.Range(2000, 3000);
		DenseRules.Grammars = { { TEXT("NY_Tower"), 1.0 } };

		FDreamCityDistrictRules& SparseRules = City.Districts[SparseDistrict];
		SparseRules.Name = TEXT("Sparse");
		SparseRules.Fill.Kind = EDreamCityFillKind::Grid;
		SparseRules.Fill.Grid.Cell = FVector2D(7000, 5000);
		SparseRules.Fill.Grid.Class = TEXT("Local");
		SparseRules.Lots = Lots(1200, 1800, 2500);
		SparseRules.Height = Build.Range(800, 1200);
		SparseRules.Grammars = { { TEXT("Kyoto"), 1.0 } };

		FDreamCityDistrictRules& NewTown = City.Districts[NewDistrict];
		NewTown.Name = TEXT("New");
		NewTown.Fill.Kind = EDreamCityFillKind::Grid;
		NewTown.Fill.Grid.Cell = FVector2D(7000, 5000);
		NewTown.Fill.Grid.Class = TEXT("Local");
		NewTown.Lots = Lots(1000, 1800, 2500);
		NewTown.Height = Build.Op(EDreamCityExprOp::Lerp, Build.Constant(NewLow), Build.Constant(NewHigh), Build.Noise(15000));
		NewTown.Grammars = { { TEXT("NY_Tower"), 1.0 }, { TEXT("Kyoto"), 1.0 } };
		FDreamCityReservation Park;
		Park.Name = TEXT("Park");
		Park.Share = 0.08;
		NewTown.Reserve = { Park };
		NewTown.ReserveScores = { INDEX_NONE };
		return City;
	}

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
