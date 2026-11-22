// Copyright DreamMoon. All Rights Reserved.

// How worn what a grammar lays is: as grimy as its rule says, else as its place is let go -- 1 - field.Upkeep, on a lot as the
// lot has it, along a road where it stands, on open ground as its lot has it -- with how high it stands over its ground; a
// decal on level ground only, and clean; and what a profile measures across its road for it.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGroundDressing.h"
#include "DreamCityLayout.h"
#include "DreamCityRandom.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTerrain.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityWearTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const Worn = TEXT(R"DCG(
grammar Worn
{
    Lot   -> Plain Said Up Spill Over
    Plain -> mesh(Kit.Panel, Fit = Center)
    Said  -> mesh(Kit.Panel, Fit = Center, Grime = 0.3)
    Up    -> mesh(Kit.Panel, Fit = Center, Offset = (0, 0, 2m))
    Spill -> mesh(Kit.Stain, Fit = Center)
    Over  -> mesh(Kit.Panel, Fit = Center, Grime = 1.5)
}

grammar Clean
{
    Lot -> mesh(Kit.Panel, Fit = Center, Grime = 0)
}

grammar Walls
{
    Lot      -> Ground Building
    Ground   -> mesh(Kit.Stain, Fit = Center)
    Building -> extrude(6m) comp(Faces) { Front: Wall  Top: Roof }
    Wall     -> mesh(Kit.Stain, Fit = Center)
    Roof     -> mesh(Kit.Stain, Fit = Center)
}

grammar Square
{
    Lot -> mesh(Kit.Panel, Fit = Center, Offset = (field.Wealth * 1m, 0, 0))
}

profile Along(Kit = "@test/kits/Worn")
{
    Section -> split(X) "[Walk][Road][Far]"
    Walk(Size = 3m) -> mesh(Kit.Panel, Fit = Center)
    Road(Size = 4m) -> split(X) "[Near][Off]"
    Near(Size = 2m) -> mesh(Kit.Panel, Fit = Center)
    Off(Size = 2m)  -> mesh(Kit.Panel, Fit = Center)
    Far(Size = 3m)  -> mesh(Kit.Panel, Fit = Center, Grime = 0)
}

profile Measured(Kit = "@test/kits/Worn")
{
    Section -> split(X) "[Cell]5"
    Cell(Size = 2m) -> Kerb Line
    Kerb -> mesh(Kit.Panel, Fit = Center, Grime = dist.kerb / 10m)
    Line -> mesh(Kit.Panel, Fit = Center, Grime = dist.line / 10m)
}
)DCG");

	FDreamCityKit WornKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Worn");
		Kit.AddSlot(TEXT("Panel"), FVector(100, 100, 100));
		FDreamCityKitSlot& Stain = Kit.AddSlot(TEXT("Stain"), FVector(40, 40, 1), FVector(20, 20, 0));
		Stain.bDecal = true;
		return Kit;
	}

	/** A city's fields as a test says them: along a road, Upkeep 0.4 on the right of the world's X axis, where Y is more than
	 *  0, and 0.9 on its left; on a lot, Upkeep 0.25 and Wealth 0.8. */
	struct FTestFields final : IDreamCityFields
	{
		virtual bool Sample(const FName Field, const FVector& Point, const FName Class, const int32 Layer, double& OutValue) const override
		{
			OutValue = Point.Y > 0.0 ? 0.4 : 0.9;
			return Field == DreamCity::Grammar::UpkeepField;
		}

		virtual bool SampleLot(const FName Field, const FDreamCityLot& Lot, double& OutValue) const override
		{
			OutValue = Field == DreamCity::Grammar::UpkeepField ? 0.25 : 0.8;
			return Field == DreamCity::Grammar::UpkeepField || Field == TEXT("Wealth");
		}
	};

	/** A road 10 m between its street lines along the world's X, 20 m long, its carriageway the middle 4 m, its sidewalks 15 cm
	 *  up; the right street line, where its section's X starts, along Y = 5 m. */
	FDreamCityRoadSection Straight()
	{
		FDreamCityRoadSection Section;
		Section.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("Worn road")).Build();
		Section.Seed = DreamCity::SeedFor(CityRoot(), Section.Id);
		Section.Width = 1000;
		Section.Length = 2000;
		Section.Road = FDreamCityDeformCurve::Through({ FVector::ZeroVector, FVector(2000, 0, 0) }, { 0.0, 2000.0 });
		Section.Right = 500;
		Section.Kerb = 15;
		Section.RoadFrom = 300;
		Section.RoadTo = 700;
		return Section;
	}

	const FDreamCityGrammarInstance* ByRule(const FDreamCityGrammarOutput& Output, const FName Rule)
	{
		return Output.Instances.FindByPredicate([Rule](const FDreamCityGrammarInstance& Each) { return Each.Rule == Rule; });
	}

	bool Is(const FDreamCityGrammarInstance* Instance, const float Grime, const float Rise)
	{
		return Instance && FMath::IsNearlyEqual(Instance->Grime, Grime, 1e-6f) && FMath::IsNearlyEqual(Instance->Rise, Rise, 1e-3f);
	}
}

