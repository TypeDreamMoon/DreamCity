// Copyright DreamMoon. All Rights Reserved.

// Kerbs dropped at crossings: where a crossing meets a sidewalk -- at a junction's mouth or between junctions -- the bake
// lowers the sidewalk to the carriageway across the crossing's width, a short ramp up from it into the sidewalk, and
// leaves the kerb's face out there -- kept a flare off where the sidewalk ends at a junction, which it meets at its height.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityLayout.h"
#include "DreamCityRoadSurface.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCrossingKerbTests
{
	/** An avenue 400 m long between two streets across it, crossed between them every 80 m. */
	const TCHAR* const Town = TEXT(R"DCT(city Kerbs(Seed = 4)
{
    Boundary = rect(Size = (560m, 300m));
    network {
        Main = line((-260m, 0m), (260m, 0m), Class = Avenue);
        West = line((-200m, -140m), (-200m, 140m), Class = Street);
        East = line((200m, -140m), (200m, 140m), Class = Street);
        class Avenue { Width = 16m; Sidewalk = 4m; Lanes = (2, 2); Corner = 6m; Crossing = 4m; Priority = 2; Midblock = 80m; }
        class Street { Width = 8m; Sidewalk = 3m; Lanes = (1, 1); Corner = 5m; Crossing = 3m; }
    }
    district All { Fill = none; }
}
)DCT");

	/** How far a point lies from the segment A to B, in plan, and how far along it from A. */
	double Off(const FVector2D& A, const FVector2D& B, const FVector2D& Point, double& OutAlong)
	{
		const FVector2D Way = (B - A).GetSafeNormal();
		OutAlong = FVector2D::DotProduct(Point - A, Way);
		return FMath::Abs(FVector2D::CrossProduct(Way, Point - A));
	}
}

namespace DreamCityCrossingKerbTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCrossingKerbTest, "DreamCity.Streets.Crossings.ACrossingDropsTheKerbOfEachSidewalkItMeets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCrossingKerbTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Kerbs.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Kerbs.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	// Every crossing's end on a sidewalk: its kerb's stretch, as the road's surface has it.
	struct FEnd
	{
		FVector2D A;
		FVector2D B;
		bool bMid = false;
	};
	TArray<FEnd> Ends;
	for (const FDreamCityRoadSurface& Road : Built.Layout.Streets.Roads)
	{
		const auto Add = [&Ends](const FDreamCityRoadStrip& Zebra, const FDreamCityRoadStrip& Walk, const bool bRight, const bool bMid)
		{
			const TArray<FVector>& End = bRight ? Zebra.Right : Zebra.Left;
			if (!Zebra.IsEmpty() && !Walk.IsEmpty() && End.Num() >= 2)
			{
				Ends.Add({ FVector2D(End[0]), FVector2D(End.Last()), bMid });
			}
		};
		for (const bool bRight : { false, true })
		{
			const FDreamCityRoadStrip& Walk = bRight ? Road.RightSidewalk : Road.LeftSidewalk;
			Add(Road.StartCrossing, Walk, bRight, false);
			Add(Road.EndCrossing, Walk, bRight, false);
			for (const FDreamCityRoadStrip& Mid : Road.MidCrossings)
			{
				Add(Mid, Walk, bRight, true);
			}
		}
	}
	const int32 MidEnds = Ends.FilterByPredicate([](const FEnd& End) { return End.bMid; }).Num();
	TestTrue(FString::Printf(TEXT("crossings meeting sidewalks, at junctions and between them (%d ends, %d between)"), Ends.Num(), MidEnds), Ends.Num() >= 8 && MidEnds >= 4);

	// At each: the sidewalk's corners on its kerb across the crossing at the carriageway's height -- kept a flare, 50 cm, off
	// the kerb's ends, where a junction's corner meets it -- and no kerb's face across its middle.
	int32 Dropped = 0;
	int32 Kerbed = 0;
	for (const FEnd& End : Ends)
	{
		const double Half = FVector2D::Distance(End.A, End.B) * 0.5;
		bool bDropped = false;
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Surface.Kind == EDreamCitySurfaceKind::Sidewalk)
			{
				for (const FVector3f& Corner : Surface.Positions)
				{
					double Along = 0.0;
					const double Across = DreamCityCrossingKerbTests::Off(End.A, End.B, FVector2D(FVector(Corner)), Along);
					bDropped |= Across < 2.0 && Along > -2.0 && Along < 2.0 * Half + 2.0 && Corner.Z <= 1.0 + 0.01;
				}
			}
			if (Surface.Kind == EDreamCitySurfaceKind::Kerb)
			{
				for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
				{
					const FVector Middle = FVector(Surface.Positions[Surface.Indices[Index]] + Surface.Positions[Surface.Indices[Index + 1]] + Surface.Positions[Surface.Indices[Index + 2]]) / 3.0;
					double Along = 0.0;
					const double Across = DreamCityCrossingKerbTests::Off(End.A, End.B, FVector2D(Middle), Along);
					Kerbed += Across < 30.0 && Along > 70.0 && Along < 2.0 * Half - 70.0 ? 1 : 0;
				}
			}
		}
		Dropped += bDropped ? 1 : 0;
	}
	TestEqual(TEXT("each crossing's kerb dropped to the carriageway, 1 cm over it"), Dropped, Ends.Num());
	TestEqual(TEXT("no kerb's face across a crossing's middle"), Kerbed, 0);

	// The ramp short: its top 1.2 m in from the kerb at the sidewalk's height, and nothing of the sidewalk further in lowered,
	// where people walk along it.
	int32 Topped = 0;
	int32 Sunk = 0;
	for (const FEnd& End : Ends)
	{
		const double Half = FVector2D::Distance(End.A, End.B) * 0.5;
		bool bTop = false;
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Surface.Kind != EDreamCitySurfaceKind::Sidewalk)
			{
				continue;
			}
			for (const FVector3f& Corner : Surface.Positions)
			{
				double Along = 0.0;
				const double Across = DreamCityCrossingKerbTests::Off(End.A, End.B, FVector2D(FVector(Corner)), Along);
				if (Along < -2.0 || Along > 2.0 * Half + 2.0)
				{
					continue;
				}
				bTop |= FMath::Abs(Across - 120.0) < 2.0 && Corner.Z >= 14.9f;
				Sunk += Across > 125.0 && Across < 300.0 && Corner.Z < 14.9f ? 1 : 0;
			}
		}
		Topped += bTop ? 1 : 0;
	}
	TestEqual(TEXT("each ramp's top 1.2 m in from its kerb, at the sidewalk's height"), Topped, Ends.Num());
	TestEqual(TEXT("nothing of the sidewalk further in lowered"), Sunk, 0);
	return true;
}
}

#endif
