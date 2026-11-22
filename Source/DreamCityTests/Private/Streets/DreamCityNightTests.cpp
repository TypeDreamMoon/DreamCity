// Copyright DreamMoon. All Rights Reserved.

// A city by night: how dark it is from how high the sun stands; the street lights nearest the view, those before it first,
// how far across the ground however high the view, those that shed light, each straight down in its cone, how much light
// such a cone sends out, and how many, how far and how many shadowed as the console says over the city's own;
// the library's lamps each marked where its light falls from, and those marks kept by the bake; and the library's
// materials reading the time of day from one collection, its lamps, windows and neon lit at night.

#include "DreamCityActor.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SpotLightComponent.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "DreamCityData.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityNight.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNightTests
{
	FString LibraryFile(const TCHAR* Package, const TCHAR* Extension)
	{
		FString File;
		FDreamCityPackages::Default().Resolve(Package, Extension, File);
		return File;
	}

	/** Mesh bounds from the assets. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	float NightGroupOf(const TCHAR* Path)
	{
		const FString Object = FString(Path) + TEXT(".") + FPackageName::GetShortName(Path);
		const UMaterialInstance* Material = LoadObject<UMaterialInstance>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
		float Group = -1.0f;
		if (Material && !Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightGroup")), Group))
		{
			Group = DreamCity::Night::WindowGroup;
		}
		return Group;
	}

	float NightGlowOf(const TCHAR* Path)
	{
		const FString Object = FString(Path) + TEXT(".") + FPackageName::GetShortName(Path);
		const UMaterialInstance* Material = LoadObject<UMaterialInstance>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
		float Glow = -1.0f;
		if (Material && !Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightGlow")), Glow))
		{
			Glow = 0.0f;
		}
		return Glow;
	}
}

namespace DreamCityNightTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightSunTest, "DreamCity.Night.ItIsDarkAsTheSunSinksAndTheNearestLightsShine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightSunTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Night;
	TestEqual(TEXT("day with the sun high"), FromSunElevation(40.0), 0.0);
	TestEqual(TEXT("and still at 4 degrees"), FromSunElevation(4.0), 0.0);
	TestEqual(TEXT("night 6 degrees under the horizon"), FromSunElevation(-6.0), 1.0);
	TestEqual(TEXT("and with the sun gone"), FromSunElevation(-60.0), 1.0);
	TestEqual(TEXT("halfway at dusk"), FromSunElevation(-1.0), 0.5, 1e-9);
	TestTrue(TEXT("darker as it sinks"), FromSunElevation(-3.0) > FromSunElevation(0.0) && FromSunElevation(0.0) > FromSunElevation(2.0));

	const TArray<FVector> Lamps = { FVector(0, 0, 0), FVector(3000, 0, 0), FVector(1000, 0, 0), FVector(20000, 0, 0), FVector(-2000, 0, 0) };
	TestTrue(TEXT("the nearest first, no farther than it reaches"), Nearest(Lamps, FVector(0, 0, 0), 10, 10000.0) == TArray<int32>({ 0, 2, 4, 1 }));
	TestTrue(TEXT("as many as asked"), Nearest(Lamps, FVector(2900, 0, 0), 2, 10000.0) == TArray<int32>({ 1, 2 }));
	TestEqual(TEXT("none asked, none"), Nearest(Lamps, FVector(0, 0, 0), 0, 10000.0).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLampsTest, "DreamCity.Night.TheLibrarysLampsAreMarkedWhereTheirLightFalls",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLampsTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(LibraryFile(TEXT("@dreamcity/cities/Island"), TEXT(".dct")), Sources);
	if (!TestFalse(TEXT("the island compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);

	// On each street piece, a light for every lamp, under its lens: 1.29 m out from its post, 8.3 m up.
	int32 Lamps = 0;
	int32 Lights = 0;
	int32 Astray = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		TArray<FVector> Posts;
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			if (Instance.Slot == TEXT("Lamp"))
			{
				Posts.Add(Instance.Transform.GetLocation());
			}
		}
		Lamps += Posts.Num();
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			if (!Point.Tags.Contains(DreamCity::PointTags::Light))
			{
				continue;
			}
			++Lights;
			const FVector At = Point.Transform.GetLocation();
			const bool bUnder = Posts.ContainsByPredicate([&At](const FVector& Post)
			{
				return FMath::IsNearlyEqual(FVector::Dist2D(Post, At), 129.0, 5.0) && FMath::IsNearlyEqual(At.Z - Post.Z, 830.0, 5.0);
			});
			Astray += bUnder ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("lamps (%d)"), Lamps), Lamps > 20);
	TestEqual(TEXT("a light for each"), Lights, Lamps);
	TestEqual(TEXT("each under a lamp's lens"), Astray, 0);

	// Kept by the bake, where the night component reads them: on no lot, as the lights over the shops' fronts are.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	int32 Kept = 0;
	for (const FDreamCityPoint& Point : Data->Points)
	{
		Kept += Point.HasTag(DreamCity::PointTags::Light) && !Point.Lot.IsValid() ? 1 : 0;
	}
	TestEqual(TEXT("every light kept"), Kept, Lights);

	// And the lights the island's buildings mark over their shops' fronts, on their lots.
	int32 Shops = 0;
	for (const FDreamCityPoint& Point : Data->Points)
	{
		Shops += Point.HasTag(DreamCity::PointTags::Light) && Point.Lot.IsValid() ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("the shops' fronts have lights over them (%d)"), Shops), Shops > 20);

	// A lot grown again from the asset, as a city grown at run time grows it, marks the lights the bake kept for it.
	TMap<FDreamCityId, TArray<FVector>> LotLights;
	for (const FDreamCityPoint& Point : Data->Points)
	{
		if (Point.HasTag(DreamCity::PointTags::Light) && Point.Lot.IsValid())
		{
			LotLights.FindOrAdd(Point.Lot).Add(Point.Location);
		}
	}
	int32 Grown = 0;
	int32 Unlike = 0;
	for (const FDreamCityLot& Lot : Data->Lots)
	{
		const TArray<FVector>* Baked = LotLights.Find(Lot.Id);
		const FDreamCityGrammarIR* Grammar = Baked ? Data->Expansion.FindGrammar(Lot.Grammar) : nullptr;
		const FDreamCityKit* Kit = Grammar ? Data->Expansion.FindKit(Grammar->Kit) : nullptr;
		if (!Kit)
		{
			continue;
		}
		TArray<FVector> Again;
		for (const FDreamCityGrammarPoint& Point : DreamCity::Grammar::Expand(Lot, *Grammar, *Kit).Points)
		{
			if (Point.Tags.Contains(DreamCity::PointTags::Light))
			{
				Again.Add(Point.Transform.GetLocation());
			}
		}
		++Grown;
		Unlike += Again.Num() == Baked->Num() && !Again.ContainsByPredicate([Baked](const FVector& At)
		{
			return !Baked->ContainsByPredicate([&At](const FVector& Was) { return FVector::Dist(At, Was) < 0.01; });
		}) ? 0 : 1;
	}
	TestEqual(TEXT("every lot with lights grown again"), Grown, LotLights.Num());
	TestEqual(TEXT("with the lights the bake kept"), Unlike, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightMaterialsTest, "DreamCity.Night.TheLibrarysMaterialsGiveLightAtNight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightMaterialsTest::RunTest(const FString& Parameters)
{
	const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (TestNotNull(TEXT("the collection the materials read"), Collection))
	{
		const FCollectionScalarParameter* Night = Collection->GetScalarParameterByName(DreamCity::Night::Parameter);
		TestTrue(TEXT("its Night, day unless set"), Night && Night->DefaultValue == 0.0f);
		// How brightly a city has its shops, windows and lamps lit, as made unless it says; their identities fixed.
		const TPair<FName, FGuid> Glows[] = {
			{ DreamCity::Night::ShopGlowParameter, FGuid(0x4E697465, 0x53686F70, 0x476C6F77, 0x44726561) },
			{ DreamCity::Night::WindowGlowParameter, FGuid(0x4E697465, 0x57696E64, 0x476C6F77, 0x44726561) },
			{ DreamCity::Night::LampGlowParameter, FGuid(0x4E697465, 0x4C616D70, 0x476C6F77, 0x44726561) },
		};
		for (const TPair<FName, FGuid>& Each : Glows)
		{
			const FCollectionScalarParameter* Glow = Collection->GetScalarParameterByName(Each.Key);
			TestTrue(FString::Printf(TEXT("its %s, as made unless set"), *Each.Key.ToString()), Glow && Glow->DefaultValue == 1.0f && Glow->Id == Each.Value);
		}
	}
	// What each lights as: a street lamp's lens and a column of light the lamps, a sign's neon the shops, glass a window.
	for (const TCHAR* Lamp : { TEXT("/DreamCity/Kits/Materials/MI_Lens"), TEXT("/DreamCity/Kits/Materials/MI_LightStrip") })
	{
		TestEqual(FString::Printf(TEXT("%s lights as a lamp"), Lamp), NightGroupOf(Lamp), DreamCity::Night::LampGroup);
	}
	for (const TCHAR* Sign : { TEXT("/DreamCity/Kits/Materials/MI_NeonRed"), TEXT("/DreamCity/Kits/Materials/MI_NeonWhite"), TEXT("/DreamCity/Kits/Materials/MI_Timetable"),
		TEXT("/DreamCity/Kits/Materials/MI_NeonBrand") })
	{
		TestEqual(FString::Printf(TEXT("%s lights as a shop's sign"), Sign), NightGroupOf(Sign), DreamCity::Night::ShopGroup);
	}
	// A brand's letters lit in their corners' colour, the brand's; no other sign's.
	const auto TintOf = [](const TCHAR* Path)
	{
		const UMaterialInstance* Material = LoadObject<UMaterialInstance>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path)), nullptr, LOAD_NoWarn | LOAD_Quiet);
		float Tint = -1.0f;
		return Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightTint")), Tint) ? Tint : -1.0f;
	};
	TestTrue(TEXT("a brand's neon gives light at night"), NightGlowOf(TEXT("/DreamCity/Kits/Materials/MI_NeonBrand")) > 0.0f);
	TestEqual(TEXT("in its letters' colour"), TintOf(TEXT("/DreamCity/Kits/Materials/MI_NeonBrand")), 1.0f);
	TestEqual(TEXT("white neon in its own"), TintOf(TEXT("/DreamCity/Kits/Materials/MI_NeonWhite")), 0.0f);
	TestEqual(TEXT("glass as a window"), NightGroupOf(TEXT("/DreamCity/Kits/Materials/MI_Glass")), DreamCity::Night::WindowGroup);
	for (const TCHAR* Lit : { TEXT("/DreamCity/Kits/Materials/MI_Lens"), TEXT("/DreamCity/Kits/Materials/MI_Glass"), TEXT("/DreamCity/Kits/Materials/MI_PaleGlass"),
		TEXT("/DreamCity/Kits/Materials/MI_NeonRed"), TEXT("/DreamCity/Kits/Materials/MI_NeonAmber"), TEXT("/DreamCity/Kits/Materials/MI_NeonTeal"),
		TEXT("/DreamCity/Kits/Materials/MI_NeonPink"), TEXT("/DreamCity/Kits/Materials/MI_NeonWhite") })
	{
		TestTrue(FString::Printf(TEXT("%s gives light at night"), Lit), NightGlowOf(Lit) > 0.0f);
	}
	TestEqual(TEXT("a wall gives none"), NightGlowOf(TEXT("/DreamCity/Kits/Materials/MI_Wall")), 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightPaneTest, "DreamCity.Night.GlassWithNothingLitBehindItGivesNoLight",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightPaneTest::RunTest(const FString& Parameters)
{
	// A shelter's sides, an escalator's balustrade and a lift's glass are panes, the offices' pale glass by day and dark at
	// night, a shelter lit by its advertisements alone; a vending machine's window, lit from inside, is lit in every one.
	const auto Lit = [this](const TCHAR* Path)
	{
		TArray<FString> Slots;
		const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *(FString(Path) + TEXT(".") + FPackageName::GetShortName(Path)), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (TestNotNull(FString::Printf(TEXT("%s is made"), Path), Mesh))
		{
			for (const FStaticMaterial& Each : Mesh->GetStaticMaterials())
			{
				const UMaterialInstance* Material = Cast<UMaterialInstance>(Each.MaterialInterface);
				float Glow = 0.0f;
				if (Each.MaterialSlotName != TEXT("Lightbox") && Material && Material->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightGlow")), Glow) && Glow > 0.0f)
				{
					Slots.Add(Each.MaterialSlotName.ToString());
				}
			}
		}
		return FString::Join(Slots, TEXT(", "));
	};
	TestEqual(TEXT("a pane gives no light at night"), NightGlowOf(TEXT("/DreamCity/Kits/Materials/MI_Pane")), 0.0f);
	TestEqual(TEXT("a shelter lit at night by its advertisements alone"), Lit(TEXT("/DreamCity/Kits/Street/SM_BusShelter")), FString());
	TestEqual(TEXT("an escalator's balustrade not at all"), Lit(TEXT("/DreamCity/Kits/Street/SM_Balustrade")), FString());
	TestEqual(TEXT("a lift's glass gives none"), NightGlowOf(TEXT("/DreamCity/Materials/Streets/MI_LiftGlass")), 0.0f);
	TestEqual(TEXT("a vending machine's sign lit, and its window"), Lit(TEXT("/DreamCity/Kits/Street/SM_Vending")), FString(TEXT("Lens, Showcase")));
	const UMaterialInstance* Showcase = LoadObject<UMaterialInstance>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_Showcase.MI_Showcase"), nullptr, LOAD_NoWarn | LOAD_Quiet);
	float Share = -1.0f;
	TestTrue(TEXT("its window lit in every one"), Showcase && Showcase->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("NightShare")), Share) && Share == 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightShadowsTest, "DreamCity.Night.TheNearestStreetLightsCastShadowsAsAsked",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightShadowsTest::RunTest(const FString& Parameters)
{
	// Six street lights 10 m apart along a street; at night, the four nearest the view shine, the two nearest casting shadows.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	for (int32 Index = 0; Index < 6; ++Index)
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(1000.0 * Index, 0.0, 800.0);
	}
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
	Night.MaxLights = 4;
	Night.ShadowedLights = 2;
	// As without MegaLights, with which every street light would cast one.
	Night.bMegaLights = false;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TArray<UPointLightComponent*> Lights;
	City->GetComponents(Lights);
	TArray<double> Shadowed;
	int32 Shining = 0;
	for (const UPointLightComponent* Light : Lights)
	{
		if (Light->IsVisible())
		{
			++Shining;
			if (Light->CastShadows)
			{
				Shadowed.Add(Light->GetComponentLocation().X);
			}
		}
	}
	Shadowed.Sort();
	TestEqual(TEXT("the four nearest shine"), Shining, 4);
	TestTrue(FString::Printf(TEXT("the two nearest cast shadows (%d)"), Shadowed.Num()), Shadowed.Num() == 2 && FMath::IsNearlyEqual(Shadowed[0], 0.0, 1.0) && FMath::IsNearlyEqual(Shadowed[1], 1000.0, 1.0));

	// None, as the city has them by default.
	Night.ShadowedLights = 0;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TestFalse(TEXT("by default none"), Lights.ContainsByPredicate([](const UPointLightComponent* Light) { return Light->IsVisible() && Light->CastShadows; }));
	return true;
}
}

namespace DreamCityNightTests
{
	/** A city of six street lights 10 m apart along a street, 8 m up, at ten at night, as many lights shining as asked. */
	ADreamCityActor* StreetOfLights(FAutomationTestBase& Test, DreamCityTests::FPhysicsWorld& World, const int32 MaxLights)
	{
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		for (int32 Index = 0; Index < 6; ++Index)
		{
			FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
			Point.Tags = { DreamCity::PointTags::Light };
			Point.Location = FVector(1000.0 * Index, 0.0, 800.0);
		}
		ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
		if (!Test.TestNotNull(TEXT("a city"), City) || !Test.TestNotNull(TEXT("its night"), City->Night.Get()))
		{
			return nullptr;
		}
		City->City = Data;
		UDreamCityNightComponent& Night = *City->Night;
		Night.bFollowSun = false;
		Night.bFollowClock = false;
		Night.bSetMaterials = false;
		Night.Hour = 22.0f;
		Night.MaxLights = MaxLights;
		// Lit as without MegaLights, whatever the machine: a test that wants them says so.
		Night.bMegaLights = false;
		return City;
	}

	/** Where along the street the lights shining stand, in order. */
	TArray<double> ShiningAt(const ADreamCityActor& City)
	{
		TArray<USpotLightComponent*> Lights;
		City.GetComponents(Lights);
		TArray<double> Out;
		for (const USpotLightComponent* Light : Lights)
		{
			if (Light->IsVisible())
			{
				Out.Add(FMath::RoundToDouble(Light->GetComponentLocation().X));
			}
		}
		Out.Sort();
		return Out;
	}
}

