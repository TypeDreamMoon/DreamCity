// Copyright DreamMoon. All Rights Reserved.

// A city's one time: the hour of the day, from the level's sun, the world's city clock or as set, and how dark it is worked
// out from it; and a building's windows lit as the hour and what they are for say (Kits.md, Lit windows), the library's
// masters and the window function lighting them with the same code.

#include "Components/PointLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionFunctionOutput.h"
#include "Materials/MaterialFunction.h"
#include "Materials/MaterialParameterCollection.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNightHourTests
{
	/** A clock that stands where it is set. */
	class FClock final : public IDreamCityClock
	{
	public:
		double Hour = 8.0;

		virtual double GetClockHour() const override
		{
			return Hour;
		}

		virtual void SetClockHour(const double In) override
		{
			Hour = In;
		}
	};

	/** A random as a building's or a window's is: 24 bits. */
	float Unit(FRandomStream& Stream)
	{
		return FMath::FloorToFloat(Stream.FRand() * 16777216.0f) / 16777216.0f;
	}

#if WITH_EDITORONLY_DATA
	/** The code of the Custom node described so in Expressions; empty for none. */
	FString CodeOf(const TConstArrayView<TObjectPtr<UMaterialExpression>> Expressions, const TCHAR* Description)
	{
		for (const UMaterialExpression* Expression : Expressions)
		{
			const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression);
			if (Custom && Custom->Description == Description)
			{
				return Custom->Code;
			}
		}
		return FString();
	}
#endif
}

