// Copyright DreamMoon. All Rights Reserved.

// Fit = Deform in a grammar: in a straight scope a piece laid with it is a stretched one to the bit; a facade round a
// bend carries the curve its pieces are bent along, each still laid on its chord for whatever cannot bend a mesh.

#include "DreamCityBuildings.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

using namespace DreamCityTests::Grammar;

namespace DreamCityDeformTests
{
	/** A lot fronting a street that curves round 40 degrees of a 25 m circle, drawn as six edges, 15 m deep. */
	FDreamCityLot CurvedLot(TArray<FVector2D>& OutFront)
	{
		constexpr double Radius = 2500.0;
		constexpr double Depth = 1500.0;
		const auto On = [](const double Distance, const double Degrees)
		{
			const double Radians = FMath::DegreesToRadians(Degrees);
			return FVector2D(FMath::Cos(Radians), FMath::Sin(Radians)) * Distance;
		};
		TArray<FVector2D> Polygon;
		TArray<EDreamCityEdgeCategory> Categories;
		for (int32 Step = 0; Step <= 6; ++Step)
		{
			Polygon.Add(On(Radius, 250.0 + Step * 40.0 / 6.0));
			Categories.Add(Step < 6 ? EDreamCityEdgeCategory::Front : EDreamCityEdgeCategory::Side);
		}
		OutFront = Polygon;
		Polygon.Add(On(Radius - Depth, 290.0));
		Categories.Add(EDreamCityEdgeCategory::Back);
		Polygon.Add(On(Radius - Depth, 250.0));
		Categories.Add(EDreamCityEdgeCategory::Side);
		FDreamCityLot Lot = MakeLot(TEXT("Curved"), Polygon, Categories, 1000.0);
		const FDreamCityId Street = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("curved street")).Build();
		for (int32 Edge = 0; Edge < 6; ++Edge)
		{
			Lot.Edges[Edge].Neighbor = Street;
		}
		return Lot;
	}

	double FromFront(const TArray<FVector2D>& Front, const FVector& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Front.Num(); ++Index)
		{
			const FVector Closest = FMath::ClosestPointOnSegment(FVector(Point.X, Point.Y, 0.0), FVector(Front[Index], 0.0), FVector(Front[Index + 1], 0.0));
			Nearest = FMath::Min(Nearest, FVector::Dist2D(Closest, Point));
		}
		return Nearest;
	}

	/** A bay of 5 m along every front with a pane of the kit's laid in it, the kind of fit given. */
	FString PaneSource(const TCHAR* Name, const TCHAR* Fit)
	{
		return FString::Printf(TEXT(R"DCG(grammar %s(Kit = "@test/kits/Deform")
{
    Lot  -> extrude(10m) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: S }
    F -> split(X, Fit = Pitch) "[Bay]*"
    Bay(Size = 5m) -> mesh(Kit.Pane, Fit = %s)
    S -> nil
}
)DCG"), Name, Fit);
	}

	FDreamCityKit PaneKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Deform");
		// A panel 1 m by 1 m standing 20 cm out of its face.
		Kit.AddSlot(TEXT("Pane"), FVector(100, 100, 20));
		return Kit;
	}

	/** Whether two transforms are the same to the bit. */
	bool SameTransform(const FTransform& A, const FTransform& B)
	{
		return A.GetTranslation() == B.GetTranslation() && A.GetScale3D() == B.GetScale3D() && A.GetRotation().Equals(B.GetRotation(), 0.0);
	}
}

