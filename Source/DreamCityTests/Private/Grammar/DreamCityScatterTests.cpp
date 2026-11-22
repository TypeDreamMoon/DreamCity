// Copyright DreamMoon. All Rights Reserved.

// scatter(Spacing, Density, Margin) Symbol: places strewn over a scope no two nearer than Spacing, Margin or more in from its
// outline, as many kept as Density says where each lies, each a scope of its own whose identity and draws are its own -- laid
// from the world's origin, so that a scope changed at one end changes the places near that end alone.

#include "Async/ParallelFor.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityPolygon.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityScatterTests
{
	using namespace DreamCityTests::Grammar;

	/** Leaves and stones strewn over the lot, as densely as lot.density says, leaves lot.leaves to a stone. */
	const TCHAR* const Strewn = TEXT(R"DCG(
grammar Strewn
{
    Lot   -> scatter(Spacing = 50cm, Density = lot.density, Margin = 20cm) Spot
    Spot  -> { Leaf: lot.leaves, Stone: 1 }
    Leaf  -> rotate(Z, 0deg .. 360deg) mesh(Kit.Leaf, Fit = Center, Scale = 0.7 .. 1.3, Grime = 0.1 .. 0.6)
    Stone -> rotate(Z, 0deg .. 360deg) mesh(Kit.Stone, Fit = Center, Scale = 0.7 .. 1.3)
}
)DCG");

	/** Every place kept within 5 m of the lot's front, a quarter of them beyond. */
	const TCHAR* const ByTheFront = TEXT(R"DCG(
grammar ByTheFront
{
    Lot   -> scatter(Spacing = 50cm, Density = dist.Front < 5m ? 1 : 0.25) Leaf
    Leaf  -> mesh(Kit.Leaf, Fit = Center)
}
)DCG");

	/** What cannot be strewn: over a mass, by no spacing, and by one too small for the lot. */
	const TCHAR* const Unstrewn = TEXT(R"DCG(
grammar Unstrewn
{
    Lot   -> Block Zero Many
    Block -> extrude(3m) scatter(Spacing = 50cm) Leaf
    Zero  -> scatter(Spacing = 0) Leaf
    Many  -> scatter(Spacing = 1cm) Leaf
    Leaf  -> mesh(Kit.Leaf, Fit = Center)
}
)DCG");

	/** Leaves, stains and a stone set to fill a stage of its own, strewn. */
	const TCHAR* const Settled = TEXT(R"DCG(
grammar Settled
{
    Lot   -> scatter(Spacing = 1m) Spot
    Spot  -> { Leaf: 1, Stain: 1, Stone: 1 }
    Leaf  -> mesh(Kit.Leaf, Fit = Center, Tags = "leaf")
    Stain -> mesh(Kit.Stain, Fit = Center)
    Stone -> mesh(Kit.Stone, Fit = Center, Stage = Filler)
}
)DCG");

	FDreamCityKit LeafKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Strewn");
		// Each piece's origin in the middle of its foot, so that a piece laid centred stands on its place.
		Kit.AddSlot(TEXT("Leaf"), FVector(12, 8, 1), FVector(6, 4, 0));
		Kit.AddSlot(TEXT("Stone"), FVector(20, 20, 10), FVector(10, 10, 0));
		FDreamCityKitSlot& Stain = Kit.AddSlot(TEXT("Stain"), FVector(40, 40, 1), FVector(20, 20, 0));
		Stain.bDecal = true;
		return Kit;
	}

	/** A lot as Strewn reads it. */
	FDreamCityLot WithValues(FDreamCityLot Lot, const double Density, const double Leaves = 4.0)
	{
		Lot.Values.Add(TEXT("density"), Density);
		Lot.Values.Add(TEXT("leaves"), Leaves);
		return Lot;
	}

	/** An L 20 m by 20 m, 8 m wide along its front and 9 m up its left side: an outline turning in on itself. */
	FDreamCityLot Ell()
	{
		const EDreamCityEdgeCategory Front = EDreamCityEdgeCategory::Front;
		const EDreamCityEdgeCategory Side = EDreamCityEdgeCategory::Side;
		return MakeLot(TEXT("Ell"), { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 800), FVector2D(900, 800), FVector2D(900, 2000), FVector2D(0, 2000) },
			{ Front, Side, Side, Side, Side, Side }, 900);
	}

	double DistanceToOutline(const TArray<FVector2D>& Outline, const FVector2D& Point)
	{
		double Least = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Outline.Num(); ++Index)
		{
			const FVector2D& A = Outline[Index];
			const FVector2D& B = Outline[(Index + 1) % Outline.Num()];
			const FVector Nearest = FMath::ClosestPointOnSegment(FVector(Point, 0.0), FVector(A, 0.0), FVector(B, 0.0));
			Least = FMath::Min(Least, FVector2D::Distance(Point, FVector2D(Nearest)));
		}
		return Least;
	}

	/** Where each piece stands, in plan. */
	TArray<FVector2D> PlacesOf(const FDreamCityGrammarOutput& Output)
	{
		TArray<FVector2D> Places;
		for (const FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			Places.Add(FVector2D(Instance.Transform.GetLocation()));
		}
		return Places;
	}

	/** The place a piece was laid in: its path up to the end of Spot[tx.ty.k]. */
	FString PlaceOf(const FString& Path)
	{
		const int32 Open = Path.Find(TEXT("/Spot["));
		const int32 Close = Open == INDEX_NONE ? INDEX_NONE : Path.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open);
		return Close == INDEX_NONE ? FString() : Path.Left(Close + 1);
	}

	bool SameTransform(const FTransform& A, const FTransform& B)
	{
		return A.GetTranslation() == B.GetTranslation() && A.GetScale3D() == B.GetScale3D() && A.GetRotation().X == B.GetRotation().X
			&& A.GetRotation().Y == B.GetRotation().Y && A.GetRotation().Z == B.GetRotation().Z && A.GetRotation().W == B.GetRotation().W;
	}
}