using namespace DreamCityNightHourTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightHourTest, "DreamCity.Night.ItIsAsDarkAsTheSunStandsLowAtTheHour",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightHourTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Night;
	// The sun 90 degrees up at noon and 15 an hour lower either side: light until 17:44 and from 6:16, dark from 18:24 to 5:36.
	TestEqual(TEXT("noon"), FromHour(12.0), 0.0);
	TestEqual(TEXT("midnight"), FromHour(0.0), 1.0);
	TestEqual(TEXT("still light at 17:44"), FromHour(17.0 + 44.0 / 60.0), 0.0, 1e-9);
	TestEqual(TEXT("dark at 18:24"), FromHour(18.4), 1.0, 1e-9);
	TestEqual(TEXT("and until 5:36"), FromHour(5.6), 1.0, 1e-9);
	TestEqual(TEXT("light again at 6:16"), FromHour(6.0 + 16.0 / 60.0), 0.0, 1e-9);
	TestTrue(TEXT("darker as the evening goes"), FromHour(18.0) > FromHour(17.9) && FromHour(18.2) > FromHour(18.0));
	TestEqual(TEXT("halfway when the sun is a degree down"), FromHour(18.0 + 1.0 / 15.0), 0.5, 1e-9);
	TestEqual(TEXT("the next day's hour as this one's"), FromHour(42.0), FromHour(18.0), 1e-12);
	for (const double Hour : { 0.5, 5.0, 9.25, 12.0, 15.5, 19.0, 23.75 })
	{
		TestEqual(FString::Printf(TEXT("the sun at %.2f says it is %.2f"), Hour, Hour), HourFromSun(ElevationAt(Hour), Hour >= 12.0), Hour, 1e-9);
	}

	// The collection the materials read the hour from, noon unless set; its parameter's identity fixed.
	const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (TestNotNull(TEXT("the collection"), Collection))
	{
		const FCollectionScalarParameter* Hour = Collection->GetScalarParameterByName(HourParameter);
		if (TestNotNull(TEXT("its Hour"), Hour))
		{
			TestEqual(TEXT("noon unless set"), Hour->DefaultValue, 12.0f);
			TestTrue(TEXT("its identity"), Hour->Id == FGuid(0x4E697465, 0x486F7572, 0x44726561, 0x6D436974));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightClockTest, "DreamCity.Night.TheCityGoesByOneHourTheSunsTheClocksOrTheOneSet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightClockTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	UWorld& Into = World.Get();
	IDreamCityClock* const Was = DreamCity::Night::ClockOf(&Into);
	FClock Clock;
	DreamCity::Night::SetClock(&Into, &Clock);
	ON_SCOPE_EXIT
	{
		DreamCity::Night::SetClock(&Into, Was);
	};
	ADreamCityActor* City = Into.SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city"), City) || !TestNotNull(TEXT("its night"), City->Night.Get()))
	{
		return false;
	}
	UDreamCityNightComponent& Night = *City->Night;
	Night.bSetMaterials = false;
	Night.MaxLights = 0;
	const auto Refresh = [&Night] { Night.Refresh(FVector::ZeroVector); };

	// No sun: the clock's hour, and how dark it is.
	Refresh();
	TestEqual(TEXT("the clock's hour"), Night.Hour, 8.0f);
	TestEqual(TEXT("day at 8"), Night.Night, 0.0f);
	Clock.Hour = 21.0;
	Refresh();
	TestEqual(TEXT("the clock run on"), Night.Hour, 21.0f);
	TestEqual(TEXT("night at 21"), Night.Night, 1.0f);

	// The hour set, the clock not followed: the clock set to it, so the agents go by it too.
	Night.bFollowClock = false;
	Night.Hour = 3.0f;
	Refresh();
	TestEqual(TEXT("the clock set to the hour"), Clock.Hour, 3.0, 1e-6);
	Night.bFollowClock = true;

	// A sun 40 degrees up, first seen: the hour it stands at, on the side of noon the hour was on -- morning -- the clock
	// set to it.
	// (Turned once spawned: a directional light is spawned pitched down already, and the turn it is spawned with added.)
	ADirectionalLight* Sun = Into.SpawnActor<ADirectionalLight>();
	if (!TestNotNull(TEXT("a sun"), Sun))
	{
		return false;
	}
	Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Sun->SetActorRotation(FRotator(-40.0, 30.0, 0.0));
	Refresh();
	TestEqual(TEXT("the sun's hour"), Night.Hour, static_cast<float>(12.0 - 50.0 / 15.0), 1e-4f);
	TestEqual(TEXT("the clock set to the sun"), Clock.Hour, 12.0 - 50.0 / 15.0, 1e-4);

	// Standing still, the clock runs the hour on: the sun does not hold the agents' day.
	Clock.Hour = 10.0;
	Refresh();
	TestEqual(TEXT("the clock's hour while the sun stands"), Night.Hour, 10.0f);

	// Sinking, after noon: 15 degrees under the horizon is 19:00.
	Sun->SetActorRotation(FRotator(15.0, 30.0, 0.0));
	Refresh();
	TestEqual(TEXT("the sun sinking, evening"), Night.Hour, 19.0f, 1e-4f);
	TestEqual(TEXT("the clock set to it"), Clock.Hour, 19.0, 1e-4);
	TestEqual(TEXT("night"), Night.Night, 1.0f);

	// Climbing, before: 10 degrees under is 5:20.
	Sun->SetActorRotation(FRotator(10.0, 30.0, 0.0));
	Refresh();
	TestEqual(TEXT("the sun climbing, morning"), Night.Hour, static_cast<float>(12.0 - 100.0 / 15.0), 1e-4f);

	// With no clock, the sun all the while, though it stands still.
	DreamCity::Night::SetClock(&Into, nullptr);
	Night.Hour = 9.0f;
	Refresh();
	TestEqual(TEXT("the sun's hour again"), Night.Hour, static_cast<float>(12.0 - 100.0 / 15.0), 1e-4f);

	// Neither followed: as set.
	Night.bFollowSun = false;
	Night.Hour = 14.0f;
	Refresh();
	TestEqual(TEXT("as set"), Night.Hour, 14.0f);
	TestEqual(TEXT("light at 14"), Night.Night, 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightConsoleTest, "DreamCity.Night.TheConsoleHoldsTheHourAndScalesEachLight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightConsoleTest::RunTest(const FString& Parameters)
{
	IConsoleVariable* Held = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Hour"));
	IConsoleVariable* Shops = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.Shops"));
	if (!TestNotNull(TEXT("the hour"), Held) || !TestNotNull(TEXT("the shops' light"), Shops))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UWorld& Into = World.Get();
	IDreamCityClock* const Was = DreamCity::Night::ClockOf(&Into);
	FClock Clock;
	DreamCity::Night::SetClock(&Into, &Clock);
	ON_SCOPE_EXIT
	{
		Held->Set(-1.0f, ECVF_SetByCode);
		Shops->Set(1.0f, ECVF_SetByCode);
		DreamCity::Night::SetClock(&Into, Was);
	};
	// A street light, and a light over a shop's front.
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	for (const bool bShop : { false, true })
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(bShop ? 300.0 : 0.0, 0.0, 400.0);
		Point.Lot = bShop ? FDreamCityId(EDreamCityIdKind::Lot, 7) : FDreamCityId();
	}
	ADreamCityActor* City = Into.SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city"), City) || !TestNotNull(TEXT("its night"), City->Night.Get()))
	{
		return false;
	}
	City->City = Data;
	UDreamCityNightComponent& Night = *City->Night;
	Night.bSetMaterials = false;

	// Held at 23, whatever the clock says, the clock held to it.
	Clock.Hour = 9.0;
	Held->Set(23.0f, ECVF_SetByCode);
	Night.Refresh(FVector::ZeroVector);
	TestEqual(TEXT("the hour held"), Night.Hour, 23.0f);
	TestEqual(TEXT("the clock held to it"), Clock.Hour, 23.0, 1e-6);
	TestEqual(TEXT("night"), Night.Night, 1.0f);

	// The shops' light none: their lights dark, the street's as they were.
	Shops->Set(0.0f, ECVF_SetByCode);
	Night.Refresh(FVector::ZeroVector);
	TArray<UPointLightComponent*> Lights;
	City->GetComponents(Lights);
	float Street = -1.0f;
	float Shop = -1.0f;
	for (const UPointLightComponent* Light : Lights)
	{
		if (Light->IsVisible())
		{
			(Light->GetComponentLocation().X > 150.0 ? Shop : Street) = Light->Intensity;
		}
	}
	TestEqual(TEXT("the shop's light dark"), Shop, 0.0f);
	TestEqual(TEXT("the street's as it was"), Street, Night.Intensity);

	// Let go, the clock's hour again.
	Held->Set(-1.0f, ECVF_SetByCode);
	Clock.Hour = 10.0;
	Night.Refresh(FVector::ZeroVector);
	TestEqual(TEXT("the clock's hour once let go"), Night.Hour, 10.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightWindowsTest, "DreamCity.Night.WindowsAreLitAsTheHourAndWhatTheyAreForSay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightWindowsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Night;
	namespace Windows = DreamCity::Windows;
	// Homes most at nine, fewer through the night; offices through the day; shops while open; other buildings as homes, fewer.
	TestTrue(TEXT("homes at 21, more than at 1, more than at 4"), WindowShare(Windows::Home, 21.0) > WindowShare(Windows::Home, 1.0) && WindowShare(Windows::Home, 1.0) > WindowShare(Windows::Home, 4.0));
	TestTrue(TEXT("offices at 10, more than at 22"), WindowShare(Windows::Office, 10.0) > 0.8f && WindowShare(Windows::Office, 22.0) < 0.1f);
	TestTrue(TEXT("shops at 20, more than at 23"), WindowShare(Windows::Shop, 20.0) > 0.9f && WindowShare(Windows::Shop, 23.0) < 0.1f);
	TestTrue(TEXT("other buildings fewer than homes"), WindowShare(Windows::Other, 21.0) < WindowShare(Windows::Home, 21.0));
	TestEqual(TEXT("between hours, between"), WindowShare(Windows::Home, 20.5), 0.5f * (WindowShare(Windows::Home, 20.0) + WindowShare(Windows::Home, 21.0)), 1e-6f);
	TestEqual(TEXT("the next day's as this one's"), WindowShare(Windows::Home, 45.0), WindowShare(Windows::Home, 21.0), 1e-6f);

	// Of many windows, the share their tables say lit.
	FRandomStream Stream(20261118);
	for (const float Use : { Windows::Home, Windows::Shop, Windows::Office, Windows::Other })
	{
		for (const double Hour : { 2.0, 9.0, 21.0 })
		{
			int32 Lit = 0;
			constexpr int32 Count = 20000;
			for (int32 Index = 0; Index < Count; ++Index)
			{
				// Low on its building, where an office's whole floors lit after its day are few.
				Lit += WindowLit(FVector3f(Use, Unit(Stream), Unit(Stream)), 0.0f, Hour) ? 1 : 0;
			}
			const float Expected = WindowShare(Use, Hour) + (Use == Windows::Office ? (1.0f - WindowShare(Use, Hour)) * OvertimeShare(Hour) : 0.0f);
			TestEqual(FString::Printf(TEXT("use %.0f at %.0f"), Use, Hour), static_cast<float>(Lit) / Count, Expected, 0.03f);
		}
	}

	// An office's floors lit whole after its day: each floor's windows its own randoms leave dark all lit or none, and about
	// as many floors so as the hour says; none in the day.
	int32 Floors = 0;
	int32 Whole = 0;
	int32 Split = 0;
	for (int32 Building = 0; Building < 300; ++Building)
	{
		const float Random = Unit(Stream);
		for (int32 Floor = 0; Floor < 12; ++Floor)
		{
			int32 Dark = 0;
			int32 Lit = 0;
			for (int32 Window = 0; Window < 10; ++Window)
			{
				const FVector3f Light(Windows::Office, Random, 0.5f + 0.5f * Unit(Stream));
				const float Rise = static_cast<float>(Floor * StoreyHeight + 120.0);
				Lit += WindowLit(Light, Rise, 20.0) ? 1 : 0;
				Dark += WindowLit(Light, Rise, 20.0) ? 0 : 1;
				TestFalse(TEXT("none at 10 the floor's own"), Light.Z >= WindowShare(Windows::Office, 10.0) && WindowLit(Light, Rise, 10.0));
			}
			++Floors;
			Whole += Lit == 10 ? 1 : 0;
			Split += Lit > 0 && Dark > 0 ? 1 : 0;
		}
	}
	TestEqual(TEXT("a floor lit whole or not at all"), Split, 0);
	TestEqual(FString::Printf(TEXT("floors lit whole (%d of %d)"), Whole, Floors), static_cast<float>(Whole) / Floors, OvertimeShare(20.0), 0.04f);
	TestEqual(TEXT("none lit so in the day"), OvertimeShare(10.0), 0.0f);

	// No window: never lit, white; a home warmer than an office.
	TestFalse(TEXT("no window is lit"), WindowLit(FVector3f(0.0f, 0.5f, 0.0f), 0.0f, 21.0));
	TestTrue(TEXT("nor coloured"), WindowColour(FVector3f::ZeroVector) == FLinearColor::White);
	const FLinearColor Home = WindowColour(FVector3f(Windows::Home, 0.5f, 0.5f));
	const FLinearColor Office = WindowColour(FVector3f(Windows::Office, 0.5f, 0.5f));
	TestTrue(TEXT("a home warmer than an office"), Home.R / Home.B > Office.R / Office.B);
	return true;
}

#if WITH_EDITORONLY_DATA

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightMastersTest, "DreamCity.Night.TheMastersLightWindowsAsTheLibraryWorksThemOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightMastersTest::RunTest(const FString& Parameters)
{
	// The masters' night light begins with the window's code, as DreamCity::Night writes it now: made again when it changes.
	const FString LitCode = DreamCity::Night::WindowLitCode();
	const FString ColourCode = DreamCity::Night::WindowColourCode();
	for (const TCHAR* Path : { TEXT("/DreamCity/Materials/M_Surface.M_Surface"), TEXT("/DreamCity/Materials/M_RoofTiles.M_RoofTiles"),
		TEXT("/DreamCity/Materials/M_DreamCityWords.M_DreamCityWords") })
	{
		const UMaterial* Master = LoadObject<UMaterial>(nullptr, Path, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (TestNotNull(Path, Master))
		{
			TestTrue(FString::Printf(TEXT("%s lights a window as the library does"), Path), CodeOf(Master->GetExpressions(), TEXT("Lit at night")).StartsWith(LitCode));
			TestTrue(FString::Printf(TEXT("%s colours it so"), Path), CodeOf(Master->GetExpressions(), TEXT("Night colour")).StartsWith(ColourCode));
			TestTrue(FString::Printf(TEXT("%s lights it as brightly as the city has what it is"), Path), CodeOf(Master->GetExpressions(), TEXT("Night glow")) == DreamCity::Night::GlowCode());
		}
	}

	// And the function a pack's own window material lights its glass with: Lit and Colour.
	const UMaterialFunction* Function = LoadObject<UMaterialFunction>(nullptr, TEXT("/DreamCity/Materials/MF_DreamCityWindow.MF_DreamCityWindow"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (TestNotNull(TEXT("the window function"), Function))
	{
		TArray<FName> Outputs;
		for (const UMaterialExpression* Expression : Function->GetExpressions())
		{
			if (const UMaterialExpressionFunctionOutput* Output = Cast<UMaterialExpressionFunctionOutput>(Expression))
			{
				Outputs.Add(Output->OutputName);
			}
		}
		TestTrue(TEXT("its outputs"), Outputs == TArray<FName>({ TEXT("Lit"), TEXT("Colour") }));
		TestTrue(TEXT("lit as the masters"), CodeOf(Function->GetExpressions(), TEXT("Window lit")).StartsWith(LitCode));
		TestTrue(TEXT("coloured as they are"), CodeOf(Function->GetExpressions(), TEXT("Window colour")).StartsWith(ColourCode));
		TestTrue(TEXT("as brightly as the city has its windows"), CodeOf(Function->GetExpressions(), TEXT("Night glow")) == DreamCity::Night::GlowCode());
	}
	return true;
}

#endif

#endif
