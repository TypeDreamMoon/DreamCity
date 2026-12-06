// Copyright DreamMoon. All Rights Reserved.

// How the city's people react (Life.md, Reactions): stimuli, of a kind near and soon after another the same, as many as the
// world holds, over in their time; the events of the agents that are stimuli; a gunshot's crowd running from it, a panic
// spreading as far as it goes and no further, each someone once an incident; a crash drawing as many as have room to look on
// and letting them go as it is over; the same stimuli between the same steps the same reactions; the traffic slowing about a
// scare; a crash as fast as a vehicle's crash speed; those reacting far off drawn as they react; what a game's policy and a
// behaviour asked say they do; and the rain: fewer out, most under umbrellas, the rest quicker, nobody sat out in it.

#include "DreamCityAgentEvents.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityData.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCityStimuli.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleSim.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityCrowdPolicy.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "StateTree.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeReactionsTests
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

	/** A world of the town's crowd -- and traffic, where asked -- round a viewer over its middle, ticked by hand. */
	struct FStreets
	{
		DreamCityTests::FPhysicsWorld World;
		UDreamCityCrowdComponent* Crowd = nullptr;
		UDreamCityTrafficComponent* Traffic = nullptr;
		UDreamCityAgentsSubsystem* Agents = nullptr;

		explicit FStreets(UDreamCityData& Data, const int32 People = 150, const bool bTraffic = false, const TFunction<void(UDreamCityCrowdComponent&)>& Setup = nullptr)
		{
			FDreamCityViewer Viewer;
			Viewer.Location = Middle + FVector(0.0, 0.0, 1000.0);
			Viewer.Forward = FVector::UpVector;
			Viewer.HalfFieldOfView = FMath::DegreesToRadians(10.0);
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
			if (Setup)
			{
				Setup(*Crowd);
			}
			Crowd->RegisterComponent();
			Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
			if (Agents)
			{
				Agents->HoldHourOfDay(12.0f);
			}
		}

		/** Seconds of the world's: the agents' clock with it, then the traffic and the crowd. */
		void Run(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds; Done += 0.1)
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

		/** Each of the crowd by Number: where they are, and what they do about a stimulus. */
		TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Who() const
		{
			TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Out;
			Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
			{
				Out.Add(Person.Number, { Crowd->GetSim()->LocationOf(Person.Place), Crowd->GetReaction(int32(Person.Number)) });
			});
			return Out;
		}

		/** The crowd's far-off figures drawn now, by the pose each is drawn in, as its third custom data float has it; and how
		 *  many of them say they are under an umbrella. */
		TMap<int32, int32> Poses(int32* OutUnder = nullptr) const
		{
			TMap<int32, int32> Out;
			int32 Under = 0;
			for (const UInstancedStaticMeshComponent* Mesh : Crowd->GetMeshes())
			{
				const int32 Floats = Mesh ? Mesh->NumCustomDataFloats : 0;
				for (int32 Instance = 0; Floats >= 3 && Instance < Mesh->GetInstanceCount(); ++Instance)
				{
					FTransform At;
					if (!Mesh->GetInstanceTransform(Instance, At, /*bWorldSpace*/ true) || At.GetLocation().Z < -1.0e6 || !Mesh->PerInstanceSMCustomData.IsValidIndex(Instance * Floats + 2))
					{
						continue;
					}
					const int32 Code = FMath::RoundToInt32(Mesh->PerInstanceSMCustomData[Instance * Floats + 2]);
					Out.FindOrAdd(Code % 8) += 1;
					Under += Code >= 8 ? 1 : 0;
				}
			}
			if (OutUnder)
			{
				*OutUnder = Under;
			}
			return Out;
		}

		/** The instances of Mesh drawn now -- an umbrella's -- of all the instanced meshes on the crowd's actor. */
		int32 DrawnOf(const UStaticMesh* Mesh) const
		{
			int32 Drawn = 0;
			TArray<UInstancedStaticMeshComponent*> All;
			Crowd->GetOwner()->GetComponents(All);
			for (const UInstancedStaticMeshComponent* Each : All)
			{
				for (int32 Instance = 0; Each->GetStaticMesh() == Mesh && Instance < Each->GetInstanceCount(); ++Instance)
				{
					FTransform At;
					Drawn += Each->GetInstanceTransform(Instance, At, /*bWorldSpace*/ true) && At.GetLocation().Z > -1.0e6 ? 1 : 0;
				}
			}
			return Drawn;
		}
	};

	/** A game's policy: everyone who feels a stimulus only hurries on. */
	class FHurryOn final : public FDreamCityCrowdPolicy
	{
	public:
		virtual EDreamCityStimulusReaction ChooseReaction(const FDreamCityReactionChoice& Choice) override
		{
			++Asked;
			return EDreamCityStimulusReaction::Hurry;
		}

		int32 Asked = 0;
	};
}

