// Copyright DreamMoon. All Rights Reserved.

// Open public ground: the lots round a plaza or the shore of a lake face it, as they face a street. Their edges along it
// are Front, tagged open and with the kind of ground, wherever a street is not across; a lot with no street to face
// starts at the ground it faces. The same land kept clear without being open ground (the back alleys' way) gives the same
// lots, backs to it.

#include "DreamCityLayout.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutOpenGroundTests
{
	using namespace DreamCityTests;

	/** A closed ring in centimetres from metres. */
	TArray<FVector2D> RingOf(const TConstArrayView<FVector2D> Metres)
	{
		TArray<FVector2D> Ring;
		for (const FVector2D& Point : Metres)
		{
			Ring.Add(Point * 100.0);
		}
		return Ring;
	}

	double DistanceToRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (int32 Index = 0; Index < Ring.Num(); ++Index)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[(Index + 1) % Ring.Num()];
			const FVector2D AB = B - A;
			const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, AB) / AB.SizeSquared(), 0.0, 1.0);
			Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, A + AB * T));
		}
		return Nearest;
	}

	/** Whether edge Edge of a lot runs along a ring: its ends and its middle on it. */
	bool AlongRing(const FDreamCityLot& Lot, const int32 Edge, const TArray<FVector2D>& Ring)
	{
		const FVector2D& A = Lot.Polygon[Edge];
		const FVector2D& B = Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()];
		return DistanceToRing(Ring, A) < 5.0 && DistanceToRing(Ring, B) < 5.0 && DistanceToRing(Ring, (A + B) * 0.5) < 5.0;
	}

	/** The lot's corners as a sorted list, to tell whether two layouts cut the same lot whichever corner they start it at. */
	TArray<FVector2D> SortedCorners(const FDreamCityLot& Lot)
	{
		TArray<FVector2D> Corners = Lot.Polygon;
		Corners.Sort([](const FVector2D& A, const FVector2D& B) { return A.X != B.X ? A.X < B.X : A.Y < B.Y; });
		return Corners;
	}

	bool SameLots(const FDreamCityLayout& A, const FDreamCityLayout& B)
	{
		if (A.Lots.Num() != B.Lots.Num())
		{
			return false;
		}
		for (const FDreamCityLot& Lot : A.Lots)
		{
			const int32 Found = B.FindLot(Lot.Id);
			if (Found == INDEX_NONE || Lot.bInner != B.Lots[Found].bInner || Lot.Polygon.Num() != B.Lots[Found].Polygon.Num())
			{
				return false;
			}
			const TArray<FVector2D> Mine = SortedCorners(Lot);
			const TArray<FVector2D> Theirs = SortedCorners(B.Lots[Found]);
			for (int32 Corner = 0; Corner < Mine.Num(); ++Corner)
			{
				if (!Mine[Corner].Equals(Theirs[Corner], 0.01))
				{
					return false;
				}
			}
		}
		return true;
	}

	bool Tagged(const FDreamCityLotEdge& Edge, const FName Tag)
	{
		return Edge.Tags.Contains(Tag);
	}
}

namespace DreamCityLayoutOpenGroundTests
{
	using namespace DreamCityTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutPlazaLotsTest, "DreamCity.Layout.OpenGround.LotsFaceAPlazaTheyBackOntoAsTheyFaceAStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutPlazaLotsTest::RunTest(const FString& Parameters)
{
	// A plaza 25 m by 40 m in the middle of the block at the second column, bottom row: frontage lots reach 30 m deep from
	// the streets round it, so the land between their backs and the plaza is inner land.
	const TArray<FVector2D> Plaza = RingOf({ FVector2D(150, 30), FVector2D(175, 30), FVector2D(175, 70), FVector2D(150, 70) });

	FDreamCityLayoutInput Open = TownInput();
	Open.Lots.OpenGround.Add({ EDreamCityOpenKind::Plaza, Plaza });
	const FDreamCityLayout Faced = RunLayout(*this, Open);

	FDreamCityLayoutInput Kept = TownInput();
	Kept.Lots.KeepOut.Add(Plaza);
	const FDreamCityLayout Behind = RunLayout(*this, Kept);

	TestTrue(TEXT("the same lots, whether the ground is open or only kept clear"), SameLots(Faced, Behind));

	int32 OnPlaza = 0;
	for (const FDreamCityLot& Lot : Faced.Lots)
	{
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			if (!AlongRing(Lot, Edge, Plaza))
			{
				continue;
			}
			++OnPlaza;
			const FDreamCityLotEdge& Out = Lot.Edges[Edge];
			TestTrue(FString::Printf(TEXT("%s: an edge along the plaza is a front"), *Lot.Id.ToString()), Out.Category == EDreamCityEdgeCategory::Front);
			TestTrue(TEXT("tagged open and plaza"), Tagged(Out, DreamCity::LotEdgeTags::Open) && Tagged(Out, DreamCity::LotEdgeTags::Plaza) && !Tagged(Out, DreamCity::LotEdgeTags::Park));
			TestFalse(TEXT("with no street across it"), Out.Neighbor.IsValid());
		}
	}
	TestTrue(FString::Printf(TEXT("lots stand along the plaza (%d edges)"), OnPlaza), OnPlaza >= 4);

