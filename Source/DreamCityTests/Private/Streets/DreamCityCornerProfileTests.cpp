// Copyright DreamMoon. All Rights Reserved.

// Corner profiles laid round the junctions: each corner runs along its kerb from one road's cut to the next road's, its
// sidewalk on its right; what it places stands on that sidewalk, by the kerb, out of the face and off every carriageway;
// it reads what the junction is -- how many roads, whether it has lights, how wide the corner opens -- and each point it
// marks goes with the road whose end it stands nearer. A street profile cannot read corner.*, nor a corner profile road.*,
// and a class names each where it belongs.

#include "DreamCityCity.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTraffic.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCornerProfileTests
{
	using namespace DreamCityTests::Grammar;

	/** Where the junction has lights, a signal post at each end of the corner by the kerb, each with a point; elsewhere a
	 *  bollard in the middle. */
	const TCHAR* const Profiles = TEXT(R"DCG(profile Posts(Kit = "@test/kits/Street", Corner = true)
{
    Section -> split(X) "[Back][Edge]"
    Back(Size = 1m, Scalable) -> nil
    Edge(Size = 60cm) when corner.signals > 0 -> split(Y) "[Signal][Middle][Signal]"
    Edge -> split(Y) "[Middle][Stop][Middle]"
    Middle(Size = 1m, Scalable) -> nil
    Signal(Size = 40cm) -> Pole Light
    Pole -> mesh(Kit.Lamp, Fit = Center, Place = 0.5)
    Light -> point("signal")
    Stop(Size = 30cm) -> mesh(Kit.Bollard, Fit = Center, Place = 0.5)
}

profile Plain(Kit = "@test/kits/Street")
{
    Section -> nil
}
)DCG");

	/** Two avenues crossing, a lane ending on one of them, all of whose classes name the corner profile. */
	const TCHAR* const Town = TEXT(R"DCT(
city Cornered(Seed = 4)
{
    Boundary = rect(Size = (300m, 200m), Center = (150m, 100m));
    network {
        Main  = line((-10m, 100m), (310m, 100m), Class = Avenue);
        Cross = line((150m, -10m), (150m, 210m), Class = Avenue);
        Spur  = line((60m, 100m), (60m, 160m), Class = Lane);
        class Avenue { Width = 12m; Sidewalk = 4m; Lanes = 2; Corner = 6m; Crossing = 4m; Priority = 2; Corners = Posts; }
        class Lane   { Width = 6m; Sidewalk = 2m; Corners = Posts; }
    }
    district All { Fill = none; }
}
)DCT");

	FDreamCityKit StreetKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Street");
		Kit.AddSlot(TEXT("Lamp"), FVector(40, 40, 600));
		Kit.AddSlot(TEXT("Bollard"), FVector(30, 30, 90));
		return Kit;
	}

	bool InRing(TConstArrayView<FVector2D> Ring, const FVector2D& Point)
	{
		bool bInside = false;
		for (int32 Index = 0, Previous = Ring.Num() - 1; Index < Ring.Num(); Previous = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Previous];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bInside = !bInside;
			}
		}
		return bInside;
	}

	TArray<FVector2D> RingOf(const FDreamCityRoadStrip& Strip)
	{
		TArray<FVector2D> Ring;
		for (const FVector& Point : Strip.Left)
		{
			Ring.Add(FVector2D(Point));
		}
		for (int32 Index = Strip.Right.Num() - 1; Index >= 0; --Index)
		{
			Ring.Add(FVector2D(Strip.Right[Index]));
		}
		return Ring;
	}

	double DistanceTo(TConstArrayView<FVector2D> Line, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index + 1 < Line.Num(); ++Index)
		{
			const FVector2D Along = Line[Index + 1] - Line[Index];
			const double T = Along.SizeSquared() > 0 ? FMath::Clamp(FVector2D::DotProduct(Point - Line[Index], Along) / Along.SizeSquared(), 0.0, 1.0) : 0.0;
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, Line[Index] + Along * T));
		}
		return Nearest;
	}

	struct FCornered
	{
		FDreamCityDefinition Definition;
		FDreamCityLayout Layout;
		FDreamCityDcgResult Grammars;
		TArray<FDreamCityDressedStreet> Corners;
	};

	bool Dress(FAutomationTestBase& Test, FCornered& Out)
	{
		const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Town);
		Out.Grammars = DreamCity::Dcg::Compile(Profiles, TEXT("Profiles.dcg"));
		const TArray<FDreamCityDiagnostic>& Said = Out.Grammars.Diagnostics;
		for (const TArray<FDreamCityDiagnostic>* Diagnostics : { &Compiled.Diagnostics, &Said })
		{
			for (const FDreamCityDiagnostic& Diagnostic : *Diagnostics)
			{
				if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
				{
					Test.AddError(Diagnostic.ToString());
				}
			}
		}
		if (Compiled.HasErrors() || Out.Grammars.HasErrors())
		{
			return false;
		}
		Out.Definition = Compiled.City;
		Out.Layout = DreamCity::BuildCity(Out.Definition);
		const FDreamCityKit Kit = StreetKit();
		const FDreamCityDcgResult& Grammars = Out.Grammars;
		Out.Corners = DreamCity::DressCorners(Out.Layout, Out.Definition.Classes, [&Grammars](const FName Profile) { return Grammars.Find(Profile); },
			[&Kit](const FString& Name) { return Name == Kit.Name ? &Kit : nullptr; });
		return true;
	}

	/** The node where the two avenues cross. */
	int32 CrossNode(const FDreamCityLayout& Layout)
	{
		for (int32 Node = 0; Node < Layout.Network.Nodes.Num(); ++Node)
		{
			if (FVector2D(Layout.Network.Nodes[Node].Position).Equals(FVector2D(15000.0, 10000.0), 50.0))
			{
				return Node;
			}
		}
		return INDEX_NONE;
	}
}

