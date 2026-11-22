// Copyright DreamMoon. All Rights Reserved.

// What a mesh or a point says for the city to settle its dressing by -- a mesh's Tags, a Footprint, a Stage, a Slide, its
// Limits, a Rank, what it Takes -- kept in its output's table by the identity of what it laid, with the way its footprint lies
// and the way the row it stands in runs; a terminal that says none of it keeps nothing, and what it says moves nothing.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySettleTermsTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const Said = TEXT(R"DCG(
grammar Row
{
    Lot   -> Strip Alone Mark Plain Seat Wait
    Strip -> split(Y) "[Gap, Tree]*[Gap]"
    Gap(Size = 3m, Scalable) -> nil
    Tree(Size = 1m) -> mesh(Kit.Panel, Fit = Center, Tags = ("tree", "shade"), Footprint = 1.5m, Stage = Filler, Slide = 2m, Limit = (Grove, Row), Rank = 2, Takes = ("lamp", "bin"))
    Alone -> mesh(Kit.Panel, Fit = Center, Footprint = (40cm, 60cm), Stage = Anchor)
    Mark  -> point("cafe", Footprint = (3m, 2m), Stage = Fixture, Rank = 1.5m, Takes = "lamp")
    Plain -> mesh(Kit.Panel, Fit = Center)
    Seat  -> point("seat")
    Wait  -> point("wait", Takes = "bench")
}
)DCG");

	/** The same with nothing said for settling. */
	const TCHAR* const Bare = TEXT(R"DCG(
grammar Row
{
    Lot   -> Strip Alone Mark Plain Seat Wait
    Strip -> split(Y) "[Gap, Tree]*[Gap]"
    Gap(Size = 3m, Scalable) -> nil
    Tree(Size = 1m) -> mesh(Kit.Panel, Fit = Center)
    Alone -> mesh(Kit.Panel, Fit = Center)
    Mark  -> point("cafe")
    Plain -> mesh(Kit.Panel, Fit = Center)
    Seat  -> point("seat")
    Wait  -> point("wait")
}
)DCG");

	FDreamCityKit PanelKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Row");
		Kit.AddSlot(TEXT("Panel"), FVector(100, 100, 100));
		return Kit;
	}

	bool Near(const FVector& A, const FVector& B)
	{
		return A.Equals(B, 1e-6);
	}
}