namespace DreamCityNightTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightSpotFluxTest, "DreamCity.Night.Light.ASpotLightSendsOutWhatItsConeLetsThrough",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightSpotFluxTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Night;
	// A hard edge: the cap of the cone, 2 pi (1 - cos half angle) candelas.
	TestEqual(TEXT("a cone with a hard edge sends out its cap's worth"), SpotFlux(1000.0, 30.0, 30.0), 2.0 * UE_DOUBLE_PI * (1.0 - FMath::Cos(FMath::DegreesToRadians(30.0))) * 1000.0, 1e-6);
	TestEqual(TEXT("fading from straight down to sideways, a third of the half sphere's"), SpotFlux(1000.0, 0.0, 90.0), 2.0 * UE_DOUBLE_PI / 3.0 * 1000.0, 1e-6);
	// A soft edge, as the engine fades it: the square of how far between the cones' cosines, summed over the sphere.
	const double Inner = FMath::Cos(FMath::DegreesToRadians(20.0));
	const double Outer = FMath::Cos(FMath::DegreesToRadians(45.0));
	double Summed = 0.0;
	constexpr int32 Steps = 20000;
	const double Step = FMath::DegreesToRadians(45.0) / Steps;
	for (int32 Index = 0; Index < Steps; ++Index)
	{
		const double Angle = (Index + 0.5) * Step;
		const double Fade = FMath::Square(FMath::Clamp((FMath::Cos(Angle) - Outer) / (Inner - Outer), 0.0, 1.0));
		Summed += 2.0 * UE_DOUBLE_PI * FMath::Sin(Angle) * Fade * Step * 1000.0;
	}
	TestEqual(FString::Printf(TEXT("a soft edge, as the engine fades it (%.1f lm summed)"), Summed), SpotFlux(1000.0, 20.0, 45.0), Summed, Summed * 1e-4);
	TestTrue(TEXT("less than a light shining every way"), SpotFlux(1000.0, 20.0, 45.0) < 4.0 * UE_DOUBLE_PI * 1000.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightConeTest, "DreamCity.Night.Light.EachLightShinesStraightDownInItsCone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightConeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 4);
	if (!City)
	{
		return false;
	}
	UDreamCityNightComponent& Night = *City->Night;
	Night.InnerConeAngle = 15.0f;
	Night.OuterConeAngle = 40.0f;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TArray<USpotLightComponent*> Lights;
	City->GetComponents(Lights);
	int32 Shining = 0;
	for (const USpotLightComponent* Light : Lights)
	{
		if (Light->IsVisible())
		{
			++Shining;
			TestTrue(FString::Printf(TEXT("the light at %.0f shines straight down"), Light->GetComponentLocation().X), Light->GetForwardVector().Equals(FVector(0.0, 0.0, -1.0), 1e-4));
			TestEqual(TEXT("full within the inner cone the night has"), Light->InnerConeAngle, 15.0f);
			TestEqual(TEXT("none past the outer"), Light->OuterConeAngle, 40.0f);
		}
	}
	TestEqual(TEXT("as many as asked shine, each a spot light"), Shining, 4);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLampLightTest, "DreamCity.Night.Light.EachLampShinesAsItsPointSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLampLightTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 4);
	if (!City)
	{
		return false;
	}
	// The second lamp down in a cone of its own, as far and as bright as it says; the third all round, from a source 25 cm round.
	TArray<FDreamCityPoint>& Points = const_cast<UDreamCityData*>(City->City.Get())->Points;
	FDreamCityLampLight& Cone = Points[1].Light;
	Cone.bSaid = true;
	Cone.InnerCone = 30.0f;
	Cone.OuterCone = 70.0f;
	Cone.Reach = 1200.0f;
	Cone.Bright = 0.5f;
	FDreamCityLampLight& Round = Points[2].Light;
	Round.bSaid = true;
	Round.Shine = EDreamCityShine::Round;
	Round.Reach = 1400.0f;
	Round.Bright = 0.4f;
	Round.Source = 25.0f;
	UDreamCityNightComponent& Night = *City->Night;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	const float Full = Night.Intensity * Night.Night;

	// One that said nothing, as the night's street lights shine.
	const USpotLightComponent* First = Night.LightAtStreetLight(0);
	if (!TestNotNull(TEXT("the first lamp lit by a spot"), First))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("in the night's cone, as far and as bright as its street lights (%.0f-%.0f, %.0f cm, %.0f cd)"), First->InnerConeAngle, First->OuterConeAngle,
		First->AttenuationRadius, First->Intensity), First->InnerConeAngle == Night.InnerConeAngle && First->OuterConeAngle == Night.OuterConeAngle
		&& First->AttenuationRadius == Night.Radius && FMath::IsNearlyEqual(First->Intensity, Full) && First->SourceRadius == 0.0f);
	// One in a cone of its own.
	const USpotLightComponent* Second = Night.LightAtStreetLight(1);
	if (!TestNotNull(TEXT("the second lamp lit by a spot"), Second))
	{
		return false;
	}
	TestTrue(FString::Printf(TEXT("in its own cone, as far and as bright as it said (%.0f-%.0f, %.0f cm, %.0f cd)"), Second->InnerConeAngle, Second->OuterConeAngle,
		Second->AttenuationRadius, Second->Intensity), Second->InnerConeAngle == 30.0f && Second->OuterConeAngle == 70.0f && Second->AttenuationRadius == 1200.0f
		&& FMath::IsNearlyEqual(Second->Intensity, 0.5f * Full));
	// One all round: a light that is no spot.
	const UPointLightComponent* Third = Night.LampLightAtStreetLight(2);
	if (!TestNotNull(TEXT("the third lamp lit"), Third))
	{
		return false;
	}
	TestFalse(TEXT("by a light all round, no spot"), Third->IsA<USpotLightComponent>());
	TestNull(TEXT("so no spot is said to stand there"), Night.LightAtStreetLight(2));
	TestTrue(FString::Printf(TEXT("as far and as bright as it said, from its source (%.0f cm, %.0f cd, %.0f cm)"), Third->AttenuationRadius, Third->Intensity, Third->SourceRadius),
		Third->AttenuationRadius == 1400.0f && FMath::IsNearlyEqual(Third->Intensity, 0.4f * Full) && Third->SourceRadius == 25.0f);

	// The view down the street, three lamps lit: those let go of give their lights to those coming in, each of its kind -- the
	// lamps that shine down spots, though a light all round is free.
	Night.MaxLights = 3;
	Night.Refresh(FVector(9000.0, 0.0, 200.0));
	TestNull(TEXT("the third lamp no longer lit"), Night.LampLightAtStreetLight(2));
	TestFalse(TEXT("its light let go of"), Third->IsVisible());
	for (const int32 Lamp : { 3, 4, 5 })
	{
		const UPointLightComponent* Light = Night.LampLightAtStreetLight(Lamp);
		TestTrue(FString::Printf(TEXT("lamp %d lit by a spot"), Lamp), Light && Light->IsA<USpotLightComponent>() && Light->IsVisible());
	}
	TArray<UPointLightComponent*> Made;
	City->GetComponents(Made);
	int32 Rounds = 0;
	for (const UPointLightComponent* Light : Made)
	{
		Rounds += Light->IsA<USpotLightComponent>() ? 0 : 1;
	}
	TestEqual(TEXT("one light all round made, for the one lamp shining so"), Rounds, 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightFacingTest, "DreamCity.Night.Light.TheLightsBeforeTheViewAreLitFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightFacingTest::RunTest(const FString& Parameters)
{
	using DreamCity::Night::Nearest;
	// Looking along X from 0: the lamp 5 m behind still before the view, 10 m given; the one 20 m behind after all before it,
	// though nearer than some.
	const TArray<FVector> Lamps = { FVector(0, 0, 0), FVector(3000, 0, 0), FVector(1000, 0, 0), FVector(20000, 0, 0), FVector(-2000, 0, 0), FVector(-500, 0, 0) };
	TestTrue(TEXT("every way alike, the nearest first"), Nearest(Lamps, FVector::ZeroVector, 10, 10000.0) == TArray<int32>({ 0, 5, 2, 4, 1 }));
	TestTrue(TEXT("looking along X, those before it first"), Nearest(Lamps, FVector::ZeroVector, 10, 10000.0, FVector(1, 0, 0), 1000.0) == TArray<int32>({ 0, 5, 2, 1, 4 }));
	TestTrue(TEXT("the one behind left out when there are too few"), Nearest(Lamps, FVector::ZeroVector, 4, 10000.0, FVector(1, 0, 0), 1000.0) == TArray<int32>({ 0, 5, 2, 1 }));
	TestTrue(TEXT("however long the facing"), Nearest(Lamps, FVector::ZeroVector, 4, 10000.0, FVector(50, 0, 0), 1000.0) == TArray<int32>({ 0, 5, 2, 1 }));

	// The night's: four lights for six lamps, the view between the third and the fourth. Looking back down the street, the four
	// before it; looking every way alike, the four nearest.
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 4);
	if (!City)
	{
		return false;
	}
	City->Night->Refresh(FVector(2500.0, 0.0, 200.0), FVector(-1.0, 0.0, 0.0));
	TestTrue(TEXT("looking back down the street, the lights before the view"), ShiningAt(*City) == TArray<double>({ 0.0, 1000.0, 2000.0, 3000.0 }));
	City->Night->Refresh(FVector(2500.0, 0.0, 200.0));
	TestTrue(TEXT("looking every way alike, the nearest"), ShiningAt(*City) == TArray<double>({ 1000.0, 2000.0, 3000.0, 4000.0 }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightsConsoleTest, "DreamCity.Night.Light.TheConsoleSaysHowManyShineHowFarAndHowManyCastShadows",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightsConsoleTest::RunTest(const FString& Parameters)
{
	// The street of six lamps, four lights asked, the view 5 m before the first: the console's MaxLights, Reach and Shadowed
	// stand over the night's own while 0 or more -- every lamp lit, then those within 26 m, the two nearest casting shadows --
	// and at -1 the night's own again; the report says what stands, and by what.
	IConsoleVariable* const MaxLights = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.MaxLights"));
	IConsoleVariable* const Reach = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.Reach"));
	IConsoleVariable* const Shadowed = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.Shadowed"));
	IConsoleVariable* const MegaLights = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.MegaLights"));
	if (!TestTrue(TEXT("the console's MaxLights, Reach, Shadowed and MegaLights"), MaxLights && Reach && Shadowed && MegaLights))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		MaxLights->Set(-1, ECVF_SetByCode);
		Reach->Set(-1.0f, ECVF_SetByCode);
		Shadowed->Set(-1, ECVF_SetByCode);
		MegaLights->Set(-1, ECVF_SetByCode);
	};
	// Without MegaLights, whatever the machine.
	MegaLights->Set(0, ECVF_SetByCode);
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 4);
	if (!City)
	{
		return false;
	}
	UDreamCityNightComponent& Night = *City->Night;
	const FVector View(-500.0, 0.0, 200.0);
	Night.Refresh(View);
	TestEqual(TEXT("the night's own: four"), Night.LightsShown(), 4);

	MaxLights->Set(6, ECVF_SetByCode);
	Night.Refresh(View);
	TestTrue(TEXT("the console's six: every lamp"), ShiningAt(*City) == TArray<double>({ 0.0, 1000.0, 2000.0, 3000.0, 4000.0, 5000.0 }));
	Reach->Set(2600.0f, ECVF_SetByCode);
	Night.Refresh(View);
	TestTrue(TEXT("within the console's 26 m: the three nearest"), ShiningAt(*City) == TArray<double>({ 0.0, 1000.0, 2000.0 }));
	Shadowed->Set(2, ECVF_SetByCode);
	Night.Refresh(View);
	TestEqual(TEXT("the console's two casting shadows"), Night.ShadowedLightsShown(), 2);
	const FString Said = DreamCity::Night::Report(World.Get());
	AddInfo(Said);
	TestTrue(TEXT("the report says what stands, and by what"), Said.Contains(
		TEXT("6 street lights, 0 shops' fronts; 3 lights standing, 0 of them over the shops' fronts, 2 casting shadows; ")
		TEXT("left dark within Reach, 0 street lights and 0 shops' fronts; MegaLights off, MaxLights 6, Reach 26 m across the ground, ShadowedLights 2")));

	MaxLights->Set(-1, ECVF_SetByCode);
	Reach->Set(-1.0f, ECVF_SetByCode);
	Shadowed->Set(-1, ECVF_SetByCode);
	Night.Refresh(View);
	TestEqual(TEXT("at -1, the night's own again: four"), Night.LightsShown(), 4);
	TestEqual(TEXT("none casting shadows"), Night.ShadowedLightsShown(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightReachAcrossTest, "DreamCity.Night.Light.AViewHighOverTheStreetReachesItsLampsAsOneOnItDoes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightReachAcrossTest::RunTest(const FString& Parameters)
{
	using DreamCity::Night::Nearest;
	// Lamps 8 m up along a street, the view 140 m over its first: those within 30 m of it across the ground, however high it
	// is -- 132 m off as the crow flies, none would be; and how many are within it, those left out by the count with them.
	const TArray<FVector> Lamps = { FVector(0, 0, 800), FVector(1000, 0, 800), FVector(2000, 0, 800), FVector(5000, 0, 800) };
	const FVector High(0.0, 0.0, 14000.0);
	int32 Within = 0;
	TestTrue(TEXT("from 140 m up, those within 30 m across the ground"), Nearest(Lamps, High, 10, 3000.0, FVector::ZeroVector, 0.0, &Within) == TArray<int32>({ 0, 1, 2 }));
	TestEqual(TEXT("three within it"), Within, 3);
	TestTrue(TEXT("of them as many as asked, the nearest"), Nearest(Lamps, High, 2, 3000.0, FVector::ZeroVector, 0.0, &Within) == TArray<int32>({ 0, 1 }));
	TestEqual(TEXT("still three within it"), Within, 3);

	// The night's: the street of six lamps, four lights asked, 26 m. From 140 m over the middle of it every lamp is within
	// reach, the four nearest stand and the two at its ends are left dark: the report says so.
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 4);
	if (!City)
	{
		return false;
	}
	UDreamCityNightComponent& Night = *City->Night;
	Night.Reach = 2600.0f;
	Night.Refresh(FVector(2500.0, 0.0, 14000.0));
	TestTrue(TEXT("from 140 m up, the four nearest across the ground"), ShiningAt(*City) == TArray<double>({ 1000.0, 2000.0, 3000.0, 4000.0 }));
	TestEqual(TEXT("every lamp within reach"), Night.StreetLightsWithin(), 6);
	const FString Said = DreamCity::Night::Report(World.Get());
	AddInfo(Said);
	TestTrue(TEXT("the report says how many within reach are left dark"), Said.Contains(
		TEXT("6 street lights, 0 shops' fronts; 4 lights standing, 0 of them over the shops' fronts, 0 casting shadows; ")
		TEXT("left dark within Reach, 2 street lights and 0 shops' fronts; MegaLights off, MaxLights 4, Reach 26 m across the ground, ShadowedLights 0")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLightsKeptTest, "DreamCity.Night.Light.EachLampKeepsItsLightWhileItIsLit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLightsKeptTest::RunTest(const FString& Parameters)
{
	// The street of six lamps, three lights: from 5 m before the first, the first three lit; the view 16 m along, the second,
	// third and fourth -- the second and the third by the very lights they had, where they had them, the first's let go of and
	// taken by the fourth. None ever moves from one lamp to another while both are lit.
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 3);
	if (!City)
	{
		return false;
	}
	UDreamCityNightComponent& Night = *City->Night;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	const USpotLightComponent* First = Night.LightAtStreetLight(0);
	const USpotLightComponent* Second = Night.LightAtStreetLight(1);
	const USpotLightComponent* Third = Night.LightAtStreetLight(2);
	if (!TestTrue(TEXT("the first three lamps lit, each by a light of its own"), First && Second && Third && First != Second && Second != Third && First != Third))
	{
		return false;
	}
	Night.Refresh(FVector(1600.0, 0.0, 200.0));
	TestTrue(TEXT("the second and third kept their lights"), Night.LightAtStreetLight(1) == Second && Night.LightAtStreetLight(2) == Third);
	TestTrue(TEXT("standing where they stood"), FMath::IsNearlyEqual(Second->GetComponentLocation().X, 1000.0, 1.0) && FMath::IsNearlyEqual(Third->GetComponentLocation().X, 2000.0, 1.0));
	TestNull(TEXT("the first's let go of"), Night.LightAtStreetLight(0));
	TestTrue(TEXT("and taken by the fourth"), Night.LightAtStreetLight(3) == First && FMath::IsNearlyEqual(First->GetComponentLocation().X, 3000.0, 1.0));
	TestTrue(TEXT("three lit, no more"), ShiningAt(*City) == TArray<double>({ 1000.0, 2000.0, 3000.0 }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightMegaLightsTest, "DreamCity.Night.Light.WithMegaLightsEveryStreetLightCastsAShadow",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightMegaLightsTest::RunTest(const FString& Parameters)
{
	// The street of six lamps and a shop's front, two lights asked without MegaLights, none shadowed. With them, where the
	// renderer can: every lamp lit, as many as MegaLightsMaxLights, every street lamp's light casting a shadow and the shop's
	// none, the world's MegaLights turned on by an unbound post-process below every other. Where it cannot, or the city or the
	// console asks for none: as without them.
	IConsoleVariable* const Supported = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.MegaLightsSupported"));
	IConsoleVariable* const MegaLights = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.MegaLights"));
	if (!TestTrue(TEXT("the console's MegaLights and MegaLightsSupported"), Supported && MegaLights))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Supported->Set(-1, ECVF_SetByCode);
		MegaLights->Set(-1, ECVF_SetByCode);
	};
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 2);
	if (!City)
	{
		return false;
	}
	FDreamCityPoint& Shop = const_cast<UDreamCityData*>(City->City.Get())->Points.AddDefaulted_GetRef();
	Shop.Tags = { DreamCity::PointTags::Light };
	Shop.Location = FVector(500.0, 600.0, 360.0);
	Shop.Lot = FDreamCityId(EDreamCityIdKind::Lot, 100);
	const_cast<UDreamCityData*>(City->City.Get())->NightLight.ShopLights = 1;
	UDreamCityNightComponent& Night = *City->Night;
	Night.bMegaLights = true;
	Night.MegaLightsMaxLights = 10;
	const FVector View(-500.0, 0.0, 200.0);
	const auto Volume = [City]() -> const UPostProcessComponent*
	{
		TArray<UPostProcessComponent*> Volumes;
		City->GetComponents(Volumes);
		return Volumes.IsEmpty() ? nullptr : Volumes[0];
	};
	const auto StreetShadows = [&Night]()
	{
		int32 Count = 0;
		for (int32 Lamp = 0; Lamp < Night.StreetLights().Num(); ++Lamp)
		{
			const USpotLightComponent* Light = Night.LightAtStreetLight(Lamp);
			Count += Light && Light->CastShadows ? 1 : 0;
		}
		return Count;
	};

	Supported->Set(1, ECVF_SetByCode);
	Night.Refresh(View);
	TestTrue(TEXT("lit with MegaLights"), Night.MegaLightsLit() == EDreamCityMegaLights::On);
	TestEqual(TEXT("every lamp and the shop's front lit"), Night.LightsShown(), 7);
	TestEqual(TEXT("every street lamp casting a shadow"), StreetShadows(), 6);
	TestTrue(TEXT("the shop's none"), Night.LightAtShopLight(0) && !Night.LightAtShopLight(0)->CastShadows);
	const UPostProcessComponent* Turned = Volume();
	TestTrue(TEXT("the world's MegaLights turned on, unbound, below every other"), Turned && Turned->bUnbound && Turned->Settings.bOverride_bMegaLights
		&& Turned->Settings.bMegaLights && Turned->Priority < -1.0e30f);

	Night.bMegaLights = false;
	Night.Refresh(View);
	TestTrue(TEXT("asked for none: off"), Night.MegaLightsLit() == EDreamCityMegaLights::Off);
	TestEqual(TEXT("two lit"), Night.LightsShown(), 2);
	TestEqual(TEXT("none shadowed"), Night.ShadowedLightsShown(), 0);
	TestNull(TEXT("and the world's MegaLights left to the project"), Volume());

	Night.bMegaLights = true;
	Supported->Set(0, ECVF_SetByCode);
	Night.Refresh(View);
	TestTrue(TEXT("asked for where the renderer cannot: lit without"), Night.MegaLightsLit() == EDreamCityMegaLights::Unsupported && Night.LightsShown() == 2
		&& Night.ShadowedLightsShown() == 0 && !Volume());

	Supported->Set(1, ECVF_SetByCode);
	MegaLights->Set(0, ECVF_SetByCode);
	Night.Refresh(View);
	TestTrue(TEXT("the console's none over the city's"), Night.MegaLightsLit() == EDreamCityMegaLights::Off && Night.LightsShown() == 2);
	const FString Said = DreamCity::Night::Report(World.Get());
	AddInfo(Said);
	TestTrue(TEXT("the report says so"), Said.Contains(TEXT("MegaLights off, MaxLights 2")));
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNightLevelVolumeTest, "DreamCity.Night.Light.TheLevelsOwnVolumeTurningMegaLightsOffHasItsWay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNightLevelVolumeTest::RunTest(const FString& Parameters)
{
	// The street of six lamps, two lights asked without MegaLights, none shadowed, and MegaLights asked for where the renderer
	// can. A volume of the level's own that turns MegaLights off where the view is has its way: the street lit as without them,
	// no post-process of the city's, the report naming it. One the renderer heeds after it that turns them on, or it turning
	// nothing, weighing nothing or switched off, and they are on again.
	IConsoleVariable* const Supported = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.NightLight.MegaLightsSupported"));
	if (!TestNotNull(TEXT("the console's MegaLightsSupported"), Supported))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		Supported->Set(-1, ECVF_SetByCode);
	};
	Supported->Set(1, ECVF_SetByCode);
	DreamCityTests::FPhysicsWorld World;
	ADreamCityActor* City = StreetOfLights(*this, World, 2);
	if (!City)
	{
		return false;
	}
	UDreamCityNightComponent& Night = *City->Night;
	Night.bMegaLights = true;
	Night.MegaLightsMaxLights = 10;
	const FVector View(-500.0, 0.0, 200.0);
	const auto Ours = [City]() -> const UPostProcessComponent*
	{
		TArray<UPostProcessComponent*> Volumes;
		City->GetComponents(Volumes);
		return Volumes.IsEmpty() ? nullptr : Volumes[0];
	};
	// The level's volumes, each unbound and its priority as given, on an actor of the level's.
	AActor* Level = World.Get().SpawnActor<AActor>();
	const auto VolumeSaying = [Level](const bool bOn, const float Priority, const TCHAR* Name)
	{
		UPostProcessComponent* Volume = NewObject<UPostProcessComponent>(Level, Name);
		Volume->bUnbound = true;
		Volume->Priority = Priority;
		Volume->Settings.bOverride_bMegaLights = true;
		Volume->Settings.bMegaLights = bOn;
		Volume->RegisterComponent();
		return Volume;
	};
	// A volume's settings changed, taken in as the world takes a volume in: in order of its priority.
	const auto Again = [](UPostProcessComponent* Volume)
	{
		Volume->UnregisterComponent();
		Volume->RegisterComponent();
	};
	const auto IsOn = [&Night]()
	{
		return Night.MegaLightsLit() == EDreamCityMegaLights::On && Night.LightsShown() == 6;
	};

	Night.Refresh(View);
	TestTrue(TEXT("with no volume of the level's: lit with MegaLights"), IsOn() && Ours());

	UPostProcessComponent* Off = VolumeSaying(false, 0.0f, TEXT("TurnsOff"));
	Night.Refresh(View);
	TestTrue(TEXT("the level's volume turning them off: lit as without, two lights, none shadowed"), Night.MegaLightsLit() == EDreamCityMegaLights::Overruled
		&& Night.LightsShown() == 2 && Night.ShadowedLightsShown() == 0);
	TestNull(TEXT("and no post-process of the city's"), Ours());
	const FString Said = DreamCity::Night::Report(World.Get());
	AddInfo(Said);
	TestTrue(TEXT("the report naming the volume"), Said.Contains(FString::Printf(TEXT("MegaLights off by the level's %s.TurnsOff, MaxLights 2"), *Level->GetActorNameOrLabel())));

	UPostProcessComponent* On = VolumeSaying(true, 1.0f, TEXT("TurnsOn"));
	Night.Refresh(View);
	TestTrue(TEXT("one heeded after it turning them on: on again"), IsOn() && Ours());

	On->Priority = -1.0f;
	Again(On);
	Night.Refresh(View);
	TestTrue(TEXT("that one heeded before it instead: off"), Night.MegaLightsLit() == EDreamCityMegaLights::Overruled);

	Off->Settings.bOverride_bMegaLights = false;
	Night.Refresh(View);
	TestTrue(TEXT("it no longer saying: on"), IsOn());

	Off->Settings.bOverride_bMegaLights = true;
	Off->BlendWeight = 0.0f;
	Night.Refresh(View);
	TestTrue(TEXT("it weighing nothing: on"), IsOn());

	Off->BlendWeight = 1.0f;
	Off->bEnabled = false;
	Night.Refresh(View);
	TestTrue(TEXT("it switched off: on"), IsOn());

	Off->bEnabled = true;
	Night.Refresh(View);
	TestTrue(TEXT("and switched on again: off"), Night.MegaLightsLit() == EDreamCityMegaLights::Overruled && Night.LightsShown() == 2);
	return true;
}
}

#endif
