// Copyright DreamMoon. All Rights Reserved.

// A baked city's far lights (Far.md, Its lights): each street light and shop's light a far light, each sign of raised letters
// one; tall buildings' aviation lights as real ones stand -- round a top no more than 45 m apart, a very tall one's levels, a
// lower one near a lit one dark; a shop's lit by its hours and a sign as its letters are, hour by hour; the far view drawing them, each in its cell;
// and the master lighting them by the code near lights are lit by and the collection's own parameters.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarLights.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLife.h"
#include "DreamCityNight.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCollectionParameter.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarLightsTests
{
	namespace Far = DreamCity::Far;

	/** Open from nine for ten hours: from 36 quarters, 20 half hours (DreamCity::Life::HoursCode). */
	constexpr uint32 NineToSeven = 36u | (20u << 7);

	/** A street light at a place, or a shop's of a lot. */
	FDreamCityPoint LightAt(const FVector& Location, const FDreamCityId& Lot = FDreamCityId())
	{
		FDreamCityPoint Point;
		Point.Id = FDreamCityId(EDreamCityIdKind::Instance, static_cast<uint64>(Location.X * 31.0 + Location.Y * 7.0 + 1.0));
		Point.Tags.Add(DreamCity::PointTags::Light);
		Point.Location = Location;
		Point.Lot = Lot;
		return Point;
	}

	/** Two triangles of a surface of letters in a material, round a place: a flat sign's glyphs. */
	FDreamCitySurfaceMesh LettersAt(const FVector& At, const FString& Material)
	{
		FDreamCitySurfaceMesh Surface;
		Surface.bLetters = true;
		Surface.Material = Material;
		for (const FVector& Corner : { FVector(-40.0, 0.0, -20.0), FVector(40.0, 0.0, -20.0), FVector(40.0, 0.0, 20.0), FVector(-40.0, 0.0, 20.0) })
		{
			Surface.Positions.Add(FVector3f(At + Corner));
		}
		Surface.Indices = { 0, 1, 2, 0, 2, 3 };
		return Surface;
	}

	/** A city of three street lights, two shops' lights of a lot open nine to seven, two signs of raised letters -- four red
	 *  of that shop a metre apart and, ten metres on, three blue of no shop -- a flat sign and a street name's plate, and two
	 *  buildings, a tower of 70 m on a podium and a house of 30 m. */
	UDreamCityData* LightTown()
	{
		UDreamCityData* City = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		const FDreamCityId Shop(EDreamCityIdKind::Lot, 42);
		City->Points = { LightAt(FVector(0.0, 0.0, 600.0)), LightAt(FVector(3000.0, 0.0, 600.0)), LightAt(FVector(6000.0, 0.0, 600.0)),
			LightAt(FVector(1000.0, 800.0, 300.0), Shop), LightAt(FVector(1400.0, 800.0, 300.0), Shop) };
		FDreamCityPoint Other;
		Other.Tags.Add(DreamCity::PointTags::Door);
		City->Points.Add(Other);
		City->Expansion.HoursLots = { Shop.Value };
		City->Expansion.HoursCodes = { static_cast<int32>(NineToSeven) };
		FDreamCityInstanceGroup& Letters = City->Instances.AddDefaulted_GetRef();
		Letters.CullDistance = 6000.0f;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Letters.Transforms.Add(FTransform(FVector(2000.0 + Index * 100.0, 900.0, 500.0)));
			Letters.Lights.Add(FVector3f(0.0f, 0.3f, static_cast<float>(NineToSeven)));
			Letters.Tints.Add(FVector3f(1.0f, 0.1f, 0.1f));
		}
		for (int32 Index = 0; Index < 3; ++Index)
		{
			Letters.Transforms.Add(FTransform(FVector(3000.0 + Index * 100.0, 900.0, 500.0)));
			Letters.Lights.Add(FVector3f(0.0f, 0.6f, 0.0f));
			Letters.Tints.Add(FVector3f(0.1f, 0.2f, 1.0f));
		}
		// A group drawn at any distance, no sign's.
		FDreamCityInstanceGroup& Walls = City->Instances.AddDefaulted_GetRef();
		Walls.Transforms.Add(FTransform(FVector(0.0, 0.0, 0.0)));
		City->Surfaces.Add(LettersAt(FVector(5000.0, 900.0, 500.0), TEXT("/Game/Test/MI_Words")));
		City->Surfaces.Add(LettersAt(FVector(7000.0, 900.0, 300.0), TEXT("/Game/Test/MI_Plate")));
		FDreamCityWordMaterial& Plate = City->Expansion.PlateMaterials.AddDefaulted_GetRef();
		Plate.Material = TEXT("/Game/Test/MI_Plate");
		const auto Box = [&City](const uint64 Lot, const FVector3f& Base, const float Height)
		{
			FDreamCityFarMass& Mass = City->FarMasses.AddDefaulted_GetRef();
			Mass.Lot = FDreamCityId(EDreamCityIdKind::Lot, Lot);
			Mass.Base = Base;
			Mass.Half = FVector2f(1000.0f, 800.0f);
			Mass.Height = Height;
		};
		Box(7, FVector3f(0.0f, 5000.0f, 0.0f), 1200.0f);
		Box(7, FVector3f(0.0f, 5000.0f, 1200.0f), 5800.0f);
		Box(8, FVector3f(5000.0f, 5000.0f, 0.0f), 3000.0f);
		return City;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarLightsGatherTest, "DreamCity.Far.Lights.EachStreetAndShopLightIsAFarLightAndEachSignOne",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarLightsGatherTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> City(LightTown());
		const TArray<Far::FFarLight> Lights = Far::LightsOf(*City, [](const FString& Material) { return Material.Contains(TEXT("Words")) ? FLinearColor(0.2f, 1.0f, 0.3f) : FLinearColor::White; });
		if (!TestEqual(TEXT("five lights of points, three signs and the tower's four corners"), Lights.Num(), 12))
		{
			return false;
		}
		bool bPoints = true;
		for (int32 Index = 0; Index < 5; ++Index)
		{
			bPoints &= Lights[Index].Location == City->Points[Index].Location;
			bPoints &= Lights[Index].Kind == (Index < 3 ? Far::EFarLightKind::Lamp : Far::EFarLightKind::Shop);
		}
		TestTrue(TEXT("street lights then shops' lights, where their points are"), bPoints);
		TestEqual(TEXT("a street light keeps no hours"), Lights[0].Hours, 0.0f);
		TestEqual(TEXT("a shop's light its shop's"), Lights[3].Hours, static_cast<float>(NineToSeven));
		const Far::FFarLight& Red = Lights[5];
		const Far::FFarLight& Blue = Lights[6];
		TestTrue(TEXT("two signs"), Red.Kind == Far::EFarLightKind::Sign && Blue.Kind == Far::EFarLightKind::Sign);
		TestTrue(FString::Printf(TEXT("the red at its letters' middle (%s)"), *Red.Location.ToString()), Red.Location.Equals(FVector(2150.0, 900.0, 500.0), 1.0));
		TestTrue(TEXT("as large as they reach"), Red.Size >= 300.0f && Red.Size < 400.0f);
		TestTrue(TEXT("in their tint"), Red.Colour.Equals(FLinearColor(1.0f, 0.1f, 0.1f), 0.01f));
		TestEqual(TEXT("by their shop's hours"), Red.Hours, static_cast<float>(NineToSeven));
		TestEqual(TEXT("and its lot's random"), Red.Random, 0.3f);
		TestTrue(TEXT("the blue of no shop's hours"), Blue.Hours == 0.0f && Blue.Colour.Equals(FLinearColor(0.1f, 0.2f, 1.0f), 0.01f));
		const Far::FFarLight& Flat = Lights[7];
		TestTrue(TEXT("the flat sign one light, its plate none"), Flat.Kind == Far::EFarLightKind::Sign && Flat.Location.Equals(FVector(5000.0, 900.0, 500.0), 1.0));
		TestTrue(TEXT("in its words' ink, lit all night"), Flat.Colour.Equals(FLinearColor(0.2f, 1.0f, 0.3f), 0.01f) && Flat.Hours == 0.0f);
		int32 Corners = 0;
		for (int32 Index = 8; Index < Lights.Num(); ++Index)
		{
			const Far::FFarLight& Light = Lights[Index];
			const bool bCorner = FMath::IsNearlyEqual(FMath::Abs(Light.Location.X), 1000.0, 1.0) && FMath::IsNearlyEqual(FMath::Abs(Light.Location.Y - 5000.0), 800.0, 1.0);
			Corners += Light.Kind == Far::EFarLightKind::Aviation && bCorner && Light.Location.Z > 7000.0 ? 1 : 0;
		}
		TestEqual(TEXT("the tower's top's corners, red, the house none"), Corners, 4);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarAviationTest, "DreamCity.Far.Lights.AviationLightsStandAsRealOnesRoundTopsAndLevelsAndShielded",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarAviationTest::RunTest(const FString& Parameters)
	{
		// A long slab 100 by 20 m and 90 m high; 120 m off, a tower 80 m high; a kilometre off, one 200 m high on a podium 60 m
		// high.
		const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		const auto Box = [&City](const uint64 Lot, const FVector3f& Base, const FVector2f& Half, const float Height)
		{
			FDreamCityFarMass& Mass = City->FarMasses.AddDefaulted_GetRef();
			Mass.Lot = FDreamCityId(EDreamCityIdKind::Lot, Lot);
			Mass.Base = Base;
			Mass.Half = Half;
			Mass.Height = Height;
		};
		Box(1, FVector3f(0.0f, 0.0f, 0.0f), FVector2f(5000.0f, 1000.0f), 9000.0f);
		Box(2, FVector3f(0.0f, 12000.0f, 0.0f), FVector2f(1200.0f, 1200.0f), 8000.0f);
		Box(3, FVector3f(100000.0f, 0.0f, 0.0f), FVector2f(3000.0f, 3000.0f), 6000.0f);
		Box(3, FVector3f(100000.0f, 0.0f, 6000.0f), FVector2f(1500.0f, 1500.0f), 14000.0f);
		const auto Of = [](TConstArrayView<Far::FFarLight> Lights, const uint64 Lot)
		{
			TArray<Far::FFarLight> Out;
			for (const Far::FFarLight& Light : Lights)
			{
				if (Light.Kind == Far::EFarLightKind::Aviation && Light.Lot == FDreamCityId(EDreamCityIdKind::Lot, Lot))
				{
					Out.Add(Light);
				}
			}
			return Out;
		};

		const TArray<Far::FFarLight> Shielded = Far::LightsOf(*City, Far::AviationShield);
		// The slab: round its top, its corners and along its long sides two more each, none more than 45 m from the next.
		const TArray<Far::FFarLight> Slab = Of(Shielded, 1);
		TestEqual(TEXT("the slab: its four corners and two more along each long side"), Slab.Num(), 8);
		bool bNear = true;
		bool bOnTop = true;
		for (const Far::FFarLight& Light : Slab)
		{
			double Nearest = TNumericLimits<double>::Max();
			for (const Far::FFarLight& Other : Slab)
			{
				Nearest = &Other == &Light ? Nearest : FMath::Min(Nearest, FVector::Dist(Other.Location, Light.Location));
			}
			bNear &= Nearest <= Far::AviationSpacing + 1.0;
			bOnTop &= FMath::IsNearlyEqual(Light.Location.Z, 9000.0 + Far::AviationSize, 1.0) && FMath::IsNearlyEqual(FMath::Abs(Light.Location.Y), 1000.0, 1.0);
		}
		TestTrue(TEXT("none more than 45 m from the next"), bNear);
		TestTrue(TEXT("all on its top's edges"), bOnTop);
		// The tower 120 m from the slab, lower: shielded by it; its own corners where nothing shields.
		TestEqual(TEXT("the tower within 200 m of the higher slab: dark"), Of(Shielded, 2).Num(), 0);
		const TArray<Far::FFarLight> Unshielded = Far::LightsOf(*City, 0.0);
		TestEqual(TEXT("the tower where nothing shields: its corners"), Of(Unshielded, 2).Num(), 4);
		TestEqual(TEXT("the slab the same either way"), Of(Unshielded, 1).Num(), 8);
		// The very tall one: its top's corners, and levels under it no more than 52 m apart, at the corners of what stands there.
		const TArray<Far::FFarLight> Tall = Of(Shielded, 3);
		TArray<double> Levels;
		int32 OnPodium = 0;
		for (const Far::FFarLight& Light : Tall)
		{
			Levels.AddUnique(FMath::RoundToDouble(Light.Location.Z));
			OnPodium += FMath::IsNearlyEqual(FMath::Abs(Light.Location.X - 100000.0), 3000.0, 1.0) ? 1 : 0;
		}
		Levels.Sort();
		TestEqual(TEXT("200 m: its top and three levels under it"), Levels.Num(), 4);
		TestEqual(TEXT("four lights a level"), Tall.Num(), 16);
		bool bApart = Levels.Num() > 1 && Levels[0] - Far::AviationSize > 0.0 && Levels[0] - Far::AviationSize <= Far::AviationLevel + 1.0;
		for (int32 Index = 1; Index < Levels.Num(); ++Index)
		{
			bApart &= Levels[Index] - Levels[Index - 1] <= Far::AviationLevel + 1.0;
		}
		TestTrue(TEXT("its levels no more than 52 m apart, from its foot"), bApart);
		TestEqual(TEXT("its lowest level round the podium standing there"), OnPodium, 4);
		TestTrue(TEXT("the shield the game says over the project's, m to cm; 0 or less none"), Far::AviationShieldOf(-1.0f, 200.0f) == 20000.0 && Far::AviationShieldOf(50.0f, 200.0f) == 5000.0
			&& Far::AviationShieldOf(0.0f, 200.0f) == 0.0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarLightsLitTest, "DreamCity.Far.Lights.AShopsLightKeepsItsHoursAndASignItsLetters",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarLightsLitTest::RunTest(const FString& Parameters)
	{
		Far::FFarLight Lamp;
		Far::FFarLight Shop;
		Shop.Kind = Far::EFarLightKind::Shop;
		Shop.Hours = static_cast<float>(NineToSeven);
		Far::FFarLight Sign;
		Sign.Kind = Far::EFarLightKind::Sign;
		Sign.Hours = static_cast<float>(NineToSeven);
		Sign.Random = 0.9f;
		Far::FFarLight OfNoShop = Sign;
		OfNoShop.Hours = 0.0f;
		int32 Off = 0;
		// Each quarter's middle: away from where a shop's light rolls up or down.
		for (int32 Quarter = 0; Quarter < 96; ++Quarter)
		{
			const double Hour = Quarter * 0.25 + 0.125;
			const bool bOpen = DreamCity::Life::IsOpenAt(NineToSeven, Hour);
			Off += Far::LightLit(Lamp, Hour) == 1.0f ? 0 : 1;
			Off += (Far::LightLit(Shop, Hour) > 0.5f) == bOpen ? 0 : 1;
			Off += (Far::LightLit(Sign, Hour) > 0.5f) == DreamCity::Night::WindowLit(FVector3f(0.0f, 0.9f, Shop.Hours), 0.0f, Hour) ? 0 : 1;
			Off += Far::LightLit(OfNoShop, Hour) == 1.0f ? 0 : 1;
		}
		TestEqual(TEXT("each lit as near, quarter by quarter"), Off, 0);
		Far::FFarLight Aviation;
		Aviation.Kind = Far::EFarLightKind::Aviation;
		Aviation.Random = 0.25f;
		TestTrue(TEXT("an aviation light blinking a second apart, from its own phase"), Far::LightLit(Aviation, 0.0, 0.8) == 1.0f && Far::LightLit(Aviation, 0.0, 0.2) == 0.0f
			&& Far::LightLit(Aviation, 0.0, 1.8) == 1.0f);
		TestTrue(TEXT("a shop's light at noon, none at midnight"), Far::LightLit(Shop, 12.0) == 1.0f && Far::LightLit(Shop, 0.5) == 0.0f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarLightsDrawnTest, "DreamCity.Far.Lights.TheFarViewDrawsItsCitysLightsEachInItsCell",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarLightsDrawnTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || Data->Lots.IsEmpty())
		{
			return false;
		}
		// Its own lights and a shop's of its first lot, among its buildings.
		const FVector At = Data->Lots[0].Polygon.IsEmpty() ? FVector::ZeroVector : FVector(Data->Lots[0].Polygon[0], 600.0);
		Data->Points.Add(LightAt(At));
		Data->Points.Add(LightAt(At + FVector(300.0, 0.0, 0.0), Data->Lots[0].Id));
		const TArray<Far::FFarLight> Expected = Far::LightsOf(*Data);
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityFarComponent* View = CityActor->Far;
		for (int32 Step = 0; Step < 100 && View->NumBoxes() == 0; ++Step)
		{
			World.Tick(0.05f);
			View->TickComponent(0.05f, LEVELTICK_All, nullptr);
		}
		TestEqual(TEXT("a light each"), View->NumLights(), Expected.Num());
		int32 Lamps = 0;
		int32 Shops = 0;
		for (const Far::FFarLight& Light : Expected)
		{
			Lamps += Light.Kind == Far::EFarLightKind::Lamp ? 1 : 0;
			Shops += Light.Kind == Far::EFarLightKind::Shop ? 1 : 0;
		}
		TestTrue(TEXT("of each kind"), View->NumLightsOf(Far::EFarLightKind::Lamp) == Lamps && View->NumLightsOf(Far::EFarLightKind::Shop) == Shops && Shops >= 1);
		// Each in a cell of the grid its boxes hide in: hidden where that is drawn.
		TArray<UInstancedStaticMeshComponent*> Groups;
		CityActor->GetComponents(Groups);
		int32 Outside = 0;
		int32 Read = 0;
		for (const UInstancedStaticMeshComponent* Group : Groups)
		{
			if (Group->NumCustomDataFloats != Far::LightData::Count || Group->GetInstanceCount() != Expected.Num())
			{
				continue;
			}
			for (int32 Instance = 0; Instance < Group->GetInstanceCount(); ++Instance)
			{
				++Read;
				const float* Values = &Group->PerInstanceSMCustomData[Instance * Far::LightData::Count];
				// An aviation light never hidden; any other in its cell.
				const bool bAviation = Values[Far::LightData::Kind] == static_cast<float>(Far::EFarLightKind::Aviation);
				Outside += (Values[Far::LightData::CellX] < 0.0f) != bAviation ? 1 : 0;
			}
		}
		TestEqual(TEXT("its lights read"), Read, Expected.Num());
		TestEqual(TEXT("each in a cell, an aviation light in none"), Outside, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarLightsMasterTest, "DreamCity.Far.Lights.TheMasterLightsThemByTheCodeNearLightsAreLitBy",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarLightsMasterTest::RunTest(const FString& Parameters)
	{
		const UMaterial* Master = LoadObject<UMaterial>(nullptr, Far::LightsMasterPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!TestNotNull(TEXT("the far lights' master"), Master) || !TestNotNull(TEXT("the collection"), Collection))
		{
			return false;
		}
		TMap<FString, FString> Codes;
		int32 Unknown = 0;
		TSet<FName> Read;
		for (const UMaterialExpression* Expression : Master->GetExpressions())
		{
			if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression))
			{
				Codes.Add(Custom->Description, Custom->Code);
			}
			if (const UMaterialExpressionCollectionParameter* Parameter = Cast<UMaterialExpressionCollectionParameter>(Expression))
			{
				Read.Add(Parameter->ParameterName);
				Unknown += Parameter->Collection == Collection && Parameter->ParameterId == Collection->GetParameterId(Parameter->ParameterName) ? 0 : 1;
			}
		}
		TestEqual(TEXT("lit by the code as it is now: made again when it changes"), Codes.FindRef(TEXT("Far light")), Far::LightsCode());
		TestEqual(TEXT("turned to face the view so"), Codes.FindRef(TEXT("Far light facing")), Far::LightsFacingCode());
		TestTrue(TEXT("a shop's open as its shutters are rolled"), Codes.FindRef(TEXT("Far light open")).EndsWith(DreamCity::Life::ShownCode()));
		TestTrue(TEXT("by the hour, the night and the glows"), Read.Contains(DreamCity::Night::HourParameter) && Read.Contains(DreamCity::Night::Parameter)
			&& Read.Contains(DreamCity::Night::LampGlowParameter) && Read.Contains(DreamCity::Night::ShopGlowParameter));
		TestEqual(TEXT("each the collection's own"), Unknown, 0);
		TestTrue(TEXT("added over what is behind, unlit"), Master->BlendMode == BLEND_Additive && Master->GetShadingModels().HasOnlyShadingModel(MSM_Unlit));
		return true;
	}
}

#endif