	// Kept clear alone, those edges are blank sides and backs, as ever.
	int32 Blank = 0;
	for (const FDreamCityLot& Lot : Behind.Lots)
	{
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			if (AlongRing(Lot, Edge, Plaza))
			{
				++Blank;
				TestTrue(TEXT("a side or a back where the ground is only kept clear"), Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Side || Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Back);
				TestTrue(TEXT("and untagged"), Lot.Edges[Edge].Tags.IsEmpty());
			}
		}
	}
	TestEqual(TEXT("the same edges"), Blank, OnPlaza);

	// A lot with no street to face fronts the plaza, and starts there.
	int32 InnerOnPlaza = 0;
	for (const FDreamCityLot& Lot : Faced.Lots)
	{
		const bool bStreet = Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front && Edge.Neighbor.IsValid(); });
		if (!Lot.bInner || bStreet || !Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Tagged(Edge, DreamCity::LotEdgeTags::Open); }))
		{
			continue;
		}
		++InnerOnPlaza;
		TestTrue(TEXT("it starts at an edge along the plaza"), Tagged(Lot.Edges[0], DreamCity::LotEdgeTags::Open) && Lot.Edges[0].Category == EDreamCityEdgeCategory::Front);
		TestTrue(TEXT("and is as wide as the ground it faces"), Lot.Values.FindRef(DreamCity::LotValues::Frontage) > 1000.0);
		TestTrue(TEXT("with a back to it"), Lot.Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Back; }));
		const int32 Was = Behind.FindLot(Lot.Id);
		TestTrue(TEXT("where it faced nothing before"), Was != INDEX_NONE && !Behind.Lots[Was].Edges.ContainsByPredicate([](const FDreamCityLotEdge& Edge) { return Edge.Category == EDreamCityEdgeCategory::Front; }));
	}
	TestTrue(FString::Printf(TEXT("an inner lot faces only the plaza (%d)"), InnerOnPlaza), InnerOnPlaza >= 1);

	// Streets and the walls between lots are as they were.
	int32 Streets = 0;
	for (const FDreamCityLot& Lot : Faced.Lots)
	{
		const int32 Was = Behind.FindLot(Lot.Id);
		for (int32 Edge = 0; Was != INDEX_NONE && Edge < Lot.Edges.Num(); ++Edge)
		{
			if (AlongRing(Lot, Edge, Plaza))
			{
				continue;
			}
			const FDreamCityLotEdge& Now = Lot.Edges[Edge];
			const FDreamCityLotEdge* Before = Behind.Lots[Was].Edges.IsValidIndex(Edge) && Behind.Lots[Was].Polygon[Edge].Equals(Lot.Polygon[Edge], 0.01) ? &Behind.Lots[Was].Edges[Edge] : nullptr;
			if (Before && Now.Category == EDreamCityEdgeCategory::Front && Now.Neighbor.IsValid())
			{
				++Streets;
				TestTrue(TEXT("a street's frontage is still a front of the same street"), Before->Category == EDreamCityEdgeCategory::Front && Before->Neighbor == Now.Neighbor && Now.Tags.IsEmpty());
			}
		}
	}
	TestTrue(FString::Printf(TEXT("streets are still faced (%d edges)"), Streets), Streets > 20);

	DrawLayout(*this, TEXT("OpenGround_Plaza"), Faced);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutLakeLotsTest, "DreamCity.Layout.OpenGround.LotsFaceTheShoreOfALakeAsWellAsTheirStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutLakeLotsTest::RunTest(const FString& Parameters)
{
	// A lake 60 m by 50 m in the middle of the block at the second column, bottom row; its bank is the shore. The lots
	// along the streets reach the shore, and what lies between is inner land along it.
	const TArray<FVector2D> Shore = RingOf({ FVector2D(120, 20), FVector2D(180, 20), FVector2D(180, 70), FVector2D(120, 70) });
	FDreamCityLayoutInput Input = TownInput();
	FDreamCityRoad Lake = MakeBoundary(TEXT("Lake"), { FVector2D(120, 20), FVector2D(180, 20), FVector2D(180, 70), FVector2D(120, 70) });
	Lake.Kind = EDreamCityRoadKind::Water;
	Input.Roads.Add(Lake);
	const FDreamCityLayout Layout = RunLayout(*this, Input);

	int32 OnShore = 0;
	int32 AlsoOnStreet = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		bool bStreet = false;
		bool bWater = false;
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			const FDreamCityLotEdge& Out = Lot.Edges[Edge];
			if (Out.Category == EDreamCityEdgeCategory::Front && Out.Neighbor.IsValid())
			{
				bStreet = true;
			}
			if (!AlongRing(Lot, Edge, Shore))
			{
				continue;
			}
			++OnShore;
			bWater = true;
			TestTrue(FString::Printf(TEXT("%s: an edge along the shore is a front"), *Lot.Id.ToString()), Out.Category == EDreamCityEdgeCategory::Front);
			TestTrue(TEXT("tagged open and water, and still boundary"), Tagged(Out, DreamCity::LotEdgeTags::Open) && Tagged(Out, DreamCity::LotEdgeTags::Water) && Tagged(Out, TEXT("boundary")));
			TestFalse(TEXT("with no street across it"), Out.Neighbor.IsValid());
		}
		AlsoOnStreet += bStreet && bWater ? 1 : 0;
		// The shore is the only thing that is open here.
		for (const FDreamCityLotEdge& Out : Lot.Edges)
		{
			TestTrue(TEXT("the open tag marks the shore and nothing else"), !Tagged(Out, DreamCity::LotEdgeTags::Open) || Tagged(Out, DreamCity::LotEdgeTags::Water));
		}
	}
	TestTrue(FString::Printf(TEXT("lots stand along the shore (%d edges)"), OnShore), OnShore >= 6);
	TestTrue(FString::Printf(TEXT("some of them between their street and the water (%d)"), AlsoOnStreet), AlsoOnStreet >= 2);

	// The water is no street: the lot's frontage is the street's.
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		double Street = 0;
		for (int32 Edge = 0; Edge < Lot.Edges.Num(); ++Edge)
		{
			if (Lot.Edges[Edge].Category == EDreamCityEdgeCategory::Front && Lot.Edges[Edge].Neighbor == Lot.FrontageEdge && Lot.FrontageEdge.IsValid())
			{
				Street += FVector2D::Distance(Lot.Polygon[Edge], Lot.Polygon[(Edge + 1) % Lot.Polygon.Num()]);
			}
		}
		if (Lot.FrontageEdge.IsValid())
		{
			TestEqual(TEXT("frontage is along the street"), Lot.Values.FindRef(DreamCity::LotValues::Frontage), Street, 0.01);
		}
	}
	DrawLayout(*this, TEXT("OpenGround_Lake"), Layout);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutOpenAcrossTest, "DreamCity.Layout.OpenGround.AStreetWithAParkAcrossIsTaggedAndStillAStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutOpenAcrossTest::RunTest(const FString& Parameters)
{
	// Rules with a park across V1 in the block to its east, as zoning would write them for the block west of it.
	const FDreamCityLayout Plain = RunLayout(*this, TownInput());
	const FDreamCityId Street = ParentOf(TEXT("V1"));
	TSet<FDreamCityId> SubEdges;
	for (const FDreamCitySubEdge& SubEdge : Plain.Network.SubEdges)
	{
		if (SubEdge.Parent == Street)
		{
			SubEdges.Add(SubEdge.Id);
		}
	}
	if (!TestTrue(TEXT("the street has sub-edges"), !SubEdges.IsEmpty()))
	{
		return false;
	}

	FDreamCityLayoutInput Input = TownInput();
	for (const FDreamCityId& SubEdge : SubEdges)
	{
		Input.Lots.OpenAcross.Add(SubEdge, EDreamCityOpenKind::Park);
	}
	const FDreamCityLayout Layout = RunLayout(*this, Input);
	TestTrue(TEXT("the same lots"), SameLots(Plain, Layout));

	int32 OnStreet = 0;
	int32 Untagged = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const int32 Was = Plain.FindLot(Lot.Id);
		for (int32 Edge = 0; Was != INDEX_NONE && Edge < Lot.Edges.Num(); ++Edge)
		{
			const FDreamCityLotEdge& Out = Lot.Edges[Edge];
			if (Out.Category != EDreamCityEdgeCategory::Front)
			{
				TestTrue(TEXT("only fronts are tagged"), Out.Tags.IsEmpty() || Tagged(Out, TEXT("boundary")) || Tagged(Out, TEXT("wall")));
				continue;
			}
			if (Out.Neighbor == Street)
			{
				++OnStreet;
				TestTrue(TEXT("a front on that street is tagged open and park"), Tagged(Out, DreamCity::LotEdgeTags::Open) && Tagged(Out, DreamCity::LotEdgeTags::Park));
			}
			else
			{
				++Untagged;
				TestTrue(TEXT("and a front on another street is not"), Out.Tags.IsEmpty());
			}
			TestTrue(TEXT("it is a front of the same street as before"), Plain.Lots[Was].Edges.IsValidIndex(Edge) && Plain.Lots[Was].Edges[Edge].Neighbor == Out.Neighbor);
		}
	}
	TestTrue(FString::Printf(TEXT("lots front the street (%d tagged, %d on other streets)"), OnStreet, Untagged), OnStreet >= 6 && Untagged > 20);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
