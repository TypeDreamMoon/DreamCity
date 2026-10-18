// Copyright DreamMoon. All Rights Reserved.

// A raised road stands on a deck on piers where it is high, or where a road of the ground runs under it, however low; lower
// and over nothing, on a solid fill between walls, without piers.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRaisedFillTests
{
	using namespace DreamCityTests;

	// A street along X; north of it a ramp rising along X from the ground at x = -200 m to 12 m at x = 200 m, crossing a street
	// along Y at x = 0, 6 m up.
	const TCHAR* const FillCity = TEXT(R"DCT(city Fill(Seed = 37)
{
    Boundary = rect(Size = (460m, 300m));

    network {
        Main  = line((-220m, -60m), (220m, -60m), Class = Street);
        Cross = line((0m, -140m), (0m, 140m), Class = Street);
        Up    = line((-200m, 60m, 0m), (200m, 60m, 12m), Class = Ramp, Level = 1);
        class Street { Width = 10m; Sidewalk = 2m; Lanes = (1, 1); }
        class Ramp   { Width = 10m; Sidewalk = 0m; Lanes = (1, 1); Piers = 20m; }
    }

    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT");
}

using namespace DreamCityRaisedFillTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRaisedFillTest, "DreamCity.Streets.Overpass.ALowRaisedRoadStandsOnAFillButOverAStreetOnADeck",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRaisedFillTest::RunTest(const FString& Parameters)
{
	FFileTable Files = SmallFiles();
	Files.Texts.Add(TEXT("Cities/Fill.dct"), FillCity);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Fill.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;

	// Where along it each row is, and what it stands on.
	const TArray<DreamCity::FDreamCityRaisedRows> Raised = DreamCity::RaisedRows(Layout);
	int32 LowOverNothing = 0;
	int32 LowOnFill = 0;
	int32 OverTheStreet = 0;
	int32 FillOverTheStreet = 0;
	int32 HighOnFill = 0;
	for (int32 Index = 0; Index < Layout.Network.SubEdges.Num() && Index < Layout.Streets.Roads.Num(); ++Index)
	{
		if (Layout.Network.SubEdges[Index].Layer != 1)
		{
			continue;
		}
		const DreamCity::FDreamCityRaisedRows& Rows = Raised[Index];
		for (int32 Row = 0; Row < Rows.Left.Num() && Row < Rows.Right.Num() && Rows.Solid.IsValidIndex(Row); ++Row)
		{
			const FVector Middle = (Rows.Left[Row] + Rows.Right[Row]) * 0.5;
			if (FMath::Abs(Middle.X) < 600.0)
			{
				++OverTheStreet;
				FillOverTheStreet += Rows.Solid[Row] ? 1 : 0;
			}
			else if (Middle.Z < 700.0 && FMath::Abs(Middle.X) > 1500.0)
			{
				++LowOverNothing;
				LowOnFill += Rows.Solid[Row] ? 1 : 0;
			}
			else if (Middle.Z > 850.0)
			{
				HighOnFill += Rows.Solid[Row] ? 1 : 0;
			}
		}
	}
	TestTrue(TEXT("rows low over the land"), LowOverNothing > 10);
	TestEqual(TEXT("each on a fill"), LowOnFill, LowOverNothing);
	TestTrue(TEXT("rows over the street"), OverTheStreet > 0);
	TestEqual(TEXT("each on a deck, 6 m up though it is"), FillOverTheStreet, 0);
	TestEqual(TEXT("and none high up on a fill"), HighOnFill, 0);

	// No pier under the fill; piers where it is high.
	int32 UnderTheFill = 0;
	int32 High = 0;
	for (const FDreamCityPier& Pier : DreamCity::PlacePiers(Layout))
	{
		UnderTheFill += Pier.Top < 600.0 && FMath::Abs(Pier.Foot.X) > 1500.0 ? 1 : 0;
		High += Pier.Top > 700.0 ? 1 : 0;
	}
	TestEqual(TEXT("no pier under the fill"), UnderTheFill, 0);
	TestTrue(TEXT("piers where it is high"), High > 0);

	// Baked: walls down to the land along the fill, and the slab's underside only where it is a deck.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	const FDreamCitySurfaceMesh* Structure = Data->Surfaces.FindByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Kind == EDreamCitySurfaceKind::Viaduct; });
	if (TestNotNull(TEXT("what holds it up"), Structure))
	{
		int32 WallFeet = 0;
		int32 UndersideOverFill = 0;
		int32 UndersideOverStreet = 0;
		for (int32 Index = 0; Index + 2 < Structure->Indices.Num(); Index += 3)
		{
			const FVector3f& A = Structure->Positions[Structure->Indices[Index]];
			const FVector3f& B = Structure->Positions[Structure->Indices[Index + 1]];
			const FVector3f& C = Structure->Positions[Structure->Indices[Index + 2]];
			const FVector3f Normal = FVector3f::CrossProduct(B - A, C - A).GetSafeNormal();
			const FVector3f Middle = (A + B + C) / 3.0f;
			if (FMath::Abs(Normal.Z) > 0.9f && Middle.Y > 5000.0f && Middle.Y < 7000.0f)
			{
				UndersideOverFill += FMath::Abs(Middle.X) > 3000.0f && Middle.Z < 500.0f ? 1 : 0;
				UndersideOverStreet += FMath::Abs(Middle.X) < 500.0f ? 1 : 0;
			}
			for (const FVector3f& Point : { A, B, C })
			{
				WallFeet += FMath::Abs(Point.X + 10000.0f) < 1500.0f && Point.Z < 10.0f && Point.Z > -50.0f && Point.Y > 5000.0f && Point.Y < 7000.0f ? 1 : 0;
			}
		}
		TestTrue(TEXT("walls down to the land along the fill"), WallFeet > 4);
		TestEqual(TEXT("no underside over the fill"), UndersideOverFill, 0);
		TestTrue(TEXT("an underside over the street"), UndersideOverStreet > 0);
	}
	return true;
}

#endif
