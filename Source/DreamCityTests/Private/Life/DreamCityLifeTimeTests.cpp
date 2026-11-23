// Copyright DreamMoon. All Rights Reserved.

// The city's one time, told by a game: the city's clock follows a game's time source -- its hour every frame, a jump where it
// says one or its hour leaps -- and the night goes by it, not by the level's sun; and when the time jumps far, or the city
// is dealt again, the traffic's vehicles and the crowd's people no player sees are dealt again for the new hour, those they
// see going on as they were -- and asked, those too at once -- the same for the same seed.

#include "Components/DirectionalLightComponent.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityNight.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Life/DreamCityLifeTestTimeSource.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeTimeTests
{
	constexpr float Frame = 1.0f / 30.0f;

	/** A clock that stands where it is set, driven by a time source or not. */
	class FDrivenClock final : public IDreamCityClock
	{
	public:
		double Hour = 8.0;
		bool bDriven = true;

		virtual double GetClockHour() const override
		{
			return Hour;
		}

		virtual void SetClockHour(const double In) override
		{
			Hour = In;
		}

		virtual bool IsClockDriven() const override
		{
			return bDriven;
		}
	};

	FDreamCityViewer Viewer()
	{
		FDreamCityViewer Out;
		Out.Location = FVector(0.0, 0.0, 1000.0);
		Out.Forward = FVector::ForwardVector;
		Out.HalfFieldOfView = FMath::DegreesToRadians(45.0);
		return Out;
	}

	/** The traffic and the crowd of the grid, kept round one viewer, as drawn far off. */
	struct FStreets
	{
		UDreamCityTrafficComponent* Traffic = nullptr;
		UDreamCityCrowdComponent* Crowd = nullptr;

		FStreets(UWorld& World, UDreamCityData& City)
		{
			AActor* ForTraffic = World.SpawnActor<AActor>();
			Traffic = NewObject<UDreamCityTrafficComponent>(ForTraffic);
			Traffic->City = &City;
			Traffic->bActors = false;
			Traffic->MaxVehicles = 40;
			Traffic->Density = 30.0f;
			Traffic->SpawnRadius = 15000.0f;
			Traffic->MinSpawnDistance = 3000.0f;
			Traffic->DespawnRadius = 18000.0f;
			Traffic->SetViewers({ Viewer() });
			ForTraffic->SetRootComponent(Traffic);
			Traffic->RegisterComponent();

			AActor* ForCrowd = World.SpawnActor<AActor>();
			Crowd = NewObject<UDreamCityCrowdComponent>(ForCrowd);
			Crowd->City = &City;
			Crowd->bActors = false;
			Crowd->MaxPeople = 80;
			// As many at any hour: what is dealt again, not how many their routines have out.
			Crowd->bLifeDensity = false;
			Crowd->Density = 60.0f;
			Crowd->SpawnRadius = 15000.0f;
			Crowd->MinSpawnDistance = 3000.0f;
			Crowd->DespawnRadius = 18000.0f;
			Crowd->SetViewers({ Viewer() });
			ForCrowd->SetRootComponent(Crowd);
			Crowd->RegisterComponent();
		}

		void Tick(DreamCityTests::FPhysicsWorld& World, const int32 Frames) const
		{
			for (int32 Index = 0; Index < Frames; ++Index)
			{
				Traffic->TickComponent(Frame, LEVELTICK_All, nullptr);
				Crowd->TickComponent(Frame, LEVELTICK_All, nullptr);
				World.Tick(Frame);
			}
		}

		/** Each vehicle and person there is, by number, and whether the viewer sees them. */
		void Seen(TMap<uint32, bool>& OutVehicles, TMap<uint32, bool>& OutPeople) const
		{
			const TArray<FDreamCityViewer> Viewers = { Viewer() };
			const FDreamCityVehicleSim& Vehicles = *Traffic->GetSim();
			Vehicles.GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle& Vehicle)
			{
				const double Length = Vehicles.GetKinds()[Vehicle.Kind].Length;
				OutVehicles.Add(Vehicle.Number, DreamCity::Agents::IsSeen(Vehicles.TransformOf(Slot, 1.0).GetLocation(), Length * 0.5, Viewers, Vehicles.GetSettings().ViewDistance));
			});
			const FDreamCityCrowdSim& People = *Crowd->GetSim();
			People.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				OutPeople.Add(Person.Number, Person.bKept || DreamCity::Agents::IsSeen(People.LocationOf(Person.Place), People.GetKinds()[Person.Kind].Radius, Viewers, People.GetSettings().ViewDistance));
			});
		}
	};

	/** Of those there were, how many are there still, of those seen and those not. */
	void StillThere(const TMap<uint32, bool>& Was, const TMap<uint32, bool>& Now, int32& OutSeen, int32& OutSeenKept, int32& OutUnseen, int32& OutUnseenKept)
	{
		OutSeen = OutSeenKept = OutUnseen = OutUnseenKept = 0;
		for (const TPair<uint32, bool>& Each : Was)
		{
			const bool bThere = Now.Contains(Each.Key);
			(Each.Value ? OutSeen : OutUnseen) += 1;
			(Each.Value ? OutSeenKept : OutUnseenKept) += bThere ? 1 : 0;
		}
	}
}

