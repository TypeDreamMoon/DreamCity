// Copyright DreamMoon. All Rights Reserved.

// Fit = Deform in a grammar: in a straight scope a piece laid with it is a stretched one to the bit; a facade round a
// bend carries the curve its pieces are bent along, each still laid on its chord for whatever cannot bend a mesh; and a
// point round a bend stands where it is on the front, not on the chord of its scope's box.

#include "DreamCityBuildings.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDeformTests
{
	using namespace DreamCityTests::Grammar;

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
		// A wider one, a wall 10 cm deep, and a window 3 m wide that stands out of it.
		Kit.AddSlot(TEXT("Wide"), FVector(300, 100, 20));
		Kit.AddSlot(TEXT("Wall"), FVector(100, 100, 10));
		Kit.AddSlot(TEXT("Window"), FVector(300, 100, 20));
		return Kit;
	}

	/** Whether two transforms are the same to the bit. */
	bool SameTransform(const FTransform& A, const FTransform& B)
	{
		return A.GetTranslation() == B.GetTranslation() && A.GetScale3D() == B.GetScale3D() && A.GetRotation().Equals(B.GetRotation(), 0.0);
	}

	/** CurvedLot turned inside out: its front runs the other way round the circle, the lot outside it, so the face is
	 *  hollow where CurvedLot's is round. The same six edges and 40 degrees. */
	FDreamCityLot HollowLot(TArray<FVector2D>& OutFront)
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
			Polygon.Add(On(Radius, 290.0 - Step * 40.0 / 6.0));
			Categories.Add(Step < 6 ? EDreamCityEdgeCategory::Front : EDreamCityEdgeCategory::Side);
		}
		OutFront = Polygon;
		Polygon.Add(On(Radius + Depth, 250.0));
		Categories.Add(EDreamCityEdgeCategory::Back);
		Polygon.Add(On(Radius + Depth, 290.0));
		Categories.Add(EDreamCityEdgeCategory::Side);
		FDreamCityLot Lot = MakeLot(TEXT("Hollow"), Polygon, Categories, 1000.0);
		const FDreamCityId Street = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("hollow street")).Build();
		for (int32 Edge = 0; Edge < 6; ++Edge)
		{
			Lot.Edges[Edge].Neighbor = Street;
		}
		return Lot;
	}

	/** How far along the front, cm from its start, each of its joints is: the face as long as its edges together. */
	TArray<double> JointsOf(const TArray<FVector2D>& Front)
	{
		TArray<double> Along = { 0.0 };
		for (int32 Index = 0; Index + 1 < Front.Num(); ++Index)
		{
			Along.Add(Along.Last() + FVector2D::Distance(Front[Index], Front[Index + 1]));
		}
		return Along;
	}

	/** Where the front is U along it. */
	FVector2D OnFront(const TArray<FVector2D>& Front, const TArray<double>& Along, const double U)
	{
		int32 Edge = 0;
		while (Edge + 2 < Front.Num() && Along[Edge + 1] <= U)
		{
			++Edge;
		}
		return Front[Edge] + (Front[Edge + 1] - Front[Edge]).GetSafeNormal() * (U - Along[Edge]);
	}

	/** How far the most of Samples over a piece's back plane stand behind it, cm: the plane through the piece's origin,
	 *  across its Z, over Width along its X. Negative when they all stand in front of it. */
	double MostBehind(const FTransform& Piece, const double Width, const TArray<FVector>& Samples, int32* OutCount = nullptr)
	{
		const FVector Origin = Piece.TransformPosition(FVector::ZeroVector);
		const FVector Along = Piece.TransformVector(FVector::XAxisVector).GetSafeNormal();
		const FVector Out = Piece.TransformVector(FVector::ZAxisVector).GetSafeNormal();
		double Most = -TNumericLimits<double>::Max();
		int32 Count = 0;
		for (const FVector& Sample : Samples)
		{
			const double At = FVector::DotProduct(Sample - Origin, Along);
			if (At >= 0.0 && At <= Width)
			{
				Most = FMath::Max(Most, FVector::DotProduct(Sample - Origin, Out));
				++Count;
			}
		}
		if (OutCount)
		{
			*OutCount = Count;
		}
		return Most;
	}

	/** A way to lay a mesh in a bay without bending it: the terminal, the width the piece spans (if it does not fill the
	 *  bay) and where it starts in the bay (from its start, cm, or -1 centred), whether it fills the bay, whether it is
	 *  a piece at its own size that stands clear of the front, and the width of its slot. */
	struct FRigidCase
	{
		const TCHAR* Name;
		const TCHAR* Body;
		double Width;
		bool bFills;
		double Begin;
		bool bClears;
		double Mesh;
	};

	/** A face of bays of Bay, each a rule with the successors Body; Rules follow. */
	FString BaySource(const TCHAR* Name, const TCHAR* Bay, const FString& Body, const TCHAR* Rules = TEXT(""))
	{
		return FString::Printf(TEXT(R"DCG(grammar %s(Kit = "@test/kits/Deform")
{
    Lot  -> extrude(10m) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: S }
    F -> split(X, Fit = Pitch) "[Bay]*"
    Bay(Size = %s) -> %s
    S -> nil
%s}
)DCG"), Name, Bay, *Body, Rules);
	}

	/**
	 * Checks one piece in each of Bays equal bays of a face round a bend, as the bays lie along Front. Each is laid on
	 * the chord between where the front is at the two ends of its bay. A piece at its own size is moved out of the
	 * building besides, along that chord's outward normal and nowhere else, by as much as the front stands out of the
	 * chord over what the piece fills of the bay -- worked out here from the front alone -- and not at all where it stands
	 * behind it or runs straight; its back plane is nowhere behind the front over its span. A piece that fills the bay is
	 * the wall: it stays on its chord, from where the front is at the start of the bay for the bay's whole length, so it
	 * meets the next one but for the little by which the bay is longer than its chord, and the walls make one surface.
	 * Returns the least and the most a piece was moved, and how many were bent.
	 */
	TPair<double, double> CheckRigidBays(FAutomationTestBase& Test, const FString& Label, const TArray<FVector2D>& Front, const FDreamCityGrammarOutput& Output, const FRigidCase& Case,
		int32& OutBays, int32* OutBent = nullptr)
	{
		const TArray<double> Along = JointsOf(Front);
		OutBays = Output.Instances.Num();
		TPair<double, double> Moved(TNumericLimits<double>::Max(), 0.0);
		if (OutBays == 0)
		{
			Test.AddError(Label + TEXT(": no pieces"));
			return Moved;
		}
		const double BayWidth = Along.Last() / OutBays;
		for (int32 Bay = 0; Bay < OutBays; ++Bay)
		{
			const FDreamCityGrammarInstance& Instance = Output.Instances[Bay];
			const double U0 = Bay * BayWidth;
			const FVector2D From = OnFront(Front, Along, U0);
			const FVector2D Chord = (OnFront(Front, Along, U0 + BayWidth) - From).GetSafeNormal();
			const FVector2D Right(Chord.Y, -Chord.X);
			const double Width = Case.bFills ? BayWidth : Case.Width;
			const double Start = Case.bFills ? U0 : Case.Begin < 0.0 ? U0 + (BayWidth - Width) * 0.5 : U0 + Case.Begin;
			const auto Outside = [&](const double U) { return FVector2D::DotProduct(OnFront(Front, Along, U) - From, Right); };
			double Expected = FMath::Max(Outside(Start), Outside(Start + Width));
			for (int32 Joint = 1; Joint + 1 < Front.Num(); ++Joint)
			{
				if (Along[Joint] > Start && Along[Joint] < Start + Width)
				{
					Expected = FMath::Max(Expected, Outside(Along[Joint]));
				}
			}
			Expected = Expected < 1e-3 || !Case.bClears ? 0.0 : Expected;
			const bool bBent = Instance.Deform != INDEX_NONE;
			if (bBent && OutBent)
			{
				++*OutBent;
			}
			Moved.Key = FMath::Min(Moved.Key, Expected);
			Moved.Value = FMath::Max(Moved.Value, Expected);

			const FVector Origin = Instance.Transform.TransformPosition(FVector::ZeroVector);
			const FVector2D Wanted = From + Chord * (Start - U0) + Right * Expected;
			Test.TestTrue(FString::Printf(TEXT("%s, bay %d: stands %g cm out of its chord and nowhere else (%g, %g where it should be %g, %g)"), *Label, Bay, Expected, Origin.X, Origin.Y, Wanted.X, Wanted.Y),
				FVector2D(Origin.X, Origin.Y).Equals(Wanted, 1e-4));
			const FVector Heading = Instance.Transform.TransformVector(FVector::XAxisVector).GetSafeNormal();
			Test.TestTrue(FString::Printf(TEXT("%s, bay %d: turned along its chord"), *Label, Bay), FVector2D(Heading.X, Heading.Y).Equals(Chord, 1e-6));

			if (Case.bFills)
			{
				const FVector End = Instance.Transform.TransformPosition(FVector(Case.Mesh, 0.0, 0.0));
				const FVector2D Finish = From + Chord * BayWidth;
				Test.TestTrue(FString::Printf(TEXT("%s, bay %d: lies along its chord for the bay's whole length (ends at %g, %g, not %g, %g)"), *Label, Bay, End.X, End.Y, Finish.X, Finish.Y),
					FVector2D(End.X, End.Y).Equals(Finish, 1e-4));
				if (Bay + 1 < OutBays)
				{
					const FVector Next = Output.Instances[Bay + 1].Transform.TransformPosition(FVector::ZeroVector);
					const double Gap = FVector2D::Distance(FVector2D(End.X, End.Y), FVector2D(Next.X, Next.Y));
					const double Longer = BayWidth - FVector2D::Distance(From, OnFront(Front, Along, U0 + BayWidth));
					Test.TestTrue(FString::Printf(TEXT("%s, bay %d: meets the next one but for the %g cm by which the bay is longer than its chord (%g cm)"), *Label, Bay, Longer, Gap),
						Gap <= Longer + 1e-3 && Gap < 1.0);
				}
			}
			if (Case.bClears)
			{
				// The front where the piece stands, from where it starts to where it ends along the face.
				TArray<double> Over = { Start, Start + Width };
				for (double U = Start; U < Start + Width; U += 1.0)
				{
					Over.Add(U);
				}
				for (const double Joint : Along)
				{
					if (Joint > Start && Joint < Start + Width)
					{
						Over.Add(Joint);
					}
				}
				const FVector Outward = Instance.Transform.TransformVector(FVector::ZAxisVector).GetSafeNormal();
				double Most = -TNumericLimits<double>::Max();
				for (const double U : Over)
				{
					Most = FMath::Max(Most, FVector::DotProduct(FVector(OnFront(Front, Along, U), 0.0) - Origin, Outward));
				}
				Test.TestTrue(FString::Printf(TEXT("%s, bay %d: its back plane is nowhere behind the front over its span (%g cm behind)"), *Label, Bay, Most), Most <= 1e-6);
			}
		}
		return Moved;
	}

	/** A lot whose front runs straight for 3 m over two edges and then turns, 15 degrees and 13 degrees, over two more. */
	FDreamCityLot ShoulderLot(TArray<FVector2D>& OutFront)
	{
		const TArray<FVector2D> Front = { FVector2D(0, 0), FVector2D(150, 0), FVector2D(300, 0), FVector2D(600, 80), FVector2D(900, 240) };
		TArray<FVector2D> Polygon = Front;
		TArray<EDreamCityEdgeCategory> Categories = { EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side };
		Polygon.Add(FVector2D(900, 1500));
		Categories.Add(EDreamCityEdgeCategory::Back);
		Polygon.Add(FVector2D(0, 1500));
		Categories.Add(EDreamCityEdgeCategory::Side);
		OutFront = Front;
		FDreamCityLot Lot = MakeLot(TEXT("Shoulder"), Polygon, Categories, 1000.0);
		const FDreamCityId Street = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("shoulder street")).Build();
		for (int32 Edge = 0; Edge < 4; ++Edge)
		{
			Lot.Edges[Edge].Neighbor = Street;
		}
		return Lot;
	}
}