using namespace DreamCityDeformTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformStraightTest, "DreamCity.Grammar.Deform.InAStraightScopeDeformIsStretch",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformStraightTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = PaneKit();
	FDreamCityGrammarIR Deformed;
	FDreamCityGrammarIR Stretched;
	if (!CompileGrammar(*this, PaneSource(TEXT("Deformed"), TEXT("Deform")), TEXT("Deformed"), Deformed, &Kit) || !CompileGrammar(*this, PaneSource(TEXT("Stretched"), TEXT("Stretch")), TEXT("Stretched"), Stretched, &Kit))
	{
		return false;
	}
	TestEqual(TEXT("the checker keeps the fit"), Deformed.Rules[Deformed.Symbols[Deformed.FindSymbol(TEXT("Bay"))].Rules[0]].Terminal.Fit, EDreamCityMeshFit::Deform);

	// A rectangular lot has straight fronts: nothing to bend.
	const FDreamCityLot Lot = MakeRectLot(TEXT("Straight"), FVector2D(1000, -2000), 20, 2400, 1800, 1500);
	const FDreamCityGrammarOutput DeformedOut = ExpandForTest(Lot, Deformed, Kit);
	const FDreamCityGrammarOutput StretchedOut = ExpandForTest(Lot, Stretched, Kit);
	TestFalse(TEXT("expands"), DeformedOut.HasErrors());
	TestTrue(TEXT("the same bays, panes and all"), DeformedOut.Instances.Num() > 0);

	// Almost no piece is bent, so what bends one is not in each: an instance holds a number, and a placed piece a pointer.
	AddInfo(FString::Printf(TEXT("an instance is %d bytes, a placed piece %d"), static_cast<int32>(sizeof(FDreamCityGrammarInstance)), static_cast<int32>(sizeof(FDreamCityPlacedPiece))));
	TestTrue(TEXT("a piece the grammar placed is not weighed down by how it might be bent"), sizeof(FDreamCityGrammarInstance) < 3 * sizeof(FTransform));
	TestTrue(TEXT("nor is a piece placed"), sizeof(FDreamCityPlacedPiece) < 3 * sizeof(FTransform));
	FString Difference;
	TestTrue(FString::Printf(TEXT("a pane laid with Deform is a stretched one to the bit (%s)"), *Difference), AreBitIdentical(DeformedOut, StretchedOut, Difference));
	for (const FDreamCityGrammarInstance& Instance : DeformedOut.Instances)
	{
		TestEqual(TEXT("and is bent by nothing"), Instance.Deform, static_cast<int32>(INDEX_NONE));
	}

	// A front of two edges that run on straight is one face round a bend that does not turn: straight too.
	FDreamCityLot Flat = MakeLot(TEXT("Flat"), { FVector2D(0, 0), FVector2D(1200, 0), FVector2D(2400, 0), FVector2D(2400, 1800), FVector2D(0, 1800) },
		{ EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side }, 1500);
	Flat.Edges[1].Neighbor = Flat.Edges[0].Neighbor;
	const FDreamCityGrammarOutput Collinear = ExpandForTest(Flat, Deformed, Kit);
	TestTrue(TEXT("with its panes"), Collinear.Instances.Num() > 0);
	for (const FDreamCityGrammarInstance& Instance : Collinear.Instances)
	{
		TestEqual(TEXT("a bend that does not turn bends nothing"), Instance.Deform, static_cast<int32>(INDEX_NONE));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformBendTest, "DreamCity.Grammar.Deform.AFrontRoundABendCarriesTheCurveItsPanesAreBentAlong",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformBendTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = PaneKit();
	FDreamCityGrammarIR Deformed;
	FDreamCityGrammarIR Stretched;
	FDreamCityGrammarIR Asset;
	const FString AssetSource = PaneSource(TEXT("Asset"), TEXT("Deform")).Replace(TEXT("mesh(Kit.Pane, Fit = Deform)"), TEXT("mesh(\"/Engine/BasicShapes/Cube\", Fit = Deform)"));
	if (!CompileGrammar(*this, PaneSource(TEXT("Deformed"), TEXT("Deform")), TEXT("Deformed"), Deformed, &Kit) || !CompileGrammar(*this, PaneSource(TEXT("Stretched"), TEXT("Stretch")), TEXT("Stretched"), Stretched, &Kit)
		|| !CompileGrammar(*this, AssetSource, TEXT("Asset"), Asset, &Kit))
	{
		return false;
	}
	TArray<FVector2D> Front;
	const FDreamCityLot Lot = CurvedLot(Front);
	const FDreamCityGrammarOutput DeformedOut = ExpandForTest(Lot, Deformed, Kit);
	const FDreamCityGrammarOutput StretchedOut = ExpandForTest(Lot, Stretched, Kit);
	TestFalse(TEXT("expands"), DeformedOut.HasErrors());
	if (!TestEqual(TEXT("four bays round the bend"), DeformedOut.Instances.Num(), 4) || !TestEqual(TEXT("as a stretched fit has them"), StretchedOut.Instances.Num(), 4))
	{
		return false;
	}

	// What bends a pane is in the output's table, one entry for each pane that is bent, in order.
	TestEqual(TEXT("an entry for each of the four"), DeformedOut.Deforms.Num(), 4);
	TestEqual(TEXT("and none for the stretched ones"), StretchedOut.Deforms.Num(), 0);
	for (int32 Index = 0; Index < 4; ++Index)
	{
		const FDreamCityGrammarInstance& Pane = DeformedOut.Instances[Index];
		TestTrue(FString::Printf(TEXT("pane %d lies on the same chord as a stretched one"), Index), SameTransform(Pane.Transform, StretchedOut.Instances[Index].Transform));
		if (!TestEqual(TEXT("it names its entry"), Pane.Deform, Index))
		{
			return false;
		}
		const FDreamCityGrammarDeform& Bend = DeformedOut.Deforms[Pane.Deform];
		TestTrue(FString::Printf(TEXT("and carries the curve it is bent along (%d joints)"), Bend.Curve.Points.Num()), !Bend.Curve.IsEmpty() && !Bend.Curve.IsRigid());
		TestEqual(TEXT("the stretched one is bent by nothing"), StretchedOut.Instances[Index].Deform, static_cast<int32>(INDEX_NONE));
		TestTrue(TEXT("only the joints it stands on"), Bend.Curve.Points.Num() < 7);

		// The pane's box in the world: its foot on the front, 20 cm out at the back, and a bay of 4.36 m, 10 m up.
		const FVector Box(100.0, 100.0, 20.0);
		for (int32 Corner = 0; Corner < 8; ++Corner)
		{
			const FVector Local = Box * FVector(Corner & 1, (Corner >> 1) & 1, (Corner >> 2) & 1);
			const FVector World = Bend.Curve.Map(Bend.Straight.TransformPosition(Local));
			const double Out = FromFront(Front, World);
			TestTrue(FString::Printf(TEXT("pane %d corner %d is %g cm out of the front"), Index, Corner, Out), (Corner & 4) ? FMath::IsNearlyEqual(Out, 20.0, 0.1) : Out < 1e-3);
			TestTrue(TEXT("at its height"), FMath::IsNearlyEqual(World.Z, (Corner & 2) ? 1000.0 : 0.0, 1e-6));
		}

		// Continuous across every joint of its curve, at the depth of the pane.
		for (int32 Joint = 1; Joint + 1 < Bend.Curve.Points.Num(); ++Joint)
		{
			const double At = Bend.Curve.Stations[Joint];
			TestTrue(TEXT("one surface across a joint"), AreNear(Bend.Curve.Map(FVector(At - 1e-7, -20.0, 300.0)), Bend.Curve.Map(FVector(At + 1e-7, -20.0, 300.0)), 1e-5));
		}

		// The next bay starts where this one ends, at every depth: no gap, no overlap.
		if (Index + 1 < 4)
		{
			const FDreamCityGrammarDeform& Next = DeformedOut.Deforms[DeformedOut.Instances[Index + 1].Deform];
			for (const double Depth : { 0.0, 20.0 })
			{
				const FVector End = Bend.Curve.Map(Bend.Straight.TransformPosition(FVector(Box.X, 0.0, Depth)));
				const FVector Start = Next.Curve.Map(Next.Straight.TransformPosition(FVector(0.0, 0.0, Depth)));
				TestTrue(FString::Printf(TEXT("bay %d ends where the next begins, %g cm out"), Index, Depth), AreNear(End, Start, 1e-3));
			}
		}
	}

	// A piece of an asset path has no size to say which joints it reaches: it carries them all.
	const FDreamCityGrammarOutput AssetOut = ExpandForTest(Lot, Asset, Kit);
	if (TestEqual(TEXT("a pane of an asset in every bay"), AssetOut.Instances.Num(), 4))
	{
		for (const FDreamCityGrammarInstance& Instance : AssetOut.Instances)
		{
			if (TestTrue(TEXT("bent"), AssetOut.Deforms.IsValidIndex(Instance.Deform)))
			{
				TestEqual(TEXT("all seven joints of the front"), AssetOut.Deforms[Instance.Deform].Curve.Points.Num(), 7);
			}
		}
	}

	// The same lot expands to the same bits again.
	FString Difference;
	TestTrue(FString::Printf(TEXT("a pure function of its inputs (%s)"), *Difference), AreBitIdentical(DeformedOut, ExpandForTest(Lot, Deformed, Kit), Difference));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
