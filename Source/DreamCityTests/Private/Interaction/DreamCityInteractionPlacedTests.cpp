// Copyright DreamMoon. All Rights Reserved.

// What a grammar says of a piece as it places it, its points have too (Grammar.md, mesh): the tags it is given, every one of
// its points tagged with them, found by them; and when it is drawn -- a piece set out by day alone is sat on by day alone, its
// points off at night, whoever sat on one put out as night falls.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityInteractionEvents.h"
#include "DreamCityInteractionFixture.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteractionPlacedTests
{
	/** The test town's dressing, its first bench of each stretch tagged as it is placed, its mirrored one set out by day alone. */
	FString Dressing()
	{
		FString Text = DreamCityTests::Interaction::Profiles;
		Text.ReplaceInline(TEXT("Bench(Size = 180cm) -> mesh(Kit.Bench, Fit = None, Place = 1)"),
			TEXT("Bench(Size = 180cm) -> mesh(Kit.Bench, Fit = None, Place = 1, Tags = (\"view\", \"shade\"))"));
		Text.ReplaceInline(TEXT("mesh(Kit.Bench, Fit = None, Place = 1, Mirror = true)"), TEXT("mesh(Kit.Bench, Fit = None, Place = 1, Mirror = true, Shown = Day)"));
		return Text;
	}

	/** A city's bench templates: as its slot says, tagged as placed, and set out by day alone. */
	struct FBenches
	{
		int32 Plain = INDEX_NONE;
		int32 Tagged = INDEX_NONE;
		int32 ByDay = INDEX_NONE;
		int32 Num = 0;
	};

	FBenches BenchesOf(const FDreamCityInteractionData& Used)
	{
		FBenches Out;
		for (int32 Template = 0; Template < Used.Templates.Num(); ++Template)
		{
			const FDreamCityInteractionTemplate& Each = Used.Templates[Template];
			if (Each.Slot != FName(TEXT("Bench")))
			{
				continue;
			}
			++Out.Num;
			if (Each.Tags.IsEmpty() && Each.Shown == EDreamCityShown::Always)
			{
				Out.Plain = Template;
			}
			else if (Each.Tags == TArray<FString>{ TEXT("view"), TEXT("shade") } && Each.Shown == EDreamCityShown::Always)
			{
				Out.Tagged = Template;
			}
			else if (Each.Tags.IsEmpty() && Each.Shown == EDreamCityShown::Day)
			{
				Out.ByDay = Template;
			}
		}
		return Out;
	}

	/** The first item of Template. */
	int32 FirstOf(const FDreamCityInteractionData& Used, const int32 Template)
	{
		return Used.Items.Templates.IndexOfByKey(static_cast<uint16>(Template));
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractPlacedTagsTest, "DreamCity.Interact.Bake.APieceTaggedAsItIsPlacedHasItsPointsTaggedToo",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractPlacedTagsTest::RunTest(const FString& Parameters)
	{
		const FString Text = Dressing();
		if (!TestTrue(TEXT("the dressing tags a bench and sets one out by day"), Text.Contains(TEXT("Tags = (\"view\"")) && Text.Contains(TEXT("Shown = Day"))))
		{
			return false;
		}
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, false, *Text));
		if (!Data)
		{
			return false;
		}
		const FDreamCityInteractionData& Used = Data->Interaction;
		const FBenches Benches = BenchesOf(Used);
		TestEqual(TEXT("a bench's slot, three templates of it"), Benches.Num, 3);
		if (!TestTrue(TEXT("as its slot says, tagged, and by day"), Benches.Plain != INDEX_NONE && Benches.Tagged != INDEX_NONE && Benches.ByDay != INDEX_NONE))
		{
			return false;
		}
		// Every point of a tagged bench tagged, its seats and its lie; none of the others'.
		int32 TaggedSeats = 0;
		int32 Wrong = 0;
		for (int32 Item = 0; Item < Used.Items.Num(); ++Item)
		{
			const int32 Template = Used.Items.Templates[Item];
			if (Template != Benches.Tagged && Template != Benches.Plain)
			{
				continue;
			}
			for (const FDreamCitySpot& Spot : DreamCityTests::Interaction::SpotsOf(*Data, Item))
			{
				const bool bTagged = Spot.Point && Spot.Point->Tags.Contains(TEXT("view")) && Spot.Point->Tags.Contains(TEXT("shade"));
				Wrong += bTagged != (Template == Benches.Tagged) ? 1 : 0;
				TaggedSeats += Template == Benches.Tagged && Spot.Kind == DreamCity::Interaction::Seat ? 1 : 0;
			}
		}
		TestEqual(TEXT("each point of a tagged bench tagged, none of another"), Wrong, 0);
		TestTrue(FString::Printf(TEXT("seats tagged (%d)"), TaggedSeats), TaggedSeats >= 6);

		// Found by its tags: the tagged benches' seats alone, wherever they are.
		const int32 First = FirstOf(Used, Benches.Tagged);
		FDreamCitySpotQuery Query;
		Query.Location = FVector(Used.Items.Locations[First]);
		Query.Radius = 1.0e6;
		Query.Below = 1.0e5;
		Query.Above = 1.0e5;
		Query.Kinds = { DreamCity::Interaction::Seat };
		Query.Tags = { TEXT("view") };
		TArray<FDreamCitySpot> Found;
		DreamCity::Interaction::FindSpots(Used, Query, Found);
		TestEqual(TEXT("found by its tag, the tagged benches' seats"), Found.Num(), TaggedSeats);
		TestFalse(TEXT("and none else"), Found.ContainsByPredicate([&](const FDreamCitySpot& Spot) { return Used.Items.Templates[Spot.Item] != Benches.Tagged; }));
		Query.Tags = { TEXT("view"), TEXT("sheltered") };
		Found.Reset();
		DreamCity::Interaction::FindSpots(Used, Query, Found);
		TestEqual(TEXT("every tag asked for, or none"), Found.Num(), 0);

		// What a point component naming the slot takes: the slot as it says.
		TestTrue(TEXT("a component's, as its slot says"), DreamCity::Interaction::SlotTemplate(Used, FString(), FName(TEXT("Bench"))) == &Used.Templates[Benches.Plain]);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractByDayTest, "DreamCity.Interact.Subsystem.WhatIsSetOutByDayIsSatOnByDayAlone",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityInteractByDayTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Interaction::BakeUsedTown(*this, false, *Dressing()));
		if (!Data)
		{
			return false;
		}
		const FDreamCityInteractionData& Used = Data->Interaction;
		const FBenches Benches = BenchesOf(Used);
		const int32 ByDay = Benches.ByDay != INDEX_NONE ? FirstOf(Used, Benches.ByDay) : INDEX_NONE;
		const int32 Plain = Benches.Plain != INDEX_NONE ? FirstOf(Used, Benches.Plain) : INDEX_NONE;
		if (!TestTrue(TEXT("a bench set out by day, and one always"), ByDay != INDEX_NONE && Plain != INDEX_NONE))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
		UDreamCityShownSubsystem* Shown = World.Get().GetSubsystem<UDreamCityShownSubsystem>();
		if (!TestNotNull(TEXT("the world's interaction"), Interaction) || !TestNotNull(TEXT("its agents"), Agents) || !TestNotNull(TEXT("what it sets out by day"), Shown))
		{
			return false;
		}
		TArray<FDreamCitySpotEvent> Lost;
		const FDelegateHandle Hearing = Agents->OnAgentEvent.AddLambda([&Lost](const FDreamCityAgentEvent& Event)
		{
			if (const FDreamCitySpotEvent* Spot = Event.Payload.GetPtr<FDreamCitySpotEvent>(); Spot && Event.Tag == DreamCity::Tags::SpotLost)
			{
				Lost.Add(*Spot);
			}
		});
		const FDreamCitySpotUser Anna = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 1);
		const FDreamCitySpotUser Ben = FDreamCitySpotUser::OfPerson(GetTransientPackage(), 2);
		// Night before the city's points come in -- as its seats are first looked for -- what is set out by day is nobody's
		// from the first.
		Shown->SetNight(1.0);
		const auto SeatOf = [&](const int32 Item)
		{
			const TArray<FDreamCitySpot> Spots = DreamCityTests::Interaction::SpotsOf(*Data, Item);
			const int32 Index = Spots.IndexOfByPredicate([](const FDreamCitySpot& Spot) { return Spot.Kind == DreamCity::Interaction::Seat; });
			return TPair<FDreamCitySpotRef, FVector>(Interaction->RefOf(*Data, Item, Index), Spots.IsValidIndex(Index) ? Spots[Index].Transform.GetLocation() : FVector::ZeroVector);
		};
		const TPair<FDreamCitySpotRef, FVector> Seat = SeatOf(ByDay);
		const TPair<FDreamCitySpotRef, FVector> Always = SeatOf(Plain);
		const auto Finds = [&](const TPair<FDreamCitySpotRef, FVector>& What)
		{
			FDreamCitySpotSearch Search;
			Search.City = Data.Get();
			Search.User = Ben;
			Search.Query.Location = What.Value;
			Search.Query.Radius = 50.0;
			Search.Query.Kinds = { DreamCity::Interaction::Seat };
			TArray<FDreamCityFoundSpot> Found;
			Interaction->FindSpots(Search, Found);
			return Found.ContainsByPredicate([&What](const FDreamCityFoundSpot& Each) { return Each.Ref == What.Key; });
		};

		TestFalse(TEXT("at night, not found"), Finds(Seat));
		TestTrue(TEXT("off"), Interaction->StateOf(Seat.Key) == EDreamCitySpotState::Off);
		TestFalse(TEXT("nobody's to take"), Interaction->CanTake(Seat.Key, Anna) || Interaction->Reserve(Seat.Key, Anna, 10.0));
		TestTrue(TEXT("a bench out always, found at night as by day"), Finds(Always) && Interaction->CanTake(Always.Key, Ben));

		// Day: found, and sat on.
		Shown->SetNight(0.0);
		Interaction->Tick(0.0f);
		TestTrue(TEXT("by day, found"), Finds(Seat));
		TestTrue(TEXT("sat on"), Interaction->Reserve(Seat.Key, Anna, 10.0) && Interaction->Occupy(Seat.Key, Anna));

		// Night falls: Anna put out, told; nobody finds it until day.
		Shown->SetNight(1.0);
		Interaction->Tick(0.0f);
		TestTrue(TEXT("put out as night falls, told"), Lost.Num() == 1 && Lost[0].User == Anna && Lost[0].Spot == Seat.Key);
		TestTrue(TEXT("off again"), Interaction->StateOf(Seat.Key) == EDreamCitySpotState::Off && !Finds(Seat));
		TestFalse(TEXT("held by nobody"), Interaction->HeldBy(Anna).IsValid());
		Interaction->Tick(0.0f);
		TestEqual(TEXT("told once"), Lost.Num(), 1);
		Shown->SetNight(0.0);
		Interaction->Tick(0.0f);
		TestTrue(TEXT("day again, free"), Interaction->StateOf(Seat.Key) == EDreamCitySpotState::Free && Finds(Seat));
		Agents->OnAgentEvent.Remove(Hearing);
		return true;
	}
}

#endif
