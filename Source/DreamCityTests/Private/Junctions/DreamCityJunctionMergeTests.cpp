// Copyright DreamMoon. All Rights Reserved.

// Junction merging on the layouts of the junction cases: near junctions become one where that gives a sane
// junction, a degree-two node between them is absorbed, and what would become a star is left standing and
// reported instead.

#include "DreamCityJunctionMerge.h"
#include "DreamCityLayout.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Fixtures/DreamCityRoadFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityJunctionMergeTests
{
	constexpr int32 Arterial = 3;
	constexpr int32 CollectorRank = 2;

	struct FSiteBuilder
	{
		FDreamCityJunctionSite Site;

		FSiteBuilder(const uint64 Node, const FVector2D Center, const int32 Rank)
		{
			Site.Node = FDreamCityId(EDreamCityIdKind::Node, Node);
			Site.Center = Center;
			Site.ClassRank = Rank;
		}

		FSiteBuilder& Road(const double Degrees, const double Width, const int32 Link = INDEX_NONE, const double Crossing = 0)
		{
			FDreamCityJunctionLeg Leg;
			Leg.SubEdge = FDreamCityId(EDreamCityIdKind::Edge, Site.Node.Value * 100 + Site.Legs.Num());
			Leg.Direction = FVector2D(FMath::Cos(FMath::DegreesToRadians(Degrees)), FMath::Sin(FMath::DegreesToRadians(Degrees)));
			Leg.LeftHalfWidth = Width * 0.5;
			Leg.RightHalfWidth = Width * 0.5;
			Leg.CornerRadius = 600;
			Leg.CrossingDepth = Crossing;
			Site.Legs.Add(Leg);
			Site.LegLinks.Add(Link);
			return *this;
		}
	};

	FDreamCityJunctionLink Link(const int32 A, const int32 B, const double Length)
	{
		FDreamCityJunctionLink Result;
		Result.SiteA = A;
		Result.SiteB = B;
		Result.Length = Length;
		return Result;
	}

	/** The plan's groups as sets of node values, for comparing plans made from differently ordered inputs. */
	TArray<TArray<uint64>> NodeGroups(const FDreamCityJunctionMergePlan& Plan, const TArray<FDreamCityJunctionSite>& Sites)
	{
		TArray<TArray<uint64>> Result;
		for (const TArray<int32>& Group : Plan.Groups)
		{
			TArray<uint64>& Nodes = Result.AddDefaulted_GetRef();
			for (const int32 Site : Group)
			{
				Nodes.Add(Sites[Site].Node.Value);
			}
			Nodes.Sort();
		}
		Result.Sort([](const TArray<uint64>& A, const TArray<uint64>& B) { return A[0] < B[0]; });
		return Result;
	}

	/** Two branches meeting an arterial 14 m apart, and a collector crossing it 10 m further on. */
	void NearJunctions(TArray<FDreamCityJunctionSite>& Sites, TArray<FDreamCityJunctionLink>& Links)
	{
		Links = { Link(0, 1, 1400), Link(1, 2, 1000) };
		Sites = {
			FSiteBuilder(1, FVector2D(0, 0), Arterial).Road(180, 1800).Road(0, 1800, 0).Road(45, 800).Site,
			FSiteBuilder(2, FVector2D(1400, 0), Arterial).Road(180, 1800, 0).Road(0, 1800, 1).Road(225, 800).Site,
			FSiteBuilder(3, FVector2D(2400, 0), Arterial).Road(180, 1800, 1).Road(0, 1800).Road(90, 1200).Road(270, 1200).Site,
		};
	}
}

