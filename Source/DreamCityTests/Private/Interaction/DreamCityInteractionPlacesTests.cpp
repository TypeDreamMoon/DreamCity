// Copyright DreamMoon. All Rights Reserved.

// The city's people sit where its pieces are sat on: every point someone uses -- a bench's seats, a ledge's -- is a place of
// the city's (Agents.md, Places), tagged its kind and its own tags, reached on foot, and the bench needs no point beside it.

#include "DreamCityAgents.h"
#include "DreamCityPlaces.h"
#include "Interaction/DreamCityInteractionFixture.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractPlacesTest, "DreamCity.Interact.Places.EveryPointSomeoneUsesIsAPlace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractPlacesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Interaction;
	const TStrongObjectPtr<UDreamCityData> Data(BakeUsedTown(*this));
	if (!Data)
	{
		return false;
	}
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	if (!TestTrue(TEXT("the city has its places"), Graphs.IsValid()))
	{
		return false;
	}
	const FDreamCityInteractionItems& Items = Data->Interaction.Items;
	int32 Seats = 0;
	int32 Ledges = 0;
	for (int32 Item = 0; Item < Items.Num(); ++Item)
	{
		const TArray<FDreamCitySpot> Spots = SpotsOf(*Data, Item);
		Seats += CountOf(Spots, DreamCity::Interaction::Seat);
		Ledges += Spots.FilterByPredicate([](const FDreamCitySpot& Spot) { return Spot.Point->Tags.Contains(TEXT("ledge")); }).Num();
	}
	const TConstArrayView<int32> Sitting = Graphs.Places->WithTag(DreamCity::PointTags::Seat);
	TestEqual(TEXT("every seat a place to sit"), Sitting.Num(), Seats);
	TestEqual(TEXT("a ledge's tagged as it is"), Graphs.Places->WithTag(FName(TEXT("ledge"))).Num(), Ledges);
	TestTrue(TEXT("lain on, a place too"), !Graphs.Places->WithTag(DreamCity::Interaction::Lie).IsEmpty());
	bool bOnFoot = false;
	bool bItems = true;
	bool bWhere = true;
	for (const int32 Index : Sitting)
	{
		const FDreamCityPlace& Place = Graphs.Places->GetPlaces()[Index];
		bOnFoot |= Place.WalkEdge != INDEX_NONE;
		bItems &= Place.Item != INDEX_NONE && Place.Spot != INDEX_NONE && Place.Point == INDEX_NONE;
		if (Place.Item != INDEX_NONE)
		{
			const TArray<FDreamCitySpot> Spots = SpotsOf(*Data, Place.Item);
			bWhere &= Spots.IsValidIndex(Place.Spot) && Spots[Place.Spot].Transform.GetLocation().Equals(Place.Location, 0.01);
		}
	}
	TestTrue(TEXT("reached on foot"), bOnFoot);
	TestTrue(TEXT("each a point of an item's, no point of the city's"), bItems);
	TestTrue(TEXT("each where its point stands"), bWhere);
	TestTrue(TEXT("a goal of seat finds them"), Graphs.Places->OfGoal(TEXT("seat")).Num() == Seats);
	return true;
}

#endif
