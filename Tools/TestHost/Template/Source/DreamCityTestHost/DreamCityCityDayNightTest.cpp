// Copyright DreamMoon. All Rights Reserved.

// Step 7 of v3's "a city's day" demo, headless: at night the city's windows are lit as its people's routines have them -- the
// hour the world's clock holds is the hour its materials light them by, and of its windows far more are lit in the evening
// than before dawn -- and seen from far off, its far view stays: at each quality that draws one, its buildings' outlines and
// its lights, none of them hidden or cut off by distance. On TokyoDay (DREAMCITY_CITYDAY_CITY names another). Not run where
// the city is not in the host.

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityData.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarLights.h"
#include "DreamCityFarQuality.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMisc.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCityDayNightTest
{
	const TCHAR* const TokyoDay = TEXT("/Game/DreamCity/TokyoDay.TokyoDay");

	/** The evening and the small hours the windows are compared at. */
	constexpr float Evening = 20.0f;
	constexpr float SmallHours = 3.0f;

	/** How far off the city its far view is looked at from, cm. */
	constexpr double FarOff = 400000.0;

	/** A world played as a game's, a floor at 0 under Area. */
	struct FPlayed
	{
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;

		explicit FPlayed(const FBox& Area)
		{
			FrameCounter = GFrameCounter;
			const UWorld::InitializationValues Values = UWorld::InitializationValues().CreatePhysicsScene(true).ShouldSimulatePhysics(true).EnableTraceCollision(true);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			const FVector Middle = Area.IsValid ? Area.GetCenter() : FVector::ZeroVector;
			const FVector Size = Area.IsValid ? Area.GetSize() + FVector(20000.0) : FVector(40000.0);
			AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(Middle.X, Middle.Y, -50.0), FRotator::ZeroRotator);
			Floor->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Floor->SetActorScale3D(FVector(Size.X / 100.0, Size.Y / 100.0, 1.0));
			World->InitializeActorsForPlay(FURL());
			World->BeginPlay();
			if (!World->HasBegunPlay() && World->GetWorldSettings())
			{
				World->GetWorldSettings()->NotifyBeginPlay();
			}
		}

		~FPlayed()
		{
			World->BeginTearingDown();
			World->EndPlay(EEndPlayReason::Quit);
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
			GFrameCounter = FrameCounter;
		}

		void Tick(const double Seconds) const
		{
			for (double Done = 0.0; Done < Seconds; Done += 1.0 / 30.0)
			{
				World->Tick(LEVELTICK_All, 1.0f / 30.0f);
				++GFrameCounter;
			}
		}
	};

	/** A console variable set for the test and put back after. */
	class FHeld
	{
	public:
		FHeld(const TCHAR* Name, const TCHAR* Value)
			: Variable(IConsoleManager::Get().FindConsoleVariable(Name))
		{
			if (Variable)
			{
				Was = Variable->GetString();
				Variable->Set(Value, ECVF_SetByCode);
			}
		}

		~FHeld()
		{
			if (Variable)
			{
				Variable->Set(*Was, ECVF_SetByCode);
			}
		}

		void Set(const TCHAR* Value) const
		{
			if (Variable)
			{
				Variable->Set(Value, ECVF_SetByCode);
			}
		}

		bool IsValid() const { return Variable != nullptr; }

	private:
		IConsoleVariable* Variable = nullptr;
		FString Was;
	};

	/** Of a city's windows of one kind (DreamCity::Windows: Home, Shop, Office, Other) -- any where Kind is 0 -- how many, and
	 *  how many are lit at Hour, as its materials light them. */
	struct FLit
	{
		int32 Windows = 0;
		int32 Lit = 0;

		double Share() const { return Windows > 0 ? static_cast<double>(Lit) / Windows : 0.0; }
	};

	FLit LitAt(const UDreamCityData& City, const double Hour, const float Kind)
	{
		FLit Out;
		for (const FDreamCityInstanceGroup& Group : City.Instances)
		{
			for (int32 Index = 0; Index < Group.Lights.Num(); ++Index)
			{
				const FVector3f& Light = Group.Lights[Index];
				const bool bWindow = Light.X >= DreamCity::Windows::Home && Light.X <= DreamCity::Windows::Other;
				if (!bWindow || (Kind > 0.0f && Light.X != Kind))
				{
					continue;
				}
				const float Rise = Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index].Y : 0.0f;
				++Out.Windows;
				Out.Lit += DreamCity::Night::WindowLit(Light, Rise, Hour) ? 1 : 0;
			}
		}
		return Out;
	}

	/** What the world's materials are told of the night (MPC_DreamCity): how dark it is, and the hour. */
	bool NightOf(UWorld& World, float& OutNight, float& OutHour)
	{
		const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		const UMaterialParameterCollectionInstance* Instance = Collection ? World.GetParameterCollectionInstance(Collection) : nullptr;
		return Instance && Instance->GetScalarParameterValue(DreamCity::Night::Parameter, OutNight)
			&& Instance->GetScalarParameterValue(DreamCity::Night::HourParameter, OutHour);
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityHostCityDayNightTest, "DreamCityHost.CityDay.WindowsAreLitAsTheHourHasThemAndTheFarViewStaysFromFarOff",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityHostCityDayNightTest::RunTest(const FString& Parameters)
	{
		const FString Named = FPlatformMisc::GetEnvironmentVariable(TEXT("DREAMCITY_CITYDAY_CITY"));
		const FString Path = Named.IsEmpty() ? FString(TokyoDay) : (Named.Contains(TEXT(".")) ? Named : Named + TEXT(".") + FPaths::GetBaseFilename(Named));
		UDreamCityData* City = LoadObject<UDreamCityData>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!City)
		{
			AddInfo(FString::Printf(TEXT("no %s in this host: not run"), *Path));
			return true;
		}
		const auto Say = [this](const FString& Line)
		{
			AddInfo(Line);
			UE_LOG(LogTemp, Display, TEXT("CityDayNight: %s"), *Line);
		};
		namespace Windows = DreamCity::Windows;

		// The windows: the hour the world's clock is held at is the hour its materials light them by.
		{
			FPlayed Played(City->Bounds);
			ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
			Actor->City = City;
			Actor->Redraw();
			UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Played.World);
			if (!TestTrue(TEXT("the world's agents, its clock"), Agents != nullptr))
			{
				return false;
			}
			const auto At = [&](const float Hour, float& OutNight, float& OutHour)
			{
				Agents->HoldHourOfDay(Hour);
				Played.Tick(0.5);
				return NightOf(*Played.World, OutNight, OutHour);
			};
			float NoonNight = 0.0f, NoonHour = 0.0f, EveningNight = 0.0f, EveningHour = 0.0f, LateNight = 0.0f, LateHour = 0.0f;
			const bool bTold = At(12.0f, NoonNight, NoonHour) && At(Evening, EveningNight, EveningHour) && At(SmallHours, LateNight, LateHour);
			TestTrue(TEXT("the materials told the night"), bTold);
			TestTrue(FString::Printf(TEXT("the hour they are told is the clock's (%.2f, %.2f, %.2f)"), NoonHour, EveningHour, LateHour),
				FMath::IsNearlyEqual(NoonHour, 12.0f, 0.05f) && FMath::IsNearlyEqual(EveningHour, Evening, 0.05f) && FMath::IsNearlyEqual(LateHour, SmallHours, 0.05f));
			TestTrue(FString::Printf(TEXT("day at noon, night in the evening and the small hours (%.2f, %.2f, %.2f)"), NoonNight, EveningNight, LateNight),
				NoonNight < 0.1f && EveningNight > 0.5f && LateNight > 0.5f);

			// Lit by the hour the materials were told.
			const FLit All20 = LitAt(*City, EveningHour, 0.0f);
			const FLit All3 = LitAt(*City, LateHour, 0.0f);
			const FLit Homes20 = LitAt(*City, EveningHour, Windows::Home);
			const FLit Homes3 = LitAt(*City, LateHour, Windows::Home);
			const FLit Shops20 = LitAt(*City, EveningHour, Windows::Shop);
			const FLit Shops3 = LitAt(*City, LateHour, Windows::Shop);
			const FLit Offices20 = LitAt(*City, EveningHour, Windows::Office);
			const FLit Offices3 = LitAt(*City, LateHour, Windows::Office);
			if (!TestTrue(FString::Printf(TEXT("the city's windows (%d)"), All20.Windows), All20.Windows > 1000))
			{
				return false;
			}
			TestTrue(FString::Printf(TEXT("more than half again as many lit at %.0f as at %.0f (%.3f, %.3f)"), Evening, SmallHours, All20.Share(), All3.Share()),
				All20.Share() > 1.5 * All3.Share() && All20.Share() > All3.Share() + 0.1);
			TestTrue(FString::Printf(TEXT("some lit still in the small hours (%.3f)"), All3.Share()), All3.Lit > 0);
			TestTrue(FString::Printf(TEXT("homes lit in the evening, fewer in the small hours (%.3f, %.3f)"), Homes20.Share(), Homes3.Share()),
				Homes20.Windows == 0 || Homes20.Share() > Homes3.Share());
			Say(FString::Printf(TEXT("the clock at 12, %.0f, %.0f: the materials told the hour %.2f, %.2f, %.2f, the night %.2f, %.2f, %.2f"),
				Evening, SmallHours, NoonHour, EveningHour, LateHour, NoonNight, EveningNight, LateNight));
			Say(FString::Printf(TEXT("windows %d, lit at %.0f %.3f, at %.0f %.3f; homes %d: %.3f, %.3f; shops' fronts %d: %.3f, %.3f; offices %d: %.3f, %.3f"),
				All20.Windows, Evening, All20.Share(), SmallHours, All3.Share(), Homes20.Windows, Homes20.Share(), Homes3.Share(), Shops20.Windows, Shops20.Share(),
				Shops3.Share(), Offices20.Windows, Offices20.Share(), Offices3.Share()));
		}

		// The far view from far off, at night, at each quality that draws one: its outlines and its lights all there.
		{
			const FHeld Quality(TEXT("DreamCity.Far.Quality"), TEXT("0"));
			if (!TestTrue(TEXT("its quality's switch"), Quality.IsValid()))
			{
				return false;
			}
			FPlayed Played(City->Bounds);
			ADreamCityActor* Actor = Played.World->SpawnActor<ADreamCityActor>();
			Actor->City = City;
			UDreamCityFarComponent* View = Actor->Far;
			UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(Played.World);
			if (!TestTrue(TEXT("its far view, the world's clock"), View && Agents))
			{
				return false;
			}
			Agents->HoldHourOfDay(21.0f);
			const FVector From = City->Bounds.GetCenter() + FVector(FarOff, 0.0, 30000.0);
			// What its far lights are made of (DreamCity::Far::LightsOf): its lights' points, a shop's those of a lot, and its
			// signs' letters.
			int32 LightPoints = 0;
			int32 ShopPoints = 0;
			for (const FDreamCityPoint& Point : City->Points)
			{
				LightPoints += Point.HasTag(DreamCity::PointTags::Light) ? 1 : 0;
				ShopPoints += Point.HasTag(DreamCity::PointTags::Light) && Point.Lot.IsValid() ? 1 : 0;
			}
			int32 Letters = 0;
			for (const FDreamCityInstanceGroup& Group : City->Instances)
			{
				Letters += Group.CullDistance > 0.0f && Group.Lights.Num() == Group.Transforms.Num() ? Group.Lights.Num() : 0;
			}
			Say(FString::Printf(TEXT("its lights' points %d, of them a shop's %d; pieces lit with a distance they are drawn to, as signs' letters are: %d"),
				LightPoints, ShopPoints, Letters));
			for (const int32 Level : { 1, 2, 3 })
			{
				Quality.Set(*FString::FromInt(Level));
				for (int32 Step = 0; Step < 600 && (View->NumBoxes() == 0 || View->IsWorking()); ++Step)
				{
					Played.Tick(1.0 / 30.0);
				}
				Played.Tick(0.2);
				namespace Far = DreamCity::Far;
				// Every group it draws: shown, of instances, never cut off by distance, its bounds reaching every instance of it.
				int32 Groups = 0;
				int32 Cut = 0;
				int32 Hidden = 0;
				double Farthest = 0.0;
				TArray<UInstancedStaticMeshComponent*> Drawn;
				Actor->GetComponents(Drawn);
				for (const UInstancedStaticMeshComponent* Group : Drawn)
				{
					if (Group->GetInstanceCount() == 0 || !Group->IsVisible())
					{
						continue;
					}
					++Groups;
					Cut += Group->LDMaxDrawDistance > 0.0f || Group->CachedMaxDrawDistance > 0.0f ? 1 : 0;
					Hidden += Group->bHiddenInGame ? 1 : 0;
					Farthest = FMath::Max(Farthest, FVector::Dist(From, Group->Bounds.Origin) + Group->Bounds.SphereRadius);
				}
				const int32 Lamps = View->NumLightsOf(Far::EFarLightKind::Lamp);
				const int32 Aviation = View->NumLightsOf(Far::EFarLightKind::Aviation);
				const FString Of = FString::Printf(TEXT("quality %d"), Level);
				TestEqual(Of + TEXT(": drawn at it"), View->GetQuality(), Level);
				TestTrue(Of + FString::Printf(TEXT(": its outlines, boxes %d and roofs %d"), View->NumBoxes(), View->NumRoofs()),
					View->NumBoxes() > 0 && View->IsLayerShown(Far::EFarLayer::Buildings));
				TestTrue(Of + FString::Printf(TEXT(": its lights, %d (lamps %d)"), View->NumLights(), Lamps), View->NumLights() > 0 && Lamps > 0
					&& View->IsLayerShown(Far::EFarLayer::Lights));
				TestEqual(Of + TEXT(": none of its cells hidden, none drawn near"), View->NumDrawnCells(), 0);
				TestEqual(Of + TEXT(": nothing of it cut off by distance"), Cut, 0);
				TestEqual(Of + TEXT(": nothing of it hidden"), Hidden, 0);
				Say(FString::Printf(TEXT("quality %d from %.0f km off: boxes %d, roofs %d, ground %d, lights %d (lamps %d, aviation %d, shops %d, signs %d), bands %d; %d groups shown, %d cut off by distance, %d hidden, the farthest %.1f km"),
					Level, FarOff / 100000.0, View->NumBoxes(), View->NumRoofs(), View->NumGroundPatches(), View->NumLights(), Lamps, Aviation,
					View->NumLightsOf(Far::EFarLightKind::Shop), View->NumLightsOf(Far::EFarLightKind::Sign), View->NumBands(), Groups, Cut, Hidden, Farthest / 100000.0));
			}
		}
		return true;
	}
}

#endif