using namespace DreamCityJunctionMergeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeCascadeTest, "DreamCity.Junctions.Merging.NearBranchesBecomeOneCrossButNotAStar",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeCascadeTest::RunTest(const FString& Parameters)
{
	TArray<FDreamCityJunctionSite> Sites;
	TArray<FDreamCityJunctionLink> Links;
	NearJunctions(Sites, Links);
	const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());

	// The two branches become a four-way junction before anything swallows the crossing beyond: taking the
	// crossing as well would make six roads.
	if (!TestEqual(TEXT("two junctions"), Plan.Groups.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("the branches' junctions are one"), Plan.Groups[0], TArray<int32>({ 0, 1 }));
	TestEqual(TEXT("the crossing stands alone"), Plan.Groups[1], TArray<int32>({ 2 }));
	TestTrue(TEXT("between the two branch junctions, the arterial being equal on both"), Plan.Centers[0].Equals(FVector2D(700, 0), 0.01));

	// They still overlap, and that is said rather than clamped away.
	if (TestEqual(TEXT("one overlap left"), Plan.Conflicts.Num(), 1))
	{
		TestTrue(TEXT("refused for making too many roads"), Plan.Conflicts[0].Refusal == EDreamCityJunctionMergeRefusal::TooManyRoads);
		TestTrue(TEXT("it needs more road than there is"), Plan.Conflicts[0].Needed > Plan.Conflicts[0].Length);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeDegreeTwoTest, "DreamCity.Junctions.Merging.ADegreeTwoNodeBetweenJunctionsIsAbsorbed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeDegreeTwoTest::RunTest(const FString& Parameters)
{
	// The same two branches, but the arterial becomes a collector at a node halfway between them.
	const TArray<FDreamCityJunctionLink> Links = { Link(0, 1, 700), Link(1, 2, 700) };
	const TArray<FDreamCityJunctionSite> Sites = {
		FSiteBuilder(1, FVector2D(0, 0), Arterial).Road(180, 1800).Road(0, 1800, 0).Road(45, 800).Site,
		FSiteBuilder(2, FVector2D(700, 0), Arterial).Road(180, 1800, 0).Road(0, 1200, 1).Site,
		FSiteBuilder(3, FVector2D(1400, 0), CollectorRank).Road(180, 1200, 1).Road(0, 1200).Road(225, 800).Site,
	};
	const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());

	if (!TestEqual(TEXT("one junction"), Plan.Groups.Num(), 1))
	{
		return false;
	}
	TestEqual(TEXT("of all three nodes"), Plan.Groups[0], TArray<int32>({ 0, 1, 2 }));
	TestTrue(TEXT("with no overlap left"), Plan.Conflicts.IsEmpty());
	// The arterial's nodes are the important ones: the collector's does not pull the junction east.
	TestTrue(TEXT("standing on the arterial's nodes"), Plan.Centers[0].Equals(FVector2D(350, 0), 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeShortApproachTest, "DreamCity.Junctions.Merging.CrossingsCountWhenJunctionsAreSpaced",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeShortApproachTest::RunTest(const FString& Parameters)
{
	// A diagonal branch and a perpendicular one 18 m apart along an arterial, each road with a 4 m crossing.
	const TArray<FDreamCityJunctionLink> Links = { Link(0, 1, 1800) };
	const TArray<FDreamCityJunctionSite> Sites = {
		FSiteBuilder(1, FVector2D(0, 0), Arterial).Road(180, 1800, INDEX_NONE, 400).Road(0, 1800, 0, 400).Road(45, 800, INDEX_NONE, 400).Site,
		FSiteBuilder(2, FVector2D(1800, 0), Arterial).Road(180, 1800, 0, 400).Road(0, 1800, INDEX_NONE, 400).Road(270, 800, INDEX_NONE, 400).Site,
	};
	const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());
	TestEqual(TEXT("faces and crossings do not fit in 18 m: one junction"), Plan.Groups.Num(), 1);
	TestTrue(TEXT("no overlap left"), Plan.Conflicts.IsEmpty());

	// 60 m apart they fit, and stay two.
	TArray<FDreamCityJunctionSite> Apart = Sites;
	Apart[1].Center = FVector2D(6000, 0);
	const FDreamCityJunctionMergePlan Separate = PlanJunctionMerges(Apart, { Link(0, 1, 6000) }, FDreamCityJunctionMergeSettings());
	TestEqual(TEXT("60 m apart: two junctions"), Separate.Groups.Num(), 2);
	TestTrue(TEXT("and nothing to report"), Separate.Conflicts.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeRefusalsTest, "DreamCity.Junctions.Merging.RoadsLeavingTogetherOrFarApartAreNotMerged",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeRefusalsTest::RunTest(const FString& Parameters)
{
	// Two side streets leaving an arterial 3 m apart, nearly parallel: merged, they would leave together.
	{
		const TArray<FDreamCityJunctionSite> Sites = {
			FSiteBuilder(1, FVector2D(0, 0), Arterial).Road(180, 1800).Road(0, 1800, 0).Road(80, 800).Site,
			FSiteBuilder(2, FVector2D(300, 0), Arterial).Road(180, 1800, 0).Road(0, 1800).Road(85, 800).Site,
		};
		const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, { Link(0, 1, 300) }, FDreamCityJunctionMergeSettings());
		TestEqual(TEXT("left as two junctions"), Plan.Groups.Num(), 2);
		if (TestEqual(TEXT("with their overlap reported"), Plan.Conflicts.Num(), 1))
		{
			TestTrue(TEXT("because two roads would leave together"), Plan.Conflicts[0].Refusal == EDreamCityJunctionMergeRefusal::RoadsTooClose);
		}
	}
	// Two junctions whose faces overlap across a long road -- huge acute faces -- are too far apart to merge.
	{
		FDreamCityJunctionMergeSettings Settings;
		Settings.MaxMergeDistance = 1000;
		const TArray<FDreamCityJunctionSite> Sites = {
			FSiteBuilder(1, FVector2D(0, 0), Arterial).Road(180, 1800).Road(0, 1800, 0).Road(20, 1800).Site,
			FSiteBuilder(2, FVector2D(3000, 0), Arterial).Road(180, 1800, 0).Road(0, 1800).Road(200, 1800).Site,
		};
		const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, { Link(0, 1, 3000) }, Settings);
		TestEqual(TEXT("left as two junctions"), Plan.Groups.Num(), 2);
		if (TestEqual(TEXT("with their overlap reported"), Plan.Conflicts.Num(), 1))
		{
			TestTrue(TEXT("because they are too far apart"), Plan.Conflicts[0].Refusal == EDreamCityJunctionMergeRefusal::TooFar);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeOrderTest, "DreamCity.Junctions.Merging.TheOrderSitesAreListedInChangesNothing",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeOrderTest::RunTest(const FString& Parameters)
{
	TArray<FDreamCityJunctionSite> Sites;
	TArray<FDreamCityJunctionLink> Links;
	NearJunctions(Sites, Links);
	const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());

	// The same layout with the sites listed backwards and the two links swapped, each leg re-pointed to match.
	TArray<FDreamCityJunctionSite> Reversed = { Sites[2], Sites[1], Sites[0] };
	const TArray<FDreamCityJunctionLink> ReversedLinks = { Link(1, 0, 1000), Link(2, 1, 1400) };
	for (int32& LinkIndex : Reversed[0].LegLinks)
	{
		LinkIndex = LinkIndex == 1 ? 0 : LinkIndex;
	}
	for (int32& LinkIndex : Reversed[1].LegLinks)
	{
		LinkIndex = LinkIndex == 0 ? 1 : (LinkIndex == 1 ? 0 : LinkIndex);
	}
	for (int32& LinkIndex : Reversed[2].LegLinks)
	{
		LinkIndex = LinkIndex == 0 ? 1 : LinkIndex;
	}
	const FDreamCityJunctionMergePlan Again = PlanJunctionMerges(Reversed, ReversedLinks, FDreamCityJunctionMergeSettings());

	TestTrue(TEXT("the same nodes grouped the same way"), NodeGroups(Plan, Sites) == NodeGroups(Again, Reversed));
	TestEqual(TEXT("the same overlaps left"), Again.Conflicts.Num(), Plan.Conflicts.Num());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeManyTest, "DreamCity.Junctions.Merging.EveryOverlapIsMergedHoweverManyThereAre",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeManyTest::RunTest(const FString& Parameters)
{
	// A town's worth of streets: forty places along as many roads where a side street leaves to the north and another,
	// 5 m on, to the south. Each pair belongs merged into a cross, and a town of hundreds of junctions has more such
	// pairs than a few dozen.
	constexpr int32 Pairs = 40;
	TArray<FDreamCityJunctionSite> Sites;
	TArray<FDreamCityJunctionLink> Links;
	for (int32 Pair = 0; Pair < Pairs; ++Pair)
	{
		const FVector2D At(Pair * 10000.0, 0.0);
		Links.Add(Link(2 * Pair, 2 * Pair + 1, 500));
		Sites.Add(FSiteBuilder(2 * Pair + 1, At, CollectorRank).Road(180, 800).Road(0, 800, Pair).Road(90, 800).Site);
		Sites.Add(FSiteBuilder(2 * Pair + 2, At + FVector2D(500, 0), CollectorRank).Road(180, 800, Pair).Road(0, 800).Road(270, 800).Site);
	}
	const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());

	TestEqual(TEXT("one cross for each pair"), Plan.Groups.Num(), Pairs);
	int32 Crosses = 0;
	for (const TArray<int32>& Group : Plan.Groups)
	{
		Crosses += Group.Num() == 2 && Group[1] == Group[0] + 1 ? 1 : 0;
	}
	TestEqual(TEXT("each of the pair's two junctions"), Crosses, Pairs);
	TestTrue(TEXT("and no overlap left standing unsaid"), Plan.Conflicts.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeSameRoadsTwiceTest, "DreamCity.Junctions.Merging.TwoMergedWhereTheSameRoadsMeetAreToldApart",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeSameRoadsTwiceTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	// A ring an avenue crosses twice, and inside it a street from the ring to the ring that meets it 17 m from each of the
	// avenue's crossings: on each side the two junctions overlap and are merged, and both merged junctions are where the
	// same three roads meet. Two short roads cross the street's middle and the ring's foot, so each road leaving a merged
	// junction leads somewhere near and none is taken to leave along the avenue.
	FDreamCityLayoutInput Input;
	Input.City = TEXT("Twice");
	Input.Seed = 5;
	Input.bRecordRecipes = true;
	Input.Lots = TownLotRules();
	Input.Streets.Classes.Add(TEXT("Ring")).Rank = 4;
	Input.Streets.Classes.Add(TEXT("Avenue")).Rank = 3;
	TArray<FVector2D> Loop;
	for (int32 Step = 0; Step <= 180; ++Step)
	{
		const double Angle = FMath::DegreesToRadians(90.0 + 2.0 * (Step % 180));
		Loop.Emplace(200.0 * FMath::Cos(Angle), 200.0 * FMath::Sin(Angle));
	}
	const auto OnRing = [](const double Degrees) { return FVector2D(200.0 * FMath::Cos(FMath::DegreesToRadians(Degrees)), 200.0 * FMath::Sin(FMath::DegreesToRadians(Degrees))); };
	Input.Roads = {
		MakeRoad(TEXT("Ring"), Loop, 20.0, 5.0, false, 0, TEXT("Ring")),
		MakeRoad(TEXT("Avenue"), { FVector2D(-320, -10), FVector2D(320, -10) }, 18.0, 4.0, false, 0, TEXT("Avenue")),
		MakeRoad(TEXT("Street"), { OnRing(178.0), FVector2D(-120, 100), FVector2D(120, 100), OnRing(2.0) }, 10.0, 2.0),
		MakeRoad(TEXT("Middle"), { FVector2D(0, 60), FVector2D(0, 160) }, 10.0, 2.0),
		MakeRoad(TEXT("Foot"), { FVector2D(0, -320), FVector2D(0, -150) }, 10.0, 2.0),
	};
	const FDreamCityLayout Layout = RunLayout(*this, Input);

	const FDreamCityId Ring = ParentOf(TEXT("Ring"));
	const FDreamCityId Avenue = ParentOf(TEXT("Avenue"));
	const FDreamCityId Street = ParentOf(TEXT("Street"));
	TArray<FDreamCityId> Merged;
	for (const FDreamCityNode& Node : Layout.Network.Nodes)
	{
		if (Node.Parents.Num() == 3 && Node.Parents.Contains(Ring) && Node.Parents.Contains(Avenue) && Node.Parents.Contains(Street))
		{
			Merged.Add(Node.Id);
		}
	}
	if (TestEqual(TEXT("on each side the avenue's crossing and the street's meeting are merged into one junction of the three"), Merged.Num(), 2))
	{
		TestNotEqual(TEXT("and the two have identities of their own"), Merged[0], Merged[1]);
	}
	TestFalse(TEXT("no two things share an identity (DCT5103)"),
		Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5103"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityMergeStraightOntoEachOtherTest, "DreamCity.Junctions.Merging.NoMergeLaysTwoStraightRoadsOnEachOther",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityMergeStraightOntoEachOtherTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests;

	// Two pairs of near junctions 30 m apart, the first of each the more important, and two straight roads between the pairs,
	// crosswise: from the first of the south pair to the second of the north, and from the second of the south to the first of
	// the north. The south pair, nearer, is merged first, where its first stands. Merged too, where its first stands, the north
	// pair would end both roads at the same two junctions -- the north's first, standing still, leaving toward where the south's
	// second stood, 20 degrees off its road as it would run.
	const TArray<FDreamCityJunctionLink> Links = { Link(0, 1, 1100), Link(2, 3, 1400), Link(2, 1, 3000), Link(3, 0, 3015) };
	TArray<FDreamCityJunctionSite> Sites = {
		FSiteBuilder(1, FVector2D(0, 0), 30).Road(0, 1000, 0).Road(95.7, 1000, 3).Road(180, 1000).Road(270, 1000).Site,
		FSiteBuilder(2, FVector2D(1100, 0), 20).Road(180, 1000, 0).Road(90, 1000, 2).Road(0, 1000).Site,
		FSiteBuilder(3, FVector2D(1100, 3000), 30).Road(180, 1000, 1).Road(270, 1000, 2).Road(90, 1000).Road(0, 1000).Site,
		FSiteBuilder(4, FVector2D(-300, 3000), 20).Road(0, 1000, 1).Road(275.7, 1000, 3).Road(180, 1000).Site,
	};
	// The roads between the pairs, each one straight stretch.
	for (FDreamCityJunctionSite& Site : Sites)
	{
		for (const int32 LinkIndex : Site.LegLinks)
		{
			Site.LegStraight.Add(LinkIndex == 2 || LinkIndex == 3);
		}
	}
	const FDreamCityJunctionMergePlan Plan = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());
	TestEqual(TEXT("straight: the south pair merged, the north pair not"), NodeGroups(Plan, Sites), TArray<TArray<uint64>>({ { 1, 2 }, { 3 }, { 4 } }));
	const FDreamCityJunctionConflict* North = Plan.Conflicts.FindByPredicate([](const FDreamCityJunctionConflict& Conflict) { return Conflict.Link == 1; });
	TestTrue(TEXT("its overlap said: two of its roads would leave together"), North && North->Refusal == EDreamCityJunctionMergeRefusal::RoadsTooClose);

	// Roads that bend on the way keep apart however their ends are merged: both pairs are.
	for (FDreamCityJunctionSite& Site : Sites)
	{
		Site.LegStraight.Init(false, Site.LegLinks.Num());
	}
	const FDreamCityJunctionMergePlan Bent = PlanJunctionMerges(Sites, Links, FDreamCityJunctionMergeSettings());
	TestEqual(TEXT("bending: both pairs merged"), NodeGroups(Bent, Sites), TArray<TArray<uint64>>({ { 1, 2 }, { 3, 4 } }));

	// As a layout lays it from roads, the network telling which run straight: a street along the south and one along the north,
	// the two straight roads between them, and a road south from the first south junction and north from the first north one to
	// make them the more important. No pipeline runs, so nothing parts what is not merged: the north pair is left standing, said,
	// and no two roads end at the same two junctions.
	FDreamCityLayoutInput Input;
	Input.City = TEXT("Straight");
	Input.Seed = 7;
	Input.bRecordRecipes = true;
	Input.Lots = TownLotRules();
	Input.Roads = {
		MakeRoad(TEXT("South"), { FVector2D(-40, 0), FVector2D(40, 0) }),
		MakeRoad(TEXT("North"), { FVector2D(-40, 30), FVector2D(40, 30) }),
		MakeRoad(TEXT("East"), { FVector2D(11, 0), FVector2D(11, 30) }),
		MakeRoad(TEXT("West"), { FVector2D(0, 0), FVector2D(-3, 30) }),
		MakeRoad(TEXT("Down"), { FVector2D(0, 0), FVector2D(0, -30) }),
		MakeRoad(TEXT("Up"), { FVector2D(11, 30), FVector2D(11, 60) }),
	};
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	TSet<TPair<int32, int32>> Ends;
	int32 Twice = 0;
	for (const FDreamCitySubEdge& Edge : Layout.Network.SubEdges)
	{
		const TPair<int32, int32> Pair(FMath::Min(Edge.StartNode, Edge.EndNode), FMath::Max(Edge.StartNode, Edge.EndNode));
		Twice += Ends.Contains(Pair) ? 1 : 0;
		Ends.Add(Pair);
	}
	TestEqual(TEXT("no two roads end at the same two junctions"), Twice, 0);
	TestTrue(TEXT("the pair not merged is said: two of its roads would leave together (DCT5207)"),
		Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == TEXT("DCT5207") && Diagnostic.Message.Contains(TEXT("leave almost together")); }));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
