// Copyright DreamMoon. All Rights Reserved.

// comp(Edges): each edge of a footprint, or of a mass round its top, a line in its edge's category -- a kerb along the
// lot's edges on the ground, a cornice round the top of the building -- X along it counter-clockwise, Y up, Z out of the
// building, counted within its category; a shared edge built only where the comp names Party; a tapered mass's top edges
// as short as its top.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCompEdgesTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const EdgesSource = TEXT(R"DCG(grammar Edges
{
    Lot -> Base Building
    Base -> comp(Edges) { Front: Kerb  Side: Kerb  Back: Kerb }
    Building -> extrude(lot.height) Mass
    Mass -> comp(Edges) { Front: Cornice  Side: Cornice  Back: Cornice }
    Kerb -> mesh(Kit.Kerb, Fit = Tile)
    Cornice -> mesh(Kit.Cornice)
}

grammar Shared
{
    Lot -> extrude(lot.height) Mass
    Mass -> comp(Edges) { Front: Cornice  Side: Cornice  Back: Cornice  Party: Cornice }
    Cornice -> mesh(Kit.Cornice)
}

grammar Tapered
{
    Lot -> extrude(lot.height) taper(0.5) Mass
    Mass -> comp(Edges) { Front: Cornice  Side: Cornice  Back: Cornice }
    Cornice -> mesh(Kit.Cornice)
}
)DCG");

	FDreamCityKit EdgeKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Edges");
		Kit.AddSlot(TEXT("Kerb"), FVector(100, 15, 30));
		Kit.AddSlot(TEXT("Cornice"), FVector(100, 40, 60));
		return Kit;
	}

	/** How far a point lies from a ring in plan. */
	double OffRing(const FVector& Point, const TArray<FVector2D>& Ring)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			Best = FMath::Min(Best, FMath::PointDistToSegment(FVector(Point.X, Point.Y, 0.0), FVector(A, 0.0), FVector(B, 0.0)));
		}
		return Best;
	}

	/** The middle of a piece's foot -- half along it, at its bottom, half across its depth -- in the world. */
	FVector FootOf(const FDreamCityGrammarInstance& Instance, const FVector& Size)
	{
		return Instance.Transform.TransformPosition(FVector(Size.X * 0.5, 0.0, Size.Z * 0.5));
	}
}