namespace DreamCityCornerProfileTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCornerPiecesTest, "DreamCity.Streets.Corners.EachCornerRunsAlongItsKerbAndReadsItsJunction",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCornerPiecesTest::RunTest(const FString& Parameters)
{
	FCornered City;
	if (!Dress(*this, City))
	{
		return false;
	}
	const FDreamCityLayout& Layout = City.Layout;
	const int32 Cross = CrossNode(Layout);
	if (!TestTrue(TEXT("the avenues cross"), Cross != INDEX_NONE))
	{
		return false;
	}
	TArray<bool> Controlled;
	const TMap<int32, TArray<int32>> Signalled = DreamCity::SignalledJunctions(Layout.Traffic, Controlled);
	TestTrue(TEXT("the crossing has lights"), Signalled.Contains(Cross));

	const TArray<FDreamCityCornerPiece> Corners = DreamCity::CornerPieces(Layout, City.Definition.Classes, Signalled);
	int32 AtCross = 0;
	int32 Square = 0;
	int32 Lit = 0;
	int32 OnTheRight = 0;
	int32 Arriving = 0;
	for (const FDreamCityCornerPiece& Corner : Corners)
	{
		const FDreamCityRoadSection& Section = Corner.Piece.Section;
		if (Corner.Node != Cross)
		{
			continue;
		}
		++AtCross;
		Square += FMath::IsNearlyEqual(Section.Values.FindRef(DreamCity::CornerValues::Angle), 90.0, 1.0) ? 1 : 0;
		Lit += Section.Values.FindRef(DreamCity::CornerValues::Signals) == 1.0 && Section.Values.FindRef(DreamCity::CornerValues::Legs) == 4.0 ? 1 : 0;
		// Traffic keeps right, a lane each way: by each corner the first road's lane comes in, by the kerb it runs on from,
		// and the last road's goes out.
		Arriving += Section.Values.FindRef(DreamCity::CornerValues::FirstIn) == 1.0 && Section.Values.FindRef(DreamCity::CornerValues::LastIn) == 0.0 ? 1 : 0;
		// The face on the left as it runs, the sidewalk on the right: the street line is Right to the right of the kerb.
		const FVector2D Start(Corner.Piece.Points[0]);
		const FVector2D Ahead = (FVector2D(Corner.Piece.Points[1]) - Start).GetSafeNormal();
		const FVector2D ToRight(-Ahead.Y, Ahead.X);
		OnTheRight += !InRing(Layout.Streets.Junctions[Cross].Polygon, Start + ToRight * 100.0) && InRing(Layout.Streets.Junctions[Cross].Polygon, Start - ToRight * 100.0 + Ahead * 10.0) ? 1 : 0;
		TestEqual(TEXT("a corner of the avenues is as wide as their sidewalks"), Section.Width, 400.0);
	}
	TestEqual(TEXT("four corners where the avenues cross"), AtCross, 4);
	TestEqual(TEXT("each opens square"), Square, 4);
	TestEqual(TEXT("each knows its junction has four roads and lights"), Lit, 4);
	TestEqual(TEXT("each has traffic arriving by it on one road"), Arriving, 4);
	TestEqual(TEXT("each has the face on its left and its sidewalk on its right"), OnTheRight, 4);

