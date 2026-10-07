// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityCityFixture.h"

#include "Fixtures/DreamCityRoadFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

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

	void FDctSplineTable::Add(const FString& Path, const FGuid& Guid, const TArray<FVector>& Points, const bool bClosed)
	{
		FDreamCityDctSpline& Spline = Paths.FindOrAdd(Path).AddDefaulted_GetRef();
		Spline.Guid = Guid;
		Spline.Points = Points;
		Spline.bClosed = bClosed;
	}

	bool FDctSplineTable::ReadPaint(const FString& Path, FDreamCityPaint& OutPaint) const
	{
		const FDreamCityPaint* Found = Paints.Find(Path);
		if (Found)
		{
			OutPaint = *Found;
		}
		return Found != nullptr;
	}

	bool FDctSplineTable::Read(const FString& Path, TArray<FDreamCityDctSpline>& OutSplines) const
	{
		const TArray<FDreamCityDctSpline>* Found = Paths.Find(Path);
		if (!Found)
		{
			return false;
		}
		OutSplines = *Found;
		return true;
	}

	namespace
	{
		TArray<FVector2D> IslandCoast()
		{
			TArray<FVector2D> Coast;
			for (int32 Step = 0; Step < 48; ++Step)
			{
				const double Angle = UE_DOUBLE_TWO_PI * Step / 48;
				const double Radius = 300.0 * (1.0 + 0.12 * FMath::Sin(3 * Angle + 0.7) + 0.07 * FMath::Sin(5 * Angle + 2.1));
				Coast.Add(FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Radius);
			}
			return Coast;
		}
	}

	FDctSplineTable IslandSplines()
	{
		FDctSplineTable Table;
		TArray<FVector> Coast;
		for (const FVector2D& Point : IslandCoast())
		{
			Coast.Emplace(Point.X * 100.0, Point.Y * 100.0, 0.0);
		}
		Table.Add(TEXT("Island/Coast"), NameGuid(TEXT("Coast")), Coast, true);
		TArray<FVector> West;
		TArray<FVector> North;
		for (int32 Step = 0; Step <= 34; ++Step)
		{
			const double T = -400.0 + Step * 800.0 / 34;
			West.Emplace(T * 100.0, 30.0 * FMath::Sin(T / 120.0) * 100.0, 0.0);
			North.Emplace((-20.0 + 40.0 * FMath::Sin(T / 150.0)) * 100.0, T * 100.0, 0.0);
		}
		Table.Add(TEXT("Island/A"), NameGuid(TEXT("A")), West);
		Table.Add(TEXT("Island/B"), NameGuid(TEXT("B")), North);
		return Table;
	}

	bool LoadCitySource(FAutomationTestBase& Test, const FString& FileName, FString& OutSource)
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		const FString Path = Plugin.IsValid() ? FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests"), TEXT("City"), FileName) : FileName;
		if (!FFileHelper::LoadFileToString(OutSource, *Path))
		{
			Test.AddError(FString::Printf(TEXT("Could not read %s"), *Path));
			return false;
		}
		return true;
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

	const TCHAR* TwinTownsSource()
	{
		return TEXT(R"DCT(// Two towns quartered by two arterials: an old town of lanes, a quarter of dense and sparse patches,
// and a new town of blocks around it.
city Twin(Seed = 11)
{
    Boundary = polygon((0m, 0m), (400m, 0m), (400m, 300m), (0m, 300m));
    area OldTown = polygon((0m, 150m), (200m, 150m), (200m, 300m), (0m, 300m));

    network {
        Cross = line((-20m, 150m), (420m, 150m), Class = Arterial);
        Spine = line((200m, -20m), (200m, 320m), Class = Arterial);

        class Arterial { Width = 18m; Sidewalk = 4m;   Priority = 3; Corner = 9m; }
        class Local    { Width = 9m;  Sidewalk = 2.5m; Priority = 2; Corner = 6m; }
        class Lane     { Width = 6m;  Sidewalk = 1.5m; Priority = 1; Corner = 3m; }
    }

    district Old {
        Where   = inside(OldTown);
        Fill    = organic(Spacing = 35m, Drop = 15%, Class = Lane);
        Lots    = subdivide(Frontage = 6m .. 10m, MaxDepth = 18m, MinArea = 40m2, Angle = 2deg);
        Height  = 6m .. 10m;
        Grammar = Kyoto;
        Reserve = { Market: 1(Where = block.area) };
    }

    district Quarter {
        Where = block.x > 200m && block.y < 150m;
        Fill  = patchwork(Size = 80m, Class = Local);
        Lots  = subdivide(Frontage = 10m .. 16m, MaxDepth = 25m, MinArea = 40m2, Angle = 2deg);

        patch Dense {
            Where   = noise(120m) > 0.5;
            Fill    = grid(Cell = (40m, 30m), Class = Lane);
            Lots    = subdivide(Frontage = 8m .. 12m, MaxDepth = 20m, MinArea = 40m2, Angle = 2deg);
            Height  = 20m .. 30m;
            Grammar = NY_Tower;
        }

        patch Sparse {
            Fill    = grid(Cell = (70m, 50m), Class = Local);
            Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 25m, MinArea = 40m2, Angle = 2deg);
            Height  = 8m .. 12m;
            Grammar = Kyoto;
        }
    }

    district New {
        Where   = else;
        Fill    = grid(Cell = (70m, 50m), Class = Local);
        Lots    = subdivide(Frontage = 10m .. 18m, MaxDepth = 25m, MinArea = 40m2, Angle = 2deg);
        Height  = lerp(12m, 40m, noise(150m));
        Grammar = { NY_Tower: 1, Kyoto: 1 };
        Reserve = { Park: 8% };
    }
}
)DCT");
	}
}
