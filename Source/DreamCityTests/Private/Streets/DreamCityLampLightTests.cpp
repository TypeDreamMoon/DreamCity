// Copyright DreamMoon. All Rights Reserved.

// How a light shines, as its point("light") says (Grammar.md, Lights): what a light that says nothing is -- the night's street
// light, all of it -- what one that says how it shines keeps, down in its own cone or all round, and the mistakes said.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarOutput.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLampLightTests
{
	/** How many of the diagnostics are of Code. */
	int32 Count(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FilterByPredicate([Code](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Code; }).Num();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLampLightPointTest, "DreamCity.Night.Light.APointSaysHowItsLightShines",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLampLightPointTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	const FString Source = TEXT(R"DCG(grammar Lamps(Kit = "@dreamcity/kits/Box")
{
    Lot    -> Street Column Wide Door
    Street -> point("light", Offset = (0, 0, 8m))
    Column -> point("light", Offset = (40cm, 0, 3.3m), Shine = Round, Reach = 14m, Bright = 0.45, Source = 25cm)
    Wide   -> point("light", Offset = (0, 0, 6m), Cone = (60deg, 80deg), Reach = 20m)
    Door   -> point("door")
}
)DCG");
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Source, TEXT("Lamps"), Grammar))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeRectLot(TEXT("Lamps"), FVector2D::ZeroVector, 0.0, 1200.0, 1000.0, 600.0);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, FDreamCityKit());
	const auto Find = [&Output](const FName Rule) { return Output.Points.FindByPredicate([Rule](const FDreamCityGrammarPoint& Point) { return Point.Rule == Rule; }); };
	const FDreamCityGrammarPoint* Street = Find(TEXT("Street"));
	const FDreamCityGrammarPoint* Column = Find(TEXT("Column"));
	const FDreamCityGrammarPoint* Wide = Find(TEXT("Wide"));
	const FDreamCityGrammarPoint* Door = Find(TEXT("Door"));
	if (!TestTrue(TEXT("four points marked"), Street && Column && Wide && Door))
	{
		return false;
	}
	TestTrue(TEXT("a light that says nothing is the night's street light, all of it"), Street->Light == FDreamCityLampLight());
	TestTrue(TEXT("nor does a point no light"), Door->Light == FDreamCityLampLight());
	const FDreamCityLampLight& Round = Column->Light;
	TestTrue(FString::Printf(TEXT("a column's: all round, 14 m, 0.45, from 25 cm (%s, %.0f, %.2f, %.0f)"), Round.Shine == EDreamCityShine::Round ? TEXT("Round") : TEXT("Down"),
		Round.Reach, Round.Bright, Round.Source), Round.bSaid && Round.Shine == EDreamCityShine::Round && FMath::IsNearlyEqual(Round.Reach, 1400.0f)
		&& FMath::IsNearlyEqual(Round.Bright, 0.45f) && FMath::IsNearlyEqual(Round.Source, 25.0f) && Round.OuterCone == 0.0f);
	const FDreamCityLampLight& Cone = Wide->Light;
	TestTrue(FString::Printf(TEXT("a wide one's: down, from 60 to 80 degrees, 20 m, as bright as the night's (%.0f, %.0f, %.0f, %.2f)"), Cone.InnerCone, Cone.OuterCone,
		Cone.Reach, Cone.Bright), Cone.bSaid && Cone.Shine == EDreamCityShine::Down && FMath::IsNearlyEqual(Cone.InnerCone, 60.0f)
		&& FMath::IsNearlyEqual(Cone.OuterCone, 80.0f) && FMath::IsNearlyEqual(Cone.Reach, 2000.0f) && Cone.Bright == 1.0f && Cone.Source == 0.0f);

	// Its mistakes.
	using namespace DreamCity::GrammarCodes;
	using DreamCityLampLightTests::Count;
	const auto Said = [](const TCHAR* Terminal, const TCHAR* Code)
	{
		const FString Text = FString::Printf(TEXT("grammar G(Kit = \"@dreamcity/kits/Box\")\n{\n    Lot -> %s\n}\n"), Terminal);
		return Count(DreamCity::Dcg::Compile(Text, TEXT("G.dcg")).Diagnostics, Code);
	};
	TestEqual(TEXT("how it shines, on a point no light"), Said(TEXT("point(\"door\", Reach = 3m)"), WrongArgument), 1);
	TestEqual(TEXT("a cone on one shining all round"), Said(TEXT("point(\"light\", Shine = Round, Cone = (10deg, 20deg))"), WrongArgument), 1);
	TestEqual(TEXT("a cone wider than a spot's"), Said(TEXT("point(\"light\", Cone = (50deg, 90deg))"), WrongArgument), 1);
	TestEqual(TEXT("a cone's inner wider than its outer"), Said(TEXT("point(\"light\", Cone = (50deg, 40deg))"), WrongArgument), 1);
	TestEqual(TEXT("a cone of one angle"), Said(TEXT("point(\"light\", Cone = 40deg)"), WrongArgument), 1);
	TestEqual(TEXT("reaching nowhere"), Said(TEXT("point(\"light\", Reach = 0m)"), WrongArgument), 1);
	TestEqual(TEXT("less bright than dark"), Said(TEXT("point(\"light\", Bright = -1)"), WrongArgument), 1);
	TestEqual(TEXT("a source smaller than nothing"), Said(TEXT("point(\"light\", Source = -5cm)"), WrongArgument), 1);
	TestEqual(TEXT("shining no way there is"), Said(TEXT("point(\"light\", Shine = Sideways)"), WrongArgument), 1);
	TestEqual(TEXT("and none where it is right"), Said(TEXT("point(\"light\", Shine = Down, Cone = (0deg, 80deg), Reach = 1cm, Bright = 0, Source = 0cm)"), WrongArgument), 0);
	return true;
}

#endif