using namespace DreamCityCompEdgesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCompEdgesTest, "DreamCity.Grammar.Comp.EdgesAreLinesAlongAFootprintAndRoundAMassTop",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCompEdgesTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = EdgeKit();
	FDreamCityGrammarIR Edges;
	FDreamCityGrammarIR Shared;
	FDreamCityGrammarIR Tapered;
	if (!CompileGrammar(*this, EdgesSource, TEXT("Edges"), Edges, &Kit) || !CompileGrammar(*this, EdgesSource, TEXT("Shared"), Shared, &Kit)
		|| !CompileGrammar(*this, EdgesSource, TEXT("Tapered"), Tapered, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeRectLot(TEXT("Edges"), FVector2D(0, 0), 0.0, 1000.0, 800.0, 900.0);
	FVector2D Middle = FVector2D::ZeroVector;
	for (const FVector2D& Corner : Lot.Polygon)
	{
		Middle += Corner / Lot.Polygon.Num();
	}
	const FDreamCityGrammarOutput Out = ExpandForTest(Lot, Edges, Kit);
	int32 Kerbs = 0;
	int32 Cornices = 0;
	TSet<FString> Lines;
	for (const FDreamCityGrammarInstance& Instance : Out.Instances)
	{
		const bool bKerb = Instance.Slot == TEXT("Kerb");
		const FVector Foot = FootOf(Instance, bKerb ? FVector(100, 15, 30) : FVector(100, 40, 60));
		const double Height = bKerb ? Lot.BaseZ : Lot.BaseZ + 900.0;
		TestTrue(FString::Printf(TEXT("%s on the outline (%.1f cm off)"), *Instance.Slot.ToString(), OffRing(Foot, Lot.Polygon)), OffRing(Foot, Lot.Polygon) < 0.5);
		TestTrue(FString::Printf(TEXT("%s at its edge's height (%.1f cm)"), *Instance.Slot.ToString(), Foot.Z), FMath::IsNearlyEqual(Foot.Z, Height, 0.5));
		TestTrue(TEXT("standing up"), Instance.Transform.GetRotation().GetAxisY().Z > 0.99);
		TestTrue(TEXT("its depth out of the building"), FVector2D::DotProduct(FVector2D(Instance.Transform.GetRotation().GetAxisZ()), FVector2D(Foot) - Middle) > 0.0);
		Kerbs += bKerb ? 1 : 0;
		if (!bKerb)
		{
			++Cornices;
			const int32 Open = Instance.Path.Find(TEXT("[edge."));
			Lines.Add(Open == INDEX_NONE ? FString() : Instance.Path.Mid(Open, Instance.Path.Find(TEXT("]"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Open) - Open + 1));
		}
	}
	TestEqual(TEXT("a kerb every metre round the lot"), Kerbs, 36);
	TestEqual(TEXT("a cornice on each top edge"), Cornices, 4);
	TestTrue(FString::Printf(TEXT("counted within each category (%s)"), *FString::Join(Lines.Array(), TEXT(" "))),
		Lines.Contains(TEXT("[edge.front.0]")) && Lines.Contains(TEXT("[edge.side.0]")) && Lines.Contains(TEXT("[edge.side.1]")) && Lines.Contains(TEXT("[edge.back.0]")));

	// A shared edge: none without a Party entry, one with it.
	const FDreamCityLot Party = MakeRectLot(TEXT("Party"), FVector2D(0, 0), 0.0, 1000.0, 800.0, 900.0,
		{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Party, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side });
	const auto CountCornices = [](const FDreamCityGrammarOutput& Output)
	{
		return Output.Instances.FilterByPredicate([](const FDreamCityGrammarInstance& Instance) { return Instance.Slot == TEXT("Cornice"); }).Num();
	};
	TestEqual(TEXT("a shared edge left bare"), CountCornices(ExpandForTest(Party, Edges, Kit)), 3);
	TestEqual(TEXT("and built where the comp names Party"), CountCornices(ExpandForTest(Party, Shared, Kit)), 4);

	// Tapered to half: the top's edges half as long, round the top.
	const TArray<FDreamCityGrammarInstance> Top = ExpandForTest(Lot, Tapered, Kit).Instances;
	double Along = 0.0;
	TArray<FVector2D> Shrunk;
	for (const FVector2D& Corner : Lot.Polygon)
	{
		Shrunk.Add(Middle + (Corner - Middle) * 0.5);
	}
	for (const FDreamCityGrammarInstance& Instance : Top)
	{
		Along += Instance.Transform.GetScale3D().X * 100.0;
		TestTrue(TEXT("round the tapered top"), OffRing(FootOf(Instance, FVector(100, 40, 60)), Shrunk) < 0.5);
	}
	TestTrue(FString::Printf(TEXT("its edges half as long (%.0f cm round)"), Along), FMath::IsNearlyEqual(Along, 1800.0, 1.0));

	// What comp(Edges) does not take.
	TestTrue(TEXT("no Bend"), DreamCity::Dcg::Compile(TEXT("grammar G\n{\n    Lot -> comp(Edges, Bend = 10deg) { Front: A }\n    A -> nil\n}\n"), TEXT("G.dcg")).HasErrors());
	TestTrue(TEXT("no Top"), DreamCity::Dcg::Compile(TEXT("grammar G\n{\n    Lot -> comp(Edges) { Top: A }\n    A -> nil\n}\n"), TEXT("G.dcg")).HasErrors());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