	// Where the lane ends on the main avenue: three roads, so lights too, and two corners between the lane and the avenue,
	// as narrow as the lane's sidewalk; the long kerb along the avenue opposite, wider.
	int32 LaneCorners = 0;
	for (const FDreamCityCornerPiece& Corner : Corners)
	{
		const FName First = Layout.Network.SubEdges[Corner.First].Class;
		const FName Last = Layout.Network.SubEdges[Corner.Last].Class;
		if (Corner.Node != Cross && (First == TEXT("Lane") || Last == TEXT("Lane")))
		{
			++LaneCorners;
			TestEqual(TEXT("a corner by the lane is as wide as the narrower sidewalk"), Corner.Piece.Section.Width, 200.0);
			TestEqual(TEXT("the avenue outranks the lane"), FMath::Max(Corner.Piece.Section.Values.FindRef(DreamCity::CornerValues::FirstRank),
				Corner.Piece.Section.Values.FindRef(DreamCity::CornerValues::LastRank)), 2.0);
		}
	}
	TestEqual(TEXT("two corners by the lane"), LaneCorners, 2);

	// A lane with no sidewalk leaves the corners by it none to stand on: they are not laid, and nothing is said of them.
	const FDreamCityDctResult Bare = DreamCity::Dct::Compile(FString(Town).Replace(TEXT("class Lane   { Width = 6m; Sidewalk = 2m;"), TEXT("class Lane   { Width = 6m; Sidewalk = 0m;")));
	if (TestFalse(TEXT("a city whose lane has no sidewalk"), Bare.HasErrors()))
	{
		const FDreamCityLayout BareLayout = DreamCity::BuildCity(Bare.City);
		int32 ByTheLane = 0;
		int32 Others = 0;
		for (const FDreamCityCornerPiece& Corner : DreamCity::CornerPieces(BareLayout, Bare.City.Classes, Signalled))
		{
			const bool bLane = BareLayout.Network.SubEdges[Corner.First].Class == TEXT("Lane") || BareLayout.Network.SubEdges[Corner.Last].Class == TEXT("Lane");
			++(bLane ? ByTheLane : Others);
		}
		TestEqual(TEXT("no corner by the bare lane"), ByTheLane, 0);
		TestTrue(FString::Printf(TEXT("the avenues' still (%d)"), Others), Others >= 4);
	}

