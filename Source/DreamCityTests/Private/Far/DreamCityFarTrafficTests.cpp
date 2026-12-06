// Copyright DreamMoon. All Rights Reserved.

// A baked city's far traffic (Far.md, Its traffic): its lanes cut in bands along them, stop lines ahead kept; as many cars a
// kilometre as the vehicles keep at the tide, moving on, closer before a stop line; the tide of its day as its vehicles take
// it; the far view drawing a band each, faded in where its world's traffic says; and the master lighting them as the
// vehicles' lamps, by the collection's own parameters.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarTraffic.h"
#include "DreamCityLife.h"
#include "DreamCityNight.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityVehicleLook.h"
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

namespace DreamCityFarTrafficTests
{
	namespace Far = DreamCity::Far;

	/** A lane through points, its stop line StopBack before its end (-1 none). */
	FDreamCityLane LaneOf(const uint64 Id, TArray<FVector> Points, const float StopBack)
	{
		FDreamCityLane Lane;
		Lane.Id = FDreamCityId(EDreamCityIdKind::Lane, Id);
		Lane.Points = MoveTemp(Points);
		Lane.StopBack = StopBack;
		return Lane;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarBandsTest, "DreamCity.Far.Traffic.ALanesBandsRunAlongItItsStopLineAhead",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarBandsTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
		City->Traffic.Lanes.Add(LaneOf(1, { FVector(0.0, 0.0, 0.0), FVector(3500.0, 0.0, 0.0) }, 500.0f));
		City->Traffic.Lanes.Add(LaneOf(2, { FVector(0.0, 1000.0, 0.0), FVector(2000.0, 1000.0, 0.0), FVector(2000.0, 3000.0, 600.0) }, -1.0f));
		const TArray<Far::FFarBand> Bands = Far::BandsOf(*City);
		if (!TestEqual(TEXT("four bands of the first, two and three of the second"), Bands.Num(), 9))
		{
			return false;
		}
		const float Expected[] = { 3000.0f, 2125.0f, 1250.0f, 375.0f };
		bool bStops = true;
		for (int32 Index = 0; Index < 4; ++Index)
		{
			bStops &= FMath::IsNearlyEqual(Bands[Index].Along, Index * 875.0f, 0.5f) && FMath::IsNearlyEqual(Bands[Index].ToStop, Expected[Index], 0.5f);
		}
		TestTrue(TEXT("along its lane, its stop line ahead of each"), bStops);
		double Length = 0.0;
		bool bJoined = true;
		for (int32 Index = 4; Index < Bands.Num(); ++Index)
		{
			Length += FVector::Dist(Bands[Index].Start, Bands[Index].End);
			bJoined &= Index == 4 || (Bands[Index].Start.Equals(Bands[Index - 1].End, 0.1) && FMath::IsNearlyEqual(Bands[Index].Along, Bands[Index - 1].Along + FVector::Dist(Bands[Index - 1].Start, Bands[Index - 1].End), 0.5));
			bJoined &= Bands[Index].ToStop == -1.0f && Bands[Index].Random == Bands[4].Random;
		}
		TestTrue(TEXT("the second's joined end to end, no stop line"), bJoined);
		TestEqual(TEXT("as long as its lane"), Length, 2000.0 + FMath::Sqrt(2000.0 * 2000.0 + 600.0 * 600.0), 1.0);
		TestEqual(TEXT("up its slope"), Bands.Last().End.Z, 600.0, 0.1);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarCarsTest, "DreamCity.Far.Traffic.AsManyCarsAsTheTideHasOutMovingOnCloserBeforeAStopLine",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarCarsTest::RunTest(const FString& Parameters)
	{
		// Cars a kilometre over 100 km of lanes, at the tide and at half of it.
		const auto CarsAKilometre = [](const float Tide)
		{
			int32 Cars = 0;
			for (int32 Lane = 0; Lane < 100; ++Lane)
			{
				Far::FFarBand Band;
				Band.Random = (Lane + 0.5f) / 100.0f;
				for (int32 Slot = 0; Slot < 40; ++Slot)
				{
					Cars += Far::CarAt(Band, Slot * Far::SlotLength + 10.0, 0.0, Far::LaneDensity, Tide) ? 1 : 0;
				}
			}
			return Cars / 100.0f;
		};
		const float Full = CarsAKilometre(1.0f);
		const float Half = CarsAKilometre(0.5f);
		TestTrue(FString::Printf(TEXT("as many a kilometre as the vehicles keep (%.1f)"), Full), FMath::Abs(Full - Far::LaneDensity) < Far::LaneDensity * 0.15f);
		TestTrue(FString::Printf(TEXT("half at half the tide (%.1f)"), Half), FMath::Abs(Half - Far::LaneDensity * 0.5f) < Far::LaneDensity * 0.12f);

		// Moving on: where a car is now, a second later it is CarSpeed on.
		Far::FFarBand Band;
		Band.Random = 0.37f;
		int32 Off = 0;
		for (int32 Step = 0; Step < 400; ++Step)
		{
			const double At = Step * 37.0;
			Off += Far::CarAt(Band, At, 5.0, Far::LaneDensity, 1.0f) == Far::CarAt(Band, At + Far::CarSpeed, 6.0, Far::LaneDensity, 1.0f) ? 0 : 1;
		}
		TestEqual(TEXT("each car a second on, CarSpeed further"), Off, 0);

		// Before a stop line, closer: more of the queue's slots hold cars.
		int32 Queued = 0;
		int32 Free = 0;
		for (int32 Lane = 0; Lane < 200; ++Lane)
		{
			Far::FFarBand Stopping;
			Stopping.Random = (Lane + 0.5f) / 200.0f;
			Stopping.ToStop = 6000.0f;
			// At the front of a slot each: 9 m before the stop line, queueing; 34 m before it, not.
			Queued += Far::CarAt(Stopping, 2.0 * Far::SlotLength + 100.0, 0.0, Far::LaneDensity, 1.0f) ? 1 : 0;
			Free += Far::CarAt(Stopping, Far::SlotLength + 100.0, 0.0, Far::LaneDensity, 1.0f) ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("closer before a stop line (%d of 200 against %d)"), Queued, Free), Queued > 2 * Free);
		TestTrue(TEXT("the queue's share"), Far::OccupancyOf(Far::LaneDensity, 1.0f, true) > Far::OccupancyOf(Far::LaneDensity, 1.0f, false));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarTideTest, "DreamCity.Far.Traffic.TheTideOfItsDayIsTheVehiclesOwn",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarTideTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data)
		{
			return false;
		}
		const TArray<float> Table = Far::TideTableOf(*Data);
		bool bSame = Table.Num() == 96;
		float Least = TNumericLimits<float>::Max();
		float Most = 0.0f;
		for (int32 Quarter = 0; bSame && Quarter < 96; ++Quarter)
		{
			bSame &= Table[Quarter] == DreamCity::Life::TideAt(DreamCity::Life::LifeOf(*Data), NAME_None, Quarter * 0.25);
			Least = FMath::Min(Least, Table[Quarter]);
			Most = FMath::Max(Most, Table[Quarter]);
		}
		TestTrue(TEXT("a quarter of an hour apart, as the vehicles take it"), bSame);
		TestTrue(FString::Printf(TEXT("quieter at night than by day (%.2f to %.2f)"), Least, Most), Most > Least);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarTrafficDrawnTest, "DreamCity.Far.Traffic.TheFarViewDrawsItsLanesFadedInWhereItsWorldsTrafficSays",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarTrafficDrawnTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data || !TestFalse(TEXT("the town's lanes"), Data->Traffic.Lanes.IsEmpty()))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityFarComponent* View = CityActor->Far;
		for (int32 Step = 0; Step < 100 && View->NumBoxes() == 0; ++Step)
		{
			World.Tick(0.05f);
			View->TickComponent(0.05f, LEVELTICK_All, nullptr);
		}
		TestEqual(TEXT("a band each"), View->NumBands(), Far::BandsOf(*Data).Num());
		TestTrue(TEXT("faded in where the vehicles' defaults say, with no traffic about"), View->GetTrafficNear() == FVector2D(Far::NearFrom, Far::NearTo) && View->GetTrafficDensity() == Far::LaneDensity);

		// A world's traffic saying otherwise: read as it comes.
		AActor* Holder = World.Get().SpawnActor<AActor>();
		UDreamCityTrafficComponent* Traffic = NewObject<UDreamCityTrafficComponent>(Holder);
		Traffic->SpawnRadius = 20000.0f;
		Traffic->DespawnRadius = 25000.0f;
		Traffic->Density = 8.0f;
		Holder->AddInstanceComponent(Traffic);
		View->TickComponent(0.05f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("where its world's vehicles are about the players, and as many"), View->GetTrafficNear() == FVector2D(20000.0, 25000.0) && View->GetTrafficDensity() == 8.0f);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarTrafficMasterTest, "DreamCity.Far.Traffic.TheMasterLightsItsCarsAsTheVehiclesLamps",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarTrafficMasterTest::RunTest(const FString& Parameters)
	{
		const DreamCity::Traffic::FLampIntensities Lamps;
		TestTrue(TEXT("its lamps as bright as the vehicles'"), Far::HeadlightBright == Lamps.Headlight && Far::TailBright == Lamps.Tail && Far::BrakeBright == Lamps.Brake);
		const UDreamCityTrafficComponent* Defaults = GetDefault<UDreamCityTrafficComponent>();
		TestTrue(TEXT("its defaults the vehicles'"), Far::NearFrom == Defaults->SpawnRadius && Far::NearTo == Defaults->DespawnRadius && Far::LaneDensity == Defaults->Density);
		const UMaterial* Master = LoadObject<UMaterial>(nullptr, Far::TrafficMasterPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		const UMaterialParameterCollection* Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!TestNotNull(TEXT("the far traffic's master"), Master) || !TestNotNull(TEXT("the collection"), Collection))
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
		TestEqual(TEXT("its cars by the code as it is now"), Codes.FindRef(TEXT("Far traffic")), Far::TrafficCode());
		TestEqual(TEXT("turned to face the view so"), Codes.FindRef(TEXT("Far traffic facing")), Far::TrafficFacingCode());
		TestTrue(TEXT("by the hour, the night and the lamps' glow"), Read.Contains(DreamCity::Night::HourParameter) && Read.Contains(DreamCity::Night::Parameter)
			&& Read.Contains(DreamCity::Night::LampGlowParameter));
		TestEqual(TEXT("each the collection's own"), Unknown, 0);
		TestTrue(TEXT("added over what is behind, unlit"), Master->BlendMode == BLEND_Additive && Master->GetShadingModels().HasOnlyShadingModel(MSM_Unlit));
		return true;
	}
}

#endif
