// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityCityFixture.h"

#include "Fixtures/DreamCityRoadFixture.h"

namespace DreamCityTests
{
	namespace
	{
		FDreamCityRoadClass TwinRoadClass(const TCHAR* Name, const double Width, const double Sidewalk, const int32 Rank, const double Corner)
		{
			FDreamCityRoadClass Class;
			Class.Name = Name;
			Class.Width = Width;
			Class.Sidewalk = Sidewalk;
			Class.Street.Rank = Rank;
			Class.Street.CornerRadius = Corner;
			return Class;
		}

		FDreamCityLotRules TwinLots(const double FrontageMin, const double FrontageMax, const double Depth)
		{
			FDreamCityLotRules Rules;
			Rules.FrontageMin = FrontageMin;
			Rules.FrontageMax = FrontageMax;
			Rules.MaxDepth = Depth;
			Rules.MinArea = 40.0 * 1.0e4;
			Rules.Angle = 2.0;
			return Rules;
		}
	}

	FDreamCityDefinition TwinTowns(const double NewLow, const double NewHigh)
	{
		FDreamCityDefinition City;
		City.City = TEXT("Twin");
		City.Seed = 11;
		City.Roads.Add(MakeBoundary(TEXT("Edge"), { FVector2D(0, 0), FVector2D(400, 0), FVector2D(400, 300), FVector2D(0, 300) }));
		City.Roads.Add(MakeRoad(TEXT("Cross"), { FVector2D(-20, 150), FVector2D(420, 150) }, 18.0, 4.0, false, 0, TEXT("Arterial")));
		City.Roads.Add(MakeRoad(TEXT("Spine"), { FVector2D(200, -20), FVector2D(200, 320) }, 18.0, 4.0, false, 0, TEXT("Arterial")));
		City.Classes = { TwinRoadClass(TEXT("Arterial"), 1800, 400, 3, 900), TwinRoadClass(TEXT("Local"), 900, 250, 2, 600), TwinRoadClass(TEXT("Lane"), 600, 150, 1, 300) };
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
		OldTown.Lots = TwinLots(600, 1000, 1800);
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
		QuarterRules.Lots = TwinLots(1000, 1600, 2500);

		FDreamCityDistrictRules& DenseRules = City.Districts[DenseDistrict];
		DenseRules.Name = TEXT("Dense");
		DenseRules.Where = Build.Op(EDreamCityExprOp::Greater, Build.Noise(12000), Build.Constant(0.5));
		DenseRules.Fill.Kind = EDreamCityFillKind::Grid;
		DenseRules.Fill.Grid.Cell = FVector2D(4000, 3000);
		DenseRules.Fill.Grid.Class = TEXT("Lane");
		DenseRules.Lots = TwinLots(800, 1200, 2000);
		DenseRules.Height = Build.Range(2000, 3000);
		DenseRules.Grammars = { { TEXT("NY_Tower"), 1.0 } };

		FDreamCityDistrictRules& SparseRules = City.Districts[SparseDistrict];
		SparseRules.Name = TEXT("Sparse");
		SparseRules.Fill.Kind = EDreamCityFillKind::Grid;
		SparseRules.Fill.Grid.Cell = FVector2D(7000, 5000);
		SparseRules.Fill.Grid.Class = TEXT("Local");
		SparseRules.Lots = TwinLots(1200, 1800, 2500);
		SparseRules.Height = Build.Range(800, 1200);
		SparseRules.Grammars = { { TEXT("Kyoto"), 1.0 } };

		FDreamCityDistrictRules& NewTown = City.Districts[NewDistrict];
		NewTown.Name = TEXT("New");
		NewTown.Fill.Kind = EDreamCityFillKind::Grid;
		NewTown.Fill.Grid.Cell = FVector2D(7000, 5000);
		NewTown.Fill.Grid.Class = TEXT("Local");
		NewTown.Lots = TwinLots(1000, 1800, 2500);
		NewTown.Height = Build.Op(EDreamCityExprOp::Lerp, Build.Constant(NewLow), Build.Constant(NewHigh), Build.Noise(15000));
		NewTown.Grammars = { { TEXT("NY_Tower"), 1.0 }, { TEXT("Kyoto"), 1.0 } };
		FDreamCityReservation Park;
		Park.Name = TEXT("Park");
		Park.Share = 0.08;
		NewTown.Reserve = { Park };
		NewTown.ReserveScores = { INDEX_NONE };
		return City;
	}
}