namespace DreamCityDeformTests
{
	using namespace DreamCityTests::Grammar;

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformRigidClearTest, "DreamCity.Grammar.Deform.ARigidPieceRoundABendStandsClearOfTheFront",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformRigidClearTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = PaneKit();
	TArray<FVector2D> Front;
	const FDreamCityLot Round = CurvedLot(Front);
	TArray<FVector2D> HollowFront;
	const FDreamCityLot Hollow = HollowLot(HollowFront);

	// A wall, which fills the bay -- stretched to it, or bent along the front -- and stays on its chord, and decor, a piece
	// at its own size -- a pane centred in the bay, a wider one that reaches across the joints, or at the bay's start --
	// which stands clear of the front.
	const FRigidCase Cases[] = {
		{ TEXT("Stretch"), TEXT("mesh(Kit.Pane, Fit = Stretch)"), 0.0, true, 0.0, false, 100.0 },
		{ TEXT("Stretch, wide"), TEXT("mesh(Kit.Wide, Fit = Stretch)"), 0.0, true, 0.0, false, 300.0 },
		{ TEXT("Deform"), TEXT("mesh(Kit.Pane, Fit = Deform)"), 0.0, true, 0.0, false, 100.0 },
		{ TEXT("Center"), TEXT("mesh(Kit.Pane, Fit = Center)"), 100.0, false, -1.0, true, 100.0 },
		{ TEXT("Center, wide"), TEXT("mesh(Kit.Wide, Fit = Center)"), 300.0, false, -1.0, true, 300.0 },
		{ TEXT("Center, placed at the start"), TEXT("mesh(Kit.Pane, Fit = Center, Place = 0)"), 100.0, false, 0.0, true, 100.0 },
		{ TEXT("None, wide"), TEXT("mesh(Kit.Wide, Fit = None)"), 300.0, false, 0.0, true, 300.0 },
		{ TEXT("None, offset"), TEXT("mesh(Kit.Pane, Fit = None, Offset = (50cm, 0, 0))"), 100.0, false, 50.0, true, 100.0 },
	};
	for (const TCHAR* Bay : { TEXT("5m"), TEXT("2m") })
	{
		for (const FRigidCase& Case : Cases)
		{
			if (FCString::Strcmp(Bay, TEXT("2m")) == 0 && Case.Width > 150.0)
			{
				continue;
			}
			FDreamCityGrammarIR Grammar;
			if (!CompileGrammar(*this, BaySource(TEXT("Rigid"), Bay, Case.Body), TEXT("Rigid"), Grammar, &Kit))
			{
				return false;
			}
			const FString Label = FString::Printf(TEXT("%s in %s bays"), Case.Name, Bay);

			// On the outside of the turn the front stands out of the chord: decor is moved out to it, a wall is not.
			int32 Bays = 0;
			const FDreamCityGrammarOutput Out = ExpandForTest(Round, Grammar, Kit);
			TestFalse(TEXT("expands"), Out.HasErrors());
			const TPair<double, double> Moved = CheckRigidBays(*this, Label + TEXT(" round"), Front, Out, Case, Bays);
			AddInfo(FString::Printf(TEXT("%s: %d bays, moved out by %g to %g cm"), *Label, Bays, Moved.Key, Moved.Value));
			if (Case.bClears)
			{
				TestTrue(*(Label + TEXT(" is moved out where the front stands out of its chord")), Moved.Value > 0.05);
				if (FCString::Strcmp(Bay, TEXT("2m")) == 0)
				{
					TestTrue(*(Label + TEXT(" is not moved where its chord runs along an edge")), Moved.Key == 0.0);
				}
			}
			else
			{
				TestEqual(*(Label + TEXT(" is not moved")), Moved.Value, 0.0);
			}
			const bool bDeform = FCString::Strstr(Case.Body, TEXT("Deform")) != nullptr;
			for (const FDreamCityGrammarInstance& Instance : Out.Instances)
			{
				TestEqual(*(Label + (bDeform ? TEXT(" is bent") : TEXT(" is not bent"))), Instance.Deform != INDEX_NONE, bDeform);
			}

			// On the inside the front lies behind the chord, which is clear of it already: nothing moves.
			int32 HollowBays = 0;
			const FDreamCityGrammarOutput Inside = ExpandForTest(Hollow, Grammar, Kit);
			const TPair<double, double> NotMoved = CheckRigidBays(*this, Label + TEXT(" hollow"), HollowFront, Inside, Case, HollowBays);
			TestEqual(*(Label + TEXT(" is not moved on the inside of a turn")), NotMoved.Value, 0.0);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformTileTest, "DreamCity.Grammar.Deform.TilesRoundABendStayOnTheirChordsOneAfterTheOther",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformTileTest::RunTest(const FString& Parameters)
{
	// A wall of tiles is a wall: each cell on its own chord, the cells of a row one after the other from the front's
	// start to its end, every end of them on the front.
	const FDreamCityKit Kit = PaneKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, BaySource(TEXT("Tiled"), TEXT("5m"), TEXT("mesh(Kit.Pane, Fit = Tile)")), TEXT("Tiled"), Grammar, &Kit))
	{
		return false;
	}
	TArray<FVector2D> Front;
	const FDreamCityLot Lot = CurvedLot(Front);
	const FDreamCityGrammarOutput Out = ExpandForTest(Lot, Grammar, Kit);
	TestFalse(TEXT("expands"), Out.HasErrors());
	TArray<const FDreamCityGrammarInstance*> Row;
	for (const FDreamCityGrammarInstance& Instance : Out.Instances)
	{
		if (FMath::Abs(Instance.Transform.GetTranslation().Z) < 1e-6)
		{
			Row.Add(&Instance);
		}
	}
	if (!TestTrue(TEXT("a row of tiles along the front"), Row.Num() > 4))
	{
		return false;
	}
	const FVector Start = Row[0]->Transform.TransformPosition(FVector::ZeroVector);
	const FVector Finish = Row.Last()->Transform.TransformPosition(FVector(100.0, 0.0, 0.0));
	TestTrue(TEXT("it starts where the front does"), FVector2D(Start.X, Start.Y).Equals(Front[0], 1e-4));
	TestTrue(TEXT("and ends where it does, to a few millimetres"), FVector2D(Finish.X, Finish.Y).Equals(Front.Last(), 0.5));
	for (int32 Index = 0; Index < Row.Num(); ++Index)
	{
		const FVector Origin = Row[Index]->Transform.TransformPosition(FVector::ZeroVector);
		const FVector End = Row[Index]->Transform.TransformPosition(FVector(100.0, 0.0, 0.0));
		TestTrue(FString::Printf(TEXT("tile %d starts on the front"), Index), FromFront(Front, Origin) < 1e-4);
		// A cell is as long as its share of the front, laid on a chord a little shorter than that.
		TestTrue(FString::Printf(TEXT("tile %d ends on the front, to a few millimetres"), Index), FromFront(Front, End) < 0.5);
		if (Index + 1 < Row.Num())
		{
			TestTrue(FString::Printf(TEXT("tile %d ends where the next one starts, to a few millimetres"), Index), AreNear(End, Row[Index + 1]->Transform.TransformPosition(FVector::ZeroVector), 0.5));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformShoulderTest, "DreamCity.Grammar.Deform.ADeformPieceThatIsRigidStaysOnItsChord",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformShoulderTest::RunTest(const FString& Parameters)
{
	// A pane at its own width at the start of each bay, laid with Deform: where it stands on a stretch of the front that
	// runs straight from joint to joint it is rigid, and where the front turns under it the pane is bent. Either way it
	// is the wall, and stays on its chord -- where a pane at its own width, laid with Center, is moved out of the front.
	const FDreamCityKit Kit = PaneKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, BaySource(TEXT("Shoulder"), TEXT("5m"), TEXT("mesh(Kit.Pane, Fit = Deform, Place = 0)")), TEXT("Shoulder"), Grammar, &Kit))
	{
		return false;
	}
	TArray<FVector2D> Front;
	const FDreamCityLot Lot = ShoulderLot(Front);
	const FDreamCityGrammarOutput Out = ExpandForTest(Lot, Grammar, Kit);
	TestFalse(TEXT("expands"), Out.HasErrors());
	const FRigidCase Case = { TEXT("Deform at its own width"), TEXT(""), 100.0, false, 0.0, false, 100.0 };
	int32 Bays = 0;
	int32 Bent = 0;
	const TPair<double, double> Moved = CheckRigidBays(*this, TEXT("a pane on a shoulder"), Front, Out, Case, Bays, &Bent);
	AddInfo(FString::Printf(TEXT("%d bays, %d of them bent"), Bays, Bent));
	TestTrue(TEXT("a pane on the straight stretch is rigid, and one on the turn is bent"), Bays - Bent > 0 && Bent > 0);
	TestEqual(TEXT("neither is moved"), Moved.Value, 0.0);

	// The same panes laid with Center are decor, and the one on the straight stretch is moved out of the front: it is
	// the fit that decides.
	FDreamCityGrammarIR Decor;
	if (!CompileGrammar(*this, BaySource(TEXT("Decor"), TEXT("5m"), TEXT("mesh(Kit.Pane, Fit = Center, Place = 0)")), TEXT("Decor"), Decor, &Kit))
	{
		return false;
	}
	const FRigidCase Cleared = { TEXT("Center at its own width"), TEXT(""), 100.0, false, 0.0, true, 100.0 };
	int32 DecorBays = 0;
	const TPair<double, double> Pushed = CheckRigidBays(*this, TEXT("decor on a shoulder"), Front, ExpandForTest(Lot, Decor, Kit), Cleared, DecorBays);
	TestTrue(TEXT("decor where the pane is rigid is moved out of the front"), Pushed.Value > 1.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformWindowTest, "DreamCity.Grammar.Deform.AWindowBeforeABentWallDoesNotSinkIntoIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformWindowTest::RunTest(const FString& Parameters)
{
	// A window 10 cm out of the face, centred in a bay that spans a joint, before a wall 10 cm deep: bent along the front,
	// where the window's back must be nowhere behind the wall's front, and stretched to the bay -- on its chord, where
	// the window, moved out by as much as the front stands out of the chord, is clear of it as well.
	const FDreamCityKit Kit = PaneKit();
	TArray<FVector2D> Front;
	const FDreamCityLot Lot = CurvedLot(Front);
	const TArray<double> Along = JointsOf(Front);
	for (const bool bBentWall : { true, false })
	{
		const FString Label = bBentWall ? TEXT("a bent wall") : TEXT("a stretched wall");
		const FString Rules = FString::Printf(TEXT("    Wall   -> mesh(Kit.Wall, Fit = %s)\n    Window -> translate(0, 0, 10cm) mesh(Kit.Window, Fit = Center)\n"), bBentWall ? TEXT("Deform") : TEXT("Stretch"));
		FDreamCityGrammarIR Grammar;
		if (!CompileGrammar(*this, BaySource(TEXT("Wall"), TEXT("5m"), TEXT("Wall Window"), *Rules), TEXT("Wall"), Grammar, &Kit))
		{
			return false;
		}
		const FDreamCityGrammarOutput Out = ExpandForTest(Lot, Grammar, Kit);
		TestFalse(TEXT("expands"), Out.HasErrors());
		if (!TestEqual(TEXT("a wall and a window in every bay"), Out.Instances.Num() % 2, 0) || !TestEqual(Label + TEXT(": the walls that are bent"), Out.Deforms.Num() * 2, bBentWall ? Out.Instances.Num() : 0))
		{
			return false;
		}
		const int32 Bays = Out.Instances.Num() / 2;
		const double BayWidth = Along.Last() / Bays;
		for (int32 Bay = 0; Bay < Bays; ++Bay)
		{
			const FDreamCityGrammarInstance& Wall = Out.Instances[Bay * 2];
			const FDreamCityGrammarInstance& Window = Out.Instances[Bay * 2 + 1];
			if (!TestEqual(Label + TEXT(": the window is not bent"), Window.Deform, static_cast<int32>(INDEX_NONE)) || !TestEqual(Label + TEXT(": the wall is bent or not"), Wall.Deform != INDEX_NONE, bBentWall))
			{
				return false;
			}

			// The wall's front: its mesh's face 10 cm out, at every point along it and, bent, at every joint.
			TArray<double> Xs;
			for (int32 Step = 0; Step <= 400; ++Step)
			{
				Xs.Add(100.0 * Step / 400.0);
			}
			if (bBentWall)
			{
				const FDreamCityGrammarDeform& Bent = Out.Deforms[Wall.Deform];
				for (const double Station : Bent.Curve.Stations)
				{
					Xs.Add(Bent.Straight.InverseTransformPosition(FVector(Station, 0.0, 0.0)).X);
				}
			}
			TArray<FVector> WallFront;
			for (const double X : Xs)
			{
				if (X >= 0.0 && X <= 100.0)
				{
					WallFront.Add(bBentWall ? Out.Deforms[Wall.Deform].Curve.Map(Out.Deforms[Wall.Deform].Straight.TransformPosition(FVector(X, 0.0, 10.0))) : Wall.Transform.TransformPosition(FVector(X, 0.0, 10.0)));
				}
			}

			// The window is the wall's depth out of the face, its back where the wall's front is straight, so it must be
			// nowhere behind the wall's front over its width, which spans a joint.
			int32 Count = 0;
			const double Behind = MostBehind(Window.Transform, 300.0, WallFront, &Count);
			TestTrue(FString::Printf(TEXT("%s, bay %d: the window's back is at or in front of the wall's front over its span (%g cm behind, %d points)"), *Label, Bay, Behind, Count), Count > 0 && Behind <= 0.1);

			// The wall stays on its chord, as it was: it is the window that is moved.
			const double U0 = Bay * BayWidth;
			const FVector2D From = OnFront(Front, Along, U0);
			const FVector Origin = Wall.Transform.TransformPosition(FVector::ZeroVector);
			TestTrue(FString::Printf(TEXT("%s, bay %d: the wall is on its chord"), *Label, Bay), FVector2D(Origin.X, Origin.Y).Equals(From, 1e-4));
		}
	}
	return true;
}

/** A front of a straight edge 16 m long and three of 3 m after it, each turned 15 degrees from the last -- round towards
 *  the lot, or away from it into the street (bHollow) -- the lot 15 m deep behind them: one face round the bend, 25 m
 *  long, its middle on the straight edge. */
FDreamCityLot LongBentLot(const bool bHollow, TArray<FVector2D>& OutFront)
{
	TArray<FVector2D> Polygon = { FVector2D(0.0, 0.0), FVector2D(1600.0, 0.0) };
	double Turn = 0.0;
	for (int32 Step = 0; Step < 3; ++Step)
	{
		Turn += bHollow ? -15.0 : 15.0;
		const double Radians = FMath::DegreesToRadians(Turn);
		Polygon.Add(Polygon.Last() + FVector2D(FMath::Cos(Radians), FMath::Sin(Radians)) * 300.0);
	}
	OutFront = Polygon;
	const double Inward = FMath::DegreesToRadians(Turn + 90.0);
	Polygon.Add(Polygon.Last() + FVector2D(FMath::Cos(Inward), FMath::Sin(Inward)) * 1500.0);
	Polygon.Add(FVector2D(0.0, 1500.0));
	const TArray<EDreamCityEdgeCategory> Categories = { EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Front,
		EDreamCityEdgeCategory::Front, EDreamCityEdgeCategory::Side, EDreamCityEdgeCategory::Back, EDreamCityEdgeCategory::Side };
	FDreamCityLot Lot = MakeLot(bHollow ? TEXT("LongHollow") : TEXT("LongRound"), Polygon, Categories, 1000.0);
	const FDreamCityId Street = FDreamCityIdBuilder(EDreamCityIdKind::Edge).Text(TEXT("long bent street")).Build();
	for (int32 Edge = 0; Edge < 4; ++Edge)
	{
		Lot.Edges[Edge].Neighbor = Street;
	}
	return Lot;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDeformPointTest, "DreamCity.Grammar.Deform.APointRoundABendStandsWhereItIsOnTheFront",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDeformPointTest::RunTest(const FString& Parameters)
{
	// A door in the middle of a long front round a bend, its sign over it and its plate beside it; and two more signs 9 m
	// either way of the middle, one of which -- whichever end the face starts from -- is centred on the joint where the
	// straight edge turns, and the other on the straight edge.
	const FDreamCityKit Kit = PaneKit();
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, TEXT(R"DCG(grammar Points(Kit = "@test/kits/Deform")
{
    Lot  -> extrude(10m) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: S }
    F -> Door Sign Plate Before After
    Door -> point("door")
    Sign -> point("sign", Size = (6m, 60cm), Offset = (0, 435cm, 23cm))
    Plate -> point("number", Size = (50cm, 25cm), Offset = (120cm, 240cm, 35cm))
    Before -> point("sign", Size = (6m, 60cm), Place = 0.36, Offset = (0, 435cm, 23cm))
    After -> point("sign", Size = (6m, 60cm), Place = 0.64, Offset = (0, 435cm, 23cm))
    S -> nil
}
)DCG"), TEXT("Points"), Grammar, &Kit))
	{
		return false;
	}
	for (const bool bHollow : { false, true })
	{
		const FString Label = bHollow ? TEXT("in a hollow front") : TEXT("on a round front");
		TArray<FVector2D> Front;
		const FDreamCityGrammarOutput Out = ExpandForTest(LongBentLot(bHollow, Front), Grammar, Kit);
		if (!TestFalse(*(Label + TEXT(": expands")), Out.HasErrors()) || !TestEqual(*(Label + TEXT(": five points")), Out.Points.Num(), 5))
		{
			continue;
		}
		const FVector2D Joint = Front[1];
		const FDreamCityGrammarPoint* Door = Out.Points.FindByPredicate([](const FDreamCityGrammarPoint& Point) { return Point.Rule == TEXT("Door"); });
		const double Foot = Door ? Door->Transform.GetLocation().Z : 0.0;
		for (const FDreamCityGrammarPoint& Point : Out.Points)
		{
			const FVector Where = Point.Transform.GetLocation();
			const FVector Looks = Point.Transform.GetUnitAxis(EAxis::X);
			const FString What = FString::Printf(TEXT("%s, %s"), *Point.Rule.ToString(), *Label);
			const bool bOnJoint = FVector2D::Distance(FVector2D(Where), Joint) < 100.0;
			const double Standing = Point.Rule == TEXT("Door") ? 0.0 : Point.Rule == TEXT("Plate") ? 35.0 : 23.0;
			const double Up = Point.Rule == TEXT("Door") ? 0.0 : Point.Rule == TEXT("Plate") ? 240.0 : 435.0;
			TestEqual(*(What + TEXT(": as high as it says over the front's foot")), Where.Z - Foot, Up, 0.01);
			if (!bOnJoint)
			{
				// On the straight edge, which the face's chord is turned from: on it, as far out as it says, looking out of it.
				TestTrue(*(What + TEXT(": on the straight edge")), Where.X > 0.0 && Where.X < Joint.X);
				TestEqual(*(What + TEXT(": out of the wall as far as it says")), FromFront(Front, Where), Standing, 0.01);
				TestTrue(*(What + TEXT(": looking out of its edge")), Looks.Equals(FVector(0.0, -1.0, 0.0), 1e-6));
				continue;
			}
			// Across the joint: on the chord between where the front is at its two ends, 3 m either way, looking out of it;
			// moved out of the building as far as the joint stands out of that chord, round the bend, and not at all in it.
			const double Turned = FMath::DegreesToRadians(bHollow ? -15.0 : 15.0);
			const FVector2D Start = Joint - FVector2D(300.0, 0.0);
			const FVector2D End = Joint + FVector2D(FMath::Cos(Turned), FMath::Sin(Turned)) * 300.0;
			const FVector2D Along = (End - Start).GetSafeNormal();
			const FVector Normal(Along.Y, -Along.X, 0.0);
			TestTrue(*(What + TEXT(": looking out of the chord between its ends")), Looks.Equals(Normal, 1e-6));
			const double FromJoint = FVector::DotProduct(Where - FVector(Joint, Where.Z), Normal);
			const double FromChord = FVector::DotProduct(Where - FVector(Start, Where.Z), Normal);
			TestEqual(*(What + TEXT(": as far out as it says of what stands out most under it")), bHollow ? FromChord : FromJoint, 23.0, 0.01);
			TestTrue(*(What + TEXT(": clear of the front")), FromJoint >= 23.0 - 0.01 && FromChord >= 23.0 - 0.01);
		}
		TestEqual(*(Label + TEXT(": one sign across the joint")), Out.Points.FilterByPredicate([&Joint](const FDreamCityGrammarPoint& Point)
			{ return FVector2D::Distance(FVector2D(Point.Transform.GetLocation()), Joint) < 100.0; }).Num(), 1);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
