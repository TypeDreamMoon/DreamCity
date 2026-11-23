// Copyright DreamMoon. All Rights Reserved.

// Who else hears of a city's cells drawn and gone (DreamCity::Drawn::OnDrawn, OnGone): every listener, of the editor's
// worlds as well as a game's -- what a city's far view hides its proxies by.

#include "DreamCityData.h"
#include "DreamCityDrawnCells.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDrawnListenersTests
{
	/** What two listeners heard: cells drawn and gone, by owner and cell. */
	struct FHeard
	{
		TArray<TPair<const UObject*, FIntPoint>> Drawn[2];
		TArray<TPair<const UObject*, FIntPoint>> Gone[2];
		FDelegateHandle DrawnHandles[2];
		FDelegateHandle GoneHandles[2];

		FHeard()
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				DrawnHandles[Index] = DreamCity::Drawn::OnDrawn().AddLambda([this, Index](const FDreamCityDrawnCell& Cell) { Drawn[Index].Emplace(Cell.Owner, Cell.Cell); });
				GoneHandles[Index] = DreamCity::Drawn::OnGone().AddLambda([this, Index](const UObject& Owner, const FIntPoint& Cell) { Gone[Index].Emplace(&Owner, Cell); });
			}
		}

		~FHeard()
		{
			for (int32 Index = 0; Index < 2; ++Index)
			{
				DreamCity::Drawn::OnDrawn().Remove(DrawnHandles[Index]);
				DreamCity::Drawn::OnGone().Remove(GoneHandles[Index]);
			}
		}
	};

	/** A drawer of World's telling a cell of City drawn and then gone, as Heard hears it. */
	void TellInto(UWorld& World, const UDreamCityData& City, FAutomationTestBase& Test, const TCHAR* Which)
	{
		FHeard Heard;
		AActor* Drawer = World.SpawnActor<AActor>();
		FDreamCityDrawnCell Cell;
		Cell.City = &City;
		Cell.Owner = Drawer;
		Cell.Cell = FIntPoint(5, -2);
		DreamCity::Drawn::TellDrawn(Cell);
		DreamCity::Drawn::TellGone(*Drawer, Cell.Cell);
		for (int32 Index = 0; Index < 2; ++Index)
		{
			Test.TestTrue(FString::Printf(TEXT("%s: listener %d heard it drawn"), Which, Index),
				Heard.Drawn[Index].Num() == 1 && Heard.Drawn[Index][0].Key == Drawer && Heard.Drawn[Index][0].Value == FIntPoint(5, -2));
			Test.TestTrue(FString::Printf(TEXT("%s: listener %d heard it gone"), Which, Index),
				Heard.Gone[Index].Num() == 1 && Heard.Gone[Index][0].Key == Drawer && Heard.Gone[Index][0].Value == FIntPoint(5, -2));
		}
		// A cell of no city is no city's: told to nobody.
		Cell.City = nullptr;
		DreamCity::Drawn::TellDrawn(Cell);
		Test.TestEqual(FString::Printf(TEXT("%s: a cell of no city told to nobody"), Which), Heard.Drawn[0].Num(), 1);
		Drawer->Destroy();
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDrawnListenersTest, "DreamCity.Far.Drawn.EveryListenerHearsOfACellDrawnAndGoneInAnyWorld",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityDrawnListenersTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>());
		{
			DreamCityTests::FPhysicsWorld Game;
			TellInto(Game.Get(), *City, *this, TEXT("a game"));
		}
		UWorld* Editor = UWorld::CreateWorld(EWorldType::Editor, false);
		TellInto(*Editor, *City, *this, TEXT("the editor"));
		Editor->DestroyWorld(false);
		return true;
	}
}

#endif
