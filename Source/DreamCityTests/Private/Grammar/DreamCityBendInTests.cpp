// Copyright DreamMoon. All Rights Reserved.

// scope.bend_in: how far, in all, the outline under a scope on a face round a bend turns in at its corners within the scope
// -- a lot's front bending 10 degrees in, the one 4 m part of it the corner lies under reads 10, the rest 0; bending out,
// none.

#include "DreamCityDcgCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBendInTests
{
	using namespace DreamCityTests::Grammar;

	const TCHAR* const BendSource = TEXT(R"DCG(grammar Bends
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Front  Side: nil  Back: nil }
    Front when scope.bend_in > 0deg -> split(X) "[Part]*"
    Front -> poly(Material = "straight_face")
    Part(Size = 4m) when scope.bend_in > 9deg && scope.bend_in < 11deg -> poly(Material = "in")
    Part -> poly(Material = "straight")
}
)DCG");

	/** How many scopes gave polygons of Material: a polygon on a face round a bend is cut where its edges meet, one scope's
	 *  polygon in two. */
	int32 Count(const FDreamCityGrammarOutput& Output, const TCHAR* Material)
	{
		TSet<FString> Scopes;
		for (const FDreamCityGrammarPolygon& Polygon : Output.Polygons)
		{
			if (Polygon.Material == FName(Material))
			{
				Scopes.Add(Polygon.Scope.ToString());
			}
		}
		return Scopes.Num();
	}

	/** A lot 20 m along its front, the front's second half turned Turn degrees from its first at 10 m: out, positive. */
	FDreamCityLot Bent(const TCHAR* Name, const double Turn)
	{
		const double Radians = FMath::DegreesToRadians(Turn);
		const FVector2D Corner(1000.0, 0.0);
		const FVector2D End = Corner + FVector2D(FMath::Cos(Radians), FMath::Sin(Radians)) * 1000.0;
		FDreamCityLot Lot = MakeLot(Name, { FVector2D(0, 0), Corner, End, FVector2D(End.X, 1500.0), FVector2D(0, 1500.0) },
			{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side }, 900.0);
		// One street along both halves of the front: one face round the bend.
		const FDreamCityId Street = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("bent street")).Build();
		Lot.Edges[0].Neighbor = Street;
		Lot.Edges[1].Neighbor = Street;
		return Lot;
	}
}

namespace DreamCityBendInTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBendInTest, "DreamCity.Grammar.Comp.AScopeReadsHowFarItsBendTurnsIn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBendInTest::RunTest(const FString& Parameters)
{
	FDreamCityGrammarIR Bends;
	if (!CompileGrammar(*this, BendSource, TEXT("Bends"), Bends))
	{
		return false;
	}
	const FDreamCityKit NoKit;
	// Bending 10 degrees in: one face round the bend, the part the corner lies under reading 10, the other four none.
	const FDreamCityGrammarOutput In = ExpandForTest(Bent(TEXT("In"), -10.0), Bends, NoKit);
	TestEqual(TEXT("bending in: the part over the corner reads how far it turns in"), Count(In, TEXT("in")), 1);
	TestEqual(TEXT("the others none"), Count(In, TEXT("straight")), 4);
	TestEqual(TEXT("the face round the bend reads it"), Count(In, TEXT("straight_face")), 0);
	// Bending 10 degrees out: one face round it too, and nothing turning in.
	const FDreamCityGrammarOutput Out = ExpandForTest(Bent(TEXT("Out"), 10.0), Bends, NoKit);
	TestEqual(TEXT("bending out: nothing turns in"), Count(Out, TEXT("straight_face")), 1);
	TestEqual(TEXT("so no part"), Count(Out, TEXT("in")) + Count(Out, TEXT("straight")), 0);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
