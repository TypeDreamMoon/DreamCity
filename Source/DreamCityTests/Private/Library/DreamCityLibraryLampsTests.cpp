// Copyright DreamMoon. All Rights Reserved.

// The library's streets leave no stretch and no junction dark: a boulevard's or a collector's stretch between junctions too
// short for its row of lamps -- 6 m or more -- still has a lamp in the middle of each verge; each corner of a junction of
// wide roads has one by its middle, and every other corner of a smaller junction, diagonally across it (corner.number, each
// junction's corners numbered round it from 0).

#include "DreamCityGrammarVM.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryLampsTests
{
	/** A boulevard with streets coming into it from either side apart, most of them 30 m apart -- its stretches between them
	 *  shorter than 6 m, its corners all that lights it there -- and the last three 38 and 42 m apart, the stretches between
	 *  them too short for its row; and a street behind them with two more coming into it 20 m apart, as short. Settled by no
	 *  table, so what the profiles lay is what stands. */
	const TCHAR* const LampsCity = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";

city LibraryLamps(Seed = 3)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        High  = line((-140m, 0m), (140m, 0m), Class = Main);
        Back  = line((-140m, 60m), (140m, 60m), Class = Side);
        N1    = line((-100m, 0m), (-100m, 60m), Class = Side);
        N2    = line((-40m, 0m), (-40m, 60m), Class = Side);
        N3    = line((20m, 0m), (20m, 60m), Class = Side);
        N4    = line((100m, 0m), (100m, 60m), Class = Side);
        S1    = line((-70m, 0m), (-70m, -90m), Class = Side);
        S2    = line((-10m, 0m), (-10m, -90m), Class = Side);
        S3    = line((58m, 0m), (58m, -90m), Class = Side);
        B1    = line((-20m, 60m), (-20m, 95m), Class = Side);
        B2    = line((0m, 60m), (0m, 95m), Class = Side);
        class Main { Width = 16m; Sidewalk = 4m; Lanes = 4; Corner = 6m; Crossing = 4m; Profile = Boulevard; Corners = StreetCorner; }
        class Side { Width = 10m; Sidewalk = 2.5m; Corner = 5m; Crossing = 3m; Profile = Street; Corners = StreetCorner; }
    }
    district Town { Fill = none; Lots = whole; }
}
)DCT");
}

using namespace DreamCityLibraryLampsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryLampsTest, "DreamCity.Library.Lamps.NoStretchOrJunctionOfTheLibrarysStreetsIsLeftDark",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryLampsTest::RunTest(const FString& Parameters)
{
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityTests"), TEXT("LibraryLamps.dct")));
	if (!TestTrue(TEXT("the city written"), FFileHelper::SaveStringToFile(LampsCity, *File)))
	{
		return false;
	}
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File);
	IFileManager::Get().Delete(*File);
	if (!TestFalse(TEXT("compiles with the library"), City.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : City.Diagnostics)
		{
			AddInfo(Each.Message);
		}
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);

	int32 Short = 0;
	int32 DarkStretches = 0;
	int32 WideCorners = 0;
	int32 SmallCorners = 0;
	int32 SmallLit = 0;
	int32 WrongCorners = 0;
	int32 Unlit = 0;
	TMap<int32, TArray<int32>> Numbered;
	TMap<int32, int32> LegsAt;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		int32 Lamps = 0;
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			Lamps += Instance.Slot == TEXT("Lamp") ? 1 : 0;
		}
		int32 Lights = 0;
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			Lights += Point.Tags.Contains(DreamCity::PointTags::Light) ? 1 : 0;
		}
		Unlit += Lights == Lamps ? 0 : 1;
		const double Length = Street.Piece.Section.Length;
		if (Street.Source == EDreamCityDressingSource::Street && (Street.Profile == TEXT("Boulevard") || Street.Profile == TEXT("Street")) && Length > 600.0)
		{
			// A lamp on each side at the least.
			const bool bShort = Length <= (Street.Profile == TEXT("Boulevard") ? 1800.0 : 2100.0);
			Short += bShort ? 1 : 0;
			if (bShort)
			{
				AddInfo(FString::Printf(TEXT("a %s stretch %.1f m long, too short for a row: %d lamps"), *Street.Profile.ToString(), Length / 100.0, Lamps));
			}
			if (Lamps < 2)
			{
				++DarkStretches;
				AddInfo(FString::Printf(TEXT("a %s stretch %.1f m long with %d lamps"), *Street.Profile.ToString(), Length / 100.0, Lamps));
			}
			else if (bShort)
			{
				TestEqual(FString::Printf(TEXT("a %s stretch too short for a row (%.1f m): a lamp on each side"), *Street.Profile.ToString(), Length / 100.0), Lamps, 2);
			}
		}
		if (Street.Source == EDreamCityDressingSource::Corner)
		{
			const double* Number = Street.Piece.Section.Values.Find(DreamCity::CornerValues::Number);
			const double* Legs = Street.Piece.Section.Values.Find(DreamCity::CornerValues::Legs);
			Numbered.FindOrAdd(Street.Node).Add(Number ? FMath::RoundToInt(*Number) : -1);
			LegsAt.Add(Street.Node, Legs ? FMath::RoundToInt(*Legs) : 0);
			if (Street.Profile == TEXT("StreetCorner") && Length > 400.0)
			{
				// Each corner of a junction of wide roads; at a smaller one, every other corner, diagonally across it.
				const bool bWide = Length > 800.0;
				const bool bEven = Number && (FMath::RoundToInt(*Number) == 0 || FMath::RoundToInt(*Number) == 2);
				(bWide ? WideCorners : SmallCorners) += 1;
				SmallLit += !bWide && Lamps == 1 ? 1 : 0;
				if (Lamps != (bWide || bEven ? 1 : 0))
				{
					++WrongCorners;
					AddInfo(FString::Printf(TEXT("a corner %.1f m round, numbered %d, with %d lamps"), Length / 100.0, Number ? FMath::RoundToInt(*Number) : -1, Lamps));
				}
			}
		}
	}
	TestTrue(FString::Printf(TEXT("stretches too short for a row (%d)"), Short), Short >= 4);
	TestEqual(TEXT("no stretch 6 m long or more left dark"), DarkStretches, 0);
	TestTrue(FString::Printf(TEXT("corners of junctions of wide roads (%d) and of smaller ones (%d)"), WideCorners, SmallCorners), WideCorners >= 8 && SmallCorners >= 4);
	TestEqual(TEXT("a lamp on each corner of a junction of wide roads, on every other one of a smaller one's"), WrongCorners, 0);
	TestTrue(FString::Printf(TEXT("a smaller junction's corners lit only in part (%d of %d)"), SmallLit, SmallCorners), SmallLit > 0 && SmallLit < SmallCorners);
	TestEqual(TEXT("each lamp's light marked under it"), Unlit, 0);
	// Each junction's corners numbered round it, each once, from 0.
	int32 Misnumbered = 0;
	for (TPair<int32, TArray<int32>>& Junction : Numbered)
	{
		Junction.Value.Sort();
		for (int32 Index = 0; Index < Junction.Value.Num(); ++Index)
		{
			Misnumbered += Junction.Value[Index] == Index && Junction.Value[Index] < LegsAt.FindRef(Junction.Key) ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("junctions (%d)"), Numbered.Num()), Numbered.Num() >= 8);
	TestEqual(TEXT("each junction's corners numbered round it from 0, each once"), Misnumbered, 0);
	return true;
}

#endif
