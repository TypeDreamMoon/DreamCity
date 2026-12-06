// Copyright DreamMoon. All Rights Reserved.

// The two example grammars expanded on hand-made lots, against goldens under Tests/Grammar: every instance's path,
// slot, identities and transform, every polygon, roof line and diagnostic. A difference writes <name>.json.actual
// next to the golden for review.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityGrammarGoldenTests
{
	using namespace DreamCityTests::Grammar;

	/** Positions are centimetres; a tenth of a millimetre is far below anything a kit piece shows. */
	constexpr double GoldenTolerance = 1e-3;

	bool CheckAll(FAutomationTestBase& Test, const TCHAR* File, const TCHAR* Grammar, const FDreamCityKit& Kit, const TArray<FNamedLot>& Lots)
	{
		FString Source;
		FDreamCityGrammarIR Compiled;
		if (!LoadSource(Test, File, Source) || !CompileGrammar(Test, Source, Grammar, Compiled, &Kit))
		{
			return false;
		}
		bool bAllMatch = true;
		for (const FNamedLot& Lot : Lots)
		{
			const FDreamCityGrammarOutput Output = ExpandForTest(Lot.Lot, Compiled, Kit);
			Test.TestFalse(FString::Printf(TEXT("%s on %s expands without errors:\n%s"), Grammar, *Lot.Name, *DescribeDiagnostics(Output.Diagnostics)), Output.HasErrors());
			Test.TestTrue(FString::Printf(TEXT("%s on %s builds something"), Grammar, *Lot.Name), Output.Instances.Num() > 0);
			bAllMatch &= CheckGolden(Test, FString::Printf(TEXT("%s_%s"), Grammar, *Lot.Name), ToGoldenJson(Grammar, Lot.Name, Output), GoldenTolerance);
		}
		return bAllMatch;
	}

	/** The kit Operators.dcg is written against: a wall, a door, a window, glazing drawn by weight, roofing. */
	FDreamCityKit OperatorsKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Operators");
		Kit.AddSlot(TEXT("Wall"), FVector(60, 300, 20));
		Kit.AddSlot(TEXT("Door"), FVector(100, 220, 10));
		Kit.AddSlot(TEXT("Window"), FVector(120, 180, 10));
		Kit.AddSlot(TEXT("ShopWindow"), FVector(240, 260, 10));
		Kit.AddSlot(TEXT("ShopFront"), FVector(240, 260, 15));
		Kit.AddSlot(TEXT("Roofing"), FVector(100, 100, 5));
		Kit.AddSlot(TEXT("RidgeCap"), FVector(50, 30, 40));
		FDreamCityKitCategory& Glazing = Kit.Categories.AddDefaulted_GetRef();
		Glazing.Name = TEXT("Glazing");
		Glazing.Slots = { TEXT("ShopWindow"), TEXT("ShopFront") };
		Glazing.Weights = { 2.0, 1.0 };
		return Kit;
	}

	/** A block on the street, and a corner lot with two fronts. */
	TArray<FNamedLot> OperatorsLots()
	{
		using ECategory = EDreamCityEdgeCategory;
		TArray<FNamedLot> Lots;
		Lots.Add({ TEXT("Block"), MakeRectLot(TEXT("Block"), FVector2D(3000, -2000), 20, 2400, 1800, 1500) });
		TArray<FVector2D> Corner = { FVector2D(0, 0), FVector2D(1800, 0), FVector2D(1700, 1500), FVector2D(0, 1600) };
		for (FVector2D& Point : Corner)
		{
			Point += FVector2D(-6000, 4000);
		}
		Lots.Add({ TEXT("Corner"), MakeLot(TEXT("Corner"), Corner, { ECategory::Front, ECategory::Front, ECategory::Back, ECategory::Side }, 2400) });
		return Lots;
	}

	/** The values of Enum, but its _MAX, that Used does not hold, by name. */
	template <typename EnumType>
	TArray<FString> Unused(const TSet<EnumType>& Used)
	{
		const UEnum* Enum = StaticEnum<EnumType>();
		TArray<FString> Names;
		for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
		{
			if (!Used.Contains(static_cast<EnumType>(Enum->GetValueByIndex(Index))))
			{
				Names.Add(Enum->GetNameStringByIndex(Index));
			}
		}
		return Names;
	}
}

namespace DreamCityGrammarGoldenTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKyotoGoldenTest, "DreamCity.Grammar.Golden.KyotoOnHandMadeLotsMatchesItsGoldens",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityKyotoGoldenTest::RunTest(const FString& Parameters)
{
	return CheckAll(*this, TEXT("Kyoto.dcg"), TEXT("Kyoto"), KyotoKit(), KyotoLots());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTowerGoldenTest, "DreamCity.Grammar.Golden.NYTowerOnHandMadeLotsMatchesItsGoldens",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTowerGoldenTest::RunTest(const FString& Parameters)
{
	return CheckAll(*this, TEXT("NY_Tower.dcg"), TEXT("NY_Tower"), NyKit(), NyLots());
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityOperatorsGoldenTest, "DreamCity.Grammar.Golden.EveryOperatorMatchesItsGolden",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityOperatorsGoldenTest::RunTest(const FString& Parameters)
{
	// The grammar the golden pins down uses every operator, tail, terminal, mesh fit and fit-string element there is -- with
	// the room grammar beside it, what a room grammar alone says: one added to the language fails here until Operators.dcg
	// uses it too.
	FString Source;
	FDreamCityGrammarIR Grammar;
	FDreamCityGrammarIR RoomGrammar;
	const FDreamCityKit Kit = OperatorsKit();
	if (!LoadSource(*this, TEXT("Operators.dcg"), Source) || !CompileGrammar(*this, Source, TEXT("Operators"), Grammar, &Kit)
		|| !CompileGrammar(*this, Source, TEXT("OperatorsRoom"), RoomGrammar, &Kit))
	{
		return false;
	}
	TSet<EDreamCityOpKind> Ops;
	TSet<EDreamCityRuleTail> Tails = { EDreamCityRuleTail::None };
	TSet<EDreamCityTerminalKind> Terminals;
	TSet<EDreamCityMeshFit> MeshFits;
	TSet<EDreamCityFitNodeKind> Nodes;
	TSet<EDreamCityFitRepeat> Repeats;
	bool bFitGiven = false;
	for (const FDreamCityGrammarRule& Rule : RoomGrammar.Rules)
	{
		for (const FDreamCityGrammarOp& Op : Rule.Ops)
		{
			Ops.Add(Op.Kind);
		}
		Tails.Add(Rule.Tail);
	}
	for (const FDreamCityGrammarRule& Rule : Grammar.Rules)
	{
		for (const FDreamCityGrammarOp& Op : Rule.Ops)
		{
			Ops.Add(Op.Kind);
		}
		Tails.Add(Rule.Tail);
		if (Rule.Tail == EDreamCityRuleTail::Terminal)
		{
			Terminals.Add(Rule.Terminal.Kind);
			if (Rule.Terminal.Kind == EDreamCityTerminalKind::Mesh)
			{
				MeshFits.Add(Rule.Terminal.Fit);
			}
		}
		if (Rule.Tail == EDreamCityRuleTail::Split)
		{
			bFitGiven |= Rule.Split.bFitGiven;
			for (const FDreamCityFitNode& Node : Rule.Split.Pattern.Nodes)
			{
				Nodes.Add(Node.Kind);
				Repeats.Add(Node.Repeat);
			}
		}
	}
	const auto Expect = [this](const TCHAR* What, const TArray<FString>& Missing)
	{
		TestTrue(FString::Printf(TEXT("every %s is used (not: %s)"), What, *FString::Join(Missing, TEXT(", "))), Missing.IsEmpty());
	};
	Expect(TEXT("operator"), Unused(Ops));
	Expect(TEXT("rule tail"), Unused(Tails));
	Expect(TEXT("terminal"), Unused(Terminals));
	Expect(TEXT("mesh fit"), Unused(MeshFits));
	Expect(TEXT("fit-string element"), Unused(Nodes));
	Expect(TEXT("repetition"), Unused(Repeats));
	TestTrue(TEXT("a split's Fit is given"), bFitGiven);
	TestTrue(TEXT("a kit category is drawn from"), !Kit.Categories.IsEmpty());

	// A roof's ridges and hips are lines comp hands on: caps along each, standing up across it, end to end.
	for (const FNamedLot& Lot : OperatorsLots())
	{
		const FDreamCityGrammarOutput Output = ExpandForTest(Lot.Lot, Grammar, Kit);
		int32 Lines = 0;
		double Length = 0;
		for (const FDreamCityGrammarRoofLine& Line : Output.RoofLines)
		{
			++Lines;
			Length += FVector::Distance(Line.A, Line.B);
		}
		int32 Caps = 0;
		bool bUpright = true;
		bool bOnALine = true;
		for (const FDreamCityGrammarInstance& Instance : Output.Instances)
		{
			if (Instance.Slot != TEXT("RidgeCap"))
			{
				continue;
			}
			++Caps;
			const FTransform& Placed = Instance.Transform;
			bUpright &= Placed.GetRotation().GetAxisY().Z > 0.0;
			// The middle of the cap's foot: half along it, at its bottom, half across it.
			const FVector Foot = Placed.TransformPosition(FVector(25.0, 0.0, 20.0));
			bOnALine &= Output.RoofLines.ContainsByPredicate([&Foot](const FDreamCityGrammarRoofLine& Line)
			{
				return FMath::PointDistToSegment(Foot, Line.A, Line.B) < 0.5;
			});
		}
		AddInfo(FString::Printf(TEXT("%s: %d ridge caps along %d roof lines, %.0f cm of them"), *Lot.Name, Caps, Lines, Length));
		TestTrue(FString::Printf(TEXT("%s: caps run along its roof lines"), *Lot.Name), Lines > 0 && FMath::Abs(Caps - Length / 50.0) <= Lines);
		TestTrue(FString::Printf(TEXT("%s: standing up across them"), *Lot.Name), bUpright);
		TestTrue(FString::Printf(TEXT("%s: each with the middle of its foot on a line"), *Lot.Name), bOnALine);
	}

	return CheckAll(*this, TEXT("Operators.dcg"), TEXT("Operators"), Kit, OperatorsLots());
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