namespace DreamCityScatterTests
{
	using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterSpacingTest, "DreamCity.Grammar.Scatter.EachPlaceIsSpacingFromTheRestAndMarginInsideItsScope",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterSpacingTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = WithValues(Ell(), 1.0);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, Kit);
	TestTrue(FString::Printf(TEXT("nothing to say (%s)"), *DescribeDiagnostics(Output.Diagnostics)), Output.Diagnostics.IsEmpty());
	const TArray<FVector2D> Places = PlacesOf(Output);
	// 268 m2, less what the margin keeps clear, at about 2.6 places a square metre.
	TestTrue(FString::Printf(TEXT("the lot is strewn all over (%d places)"), Places.Num()), Places.Num() > 550 && Places.Num() < 800);

	double Nearest = TNumericLimits<double>::Max();
	for (int32 Index = 0; Index < Places.Num(); ++Index)
	{
		for (int32 Other = Index + 1; Other < Places.Num(); ++Other)
		{
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Places[Index], Places[Other]));
		}
	}
	TestTrue(FString::Printf(TEXT("no two nearer than the spacing (%.4f cm the nearest)"), Nearest), Nearest >= 50.0 - 1e-6);

	int32 Outside = 0;
	double Closest = TNumericLimits<double>::Max();
	for (const FVector2D& Place : Places)
	{
		Outside += DreamCity::Polygon::Contains(Lot.Polygon, Place) ? 0 : 1;
		Closest = FMath::Min(Closest, DistanceToOutline(Lot.Polygon, Place));
	}
	TestEqual(TEXT("none outside the L, in its corner either"), Outside, 0);
	TestTrue(FString::Printf(TEXT("and every one the margin in from its edges (%.4f cm the closest)"), Closest), Closest >= 20.0 - 1e-6);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterDensityTest, "DreamCity.Grammar.Scatter.MoreDensityKeepsEveryPlaceLessKeptAndMoreInProportion",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterDensityTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Square = MakeRectLot(TEXT("Square"), FVector2D(-300, 700), 20, 2000, 2000, 900);
	TArray<TSet<FDreamCityId>> Kept;
	for (const double Density : { 0.1, 0.25, 0.5, 0.75, 1.0 })
	{
		TSet<FDreamCityId>& Ids = Kept.AddDefaulted_GetRef();
		for (const FDreamCityGrammarInstance& Instance : ExpandForTest(WithValues(Square, Density), Grammar, Kit).Instances)
		{
			Ids.Add(Instance.Instance);
		}
	}
	const double All = Kept.Last().Num();
	TestTrue(FString::Printf(TEXT("the lot is strewn (%d places)"), Kept.Last().Num()), All > 800);
	const double Densities[] = { 0.1, 0.25, 0.5, 0.75, 1.0 };
	for (int32 Step = 0; Step < Kept.Num(); ++Step)
	{
		const double Share = Kept[Step].Num() / FMath::Max(All, 1.0);
		TestTrue(FString::Printf(TEXT("at %.2f as many kept in proportion (%.3f of them)"), Densities[Step], Share), FMath::Abs(Share - Densities[Step]) < 0.06);
		if (Step > 0)
		{
			TestTrue(FString::Printf(TEXT("at %.2f every place kept at %.2f is kept"), Densities[Step], Densities[Step - 1]), Kept[Step].Includes(Kept[Step - 1]));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterWhereTest, "DreamCity.Grammar.Scatter.ADensityIsReadWhereEachPlaceLies",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterWhereTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Near;
	FDreamCityGrammarIR All;
	if (!CompileGrammar(*this, ByTheFront, TEXT("ByTheFront"), Near, &Kit) || !CompileGrammar(*this, Strewn, TEXT("Strewn"), All, &Kit))
	{
		return false;
	}
	// 20 m square, its front along the world's X from the origin: a place's distance from the front is its Y.
	const FDreamCityLot Lot = WithValues(MakeRectLot(TEXT("Fronted"), FVector2D::ZeroVector, 0, 2000, 2000, 900), 1.0);
	const FDreamCityGrammarOutput Thinned = ExpandForTest(Lot, Near, Kit);
	TSet<FVector2D> Every;
	for (const FDreamCityGrammarInstance& Instance : ExpandForTest(Lot, All, Kit).Instances)
	{
		Every.Add(FVector2D(Instance.Transform.GetLocation()));
	}

	// Every place of the pattern by the front is kept, and a quarter or so of those beyond; the margin keeps none of the full
	// scatter's places in 20 cm of the edges, so they are counted between 20 cm and 5 m, and 5 m and 19.8 m, of the front.
	int32 Front = 0;
	int32 Back = 0;
	int32 FrontAll = 0;
	int32 BackAll = 0;
	for (const FDreamCityGrammarInstance& Instance : Thinned.Instances)
	{
		const FVector2D At(Instance.Transform.GetLocation());
		const bool bInside = At.X > 20.0 && At.X < 1980.0 && At.Y > 20.0 && At.Y < 1980.0;
		Front += bInside && At.Y < 499.0 ? 1 : 0;
		Back += bInside && At.Y > 501.0 ? 1 : 0;
	}
	for (const FVector2D& At : Every)
	{
		FrontAll += At.Y < 499.0 ? 1 : 0;
		BackAll += At.Y > 501.0 ? 1 : 0;
	}
	TestEqual(TEXT("by the front every place is kept"), Front, FrontAll);
	const double Share = Back / FMath::Max(1.0, static_cast<double>(BackAll));
	TestTrue(FString::Printf(TEXT("beyond it a quarter or so (%d of %d)"), Back, BackAll), BackAll > 500 && FMath::Abs(Share - 0.25) < 0.06);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterSameTest, "DreamCity.Grammar.Scatter.AScatterIsTheSameEveryTimeOnEveryThread",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterSameTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = WithValues(Ell(), 0.6);
	const FDreamCityGrammarOutput First = ExpandForTest(Lot, Grammar, Kit);
	TArray<FDreamCityGrammarOutput> Again;
	Again.SetNum(12);
	ParallelFor(Again.Num(), [&](const int32 Index) { Again[Index] = ExpandForTest(Lot, Grammar, Kit); });
	int32 Different = 0;
	FString Difference;
	for (const FDreamCityGrammarOutput& Each : Again)
	{
		Different += AreBitIdentical(First, Each, Difference) ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("strewn (%d pieces), its grime drawn"), First.Instances.Num()), First.Instances.Num() > 300
		&& First.Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Each) { return Each.Grime > 0.1f; }));
	TestEqual(FString::Printf(TEXT("twelve times more, at once, to the bit (%s)"), *Difference), Different, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterCornerTest, "DreamCity.Grammar.Scatter.MovingACornerChangesOnlyThePlacesNearIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterCornerTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Grammar, &Kit))
	{
		return false;
	}
	// The same lot, its back left corner moved out 1.5 m and back 1 m: past the box it had, so that its frame, which starts at
	// its box, moves too.
	const EDreamCityEdgeCategory Front = EDreamCityEdgeCategory::Front;
	const EDreamCityEdgeCategory Side = EDreamCityEdgeCategory::Side;
	const EDreamCityEdgeCategory Back = EDreamCityEdgeCategory::Back;
	const TArray<FVector2D> Was = { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(0, 2000) };
	const TArray<FVector2D> Is = { FVector2D(0, 0), FVector2D(2000, 0), FVector2D(2000, 2000), FVector2D(-150, 2100) };
	const FDreamCityGrammarOutput Before = ExpandForTest(WithValues(MakeLot(TEXT("Cornered"), Was, { Front, Side, Back, Side }, 900), 0.7), Grammar, Kit);
	const FDreamCityGrammarOutput After = ExpandForTest(WithValues(MakeLot(TEXT("Cornered"), Is, { Front, Side, Back, Side }, 900), 0.7), Grammar, Kit);

	// Away from the two edges the corner moved, what was strewn is strewn as it was, to the bit.
	const auto Far = [](const FVector2D& At)
	{
		const auto Off = [&At](const FVector2D& A, const FVector2D& B)
		{
			const FVector Nearest = FMath::ClosestPointOnSegment(FVector(At, 0.0), FVector(A, 0.0), FVector(B, 0.0));
			return FVector2D::Distance(At, FVector2D(Nearest));
		};
		return FMath::Min(FMath::Min(Off(FVector2D(2000, 2000), FVector2D(0, 2000)), Off(FVector2D(0, 2000), FVector2D(0, 0))),
			FMath::Min(Off(FVector2D(2000, 2000), FVector2D(-150, 2100)), Off(FVector2D(-150, 2100), FVector2D(0, 0)))) > 300.0;
	};
	TMap<FDreamCityId, FTransform> Then;
	for (const FDreamCityGrammarInstance& Instance : Before.Instances)
	{
		if (Far(FVector2D(Instance.Transform.GetLocation())))
		{
			Then.Add(Instance.Instance, Instance.Transform);
		}
	}
	int32 Kept = 0;
	int32 Moved = 0;
	for (const FDreamCityGrammarInstance& Instance : After.Instances)
	{
		if (Far(FVector2D(Instance.Transform.GetLocation())))
		{
			const FTransform* Found = Then.Find(Instance.Instance);
			Kept += Found && SameTransform(*Found, Instance.Transform) ? 1 : 0;
			Moved += Found && SameTransform(*Found, Instance.Transform) ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("most of the lot is strewn as it was (%d pieces)"), Kept), Kept > 400);
	TestEqual(TEXT("away from the corner none moves, comes or goes"), Moved + (Then.Num() - Kept), 0);
	TestTrue(TEXT("by it the lot grown out is strewn too"), After.Instances.Num() > Before.Instances.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterOwnTest, "DreamCity.Grammar.Scatter.WhatAPlaceDrawsIsItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterOwnTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeRectLot(TEXT("Drawn"), FVector2D(100, 100), 0, 1500, 1500, 900);
	// Four leaves to a stone, then one to one: each place picks again, and nothing else.
	const FDreamCityGrammarOutput Leafy = ExpandForTest(WithValues(Lot, 0.8, 4.0), Grammar, Kit);
	const FDreamCityGrammarOutput Stony = ExpandForTest(WithValues(Lot, 0.8, 1.0), Grammar, Kit);
	TMap<FString, const FDreamCityGrammarInstance*> ByPlace;
	for (const FDreamCityGrammarInstance& Instance : Leafy.Instances)
	{
		ByPlace.Add(PlaceOf(Instance.Path), &Instance);
	}
	int32 Missing = 0;
	int32 Astray = 0;
	int32 Repicked = 0;
	int32 Redrawn = 0;
	for (const FDreamCityGrammarInstance& Instance : Stony.Instances)
	{
		const FDreamCityGrammarInstance* const* Found = ByPlace.Find(PlaceOf(Instance.Path));
		if (!Found)
		{
			++Missing;
			continue;
		}
		const FDreamCityGrammarInstance& Was = **Found;
		Astray += Was.Transform.GetLocation().Equals(Instance.Transform.GetLocation(), 1e-6) ? 0 : 1;
		if (Was.Slot != Instance.Slot)
		{
			++Repicked;
		}
		else
		{
			Redrawn += SameTransform(Was.Transform, Instance.Transform) && Was.Grime == Instance.Grime ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the same places (%d)"), Stony.Instances.Num()), Missing == 0 && Stony.Instances.Num() == Leafy.Instances.Num() && Stony.Instances.Num() > 300);
	TestEqual(TEXT("each where it was"), Astray, 0);
	TestTrue(FString::Printf(TEXT("some pick a stone now (%d)"), Repicked), Repicked > 30);
	TestEqual(TEXT("and those that pick as they did are turned, scaled and grimed as they were"), Redrawn, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterSettledTest, "DreamCity.Grammar.Scatter.WhatAScatterStrewsIsSettledAsClutterItsDecalsLast",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterSettledTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Settled, TEXT("Settled"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Settled"), FVector2D::ZeroVector, 0, 1000, 1000, 900), Grammar, Kit);
	TMap<FDreamCityId, const FDreamCityGrammarSettle*> Said;
	for (const FDreamCityGrammarSettle& Settle : Output.Settles)
	{
		Said.Add(Settle.Of, &Settle);
	}
	int32 Unsaid = 0;
	int32 Wrong = 0;
	TSet<FName> Slots;
	for (const FDreamCityGrammarInstance& Instance : Output.Instances)
	{
		const FDreamCityGrammarSettle* const* Found = Said.Find(Instance.Instance);
		if (!Found)
		{
			++Unsaid;
			continue;
		}
		Slots.Add(Instance.Slot);
		const FDreamCityGrammarSettle& Settle = **Found;
		const EDreamCitySettleStage Stage = Instance.Slot == TEXT("Stain") ? EDreamCitySettleStage::Decal
			: Instance.Slot == TEXT("Stone") ? EDreamCitySettleStage::Filler : EDreamCitySettleStage::Clutter;
		const bool bTags = Instance.Slot == TEXT("Leaf") ? Settle.Tags == TArray<FName>{ TEXT("leaf") } : Settle.Tags.IsEmpty();
		Wrong += Settle.Stage == Stage && bTags && !Settle.bPoint ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("leaves, stains and stones strewn (%d)"), Output.Instances.Num()), Slots.Num() == 3 && Output.Instances.Num() > 40);
	TestEqual(TEXT("each kept for settling"), Unsaid, 0);
	TestEqual(TEXT("a leaf as clutter with its tags, a stain last, a stone as its terminal says"), Wrong, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityScatterUnstrewnTest, "DreamCity.Grammar.Scatter.AScatterSaysWhatItCannotStrew",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityScatterUnstrewnTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Unstrewn, TEXT("Unstrewn"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Unstrewn"), FVector2D::ZeroVector, 0, 2000, 2000, 900), Grammar, Kit);
	const FString Said = DescribeDiagnostics(Output.Diagnostics);
	TestTrue(FString::Printf(TEXT("not over a mass (%s)"), *Said), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::NotApplicable));
	TestTrue(TEXT("not by no spacing"), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::BadValue));
	TestTrue(TEXT("not by a spacing that would try millions of places"), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::TooManyRepeats));
	TestEqual(TEXT("and nothing strewn"), Output.Instances.Num(), 0);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