namespace DreamCityLifeTimeTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeTimeSourceTest, "DreamCity.Life.Time.TheCityClockFollowsAGamesTimeSource",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeTimeSourceTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("a game world has the city's agents subsystem"), Agents))
	{
		return true;
	}

	// None set: the clock its own, a jump only where the hour is set a quarter of an hour or more off.
	TestFalse(TEXT("no time source at first"), Agents->HasTimeSource());
	TestEqual(TEXT("no rain said"), Agents->GetRain(), -1.0f);
	const int32 First = Agents->GetTimeJump().Serial;
	Agents->SetHourOfDay(Agents->GetHourOfDay() + 0.1f);
	TestEqual(TEXT("set six minutes on, no jump"), Agents->GetTimeJump().Serial, First);
	Agents->SetHourOfDay(Agents->GetHourOfDay() + 2.0f);
	TestEqual(TEXT("set two hours on, a jump"), Agents->GetTimeJump().Serial, First + 1);
	TestTrue(FString::Printf(TEXT("of two hours (%.3f)"), Agents->GetTimeJump().Hours), FMath::IsNearlyEqual(Agents->GetTimeJump().Hours, 2.0, 1e-3));

	// A game's clock: its hour every frame, the night's not set back on it.
	UDreamCityLifeTestTimeSource* Source = NewObject<UDreamCityLifeTestTimeSource>();
	Source->Hour = 20.0;
	Source->Rain = 0.4f;
	Agents->SetTimeSource(Source);
	Agents->Tick(Frame);
	TestTrue(TEXT("a time source set"), Agents->HasTimeSource());
	TestEqual(TEXT("the city's clock at its hour"), Agents->GetHourOfDay(), 20.0f, 1e-4f);
	TestEqual(TEXT("and its rain"), Agents->GetRain(), 0.4f);
	const IDreamCityClock* Clock = DreamCity::Night::ClockOf(&World.Get());
	TestTrue(TEXT("the world's clock, driven"), Clock && Clock->IsClockDriven());
	Agents->SetClockHour(3.0);
	Agents->Tick(Frame);
	TestEqual(TEXT("what the night says is not set back on it"), Agents->GetHourOfDay(), 20.0f, 1e-4f);

	// A jump where its hour leaps or it says one; none as it runs on.
	int32 Serial = Agents->GetTimeJump().Serial;
	Source->Hour = 20.1;
	Agents->Tick(Frame);
	TestEqual(TEXT("six minutes on, no jump"), Agents->GetTimeJump().Serial, Serial);
	Source->Hour = 23.0;
	Agents->Tick(Frame);
	TestEqual(TEXT("three hours on, a jump"), Agents->GetTimeJump().Serial, Serial + 1);
	TestTrue(FString::Printf(TEXT("of 2.9 hours (%.3f)"), Agents->GetTimeJump().Hours), FMath::IsNearlyEqual(Agents->GetTimeJump().Hours, 2.9, 1e-3));
	Source->Hour = 1.0;
	Agents->Tick(Frame);
	TestTrue(FString::Printf(TEXT("past midnight, two hours the short way round (%.3f)"), Agents->GetTimeJump().Hours), FMath::IsNearlyEqual(Agents->GetTimeJump().Hours, 2.0, 1e-3));
	Serial = Agents->GetTimeJump().Serial;
	++Source->Serial;
	Agents->Tick(Frame);
	TestEqual(TEXT("its jump serial changed, a jump though the hour did not"), Agents->GetTimeJump().Serial, Serial + 1);

	// Let go: the clock runs on from the hour it was.
	Agents->SetTimeSource(nullptr);
	Agents->Tick(Frame);
	TestFalse(TEXT("let go"), Agents->HasTimeSource());
	TestEqual(TEXT("running on from one in the morning"), Agents->GetHourOfDay(), 1.0f, 1e-2f);
	UObject* NotOne = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	Agents->SetTimeSource(NotOne);
	TestFalse(TEXT("what is no time source is taken as none"), Agents->HasTimeSource());

	// The night, a sun up in the morning: by the sun when the clock runs on its own, by the clock a time source drives.
	UWorld& Into = World.Get();
	IDreamCityClock* const Was = DreamCity::Night::ClockOf(&Into);
	FDrivenClock Driven;
	DreamCity::Night::SetClock(&Into, &Driven);
	ON_SCOPE_EXIT
	{
		DreamCity::Night::SetClock(&Into, Was);
	};
	ADirectionalLight* Sun = Into.SpawnActor<ADirectionalLight>();
	if (!TestNotNull(TEXT("a sun"), Sun))
	{
		return true;
	}
	Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sun->SetActorRotation(FRotator(-40.0, 30.0, 0.0));
	AActor* Owner = Into.SpawnActor<AActor>();
	UDreamCityNightComponent* Night = NewObject<UDreamCityNightComponent>(Owner);
	Night->bSetMaterials = false;
	Owner->SetRootComponent(Night);
	Night->RegisterComponent();
	Night->bFollowSun = true;
	Night->bFollowClock = true;
	Driven.Hour = 20.0;
	Night->Hour = 9.0f;
	Night->Refresh(FVector::ZeroVector);
	TestEqual(TEXT("a driven clock's hour over the sun's"), Night->Hour, 20.0f, 1e-4f);
	TestEqual(TEXT("the clock not set to the sun"), Driven.Hour, 20.0, 1e-6);
	Driven.bDriven = false;
	Night->Hour = 9.0f;
	Driven.Hour = 9.0;
	Night->Refresh(FVector::ZeroVector);
	TestEqual(TEXT("a clock of its own: the sun's hour, as it always was"), Night->Hour, static_cast<float>(12.0 - 50.0 / 15.0), 1e-4f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeTimeJumpTest, "DreamCity.Life.Time.AJumpDealsAgainWhatNoPlayerSees",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeTimeJumpTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> City(DreamCityTests::BakeAgentGrid(*this));
	// One run: the city filled, then its time jumped as Jump says; how it stands just after and once dealt again.
	const auto Run = [&](const TFunctionRef<void(UDreamCityAgentsSubsystem&)> Jump, TMap<uint32, bool>& OutVehicles, TMap<uint32, bool>& OutPeople,
		TMap<uint32, bool>& OutVehiclesAfter, TMap<uint32, bool>& OutPeopleAfter, int32& OutVehiclesLater, int32& OutPeopleLater, uint32& OutDigest)
	{
		for (TMap<uint32, bool>* Each : { &OutVehicles, &OutPeople, &OutVehiclesAfter, &OutPeopleAfter })
		{
			Each->Reset();
		}
		DreamCityTests::FPhysicsWorld World;
		UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
		const FStreets Streets(World.Get(), *City);
		Streets.Tick(World, 90);
		Streets.Seen(OutVehicles, OutPeople);
		const int32 Before = Agents->GetTimeJump().Serial;
		Jump(*Agents);
		AddInfo(FString::Printf(TEXT("jumped %d time(s), %.2f h, dealt again %d"), Agents->GetTimeJump().Serial - Before, Agents->GetTimeJump().Hours, Agents->GetTimeJump().bRedeal ? 1 : 0));
		Streets.Tick(World, 1);
		AddInfo(FString::Printf(TEXT("a frame on, the crowd dealing again %d, the traffic %d"), Streets.Crowd->GetSim()->IsRedealing() ? 1 : 0, Streets.Traffic->GetSim()->IsRedealing() ? 1 : 0));
		Streets.Seen(OutVehiclesAfter, OutPeopleAfter);
		Streets.Tick(World, 30 * 10);
		OutVehiclesLater = Streets.Traffic->GetSim()->GetVehicles().Num();
		OutPeopleLater = Streets.Crowd->GetSim()->GetPeople().Num();
		OutDigest = HashCombine(Streets.Traffic->GetSim()->Digest(), Streets.Crowd->GetSim()->Digest());
	};
	int32 Seen = 0, SeenKept = 0, Unseen = 0, UnseenKept = 0;
	TMap<uint32, bool> Vehicles, People, VehiclesAfter, PeopleAfter;
	int32 VehiclesLater = 0, PeopleLater = 0;
	uint32 Digest = 0;

	// A little: nothing dealt again.
	Run([](UDreamCityAgentsSubsystem& Agents) { Agents.SetHourOfDay(Agents.GetHourOfDay() + 0.3f); }, Vehicles, People, VehiclesAfter, PeopleAfter, VehiclesLater, PeopleLater, Digest);
	StillThere(People, PeopleAfter, Seen, SeenKept, Unseen, UnseenKept);
	TestTrue(FString::Printf(TEXT("the grid has people seen (%d) and not (%d)"), Seen, Unseen), Seen > 0 && Unseen > 0);
	TestTrue(FString::Printf(TEXT("set 18 minutes on, those no player sees stay (%d of %d)"), UnseenKept, Unseen), UnseenKept * 10 >= Unseen * 9);

	// Three hours: those no player sees dealt again, those seen going on; the city filled again in a little while.
	const auto Far = [](UDreamCityAgentsSubsystem& Agents) { Agents.SetHourOfDay(Agents.GetHourOfDay() + 3.0f); };
	Run(Far, Vehicles, People, VehiclesAfter, PeopleAfter, VehiclesLater, PeopleLater, Digest);
	StillThere(People, PeopleAfter, Seen, SeenKept, Unseen, UnseenKept);
	TestEqual(TEXT("three hours on, no one unseen is still there"), UnseenKept, 0);
	TestTrue(FString::Printf(TEXT("and the people seen go on (%d of %d)"), SeenKept, Seen), Seen > 0 && SeenKept == Seen);
	StillThere(Vehicles, VehiclesAfter, Seen, SeenKept, Unseen, UnseenKept);
	TestTrue(FString::Printf(TEXT("the grid has vehicles unseen (%d)"), Unseen), Unseen > 0);
	TestEqual(TEXT("no vehicle unseen is still there"), UnseenKept, 0);
	TestEqual(TEXT("and the vehicles seen go on"), SeenKept, Seen);
	TestTrue(FString::Printf(TEXT("ten seconds on, the walkways full again (%d people, %d before)"), PeopleLater, People.Num()), PeopleLater * 10 >= People.Num() * 8);
	TestTrue(FString::Printf(TEXT("and the lanes (%d vehicles, %d before)"), VehiclesLater, Vehicles.Num()), VehiclesLater * 10 >= Vehicles.Num() * 8);
	const uint32 FarDigest = Digest;
	Run(Far, Vehicles, People, VehiclesAfter, PeopleAfter, VehiclesLater, PeopleLater, Digest);
	TestEqual(TEXT("the same seed and the same jump deal the city again the same"), Digest, FarDigest);

	// Dealt again even where seen: none of those there before, the city full again at once.
	Run([](UDreamCityAgentsSubsystem& Agents) { Agents.RedealCity(true); }, Vehicles, People, VehiclesAfter, PeopleAfter, VehiclesLater, PeopleLater, Digest);
	StillThere(People, PeopleAfter, Seen, SeenKept, Unseen, UnseenKept);
	TestEqual(TEXT("dealt again even where seen, none of the people still there"), SeenKept + UnseenKept, 0);
	TestTrue(FString::Printf(TEXT("and as many again at once (%d, %d before)"), PeopleAfter.Num(), People.Num()), PeopleAfter.Num() * 10 >= People.Num() * 8);
	return true;
}
}

#endif
