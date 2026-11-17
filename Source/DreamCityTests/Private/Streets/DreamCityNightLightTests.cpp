// Copyright DreamMoon. All Rights Reserved.

// How brightly a city gives light at night (FDreamCityNightLight): as its .dct says, given the materials by its night
// component, and the lights it stands shared between the street lamps and the shops' fronts.

#include "Components/PointLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightSettingTest, "DreamCity.Night.Light.ACityLightsItsShopsWindowsAndLampsAsItSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightSettingTest::RunTest(const FString& Parameters)
{
	const auto Errors = [](const FDreamCityDctResult& Result, const TCHAR* Code)
	{
		return Result.Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Code == Code;
		}).Num();
	};
	const auto Clean = [](const FDreamCityDctResult& Result)
	{
		return !Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error; });
	};

	// What it says, and what it does not as it was.
	const FDreamCityDctResult Said = DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Shops = 2, Windows = 0.5, Lamps = 0.25, ShopLights = 4);\n}"));
	TestTrue(TEXT("it compiles"), Clean(Said));
	TestTrue(TEXT("as it says"), Said.City.NightLight == FDreamCityNightLight{ 2.0f, 0.5f, 0.25f, 4 });
	const FDreamCityDctResult Some = DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Lamps = 0.5);\n}"));
	FDreamCityNightLight Lamps;
	Lamps.Lamps = 0.5f;
	TestTrue(TEXT("the rest as it was"), Clean(Some) && Some.City.NightLight == Lamps);
	TestTrue(TEXT("and all of it unless it says"), DreamCity::Dct::Compile(TEXT("city A {\n}")).City.NightLight == FDreamCityNightLight());

	// What it cannot say.
	TestEqual(TEXT("no less than none"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Shops = -1);\n}")), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("a whole number of shops' lights"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(ShopLights = 2.5);\n}")), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("up to 256"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(ShopLights = 300);\n}")), DreamCity::DctCodes::WrongArgument), 1);
	TestEqual(TEXT("nothing else"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = night(Glare = 1);\n}")), DreamCity::DctCodes::UnknownArgument), 1);
	TestEqual(TEXT("night(...) and nothing else"), Errors(DreamCity::Dct::Compile(TEXT("city A {\n  Night = 0.5;\n}")), DreamCity::DctCodes::WrongArgument), 1);

	// What each piece lit at night is lit by.
	using namespace DreamCity::Night;
	const FDreamCityNightLight Light{ 2.0f, 0.5f, 0.25f, 4 };
	TestEqual(TEXT("a lamp by the lamps"), GlowOf(Light, LampGroup, FVector3f::ZeroVector), 0.25f);
	TestEqual(TEXT("a sign by the shops"), GlowOf(Light, ShopGroup, FVector3f::ZeroVector), 2.0f);
	TestEqual(TEXT("a shop's front by the shops"), GlowOf(Light, WindowGroup, FVector3f(DreamCity::Windows::Shop, 0.5f, 0.5f)), 2.0f);
	TestEqual(TEXT("a home's window by the windows"), GlowOf(Light, WindowGroup, FVector3f(DreamCity::Windows::Home, 0.5f, 0.5f)), 0.5f);
	TestEqual(TEXT("and glass of no window's"), GlowOf(Light, WindowGroup, FVector3f::ZeroVector), 0.5f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightBudgetTest, "DreamCity.Night.Light.TheNearestShopLightsShareTheBudget",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightBudgetTest::RunTest(const FString& Parameters)
{
	// Six street lights 10 m apart along a street, and four lights over shops' fronts beside them, half a span on.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	for (int32 Index = 0; Index < 6; ++Index)
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(1000.0 * Index, 0.0, 800.0);
	}
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(500.0 + 1000.0 * Index, 600.0, 360.0);
		Point.Lot = FDreamCityId(EDreamCityIdKind::Lot, 100 + Index);
	}
	Data->NightLight = FDreamCityNightLight{ 2.0f, 1.0f, 0.5f, 2 };
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city"), City) || !TestNotNull(TEXT("its night"), City->Night.Get()))
	{
		return false;
	}
	City->City = Data;
	UDreamCityNightComponent& Night = *City->Night;
	Night.bFollowSun = false;
	Night.bFollowClock = false;
	Night.bSetMaterials = false;
	Night.Hour = 22.0f;
	Night.MaxLights = 5;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TestEqual(TEXT("the street's and the shops' lights read apart"), Night.StreetLights().Num() * 10 + Night.ShopLights().Num(), 64);
	TestEqual(TEXT("as many as it may"), Night.LightsShown(), 5);
	TestEqual(TEXT("of them the shops' as many as the city says"), Night.ShopLightsShown(), 2);

	TArray<UPointLightComponent*> Lights;
	City->GetComponents(Lights);
	TArray<double> Street;
	TArray<double> Shops;
	for (const UPointLightComponent* Light : Lights)
	{
		if (!Light->IsVisible())
		{
			continue;
		}
		const bool bShop = FMath::IsNearlyEqual(Light->GetComponentLocation().Y, 600.0, 1.0);
		(bShop ? Shops : Street).Add(Light->GetComponentLocation().X);
		TestEqual(TEXT("each as bright as the city has it"), Light->Intensity, bShop ? Night.ShopIntensity * 2.0f : Night.Intensity * 0.5f, 0.01f);
		TestEqual(TEXT("and reaching as far as its kind"), Light->AttenuationRadius, bShop ? Night.ShopRadius : Night.Radius);
	}
	Street.Sort();
	Shops.Sort();
	TestTrue(TEXT("the nearest shops'"), Shops == TArray<double>({ 500.0, 1500.0 }));
	TestTrue(TEXT("and the nearest street lights the rest"), Street == TArray<double>({ 0.0, 1000.0, 2000.0 }));

	// None of the shops' where the city says none: the street's all of them.
	Data->NightLight.ShopLights = 0;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TestEqual(TEXT("no shops' where it says none"), Night.ShopLightsShown(), 0);
	TestEqual(TEXT("the street's all of them"), Night.LightsShown(), 5);
	return true;
}

#endif
