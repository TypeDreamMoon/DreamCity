// Copyright DreamMoon. All Rights Reserved.

// A baked city's far view's settings and costs (Far.md, Its settings, What it costs, How it is measured): its quality the
// game's, else the project's, else the engine's, under its city's own most; each quality drawing its own, changing it making
// nothing again; the light quality's boxes lit by the share of their windows; the players' near range a streaming source
// round each; what each layer holds; and how a measurement weighs what it saw.

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFarComponent.h"
#include "DreamCityFarMeasure.h"
#include "DreamCityFarNear.h"
#include "DreamCityFarQuality.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "HAL/IConsoleManager.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialInstance.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RandomStream.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityFarSettingsTests
{
	namespace Far = DreamCity::Far;

	/** A console variable set for a test, as it was again after. */
	class FHeldVariable
	{
	public:
		FHeldVariable(const TCHAR* Name, const TCHAR* Value)
			: Variable(IConsoleManager::Get().FindConsoleVariable(Name))
		{
			if (Variable)
			{
				Was = Variable->GetString();
				Variable->Set(Value, ECVF_SetByCode);
			}
		}

		~FHeldVariable()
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

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarQualityOfTest, "DreamCity.Far.Settings.TheQualityIsTheGamesElseTheProjectsElseTheEnginesUnderItsCitysMost",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarQualityOfTest::RunTest(const FString& Parameters)
	{
		struct FCase
		{
			int32 Game;
			int32 Project;
			int32 ViewDistance;
			int32 Most;
			int32 Expected;
		};
		const FCase Cases[] = {
			{ Far::Auto, Far::Auto, 0, 3, 1 },
			{ Far::Auto, Far::Auto, 1, 3, 1 },
			{ Far::Auto, Far::Auto, 2, 3, 2 },
			{ Far::Auto, Far::Auto, 3, 3, 3 },
			{ Far::Auto, 0, 3, 3, 0 },
			{ Far::Auto, 2, 0, 3, 2 },
			{ 1, 2, 3, 3, 1 },
			{ 0, 2, 3, 3, 0 },
			{ 3, Far::Auto, 0, 1, 1 },
			{ Far::Auto, Far::Auto, 3, 2, 2 },
			{ 7, Far::Auto, 0, 3, 3 },
			{ 2, Far::Auto, 0, 0, 0 },
		};
		int32 Wrong = 0;
		for (const FCase& Case : Cases)
		{
			const int32 Got = Far::QualityOf(Case.Game, Case.Project, Case.ViewDistance, Case.Most);
			if (Got != Case.Expected)
			{
				++Wrong;
				AddError(FString::Printf(TEXT("game %d, project %d, view distance %d, at most %d: %d, not %d"), Case.Game, Case.Project, Case.ViewDistance, Case.Most, Got, Case.Expected));
			}
		}
		TestEqual(TEXT("each as the game, else the project, else the engine says, under its city's most"), Wrong, 0);
		TestEqual(TEXT("no lights at none"), Far::LightKindsAt(0), 0u);
		TestEqual(TEXT("street and aviation lights at light"), Far::LightKindsAt(1),
			(1u << static_cast<uint32>(Far::EFarLightKind::Lamp)) | (1u << static_cast<uint32>(Far::EFarLightKind::Aviation)));
		TestEqual(TEXT("all at full"), Far::LightKindsAt(2), (1u << Far::FarLightKinds) - 1u);
		TestTrue(TEXT("facades and traffic at full and graded alone"), !Far::FacadesAt(1) && Far::FacadesAt(2) && Far::FacadesAt(3) && !Far::TrafficAt(1) && Far::TrafficAt(2));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarNearRangeTest, "DreamCity.Far.Settings.TheNearRangeIsTheGamesElseTheProjectsASphereRoundEachPlayer",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarNearRangeTest::RunTest(const FString& Parameters)
	{
		TestEqual(TEXT("the game's"), Far::NearRangeOf(800.0f, 300.0f), 800.0f);
		TestEqual(TEXT("the game's none"), Far::NearRangeOf(0.0f, 300.0f), 0.0f);
		TestEqual(TEXT("else the project's"), Far::NearRangeOf(-1.0f, 300.0f), 300.0f);
		TestEqual(TEXT("never under none"), Far::NearRangeOf(-1.0f, -5.0f), 0.0f);
		const FWorldPartitionStreamingSource Source = Far::NearSourceOf(FVector(100.0, 200.0, 300.0), FRotator(0.0, 90.0, 0.0), 750.0f, 1);
		TestTrue(TEXT("at the view, wanted loaded"), Source.Location == FVector(100.0, 200.0, 300.0) && Source.TargetState == EStreamingSourceTargetState::Activated
			&& Source.TargetGrids.IsEmpty() && Source.Name == FName(TEXT("DreamCityNear1")));
		TestTrue(TEXT("a sphere as wide as it says, not the grid's range"), Source.Shapes.Num() == 1 && !Source.Shapes[0].bUseGridLoadingRange
			&& !Source.Shapes[0].bIsSector && Source.Shapes[0].Radius == 75000.0f);

		// A world of no partition: nothing more loaded, said once.
		DreamCityTests::FPhysicsWorld World(/*bPlayed*/ true);
		const UDreamCityFarNearSubsystem* Near = World.Get().GetSubsystem<UDreamCityFarNearSubsystem>();
		if (!TestNotNull(TEXT("a play world's near range"), Near))
		{
			return false;
		}
		const FHeldVariable Range(TEXT("DreamCity.Far.NearRange"), TEXT("500"));
		AddExpectedMessage(TEXT("DCF1012"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);
		TArray<FWorldPartitionStreamingSource> Sources;
		TestFalse(TEXT("none where it has no partition"), Near->GetStreamingSources(Sources) || Near->GetStreamingSources(Sources));
		TestEqual(TEXT("no source"), Sources.Num(), 0);
		Range.Set(TEXT("0"));
		TestFalse(TEXT("none at none"), Near->GetStreamingSources(Sources));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarQualityDrawnTest, "DreamCity.Far.Quality.EachQualityDrawsItsOwnAndChangingItMakesNothingAgain",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarQualityDrawnTest::RunTest(const FString& Parameters)
	{
		const TStrongObjectPtr<UDreamCityData> Data(DreamCityTests::Doors::BakeDoorTown(*this));
		if (!Data)
		{
			return false;
		}
		const FHeldVariable Quality(TEXT("DreamCity.Far.Quality"), TEXT("0"));
		if (!TestTrue(TEXT("its quality's switch"), Quality.IsValid()))
		{
			return false;
		}
		DreamCityTests::FPhysicsWorld World;
		ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
		CityActor->City = Data.Get();
		UDreamCityFarComponent* View = CityActor->Far;
		const auto Run = [&World, View](const int32 Frames)
		{
			for (int32 Step = 0; Step < Frames; ++Step)
			{
				World.Tick(0.05f);
				View->TickComponent(0.05f, LEVELTICK_All, nullptr);
			}
		};
		Run(20);
		TestTrue(TEXT("none of it built at none"), View->GetBuilds() == 0 && View->NumBoxes() == 0);

		Quality.Set(TEXT("2"));
		for (int32 Step = 0; Step < 100 && View->NumBoxes() == 0; ++Step)
		{
			Run(1);
		}
		if (!TestTrue(TEXT("built once it is drawn"), View->GetBuilds() == 1 && View->NumBoxes() > 0 && View->NumBands() > 0))
		{
			return false;
		}
		const UMaterialInterface* Full = View->GetBoxMaterial();
		const UMaterialInstance* FullInstance = Cast<UMaterialInstance>(Full);
		TestTrue(TEXT("full: its facades' master"), FullInstance && FullInstance->Parent && FullInstance->Parent->GetPathName() == Far::MasterPath);
		TestTrue(TEXT("full: every layer it has shown"), View->GetQuality() == 2 && View->IsLayerShown(Far::EFarLayer::Buildings) && View->IsLayerShown(Far::EFarLayer::Traffic));

		Quality.Set(TEXT("1"));
		Run(1);
		const UMaterialInstance* Lite = Cast<UMaterialInstance>(View->GetBoxMaterial());
		TestTrue(TEXT("light: the light instance's"), Lite && Lite->Parent && Lite->Parent->GetPathName() == Far::LiteInstancePath);
		TestTrue(TEXT("light: no traffic, its buildings still"), View->GetQuality() == 1 && !View->IsLayerShown(Far::EFarLayer::Traffic) && View->IsLayerShown(Far::EFarLayer::Buildings));

		CityActor->Far->MaxQuality = 1;
		Quality.Set(TEXT("3"));
		Run(1);
		TestEqual(TEXT("no higher than its city allows"), View->GetQuality(), 1);
		CityActor->Far->MaxQuality = Far::Quality::Most;
		Run(1);
		TestTrue(TEXT("full again: its facades' material as it was"), View->GetBoxMaterial() == Full && View->IsLayerShown(Far::EFarLayer::Traffic));

		Quality.Set(TEXT("0"));
		Run(1);
		TestTrue(TEXT("none: nothing shown"), !View->IsLayerShown(Far::EFarLayer::Buildings) && !View->IsLayerShown(Far::EFarLayer::Lights)
			&& !View->IsLayerShown(Far::EFarLayer::Traffic) && !View->IsLayerShown(Far::EFarLayer::Ground));
		Quality.Set(TEXT("2"));
		Run(1);
		TestEqual(TEXT("built once, whatever it was changed to"), View->GetBuilds(), 1);

		// What each layer holds.
		const Far::FFarLayerCost Buildings = View->CostOf(Far::EFarLayer::Buildings);
		const Far::FFarLayerCost Traffic = View->CostOf(Far::EFarLayer::Traffic);
		TestEqual(TEXT("its boxes and roofs"), Buildings.Instances, View->NumBoxes() + View->NumRoofs());
		TestEqual(TEXT("its bands"), Traffic.Instances, View->NumBands());
		TestTrue(TEXT("each holding at least its instances' own data"), Buildings.Bytes >= static_cast<int64>(Buildings.Instances) * Far::Data::Count * static_cast<int64>(sizeof(float))
			&& Traffic.Bytes >= static_cast<int64>(Traffic.Instances) * Far::BandData::Count * static_cast<int64>(sizeof(float)));
		TestTrue(TEXT("its game thread's time kept"), View->GetTickMs() >= 0.0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarLiteTest, "DreamCity.Far.Quality.TheLightQualitysBoxesAreLitByTheShareOfTheirWindows",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarLiteTest::RunTest(const FString& Parameters)
	{
		namespace Windows = DreamCity::Windows;
		// As many of a box's windows lit as of the near windows of its use, at each hour.
		FRandomStream Draw(5521);
		int32 Wrong = 0;
		for (const float Use : { Windows::Home, Windows::Office, Windows::Other })
		{
			for (const double Hour : { 3.0, 9.5, 14.0, 20.5, 23.0 })
			{
				int32 Lit = 0;
				int32 NearLit = 0;
				int32 Count = 0;
				for (int32 Building = 0; Building < 40; ++Building)
				{
					const float Random = Draw.FRand();
					for (int32 Face = 0; Face < 4; ++Face)
					{
						for (int32 Bay = 0; Bay < 6; ++Bay)
						{
							for (int32 Row = 2; Row < 12; ++Row)
							{
								const float Rise = Row * 350.0f + 175.0f;
								Lit += DreamCity::Night::WindowLit(Far::LiteWindowLight(Use, 0.0f, Random, Face, Bay, Row, Rise), Rise, Hour) ? 1 : 0;
								NearLit += DreamCity::Night::WindowLit(FVector3f(Use, Random, Draw.FRand()), Rise, Hour) ? 1 : 0;
								++Count;
							}
						}
					}
				}
				const double Share = static_cast<double>(Lit) / Count;
				const double Near = static_cast<double>(NearLit) / Count;
				if (FMath::Abs(Share - Near) > 0.04)
				{
					++Wrong;
					AddError(FString::Printf(TEXT("use %g at %g: %.3f lit far, %.3f near"), Use, Hour, Share, Near));
				}
			}
		}
		TestEqual(TEXT("as many lit as near, of each use at each hour"), Wrong, 0);
		const FVector3f Shop = Far::LiteWindowLight(Windows::Home, 1037.0f, 0.4f, 0, 0, 0, 100.0f);
		TestTrue(TEXT("a shop's front low on it, by its hours"), Shop.X == Windows::Shop && Shop.Z == 1037.0f);
		TestEqual(TEXT("a home where it says nothing"), Far::LiteWindowLight(0.0f, 0.0f, 0.4f, 0, 0, 3, 1200.0f).X, Windows::Home);

		// The light instance: the master, its facades off; drawing its windows by the code as it is now.
		const UMaterialInstance* Lite = LoadObject<UMaterialInstance>(nullptr, Far::LiteInstancePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		const UMaterial* Master = LoadObject<UMaterial>(nullptr, Far::MasterPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!TestNotNull(TEXT("the light instance"), Lite) || !TestNotNull(TEXT("the master"), Master))
		{
			return false;
		}
		bool bFacades = true;
		FGuid SwitchGuid;
		Lite->GetStaticSwitchParameterValue(FHashedMaterialParameterInfo(Far::Parameters::Facades), bFacades, SwitchGuid);
		TestTrue(TEXT("of the master, its facades off"), Lite->Parent == Master && !bFacades);
		FString Code;
		for (const UMaterialExpression* Expression : Master->GetExpressions())
		{
			if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression); Custom && Custom->Description == TEXT("Far light windows"))
			{
				Code = Custom->Code;
			}
		}
		TestEqual(TEXT("its windows by the code as it is now"), Code, Far::LiteWindowsCode());

		// The lights' master: each kind folded where its quality does not draw it, every kind drawn where it says nothing.
		const UMaterial* Lights = LoadObject<UMaterial>(nullptr, Far::LightsMasterPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!TestNotNull(TEXT("the lights' master"), Lights))
		{
			return false;
		}
		float Kinds = -1.0f;
		bool bFolded = false;
		for (const UMaterialExpression* Expression : Lights->GetExpressions())
		{
			if (const UMaterialExpressionScalarParameter* Scalar = Cast<UMaterialExpressionScalarParameter>(Expression); Scalar && Scalar->ParameterName == Far::Parameters::LightKinds)
			{
				Kinds = Scalar->DefaultValue;
			}
			if (const UMaterialExpressionCustom* Custom = Cast<UMaterialExpressionCustom>(Expression); Custom && Custom->Description == TEXT("Far light hidden"))
			{
				bFolded = Custom->Code.Contains(TEXT("Kinds")) && Custom->Inputs.ContainsByPredicate([](const FCustomInput& Input) { return Input.InputName == TEXT("Kind"); });
			}
		}
		TestEqual(TEXT("every kind where it says nothing"), Kinds, static_cast<float>(Far::LightKindsAt(Far::Quality::Full)));
		TestTrue(TEXT("folded by its kind"), bFolded);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFarMeasureTest, "DreamCity.Far.Measure.ItWeighsEachTurnAgainstHowMuchTheSameStateMoves",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityFarMeasureTest::RunTest(const FString& Parameters)
	{
		namespace Measure = DreamCity::Far::Measure;
		TestTrue(TEXT("A B, B A by turns"), Measure::Schedule(3) == TArray<int32>({ 0, 1, 1, 0, 0, 1 }));
		TestEqual(TEXT("the middle of an odd few"), Measure::Median({ 5.0, 1.0, 3.0 }), 3.0);
		TestEqual(TEXT("the middle of an even few"), Measure::Median({ 4.0, 1.0, 3.0, 2.0 }), 2.5);
		TestEqual(TEXT("a quarter in, between two"), Measure::Quantile({ 1.0, 2.0, 3.0, 4.0, 5.0 }, 0.25), 2.0);
		TestEqual(TEXT("ninety in a hundred, between two"), Measure::Quantile({ 0.0, 10.0 }, 0.9), 9.0);
		TestEqual(TEXT("the floor: how far the same moves, either way"), Measure::FloorOf(TArray<double>({ -0.02, 0.04, 0.01, -0.03 })), 0.025);

		const Measure::FVerdict Clear = Measure::VerdictOf(TArray<double>({ 0.31, 0.29, 0.30, 0.33, 0.28, 0.30, 0.32, 0.29 }), 0.03);
		TestTrue(TEXT("trusted: steady, over twice the floor"), Clear.bTrusted && !Clear.bBelowFloor && FMath::IsNearlyEqual(Clear.Cost, 0.30, 0.005));
		const Measure::FVerdict Small = Measure::VerdictOf(TArray<double>({ 0.01, 0.03, 0.02, 0.00, 0.02, 0.01, 0.03, 0.02 }), 0.03);
		TestTrue(TEXT("steady but under twice the floor: in the noise"), !Small.bTrusted && Small.bBelowFloor);
		const Measure::FVerdict Wild = Measure::VerdictOf(TArray<double>({ -2.0, 2.2, 0.0, 3.4, -1.0, 1.5, 0.4, -0.8 }), 0.03);
		TestTrue(TEXT("unsteady: neither"), !Wild.bTrusted && !Wild.bBelowFloor && Wild.Spread >= Measure::MostSpread);

		Measure::FPlan Plan;
		FString Error;
		const bool bRead = Measure::ParsePlan(TEXT(
			"# Island\n"
			"place far -100000 -60000 15000 -7 31 50\n"
			"place mid -50000 -30000 8000 -8 31   # field of view as the game's\n"
			"hour 12 21\n"
			"compare traffic : DreamCity.Far.Traffic 0 | DreamCity.Far.Traffic 1\n"
			"compare quality : DreamCity.Far.Quality 1, DreamCity.Far.Lights 1 | DreamCity.Far.Quality 2\n"
			"rounds 6\n"
			"settle 30\n"), Plan, Error);
		TestTrue(TEXT("a plan read: ") + Error, bRead);
		TestTrue(TEXT("its places"), Plan.Places.Num() == 2 && Plan.Places[0].Fov == 50.0f && Plan.Places[1].Fov == 90.0f
			&& Plan.Places[0].Location == FVector(-100000.0, -60000.0, 15000.0) && Plan.Places[1].Rotation == FRotator(-8.0, 31.0, 0.0));
		TestTrue(TEXT("its hours and turns"), Plan.Hours == TArray<float>({ 12.0f, 21.0f }) && Plan.Rounds == 6 && Plan.Settle == 30.0 && Plan.Frames == 120);
		TestTrue(TEXT("its comparisons, each state's commands"), Plan.Compares.Num() == 2 && Plan.Compares[1].Name == TEXT("quality")
			&& Plan.Compares[1].A == TArray<FString>({ TEXT("DreamCity.Far.Quality 1"), TEXT("DreamCity.Far.Lights 1") }) && Plan.Compares[1].B == TArray<FString>({ TEXT("DreamCity.Far.Quality 2") }));
		TestFalse(TEXT("a place short of its yaw"), Measure::ParsePlan(TEXT("place a 0 0 0 0\ncompare x : a | b\n"), Plan, Error));
		TestFalse(TEXT("a comparison of no states"), Measure::ParsePlan(TEXT("place a 0 0 0 0 0\ncompare x a b\n"), Plan, Error));
		TestFalse(TEXT("nothing to compare"), Measure::ParsePlan(TEXT("place a 0 0 0 0 0\n"), Plan, Error));

		// The budgets of distant-v1 10.2.
		const Far::FFarBudget Light = Far::BudgetOf(1);
		const Far::FFarBudget Full = Far::BudgetOf(2);
		TestTrue(TEXT("light: 1 ms, 2.5 ms, 30 MB"), Light.CityMs == 1.0 && Light.OutsideMs == 2.5 && Light.Bytes == 30 * 1024 * 1024);
		TestTrue(TEXT("full: 1.5 ms, 3.5 ms, 100 MB"), Full.CityMs == 1.5 && Full.OutsideMs == 3.5 && Full.Bytes == 100 * 1024 * 1024);
		TestTrue(TEXT("each a fifth of a millisecond of its game thread; none at none"), Full.GameThreadMs == 0.2 && Far::BudgetOf(0).CityMs == 0.0);
		const Far::FFarBudget Graded = Far::BudgetOf(3);
		TestTrue(TEXT("graded as full: its grades not made yet"), Graded.CityMs == Full.CityMs && Graded.OutsideMs == Full.OutsideMs && Graded.Bytes == Full.Bytes
			&& Far::FacadesAt(3) && Far::TrafficAt(3) && Far::LightKindsAt(3) == Far::LightKindsAt(2));
		return true;
	}
}

#endif
