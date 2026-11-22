// Copyright DreamMoon. All Rights Reserved.

// A street profile's scatter: laid over the straightened road from where the road starts, so that a road made longer at its
// end, or dressed in pieces, is strewn alike where it was; bent onto the road with the rest of what the profile lays, on the
// sidewalk a kerb up; and thinned by how far each place is from the kerb.

#include "DreamCityDcgCompiler.h"
#include "DreamCityRandom.h"
#include "DreamCityStreetProfiles.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStreetScatterTests
{
	using namespace DreamCityTests::Grammar;

	/** Leaves all over the right sidewalk, and on the carriageway only within a metre of a kerb. */
	const TCHAR* const Strewn = TEXT(R"DCG(
profile Strewn(Kit = "@test/kits/Strewn")
{
    Section -> split(X) "[Walk][Road][Far]"
    Walk(Size = 3m) -> scatter(Spacing = 60cm, Margin = 10cm) Leaf
    Road(Size = 4m) -> scatter(Spacing = 60cm, Density = dist.kerb < 1m ? 1 : 0, Margin = 10cm) Leaf
    Far(Size = 3m) -> nil
    Leaf -> mesh(Kit.Leaf, Fit = Center)
}
)DCG");

	FDreamCityKit LeafKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("Strewn");
		Kit.AddSlot(TEXT("Leaf"), FVector(12, 8, 1), FVector(6, 4, 0));
		return Kit;
	}

	/**
	 * A road 10 m between its street lines, its carriageway the middle 4 m, its sidewalks 15 cm up: Length along its
	 * centreline, 20 m along X and then turning 30 degrees for the rest; named Name, and starting U along the road it is a
	 * piece of.
	 */
	FDreamCityStreetPiece RoadOf(const TCHAR* Name, const double Length, const double U = 0.0)
	{
		FDreamCityStreetPiece Piece;
		const double Turn = FMath::DegreesToRadians(30.0);
		Piece.Points = { FVector::ZeroVector, FVector(2000, 0, 0), FVector(2000 + (Length - 2000) * FMath::Cos(Turn), (Length - 2000) * FMath::Sin(Turn), 0) };
		Piece.Stations = { 0.0, 2000.0, Length };
		Piece.Right = 500;
		FDreamCityRoadSection& Section = Piece.Section;
		Section.Id = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(Name).Build();
		Section.Seed = DreamCity::SeedFor(CityRoot(), Section.Id);
		Section.Width = 1000;
		Section.Length = Length;
		Section.Road = FDreamCityDeformCurve::Through(Piece.Points, Piece.Stations);
		Section.Right = 500;
		Section.Kerb = 15;
		Section.RoadFrom = 300;
		Section.RoadTo = 700;
		Section.Values.Add(DreamCity::RoadValues::U, U);
		return Piece;
	}

	FDreamCityExpandOptions Recorded()
	{
		FDreamCityExpandOptions Options;
		Options.bRecordPaths = true;
		return Options;
	}

	bool SameTransform(const FTransform& A, const FTransform& B)
	{
		return A.GetTranslation() == B.GetTranslation() && A.GetScale3D() == B.GetScale3D() && A.GetRotation().X == B.GetRotation().X
			&& A.GetRotation().Y == B.GetRotation().Y && A.GetRotation().Z == B.GetRotation().Z && A.GetRotation().W == B.GetRotation().W;
	}
}

