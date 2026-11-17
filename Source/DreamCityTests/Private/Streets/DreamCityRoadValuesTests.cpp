// Copyright DreamMoon. All Rights Reserved.

// What a piece of road says of itself to the profile that dresses it besides its widths and its lanes: how wide its parking
// is, how steeply it climbs the way the profile runs, and how far along the road it starts.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoadValuesTest, "DreamCity.Streets.Profiles.APieceOfRoadSaysItsParkingItsGradeAndWhereItStarts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoadValuesTest::RunTest(const FString& Parameters)
{
	// An avenue with parking crossed by one without, and a deck climbing 6 m over its 300 m.
	const FString City = TEXT(R"DCT(
city Valued(Seed = 3)
{
    Boundary = rect(Size = (300m, 200m), Center = (150m, 100m));
    network {
        Main  = line((-10m, 60m), (310m, 60m), Class = Parked);
        Cross = line((150m, -10m), (150m, 210m), Class = Bare);
        Deck  = line((0m, 160m, 6m), (300m, 160m, 12m), Class = Viaduct, Level = 1);
        class Parked  { Width = 14m; Sidewalk = 4m; Lanes = 2; Parking = 2.5m; Crossing = 4m; }
        class Bare    { Width = 8m; Sidewalk = 2m; Crossing = 4m; }
        class Viaduct { Width = 12m; Sidewalk = 3m; }
    }
    district All { Fill = none; }
}
)DCT");
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(City);
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout Layout = DreamCity::BuildCity(Compiled.City);
	int32 Parked = 0;
	int32 Bare = 0;
	int32 Decks = 0;
	int32 Started = 0;
	int32 Wrong = 0;
	for (int32 SubEdge = 0; SubEdge < Layout.Network.SubEdges.Num(); ++SubEdge)
	{
		const FName ClassName = Layout.Network.SubEdges[SubEdge].Class;
		const FDreamCityRoadClass* Class = Compiled.City.Classes.FindByPredicate([ClassName](const FDreamCityRoadClass& Each) { return Each.Name == ClassName; });
		FDreamCityStreetPiece Forward;
		FDreamCityStreetPiece Backward;
		if (!Class || !DreamCity::StreetPiece(Layout, SubEdge, *Class, false, Forward) || !DreamCity::StreetPiece(Layout, SubEdge, *Class, true, Backward))
		{
			continue;
		}
		const auto Value = [](const FDreamCityStreetPiece& Piece, const FName Name)
		{
			const double* Found = Piece.Section.Values.Find(Name);
			return Found ? *Found : -1.0;
		};
		using namespace DreamCity::RoadValues;
		// Run either way, a piece starts as far from where the carriageway starts as it ends from where it ends the other way.
		const TArray<FVector2D>& Stations = Layout.Streets.Roads[SubEdge].Carriageway.LeftUV;
		const double Whole = Stations.Last().X - Stations[0].X;
		Wrong += FMath::IsNearlyEqual(Value(Forward, U) + Forward.Section.Length + Value(Backward, U), Whole, 2.0) ? 0 : 1;
		Started += Value(Forward, U) > 100.0 ? 1 : 0;
		if (ClassName == TEXT("Parked"))
		{
			++Parked;
			Wrong += Value(Forward, Parking) == 250.0 && Value(Backward, Parking) == 250.0 && Value(Forward, Grade) == 0.0 ? 0 : 1;
		}
		else if (ClassName == TEXT("Bare"))
		{
			++Bare;
			Wrong += Value(Forward, Parking) == 0.0 ? 0 : 1;
		}
		else if (ClassName == TEXT("Viaduct"))
		{
			++Decks;
			// 2 per cent up the way it was drawn, down the other way.
			Wrong += FMath::IsNearlyEqual(Value(Forward, Grade), 2.0, 0.05) && FMath::IsNearlyEqual(Value(Backward, Grade), -2.0, 0.05) ? 0 : 1;
			if (!FMath::IsNearlyEqual(Value(Forward, Grade), 2.0, 0.05))
			{
				AddInfo(FString::Printf(TEXT("the deck climbs %.3f per cent"), Value(Forward, Grade)));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("pieces of each road (%d parked, %d bare, %d decks)"), Parked, Bare, Decks), Parked >= 2 && Bare >= 2 && Decks >= 1);
	TestTrue(FString::Printf(TEXT("those cut by a junction's crossing start along their road (%d)"), Started), Started >= 2);
	TestEqual(TEXT("each says its parking, its grade and where it starts"), Wrong, 0);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
