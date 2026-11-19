// Copyright DreamMoon. All Rights Reserved.

// The fallen leaves near the view (DreamCityLeaves.h): how fast a tree's leaves fall and in what colour, which trees' fall,
// the window of the ground's maps its leaves lie by, and how many of each the effects' quality and the console make.

#include "DreamCityLeaves.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLeavesTestsPrivate
{
	FDreamCityLeafTree TreeOfKind(const TCHAR* Kind, const FVector& Root = FVector::ZeroVector)
	{
		FDreamCityLeafTree Tree;
		Tree.Root = Root;
		Tree.Look = DreamCity::Season::Find(Kind);
		Tree.Random = 0.5f;
		return Tree;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesFallRateTest, "DreamCity.Leaves.ATreesLeavesFallAsFastAsItsKindLosesThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesFallRateTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	using DreamCityLeavesTestsPrivate::TreeOfKind;
	const FDreamCityLeafTree Tree = TreeOfKind(TEXT("Deciduous"));
	const FDreamCityLeafTree Hedge = TreeOfKind(TEXT("Evergreen"));
	if (!TestNotNull(TEXT("the library's street tree"), Tree.Look) || !TestNotNull(TEXT("and its hedge"), Hedge.Look))
	{
		return false;
	}
	constexpr float Rate = 3.0f;
	TestEqual(TEXT("none in the middle of summer"), FallRate(Tree, 1.0f, 0.0f, Rate), 0.0f);
	TestEqual(TEXT("none in the middle of winter, the crown bare"), FallRate(Tree, 3.0f, 0.0f, Rate), 0.0f);

	// All through the autumn: in its middle, where its crown neither thins nor fills, half of LeafRate times the leaves it still
	// has and how much of its crown it loses by winter; more where it thins fastest; never more than LeafRate; an evergreen's
	// never.
	const float MidAutumn = 2.0f - Tree.Look->Shift;
	const float Steady = Rate * 0.5f * Tree.Look->AutumnLeaves * (Tree.Look->AutumnLeaves - Tree.Look->WinterLeaves) * Tree.Look->Seasoned;
	TestTrue(FString::Printf(TEXT("in the middle of autumn %.3f a second, of %.3f"), FallRate(Tree, MidAutumn, 0.0f, Rate), Steady),
		Steady > 0.0f && FMath::IsNearlyEqual(FallRate(Tree, MidAutumn, 0.0f, Rate), Steady, 1e-4f));
	TestTrue(TEXT("more as it thins fastest"), FallRate(Tree, MidAutumn + 0.5f, 0.0f, Rate) > FallRate(Tree, MidAutumn, 0.0f, Rate));
	TestTrue(TEXT("from the start of autumn"), FallRate(Tree, MidAutumn - 0.6f, 0.0f, Rate) > 0.0f && FallRate(Tree, MidAutumn - 0.8f, 0.0f, Rate) == 0.0f);
	float Fastest = 0.0f;
	float HedgeFastest = 0.0f;
	for (int32 Step = 0; Step < 400; ++Step)
	{
		const float Season = Step * 0.01f;
		Fastest = FMath::Max(Fastest, FallRate(Tree, Season, 0.0f, Rate));
		HedgeFastest = FMath::Max(HedgeFastest, FallRate(Hedge, Season, 0.0f, Rate));
	}
	TestTrue(TEXT("never more than LeafRate"), Fastest <= Rate * Tree.Look->Seasoned + 1e-4f);
	TestEqual(TEXT("an evergreen keeps its leaves"), HedgeFastest, 0.0f);

	// The wind adds half again for every 5 m/s, cm/s.
	const float Still = FallRate(Tree, 2.5f, 0.0f, Rate);
	TestTrue(TEXT("between autumn and winter they fall"), Still > 0.0f);
	TestTrue(TEXT("twice as many in a wind of 5 m/s"), FMath::IsNearlyEqual(FallRate(Tree, 2.5f, 500.0f, Rate), 2.0f * Still, 1e-4f));
	TestTrue(TEXT("three times in 10 m/s"), FMath::IsNearlyEqual(FallRate(Tree, 2.5f, 1000.0f, Rate), 3.0f * Still, 1e-4f));
	TestEqual(TEXT("none at a rate of none"), FallRate(Tree, 2.5f, 500.0f, 0.0f), 0.0f);
	TestEqual(TEXT("none of a tree of no kind"), FallRate(FDreamCityLeafTree(), 2.5f, 0.0f, Rate), 0.0f);

	// A tree's own random turns it earlier or later among its kind's.
	FDreamCityLeafTree Early = Tree;
	Early.Random = 0.99f;
	FDreamCityLeafTree Late = Tree;
	Late.Random = 0.01f;
	TestTrue(TEXT("a tree turning early loses its leaves before one turning late"), FallRate(Early, 2.2f, 0.0f, Rate) > FallRate(Late, 2.2f, 0.0f, Rate));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesColourTest, "DreamCity.Leaves.ATreesLeavesFallInItsCrownsColour",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesColourTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	const FDreamCityLeafTree Tree = DreamCityLeavesTestsPrivate::TreeOfKind(TEXT("Deciduous"));
	if (!TestNotNull(TEXT("the library's street tree"), Tree.Look))
	{
		return false;
	}
	// Its kind's leaves' own colour times its tint at its own season, as the season's function draws the crown.
	for (const float Season : { 1.0f, 2.0f, 2.37f, 2.5f })
	{
		const float S = DreamCity::Season::At(Season, *Tree.Look, Tree.Random);
		const FLinearColor Expected = Tree.Look->LeafColour * DreamCity::Season::TintAt(*Tree.Look, S);
		const FLinearColor Colour = LeafColour(Tree, Season);
		TestTrue(FString::Printf(TEXT("at %.2f"), Season), FMath::IsNearlyEqual(Colour.R, Expected.R, 1e-5f) && FMath::IsNearlyEqual(Colour.G, Expected.G, 1e-5f)
			&& FMath::IsNearlyEqual(Colour.B, Expected.B, 1e-5f) && Colour.A == 1.0f);
	}
	TestTrue(TEXT("in autumn redder than in summer"), LeafColour(Tree, 2.0f).R / LeafColour(Tree, 2.0f).G > LeafColour(Tree, 1.0f).R / LeafColour(Tree, 1.0f).G);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesPickTest, "DreamCity.Leaves.TheNearestTreesWhoseLeavesFallBeforeTheViewFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesPickTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	using DreamCityLeavesTestsPrivate::TreeOfKind;
	// Looking along X from the origin: a tree whose leaves stay nearest of all, two before it, one just behind, one far behind,
	// one out of reach.
	const TArray<FDreamCityLeafTree> Trees = {
		TreeOfKind(TEXT("Deciduous"), FVector(100.0, 0.0, 0.0)),
		TreeOfKind(TEXT("Deciduous"), FVector(1200.0, 0.0, 0.0)),
		TreeOfKind(TEXT("Deciduous"), FVector(-300.0, 0.0, 0.0)),
		TreeOfKind(TEXT("Deciduous"), FVector(-2000.0, 0.0, 0.0)),
		TreeOfKind(TEXT("Deciduous"), FVector(0.0, 600.0, 900.0)),
		TreeOfKind(TEXT("Deciduous"), FVector(5000.0, 0.0, 0.0)),
	};
	const TArray<float> Rates = { 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f };
	const FVector Facing(1.0, 0.0, 0.0);
	TestTrue(TEXT("the nearest of those whose leaves fall, across the ground, before the view or just behind it first"),
		Pick(Trees, Rates, FVector::ZeroVector, Facing, 3, 4000.0, 1000.0) == TArray<int32>({ 2, 4, 1 }));
	TestTrue(TEXT("then those farther behind it"), Pick(Trees, Rates, FVector::ZeroVector, Facing, 8, 4000.0, 1000.0) == TArray<int32>({ 2, 4, 1, 3 }));
	TestTrue(TEXT("looking no way, nearest first"), Pick(Trees, Rates, FVector::ZeroVector, FVector::ZeroVector, 8, 4000.0, 1000.0) == TArray<int32>({ 2, 4, 1, 3 }));
	TestEqual(TEXT("none where none fall: summer takes no place"), Pick(Trees, TArray<float>({ 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f }), FVector::ZeroVector, Facing, 8, 4000.0, 1000.0).Num(), 0);
	TestEqual(TEXT("none for a count of none"), Pick(Trees, Rates, FVector::ZeroVector, Facing, 0, 4000.0, 1000.0).Num(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesWindowTest, "DreamCity.Leaves.TheGroundsMapsAreReadRoundTheNearestCornerAndSayWhereLeavesGather",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesWindowTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	using DreamCity::GroundLeaves::CellSize;
	using DreamCity::GroundLeaves::Pixels;
	using DreamCity::GroundLeaves::PixelSize;
	TestTrue(TEXT("round the origin"), WindowOf(FVector(100.0, -100.0, 500.0)) == FIntPoint(-1, -1));
	TestTrue(TEXT("round the corner of (1, -1)"), WindowOf(FVector(7000.0, -7000.0, 0.0)) == FIntPoint(0, -2));
	// Wherever the view is, the ground within half a cell of it every way is in its window.
	bool bWithin = true;
	for (int32 Step = 0; Step < 200; ++Step)
	{
		const FVector View(Step * 271.3 - 20000.0, 9000.0 - Step * 157.9, 0.0);
		const FIntPoint Cell = WindowOf(View);
		const FVector2D Min = FVector2D(Cell) * CellSize;
		const FVector2D Max = Min + FVector2D(2.0 * CellSize);
		bWithin &= View.X - CellSize / 2 >= Min.X && View.Y - CellSize / 2 >= Min.Y && View.X + CellSize / 2 <= Max.X && View.Y + CellSize / 2 <= Max.Y;
	}
	TestTrue(TEXT("half a cell round the view always in it"), bWithin);

	// How many gather and how high the ground is at a point, of its cell's map.
	FDreamCityGroundLeavesMap Map;
	Map.Cell = FIntPoint(-1, 0);
	Map.Base = 100.0f;
	Map.Step = 0.1f;
	Map.Heights.Init(0, Pixels * Pixels);
	Map.Litter.Init(0, Pixels * Pixels);
	Map.Heights[5 * Pixels + 3] = 150;
	Map.Litter[5 * Pixels + 3] = 255;
	TMap<FIntPoint, FDreamCityGroundLeavesMap> Maps;
	Maps.Add(Map.Cell, Map);
	float Gathering = -1.0f;
	float Height = -1.0f;
	const FVector2D Pixel = FVector2D(-CellSize + 3.5 * PixelSize, 5.5 * PixelSize);
	TestTrue(TEXT("a point of a cell with a map"), GroundAt(Maps, Pixel, Gathering, Height));
	TestEqual(TEXT("as many as gather on its pixel"), Gathering, 2.0f);
	TestEqual(TEXT("as high as it is"), Height, 115.0f);
	TestTrue(TEXT("a pixel next to it gathers none"), GroundAt(Maps, Pixel + FVector2D(PixelSize, 0.0), Gathering, Height) && Gathering == 0.0f);
	TestFalse(TEXT("none in a cell with no map"), GroundAt(Maps, FVector2D(100.0, 100.0), Gathering, Height));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesTreeOfTest, "DreamCity.Leaves.ATreePointsKindAndRandom",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesTreeOfTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	const FDreamCityLeafTree Hedge = TreeOf(FVector(1.0, 2.0, 3.0), FVector2D(300.0, 200.0), TEXT("Evergreen"), 0x0123456789ABCDEFull);
	TestTrue(TEXT("its kind's look"), Hedge.Look == DreamCity::Season::Find(TEXT("Evergreen")));
	TestEqual(TEXT("where it stands"), Hedge.Root, FVector(1.0, 2.0, 3.0));
	TestTrue(TEXT("its crown"), Hedge.Crown == FVector2D(300.0, 200.0));
	TestTrue(TEXT("a kind the library has none of, Deciduous"), TreeOf(FVector::ZeroVector, FVector2D(1.0, 1.0), TEXT("Oak"), 7).Look == DreamCity::Season::Find(TEXT("Deciduous")));
	TestTrue(TEXT("no kind, Deciduous"), TreeOf(FVector::ZeroVector, FVector2D(1.0, 1.0), NAME_None, 7).Look == DreamCity::Season::Find(TEXT("Deciduous")));
	TestTrue(TEXT("no crown, a street tree's"), TreeOf(FVector::ZeroVector, FVector2D::ZeroVector, NAME_None, 7).Crown == FDreamCityLeafTree().Crown);
	// Its random its identity's, the same each time, between 0 and 1 and never 0.
	bool bBetween = true;
	TSet<float> Randoms;
	for (uint64 Identity = 1; Identity < 200; ++Identity)
	{
		const uint64 Hash = Identity * 0x9E3779B97F4A7C15ull;
		const float Random = TreeOf(FVector::ZeroVector, FVector2D::ZeroVector, NAME_None, Hash).Random;
		bBetween &= Random > 0.0f && Random < 1.0f && Random == TreeOf(FVector::ZeroVector, FVector2D::ZeroVector, NAME_None, Hash).Random;
		Randoms.Add(Random);
	}
	TestTrue(TEXT("between 0 and 1, the same each time"), bBetween);
	TestTrue(TEXT("one of its own"), Randoms.Num() > 190);
	TestTrue(TEXT("never 0"), TreeOf(FVector::ZeroVector, FVector2D::ZeroVector, NAME_None, 0).Random > 0.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesCountsTest, "DreamCity.Leaves.HowManyAsTheComponentAndTheConsoleSay",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesCountsTest::RunTest(const FString& Parameters)
{
	IConsoleVariable* Trees = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Trees"));
	IConsoleVariable* Stir = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Stir"));
	if (!TestNotNull(TEXT("the console's trees"), Trees) || !TestNotNull(TEXT("and its stirring"), Stir))
	{
		return false;
	}
	TestNull(TEXT("no leaves lie on the ground of their own: the ground's material draws them"), IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Ground")));
	const int32 TreesWas = Trees->GetInt();
	const int32 StirWas = Stir->GetInt();
	Trees->Set(-1, ECVF_SetByCode);
	Stir->Set(-1, ECVF_SetByCode);
	UDreamCityLeavesComponent* Leaves = NewObject<UDreamCityLeavesComponent>();
	TestTrue(TEXT("by default the effects' quality's"), Leaves->TreesNow() >= 4 && Leaves->TreesNow() <= 24 && Leaves->StirRadiusNow() >= 1500.0f);
	Leaves->MaxTrees = 5;
	Leaves->StirPlaces = 3;
	Leaves->StirLeavesAtOnce = 7;
	Leaves->StirRadius = 900.0f;
	TestEqual(TEXT("its own trees"), Leaves->TreesNow(), 5);
	TestEqual(TEXT("its own places"), Leaves->StirPlacesNow(), 3);
	TestEqual(TEXT("its own leaves a place"), Leaves->StirLeavesNow(), 7);
	TestEqual(TEXT("its own radius"), Leaves->StirRadiusNow(), 900.0f);
	Leaves->MaxTrees = 40;
	TestEqual(TEXT("32 trees at most"), Leaves->TreesNow(), 32);
	Trees->Set(0, ECVF_SetByCode);
	Stir->Set(12, ECVF_SetByCode);
	TestEqual(TEXT("the console's over its own: none"), Leaves->TreesNow(), 0);
	TestEqual(TEXT("the console's places over its own"), Leaves->StirPlacesNow(), 12);
	Trees->Set(TreesWas, ECVF_SetByCode);
	Stir->Set(StirWas, ECVF_SetByCode);
	// A whirlwind's leaves: its own budget, as the effects' quality says, or the console, 128 at most.
	IConsoleVariable* WhirlLeaves = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Stir.WhirlLeaves"));
	IConsoleVariable* Quality = IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"));
	if (TestNotNull(TEXT("the console's whirlwind leaves"), WhirlLeaves) && TestNotNull(TEXT("and the effects' quality"), Quality))
	{
		const int32 WhirlWas = WhirlLeaves->GetInt();
		const int32 QualityWas = Quality->GetInt();
		WhirlLeaves->Set(-1, ECVF_SetByCode);
		const int32 ByQuality[] = {0, 40, 80, 120, 120};
		for (int32 Level = 0; Level <= 4; ++Level)
		{
			Quality->Set(Level, ECVF_SetByCode);
			TestEqual(FString::Printf(TEXT("a whirlwind's leaves at the effects' quality %d"), Level), Leaves->WhirlLeavesNow(), ByQuality[Level]);
		}
		WhirlLeaves->Set(64, ECVF_SetByCode);
		TestEqual(TEXT("the console's over the quality's"), Leaves->WhirlLeavesNow(), 64);
		WhirlLeaves->Set(500, ECVF_SetByCode);
		TestEqual(TEXT("128 at most, what its system holds"), Leaves->WhirlLeavesNow(), 128);
		WhirlLeaves->Set(WhirlWas, ECVF_SetByCode);
		Quality->Set(QualityWas, ECVF_SetByCode);
	}
	TestEqual(TEXT("no trees falling before it is drawn"), Leaves->TreesFalling(), 0);
	TestEqual(TEXT("nothing stirring"), Leaves->Stirring(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesGustTest, "DreamCity.Leaves.Stir.AGustsFrontSweepsTheViewsGroundWithTheWindUntilTheGustFalls",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesGustTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	const FStirRules Rules;
	// A view at the origin looking along x, 45 degrees either side.
	FStirView View;
	View.Facing = FVector2D(1.0, 0.0);
	View.HalfAngle = 45.0f;
	TestTrue(TEXT("10 m ahead is in its ground"), InView(FVector2D(1000.0, 0.0), View, Rules, true));
	TestFalse(TEXT("3 m ahead is too near for it"), InView(FVector2D(300.0, 0.0), View, Rules, true));
	TestTrue(TEXT("but in its sight"), InView(FVector2D(300.0, 0.0), View, Rules, false));
	TestFalse(TEXT("30 m ahead is too far for it"), InView(FVector2D(3000.0, 0.0), View, Rules, true));
	TestFalse(TEXT("behind it, none"), InView(FVector2D(-1000.0, 0.0), View, Rules, true));
	TestFalse(TEXT("60 degrees aside, none"), InView(FVector2D(500.0, 866.0), View, Rules, false));

	// The wind blowing at the view, 6 m/s: the front starts 3 m upwind of the far edge of its ground and ends at its near edge,
	// 5 m ahead at 45 degrees.
	FGustFront Front = StartFront(View, FVector2D(-600.0, 0.0), Rules);
	TestTrue(TEXT("a front going"), Front.bOn);
	TestTrue(FString::Printf(TEXT("from upwind of the view's ground (%.0f)"), Front.Travelled), FMath::IsNearlyEqual(Front.Travelled, -2800.0, 1.0));
	TestTrue(FString::Printf(TEXT("to its near edge (%.0f)"), Front.Ends), FMath::IsNearlyEqual(Front.Ends, -500.0 * FMath::Cos(UE_PI / 4.0), 1.0));
	// The wind blowing the way it looks: it starts beside the view, nothing wasted behind it.
	const FGustFront Away = StartFront(View, FVector2D(600.0, 0.0), Rules);
	TestTrue(FString::Printf(TEXT("from beside the view looking downwind (%.0f)"), Away.Travelled), FMath::IsNearlyEqual(Away.Travelled, 500.0 * FMath::Cos(UE_PI / 4.0) - 300.0, 1.0));

	// It goes with the wind, a row of places every FrontStep, each in the view's ground; and stops as the gust falls.
	FRandomStream Random(7);
	int32 Rows = 0;
	int32 Places = 0;
	int32 Outside = 0;
	double Last = Front.Travelled;
	while (Front.bOn)
	{
		const double From = AdvanceFront(Front, 0.8f, 600.0f, 0.1f, Rules);
		TestTrue(TEXT("on at the wind's speed"), FMath::IsNearlyEqual(Front.Travelled - From, 60.0, 0.01) || !Front.bOn);
		const TArray<FVector2D> Placed = FrontPlaces(Front, From, Front.Travelled, View, Rules, Random);
		Rows += Placed.IsEmpty() ? 0 : 1;
		Places += Placed.Num();
		for (const FVector2D& Each : Placed)
		{
			Outside += InView(Each, View, Rules, true) ? 0 : 1;
		}
		Last = Front.Travelled;
	}
	TestTrue(FString::Printf(TEXT("rows across its ground (%d), %d places"), Rows, Places), Rows >= 7 && Places >= 20);
	TestEqual(TEXT("none outside the view"), Outside, 0);
	TestTrue(TEXT("done at its end"), FMath::IsNearlyEqual(Last, Front.Ends, 0.01));
	FGustFront Falls = StartFront(View, FVector2D(-600.0, 0.0), Rules);
	const double Before = Falls.Travelled;
	AdvanceFront(Falls, 0.3f, 600.0f, 0.1f, Rules);
	TestTrue(TEXT("stopped for good as the gust falls under the threshold"), !Falls.bOn && Falls.Travelled == Before);
	FGustFront Slow = StartFront(View, FVector2D(-600.0, 0.0), Rules);
	AdvanceFront(Slow, 0.9f, 200.0f, 0.1f, Rules);
	TestFalse(TEXT("and as the wind slows under its least"), Slow.bOn);
	// Outside the view too, as many of them as FrontOutside says.
	FStirRules Wide = Rules;
	Wide.FrontOutside = 1.0f;
	const FGustFront Round = StartFront(View, FVector2D(-600.0, 0.0), Wide);
	int32 Behind = 0;
	for (const FVector2D& Each : FrontPlaces(Round, Round.Travelled, Round.Ends, View, Wide, Random))
	{
		Behind += Each.X < 0.0 ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("with FrontOutside 1, behind the view too (%d)"), Behind), Behind > 0);
	// Paced as the budget's places come free again: 16 places in the air 3 s, a second's sweep stirs 5 or 6 of what it
	// crosses, the nearest first; the part of a place due carried on, what finds no place let go.
	const TArray<FVector2D> Crossed = { FVector2D(2000.0, 0.0), FVector2D(800.0, 100.0), FVector2D(1500.0, -200.0), FVector2D(600.0, 0.0) };
	float Carry = 0.0f;
	int32 Paced = 0;
	TArray<int32> First;
	for (int32 Step = 0; Step < 10; ++Step)
	{
		const TArray<int32> Kept = PaceFront(Crossed, View, 16, 3.0, 0.1f, Carry);
		Paced += Kept.Num();
		First = First.IsEmpty() ? Kept : First;
	}
	TestTrue(FString::Printf(TEXT("5 or 6 places a second (%d)"), Paced), Paced == 5 || Paced == 6);
	TestTrue(TEXT("the nearest first"), !First.IsEmpty() && First[0] == 3);
	// Steps crossing no row hand their share on to the next: half a second's, 2 places, then a row of four takes them.
	Carry = 0.0f;
	for (int32 Step = 0; Step < 4; ++Step)
	{
		PaceFront({}, View, 16, 3.0, 0.1f, Carry);
	}
	TestEqual(TEXT("a row after empty steps takes their share"), PaceFront(Crossed, View, 16, 3.0, 0.1f, Carry).Num(), 2);
	Carry = 0.0f;
	TestTrue(TEXT("none with no budget"), PaceFront(Crossed, View, 0, 3.0, 1.0f, Carry).IsEmpty());
	// The console's over the rules.
	IConsoleVariable* Threshold = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Stir.GustThreshold"));
	if (TestNotNull(TEXT("the threshold on the console"), Threshold))
	{
		const float Was = Threshold->GetFloat();
		Threshold->Set(0.2f, ECVF_SetByCode);
		TestEqual(TEXT("the console's threshold"), StirRulesNow().GustThreshold, 0.2f);
		Threshold->Set(Was, ECVF_SetByCode);
	}
	TestEqual(TEXT("the speeds as people say them on the console, the rules in cm/s"), FStirRules().VehicleMinSpeed, 1500.0f / 3.6f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesWhirlTest, "DreamCity.Leaves.Stir.AWhirlwindRisesNowAndThenWhereTheWindBlowsHardAtAnOpenPlace",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesWhirlTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	FStirRules Rules;
	// Half a minute a minute, a step of a tenth of a second: a chance of 1 in 1200 or so.
	const double Chance = 1.0 - FMath::Exp(-0.5 / 60.0 * 0.1);
	TestTrue(TEXT("under its chance, one"), WhirlDue(600.0f, 0.1f, static_cast<float>(Chance * 0.9), Rules));
	TestFalse(TEXT("over it, none"), WhirlDue(600.0f, 0.1f, static_cast<float>(Chance * 1.1), Rules));
	TestFalse(TEXT("none where the wind is under 5 m/s"), WhirlDue(400.0f, 0.1f, 0.0f, Rules));
	// About as many as it says over a long while.
	FRandomStream Random(11);
	int32 Rose = 0;
	for (int32 Step = 0; Step < 600 * 100; ++Step)
	{
		Rose += WhirlDue(600.0f, 0.1f, Random.FRand(), Rules) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("about 50 in 100 minutes (%d)"), Rose), Rose >= 30 && Rose <= 72);
	Rules.bWhirl = false;
	TestFalse(TEXT("none once the console turns them off"), WhirlDue(600.0f, 0.1f, 0.0f, Rules));
	TestTrue(TEXT("open: six of eight ways clear"), IsOpen({ true, true, false, true, true, false, true, true }));
	TestFalse(TEXT("shut: five of eight"), IsOpen({ true, false, false, true, true, false, true, true }));
	TestFalse(TEXT("no rays, no place"), IsOpen({}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesLetStirTest, "DreamCity.Leaves.Stir.APlaceAVehicleAndAPersonStirAgainOnlyAfterTheirCooldowns",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesLetStirTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	const FStirRules Rules;
	FDreamCityStir Gust;
	Gust.At = FVector(1000.0, 0.0, 0.0);
	Gust.Kind = EDreamCityStirKind::Gust;
	TArray<FStirred> Lately = { { FVector(1100.0, 0.0, 0.0), 0, EDreamCityStirKind::Gust, 10.0 } };
	TestFalse(TEXT("a place stirred within 2 s and 3 m"), LetStir(Gust, 11.5, Lately, Rules));
	TestTrue(TEXT("again after 2 s"), LetStir(Gust, 12.5, Lately, Rules));
	Gust.At = FVector(1500.0, 0.0, 0.0);
	TestTrue(TEXT("another place"), LetStir(Gust, 11.5, Lately, Rules));
	// A front's places 2.5 m apart hold back none of the same front's, but another's.
	Lately.Add({ FVector(1250.0, 0.0, 0.0), 5, EDreamCityStirKind::Gust, 11.4 });
	Gust.Key = 5;
	TestTrue(TEXT("a front's place beside another of its own"), LetStir(Gust, 11.5, Lately, Rules));
	Gust.Key = 6;
	TestFalse(TEXT("but not beside another front's"), LetStir(Gust, 11.5, Lately, Rules));
	Gust.Key = 0;

	FDreamCityStir Car;
	Car.At = FVector(1100.0, 0.0, 0.0);
	Car.Kind = EDreamCityStirKind::Vehicle;
	Car.Key = 7;
	Car.Velocity = FVector(300.0, 0.0, 0.0);
	TestFalse(TEXT("a vehicle slower than 15 km/h"), LetStir(Car, 11.5, Lately, Rules));
	Car.Velocity = FVector(1000.0, 0.0, 0.0);
	TestTrue(TEXT("a vehicle going by, where a gust stirred: a vehicle's is no place's"), LetStir(Car, 11.5, Lately, Rules));
	Lately.Add({ Car.At, Car.Key, EDreamCityStirKind::Vehicle, 11.5 });
	TestFalse(TEXT("the same vehicle within 0.5 s"), LetStir(Car, 11.8, Lately, Rules));
	TestTrue(TEXT("after it"), LetStir(Car, 12.1, Lately, Rules));
	FDreamCityStir Other = Car;
	Other.Key = 8;
	TestTrue(TEXT("another vehicle"), LetStir(Other, 11.8, Lately, Rules));

	FDreamCityStir Person;
	Person.Kind = EDreamCityStirKind::Person;
	Person.Key = 7;
	Lately.Add({ FVector::ZeroVector, 7, EDreamCityStirKind::Person, 11.5 });
	TestFalse(TEXT("the same person within a second"), LetStir(Person, 12.0, Lately, Rules));
	TestTrue(TEXT("after it"), LetStir(Person, 12.6, Lately, Rules));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesStirLeavesTest, "DreamCity.Leaves.Stir.AsManyAsGatherThereNoneUnderSnowTheFarthestLeftOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesStirLeavesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	const FStirRules Rules;
	FDreamCityStir Gust;
	Gust.Kind = EDreamCityStirKind::Gust;
	Gust.Strength = 1.0f;
	TestEqual(TEXT("a gust on a sidewalk in autumn: its leaves, the place's cap at most"), StirLeaves(Gust, 1.0f, 1.0f, 0.0f, 20, Rules), 20.0f);
	TestEqual(TEXT("half where half gather"), StirLeaves(Gust, 0.5f, 1.0f, 0.0f, 64, Rules), 15.0f);
	TestEqual(TEXT("none where none gather"), StirLeaves(Gust, 0.0f, 1.0f, 0.0f, 64, Rules), 0.0f);
	TestEqual(TEXT("none with no leaves lying"), StirLeaves(Gust, 1.0f, 0.0f, 0.0f, 64, Rules), 0.0f);
	TestEqual(TEXT("none under snow"), StirLeaves(Gust, 1.0f, 1.0f, 1.0f, 64, Rules), 0.0f);
	TestEqual(TEXT("none where no place is free"), StirLeaves(Gust, 1.0f, 1.0f, 0.0f, 0, Rules), 0.0f);
	FDreamCityStir Person;
	Person.Kind = EDreamCityStirKind::Person;
	TestEqual(TEXT("a person, a few"), StirLeaves(Person, 1.0f, 1.0f, 0.0f, 64, Rules), static_cast<float>(Rules.PersonLeaves));

	// Over the budget, the farthest left out; looking no way, every place in sight.
	const FStirView Round;
	const TArray<FVector> At = { FVector(900.0, 0.0, 0.0), FVector(100.0, 0.0, 0.0), FVector(2500.0, 0.0, 0.0), FVector(400.0, 0.0, 0.0) };
	TestTrue(TEXT("the nearest two of four"), WithinBudget(At, Round, Rules, 2) == TArray<int32>({ 1, 3 }));
	TestTrue(TEXT("all when there is room"), WithinBudget(At, Round, Rules, 9).Num() == 4);
	TestTrue(TEXT("none when there is none"), WithinBudget(At, Round, Rules, -1).IsEmpty());
	// Looking along -x, those in sight first: the far one ahead before the near ones behind.
	FStirView Ahead;
	Ahead.Facing = FVector2D(-1.0, 0.0);
	const TArray<FVector> Both = { FVector(300.0, 0.0, 0.0), FVector(-2000.0, 100.0, 0.0), FVector(200.0, 0.0, 0.0), FVector(-600.0, 0.0, 0.0) };
	TestTrue(TEXT("in sight first, the nearest first, then the rest"), RankStirs(Both, Ahead, Rules) == TArray<int32>({ 3, 1, 2, 0 }));
	TestTrue(TEXT("over the budget, those out of sight left out"), WithinBudget(Both, Ahead, Rules, 2) == TArray<int32>({ 3, 1 }));
	return true;
}

#endif
