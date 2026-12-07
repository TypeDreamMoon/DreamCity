// Copyright DreamMoon. All Rights Reserved.

// What a game directs of the city's people (Life.md, Profiles): stimuli not taken, by the profile or for a while; one pace and
// the legs together; frames dropped as often whoever is seen; where none comes; fading from sight; a player gone round.

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrossings.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityDirection.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityLifeLibrary.h"
#include "DreamCityProject.h"
#include "DreamCityStimuli.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fixtures/DreamCityAgentFixture.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeProfileTests
{
	/** The small town, baked: 200 m by 150 m, its middle at (100 m, 75 m). */
	UDreamCityData* Town(FAutomationTestBase& Test)
	{
		static TStrongObjectPtr<UDreamCityData> Baked;
		if (Baked)
		{
			return Baked.Get();
		}
		const DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		if (Compiled.HasErrors())
		{
			Test.AddError(TEXT("the town does not compile"));
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return true; });
		Baked.Reset(Data);
		return Data;
	}

	const FVector Middle(10000.0, 7500.0, 0.0);

	/** A world of the town's crowd -- and traffic, where asked -- round a viewer over its middle, ticked by hand: looking up,
	 *  seeing none, unless bSeeing, looking down on the town. */
	struct FStreets
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityCrowdComponent* Crowd = nullptr;
		UDreamCityTrafficComponent* Traffic = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;
		UDreamCityDirectionSubsystem* Direction = nullptr;

		explicit FStreets(UDreamCityData& Data, const int32 People = 150, const bool bTraffic = false, const bool bSeeing = false)
		{
			FDreamCityViewer Viewer;
			Viewer.Location = Middle + FVector(0.0, 0.0, bSeeing ? 6000.0 : 1000.0);
			Viewer.Forward = bSeeing ? -FVector::UpVector : FVector::UpVector;
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(bSeeing ? 70.0 : 10.0);
			AActor* Holder = World.Get().SpawnActor<AActor>();
			Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
			Crowd->City = &Data;
			Crowd->bActors = false;
			Crowd->MaxPeople = People;
			Crowd->SetViewers({ Viewer });
			Holder->SetRootComponent(Crowd);
			if (bTraffic)
			{
				Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
				Traffic->City = &Data;
				Traffic->bActors = false;
				Traffic->MaxVehicles = 30;
				Traffic->SetViewers({ Viewer });
				Traffic->RegisterComponent();
			}
			Crowd->RegisterComponent();
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
			Direction = UDreamCityDirectionSubsystem::Get(&World.Get());
			if (Agents)
			{
				Agents->HoldHourOfDay(12.0f);
			}
		}

		void Run(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds - 1.0e-6; Done += 0.1)
			{
				if (Agents)
				{
					Agents->Tick(0.1f);
				}
				if (Traffic)
				{
					Traffic->TickComponent(0.1f, LEVELTICK_All, nullptr);
				}
				Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			}
		}

		/** Each by Number: where they are, and what they do about a stimulus. */
		TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Who() const
		{
			TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Out;
			Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				Out.Add(Person.Number, { Crowd->GetSim()->LocationOf(Person.Place), Crowd->GetReaction(int32(Person.Number)) });
			});
			return Out;
		}

		int32 Reacting() const
		{
			int32 Count = 0;
			for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Who())
			{
				Count += Each.Value.Value != EDreamCityStimulusReaction::None ? 1 : 0;
			}
			return Count;
		}

		bool Ready(FAutomationTestBase& Test) const
		{
			return Test.TestNotNull(TEXT("the world's agents"), Agents) && Test.TestNotNull(TEXT("the world's direction"), Direction);
		}
	};

	/** As said, of people within Radius of Middle or beyond it, by number. */
	TSet<uint32> Within(const TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Who, const double Radius, const bool bBeyond = false)
	{
		TSet<uint32> Out;
		for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Who)
		{
			if ((FVector::Dist2D(Each.Value.Key, Middle) < Radius) != bBeyond)
			{
				Out.Add(Each.Key);
			}
		}
		return Out;
	}

	FDreamCityCrowdProfile Quiet()
	{
		FDreamCityCrowdProfile Profile;
		Profile.bReactToStimuli = false;
		Profile.bTrafficReacts = false;
		return Profile;
	}
}

