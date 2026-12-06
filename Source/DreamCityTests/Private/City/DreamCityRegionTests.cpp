// Copyright DreamMoon. All Rights Reserved.

// A city's regions (City.md, Regions): each block of the first region whose Where holds at its middle, or whose Outline its
// middle lies in; each lot its block's; a road between two regions of the one opening first; each lot the regions of the
// roads its fronts face; and each region its blocks put together -- kept in the asset.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityRegions.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRegionTests
{
	/** Four avenues north to south 100 m apart, the middle one at x = 0, and one east to west across them: eight blocks, the
	 *  four west of the middle avenue Old, opening first, the four east of it New; and a region over nothing. */
	const TCHAR* const RegionTown = TEXT(R"DCT(city Regioned(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        Cross  = line((-310m, 0m), (310m, 0m), Class = Avenue);
        Left   = line((-100m, -160m), (-100m, 160m), Class = Avenue);
        Middle = line((0m, -160m), (0m, 160m), Class = Avenue);
        Right  = line((100m, -160m), (100m, 160m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district Town { Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    region New     { Outline = polygon((0m, -150m), (300m, -150m), (300m, 150m), (0m, 150m)); Opens = 2; }
    region Old     { Where = block.x < 0m; Opens = 1; }
    region Nowhere { Outline = polygon((1000m, 1000m), (1100m, 1000m), (1100m, 1100m)); }
}
)DCT");

	FDreamCityCompiledCity Compile(const FString& Source)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/Regioned.dct"), Source);
		return DreamCity::Project::CompileCity(TEXT("Cities/Regioned.dct"), DreamCityTests::SmallSources(Files));
	}

	double AreaOf(const FDreamCityArea& Area)
	{
		const auto Ring = [](const TArray<FVector2D>& Points)
		{
			double Sum = 0.0;
			for (int32 Index = 0; Index < Points.Num(); ++Index)
			{
				Sum += FVector2D::CrossProduct(Points[Index], Points[(Index + 1) % Points.Num()]);
			}
			return Sum * 0.5;
		};
		double Area2 = Ring(Area.Outer.Points);
		for (const FDreamCityRing& Hole : Area.Holes)
		{
			Area2 += Ring(Hole.Points);
		}
		return Area2;
	}
}

namespace DreamCityRegionTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRegionTest, "DreamCity.Regions.EachBlockLotAndRoadIsOfARegionAndARoadBetweenTwoIsOfTheOneOpeningFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRegionTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(RegionTown);
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors() || !TestEqual(TEXT("three regions"), City.Definition.Regions.Num(), 3))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;

	// The blocks: west of the middle avenue Old, east of it New.
	int32 Old = 0;
	int32 New = 0;
	TMap<FDreamCityId, FName> RegionOfBlock;
	for (const FDreamCityBlock& Block : Layout.Blocks)
	{
		const FName Want = Block.Centroid.X < 0.0 ? FName(TEXT("Old")) : FName(TEXT("New"));
		TestEqual(FString::Printf(TEXT("the block at %s"), *Block.Centroid.ToString()), Block.Region, Want);
		Old += Block.Region == TEXT("Old") ? 1 : 0;
		New += Block.Region == TEXT("New") ? 1 : 0;
		RegionOfBlock.Add(Block.Id, Block.Region);
	}
	TestTrue(FString::Printf(TEXT("four blocks each (%d Old, %d New)"), Old, New), Old == 4 && New == 4);

	// The roads: the middle avenue, between the two, Old's, opening first; the left one Old's, the right one New's.
	int32 Middle = 0;
	for (const FDreamCitySubEdge& SubEdge : Layout.Network.SubEdges)
	{
		if (SubEdge.Layer != 0 || SubEdge.Points.Num() < 2)
		{
			continue;
		}
		const FVector2D A(SubEdge.Points[0]);
		const FVector2D B(SubEdge.Points.Last());
		const FName* Region = Layout.RoadRegions.Find(SubEdge.Id);
		const FString What = FString::Printf(TEXT("the road from %s to %s"), *A.ToString(), *B.ToString());
		if (!TestNotNull(*(What + TEXT(" is of a region")), Region))
		{
			continue;
		}
		if (FMath::Abs(A.X) < 1.0 && FMath::Abs(B.X) < 1.0)
		{
			++Middle;
			TestEqual(*(What + TEXT(", between the two, is of the one opening first")), *Region, FName(TEXT("Old")));
		}
		else if (FMath::Abs(A.X - B.X) < 1.0)
		{
			TestEqual(*What, *Region, A.X < 0.0 ? FName(TEXT("Old")) : FName(TEXT("New")));
		}
		else
		{
			TestEqual(*What, *Region, (A.X + B.X) < 0.0 ? FName(TEXT("Old")) : FName(TEXT("New")));
		}
	}
	TestTrue(TEXT("the middle avenue found"), Middle > 0);

	// The lots: each its block's, and those of New facing the middle avenue face Old too.
	int32 Lots = 0;
	int32 FacingOld = 0;
	for (const FDreamCityLot& Lot : Layout.Lots)
	{
		const FName* Block = RegionOfBlock.Find(Lot.Face);
		if (!Block)
		{
			continue;
		}
		++Lots;
		TestEqual(TEXT("a lot is of its block's region"), Lot.Region, *Block);
		for (const FName Faced : Lot.FacesRegions)
		{
			TestTrue(FString::Printf(TEXT("a lot faces only the regions there are (%s)"), *Faced.ToString()), Faced == TEXT("Old") || Faced == TEXT("New"));
		}
		const FBox2D Box(Lot.Polygon);
		if (Lot.Region == TEXT("New") && Box.Min.X < 2000.0 && Lot.FacesRegions.Contains(FName(TEXT("Old"))))
		{
			++FacingOld;
		}
		if (Lot.Region == TEXT("New") && Box.Min.X > 2500.0 && Box.Max.X < 7500.0 && FMath::Abs(Box.GetCenter().Y) > 4000.0)
		{
			TestFalse(TEXT("a lot of New's away from the middle avenue faces no Old road"), Lot.FacesRegions.Contains(FName(TEXT("Old"))));
		}
	}
	TestTrue(TEXT("lots"), Lots > 20);
	TestTrue(FString::Printf(TEXT("New's lots on the middle avenue face Old's road (%d)"), FacingOld), FacingOld > 0);

	// The regions: Old's and New's blocks put together, the middle avenue's centreline between them; Nowhere's none, said.
	if (!TestEqual(TEXT("the regions kept"), Layout.Regions.Num(), 3))
	{
		return false;
	}
	for (const FDreamCityRegion& Region : Layout.Regions)
	{
		double Area = 0.0;
		for (const FDreamCityArea& Part : Region.Outline)
		{
			Area += AreaOf(Part);
		}
		if (Region.Id == TEXT("Nowhere"))
		{
			TestTrue(TEXT("Nowhere has no block and no outline"), Region.Blocks.IsEmpty() && Region.Outline.IsEmpty());
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s's blocks"), *Region.Id.ToString()), Region.Blocks.Num(), 4);
		TestEqual(FString::Printf(TEXT("%s is one piece"), *Region.Id.ToString()), Region.Outline.Num(), 1);
		// 300 m by 300 m between the boundary and the middle avenue's centreline.
		TestTrue(FString::Printf(TEXT("%s's outline is its half of the city (%.0f m2)"), *Region.Id.ToString(), Area / 10000.0), FMath::IsNearlyEqual(Area / 10000.0, 90000.0, 900.0));
		TestEqual(FString::Printf(TEXT("%s opens in its round"), *Region.Id.ToString()), Region.Opens, Region.Id == TEXT("Old") ? 1 : 2);
	}
	TestTrue(TEXT("a region that takes no block is said"), Layout.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == TEXT("DCT6121") && Diagnostic.Message.Contains(TEXT("Nowhere"));
	}));

	// Kept in the asset.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestTrue(TEXT("baked: the regions and the roads'"), Data->Regions.Num() == 3 && Data->RoadRegions.Num() == Layout.RoadRegions.Num() && Data->RoadRegions.Num() > 0);
	TestTrue(TEXT("baked: the lots' regions"), Data->Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return Lot.Region == TEXT("New"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRegionWordsTest, "DreamCity.Regions.ARegionTakesItsBlocksByAWhereOrAnOutlineAndOpensInARound",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRegionWordsTest::RunTest(const FString& Parameters)
{
	const auto Says = [](const FDreamCityCompiledCity& City, const TCHAR* Words)
	{
		return City.Diagnostics.ContainsByPredicate([Words](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Message.Contains(Words);
		});
	};
	const FString Town(RegionTown);
	TestTrue(TEXT("both a Where and an Outline"), Says(Compile(Town.Replace(TEXT("region Old     { Where = block.x < 0m;"),
		TEXT("region Old     { Where = block.x < 0m; Outline = polygon((0m, 0m), (1m, 0m), (1m, 1m));"))), TEXT("one of the two")));
	TestTrue(TEXT("neither"), Says(Compile(Town.Replace(TEXT("region Old     { Where = block.x < 0m;"), TEXT("region Old     {"))), TEXT("one of the two")));
	TestTrue(TEXT("a round before the first"), Says(Compile(Town.Replace(TEXT("Opens = 1;"), TEXT("Opens = 0;"))), TEXT("Opens")));
	TestTrue(TEXT("twice the name"), Says(Compile(Town.Replace(TEXT("region Nowhere"), TEXT("region Old"))), TEXT("Old")));
	TestTrue(TEXT("something a region has not"), Says(Compile(Town.Replace(TEXT("Opens = 2;"), TEXT("Opens = 2; Colour = 1;"))), TEXT("a region has no Colour")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRegionTouchesTest, "DreamCity.Regions.ARegionTakesTheBlocksItsLineTouchesWhereTheirMiddlesAreFar",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRegionTouchesTest::RunTest(const FString& Parameters)
{
	// Along the right avenue: the four blocks either side of it, their middles 50 m and more from it, their shapes on it.
	const auto Along = [this](const TCHAR* Where, const TCHAR* Extra = TEXT(""))
	{
		const FString Town = FString(RegionTown).Replace(TEXT("    region New "), *FString::Printf(TEXT("%s    region Along { Where = %s; Opens = 3; }\n    region New "), Extra, Where));
		const FDreamCityCompiledCity City = Compile(Town);
		if (!TestFalse(FString::Printf(TEXT("the town along %s compiles"), Where), City.HasErrors()))
		{
			return TArray<FVector2D>();
		}
		TArray<FVector2D> Middles;
		for (const FDreamCityBlock& Block : DreamCity::Project::BuildCity(City).Layout.Blocks)
		{
			if (Block.Region == TEXT("Along"))
			{
				Middles.Add(Block.Centroid);
			}
		}
		return Middles;
	};
	const TArray<FVector2D> Touched = Along(TEXT("touches(Right, 10m)"));
	TestEqual(TEXT("touches: the four blocks either side of the right avenue"), Touched.Num(), 4);
	for (const FVector2D& Middle : Touched)
	{
		TestTrue(FString::Printf(TEXT("touches: the block at %s beside the right avenue"), *Middle.ToString()), Middle.X > 0.0 && Middle.X < 30000.0);
	}
	TestEqual(TEXT("near, from their middles: none"), Along(TEXT("near(Right, 10m)")).Num(), 0);

	// A corridor area across the north-east block's north side: the block reaches inside it, so it touches it.
	const auto AlongStrip = [&Along](const TCHAR* Where)
	{
		return Along(Where, TEXT("    area Strip = polygon((151m, 20m), (159m, 20m), (159m, 200m), (151m, 200m));\n"));
	};
	const TArray<FVector2D> InStrip = AlongStrip(TEXT("touches(Strip, 1m)"));
	TestEqual(TEXT("touches: the one block reaching into the strip"), InStrip.Num(), 1);
	for (const FVector2D& Middle : InStrip)
	{
		TestTrue(FString::Printf(TEXT("touches: the block at %s north-east of the cross"), *Middle.ToString()), Middle.X > 10000.0 && Middle.Y > 0.0);
	}
	TestEqual(TEXT("near the strip, from their middles: none"), AlongStrip(TEXT("near(Strip, 1m)")).Num(), 0);
	TestTrue(TEXT("touches needs a distance"), Compile(FString(RegionTown).Replace(TEXT("region Old     { Where = block.x < 0m;"),
		TEXT("region Old     { Where = touches(Right);"))).HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRegionMiddleTest, "DreamCity.Regions.ABlockIsJudgedAtAMiddleInsideItEvenWhereItsCentroidIsNot",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRegionMiddleTest::RunTest(const FString& Parameters)
{
	// A ring of a block, 10 m wide, round a hole 980 m across: its centroid lies in the hole.
	FDreamCityBlock Ring;
	FDreamCityArea& Area = Ring.Shape.AddDefaulted_GetRef();
	Area.Outer.Points = { FVector2D(0.0, 0.0), FVector2D(100000.0, 0.0), FVector2D(100000.0, 100000.0), FVector2D(0.0, 100000.0) };
	Area.Holes.AddDefaulted_GetRef().Points = { FVector2D(1000.0, 1000.0), FVector2D(1000.0, 99000.0), FVector2D(99000.0, 99000.0), FVector2D(99000.0, 1000.0) };
	Ring.Centroid = FVector2D(50000.0, 50000.0);
	const FVector2D Middle = DreamCity::Regions::MiddleOf(Ring);
	const bool bInOuter = Middle.X > 0.0 && Middle.X < 100000.0 && Middle.Y > 0.0 && Middle.Y < 100000.0;
	const bool bInHole = Middle.X > 1000.0 && Middle.X < 99000.0 && Middle.Y > 1000.0 && Middle.Y < 99000.0;
	TestTrue(*FString::Printf(TEXT("the ring's middle (%s) lies in the ring"), *Middle.ToString()), bInOuter && !bInHole);

	// A block its centroid lies in is judged there.
	FDreamCityBlock Square;
	Square.Shape.AddDefaulted_GetRef().Outer.Points = { FVector2D(0.0, 0.0), FVector2D(1000.0, 0.0), FVector2D(1000.0, 1000.0), FVector2D(0.0, 1000.0) };
	Square.Centroid = FVector2D(500.0, 500.0);
	TestEqual(TEXT("a square's middle is its centroid"), DreamCity::Regions::MiddleOf(Square), Square.Centroid);
	return true;
}
}

#endif