namespace DreamCitySettleTermsTests
{
	using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySettleTermsTest, "DreamCity.Grammar.Settle.WhatATerminalSaysForSettlingIsKeptWithWhatItLays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySettleTermsTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = PanelKit();
	FDreamCityGrammarIR Grammar;
	FDreamCityGrammarIR Plain;
	if (!CompileGrammar(*this, Said, TEXT("Row"), Grammar, &Kit) || !CompileGrammar(*this, Bare, TEXT("Row"), Plain, &Kit))
	{
		return false;
	}
	// A lot turned 30 degrees, so its axes are not the world's.
	const FDreamCityLot Lot = MakeRectLot(TEXT("Settled"), FVector2D(500, -200), 30, 1000, 2000, 900);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, Kit);
	const FDreamCityGrammarOutput Unsaid = ExpandForTest(Lot, Plain, Kit);

	// What is said for settling moves nothing and draws nothing.
	bool bSame = Output.Instances.Num() == Unsaid.Instances.Num() && Output.Points.Num() == Unsaid.Points.Num();
	for (int32 Index = 0; bSame && Index < Output.Instances.Num(); ++Index)
	{
		bSame = Output.Instances[Index].Instance == Unsaid.Instances[Index].Instance && Output.Instances[Index].Transform.Equals(Unsaid.Instances[Index].Transform, 0.0);
	}
	for (int32 Index = 0; bSame && Index < Output.Points.Num(); ++Index)
	{
		bSame = Output.Points[Index].Instance == Unsaid.Points[Index].Instance && Output.Points[Index].Transform.Equals(Unsaid.Points[Index].Transform, 0.0);
	}
	TestTrue(TEXT("the same pieces and points, where they were, to the bit"), bSame);
	TestEqual(TEXT("a terminal that says nothing for settling keeps nothing"), Unsaid.Settles.Num(), 0);

	const FVector LotX(FMath::Cos(FMath::DegreesToRadians(30.0)), FMath::Sin(FMath::DegreesToRadians(30.0)), 0.0);
	const FVector LotY(-LotX.Y, LotX.X, 0.0);
	int32 Trees = 0;
	int32 Alone = 0;
	int32 Marks = 0;
	int32 Waits = 0;
	for (const FDreamCityGrammarSettle& Settle : Output.Settles)
	{
		const FDreamCityGrammarInstance* Piece = Settle.bPoint ? nullptr : Output.Instances.FindByPredicate([&Settle](const FDreamCityGrammarInstance& Each) { return Each.Instance == Settle.Of; });
		const FDreamCityGrammarPoint* Point = Settle.bPoint ? Output.Points.FindByPredicate([&Settle](const FDreamCityGrammarPoint& Each) { return Each.Instance == Settle.Of; }) : nullptr;
		const FName Rule = Piece ? Piece->Rule : Point ? Point->Rule : NAME_None;
		if (Rule == TEXT("Tree"))
		{
			++Trees;
			TestTrue(TEXT("a tree is what its Tags say"), Settle.Tags == TArray<FName>{ TEXT("tree"), TEXT("shade") });
			TestTrue(TEXT("a square footprint of one length"), Settle.Footprint == FVector2D(150.0, 150.0));
			TestTrue(TEXT("its stage, slide, limits, rank and what it takes"), Settle.Stage == EDreamCitySettleStage::Filler && Settle.Slide == 200.0
				&& Settle.Limits == TArray<FName>{ TEXT("Grove"), TEXT("Row") } && Settle.Rank == 2.0
				&& Settle.Takes == TArray<FName>{ TEXT("lamp"), TEXT("bin") });
			TestTrue(TEXT("it slides along the row it stands in: the split's Y"), Near(Settle.Along, LotY));
			TestTrue(TEXT("its footprint lies along its scope's X"), Near(Settle.Across, LotX));
		}
		else if (Rule == TEXT("Alone"))
		{
			++Alone;
			TestTrue(TEXT("a footprint of two lengths, an anchor, no slide, no limit, no rank, nothing taken"),
				Settle.Footprint == FVector2D(40.0, 60.0) && Settle.Stage == EDreamCitySettleStage::Anchor && Settle.Slide == 0.0 && Settle.Limits.IsEmpty() && Settle.Rank == 0.0
				&& Settle.Tags.IsEmpty() && Settle.Takes.IsEmpty());
			TestTrue(TEXT("in no split, along its scope's X"), Near(Settle.Along, LotX));
		}
		else if (Rule == TEXT("Mark"))
		{
			++Marks;
			TestTrue(TEXT("a point's, by the point's identity, its rank of any measure"), Settle.bPoint && Settle.Footprint == FVector2D(300.0, 200.0)
				&& Settle.Stage == EDreamCitySettleStage::Fixture && Settle.Rank == 150.0 && Settle.Takes == TArray<FName>{ TEXT("lamp") });
		}
		else if (Rule == TEXT("Wait"))
		{
			++Waits;
			TestTrue(TEXT("a point that says only what it takes keeps that, no footprint given and no stage"), Settle.bPoint
				&& Settle.Takes == TArray<FName>{ TEXT("bench") } && Settle.Footprint.X < 0.0 && Settle.Footprint.Y < 0.0 && Settle.Stage == EDreamCitySettleStage::Unset);
		}
		else
		{
			AddError(FString::Printf(TEXT("a settling kept for %s, which says none"), *Rule.ToString()));
		}
	}
	const int32 TreesLaid = Output.Instances.FilterByPredicate([](const FDreamCityGrammarInstance& Each) { return Each.Rule == TEXT("Tree"); }).Num();
	TestTrue(FString::Printf(TEXT("one for each tree (%d of %d)"), Trees, TreesLaid), Trees == TreesLaid && Trees >= 3);
	TestEqual(TEXT("one for the piece alone"), Alone, 1);
	TestEqual(TEXT("one for the point"), Marks, 1);
	TestEqual(TEXT("one for the point that takes"), Waits, 1);

	using namespace DreamCity::GrammarCodes;
	const TCHAR* const Wrong[] =
	{
		TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Stage = Sometime)\n}"),
		TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Footprint = (1m, 2m, 3m))\n}"),
		TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Limit = \"Grove\")\n}"),
		TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Limit = (Grove, \"Row\"))\n}"),
		TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Tags = 3)\n}"),
		TEXT("grammar G\n{\n    Lot -> point(\"cafe\", Stage = 2)\n}"),
		TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Takes = 3)\n}"),
		TEXT("grammar G\n{\n    Lot -> point(\"cafe\", Takes = (\"lamp\", 2))\n}"),
	};
	for (const TCHAR* Source : Wrong)
	{
		const TArray<FDreamCityDiagnostic> Diagnostics = DreamCity::Dcg::Compile(Source, TEXT("G.dcg"), &Kit).Diagnostics;
		if (!TestTrue(FString::Printf(TEXT("%s is said, in: %s"), WrongArgument, *FString(Source).Replace(TEXT("\n"), TEXT(" | "))), HasDiagnostic(Diagnostics, WrongArgument, 3)))
		{
			AddInfo(DescribeDiagnostics(Diagnostics));
		}
	}
	const TArray<FDreamCityDiagnostic> Angle = DreamCity::Dcg::Compile(TEXT("grammar G\n{\n    Lot -> mesh(Kit.Panel, Slide = 30deg)\n}"), TEXT("G.dcg"), &Kit).Diagnostics;
	TestTrue(TEXT("a Slide is a length"), Angle.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error && Each.Line == 3; }));
	return true;
}
}

#endif
