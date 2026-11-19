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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLeavesWindowTest, "DreamCity.Leaves.TheGroundsWindowIsTheFourCellsRoundTheNearestCorner",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLeavesWindowTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Leaves;
	using DreamCity::GroundLeaves::CellSize;
	using DreamCity::GroundLeaves::Pixels;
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

	// Two of its four cells with maps, one more out of it.
	auto MapOf = [](const FIntPoint& Cell, const float Base, const uint16 Height, const uint8 Litter)
	{
		FDreamCityGroundLeavesMap Map;
		Map.Cell = Cell;
		Map.Base = Base;
		Map.Step = 0.1f;
		Map.Heights.Init(0, Pixels * Pixels);
		Map.Litter.Init(0, Pixels * Pixels);
		Map.Heights[5 * Pixels + 3] = Height;
		Map.Litter[5 * Pixels + 3] = Litter;
		Map.Litter[7] = 255;
		return Map;
	};
	const FDreamCityGroundLeavesMap Low = MapOf(FIntPoint(-1, -1), 100.0f, 0, 128);
	const FDreamCityGroundLeavesMap High = MapOf(FIntPoint(0, 0), 100.0f, 20000, 64);
	const FDreamCityGroundLeavesMap Away = MapOf(FIntPoint(3, 3), -5000.0f, 0, 255);
	const FWindow Window = MakeWindow(FIntPoint(-1, -1), { &High, &Away, &Low });
	if (!TestEqual(TEXT("a whole window of pixels"), Window.Heights.Num(), WindowPixels * WindowPixels) || !TestEqual(TEXT("of both"), Window.Litter.Num(), WindowPixels * WindowPixels))
	{
		return false;
	}
	TestEqual(TEXT("its heights from the lowest leaves gather at in it"), Window.Base, 100.0f);
	// The highest 20000 steps of 1 mm up: 2000 cm, less than 65535 mm, so its range is 65535 mm, a step of 1 mm.
	TestEqual(TEXT("a millimetre a step at the finest"), Window.Range, 6553.5f);
	TestEqual(TEXT("the first cell's pixel where it is"), static_cast<int32>(Window.Litter[5 * WindowPixels + 3]), 128 * 257);
	TestEqual(TEXT("at the lowest"), static_cast<int32>(Window.Heights[5 * WindowPixels + 3]), 0);
	const int32 InHigh = (Pixels + 5) * WindowPixels + Pixels + 3;
	TestEqual(TEXT("the last cell's where it is"), static_cast<int32>(Window.Litter[InHigh]), 64 * 257);
	TestEqual(TEXT("as high as it is"), static_cast<int32>(Window.Heights[InHigh]), 20000);
	TestEqual(TEXT("all leaves at 2 as 65535"), static_cast<int32>(Window.Litter[7]), 65535);
	TestEqual(TEXT("a cell with no map gathers none"), static_cast<int32>(Window.Litter[5 * WindowPixels + Pixels + 3]), 0);
	int32 Gathering = 0;
	for (const uint16 Litter : Window.Litter)
	{
		Gathering += Litter > 0 ? 1 : 0;
	}
	TestEqual(TEXT("the map out of the window left out"), Gathering, 4);
	TestFalse(TEXT("no maps, none"), MakeWindow(FIntPoint(4, 4), {}).Litter.ContainsByPredicate([](const uint16 Litter) { return Litter > 0; }));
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
	IConsoleVariable* Ground = IConsoleManager::Get().FindConsoleVariable(TEXT("DreamCity.Leaves.Ground"));
	if (!TestNotNull(TEXT("the console's trees"), Trees) || !TestNotNull(TEXT("and its ground"), Ground))
	{
		return false;
	}
	const int32 TreesWas = Trees->GetInt();
	const int32 GroundWas = Ground->GetInt();
	Trees->Set(-1, ECVF_SetByCode);
	Ground->Set(-1, ECVF_SetByCode);
	UDreamCityLeavesComponent* Leaves = NewObject<UDreamCityLeavesComponent>();
	TestTrue(TEXT("by default the effects' quality's"), Leaves->TreesNow() >= 4 && Leaves->TreesNow() <= 24 && Leaves->GroundRadiusNow() >= 1200.0f);
	Leaves->MaxTrees = 5;
	Leaves->GroundBudget = 300;
	Leaves->GroundRadius = 900.0f;
	TestEqual(TEXT("its own trees"), Leaves->TreesNow(), 5);
	TestEqual(TEXT("its own budget"), Leaves->GroundBudgetNow(), 300);
	TestEqual(TEXT("its own radius"), Leaves->GroundRadiusNow(), 900.0f);
	Leaves->MaxTrees = 40;
	TestEqual(TEXT("32 trees at most"), Leaves->TreesNow(), 32);
	Trees->Set(0, ECVF_SetByCode);
	Ground->Set(2500, ECVF_SetByCode);
	TestEqual(TEXT("the console's over its own: none"), Leaves->TreesNow(), 0);
	TestEqual(TEXT("the console's budget over its own"), Leaves->GroundBudgetNow(), 2500);
	Trees->Set(TreesWas, ECVF_SetByCode);
	Ground->Set(GroundWas, ECVF_SetByCode);
	TestEqual(TEXT("no trees falling before it is drawn"), Leaves->TreesFalling(), 0);
	TestEqual(TEXT("no leaves lying"), Leaves->GroundLying(), 0);
	return true;
}

#endif
