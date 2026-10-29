// Copyright DreamMoon. All Rights Reserved.

// The library's corner profile stands a direction sign before a junction for each road whose class asks, and the bake draws
// on its plate which way leads where: the words lie on the plate's face, just in front of it -- not behind it, nor off it.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryDirectionsTests
{
	const TCHAR* const WaysCity = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";

city LibraryWays(Seed = 1)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        Main  = line((-190m, 0m), (190m, 0m), Class = Avenue, Title = "Main St");
        Cross = line((0m, -190m), (0m, 190m), Class = Avenue, Title = "Cross Ave");
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = (2, 2); Corners = StreetCorner; Directions = true; }
    }
    district Town { Fill = none; Lots = whole; Title = "Town"; }
}
)DCT");
}

using namespace DreamCityLibraryDirectionsTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryDirectionsTest, "DreamCity.Library.ADirectionSignsWaysAreDrawnOnItsPlate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryDirectionsTest::RunTest(const FString& Parameters)
{
	const FString File = FPaths::ConvertRelativePathToFull(FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("DreamCityTests"), TEXT("LibraryWays.dct")));
	if (!TestTrue(TEXT("the city written"), FFileHelper::SaveStringToFile(WaysCity, *File)))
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
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, DreamCity::Project::BuildCity(City), *Data, [](const FString&) { return false; });

	// The plates, boxes here: the street kit's DirectionPlate, 4.4 m by 12 cm by 2.4 m.
	struct FPlate
	{
		FVector Middle;
		FVector Through;
	};
	TArray<FPlate> Plates;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (const FTransform& Transform : Group.Transforms)
		{
			FVector Size = Transform.GetScale3D().GetAbs() * 100.0;
			int32 Thin = Size.X < Size.Y ? (Size.X < Size.Z ? 0 : 2) : (Size.Y < Size.Z ? 1 : 2);
			TArray<double> Sorted = { Size.X, Size.Y, Size.Z };
			Sorted.Sort();
			if (FMath::IsNearlyEqual(Sorted[0], 12.0, 0.5) && FMath::IsNearlyEqual(Sorted[1], 240.0, 1.0) && FMath::IsNearlyEqual(Sorted[2], 440.0, 1.0))
			{
				Plates.Add({ Transform.GetLocation(), Transform.GetUnitAxis(static_cast<EAxis::Type>(Thin + 1)) });
			}
		}
	}
	TestTrue(FString::Printf(TEXT("a plate before the junction for each of its four roads: %d"), Plates.Num()), Plates.Num() == 4);

	TArray<FVector> Words;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		if (Surface.Kind == EDreamCitySurfaceKind::Lettering)
		{
			for (const FVector3f& Position : Surface.Positions)
			{
				Words.Add(FVector(Position));
			}
		}
	}
	for (const FPlate& Plate : Plates)
	{
		int32 On = 0;
		int32 Off = 0;
		for (const FVector& Point : Words)
		{
			const FVector Away = Point - Plate.Middle;
			if (FVector2D(Away).Size() > 260.0 || FMath::Abs(Away.Z) > 130.0)
			{
				continue;
			}
			// The plate is 12 cm thick: its words a centimetre or two off its face, its middle 6 cm in.
			const double Through = FMath::Abs(Away.Dot(Plate.Through));
			(Through > 6.0 && Through < 9.0 ? On : Off) += 1;
		}
		TestTrue(FString::Printf(TEXT("the ways drawn on the plate at %s: %d corners on its face, %d off it"), *Plate.Middle.ToString(), On, Off), On > 0 && Off == 0);
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
