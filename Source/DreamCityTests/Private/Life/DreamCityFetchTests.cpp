// Copyright DreamMoon. All Rights Reserved.

// A delivery van standing at a shop's door near the players (Traffic.md, Duties): someone comes out of the door, walks to
// the van, stands by it as long as the crowd's FetchStand and goes back in at the door; none comes out for a van far off.

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityPlaces.h"
#include "DreamCityProject.h"
#include "DreamCityTrafficComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFetchTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFetchTest, "DreamCity.Life.Traffic.SomeoneComesOutOfTheShopToADeliveryVanAndGoesBackIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFetchTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = DreamCityTests::Doors::Grammar;
	Files.Texts[TEXT("Lib/kits/Box.dck")] = DreamCityTests::Doors::Kit;
	FString& Town = Files.Texts[TEXT("Cities/Small.dct")];
	Town = Town.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };"));
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), Compiled.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return true; });
	if (!TestFalse(TEXT("its cafes"), Data->Shops.IsEmpty()))
	{
		return false;
	}
	const FDreamCityShop& Shop = Data->Shops[0];
	const FDreamCityConnection& Door = Data->Connections[Shop.Doors[0]];
	const FDreamCityPoint* Way = Data->Points.FindByPredicate([&Door](const FDreamCityPoint& Each) { return Each.Id == Door.Source; });
	if (!TestNotNull(TEXT("its door's point"), Way))
	{
		return false;
	}

	DreamCityTests::FPhysicsWorld World;
	AActor* Holder = World.Get().SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = Data.Get();
	Crowd->bActors = false;
	Crowd->MaxPeople = 0;
	Crowd->FetchStand = 8.0f;
	FDreamCityViewer Viewer;
	Viewer.Location = Way->Location + FVector(0.0, 0.0, 1000.0);
	Viewer.Forward = FVector::UpVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
	Crowd->SetViewers({ Viewer });
	Holder->SetRootComponent(Crowd);
	Crowd->RegisterComponent();
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	const auto Run = [&](const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 0.1)
		{
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
	};
	Run(1.0);
	const auto Tell = [&](const FVector& Where, const bool bEnd)
	{
		FDreamCityDutyEvent Payload;
		Payload.Lot = Shop.Shop.Lot;
		Payload.bEnd = bEnd;
		FDreamCityAgentEvent Event;
		Event.Tag = DreamCity::Tags::VehicleDelivering;
		Event.Location = Where;
		Event.Payload = FInstancedStruct::Make(Payload);
		Agents->Tell(MoveTemp(Event));
	};

	// A van at the kerb out from the door, on its side of the road as a delivery stands: a third of the way over from the door's
	// sidewalk to the one across the road.
	const FDreamCityWalkGraph& Walks = Crowd->GetSim()->GetWalks();
	int32 NearEdge = INDEX_NONE;
	int32 FarEdge = INDEX_NONE;
	double NearAt = 0.0;
	double FarAt = 0.0;
	if (!TestTrue(TEXT("the sidewalks either side of the road"), FDreamCityPlaces::FindWalk(Walks, Way->Location, 1000.0, NearEdge, NearAt)
		&& FDreamCityPlaces::FindWalk(Walks, Way->Location + Way->Forward * 2500.0, 1500.0, FarEdge, FarAt) && NearEdge != FarEdge))
	{
		return false;
	}
	const FVector Near = Walks.PointAt(NearEdge, NearAt);
	const FVector Across = Walks.PointAt(FarEdge, Walks.NearestAlong(FarEdge, Near));
	FVector Van = Near + (Across - Near) / 3.0;
	Van.Z = Way->Location.Z;
	AddInfo(FString::Printf(TEXT("the van %.0f cm out from the door, the road %.0f cm over between the sidewalks"), FVector::Dist2D(Van, Way->Location), FVector::Dist2D(Near, Across)));
	Tell(Van, false);
	Run(0.2);
	TestEqual(TEXT("someone comes out to it"), Crowd->NumFetching(), 1);
	const FDreamCityPerson* Person = nullptr;
	double Nearest = TNumericLimits<double>::Max();
	double StoodFor = 0.0;
	bool bWasOut = false;
	for (int32 Tenth = 0; Tenth < 600 && Crowd->NumFetching() > 0; ++Tenth)
	{
		Run(0.1);
		Person = nullptr;
		Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Each) { Person = &Each; });
		if (Person)
		{
			const double Away = FVector::Dist2D(Crowd->GetSim()->LocationOf(Person->Place), Van);
			Nearest = FMath::Min(Nearest, Away);
			// Stood on the sidewalk by it -- the van stands in the road, a few metres out.
			StoodFor += Away < 700.0 && Person->Speed < 10.0 ? 0.1 : 0.0;
			bWasOut = true;
		}
	}
	TestTrue(FString::Printf(TEXT("they walk to the van: %.0f cm from it at the nearest"), Nearest), bWasOut && Nearest < 700.0);
	TestTrue(FString::Printf(TEXT("stand by it as long as told: %.1f s"), StoodFor), StoodFor >= 7.0 && StoodFor <= 10.0);
	TestEqual(TEXT("and go back in at the door"), Crowd->NumFetching(), 0);
	TestEqual(TEXT("gone in, nobody left about"), Crowd->GetSim()->GetPeople().Num(), 0);

	// A van far from the players: nobody comes out.
	Viewer.Location = Way->Location + FVector(50000.0, 0.0, 1000.0);
	Crowd->SetViewers({ Viewer });
	Tell(Van, false);
	Run(0.5);
	TestEqual(TEXT("for a van far off, nobody"), Crowd->NumFetching(), 0);
	return true;
}
}

#endif
