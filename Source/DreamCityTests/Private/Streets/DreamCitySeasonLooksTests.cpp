// Copyright DreamMoon. All Rights Reserved.

// The library's kinds of plant, one table for the materials the kits' commandlet makes and for what draws the season at run
// time, and the season's sums as the season's function works them out (DreamCityWeather.h, DreamCity::Season).

#include "DreamCityWeather.h"
#include "Materials/MaterialInstance.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonLooksTableTest, "DreamCity.Season.TheLibrarysKindsAreOneTableByName",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonLooksTableTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Season;
	TestEqual(TEXT("four kinds"), Looks().Num(), 4);
	for (const TCHAR* Name : { TEXT("Deciduous"), TEXT("Gold"), TEXT("Evergreen"), TEXT("Grass") })
	{
		const FDreamCitySeasonLook* Look = Find(Name);
		TestTrue(FString::Printf(TEXT("%s, its leaves a green of their own"), Name), Look && !Look->LeafColour.Equals(FLinearColor::White) && Look->LeafColour.G > Look->LeafColour.R);
	}
	TestTrue(TEXT("found as names are compared"), Find(TEXT("deciduous")) && Find(TEXT("deciduous")) == Find(TEXT("Deciduous")));
	TestNull(TEXT("and none of a name it has not"), Find(TEXT("Oak")));

	// The library's instances take the table's own.
	const FDreamCitySeasonLook* Deciduous = Find(TEXT("Deciduous"));
	const FDreamCitySeasonLook* Evergreen = Find(TEXT("Evergreen"));
	const UMaterialInstance* Leaves = LoadObject<UMaterialInstance>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_Leaves.MI_Leaves"));
	const UMaterialInstance* Hedge = LoadObject<UMaterialInstance>(nullptr, TEXT("/DreamCity/Kits/Materials/MI_Hedge.MI_Hedge"));
	FLinearColor Tint;
	TestTrue(TEXT("the street tree's crown in autumn as Deciduous is"), Deciduous && Leaves && Leaves->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("AutumnTint")), Tint)
		&& Tint.Equals(Deciduous->AutumnTint, 1e-4f));
	TestTrue(TEXT("a hedge in winter as Evergreen is"), Evergreen && Hedge && Hedge->GetVectorParameterValue(FHashedMaterialParameterInfo(TEXT("WinterTint")), Tint)
		&& Tint.Equals(Evergreen->WinterTint, 1e-4f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonSumsTest, "DreamCity.Season.TheSeasonsSumsAreTheFunctionsLineForLine",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonSumsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Season;
	// Each season held over the middle half of it, exactly.
	for (int32 Season = 0; Season < 4; ++Season)
	{
		for (const float Off : { -0.24f, 0.0f, 0.24f })
		{
			const float S = FMath::Fmod(Season + Off + 4.0f, 4.0f);
			const FVector4f W = Weights(S);
			const float Mine = Season == 0 ? W.X : (Season == 1 ? W.Y : (Season == 2 ? W.Z : W.W));
			TestEqual(FString::Printf(TEXT("season %d held at %.2f"), Season, S), Mine, 1.0f);
		}
	}
	// Together 1 at every season.
	bool bOne = true;
	for (int32 Step = 0; Step < 400; ++Step)
	{
		const FVector4f W = Weights(Step * 0.01f);
		bOne &= FMath::IsNearlyEqual(W.X + W.Y + W.Z + W.W, 1.0f, 1e-5f);
	}
	TestTrue(TEXT("the weights together 1"), bOne);
	// As the function's smoothstep(0.25, 0.75, ...) gives, worked by hand: 0.6 into a season, 0.784 of the next.
	const FVector4f Turning = Weights(1.6f);
	TestTrue(TEXT("summer into autumn at 1.6"), FMath::IsNearlyEqual(Turning.Y, 0.216f, 1e-4f) && FMath::IsNearlyEqual(Turning.Z, 0.784f, 1e-4f) && Turning.X == 0.0f && Turning.W == 0.0f);
	const FVector4f Round = Weights(3.6f);
	TestTrue(TEXT("winter into spring at 3.6, round the year"), FMath::IsNearlyEqual(Round.W, 0.216f, 1e-4f) && FMath::IsNearlyEqual(Round.X, 0.784f, 1e-4f));

	const FDreamCitySeasonLook& Deciduous = *Find(TEXT("Deciduous"));
	const FDreamCitySeasonLook& Gold = *Find(TEXT("Gold"));
	TestEqual(TEXT("a piece of no random at the world's season"), At(1.0f, Deciduous, 0.0f, 0.0f), 1.0f);
	TestEqual(TEXT("a gold piece a little before, round past spring"), At(3.95f, Gold, 1.0f, 0.0f), 0.0f, 1e-5f);
	TestTrue(TEXT("its colour as it is in summer"), TintAt(Deciduous, 1.0f).Equals(FLinearColor::White));
	TestTrue(TEXT("its autumn tint in autumn"), TintAt(Deciduous, 2.0f).Equals(Deciduous.AutumnTint));
	TestEqual(TEXT("most of its leaves kept in autumn"), LeavesAt(Deciduous, 2.0f), 0.85f);
	TestEqual(TEXT("none in winter"), LeavesAt(Deciduous, 3.0f), 0.0f);
	// Its leaves fall as they go: none in summer, many as autumn turns to winter, none as they come again in spring.
	TestEqual(TEXT("none falling in summer"), FallingAt(Deciduous, 1.0f), 0.0f);
	TestTrue(FString::Printf(TEXT("falling as autumn turns to winter (%.2f a season)"), FallingAt(Deciduous, 2.5f)), FallingAt(Deciduous, 2.5f) > 1.0f);
	TestEqual(TEXT("none falling as they come again"), FallingAt(Deciduous, 3.5f), 0.0f);
	bool bKept = true;
	for (int32 Step = 0; Step < 40; ++Step)
	{
		bKept &= FallingAt(*Find(TEXT("Evergreen")), Step * 0.1f) == 0.0f;
	}
	TestTrue(TEXT("an evergreen's never falling"), bKept);
	return true;
}

#endif