namespace DreamCityLifeReactionsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeStimuliTest, "DreamCity.Life.Reactions.AStimulusOfAKindNearAndSoonAfterAnotherIsTheSameAndOverInItsTime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeStimuliTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Stimuli;
	const FDreamCityStimulusKind* Shot = KindOf(DreamCity::Tags::StimulusGunshot);
	if (!TestNotNull(TEXT("the library's gunshot"), Shot))
	{
		return false;
	}
	TestEqual(TEXT("heard 80 m off"), Shot->Radius, 8000.0f);
	const auto Make = [Shot](const FVector& Where, const double At)
	{
		FDreamCityStimulus Out;
		Out.Tag = Shot->Tag;
		Out.Location = Where;
		Out.Radius = Shot->Radius;
		Out.Strength = Shot->Strength;
		Out.Since = At;
		Out.Latest = At;
		Out.Until = At + Shot->Duration;
		Out.Spread = Shot->Spread;
		return Out;
	};

	// Ten shots, one a second within 10 m: one gunfight, kept up.
	FDreamCityStimuli Stimuli;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Stimuli.Report(Make(FVector(Index * 100.0, 0.0, 0.0), Index));
		Stimuli.Update(Index);
	}
	TestEqual(TEXT("ten shots within 10 m, a second apart: one incident"), Stimuli.Get().Num(), 1);
	TestEqual(TEXT("kept up till the last's end"), Stimuli.Get().Num() == 1 ? Stimuli.Get()[0].Until : 0.0, 9.0 + Shot->Duration);
	// Another 30 m off, or of another kind: another.
	Stimuli.Report(Make(FVector(3000.0, 0.0, 0.0), 9.5));
	FDreamCityStimulus Crash = Make(FVector(500.0, 0.0, 0.0), 9.5);
	Crash.Tag = DreamCity::Tags::StimulusCrash;
	Stimuli.Report(Crash);
	Stimuli.Update(9.5);
	TestEqual(TEXT("one 30 m off and a crash besides: three"), Stimuli.Get().Num(), 3);
	TestTrue(TEXT("each its own incident"), Stimuli.Get().Num() == 3 && Stimuli.Get()[0].Incident != Stimuli.Get()[1].Incident && Stimuli.Get()[1].Incident != Stimuli.Get()[2].Incident);
	// Over in their time.
	Stimuli.Update(9.0 + Shot->Duration + 0.01);
	TestEqual(TEXT("the gunfight over in its time, the crash not"), Stimuli.Get().Num(), 2);

	// As many as the world holds, the weakest making way.
	FDreamCityStimuli Full;
	for (int32 Index = 0; Index < MaxStimuli + 5; ++Index)
	{
		FDreamCityStimulus Each = Make(FVector(Index * 5000.0, 0.0, 0.0), 0.0);
		Each.Strength = Index == 0 ? 0.1f : 0.5f;
		Full.Report(Each);
	}
	Full.Update(0.0);
	TestEqual(TEXT("32 at most"), Full.Get().Num(), MaxStimuli);
	TestFalse(TEXT("the weakest made way"), Full.Get().ContainsByPredicate([](const FDreamCityStimulus& Each) { return Each.Strength < 0.2f; }));

	// Felt less as far out, none outside a fan; how strongly by tier.
	const FDreamCityStimulus One = Make(FVector::ZeroVector, 0.0);
	TestEqual(TEXT("at its middle, all of it"), FeltAt(One, FVector::ZeroVector), 1.0f);
	TestEqual(TEXT("halfway out, half"), FeltAt(One, FVector(4000.0, 0.0, 0.0)), 0.5f, 1e-4f);
	TestEqual(TEXT("past its reach, none"), FeltAt(One, FVector(9000.0, 0.0, 0.0)), 0.0f);
	FDreamCityStimulus Horn = One;
	Horn.Fan = 45.0f;
	Horn.Direction = FVector::ForwardVector;
	TestTrue(TEXT("a horn ahead heard"), FeltAt(Horn, FVector(1000.0, 0.0, 0.0)) > 0.0f);
	TestEqual(TEXT("one behind not"), FeltAt(Horn, FVector(-1000.0, 0.0, 0.0)), 0.0f);
	TestEqual(TEXT("0.6 and over panics"), TierOf(0.6f), EDreamCityReactionTier::Panic);
	TestEqual(TEXT("0.3 scares"), TierOf(0.3f), EDreamCityReactionTier::Scare);
	TestEqual(TEXT("0.1 is noticed"), TierOf(0.1f), EDreamCityReactionTier::Notice);
	TestEqual(TEXT("less, nothing"), TierOf(0.09f), EDreamCityReactionTier::None);
	TestEqual(TEXT("a gunshot spreads three hops"), HopsOf(Shot->Spread), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeStimulusSourcesTest, "DreamCity.Life.Reactions.TheAgentsEventsAreStimuliAsTheTableSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeStimulusSourcesTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	if (!TestNotNull(TEXT("the world's agents"), Agents))
	{
		return false;
	}
	const auto Tell = [Agents](const TCHAR* Tag, const FVector& Where, const FInstancedStruct& Payload = FInstancedStruct())
	{
		FDreamCityAgentEvent Event;
		Event.Tag = FGameplayTag::RequestGameplayTag(Tag);
		Event.Location = Where;
		Event.Payload = Payload;
		Agents->Tell(MoveTemp(Event));
	};
	const auto Has = [Agents](const FGameplayTag& Tag)
	{
		return Agents->GetStimuli().ContainsByPredicate([&Tag](const FDreamCityStimulus& Each) { return Each.Tag == Tag; });
	};
	Tell(TEXT("DreamCity.Event.Vehicle.Crashed"), FVector(100.0, 0.0, 0.0));
	TestTrue(TEXT("a crash, a crash"), Has(DreamCity::Tags::StimulusCrash));
	Tell(TEXT("DreamCity.Event.Piece.Knocked"), FVector(5000.0, 0.0, 0.0));
	TestTrue(TEXT("a piece knocked over, felt 20 m about it (test 31)"), Has(DreamCity::Tags::StimulusPieceHit)
		&& Agents->GetStimuli().ContainsByPredicate([](const FDreamCityStimulus& Each) { return Each.Tag == DreamCity::Tags::StimulusPieceHit && Each.Radius == 2000.0f; }));
	// A door opened is nothing; one forced open, 12 m about it.
	FDreamCityDoorEvent Door;
	Tell(TEXT("DreamCity.Event.Door.Opened"), FVector(10000.0, 0.0, 0.0), FInstancedStruct::Make(Door));
	TestFalse(TEXT("a door opened, nothing"), Has(DreamCity::Tags::StimulusDoorForced));
	Door.bForced = true;
	Tell(TEXT("DreamCity.Event.Door.Opened"), FVector(10000.0, 0.0, 0.0), FInstancedStruct::Make(Door));
	TestTrue(TEXT("one forced open, felt 12 m about it (test 31)"), Agents->GetStimuli().ContainsByPredicate([](const FDreamCityStimulus& Each)
	{
		return Each.Tag == DreamCity::Tags::StimulusDoorForced && Each.Radius == 1200.0f;
	}));
	Tell(TEXT("DreamCity.Event.Piece.Moved"), FVector(20000.0, 0.0, 0.0));
	TestEqual(TEXT("a piece put somewhere else, nothing"), Agents->GetStimuli().Num(), 3);
	// A game's own, by its tag; none of a tag no kind is.
	TestTrue(TEXT("a game's gunshot"), Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, FVector(30000.0, 0.0, 0.0)));
	TestFalse(TEXT("no kind of no tag"), Agents->ReportStimulus(DreamCity::Tags::RoundReset, FVector::ZeroVector));
	TestEqual(TEXT("four"), Agents->GetStimuli().Num(), 4);
	// A new round, a load: none.
	Agents->ResetRound();
	TestEqual(TEXT("a new round: none"), Agents->GetStimuli().Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeGunshotTest, "DreamCity.Life.Reactions.AGunshotMakesThoseNearItRunFromIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeGunshotTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data);
	if (!TestNotNull(TEXT("the world's agents"), Streets.Agents))
	{
		return false;
	}
	Streets.Run(20.0);
	const int32 People = Streets.Crowd->NumPeople();
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	Streets.Run(1.5);
	const TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> Then = Streets.Who();
	int32 Incident = 0;
	for (const FDreamCityStimulus& Each : Streets.Agents->GetStimuli())
	{
		Incident = Each.Tag == DreamCity::Tags::StimulusGunshot ? Each.Incident : Incident;
	}
	int32 Within = 0;
	int32 Reacting = 0;
	int32 Running = 0;
	int32 Near = 0;
	int32 NearRunning = 0;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Then)
	{
		// Within 72 m it is felt at 0.1 and more: noticed at least.
		const double From = FVector::Dist(Each.Value.Key, Middle);
		Within += From < 7200.0 ? 1 : 0;
		Reacting += From < 7200.0 && Streets.Crowd->GetReactionIncident(int32(Each.Key)) == Incident ? 1 : 0;
		const bool bRuns = Each.Value.Value == EDreamCityStimulusReaction::Run || Each.Value.Value == EDreamCityStimulusReaction::Cower;
		Running += bRuns ? 1 : 0;
		Near += From < 2500.0 ? 1 : 0;
		NearRunning += From < 2500.0 && bRuns ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d people, %d within 72 m, %d of them reacted to it, %d running or cowering; within 25 m %d, %d running"), People, Within, Reacting, Running, Near, NearRunning));
	TestTrue(TEXT("a crowd about it"), Within > 30);
	TestTrue(TEXT("nearly all who feel it react to it (test 26)"), Reacting * 10 >= Within * 9);
	TestTrue(TEXT("most of those near it running or cowering"), Near == 0 || NearRunning * 2 >= Near);

	// Those running, further from it after.
	TArray<uint32> Runners;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Then)
	{
		if (Each.Value.Value == EDreamCityStimulusReaction::Run)
		{
			Runners.Add(Each.Key);
		}
	}
	Streets.Run(5.0);
	const TMap<uint32, TPair<FVector, EDreamCityStimulusReaction>> After = Streets.Who();
	int32 Away = 0;
	int32 Still = 0;
	for (const uint32 Number : Runners)
	{
		if (const TPair<FVector, EDreamCityStimulusReaction>* Now = After.Find(Number))
		{
			++Still;
			Away += FVector::Dist2D(Now->Key, Middle) > FVector::Dist2D(Then[Number].Key, Middle) ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("those running further from it: %d of %d"), Away, Still), Still > 0 && Away * 10 >= Still * 7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeRunTurnsBackTest, "DreamCity.Life.Reactions.ThoseWalkingTowardsAGunshotTurnBackAsTheyRun",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeRunTurnsBackTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data);
	if (!TestNotNull(TEXT("the world's agents"), Streets.Agents))
	{
		return false;
	}
	Streets.Run(20.0);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);

	// Each runner where they were as they began to run, and a second and a half on: none nearer it then, not even those who
	// were walking towards it -- they turn back, not on to the next corner first.
	TMap<uint32, TPair<FVector, double>> Began;
	TMap<uint32, FVector> After;
	double Time = 0.0;
	for (int32 Step = 0; Step < 50; ++Step)
	{
		Streets.Run(0.1);
		Time += 0.1;
		for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
		{
			if (Each.Value.Value != EDreamCityStimulusReaction::Run)
			{
				continue;
			}
			if (const TPair<FVector, double>* From = Began.Find(Each.Key))
			{
				if (!After.Contains(Each.Key) && Time - From->Value >= 1.5 - UE_KINDA_SMALL_NUMBER)
				{
					After.Add(Each.Key, Each.Value.Key);
				}
			}
			else
			{
				Began.Add(Each.Key, { Each.Value.Key, Time });
			}
		}
	}
	int32 Nearer = 0;
	for (const TPair<uint32, FVector>& Each : After)
	{
		Nearer += FVector::Dist2D(Each.Value, Middle) < FVector::Dist2D(Began[Each.Key].Key, Middle) - 50.0 ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("%d began to run, %d still running 1.5 s on, %d of them nearer it then"), Began.Num(), After.Num(), Nearer));
	TestTrue(TEXT("runners to look at"), After.Num() >= 10);
	TestTrue(FString::Printf(TEXT("hardly any runner nearer it 1.5 s on: %d of %d"), Nearer, After.Num()), Nearer * 20 <= After.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeSpreadTest,"DreamCity.Life.Reactions.APanicSpreadsThreeHopsAtMostAndEachReactsOnceAnIncident",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeSpreadTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 200);
	Streets.Run(20.0);
	// A blast far off the town's middle, its panic spreading through the crowd.
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusExplosion, Middle);
	int32 Deepest = 0;
	int32 Spread = 0;
	int32 Incident = 0;
	TSet<int32> Hops;
	for (int32 Step = 0; Step < 60; ++Step)
	{
		Streets.Run(0.1);
		for (const FDreamCityStimulus& Each : Streets.Agents->GetStimuli())
		{
			if (Each.Tag == DreamCity::Tags::StimulusPanic)
			{
				Deepest = FMath::Max(Deepest, Each.Hop);
				Hops.Add(Each.Hop);
				++Spread;
			}
			else if (Each.Tag == DreamCity::Tags::StimulusExplosion)
			{
				Incident = Each.Incident;
			}
		}
	}
	AddInfo(FString::Printf(TEXT("panic seen %d times, the deepest hop %d"), Spread, Deepest));
	TestTrue(TEXT("it spread"), Spread > 0 && Hops.Contains(1));
	TestTrue(TEXT("three hops at most (test 27)"), Deepest <= 3);
	// Each of those reacting, to the blast's incident once: whatever came again of it -- its panic -- left them as they were.
	TestTrue(TEXT("its incident's"), Incident != 0);
	const int32 Reacting = Streets.Crowd->NumReactingTo(Incident);
	TestTrue(FString::Printf(TEXT("those reacting to it, each once: %d"), Reacting), Reacting > 0 && Reacting <= Streets.Crowd->NumPeople());

	// Cooling, or still at it: a weaker stimulus after does not take them.
	TSet<uint32> Panicked;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
	{
		if (Streets.Crowd->GetReactionIncident(int32(Each.Key)) == Incident)
		{
			Panicked.Add(Each.Key);
		}
	}
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusKick, Middle);
	Streets.Run(0.5);
	int32 Taken = 0;
	for (const uint32 Number : Panicked)
	{
		Taken += Streets.Crowd->GetReactionIncident(int32(Number)) != Incident && Streets.Crowd->GetReactionIncident(int32(Number)) != 0 ? 1 : 0;
	}
	TestTrue(TEXT("some reacted to the blast"), Panicked.Num() > 0);
	TestEqual(TEXT("none of them taken by a kick after"), Taken, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeManyStimuliTest, "DreamCity.Life.Reactions.ManyStimuliAtOnceWhileAPanicSpreadsAreTakenAsTheyCome",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeManyStimuliTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 200);
	Streets.Run(20.0);
	// Shots all over the town at once, and a crash: the world's stimuli grow as those running spread them, taken in while the
	// crowd works out who feels them -- what was there before, kept as it was for the rest of the step.
	for (int32 Index = 0; Index < 6; ++Index)
	{
		Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle + FVector(-7500.0 + Index * 3000.0, (Index % 2) * 4000.0 - 2000.0, 0.0));
	}
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusCrash, Middle);
	int32 Most = 0;
	for (int32 Step = 0; Step < 30; ++Step)
	{
		Streets.Run(0.1);
		Most = FMath::Max(Most, Streets.Agents->GetStimuli().Num());
	}
	AddInfo(FString::Printf(TEXT("at most %d stimuli, %d reacting"), Most, Streets.Crowd->NumReacting()));
	TestTrue(TEXT("more stimuli than were reported, their panic spread"), Most > 7);
	TestTrue(TEXT("and the crowd reacting to them"), Streets.Crowd->NumReacting() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeGawkTest, "DreamCity.Life.Reactions.ACrashDrawsAtMostTwelveToLookOnWhoGoAsItIsOver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeGawkTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 200);
	Streets.Run(20.0);
	// A crash in the middle of the town's road (y 75 m).
	const FVector At(10000.0, 7500.0, 0.0);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusCrash, At);
	Streets.Run(25.0);
	int32 Gawking = 0;
	int32 Standing = 0;
	int32 InRing = 0;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
	{
		if (Each.Value.Value == EDreamCityStimulusReaction::Gawk)
		{
			++Gawking;
			const double From = FVector::Dist2D(Each.Value.Key, At);
			InRing += From >= 300.0 && From <= 2000.0 ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("%d looking on, %d of them 3 to 20 m off it"), Gawking, InRing));
	TestTrue(TEXT("some look on"), Gawking > 0);
	TestTrue(TEXT("twelve at most (test 28)"), Gawking <= 12);
	TestTrue(TEXT("most of them about it"), InRing * 2 >= Gawking);
	// Over in a minute: gone.
	Streets.Run(60.0);
	int32 Left = 0;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
	{
		Left += Each.Value.Value == EDreamCityStimulusReaction::Gawk ? 1 : 0;
	}
	TestEqual(TEXT("the crash over, none looking on"), Left, 0);
	(void)Standing;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeReactionsSameTest, "DreamCity.Life.Reactions.TheSameStimuliBetweenTheSameStepsGiveTheSameReactions",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeReactionsSameTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	const auto Once = [Data](const bool bLate)
	{
		FStreets Streets(*Data);
		Streets.Run(10.0);
		// Reported between steps: at once, or half a frame of the world's on -- the same step's either way.
		if (bLate)
		{
			Streets.Agents->Tick(0.01f);
		}
		Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
		Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusCrash, Middle + FVector(3000.0, 0.0, 0.0));
		Streets.Run(3.0);
		TMap<uint32, EDreamCityStimulusReaction> Out;
		for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
		{
			Out.Add(Each.Key, Each.Value.Value);
		}
		return Out;
	};
	const TMap<uint32, EDreamCityStimulusReaction> First = Once(false);
	const TMap<uint32, EDreamCityStimulusReaction> Second = Once(false);
	TestTrue(TEXT("the same reactions (test 33)"), First.Num() > 0 && First.OrderIndependentCompareEqual(Second));
	int32 Differ = 0;
	for (const TPair<uint32, EDreamCityStimulusReaction>& Each : Once(true))
	{
		Differ += First.FindRef(Each.Key) != Each.Value ? 1 : 0;
	}
	TestEqual(TEXT("reported later in the same step, the same"), Differ, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeSlowTest, "DreamCity.Life.Reactions.TheTrafficSlowsAboutAScareTillItIsOver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeSlowTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 50, true);
	Streets.Run(5.0);
	const FDreamCityVehicleSim* Sim = Streets.Traffic->GetSim();
	if (!TestNotNull(TEXT("its traffic"), Sim))
	{
		return false;
	}
	// The town's road through its middle.
	const TArray<int32> Tracks = Sim->GetGraph().TracksNear(Middle, 1000.0);
	if (!TestFalse(TEXT("a lane by its middle"), Tracks.IsEmpty()))
	{
		return false;
	}
	const int32 Track = Tracks[0];
	const double Along = Sim->GetGraph().GetTrack(Track).Length * 0.5;
	const auto SlowNear = [&]()
	{
		for (const int32 Each : Tracks)
		{
			const FDreamCityTrack& Of = Sim->GetGraph().GetTrack(Each);
			for (double At = 0.0; At <= Of.Length; At += 200.0)
			{
				if (Sim->IsSlowAt(Each, At) && FVector::Dist2D(Sim->GetGraph().PointAt(Each, At), Middle) < 1000.0)
				{
					return true;
				}
			}
		}
		return false;
	};
	TestFalse(TEXT("none slow"), SlowNear());
	(void)Along;
	(void)Track;
	// A gunshot: the lanes about it slow; a kick, not -- it only makes people look.
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusKick, Middle);
	Streets.Run(1.0);
	TestFalse(TEXT("a kick: none slow"), SlowNear());
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	Streets.Run(1.0);
	TestTrue(TEXT("a gunshot: those about it slow"), SlowNear());
	Streets.Run(6.0);
	TestFalse(TEXT("over: none"), SlowNear());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeReactionsCostTest, "DreamCity.Life.Reactions.WhatAnIncidentCostsTheCrowdAStep",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeReactionsCostTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	// The crowd's frames of a tenth of a second each, timed: none to react to, then a gunfight among them. Said, not held to:
	// what a machine takes is no test's to judge (Life.md, Reactions; design 9).
	FStreets Streets(*Data, 600);
	Streets.Run(20.0);
	const auto Time = [&Streets](const int32 Frames)
	{
		double Worst = 0.0;
		double Sum = 0.0;
		double Reacting = 0.0;
		double ReactingWorst = 0.0;
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Streets.Agents->Tick(0.1f);
			const double Began = FPlatformTime::Seconds();
			const double Was = Streets.Crowd->GetReactionsTime();
			Streets.Crowd->TickComponent(0.1f, LEVELTICK_All, nullptr);
			const double Took = (FPlatformTime::Seconds() - Began) * 1000.0;
			const double Reacted = (Streets.Crowd->GetReactionsTime() - Was) * 1000.0;
			Sum += Took;
			Worst = FMath::Max(Worst, Took);
			Reacting += Reacted;
			ReactingWorst = FMath::Max(ReactingWorst, Reacted);
		}
		return TTuple<double, double, double, double>(Sum / Frames, Worst, Reacting / Frames, ReactingWorst);
	};
	const TTuple<double, double, double, double> Quiet = Time(50);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	const TTuple<double, double, double, double> Shot = Time(50);
	AddInfo(FString::Printf(TEXT("%d people: a frame with none to react to %.3f ms (worst %.3f), of it reactions %.4f; the 5 s after a gunshot %.3f ms (worst %.3f), of it reactions %.3f (worst %.3f)"),
		Streets.Crowd->NumPeople(), Quiet.Get<0>(), Quiet.Get<1>(), Quiet.Get<2>(), Shot.Get<0>(), Shot.Get<1>(), Shot.Get<2>(), Shot.Get<3>()));
	TestTrue(TEXT("a crowd"), Streets.Crowd->NumPeople() > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeReactionPosesTest, "DreamCity.Life.Reactions.ThoseReactingFarOffAreDrawnAsTheyReact",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeReactionPosesTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data);
	if (!TestNotNull(TEXT("the world's agents"), Streets.Agents))
	{
		return false;
	}
	Streets.Run(20.0);
	TestEqual(TEXT("before it, none drawn running"), Streets.Poses().FindRef(4), 0);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	Streets.Run(1.5);
	int32 Running = 0;
	int32 Cowering = 0;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
	{
		Running += Each.Value.Value == EDreamCityStimulusReaction::Run ? 1 : 0;
		Cowering += Each.Value.Value == EDreamCityStimulusReaction::Cower ? 1 : 0;
	}
	const TMap<int32, int32> Drawn = Streets.Poses();
	AddInfo(FString::Printf(TEXT("%d running and %d cowering; drawn running %d, cowering %d, with a phone up %d"), Running, Cowering, Drawn.FindRef(4), Drawn.FindRef(5),
		Drawn.FindRef(6)));
	// Running, 4 (test 26); cowering, 5 and then running.
	TestTrue(TEXT("those running drawn running"), Running > 0 && Drawn.FindRef(4) >= Running && Drawn.FindRef(4) <= Running + Cowering);
	TestTrue(TEXT("those cowering drawn so, or running on"), Drawn.FindRef(5) <= Cowering);
	Streets.Run(60.0);
	TestEqual(TEXT("it over, none drawn running"), Streets.Poses().FindRef(4), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeReactionPolicyTest, "DreamCity.Life.Reactions.AGamesPolicySaysWhatTheyDoAboutAStimulus",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeReactionPolicyTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data);
	if (!TestNotNull(TEXT("the world's agents"), Streets.Agents))
	{
		return false;
	}
	const TSharedRef<FHurryOn> Policy = MakeShared<FHurryOn>();
	Streets.Crowd->SetPolicy(Policy);
	Streets.Run(20.0);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	Streets.Run(1.5);
	int32 Hurrying = 0;
	int32 Other = 0;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
	{
		Hurrying += Each.Value.Value == EDreamCityStimulusReaction::Hurry ? 1 : 0;
		Other += Each.Value.Value != EDreamCityStimulusReaction::Hurry && Each.Value.Value != EDreamCityStimulusReaction::None ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("asked %d times; %d hurrying, %d otherwise"), Policy->Asked, Hurrying, Other));
	TestTrue(TEXT("asked of each who felt it"), Policy->Asked > 30);
	TestTrue(TEXT("all of them hurrying on, as it says"), Hurrying > 30 && Other == 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeReactionAskedTest, "DreamCity.Life.Reactions.ABehaviourAskedWhatTheyDoAboutAStimulusIsDoneBy",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeReactionAskedTest::RunTest(const FString& Parameters)
{
	UStateTree* Unflappable = LoadObject<UStateTree>(nullptr, TEXT("/DreamCity/Behaviours/Examples/ST_Unflappable.ST_Unflappable"));
	if (!TestTrue(TEXT("the plugin's unflappable passer-by is there, compiled"), Unflappable && Unflappable->IsReadyToRun()))
	{
		return true;
	}
	UDreamCityData* Data = Town(*this);
	if (!Data)
	{
		return false;
	}
	FStreets Streets(*Data, 150, false, [Unflappable](UDreamCityCrowdComponent& Crowd) { Crowd.Behaviour.SetStateTree(Unflappable); });
	if (!TestNotNull(TEXT("the world's agents"), Streets.Agents))
	{
		return false;
	}
	Streets.Run(20.0);
	Streets.Agents->ReportStimulus(DreamCity::Tags::StimulusGunshot, Middle);
	Streets.Run(1.5);
	// Asked, each who felt it (test 34): those it panicked run, the rest take no notice.
	int32 Answered = 0;
	Streets.Crowd->GetBrains()->ForEach([&Answered](const FDreamCityBrain& Brain)
	{
		Answered += Brain.Mind.Asked == DreamCity::Tags::DecideReact && Brain.Mind.bAnswered ? 1 : 0;
	});
	int32 Panicked = 0;
	int32 PanickedRunning = 0;
	int32 Felt = 0;
	int32 Shrugged = 0;
	for (const TPair<uint32, TPair<FVector, EDreamCityStimulusReaction>>& Each : Streets.Who())
	{
		if (Streets.Crowd->GetReactionIncident(int32(Each.Key)) == 0)
		{
			continue;
		}
		const EDreamCityStimulusReaction Kind = Each.Value.Value;
		const bool bPanicked = Streets.Crowd->GetReactionTier(int32(Each.Key)) == EDreamCityReactionTier::Panic;
		Panicked += bPanicked && Kind != EDreamCityStimulusReaction::None ? 1 : 0;
		PanickedRunning += bPanicked && Kind == EDreamCityStimulusReaction::Run ? 1 : 0;
		++Felt;
		Shrugged += Kind == EDreamCityStimulusReaction::None ? 1 : 0;
	}
	AddInfo(FString::Printf(TEXT("answered %d; of %d who felt it, %d panicked, %d of them running; %d took no notice"), Answered, Felt, Panicked, PanickedRunning, Shrugged));
	TestTrue(TEXT("their behaviours asked, and answering"), Answered > 0);
	TestTrue(TEXT("those it panicked running, as answered"), Panicked > 0 && PanickedRunning == Panicked);
	TestTrue(TEXT("the rest taking no notice"), Shrugged > 0 && Panicked + Shrugged == Felt);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeRainTest, "DreamCity.Life.Reactions.InTheRainFewerAreOutMostUnderUmbrellasTheRestQuickerAndNoneSatOutInIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeRainTest::RunTest(const FString& Parameters)
{
	UDreamCityData* Data = Town(*this);
	UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
	if (!Data || !TestNotNull(TEXT("a mesh to carry"), Cone))
	{
		return false;
	}
	FStreets Streets(*Data, 150, false, [Cone](UDreamCityCrowdComponent& Crowd) { Crowd.Umbrella = Cone; });
	UDreamCityAgentsSubsystem* Agents = Streets.Agents;
	if (!TestNotNull(TEXT("the world's agents"), Agents))
	{
		return false;
	}
	// In the afternoon, when the idle are out at leisure -- those the rain keeps in; at noon they are home.
	Agents->HoldHourOfDay(15.0f);
	// Raining from 0.15, and until below 0.05 again.
	TestFalse(TEXT("no rain said, none"), Agents->IsRaining());
	Agents->SetRain(0.1f);
	TestFalse(TEXT("a drizzle, none"), Agents->IsRaining());
	Agents->SetRain(0.2f);
	TestTrue(TEXT("rain"), Agents->IsRaining());
	Agents->SetRain(0.1f);
	TestTrue(TEXT("rain still, lighter"), Agents->IsRaining());
	Agents->SetRain(0.0f);
	TestFalse(TEXT("over"), Agents->IsRaining());

	Streets.Run(60.0);
	const float DryDensity = Streets.Crowd->GetLifeDensityNow();
	// Those sat or stood out of doors, by the points they hold.
	const auto SatOut = [&Streets]()
	{
		int32 Out = 0;
		Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			FDreamCityHeldSpot Held;
			if (Streets.Crowd->DescribeHeldSpot(int32(Person.Number), Held) && Held.bThere
				&& !Held.Tags.ContainsByPredicate([](const FString& Tag) { return Tag == TEXT("sheltered") || Tag.StartsWith(TEXT("shop:")); }))
			{
				++Out;
			}
		});
		return Out;
	};
	const int32 SatOutDry = SatOut();
	Agents->SetRain(0.8f);
	Streets.Run(30.0);
	const float WetDensity = Streets.Crowd->GetLifeDensityNow();
	int32 Walking = 0;
	int32 Under = 0;
	int32 Quicker = 0;
	int32 Without = 0;
	Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		if (Person.AtSpot.Stage != EDreamCityAtSpot::None || Person.bExternal || Streets.Crowd->GetReaction(int32(Person.Number)) != EDreamCityStimulusReaction::None)
		{
			return;
		}
		++Walking;
		const bool bUnder = Streets.Crowd->IsUnderUmbrella(int32(Person.Number));
		Under += bUnder ? 1 : 0;
		Without += bUnder ? 0 : 1;
		Quicker += !bUnder && Person.Orders.PaceFactor >= 1.29 ? 1 : 0;
	});
	int32 DrawnUnder = 0;
	Streets.Poses(&DrawnUnder);
	const int32 Umbrellas = Streets.DrawnOf(Cone);
	const int32 SatOutWet = SatOut();
	AddInfo(FString::Printf(TEXT("density dry %.2f, wet %.2f; of %d walking, %d under umbrellas (%d drawn so, %d umbrellas drawn), %d of %d without quicker; sat out dry %d, wet %d"),
		DryDensity, WetDensity, Walking, Under, DrawnUnder, Umbrellas, Quicker, Without, SatOutDry, SatOutWet));
	TestTrue(TEXT("fewer out in the rain (test 30)"), WetDensity < DryDensity);
	TestTrue(TEXT("about six in ten under an umbrella"), Walking > 30 && Under * 100 >= Walking * 45 && Under * 100 <= Walking * 75);
	TestTrue(TEXT("each drawn under one, an umbrella drawn with each"), DrawnUnder >= Under && Umbrellas == DrawnUnder);
	TestTrue(TEXT("those without one quicker"), Without > 0 && Quicker == Without);
	TestEqual(TEXT("none sat or stood out in it"), SatOutWet, 0);

	// Over: their umbrellas put away, and their paces as they were.
	Agents->SetRain(0.0f);
	Streets.Run(1.0);
	int32 UnderAfter = 0;
	int32 QuickerAfter = 0;
	Streets.Crowd->GetSim()->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
	{
		UnderAfter += Streets.Crowd->IsUnderUmbrella(int32(Person.Number)) ? 1 : 0;
		QuickerAfter += Person.Orders.PaceFactor >= 1.29 && Streets.Crowd->GetReaction(int32(Person.Number)) == EDreamCityStimulusReaction::None ? 1 : 0;
	});
	TestEqual(TEXT("the rain over, no umbrellas up"), UnderAfter, 0);
	TestEqual(TEXT("nor drawn"), Streets.DrawnOf(Cone), 0);
	TestEqual(TEXT("nobody quicker for it"), QuickerAfter, 0);
	TestEqual(TEXT("as many as dry again"), Streets.Crowd->GetLifeDensityNow(), DryDensity);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeCrashTest, "DreamCity.Life.Reactions.AVehicleCrashesComingTogetherAsFastAsItsCrashSpeed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeCrashTest::RunTest(const FString& Parameters)
{
	const UDreamCityTrafficComponent* Defaults = GetDefault<UDreamCityTrafficComponent>();
	TestEqual(TEXT("6 m/s"), Defaults->CrashSpeed, 600.0f);
	TestTrue(TEXT("head on at 4 and 3 m/s: a crash"), UDreamCityTrafficComponent::IsCrash(FVector(400.0, 0.0, 0.0), FVector(-300.0, 0.0, 0.0), FVector(-1.0, 0.0, 0.0), 600.0));
	TestFalse(TEXT("into the back of one at 8 against 5: none"), UDreamCityTrafficComponent::IsCrash(FVector(800.0, 0.0, 0.0), FVector(500.0, 0.0, 0.0), FVector(-1.0, 0.0, 0.0), 600.0));
	TestTrue(TEXT("into a wall at 7 m/s: a crash"), UDreamCityTrafficComponent::IsCrash(FVector(700.0, 0.0, 0.0), FVector::ZeroVector, FVector(-1.0, 0.0, 0.0), 600.0));
	TestFalse(TEXT("scraping along it at 20 m/s: none"), UDreamCityTrafficComponent::IsCrash(FVector(2000.0, 0.0, 0.0), FVector::ZeroVector, FVector(0.0, 1.0, 0.0), 600.0));
	return true;
}
}

#endif
