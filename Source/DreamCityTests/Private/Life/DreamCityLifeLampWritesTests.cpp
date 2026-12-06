// Copyright DreamMoon. All Rights Reserved.

// A vehicle's lamps reach what draws it -- its instance or its actor -- as the traffic lights them, and only a vehicle whose
// lamps changed is written again: never every vehicle every frame.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityData.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleLook.h"
#include "DreamCityVehicleSim.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeLampWritesTests
{
	constexpr float Frame = 1.0f / 60.0f;

	/** Where the viewer stands: by the avenue, west of its junction, 5 m up. */
	const FVector Standing(-8000.0, -1500.0, 500.0);

	/** Traffic on the avenue round the viewer, its vehicles carrying the look: instances, and actors near the viewer. */
	UDreamCityTrafficComponent* TrafficIn(UWorld& World, UDreamCityData& City)
	{
		AActor* Holder = World.SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->City = &City;
		Traffic->MaxVehicles = 30;
		Traffic->Density = 20.0f;
		Traffic->SpawnRadius = 15000.0f;
		Traffic->MinSpawnDistance = 3000.0f;
		Traffic->DespawnRadius = 18000.0f;
		Traffic->ActorRadius = 4000.0f;
		Traffic->MaxActors = 8;
		Traffic->PhysicsRadius = 0.0f;
		Traffic->MaxBodies = 0;
		FDreamCityVehicleType& Type = Traffic->Vehicles.AddDefaulted_GetRef();
		Type.Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		Type.Weight = 1.0f;
		Type.Look = EDreamCityVehicleLookRule::DreamCity;
		FDreamCityViewer Viewer;
		Viewer.Location = Standing;
		Viewer.Forward = FVector::ForwardVector;
		Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		Traffic->SetViewers({ Viewer });
		Holder->SetRootComponent(Traffic);
		Traffic->RegisterComponent();
		return Traffic;
	}

	/** What draws each vehicle, by number: its instance's kind and index, or its actor; and its lamps. */
	struct FDrawnAs
	{
		int32 Kind = INDEX_NONE;
		int32 Instance = INDEX_NONE;
		const AActor* Actor = nullptr;
		uint16 Lamps = 0;

		bool SameAs(const FDrawnAs& Other) const
		{
			return Kind == Other.Kind && Instance == Other.Instance && Actor == Other.Actor;
		}
	};

	TMap<uint32, FDrawnAs> DrawnNow(const UDreamCityTrafficComponent& Traffic)
	{
		TMap<uint32, FDrawnAs> Out;
		const FDreamCityVehicleSim& Sim = *Traffic.GetSim();
		Sim.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
		{
			FDrawnAs As;
			As.Lamps = Vehicle.Lamps;
			if (!Traffic.GetDrawnInstance(Slot, As.Kind, As.Instance))
			{
				As.Kind = INDEX_NONE;
				As.Instance = INDEX_NONE;
				As.Actor = Traffic.GetVehicleActor(Slot);
			}
			if (As.Instance != INDEX_NONE || As.Actor)
			{
				Out.Add(Vehicle.Number, As);
			}
		});
		return Out;
	}

	/** The look an instance of the traffic carries, as its custom data. */
	DreamCity::Traffic::FDreamCityVehicleLook InstanceLook(const UDreamCityTrafficComponent& Traffic, const int32 Kind, const int32 Instance)
	{
		using namespace DreamCity::Traffic;
		const UInstancedStaticMeshComponent* Mesh = Traffic.GetMeshes()[Kind];
		const int32 First = Instance * VehicleLookFloats;
		return Mesh->PerInstanceSMCustomData.IsValidIndex(First + VehicleLookFloats - 1)
			? FDreamCityVehicleLook::FromFloats(MakeArrayView(Mesh->PerInstanceSMCustomData).Mid(First, VehicleLookFloats)) : FDreamCityVehicleLook();
	}
}

namespace DreamCityLifeLampWritesTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeLampWritesTest, "DreamCity.Life.Lamps.OnlyAVehicleWhoseLampsChangedIsWrittenAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeLampWritesTest::RunTest(const FString& Parameters)
{
	namespace Bit = DreamCity::Traffic::VehicleFlags;
	constexpr uint32 Driven = Bit::Brake | Bit::TurnLeft | Bit::TurnRight | Bit::Reversing;
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentAvenue(*this));
	DreamCityTests::FPhysicsWorld World;
	UDreamCityTrafficComponent* Traffic = TrafficIn(World.Get(), *City);
	for (int32 Index = 0; Index < 90; ++Index)
	{
		Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
		World.Tick(Frame);
	}
	int32 Changed = 0;
	int32 Written = 0;
	int32 Drawn = 0;
	int32 Wrong = 0;
	int32 Instances = 0;
	int32 Actors = 0;
	for (int32 Index = 0; Index < 60 * 20; ++Index)
	{
		const TMap<uint32, FDrawnAs> Before = DrawnNow(*Traffic);
		const int32 WritesBefore = Traffic->GetLampWrites();
		Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
		World.Tick(Frame);
		const TMap<uint32, FDrawnAs> After = DrawnNow(*Traffic);
		// Of the vehicles drawn by the same instance or actor as before, those whose lamps changed: each written again once.
		int32 ChangedNow = 0;
		for (const TPair<uint32, FDrawnAs>& Each : After)
		{
			const FDrawnAs* Was = Before.Find(Each.Key);
			if (Was && Was->SameAs(Each.Value))
			{
				ChangedNow += Was->Lamps != Each.Value.Lamps ? 1 : 0;
			}
			// What draws it carries its lamps as the traffic has them.
			const uint32 Shown = Each.Value.Actor ? DreamCity::Traffic::VehicleLookOn(*Each.Value.Actor).Flags : InstanceLook(*Traffic, Each.Value.Kind, Each.Value.Instance).Flags;
			Wrong += (Shown & Driven) == (uint32(Each.Value.Lamps) & Driven) ? 0 : 1;
			Instances += Each.Value.Actor ? 0 : 1;
			Actors += Each.Value.Actor ? 1 : 0;
		}
		Changed += ChangedNow;
		Written += Traffic->GetLampWrites() - WritesBefore;
		Drawn += After.Num();
	}
	TestTrue(FString::Printf(TEXT("vehicles drawn as instances (%d) and as actors (%d)"), Instances, Actors), Instances > 0 && Actors > 0);
	TestTrue(FString::Printf(TEXT("their lamps change as they drive (%d times)"), Changed), Changed > 50);
	TestEqual(TEXT("each drawn with its lamps as the traffic has them"), Wrong, 0);
	TestEqual(TEXT("written again once each time its lamps changed, and no other time"), Written, Changed);
	TestTrue(FString::Printf(TEXT("far fewer writes than vehicles drawn (%d of %d)"), Written, Drawn), Written * 10 < Drawn);
	return true;
}
}

#endif