	// Where traffic keeps left, it comes in by the other end of each corner.
	const FDreamCityDctResult Left = DreamCity::Dct::Compile(FString(Town).Replace(TEXT("city Cornered(Seed = 4)\n{"), TEXT("city Cornered(Seed = 4)\n{\n    Drive = Left;")));
	if (TestFalse(TEXT("a city that keeps left"), Left.HasErrors()) && TestFalse(TEXT("keeps left"), Left.City.bKeepRight))
	{
		const FDreamCityLayout LeftLayout = DreamCity::BuildCity(Left.City);
		int32 ArrivingLeft = 0;
		for (const FDreamCityCornerPiece& Corner : DreamCity::CornerPieces(LeftLayout, Left.City.Classes, Signalled))
		{
			const TMap<FName, double>& Values = Corner.Piece.Section.Values;
			ArrivingLeft += Corner.Node == CrossNode(LeftLayout) && Values.FindRef(DreamCity::CornerValues::FirstIn) == 0.0 && Values.FindRef(DreamCity::CornerValues::LastIn) == 1.0 ? 1 : 0;
		}
		TestEqual(TEXT("keeping left, the last road's lane comes in by each corner"), ArrivingLeft, 4);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCornerDressTest, "DreamCity.Streets.Corners.SignalPostsStandOnEachCornerByTheKerb",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCornerDressTest::RunTest(const FString& Parameters)
{
	FCornered City;
	if (!Dress(*this, City))
	{
		return false;
	}
	const FDreamCityLayout& Layout = City.Layout;
	const FDreamCityStreets& Streets = Layout.Streets;
	const int32 Cross = CrossNode(Layout);
	int32 CrossCorners = 0;
	int32 Posts = 0;
	int32 ByTheKerb = 0;
	int32 OffTheRoads = 0;
	int32 Upright = 0;
	int32 BothRoads = 0;
	for (const FDreamCityDressedStreet& Corner : City.Corners)
	{
		TestTrue(TEXT("a dressed corner is a corner"), Corner.IsCorner());
		TestEqual(TEXT("dressed with the class's corner profile"), Corner.Profile, FName(TEXT("Posts")));
		TestEqual(TEXT("each point by a road"), Corner.PointRoads.Num(), Corner.Output.Points.Num());
		if (Corner.Node != Cross)
		{
			continue;
		}
		++CrossCorners;
		const FDreamCityJunction& Junction = Streets.Junctions[Cross];
		for (const FDreamCityGrammarInstance& Post : Corner.Output.Instances)
		{
			++Posts;
			const FVector2D At(Post.Transform.GetTranslation());
			double Nearest = TNumericLimits<double>::Max();
			for (const TArray<FVector2D>& Kerb : Junction.Kerbs)
			{
				Nearest = FMath::Min(Nearest, DistanceTo(Kerb, At));
			}
			// The edge strip is the 60 cm by the kerb; a post stands in its middle.
			ByTheKerb += Nearest > 10.0 && Nearest < 60.0 ? 1 : 0;
			bool bOnARoad = InRing(Junction.Polygon, At);
			for (const FDreamCityRoadSurface& Road : Streets.Roads)
			{
				for (const FDreamCityRoadStrip* Strip : { &Road.Carriageway, &Road.StartCrossing, &Road.EndCrossing })
				{
					bOnARoad |= Strip->Left.Num() >= 2 && InRing(RingOf(*Strip), At);
				}
			}
			OffTheRoads += bOnARoad ? 0 : 1;
			Upright += Post.Transform.GetRotation().GetAxisZ().Equals(FVector::UpVector, 1e-9) ? 1 : 0;
		}
		// One signal by each road's end of the corner.
		TArray<int32> Roads = Corner.PointRoads;
		Roads.Sort();
		BothRoads += Roads.Num() == 2 && Roads[0] != Roads[1] && Roads.Contains(Corner.SubEdge) && Roads.Contains(Corner.LastSubEdge) ? 1 : 0;
	}
	TestEqual(TEXT("each corner of the crossing dressed"), CrossCorners, 4);
	TestEqual(TEXT("two signal posts on each"), Posts, 8);
	TestEqual(TEXT("every post by the kerb"), ByTheKerb, Posts);
	TestEqual(TEXT("none in the face, on a carriageway or on a crossing"), OffTheRoads, Posts);
	TestEqual(TEXT("every post upright"), Upright, Posts);
	TestEqual(TEXT("each corner's signals one by each of its roads"), BothRoads, 4);

	// The same corners dress the same, to the bit.
	FCornered Again;
	if (Dress(*this, Again))
	{
		bool bSame = Again.Corners.Num() == City.Corners.Num();
		for (int32 Index = 0; bSame && Index < City.Corners.Num(); ++Index)
		{
			FString Difference;
			bSame = AreBitIdentical(City.Corners[Index].Output, Again.Corners[Index].Output, Difference);
		}
		TestTrue(TEXT("dressed again, the same"), bSame);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCornerNamesTest, "DreamCity.Streets.Corners.ACornerReadsCornerValuesAndAClassNamesItAsItsCorners",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCornerNamesTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	const FDreamCityDcgResult RoadInCorner = DreamCity::Dcg::Compile(TEXT("profile P(Corner = true)\n{\n    Section(Size = road.width) -> nil\n}\n"), TEXT("A.dcg"));
	TestTrue(TEXT("road.* cannot be read in a corner profile"), HasDiagnostic(RoadInCorner.Diagnostics, NotConstant, 3));
	const FDreamCityDcgResult CornerInRoad = DreamCity::Dcg::Compile(TEXT("profile P(MinWidth = 1m)\n{\n    Section(Size = corner.length) -> nil\n}\n"), TEXT("B.dcg"));
	TestTrue(TEXT("corner.* cannot be read in a street profile"), HasDiagnostic(CornerInRoad.Diagnostics, NotConstant, 3));
	const FDreamCityDcgResult Unknown = DreamCity::Dcg::Compile(TEXT("profile P(Corner = true)\n{\n    Section(Size = corner.width) -> nil\n}\n"), TEXT("C.dcg"));
	TestTrue(TEXT("a corner has no width"), Unknown.HasErrors());
	const FDreamCityDcgResult Reversed = DreamCity::Dcg::Compile(TEXT("profile P(Corner = true, Reverse = true)\n{\n    Section -> nil\n}\n"), TEXT("D.dcg"));
	TestTrue(TEXT("a corner profile is not reversed"), Reversed.HasErrors());
	const FDreamCityDcgResult Fine = DreamCity::Dcg::Compile(Profiles, TEXT("Profiles.dcg"));
	const FDreamCityGrammarIR* Posts = Fine.Find(TEXT("Posts"));
	TestTrue(TEXT("Posts is a corner profile"), Posts && Posts->bProfile && Posts->bCorner);
	TestFalse(TEXT("its rules compile"), Fine.HasErrors());

	// A class's Corners names a corner profile, its Profile a street profile.
	const FDreamCityDctResult Classes = DreamCity::Dct::Compile(FString(Town).Replace(TEXT("Priority = 2; Corners = Posts; }"), TEXT("Priority = 2; Corners = Posts; Profile = Plain; }")));
	TestFalse(TEXT("Corners and Profile are a class's"), Classes.HasErrors());
	const FDreamCityRoadClass* Avenue = Classes.City.Classes.FindByPredicate([](const FDreamCityRoadClass& Class) { return Class.Name == TEXT("Avenue"); });
	TestTrue(TEXT("read"), Avenue && Avenue->Corners == FName(TEXT("Posts")) && Avenue->Profile == FName(TEXT("Plain")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCornerBeyondTest, "DreamCity.Streets.Corners.PastItsEndsACornerRunsOnAlongEachRoadsKerb",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCornerBeyondTest::RunTest(const FString& Parameters)
{
	// What a corner profile stands back along a road from its corner -- a direction sign 12 m before the junction, 80 cm in
	// from the kerb -- stands on that road's sidewalk, as far in from its kerb: not off the end of the corner's curve, whose
	// first stretch leans from the road, carried on.
	FCornered City;
	if (!Dress(*this, City))
	{
		return false;
	}
	const FDreamCityLayout& Layout = City.Layout;
	const int32 Cross = CrossNode(Layout);
	TArray<bool> Controlled;
	const TMap<int32, TArray<int32>> Signalled = DreamCity::SignalledJunctions(Layout.Traffic, Controlled);
	const auto FromCentre = [&Layout](const int32 SubEdge, const FVector& At)
	{
		TArray<FVector2D> Line;
		for (const FVector& Point : Layout.Network.SubEdges[SubEdge].Points)
		{
			Line.Add(FVector2D(Point));
		}
		return DistanceTo(Line, FVector2D(At));
	};
	// How long each road runs between its junctions' crossings, as its street piece is.
	const auto RoadLength = [&Layout, &City](const int32 SubEdge)
	{
		const FName Class = Layout.Network.SubEdges[SubEdge].Class;
		const FDreamCityRoadClass* Of = City.Definition.Classes.FindByPredicate([Class](const FDreamCityRoadClass& Each) { return Each.Name == Class; });
		FDreamCityStreetPiece Road;
		return Of && DreamCity::StreetPiece(Layout, SubEdge, *Of, false, Road) ? Road.Section.Length : -1.0;
	};
	int32 Corners = 0;
	int32 Lengths = 0;
	double WorstBefore = 0.0;
	double WorstAfter = 0.0;
	for (const FDreamCityCornerPiece& Corner : DreamCity::CornerPieces(Layout, City.Definition.Classes, Signalled))
	{
		if (Corner.Node != Cross)
		{
			continue;
		}
		++Corners;
		const TMap<FName, double>& Values = Corner.Piece.Section.Values;
		Lengths += Values.FindRef(DreamCity::CornerValues::FirstLength) == RoadLength(Corner.First) && Values.FindRef(DreamCity::CornerValues::LastLength) == RoadLength(Corner.Last)
			&& Values.FindRef(DreamCity::CornerValues::FirstLength) > 1000.0 ? 1 : 0;
		const double Across = Corner.Piece.Section.Width - 80.0;
		const FVector Back = Corner.Piece.Bend(FTransform(FVector(Across, -1200.0, 0.0))).GetLocation();
		const FVector On = Corner.Piece.Bend(FTransform(FVector(Across, Corner.Piece.Section.Length + 1240.0, 0.0))).GetLocation();
		// The avenues are 12 m kerb to kerb: 6.8 m from the centreline is 80 cm in from the kerb.
		WorstBefore = FMath::Max(WorstBefore, FMath::Abs(FromCentre(Corner.First, Back) - 680.0));
		WorstAfter = FMath::Max(WorstAfter, FMath::Abs(FromCentre(Corner.Last, On) - 680.0));
	}
	TestEqual(TEXT("four corners where the avenues cross"), Corners, 4);
	TestTrue(FString::Printf(TEXT("12 m back along the first road, 80 cm in from its kerb (off by %.1f cm at most)"), WorstBefore), WorstBefore < 2.0);
	TestTrue(FString::Printf(TEXT("12.4 m on along the last road, 80 cm in from its kerb (off by %.1f cm at most)"), WorstAfter), WorstAfter < 2.0);
	TestEqual(TEXT("each reads how long its two roads run between their junctions, as road.length does"), Lengths, 4);

	// A profile reads them as lengths: a sign only where its road runs far enough back.
	const FDreamCityDcgResult Reads = DreamCity::Dcg::Compile(TEXT(R"DCG(profile Signs(Kit = "@test/kits/Street", Corner = true)
{
    Section -> split(Y) "[Start][Rest]"
    Rest(Size = 1m, Scalable) -> nil
    Start(Size = 40cm) when corner.first_length > 13m && corner.last_length > 13m -> mesh(Kit.Lamp, Fit = None, Place = 0, Offset = (10cm, -12m, 0))
    Start -> nil
}
)DCG"), TEXT("Signs.dcg"));
	TestFalse(TEXT("corner.first_length and corner.last_length read as lengths"), Reads.HasErrors());
	return true;
}
}

#endif
