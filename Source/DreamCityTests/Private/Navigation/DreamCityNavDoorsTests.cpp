// Copyright DreamMoon. All Rights Reserved.

// The doorways' areas and the filters a way is found with through them (Navigation.md, Doors): the public goes through no
// locked door, whoever has its key goes through it as through one that opens, and asked with no filter a locked door is
// gone through only where there is no other way.

#include "DreamCityNavigation.h"

#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "NavMesh/RecastNavMesh.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNavDoorsTests
{
	/** The filter's say of an area, if it says anything of it. */
	const FNavigationFilterArea* SayOf(const UNavigationQueryFilter& Filter, const UClass* Area)
	{
		return Filter.Areas.FindByPredicate([Area](const FNavigationFilterArea& Each) { return Each.AreaClass == Area; });
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavDoorFiltersTest, "DreamCity.Navigation.Doors.ThePublicGoesThroughNoLockedDoorAndAKeyholderThroughAny",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavDoorFiltersTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::Navigation;
		TestTrue(TEXT("the public's filter"), FilterFor(false) == UDreamCityNavFilterPublic::StaticClass());
		TestTrue(TEXT("a keyholder's filter"), FilterFor(true) == UDreamCityNavFilterKeyholder::StaticClass());

		UDreamCityNavAreaDoor& Door = *GetMutableDefault<UDreamCityNavAreaDoor>();
		const UDreamCityNavAreaDoorLocked& Locked = *GetDefault<UDreamCityNavAreaDoorLocked>();
		TestEqual(TEXT("a shut door walked as the ground"), Door.DefaultCost, 1.0f);
		TestTrue(TEXT("and a moment to open it"), Door.GetFixedAreaEnteringCost() > 0.0f);
		TestEqual(TEXT("a locked door, asked with no filter, gone through only where there is no other way"), Locked.DefaultCost, UDreamCityNavAreaDoorLocked::LockedCost);

		const FNavigationFilterArea* Public = SayOf(*GetDefault<UDreamCityNavFilterPublic>(), UDreamCityNavAreaDoorLocked::StaticClass());
		TestTrue(TEXT("the public: no way through a locked door"), Public && Public->bIsExcluded);
		TestNull(TEXT("the public: a shut door as it is"), SayOf(*GetDefault<UDreamCityNavFilterPublic>(), UDreamCityNavAreaDoor::StaticClass()));

		const FNavigationFilterArea* Keyholder = SayOf(*GetDefault<UDreamCityNavFilterKeyholder>(), UDreamCityNavAreaDoorLocked::StaticClass());
		if (TestNotNull(TEXT("a keyholder: says what a locked door costs"), Keyholder))
		{
			TestFalse(TEXT("a keyholder: a way through it"), static_cast<bool>(Keyholder->bIsExcluded));
			TestTrue(TEXT("a keyholder: walked as a door that opens"), Keyholder->bOverrideTravelCost && FMath::IsNearlyEqual(Keyholder->TravelCostOverride, Door.DefaultCost));
			TestTrue(TEXT("a keyholder: a moment to open it, as any door"), Keyholder->bOverrideEnteringCost
				&& FMath::IsNearlyEqual(Keyholder->EnteringCostOverride, Door.GetFixedAreaEnteringCost()));
		}
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNavCrowdBudgetTest, "DreamCity.Navigation.Filters.TheCrowdsSearchesOpenFewNodesAGamesCharactersTheMeshsAll",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityNavCrowdBudgetTest::RunTest(const FString& Parameters)
	{
		using namespace DreamCity::Navigation;
		TestTrue(TEXT("the crowd's public filter, the public's"), FilterFor(false, true) == UDreamCityNavFilterCrowdPublic::StaticClass()
			&& UDreamCityNavFilterCrowdPublic::StaticClass()->IsChildOf(UDreamCityNavFilterPublic::StaticClass()));
		TestTrue(TEXT("the crowd's keyholder filter, a keyholder's"), FilterFor(true, true) == UDreamCityNavFilterCrowdKeyholder::StaticClass()
			&& UDreamCityNavFilterCrowdKeyholder::StaticClass()->IsChildOf(UDreamCityNavFilterKeyholder::StaticClass()));

		// A mesh that lets a search open what a city's does: each filter as a search over it is made with.
		DreamCityTests::FPhysicsWorld World;
		FActorSpawnParameters Spawn;
		Spawn.ObjectFlags = RF_Transient;
		ARecastNavMesh* Mesh = World.Get().SpawnActor<ARecastNavMesh>(Spawn);
		if (!TestNotNull(TEXT("a navigation mesh"), Mesh))
		{
			return false;
		}
		Mesh->DefaultMaxSearchNodes = 65535.0f;
		Mesh->RecreateDefaultFilter();
		const auto NodesOf = [Mesh](const TSubclassOf<UNavigationQueryFilter> Class)
		{
			const FSharedConstNavQueryFilter Filter = UNavigationQueryFilter::GetQueryFilter(*Mesh, nullptr, Class);
			return Filter.IsValid() ? static_cast<int32>(Filter->GetMaxSearchNodes()) : -1;
		};
		TestEqual(TEXT("the crowd, as the public"), NodesOf(FilterFor(false, true)), CrowdSearchNodes);
		TestEqual(TEXT("the crowd, with keys"), NodesOf(FilterFor(true, true)), CrowdSearchNodes);
		TestEqual(TEXT("a game's character, as the public: the mesh's all"), NodesOf(FilterFor(false)), 65535);
		TestEqual(TEXT("a game's character, with keys: the mesh's all"), NodesOf(FilterFor(true)), 65535);
		return true;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS
