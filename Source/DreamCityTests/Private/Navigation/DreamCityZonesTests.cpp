// Copyright DreamMoon. All Rights Reserved.

// A world's zones (Navigation.md, Regions): the world's region state as it begins, every region open until a game says which
// are; then those alone, and a block of no region always; told once to whatever keeps shut by them, the version moved on
// first, and not told again for the same.

#include "DreamCityRegionState.h"
#include "DreamCityZonesSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityZonesTests
{
	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZonesTest, "DreamCity.Navigation.Regions.AWorldsZonesOpenWhatAGameSaysAndTellWhatKeepsShutByThem",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityZonesTest::RunTest(const FString& Parameters)
	{
		{
			DreamCityTests::FPhysicsWorld World;
			const UWorld& Of = World.Get();
			UDreamCityZonesSubsystem* Zones = UDreamCityZonesSubsystem::Get(&Of);
			if (!TestNotNull(TEXT("the world's zones"), Zones))
			{
				return false;
			}
			TestTrue(TEXT("the world's region state"), DreamCity::Regions::StateOf(Of) == Zones);
			TestTrue(TEXT("every region open until a game says"), Zones->AreAllOpen() && DreamCity::Regions::IsOpen(Of, TEXT("R2")));

			int32 Told = 0;
			uint32 SeenVersion = 0;
			const FDelegateHandle Hearing = DreamCity::Regions::OnChanged().AddLambda([&](const UWorld& Changed)
			{
				if (&Changed == &Of)
				{
					++Told;
					SeenVersion = DreamCity::Regions::StateOf(Of) ? DreamCity::Regions::StateOf(Of)->GetRegionsVersion() : 0;
				}
			});
			const uint32 Before = Zones->GetRegionsVersion();
			Zones->SetOpenZones({ TEXT("R1"), TEXT("Hub") });
			TestEqual(TEXT("told once"), Told, 1);
			TestTrue(TEXT("the version moved on before it was told"), SeenVersion == Before + 1);
			TestTrue(TEXT("those said open"), DreamCity::Regions::IsOpen(Of, TEXT("R1")) && DreamCity::Regions::IsOpen(Of, TEXT("Hub")));
			TestFalse(TEXT("another shut"), DreamCity::Regions::IsOpen(Of, TEXT("R2")));
			TestTrue(TEXT("a block of no region open"), DreamCity::Regions::IsOpen(Of, NAME_None));
			TestEqual(TEXT("open, sorted"), Zones->GetOpenZones(), TArray<FName>{ TEXT("Hub"), TEXT("R1") });
			Zones->SetOpenZones({ TEXT("Hub"), TEXT("R1") });
			TestEqual(TEXT("the same again: not told"), Told, 1);
			Zones->OpenAllZones();
			TestTrue(TEXT("all open again, told"), Told == 2 && DreamCity::Regions::IsOpen(Of, TEXT("R2")));
			DreamCity::Regions::OnChanged().Remove(Hearing);
		}
		return true;
	}
}

#endif