namespace DreamCityWearTests
{
	using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWearLotTest, "DreamCity.Grammar.Grime.APieceIsAsGrimyAsItsRuleSaysElseAsItsLotIsLetGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWearLotTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = WornKit();
	FDreamCityGrammarIR Grammar;
	FDreamCityGrammarIR Clean;
	if (!CompileGrammar(*this, Worn, TEXT("Worn"), Grammar, &Kit) || !CompileGrammar(*this, Worn, TEXT("Clean"), Clean, &Kit))
	{
		return false;
	}
	TestTrue(TEXT("a grammar with a piece that says no grime reads Upkeep"), DreamCity::Grammar::FieldsRead(Grammar).Contains(DreamCity::Grammar::UpkeepField));
	TestFalse(TEXT("one whose every piece says reads none"), DreamCity::Grammar::FieldsRead(Clean).Contains(DreamCity::Grammar::UpkeepField));

	// On a lot 1.2 m up; first in a city with no field Upkeep, then in a district let go to 0.2.
	FDreamCityLot Lot = MakeRectLot(TEXT("Worn"), FVector2D::ZeroVector, 0, 1000, 1000, 900);
	Lot.BaseZ = 120;
	const FDreamCityGrammarOutput Kept = ExpandForTest(Lot, Grammar, Kit);
	Lot.Fields.Add(DreamCity::Grammar::UpkeepField, 0.2);
	const FDreamCityGrammarOutput LetGo = ExpandForTest(Lot, Grammar, Kit);

