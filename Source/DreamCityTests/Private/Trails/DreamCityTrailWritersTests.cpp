// Copyright DreamMoon. All Rights Reserved.

// What treads on the trodden ground besides the player: a walker's piece behind it, a vehicle's four wheels, only what is at
// the player's height (the map is flat), the nearest first; a writer component treading where its actor goes; and a city's
// crowd and traffic writing while they are registered.

#include "Components/SceneComponent.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrails.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTrailWritersTests
{
	FDreamCityTrailStamp At(const FVector2D& Where, const double Z = FDreamCityTrailStamp::UnknownZ)
	{
		FDreamCityTrailStamp Stamp;
		Stamp.From = Where;
		Stamp.To = Where;
		Stamp.Z = Z;
		return Stamp;
	}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailWalkerTest, "DreamCity.Trails.Writers.AWalkerTreadsBehindItAndAVehicleOnItsFourWheels",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailWalkerTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	// Walking north at 1.5 m/s, a 60th of a second.
	const FTransform Walking(FRotator(0.0, 90.0, 0.0), FVector(100.0, 200.0, 30.0));
	const FDreamCityTrailStamp Walker = WalkerStamp(Walking, 150.0, 1.0 / 60.0);
	TestTrue(TEXT("a walker's piece runs from where it was a frame ago to where it is"), Walker.To.Equals(FVector2D(100.0, 200.0)) && Walker.From.Equals(FVector2D(100.0, 197.5), 1e-6));
	TestTrue(TEXT("the way it goes, at its feet, as a person treads"), Walker.Direction.Equals(FVector2D(0.0, 1.0), 1e-6) && Walker.Z == 30.0 && Walker.Weight == 0.5f && Walker.Radius == 20.0f);

	// A car 450 by 180 facing east at the origin, driving 10 m/s.
	TArray<FDreamCityTrailStamp> Wheels;
	WheelStamps(FTransform(FVector::ZeroVector), 450.0, 180.0, 1000.0, 0.1, Wheels);
	bool bCorners = Wheels.Num() == 4;
	for (const FVector2D Corner : { FVector2D(112.5, 75.0), FVector2D(112.5, -75.0), FVector2D(-112.5, 75.0), FVector2D(-112.5, -75.0) })
	{
		bCorners &= Wheels.ContainsByPredicate([&Corner](const FDreamCityTrailStamp& Wheel)
		{
			return Wheel.To.Equals(Corner, 1e-6) && Wheel.From.Equals(Corner - FVector2D(100.0, 0.0), 1e-6) && Wheel.Radius == 15.0f && Wheel.Weight == 1.0f;
		});
	}
	TestTrue(TEXT("a vehicle treads on four wheels, a quarter of its length in from each end and 15 cm in from each side"), bCorners);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailHeightTest, "DreamCity.Trails.Writers.OnlyWhatIsAtThePlayersHeightTreadsNearestFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailHeightTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { RemoveWriter(World, TEXT("Heights")); World->DestroyWorld(false); };
	AddWriter(World, TEXT("Heights"), [](const UWorld&, const FVector2D&, double, TArray<FDreamCityTrailStamp>& Out)
	{
		Out.Add(At(FVector2D(10.0, 0.0), 120.0));
		Out.Add(At(FVector2D(20.0, 0.0), 650.0));
		Out.Add(At(FVector2D(30.0, 0.0)));
	});
	TArray<FDreamCityTrailStamp> Stamps;
	StampsNear(*World, FVector2D::ZeroVector, 6400.0, 10, Stamps, nullptr, 0.0, 300.0);
	TestTrue(TEXT("a piece on a bridge over the player treads on nothing it sees; one at its height, or of no known height, does"),
		Stamps.Num() == 2 && Stamps[0].To.X == 10.0 && Stamps[1].To.X == 30.0);
	Stamps.Reset();
	StampsNear(*World, FVector2D::ZeroVector, 6400.0, 10, Stamps);
	TestEqual(TEXT("where the player's feet are not known, all of them"), Stamps.Num(), 3);

	TArray<FDreamCityTrailStamp> Many = { At(FVector2D(500.0, 0.0)), At(FVector2D(5.0, 0.0)), At(FVector2D(300.0, 0.0)), At(FVector2D(50.0, 0.0)) };
	KeepNearest(Many, FVector2D::ZeroVector, 2);
	TestTrue(TEXT("of more than the most, the nearest, as they were in order"), Many.Num() == 2 && Many[0].To.X == 5.0 && Many[1].To.X == 50.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrailWriterComponentTest, "DreamCity.Trails.Writers.AWriterTreadsWhereItsActorGoesAndACitysCrowdAndTrafficWrite",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTrailWriterComponentTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Trails;
	UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);
	ON_SCOPE_EXIT { World->DestroyWorld(false); };
	AActor* Cart = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Cart);
	Cart->SetRootComponent(Root);
	Root->RegisterComponent();
	Cart->SetActorLocation(FVector(0.0, 0.0, 0.0));
	UDreamCityTrailWriterComponent* Writer = NewObject<UDreamCityTrailWriterComponent>(Cart);
	Writer->bOnGround = false;
	Writer->Radius = 40.0f;
	Writer->Weight = 1.0f;
	Writer->RegisterComponent();

	TArray<FDreamCityTrailStamp> Stamps;
	StampsNear(*World, FVector2D::ZeroVector, 6400.0, 10, Stamps);
	TestTrue(TEXT("first asked, where it stands"), Stamps.Num() == 1 && Stamps[0].From.Equals(FVector2D::ZeroVector) && Stamps[0].To.Equals(FVector2D::ZeroVector));
	Cart->SetActorLocation(FVector(80.0, 0.0, 0.0));
	Stamps.Reset();
	StampsNear(*World, FVector2D::ZeroVector, 6400.0, 10, Stamps);
	TestTrue(TEXT("then from where it was to where it went, as wide and as heavy as it says, the way it went"), Stamps.Num() == 1
		&& Stamps[0].From.Equals(FVector2D::ZeroVector) && Stamps[0].To.Equals(FVector2D(80.0, 0.0)) && Stamps[0].Radius == 40.0f
		&& Stamps[0].Weight == 1.0f && Stamps[0].Direction.Equals(FVector2D(1.0, 0.0), 1e-6));
	Writer->UnregisterComponent();
	TestFalse(TEXT("unregistered, it writes no more"), WritersOf(World).ContainsByPredicate([](const FName& Name) { return Name.ToString().StartsWith(TEXT("Writer_")); }));

	// A city's crowd and traffic write while they are registered.
	AActor* City = World->SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(City);
	UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(City);
	Crowd->RegisterComponent();
	Traffic->RegisterComponent();
	const TArray<FName> Writing = WritersOf(World);
	TestTrue(TEXT("a city's crowd and its traffic tread on the ground"), Writing.ContainsByPredicate([](const FName& Name) { return Name.ToString().StartsWith(TEXT("Crowd_")); })
		&& Writing.ContainsByPredicate([](const FName& Name) { return Name.ToString().StartsWith(TEXT("Traffic_")); }));
	Crowd->UnregisterComponent();
	Traffic->UnregisterComponent();
	TestTrue(TEXT("and gone, no more"), WritersOf(World).IsEmpty());
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