namespace DreamCityLifeProfileTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileNoStimuliTest, "DreamCity.Life.Profiles.NoStimuliTakenNoneReactsTheTrafficGoesOnTheStimuliStand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileNoStimuliTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 150, /*bTraffic*/ true);
	if (!Streets.Ready(*this))
	{
		return false;
	}
	UDreamCityLifeLibrary::SetCrowdProfile(&Streets.World.Get(), Quiet());
	Streets.Run(20.0);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusExplosion, Middle + FVector(2000.0, 0.0, 0.0));
	bool bSlowed = false;
	int32 Most = 0;
	int32 Standing = 0;
	for (int32 Step = 0; Step < 100; ++Step)
	{
		Streets.Run(0.1);
		Most = FMath::Max(Most, Streets.Reacting());
		bSlowed |= Streets.Traffic->IsSlowing();
		Standing = FMath::Max(Standing, Streets.Agents->GetStimuli().Num());
	}
	AddInfo(FString::Printf(TEXT("%d people, at most %d stimuli standing"), Streets.Crowd->NumPeople(), Standing));
	TestTrue(TEXT("a crowd"), Streets.Crowd->NumPeople() > 30);
	TestEqual(TEXT("none reacting in 10 s"), Most, 0);
	TestFalse(TEXT("no vehicle slowed"), bSlowed);
	TestTrue(TEXT("the stimuli stood in the world as ever"), Standing >= 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileAsV3Test, "DreamCity.Life.Profiles.TheProfileAsItIsReactsAsWithNone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileAsV3Test::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Runs[2];
	int32 Reacted[2] = { 0, 0 };
	for (int32 Run = 0; Run < 2; ++Run)
	{
		FStreets Streets(*Data);
		if (!Streets.Ready(*this))
		{
			return false;
		}
		if (Run == 1)
		{
			Streets.Direction->SetCrowdProfile(FDreamCityCrowdProfile());
		}
		Streets.Run(20.0);
		Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
		Streets.Run(3.0);
		Reacted[Run] = Streets.Reacting();
		Runs[Run] = Streets.Who();
	}
	AddInfo(FString::Printf(TEXT("reacting: %d with none, %d with the profile as it is"), Reacted[0], Reacted[1]));
	TestTrue(TEXT("some react"), Reacted[0] > 10);
	TestEqual(TEXT("as many react"), Reacted[1], Reacted[0]);
	TestTrue(TEXT("everyone where they were, doing as they did"), Runs[0].OrderIndependentCompareEqual(Runs[1]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileSwitchTest, "DreamCity.Life.Profiles.TurnedOffThoseReactingWalkOnAndWhatCameIsNeverTaken",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileSwitchTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data);
	if (!Streets.Ready(*this))
	{
		return false;
	}
	Streets.Run(20.0);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	Streets.Run(2.0);
	const int32 Before = Streets.Reacting();
	Streets.Direction->SetCrowdProfile(Quiet());
	Streets.Run(0.1);
	const int32 Off = Streets.Reacting();
	// On again, the gunshot still standing: not taken after.
	Streets.Direction->SetCrowdProfile(FDreamCityCrowdProfile());
	const bool bStands = Streets.Agents->GetStimuli().ContainsByPredicate([](const FDreamCityStimulus& Each) { return Each.Tag == DreamCity::Tags::StimulusGunshot; });
	int32 After = 0;
	for (int32 Step = 0; Step < 30; ++Step)
	{
		Streets.Run(0.1);
		After = FMath::Max(After, Streets.Reacting());
	}
	AddInfo(FString::Printf(TEXT("reacting: %d, then %d turned off, at most %d on again"), Before, Off, After));
	TestTrue(TEXT("some reacting"), Before > 10);
	TestEqual(TEXT("turned off, none at once"), Off, 0);
	TestEqual(TEXT("on again, the gunshot not taken after"), After, 0);
	TestTrue(TEXT("it stood still, on again"), bStands);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileReactionsOffTest, "DreamCity.Life.Profiles.ReactionsOffTillEverySourcePopsItAndWhatCameIsNeverTaken",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileReactionsOffTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data);
	if (!Streets.Ready(*this))
	{
		return false;
	}
	UObject* SceneA = Streets.Crowd;
	UObject* SceneB = Streets.Crowd->GetOwner();
	Streets.Run(20.0);
	UWorld* World = &Streets.World.Get();
	UDreamCityLifeLibrary::PushReactionsOff(World, SceneA);
	UDreamCityLifeLibrary::PushReactionsOff(World, SceneB);
	UDreamCityLifeLibrary::PopReactionsOff(World, SceneA);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	int32 While = 0;
	for (int32 Step = 0; Step < 20; ++Step)
	{
		Streets.Run(0.1);
		While = FMath::Max(While, Streets.Reacting());
	}
	TestTrue(TEXT("off while B has it so"), Streets.Direction->AreReactionsOff());
	UDreamCityLifeLibrary::PopReactionsOff(World, SceneB);
	int32 After = 0;
	for (int32 Step = 0; Step < 30; ++Step)
	{
		Streets.Run(0.1);
		After = FMath::Max(After, Streets.Reacting());
	}
	// A blast of its own after: taken as ever.
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusExplosion, Middle + FVector(-3000.0, 0.0, 0.0));
	Streets.Run(2.0);
	const int32 Again = Streets.Reacting();
	AddInfo(FString::Printf(TEXT("reacting at most %d while off, %d after, %d to a blast after"), While, After, Again));
	TestEqual(TEXT("none while any source has them off"), While, 0);
	TestFalse(TEXT("on once every source popped it"), Streets.Direction->AreReactionsOff());
	TestEqual(TEXT("the gunshot not taken after"), After, 0);
	TestTrue(TEXT("a blast after taken"), Again > 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileGaitTest, "DreamCity.Life.Profiles.SyncedGaitEveryoneAtOnePaceTheirLegsTogether",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileGaitTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 300);
	if (!Streets.Ready(*this))
	{
		return false;
	}
	FDreamCityCrowdProfile Profile;
	Profile.bSyncedGait = true;
	Profile.SyncedPace = 135.0f;
	Streets.Direction->SetCrowdProfile(Profile);
	Streets.Run(60.0);
	const FDreamCityCrowdSim& Sim = *Streets.Crowd->GetSim();
	int32 People = 0;
	int32 AtPace = 0;
	Sim.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		++People;
		AtPace += FMath::IsNearlyEqual(Sim.PaceOf(Person), 135.0) ? 1 : 0;
	});
	// Of those drawn walking, every one as far into the walk.
	const double Gait = Streets.Crowd->GaitDistance();
	int32 Walking = 0;
	int32 InStep = 0;
	for (const UInstancedStaticMeshComponent* Mesh : Streets.Crowd->GetMeshes())
	{
		const int32 Floats = Mesh ? Mesh->NumCustomDataFloats : 0;
		for (int32 Instance = 0; Floats >= 6 && Instance < Mesh->GetInstanceCount(); ++Instance)
		{
			FTransform At;
			if (!Mesh->GetInstanceTransform(Instance, At, true) || At.GetLocation().Z < -1.0e6 || Mesh->PerInstanceSMCustomData[Instance * Floats + 1] <= 0.0f)
			{
				continue;
			}
			++Walking;
			InStep += FMath::IsNearlyEqual(double(Mesh->PerInstanceSMCustomData[Instance * Floats]), FMath::Fmod(Gait, 100000.0), 1.0) ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("%d people, %d at 135 cm/s; %d drawn walking, %d in step at %.0f cm"), People, AtPace, Walking, InStep, Gait));
	TestTrue(TEXT("a crowd walking"), People > 50 && Walking > 20);
	TestEqual(TEXT("everyone at one pace"), AtPace, People);
	TestEqual(TEXT("every one drawn walking in step"), InStep, Walking);
	// Back: each their own again.
	Streets.Direction->SetCrowdProfile(FDreamCityCrowdProfile());
	Streets.Run(0.2);
	int32 Own = 0;
	Sim.GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person) { Own += FMath::IsNearlyEqual(Sim.PaceOf(Person), Person.Pace) ? 1 : 0; });
	TestEqual(TEXT("off again, each at their own"), Own, Streets.Crowd->NumPeople());
	TestTrue(TEXT("and no walk clock"), Streets.Crowd->GaitDistance() < 0.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileGlitchTest, "DreamCity.Life.Profiles.FramesDroppedAsOftenHoweverManyAreSeenTheWalksTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileGlitchTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	// Two crowds of 60 and of 10, seen, dropping frames every 2 s: about 30 in 60 s each. A third as the 60 with none dropped,
	// walking the same.
	int32 Begun[2] = { 0, 0 };
	int32 MostAtOnce = 0;
	TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Walked[2];
	const int32 Sizes[3] = { 60, 10, 60 };
	for (int32 Run = 0; Run < 3; ++Run)
	{
		FStreets Streets(*Data, Sizes[Run], false, /*bSeeing*/ true);
		if (!Streets.Ready(*this))
		{
			return false;
		}
		Streets.Run(10.0);
		if (Run < 2)
		{
			FDreamCityCrowdProfile Profile;
			Profile.GlitchEvery = 2.0f;
			Streets.Direction->SetCrowdProfile(Profile);
		}
		for (int32 Step = 0; Step < 600; ++Step)
		{
			Streets.Run(0.1);
			MostAtOnce = Run < 2 ? FMath::Max(MostAtOnce, Streets.Crowd->NumGlitching()) : MostAtOnce;
		}
		if (Run < 2)
		{
			Begun[Run] = Streets.Crowd->GetGlitchesBegun();
		}
		if (Run != 1)
		{
			Walked[Run == 0 ? 0 : 1] = Streets.Who();
		}
	}
	AddInfo(FString::Printf(TEXT("dropped %d times among 60, %d among 10, at most %d at once"), Begun[0], Begun[1], MostAtOnce));
	TestTrue(TEXT("among 60, within 30 percent of 30"), Begun[0] >= 21 && Begun[0] <= 39);
	TestTrue(TEXT("among 10, within 30 percent of 30"), Begun[1] >= 21 && Begun[1] <= 39);
	TestTrue(TEXT("few at once"), MostAtOnce >= 1 && MostAtOnce <= 2);
	TestTrue(TEXT("the crowd walks the same whether they drop frames or not"), Walked[0].OrderIndependentCompareEqual(Walked[1]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileNoCrowdTest, "DreamCity.Life.Profiles.NoneComesWhereNoneIsToNoneWalksInKeptOutAndTheyComeAgainAfter",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileNoCrowdTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 200);
	if (!Streets.Ready(*this))
	{
		return false;
	}
	Streets.Run(20.0);
	UObject* Stage = Streets.Crowd;
	UDreamCityLifeLibrary::SetNoCrowdArea(&Streets.World.Get(), Stage, TEXT("Stage"), Middle, 3000.0f, /*bKeepOut*/ true);
	const TSet<uint32> InAtFirst = Within(Streets.Who(), 3000.0);
	TSet<uint32> CameIn;
	for (int32 Step = 0; Step < 120; ++Step)
	{
		Streets.Run(1.0);
		for (const uint32 Number : Within(Streets.Who(), 3000.0))
		{
			if (!InAtFirst.Contains(Number))
			{
				CameIn.Add(Number);
			}
		}
	}
	const int32 StillIn = Within(Streets.Who(), 3000.0).Num();
	UDreamCityLifeLibrary::ClearNoCrowdArea(&Streets.World.Get(), Stage, TEXT("Stage"));
	Streets.Run(90.0);
	const int32 Again = Within(Streets.Who(), 3000.0).Num();
	AddInfo(FString::Printf(TEXT("%d in it at first, %d in it after 120 s, %d came in meanwhile; %d in it 90 s after it was cleared"), InAtFirst.Num(), StillIn, CameIn.Num(), Again));
	TestEqual(TEXT("none came in it, nor walked in"), CameIn.Num(), 0);
	TestTrue(TEXT("those in it left"), StillIn < FMath::Max(InAtFirst.Num(), 1));
	TestTrue(TEXT("cleared, they come again"), Again > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileFadeTest, "DreamCity.Life.Profiles.ASweepClosingInFadesThoseBeyondItVehiclesTooAndNothingIsTold",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileFadeTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 200, /*bTraffic*/ true);
	if (!Streets.Ready(*this))
	{
		return false;
	}
	Streets.Run(20.0);
	const int32 People = Streets.Crowd->NumPeople();
	const int32 Stimuli = Streets.Agents->GetStimuli().Num();
	UObject* Sweep = Streets.Crowd;
	FDreamCityFadeOut Volume;
	Volume.Shape = EDreamCityFadeShape::OutsideCircle;
	Volume.Center = Middle;
	Volume.Radius = 6000.0f;
	Volume.WhitenTime = 0.3f;
	Volume.FadeTime = 0.5f;
	UDreamCityLifeLibrary::FadeOutCrowd(&Streets.World.Get(), Sweep, Volume);
	Streets.Run(0.5);
	// Whitened, fading: walking on.
	int32 Whitening = 0;
	Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		const FVector2f Faded = Streets.Crowd->FadeOf(Person.Number);
		Whitening += Faded.X > 0.9f && Faded.Y > 0.0f && Faded.Y < 1.0f ? 1 : 0;
	});
	const int32 FadingThen = Streets.Crowd->NumFading();
	// Beyond it and not fading: one who walks over the line along a way already under them fades from when they cross it.
	const auto Unfaded = [&Streets](const double Radius)
	{
		int32 Count = 0;
		for (const uint32 Number : Within(Streets.Who(), Radius, /*bBeyond*/ true))
		{
			Count += Streets.Crowd->FadeOf(Number).IsNearlyZero() ? 1 : 0;
		}
		return Count;
	};
	Streets.Run(1.0);
	const int32 BeyondFirst = Unfaded(6000.0);
	// Closing in to 30 m.
	Volume.Radius = 3000.0f;
	UDreamCityLifeLibrary::FadeOutCrowd(&Streets.World.Get(), Sweep, Volume);
	int32 MostReacting = 0;
	for (int32 Step = 0; Step < 20; ++Step)
	{
		Streets.Run(0.1);
		MostReacting = FMath::Max(MostReacting, Streets.Reacting());
	}
	const int32 Beyond = Unfaded(3000.0);
	int32 CarsBeyond = 0;
	const FDreamCityVehicleSim* Cars = Streets.Traffic->GetSim();
	Cars->GetVehicles().ForEach([&](const int32 Slot, const FDreamCityVehicle&) { CarsBeyond += FVector::Dist2D(Cars->TransformOf(Slot, 1.0).GetLocation(), Middle) > 3000.0 ? 1 : 0; });
	// Some more of the world: none comes beyond it while it stands.
	Streets.Run(20.0);
	const int32 BeyondLater = Within(Streets.Who(), 3000.0, true).Num();
	AddInfo(FString::Printf(TEXT("%d people; %d fading at first, %d whitened and fading; beyond 60 m and not fading %d after; beyond 30 m and not fading %d, then %d 20 s on; %d gone; vehicles %d gone, %d beyond"),
		People, FadingThen, Whitening, BeyondFirst, Beyond, BeyondLater, Streets.Crowd->GetFadedAway(), Streets.Traffic->GetFadedAway(), CarsBeyond));
	TestTrue(TEXT("some fading, whitened first"), FadingThen > 10 && Whitening > 0);
	TestEqual(TEXT("none left beyond 60 m but fading"), BeyondFirst, 0);
	TestEqual(TEXT("closed in, none left beyond 30 m but fading"), Beyond, 0);
	TestEqual(TEXT("none comes beyond it"), BeyondLater, 0);
	TestEqual(TEXT("none reacting"), MostReacting, 0);
	TestEqual(TEXT("nothing told the world"), Streets.Agents->GetStimuli().Num(), Stimuli);
	TestTrue(TEXT("vehicles gone too"), Streets.Traffic->GetFadedAway() > 0);
	TestEqual(TEXT("no vehicle beyond it"), CarsBeyond, 0);
	UDreamCityLifeLibrary::StopFadeOut(&Streets.World.Get(), Sweep);
	Streets.Run(60.0);
	TestTrue(TEXT("stopped, they come again"), Within(Streets.Who(), 3000.0, true).Num() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileSameTest, "DreamCity.Life.Profiles.TheSameSaidTheSameDone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileSameTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Runs[2];
	for (int32 Run = 0; Run < 2; ++Run)
	{
		FStreets Streets(*Data, 200, true, true);
		if (!Streets.Ready(*this))
		{
			return false;
		}
		UObject* Source = Streets.Crowd;
		Streets.Run(10.0);
		FDreamCityCrowdProfile Profile;
		Profile.bSyncedGait = true;
		Profile.GlitchEvery = 3.0f;
		Profile.JaywalkShare = 0.0f;
		Streets.Direction->SetCrowdProfile(Profile);
		Streets.Run(10.0);
		Streets.Direction->PushReactionsOff(Source);
		Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
		FDreamCityNoCrowdArea Area;
		Area.Id = TEXT("Stage");
		Area.Center = Middle + FVector(2000.0, 0.0, 0.0);
		Area.Radius = 2000.0f;
		Area.bClearNow = true;
		Streets.Direction->SetNoCrowdArea(Source, Area);
		Streets.Run(10.0);
		Streets.Direction->PopReactionsOff(Source);
		FDreamCityFadeOut Volume;
		Volume.Shape = EDreamCityFadeShape::OutsideCircle;
		Volume.Center = Middle;
		Volume.Radius = 7000.0f;
		Streets.Direction->FadeOut(Source, Volume);
		Streets.Run(20.0);
		Runs[Run] = Streets.Who();
	}
	TestTrue(TEXT("some people"), Runs[0].Num() > 10);
	TestTrue(TEXT("the same people, where they were, doing as they did"), Runs[0].OrderIndependentCompareEqual(Runs[1]));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfileStepRoundTest, "DreamCity.Life.Profiles.SomeoneComingAtThemGoneRoundFromAfarAtTheirOwnPace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfileStepRoundTest::RunTest(const FString& Parameters)
{
	// Someone walking a long sidewalk, a player coming at them along it: over to their side from 3 m off or more, never slower.
	const FDreamCityLayout Layout = DreamCityTests::LayAgentGrid(*this);
	const TSharedRef<const FDreamCityWalkGraph> Walks = MakeShared<const FDreamCityWalkGraph>(Layout.Traffic);
	const FDreamCityLaneGraph Lanes(Layout.Traffic);
	const TSharedPtr<const FDreamCityCrossings> Crossings = MakeShared<const FDreamCityCrossings>(Layout.Traffic, Lanes, *Walks);
	const TArray<FDreamCityWalkEdge>& Edges = Walks->GetEdges();
	const int32 Sidewalk = Edges.IndexOfByPredicate([](const FDreamCityWalkEdge& Edge) { return Edge.Kind == EDreamCityWalkwayKind::Sidewalk && Edge.Length > 6000.0; });
	if (!TestTrue(TEXT("a long sidewalk"), Sidewalk != INDEX_NONE))
	{
		return false;
	}
	// Walked three times: alone; the player coming at them down the middle, no room to pass without going over; and coming
	// down the far half -- where and how fast, step by step.
	struct FWalked
	{
		TArray<double> Side;
		TArray<double> Speed;
		TArray<double> Apart;
	};
	FWalked Walked[3];
	double OwnSide = 0.0;
	for (int32 Run = 0; Run < 3; ++Run)
	{
		FDreamCityCrowdSettings Settings;
		Settings.MaxPeople = 1;
		Settings.Density = 0.0;
		Settings.SpawnRadius = 15000.0;
		Settings.DespawnRadius = 1.0e6;
		FDreamCityCrowdSim Crowd(Walks, Crossings, {}, Settings, 7);
		FDreamCityPersonPlace Start;
		Start.Edge = Sidewalk;
		Start.Distance = 500.0;
		Start.bForward = true;
		const FDreamCityAgentHandle Person = Crowd.Add(Start);
		Crowd.SetSyncedPace(135.0);
		FDreamCityViewer Viewer;
		Viewer.Location = Crowd.LocationOf(Start) + FVector(0.0, 0.0, 1000.0);
		const TArray<FDreamCityViewer> Viewers = { Viewer };
		// The player: 40 m ahead, coming back along it at 150 cm/s.
		FDreamCityPersonPlace Ahead = Start;
		Ahead.Distance = 4500.0;
		Ahead.Side = Run == 2 ? -FMath::Sign(OwnSide) * 70.0 : 0.0;
		FDreamCityPersonPlace Further = Ahead;
		Further.Distance = 4600.0;
		const FVector Along = (Crowd.LocationOf(Further) - Crowd.LocationOf(Ahead)).GetSafeNormal2D();
		FDreamCityPasser Player;
		Player.Location = Crowd.LocationOf(Ahead);
		Player.Velocity = -Along * 150.0;
		for (int32 Step = 0; Step < 30 * 20; ++Step)
		{
			Player.Location += Player.Velocity / 30.0;
			if (Run > 0)
			{
				Crowd.SetPassers({ Player });
			}
			Crowd.Step(1.0 / 30.0, Viewers, nullptr);
			const FDreamCityPerson* Now = Crowd.GetPeople().Find(Person);
			if (!Now)
			{
				break;
			}
			const FVector Here = Crowd.LocationOf(Now->Place);
			if (FVector::DotProduct(Player.Location - Here, Along) < 0.0)
			{
				break;
			}
			Walked[Run].Side.Add(Now->Place.Side);
			Walked[Run].Speed.Add(Now->Speed);
			Walked[Run].Apart.Add(FVector::Dist2D(Here, Player.Location));
		}
		if (Run == 0 && !Walked[0].Side.IsEmpty())
		{
			OwnSide = Walked[0].Side.Last();
		}
	}
	// Against alone: where they part, how far off the player was then; how near they come; at the slowest, near.
	double SteppedFrom[3] = { -1.0, -1.0, -1.0 };
	double Nearest[3] = { 1.0e9, 1.0e9, 1.0e9 };
	double Slowest[3] = { 1.0e9, 1.0e9, 1.0e9 };
	for (int32 Run = 1; Run < 3; ++Run)
	{
		const int32 Steps = FMath::Min(Walked[0].Side.Num(), Walked[Run].Side.Num());
		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const double Apart = Walked[Run].Apart[Step];
			Nearest[Run] = FMath::Min(Nearest[Run], Apart);
			if (SteppedFrom[Run] < 0.0 && FMath::Abs(Walked[Run].Side[Step] - Walked[0].Side[Step]) > 10.0)
			{
				SteppedFrom[Run] = Apart;
			}
			if (Apart < 800.0 && Walked[0].Speed[Step] > 1.0)
			{
				Slowest[Run] = FMath::Min(Slowest[Run], Walked[Run].Speed[Step] / Walked[0].Speed[Step]);
			}
		}
	}
	AddInfo(FString::Printf(TEXT("alone at side %.0f cm; down the middle: stepped aside from %.0f cm off, %.0f cm apart at nearest, at slowest %.2f of alone;")
		TEXT(" down the far half: stepped aside from %.0f cm off, %.0f cm apart at nearest, at slowest %.2f of alone"),
		OwnSide, SteppedFrom[1], Nearest[1], Slowest[1], SteppedFrom[2], Nearest[2], Slowest[2]));
	TestTrue(TEXT("met"), Walked[1].Side.Num() > 30 && Nearest[1] < 300.0 && Nearest[2] < 300.0);
	TestTrue(TEXT("down the middle, over to their side from 3 m off or more"), SteppedFrom[1] >= 300.0);
	TestTrue(TEXT("never into the player"), Nearest[1] >= 50.0 && Nearest[2] >= 50.0);
	TestTrue(TEXT("down the far half, if at all over to their side from 3 m off or more"), SteppedFrom[2] < 0.0 || SteppedFrom[2] >= 300.0);
	TestTrue(TEXT("down the far half, never slower than alone"), Slowest[2] >= 0.95);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeProfilePassThroughTest, "DreamCity.Life.Profiles.StepAroundThePlayerWalksThroughThePeopleNearAndNobodyElseDoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeProfilePassThroughTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	// The town's crowd as actors about a player on foot in its middle, and someone else's character by them.
	DreamCityTests::FPhysicsWorld World;
	UWorld& Into = World.Get();
	AActor* Holder = Into.SpawnActor<AActor>();
	UDreamCityCrowdComponent* Crowd = NewObject<UDreamCityCrowdComponent>(Holder);
	Crowd->City = Data;
	Crowd->bActors = true;
	Crowd->ActorRadius = 5000.0f;
	Crowd->MaxPeople = 150;
	FDreamCityViewer Viewer;
	Viewer.Location = Middle + FVector(0.0, 0.0, 200.0);
	Viewer.Forward = FVector::ForwardVector;
	Viewer.HalfFieldOfView = FMath::DegreesToRadians(45.0);
	Crowd->SetViewers({ Viewer });
	Holder->SetRootComponent(Crowd);
	Crowd->RegisterComponent();
	ACharacter* Rin = Into.SpawnActor<ACharacter>(Middle + FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator);
	ACharacter* Other = Into.SpawnActor<ACharacter>(Middle + FVector(300.0, 0.0, 100.0), FRotator::ZeroRotator);
	APlayerController* Player = Into.SpawnActor<APlayerController>();
	if (!TestNotNull(TEXT("the player and another"), Rin) || !TestNotNull(TEXT("another"), Other) || !TestNotNull(TEXT("their controller"), Player))
	{
		return false;
	}
	// A world not begun play: the player's controller told it is one, and that it is local.
	Into.AddController(Player);
	Player->SetAsLocalPlayerController();
	Player->Possess(Rin);
	UDreamCityDirectionSubsystem* Direction = UDreamCityDirectionSubsystem::Get(&Into);
	if (UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&Into))
	{
		Agents->HoldHourOfDay(12.0f);
	}
	const auto Run = [&](const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds - 1.0e-6; Done += 0.1)
		{
			Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
		}
	};
	const auto People = [&]()
	{
		TArray<AActor*> Out;
		for (TActorIterator<AActor> It(&Into); It; ++It)
		{
			if (*It != Rin && *It != Other && It->GetOwner() == Holder)
			{
				Out.Add(*It);
			}
		}
		return Out;
	};
	const auto Ignored = [](const ACharacter* Of, const TArray<AActor*>& Actors)
	{
		int32 Count = 0;
		for (const AActor* Actor : Actors)
		{
			Count += Of->GetCapsuleComponent()->GetMoveIgnoreActors().Contains(Actor) ? 1 : 0;
		}
		return Count;
	};
	FDreamCityCrowdProfile Profile;
	Profile.PlayerContact = EDreamCityPlayerContact::StepAround;
	Direction->SetCrowdProfile(Profile);
	Run(10.0);
	const TArray<AActor*> Near = People();
	int32 Pawns = 0;
	for (const AActor* Actor : Near)
	{
		const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Actor->GetRootComponent());
		Pawns += Root && Root->GetCollisionObjectType() == ECC_Pawn && Root->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block ? 1 : 0;
	}
	const int32 RinIgnores = Ignored(Rin, Near);
	const int32 OtherIgnores = Ignored(Other, Near);
	Direction->SetCrowdProfile(FDreamCityCrowdProfile());
	Run(0.2);
	const int32 RinAfter = Ignored(Rin, People());
	AddInfo(FString::Printf(TEXT("%d people as actors, %d pawns blocking pawns; the player moves through %d, the other through %d; as v3, through %d"),
		Near.Num(), Pawns, RinIgnores, OtherIgnores, RinAfter));
	TestTrue(TEXT("people near as actors"), Near.Num() > 5);
	TestEqual(TEXT("each still a pawn to pawns -- to the doors looking for anyone in their way"), Pawns, Near.Num());
	TestEqual(TEXT("the player moves through every one"), RinIgnores, Near.Num());
	TestEqual(TEXT("nobody else through any"), OtherIgnores, 0);
	TestEqual(TEXT("as v3, the player through none"), RinAfter, 0);
	return true;
}
}

#endif