	TestTrue(TEXT("with no Upkeep a piece is clean, standing on its lot"), Is(ByRule(Kept, TEXT("Plain")), 0.0f, 0.0f));
	TestTrue(TEXT("as grimy as its rule says"), Is(ByRule(Kept, TEXT("Said")), 0.3f, 0.0f));
	TestTrue(TEXT("2 m over its lot's base"), Is(ByRule(Kept, TEXT("Up")), 0.0f, 200.0f));
	TestTrue(TEXT("let go, a piece is as grimy as its lot is let go"), Is(ByRule(LetGo, TEXT("Plain")), 0.8f, 0.0f) && Is(ByRule(LetGo, TEXT("Up")), 0.8f, 200.0f));
	TestTrue(TEXT("unless its rule says otherwise"), Is(ByRule(LetGo, TEXT("Said")), 0.3f, 0.0f));
	TestTrue(TEXT("a decal is clean whatever its lot"), Is(ByRule(LetGo, TEXT("Spill")), 0.0f, 0.0f) && Is(ByRule(Kept, TEXT("Spill")), 0.0f, 0.0f));
	TestTrue(TEXT("grime over 1 is 1"), Is(ByRule(LetGo, TEXT("Over")), 1.0f, 0.0f));
	TestTrue(TEXT("and is said"), HasDiagnostic(LetGo.Diagnostics, DreamCity::GrammarCodes::BadValue));
	TestFalse(TEXT("a city with no Upkeep is not told it has none"), HasDiagnostic(Kept.Diagnostics, DreamCity::GrammarCodes::MissingField));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWearRoadTest, "DreamCity.Streets.Grime.APieceAlongARoadIsAsGrimyAsWhereItStandsIsLetGo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWearRoadTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = WornKit();
	FDreamCityGrammarIR Profile;
	if (!CompileGrammar(*this, Worn, TEXT("Along"), Profile, &Kit))
	{
		return false;
	}
	const FTestFields Fields;
	FDreamCityExpandOptions Options;
	Options.Fields = &Fields;
	const FDreamCityGrammarOutput Output = DreamCity::Grammar::ExpandProfile(Straight(), Profile, Kit, Options);
	// The sidewalk and the near half of the carriageway on the right of the road, let go to 0.4; the far half kept to 0.9.
	TestTrue(TEXT("the sidewalk's piece, a kerb up and on it"), Is(ByRule(Output, TEXT("Walk")), 0.6f, 0.0f)
		&& FMath::IsNearlyEqual(ByRule(Output, TEXT("Walk"))->Transform.GetLocation().Z, 15.0, 1e-6));
	TestTrue(TEXT("the carriageway's on the right, on it"), Is(ByRule(Output, TEXT("Near")), 0.6f, 0.0f)
		&& FMath::IsNearlyEqual(ByRule(Output, TEXT("Near"))->Transform.GetLocation().Z, 0.0, 1e-6));
	TestTrue(TEXT("on the left, kept"), Is(ByRule(Output, TEXT("Off")), 0.1f, 0.0f));
	TestTrue(TEXT("one that says, as it says"), Is(ByRule(Output, TEXT("Far")), 0.0f, 0.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWearMeasuredTest, "DreamCity.Streets.Profiles.AProfileMeasuresAcrossItsRoadToTheKerbsAndTheStreetLines",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWearMeasuredTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = WornKit();
	FDreamCityGrammarIR Profile;
	if (!CompileGrammar(*this, Worn, TEXT("Measured"), Profile, &Kit))
	{
		return false;
	}
	// Five cells 2 m across, their middles 1 m, 3 m, 5 m, 7 m and 9 m from the right street line; the kerbs at 3 m and 7 m.
	const FDreamCityGrammarOutput Output = DreamCity::Grammar::ExpandProfile(Straight(), Profile, Kit);
	TArray<float> Kerb;
	TArray<float> Line;
	for (const FDreamCityGrammarInstance& Instance : Output.Instances)
	{
		(Instance.Rule == TEXT("Kerb") ? Kerb : Line).Add(FMath::RoundToFloat(Instance.Grime * 1000.0f));
	}
	TestTrue(TEXT("to the nearer kerb, cm"), Kerb == TArray<float>{ 200.0f, 0.0f, 200.0f, 0.0f, 200.0f });
	TestTrue(TEXT("to the nearer street line, cm"), Line == TArray<float>{ 100.0f, 300.0f, 500.0f, 300.0f, 100.0f });
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWearDecalTest, "DreamCity.Grammar.Decal.ADecalLiesOnLevelGroundAndNoneUpAWall",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWearDecalTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = WornKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Worn, TEXT("Walls"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityGrammarOutput Output = ExpandForTest(MakeRectLot(TEXT("Walled"), FVector2D::ZeroVector, 0, 1000, 1000, 900), Grammar, Kit);
	TestTrue(TEXT("on the ground and on the flat roof"), ByRule(Output, TEXT("Ground")) && ByRule(Output, TEXT("Roof")) && Output.Instances.Num() == 2);
	TestNull(TEXT("none up the front wall"), ByRule(Output, TEXT("Wall")));
	TestTrue(TEXT("which is said"), HasDiagnostic(Output.Diagnostics, DreamCity::GrammarCodes::DecalNotLevel));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityWearGroundTest, "DreamCity.Grammar.Fields.GroundDressedAsALotReadsTheCitysFieldsAsItsLotHasThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityWearGroundTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = WornKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Worn, TEXT("Square"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeRectLot(TEXT("Square"), FVector2D::ZeroVector, 0, 1000, 1000, 0);
	FDreamCityDressingGround Ground;
	Ground.Rings.Add(Lot.Polygon);
	const FDreamCityLayout Layout;
	const FDreamCityFittedGround Fitted(Layout);
	const FTestFields Fields;
	FDreamCityExpandOptions Options;
	Options.Fields = &Fields;
	const FDreamCityDressedStreet Read = DreamCity::DressGround(Layout, Fitted, Lot, Ground, INDEX_NONE, false, EDreamCityDressingSource::Plaza, Grammar, Kit, Options);
	const FDreamCityDressedStreet Unread = DreamCity::DressGround(Layout, Fitted, Lot, Ground, INDEX_NONE, false, EDreamCityDressingSource::Plaza, Grammar, Kit);
	if (!TestTrue(TEXT("the square is dressed"), Read.Output.Instances.Num() == 1 && Unread.Output.Instances.Num() == 1))
	{
		return false;
	}
	const double Moved = Read.Output.Instances[0].Transform.GetLocation().X - Unread.Output.Instances[0].Transform.GetLocation().X;
	TestTrue(FString::Printf(TEXT("its grammar reads the field Wealth as the lot has it (%.3f cm)"), Moved), FMath::IsNearlyEqual(Moved, 80.0, 1e-6));
	TestTrue(TEXT("and its piece is as grimy as the lot is let go"), FMath::IsNearlyEqual(Read.Output.Instances[0].Grime, 0.75f, 1e-6f));
	TestTrue(TEXT("with no fields to read, none is"), HasDiagnostic(Unread.Output.Diagnostics, DreamCity::GrammarCodes::MissingField)
		&& Unread.Output.Instances[0].Grime == 0.0f);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
