// Copyright DreamMoon. All Rights Reserved.

// A board over a plaza or a street (Runtime.md, Boards): its lines crawl up one a beat, a game's line injected coming in
// between the board's own at the same pace and holding the board a beat once in; and the board found by the anchor that names
// it, the screen marked a board nearest it, in the world where its city stands.

#include "DreamCityActor.h"
#include "DreamCityBoards.h"
#include "DreamCityData.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBoardsTests
{
	FString Words(const FDreamCityBoardView& View)
	{
		TArray<FString> Out;
		for (const FDreamCityBoardEntry& Line : View.Lines)
		{
			Out.Add(Line.Text.ToString());
		}
		return FString::Join(Out, TEXT(","));
	}

	FDreamCityPoint Screen(const uint64 Id, const FVector& At, const bool bBoard)
	{
		FDreamCityPoint Point;
		Point.Id = FDreamCityId(EDreamCityIdKind::Instance, Id);
		Point.Location = At;
		Point.Forward = FVector(0.0, -1.0, 0.0);
		Point.Size = FVector2D(800.0, 450.0);
		Point.Tags.Add(DreamCity::PointTags::Screen);
		if (bBoard)
		{
			Point.Tags.Add(DreamCity::Boards::BoardTag);
		}
		return Point;
	}

	UDreamCityData* City()
	{
		UDreamCityData* Data = NewObject<UDreamCityData>();
		FDreamCityAnchor& Plaza = Data->Anchors.AddDefaulted_GetRef();
		Plaza.Id = TEXT("PLAZA_BOARD");
		Plaza.World = FTransform(FVector(1000.0, 0.0, 0.0));
		FDreamCityAnchor& Far = Data->Anchors.AddDefaulted_GetRef();
		Far.Id = TEXT("NOWHERE");
		Far.World = FTransform(FVector(500000.0, 0.0, 0.0));
		// A screen that is no board nearer than the board, the board, and another board far off.
		Data->Points.Add(Screen(1, FVector(1100.0, 0.0, 0.0), false));
		Data->Points.Add(Screen(2, FVector(1500.0, 0.0, 500.0), true));
		Data->Points.Add(Screen(3, FVector(30000.0, 0.0, 500.0), true));
		return Data;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBoardsFeedTest, "DreamCity.Boards.AGamesLineComesInBetweenTheBoardsOwnAtTheirPaceAndHoldsTheBoardABeat",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBoardsFeedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityBoardsTests;

	DreamCity::Boards::FFeed Feed(3, 1.0);
	Feed.SetAmbient({ FText::FromString(TEXT("A")), FText::FromString(TEXT("B")), FText::FromString(TEXT("C")), FText::FromString(TEXT("D")),
		FText::FromString(TEXT("E")) });
	Feed.Advance(0.0);
	TestEqual(TEXT("the board full of its own lines, the next under it"), Words(Feed.View()), FString(TEXT("A,B,C,D")));
	Feed.Advance(0.5);
	TestEqual(TEXT("half a beat, half a line up"), Feed.View().Scroll, 0.5f);

	Feed.Inject(FText::FromString(TEXT("X")), 1);
	Feed.Advance(0.5);
	FDreamCityBoardView View = Feed.View();
	TestEqual(TEXT("a line up: the game's line next under the board, before the board's own"), Words(View), FString(TEXT("B,C,D,X")));
	TestTrue(TEXT("it is the game's"), View.Lines[3].bInjected && !View.Lines[2].bInjected);
	TestFalse(TEXT("not held while it comes in"), View.bHeld);

	Feed.Advance(0.25);
	TestEqual(TEXT("it comes in at the pace every line does"), Feed.View().Scroll, 0.25f);
	Feed.Advance(0.75);
	View = Feed.View();
	TestEqual(TEXT("wholly in, the board's own after it again where they left off"), Words(View), FString(TEXT("C,D,X,E")));
	TestTrue(TEXT("and the board stands still"), View.bHeld && View.Scroll == 0.0f);
	Feed.Advance(0.5);
	TestTrue(TEXT("half a beat on, still standing"), Feed.View().bHeld && Feed.View().Scroll == 0.0f && Words(Feed.View()) == TEXT("C,D,X,E"));
	Feed.Advance(0.75);
	View = Feed.View();
	TestTrue(FString::Printf(TEXT("a beat held, then on at its pace (scroll %.2f)"), View.Scroll), !View.bHeld && FMath::IsNearlyEqual(View.Scroll, 0.25f));

	// Two lines injected at once come in one after the other, in the order given; none waiting, the board's own run on.
	Feed.Inject(FText::FromString(TEXT("Y")), 0);
	Feed.Inject(FText::FromString(TEXT("Z")), 0);
	TestEqual(TEXT("two waiting"), Feed.Waiting(), 2);
	Feed.Advance(0.75);
	Feed.Advance(1.0);
	TestEqual(TEXT("in the order given, holding nothing"), Words(Feed.View()), FString(TEXT("X,E,Y,Z")));
	TestFalse(TEXT("held by neither"), Feed.View().bHeld);
	Feed.Advance(1.0);
	TestEqual(TEXT("then the board's own again"), Words(Feed.View()), FString(TEXT("E,Y,Z,A")));

	// The same calls, the same board.
	DreamCity::Boards::FFeed Again(3, 1.0);
	Again.SetAmbient({ FText::FromString(TEXT("A")), FText::FromString(TEXT("B")) });
	DreamCity::Boards::FFeed Other(3, 1.0);
	Other.SetAmbient({ FText::FromString(TEXT("A")), FText::FromString(TEXT("B")) });
	for (int32 Step = 0; Step < 10; ++Step)
	{
		Again.Advance(0.37);
		Other.Advance(0.37);
	}
	TestTrue(TEXT("run alike, alike"), Words(Again.View()) == Words(Other.View()) && Again.View().Scroll == Other.View().Scroll
		&& Again.View().Lines.Last().Serial == Other.View().Lines.Last().Serial);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBoardsFindTest, "DreamCity.Boards.ABoardIsTheScreenMarkedABoardNearestTheAnchorNamingIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBoardsFindTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityBoardsTests;

	UDreamCityData* Data = City();
	TestEqual(TEXT("the board, not the plain screen nearer"), DreamCity::Boards::FindScreen(*Data, TEXT("PLAZA_BOARD")), 1);
	TestEqual(TEXT("no board within reach of an anchor far off"), DreamCity::Boards::FindScreen(*Data, TEXT("NOWHERE")), static_cast<int32>(INDEX_NONE));
	TestEqual(TEXT("none for an anchor the city has not"), DreamCity::Boards::FindScreen(*Data, TEXT("AD_STREET")), static_cast<int32>(INDEX_NONE));

	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	ADreamCityActor* Actor = World->SpawnActor<ADreamCityActor>(FVector(100.0, 0.0, 0.0), FRotator::ZeroRotator);
	Actor->City = Data;
	UDreamCityBoardsSubsystem* Boards = World->GetSubsystem<UDreamCityBoardsSubsystem>();
	if (!TestNotNull(TEXT("a game world runs its boards"), Boards))
	{
		return false;
	}
	FTransform Face;
	FVector2D Size;
	TestTrue(TEXT("the board found in the world"), Boards->FindBoard(TEXT("PLAZA_BOARD"), Face, Size));
	TestTrue(FString::Printf(TEXT("where its city stands it (%s)"), *Face.GetLocation().ToString()), Face.GetLocation().Equals(FVector(1600.0, 0.0, 500.0), 0.1));
	TestTrue(TEXT("facing out as its point does"), Face.GetUnitAxis(EAxis::X).Equals(FVector(0.0, -1.0, 0.0), 1e-4) && Size == FVector2D(800.0, 450.0));

	Boards->Configure(TEXT("PLAZA_BOARD"), 2, 1.0f);
	Boards->SetAmbientEntries(TEXT("PLAZA_BOARD"), { FText::FromString(TEXT("A")), FText::FromString(TEXT("B")) });
	Boards->Step(0.0f);
	TestTrue(TEXT("a line given to a board the world has"), Boards->InjectEntry(TEXT("PLAZA_BOARD"), FText::FromString(TEXT("X"))));
	TestFalse(TEXT("one given to a board it has not is kept, and said"), Boards->InjectEntry(TEXT("NOWHERE"), FText::FromString(TEXT("Y"))));
	Boards->Step(1.0f);
	Boards->Step(1.0f);
	const FDreamCityBoardView View = Boards->GetBoardView(TEXT("PLAZA_BOARD"));
	TestTrue(FString::Printf(TEXT("two beats on, the game's line on the board and holding it (%s)"), *Words(View)),
		View.Lines.Num() == 3 && View.Lines[1].bInjected && View.Lines[1].Text.ToString() == TEXT("X") && View.bHeld);
	return true;
}

#endif