namespace DreamCityStreetScatterTests
{
	using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetScatterBentTest, "DreamCity.Streets.Scatter.WhatAProfileStrewsIsBentOntoItsRoadAndStandsOnItsSidewalk",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetScatterBentTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Profile;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Profile, &Kit))
	{
		return false;
	}
	const FDreamCityStreetPiece Road = RoadOf(TEXT("Bent"), 4000);
	const FDreamCityGrammarOutput Straight = DreamCity::Grammar::ExpandProfile(Road.Section, Profile, Kit, Recorded());
	const FDreamCityGrammarOutput Output = DreamCity::DressStreet(Road, Profile, Kit, Recorded());
	TestTrue(FString::Printf(TEXT("nothing to say (%s)"), *DescribeDiagnostics(Output.Diagnostics)), Output.Diagnostics.IsEmpty());
	if (!TestEqual(TEXT("bent, it lays what it lays straight"), Output.Instances.Num(), Straight.Instances.Num()))
	{
		return false;
	}
	int32 Walk = 0;
	int32 Carriageway = 0;
	int32 Astray = 0;
	int32 Unbent = 0;
	for (int32 Index = 0; Index < Output.Instances.Num(); ++Index)
	{
		const FDreamCityGrammarInstance& Leaf = Straight.Instances[Index];
		const bool bWalk = Leaf.Path.Contains(TEXT("/Walk"));
		const FVector At = Leaf.Transform.GetLocation();
		// Straightened, the sidewalk's leaves lie 10 cm to 2.9 m from its street line, inside its margin, 15 cm up on it; the
		// carriageway's within a metre of either kerb, at 3 m and 7 m, on it.
		const bool bWhere = bWalk ? At.X > 10.0 && At.X < 290.0 && FMath::IsNearlyEqual(At.Z, 15.0, 1e-6)
			: ((At.X > 310.0 && At.X < 400.0) || (At.X > 600.0 && At.X < 690.0)) && FMath::IsNearlyEqual(At.Z, 0.0, 1e-6);
		Astray += bWhere && FMath::IsNearlyZero(Leaf.Rise, 1e-4f) ? 0 : 1;
		// And each is bent onto the road from where it lay straight.
		const FVector Bent = Road.Bend(Leaf.Transform).GetLocation();
		Unbent += Output.Instances[Index].Instance == Leaf.Instance && Output.Instances[Index].Transform.GetLocation().Equals(Bent, 0.01)
			&& Output.Instances[Index].Rise == Leaf.Rise ? 0 : 1;
		Walk += bWalk ? 1 : 0;
		Carriageway += bWalk ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("leaves on the sidewalk (%d) and by the kerbs (%d)"), Walk, Carriageway), Walk > 150 && Carriageway > 80);
	TestEqual(TEXT("each where it was strewn, on what it was strewn on"), Astray, 0);
	TestEqual(TEXT("each bent onto the road from there"), Unbent, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetScatterLongerTest, "DreamCity.Streets.Scatter.ARoadMadeLongerAtItsEndIsStrewnAsItWasBefore",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetScatterLongerTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Profile;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Profile, &Kit))
	{
		return false;
	}
	const FDreamCityGrammarOutput Short = DreamCity::Grammar::ExpandProfile(RoadOf(TEXT("Longer"), 4000).Section, Profile, Kit, Recorded());
	const FDreamCityGrammarOutput Long = DreamCity::Grammar::ExpandProfile(RoadOf(TEXT("Longer"), 4500).Section, Profile, Kit, Recorded());
	TMap<FDreamCityId, FTransform> Was;
	for (const FDreamCityGrammarInstance& Leaf : Short.Instances)
	{
		if (Leaf.Transform.GetLocation().Y < 3900.0)
		{
			Was.Add(Leaf.Instance, Leaf.Transform);
		}
	}
	int32 Kept = 0;
	int32 Changed = 0;
	for (const FDreamCityGrammarInstance& Leaf : Long.Instances)
	{
		if (Leaf.Transform.GetLocation().Y < 3900.0)
		{
			const FTransform* Found = Was.Find(Leaf.Instance);
			const bool bSame = Found && SameTransform(*Found, Leaf.Transform);
			Kept += bSame ? 1 : 0;
			Changed += bSame ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("short of where it was made longer the road is strewn as it was (%d leaves)"), Kept), Kept > 200);
	TestEqual(TEXT("none moving, coming or going"), Changed + (Was.Num() - Kept), 0);
	TestTrue(TEXT("and its new length is strewn"), Long.Instances.Num() > Short.Instances.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetScatterPiecesTest, "DreamCity.Streets.Scatter.PiecesOfARoadAreStrewnFromWhereTheRoadStarts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetScatterPiecesTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = LeafKit();
	FDreamCityGrammarIR Profile;
	if (!CompileGrammar(*this, Strewn, TEXT("Strewn"), Profile, &Kit))
	{
		return false;
	}
	// The road whole, and its second half dressed as a piece of its own, starting 20 m along it.
	const FDreamCityGrammarOutput Whole = DreamCity::Grammar::ExpandProfile(RoadOf(TEXT("Whole"), 4000).Section, Profile, Kit, Recorded());
	const FDreamCityGrammarOutput Half = DreamCity::Grammar::ExpandProfile(RoadOf(TEXT("Half"), 2000, 2000.0).Section, Profile, Kit, Recorded());
	TArray<FVector> Along;
	for (const FDreamCityGrammarInstance& Leaf : Whole.Instances)
	{
		const FVector At = Leaf.Transform.GetLocation();
		if (At.Y > 2010.0 && At.Y < 3990.0)
		{
			Along.Add(At - FVector(0.0, 2000.0, 0.0));
		}
	}
	int32 Astray = 0;
	for (const FDreamCityGrammarInstance& Leaf : Half.Instances)
	{
		const FVector At = Leaf.Transform.GetLocation();
		Astray += Along.ContainsByPredicate([&At](const FVector& Each) { return Each.Equals(At, 1e-6); }) ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("the half strewn as the whole is there (%d leaves of %d)"), Half.Instances.Num(), Along.Num()),
		Half.Instances.Num() > 100 && Half.Instances.Num() == Along.Num());
	TestEqual(TEXT("each leaf of it where the whole road has one"), Astray, 0);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
