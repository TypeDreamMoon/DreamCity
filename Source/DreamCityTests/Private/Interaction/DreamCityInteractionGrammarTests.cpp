// Copyright DreamMoon. All Rights Reserved.

// A grammar's point someone uses (Grammar.md, Points someone uses): laid again every so far along its scope, as many times as fit,
// each of its own identity, saying how it is used; and how a point is used said of none that is not.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteractGrammarEveryTest, "DreamCity.Interact.Grammar.APointLaidEverySoFarIsLaidAsManyTimesAsFit",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteractGrammarEveryTest::RunTest(const FString& Parameters)
{
	// A low wall along each 3 m of a lot's front, sat on along its top every 60 cm, from the street side; and one too short.
	const TCHAR* const Source = TEXT(R"DCG(grammar Ledges(Kit = "@dreamcity/kits/Kyoto_A")
{
    Lot  -> split(X) "[Wall]*[Rest]"
    Wall(Size = 3m) -> point(("seat", "ledge"), Every = 60cm, Offset = (0, 0, 45cm), Facing = (0, -1, 0), Enter = (0, -1, 0), Width = 50cm, Users = People, Event = "Game.Sit", Anim = Perch)
    Rest(Size = 40cm) -> point("seat", Every = 60cm)
}
)DCG");
	FDreamCityGrammarIR Grammar;
	const FDreamCityKit Kit = DreamCityTests::Grammar::KyotoKit();
	if (!DreamCityTests::Grammar::CompileGrammar(*this, Source, TEXT("Ledges"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = DreamCityTests::Grammar::MakeRectLot(TEXT("Lot"), FVector2D::ZeroVector, 0.0, 940.0, 1200.0, 0.0);
	const FDreamCityGrammarOutput Output = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, Kit);
	TArray<const FDreamCityGrammarPoint*> Walls;
	for (const FDreamCityGrammarPoint& Point : Output.Points)
	{
		if (Point.Tags.Contains(FName(TEXT("ledge"))))
		{
			Walls.Add(&Point);
		}
	}
	// 9 m of wall in three, five seats each; none on the 40 cm left over, which is said.
	TestEqual(TEXT("five seats along each of three walls"), Walls.Num(), 15);
	TestEqual(TEXT("none on what is too short"), Output.Points.Num(), 15);
	TestTrue(TEXT("which is said"), DreamCityTests::Grammar::HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::EveryTooShort));
	if (Walls.Num() == 15)
	{
		const double Step = FVector::Dist(Walls[0]->Transform.GetLocation(), Walls[1]->Transform.GetLocation());
		TestTrue(FString::Printf(TEXT("60 cm apart (%g)"), Step), FMath::IsNearlyEqual(Step, 60.0, 1e-3));
		const FDreamCityGrammarPoint& First = *Walls[0];
		TestTrue(TEXT("come to from the street"), First.Enter.Num() == 1);
		TestTrue(TEXT("50 cm wide"), FMath::IsNearlyEqual(First.Width, 50.0f));
		TestTrue(TEXT("for the city's people"), First.Users == EDreamCityPointUsers::People);
		TestEqual(TEXT("telling a game"), First.Event, FString(TEXT("Game.Sit")));
		TestTrue(TEXT("its animation's word"), First.Anim == FName(TEXT("Perch")));
		TSet<FDreamCityId> Ids;
		for (const FDreamCityGrammarPoint* Point : Walls)
		{
			Ids.Add(Point->Instance);
		}
		TestEqual(TEXT("each of its own identity"), Ids.Num(), 15);
	}
	// Saying how a point is used of one that is not.
	const FDreamCityDcgResult Wrong = DreamCity::Dcg::Compile(TEXT("grammar W(Kit = \"@dreamcity/kits/Kyoto_A\")\n{\n    Lot -> point(\"door\", Every = 60cm)\n}\n"), TEXT("W"), &Kit);
	TestTrue(TEXT("only a point someone uses is laid every so far"), DreamCityTests::Grammar::HasDiagnostic(Wrong.Diagnostics, DreamCity::GrammarCodes::WrongArgument));
	return true;
}

#endif
