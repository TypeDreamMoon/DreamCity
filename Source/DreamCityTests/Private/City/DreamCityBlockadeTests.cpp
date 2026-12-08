// Copyright DreamMoon. All Rights Reserved.

// A city's blockades (City.md, Regions): where a way crosses from a region into one opening later -- a road turning off at a
// junction, the ground between the lots facing a road, a walkway off the ground -- and a station's gates, or with none the
// foot of each of its ways out.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityId.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityRegions.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityTransit.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBlockadeTests
{
	/** Four avenues north to south 100 m apart and one east to west across them, west of the middle one Old, opening first,
	 *  east of it New; New's block south of the cross road and east of the middle avenue a park; and a walkway 6 m up across
	 *  the middle avenue north of the cross road. */
	const TCHAR* const BlockadeTown = TEXT(R"DCT(city Blockaded(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        Cross  = line((-310m, 0m), (310m, 0m), Class = Avenue);
        Left   = line((-100m, -160m), (-100m, 160m), Class = Avenue);
        Middle = line((0m, -160m), (0m, 160m), Class = Avenue);
        Right  = line((100m, -160m), (100m, 160m), Class = Avenue);
        Walk   = line((-60m, 75m, 6m), (60m, 75m, 6m), Class = Skyway, Level = 1);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
        class Skyway { Width = 3m; Sidewalk = 0m; Foot = true; }
    }
    district West { Where = block.x < 0m; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    district East { Where = else; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; Reserve = { Park: 1(Where = 0m - block.y - block.x) }; }
    region New { Outline = polygon((0m, -150m), (300m, -150m), (300m, 150m), (0m, 150m)); Opens = 2; }
    region Old { Where = block.x < 0m; Opens = 1; }
}
)DCT");

	/** The street line of the town's avenues off their centrelines: half of 12 m and a 3 m sidewalk, cm. */
	constexpr double StreetLine = 900.0;

	FDreamCityRegion Square(const TCHAR* Id, const int32 Opens, const FVector2D& Min, const FVector2D& Max)
	{
		FDreamCityRegion Region;
		Region.Id = Id;
		Region.Opens = Opens;
		FDreamCityArea& Area = Region.Outline.AddDefaulted_GetRef();
		Area.Outer.Points = { Min, FVector2D(Max.X, Min.Y), Max, FVector2D(Min.X, Max.Y) };
		return Region;
	}

	FDreamCityId PieceAt(const FVector& Location)
	{
		return FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("piece")).Int(int64(Location.X)).Int(int64(Location.Y)).Build();
	}

	/** A river east to west 60 m south of the middle, its banks 8 m, under three avenues north to south crossing it on bridges,
	 *  a cross road north of it: Old the blocks north of the river and west of the middle avenue, opening first; New the rest. */
	const TCHAR* const BankTown = TEXT(R"DCT(city Banked(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        River  = water(line((-320m, -60m), (320m, -60m)), Width = 16m, Bank = 8m, Bridges = Avenue);
        Cross  = line((-310m, 40m), (310m, 40m), Class = Avenue);
        Left   = line((-100m, -160m), (-100m, 160m), Class = Avenue);
        Middle = line((0m, -160m), (0m, 160m), Class = Avenue);
        Right  = line((100m, -160m), (100m, 160m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district All { Where = block.area > 0m2; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    region Old { Where = block.x < 0m && block.y > -60m; Opens = 1; }
    region New { Where = block.area > 0m2; Opens = 2; }
}
)DCT");

	/** The bank town's shores, 16 m either side of the river's middle, and the middles of its banks, 4 m in from them, cm. */
	constexpr double NorthBank = -4800.0;
	constexpr double SouthBank = -7200.0;

	/** Two avenues north to south, the middle one Old's, and a third turning off it at its middle to the north-east, at 45
	 *  degrees: Old the blocks west of the middle avenue, with lots; New the rest, with none. */
	const TCHAR* const SkewTown = TEXT(R"DCT(city Skewed(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        Left   = line((-100m, -160m), (-100m, 160m), Class = Avenue);
        Middle = line((0m, -160m), (0m, 160m), Class = Avenue);
        Aslant = line((0m, 0m), (160m, 160m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district West { Where = block.x < 0m; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    region Old { Where = block.x < 0m; Opens = 1; }
    region New { Where = block.area > 0m2; Opens = 2; }
}
)DCT");

	/** An avenue north to south, Old's, its street line 15 m out; a lane 40 m long off it at its middle, 50 degrees east of south,
	 *  to a lane north to south: Old the blocks west of the avenue and east of the lane, New the two between, with no lots. */
	const TCHAR* const ShortTown = TEXT(R"DCT(city Short(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        Middle = line((0m, -160m), (0m, 160m), Class = Avenue);
        Short  = line((0m, 0m), (30.6418m, -25.7115m), Class = Lane);
        Back   = line((30.6418m, -160m), (30.6418m, 160m), Class = Lane);
        Left   = line((-100m, -160m), (-100m, 160m), Class = Avenue);
        class Avenue { Width = 24m; Sidewalk = 3m; Lanes = (2, 2); Crossing = 3m; }
        class Lane { Width = 4m; Sidewalk = 2m; Lanes = (1, 1); Crossing = 2m; }
    }
    district West { Where = block.x < 0m; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    region Old { Where = block.x < 0m || block.x > 31m; Opens = 1; }
    region New { Where = block.area > 0m2; Opens = 2; }
}
)DCT");

	/** The bank town with its middle avenue aslant, crossing the river north-east at 45 degrees: Old the blocks north of the river,
	 *  New the ones south of it. */
	const TCHAR* const AslantBankTown = TEXT(R"DCT(city AslantBanked(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        River  = water(line((-320m, -60m), (320m, -60m)), Width = 16m, Bank = 8m, Bridges = Avenue);
        Cross  = line((-310m, 40m), (310m, 40m), Class = Avenue);
        Aslant = line((-100m, -160m), (100m, 40m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district All { Where = block.area > 0m2; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    region Old { Where = block.y > -60m; Opens = 1; }
    region New { Where = block.area > 0m2; Opens = 2; }
}
)DCT");

	/** Two avenues north to south, the middle one bending to the west at its middle, Old's: Old the blocks west of it, with
	 *  lots; New the one east of it, round the outside of the bend, with none. */
	const TCHAR* const BentTown = TEXT(R"DCT(city Bent(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        Left   = line((-150m, -160m), (-150m, 160m), Class = Avenue);
        Middle = line((0m, -160m), (0m, 0m), (-40m, 160m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district West { Where = block.x < -20m; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    region Old { Where = block.x < -20m; Opens = 1; }
    region New { Where = block.area > 0m2; Opens = 2; }
}
)DCT");
}

namespace DreamCityBlockadeTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlockadeTest, "DreamCity.Regions.Blockades.StopUpTheRoadsGroundAndWalkwaysCrossingIntoARegionOpeningLater",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlockadeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Blockaded.dct"), BlockadeTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Blockaded.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;

	// The park: one lot, open ground, east of the middle avenue and south of the cross road.
	const FDreamCityLot* Park = Layout.Lots.FindByPredicate([](const FDreamCityLot& Lot) { return Lot.Use == TEXT("Park"); });
	if (!TestNotNull(TEXT("the park"), Park))
	{
		return false;
	}
	const FBox2D ParkBox(Park->Polygon);
	TestTrue(FString::Printf(TEXT("the park is New's, by the middle avenue, south of the cross road (%s)"), *ParkBox.GetCenter().ToString()),
		Park->Region == TEXT("New") && ParkBox.GetCenter().X > 0.0 && ParkBox.GetCenter().X < 10000.0 && ParkBox.GetCenter().Y < 0.0);

	int32 Roads = 0;
	int32 EdgeRoads = 0;
	double EdgeFenced = 0.0;
	double ParkFenced = 0.0;
	double CornerFenced = 0.0;
	int32 Walkways = 0;
	TSet<FDreamCityId> Ids;
	for (const FDreamCityBlockade& Blockade : Layout.Blockades)
	{
		const FString What = FString::Printf(TEXT("the blockade at %s"), *Blockade.Location.ToString());
		bool bSeen = false;
		Ids.Add(Blockade.Id, &bSeen);
		TestFalse(*(What + TEXT(" is one of its own")), bSeen);
		TestEqual(*(What + TEXT(" is the way into New")), Blockade.Outside, FName(TEXT("New")));
		if (Blockade.Inside.IsNone())
		{
			// From the ground past the town's edge, open with Old: New's roads a metre in from the edge, its blocks' sides
			// on it all along.
			const bool bNorthSouth = FMath::IsNearlyEqual(FMath::Abs(Blockade.Location.Y), 15000.0, 110.0);
			const bool bEast = FMath::IsNearlyEqual(Blockade.Location.X, 30000.0, 110.0);
			TestTrue(*(What + TEXT(", from past the edge, is on it")), bNorthSouth || bEast);
			const FVector2D Inward = bEast ? FVector2D(-1.0, 0.0) : FVector2D(0.0, Blockade.Location.Y > 0.0 ? -1.0 : 1.0);
			TestTrue(*(What + TEXT(", from past the edge, faces in")), Blockade.Across.Equals(Inward, 0.01));
			if (Blockade.Kind == EDreamCityBlockadeKind::Road)
			{
				++EdgeRoads;
				TestTrue(*(What + TEXT(", a road's from past the edge, a metre in on the right avenue or the cross road")),
					(bNorthSouth && FMath::IsNearlyEqual(Blockade.Location.X, 10000.0, 10.0) && FMath::IsNearlyEqual(FMath::Abs(Blockade.Location.Y), 14900.0, 10.0))
					|| (bEast && FMath::IsNearlyEqual(Blockade.Location.X, 29900.0, 10.0) && FMath::Abs(Blockade.Location.Y) < 10.0));
			}
			else if (TestEqual(*(What + TEXT(", from past the edge, a road's or a fence's")), Blockade.Kind, EDreamCityBlockadeKind::Fence))
			{
				EdgeFenced += Blockade.Width;
				TestTrue(*(What + TEXT(", a fence's, is no longer than a stretch")), Blockade.Width <= DreamCity::Regions::FenceStretch + 1.0);
			}
			continue;
		}
		TestEqual(*(What + TEXT(" stands from Old")), Blockade.Inside, FName(TEXT("Old")));
		TestTrue(*(What + TEXT(" stops its way from under to over")), Blockade.MinZ < Blockade.Location.Z && Blockade.Location.Z < Blockade.MaxZ);
		switch (Blockade.Kind)
		{
		case EDreamCityBlockadeKind::Road:
			// The cross road east of the middle avenue, New's, turning off the middle avenue, Old's: a metre past its street line.
			++Roads;
			TestTrue(*(What + TEXT(", a road's, is on the cross road a metre past the middle avenue's street line")),
				FMath::IsNearlyEqual(Blockade.Location.X, StreetLine + 100.0, 10.0) && FMath::Abs(Blockade.Location.Y) < 10.0);
			TestTrue(*(What + TEXT(", a road's, faces east")), Blockade.Across.Equals(FVector2D(1.0, 0.0), 0.01));
			TestEqual(*(What + TEXT(", a road's, is kerb to kerb and its sidewalks")), Blockade.Width, 1800.0f, 1.0f);
			break;
		case EDreamCityBlockadeKind::Fence:
			TestTrue(*(What + TEXT(", a fence's, is no longer than a stretch")), Blockade.Width <= DreamCity::Regions::FenceStretch + 1.0);
			if (FMath::IsNearlyEqual(FMath::Abs(Blockade.Location.Y), StreetLine, 10.0) && Blockade.Location.X > StreetLine)
			{
				// Round the corner from the middle avenue, along the cross road's street line on to the road's blockade:
				// across the park's front where it has no lot's front, and the lots' gaps north of it.
				const double From = Blockade.Location.X - Blockade.Width * 0.5;
				const double To = Blockade.Location.X + Blockade.Width * 0.5;
				TestTrue(*(What + TEXT(", a fence's along the cross road, is between the corner and the road's blockade")),
					From >= StreetLine - 10.0 && To <= StreetLine + DreamCity::Regions::RoadBlockadeIn + DreamCity::Regions::BlockadeDepth * 0.5 + 10.0);
				TestTrue(*(What + TEXT(", a fence's along the cross road, faces away from it")),
					Blockade.Across.Equals(FVector2D(0.0, FMath::Sign(Blockade.Location.Y)), 0.01));
				CornerFenced += Blockade.Location.Y < 0.0 ? Blockade.Width : 0.0;
				break;
			}
			// Otherwise along the middle avenue, New's side, at its street line.
			TestTrue(*(What + TEXT(", a fence's, is on the middle avenue's street line, New's side")), FMath::IsNearlyEqual(Blockade.Location.X, StreetLine, 10.0));
			TestTrue(*(What + TEXT(", a fence's, faces east")), Blockade.Across.Equals(FVector2D(1.0, 0.0), 0.01));
			if (Blockade.Location.Y > ParkBox.Min.Y && Blockade.Location.Y < ParkBox.Max.Y)
			{
				ParkFenced += Blockade.Width;
			}
			break;
		case EDreamCityBlockadeKind::Walkway:
			// Where the walkway leaves the middle avenue for New's block, 6 m up.
			++Walkways;
			TestTrue(*(What + TEXT(", a walkway's, is just past the middle avenue's street line")),
				Blockade.Location.X >= StreetLine && Blockade.Location.X <= StreetLine + DreamCity::Regions::WalkwayStep + 1.0 && FMath::IsNearlyEqual(Blockade.Location.Y, 7500.0, 10.0));
			TestTrue(*(What + TEXT(", a walkway's, is up on it")), FMath::IsNearlyEqual(Blockade.Location.Z, 600.0, 50.0));
			TestTrue(*(What + TEXT(", a walkway's, faces east")), Blockade.Across.Equals(FVector2D(1.0, 0.0), 0.01));
			TestEqual(*(What + TEXT(", a walkway's, is as wide as it")), Blockade.Width, 300.0f, 1.0f);
			break;
		default:
			AddError(What + TEXT(" is of a kind the town has none of"));
			break;
		}
	}
	TestEqual(TEXT("one road turns off into New"), Roads, 1);
	TestTrue(FString::Printf(TEXT("the park's front is fenced all along (%.0f)"), ParkFenced), ParkFenced > 10000.0);
	TestEqual(TEXT("the park fenced round the corner along the cross road, from the middle avenue's street line on to the road's blockade"),
		CornerFenced, DreamCity::Regions::RoadBlockadeIn + DreamCity::Regions::BlockadeDepth * 0.5, 10.0);
	TestEqual(TEXT("from past the edge: the right avenue at both ends and the cross road at its east end"), EdgeRoads, 3);
	TestTrue(FString::Printf(TEXT("from past the edge: New's edge fenced all along but the roads (%.0f)"), EdgeFenced), FMath::IsNearlyEqual(EdgeFenced, 82800.0, 300.0));
	TestEqual(TEXT("the walkway crosses into New once"), Walkways, 1);

	// Kept in the asset; undressed, a city naming no profile for them.
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });
	TestEqual(TEXT("baked: the blockades"), Data->Blockades.Num(), Layout.Blockades.Num());
	TestFalse(TEXT("baked: no pieces where the city names no profile"), Data->Blockades.ContainsByPredicate([](const FDreamCityBlockade& Blockade) { return !Blockade.Pieces.IsEmpty(); }));

	// Two regions opening in one round are open together: nothing between them stopped up.
	DreamCityTests::FFileTable Together = DreamCityTests::SmallFiles();
	Together.Texts.Add(TEXT("Cities/Blockaded.dct"), FString(BlockadeTown).Replace(TEXT("Opens = 2;"), TEXT("Opens = 1;")));
	const FDreamCityCompiledCity Same = DreamCity::Project::CompileCity(TEXT("Cities/Blockaded.dct"), DreamCityTests::SmallSources(Together));
	if (TestFalse(TEXT("one round's town compiles"), Same.HasErrors()))
	{
		const FDreamCityBuiltCity SameBuilt = DreamCity::Project::BuildCity(Same);
		TestEqual(TEXT("no blockade between two regions of one round"), SameBuilt.Layout.Blockades.Num(), 0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBankBlockadeTest, "DreamCity.Regions.Blockades.ABankIsItsBlocksRegionsAndABridgeTheFirstOfItsEnds",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBankBlockadeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Banked.dct"), BankTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Banked.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityLayout& Layout = Built.Layout;
	const FDreamCityNetwork& Network = Layout.Network;
	const auto KindOfWay = [&Network](const FDreamCityId& Way)
	{
		const int32 SubEdge = Network.FindSubEdge(Way);
		const int32 Parent = Network.SubEdges.IsValidIndex(SubEdge) ? Network.SubEdges[SubEdge].ParentIndex : INDEX_NONE;
		return Network.ParentEdges.IsValidIndex(Parent) ? Network.ParentEdges[Parent].Kind : EDreamCityRoadKind::Road;
	};

	// From Old: across the north bank east of the middle bridge; across the south bank either side of the left and the middle
	// bridges, which are Old's, as the north banks they come from; across the avenues going on south from them;
	// and across the cross road east of the middle avenue.
	TArray<FVector2D> BanksFromOld;
	TArray<FVector2D> RoadsFromOld;
	int32 BanksFromNone = 0;
	int32 BankFencesFromOld = 0;
	for (const FDreamCityBlockade& Blockade : Layout.Blockades)
	{
		const FString What = FString::Printf(TEXT("the blockade at %s, from %s"), *Blockade.Location.ToString(), *Blockade.Inside.ToString());
		TestEqual(*(What + TEXT(" is the way into New")), Blockade.Outside, FName(TEXT("New")));
		const bool bBank = KindOfWay(Blockade.Way) == EDreamCityRoadKind::Water;
		// Along a bank stopped up, New's ground beside it from the corner on to its blockade: a fence on the shore, along it.
		if (bBank && Blockade.Kind == EDreamCityBlockadeKind::Fence)
		{
			BankFencesFromOld += Blockade.Inside == TEXT("Old") ? 1 : 0;
			TestTrue(*(What + TEXT(", a fence along a bank, is along it")), FMath::Abs(Blockade.Across.Y) > 0.99);
			continue;
		}
		if (bBank)
		{
			TestEqual(*(What + TEXT(", a bank's, is a road's")), Blockade.Kind, EDreamCityBlockadeKind::Road);
			TestTrue(*(What + TEXT(", a bank's, is in the middle of one")),
				FMath::IsNearlyEqual(Blockade.Location.Y, NorthBank, 30.0) || FMath::IsNearlyEqual(Blockade.Location.Y, SouthBank, 30.0));
			TestEqual(*(What + TEXT(", a bank's, is from the shore to the water and half a depth past either")), Blockade.Width, 900.0f, 20.0f);
			TestTrue(*(What + TEXT(", a bank's, is across it")), FMath::Abs(Blockade.Across.X) > 0.99);
		}
		if (Blockade.Inside == TEXT("Old"))
		{
			(bBank ? BanksFromOld : RoadsFromOld).Add(FVector2D(Blockade.Location));
		}
		else if (bBank && Blockade.Inside.IsNone())
		{
			// From past the town's edge, a metre in from it.
			++BanksFromNone;
			TestTrue(*(What + TEXT(", a bank's from past the edge, is a metre in from it")), FMath::IsNearlyEqual(FMath::Abs(Blockade.Location.X), 29900.0, 30.0));
		}
	}
	const auto Has = [](const TArray<FVector2D>& At, const FVector2D& Where) { return At.ContainsByPredicate([&Where](const FVector2D& Each) { return Each.Equals(Where, 30.0); }); };
	TestEqual(TEXT("five banks stopped up from Old"), BanksFromOld.Num(), 5);
	TestTrue(TEXT("the north bank east of the middle bridge, past its street line"), Has(BanksFromOld, FVector2D(1000.0, NorthBank)));
	for (const double X : { -11000.0, -9000.0, -1000.0, 1000.0 })
	{
		TestTrue(FString::Printf(TEXT("the south bank at %.0f, past the bridge's street line"), X), Has(BanksFromOld, FVector2D(X, SouthBank)));
	}
	TestEqual(TEXT("three roads stopped up from Old"), RoadsFromOld.Num(), 3);
	TestTrue(TEXT("the cross road east of the middle avenue"), Has(RoadsFromOld, FVector2D(1000.0, 4000.0)));
	for (const double X : { -10000.0, 0.0 })
	{
		TestTrue(FString::Printf(TEXT("the avenue at %.0f, south off its bridge"), X), Has(RoadsFromOld, FVector2D(X, -7600.0 - 1000.0)));
	}
	TestTrue(TEXT("New's banks stopped up where they run past the edge"), BanksFromNone > 0);
	TestTrue(TEXT("New's ground along the banks stopped up from Old fenced from the corners on to their blockades"), BankFencesFromOld > 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySkewBlockadeTest, "DreamCity.Regions.Blockades.FencesMeetWhereStreetLinesDoAndARoadAslantIsStoppedPastItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySkewBlockadeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Skewed.dct"), SkewTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Skewed.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	// Where the street lines of the middle avenue and the one aslant meet, along the middle avenue from the junction: north
	// of it, in the narrow corner, (9 m + 9 m cos 45) / sin 45; south of it, in the wide one, (9 m - 9 m cos 45) / sin 45.
	const double Narrow = (StreetLine + StreetLine * UE_INV_SQRT_2) / UE_INV_SQRT_2;
	const double Wide = (StreetLine - StreetLine * UE_INV_SQRT_2) / UE_INV_SQRT_2;
	int32 Roads = 0;
	double NorthFrom = TNumericLimits<double>::Max();
	double SouthTo = -TNumericLimits<double>::Max();
	double NorthFenced = 0.0;
	double SouthFenced = 0.0;
	for (const FDreamCityBlockade& Blockade : Built.Layout.Blockades)
	{
		if (Blockade.Inside != TEXT("Old"))
		{
			continue;
		}
		const FString What = FString::Printf(TEXT("the blockade at %s"), *Blockade.Location.ToString());
		if (Blockade.Kind == EDreamCityBlockadeKind::Road)
		{
			// Where its street lines are past the middle avenue's: the narrow corner's, along it, and a metre on.
			++Roads;
			const FVector2D Expected = FVector2D(1.0, 1.0) * ((Narrow + DreamCity::Regions::RoadBlockadeIn) * UE_INV_SQRT_2);
			TestTrue(FString::Printf(TEXT("%s, the road aslant's, is where its street lines are clear of the middle avenue's (%s)"), *What, *Expected.ToString()),
				FVector2D(Blockade.Location).Equals(Expected, 30.0));
		}
		else if (Blockade.Kind == EDreamCityBlockadeKind::Fence && FMath::IsNearlyEqual(Blockade.Location.X, StreetLine, 10.0))
		{
			const double From = Blockade.Location.Y - Blockade.Width * 0.5;
			const double To = Blockade.Location.Y + Blockade.Width * 0.5;
			if (Blockade.Location.Y > 0.0)
			{
				NorthFrom = FMath::Min(NorthFrom, From);
				NorthFenced += Blockade.Width;
			}
			else
			{
				SouthTo = FMath::Max(SouthTo, To);
				SouthFenced += Blockade.Width;
			}
		}
	}
	TestEqual(TEXT("one road stopped up from Old"), Roads, 1);
	TestEqual(TEXT("the middle avenue fenced, north of the junction, from where its street line meets the one aslant's"), NorthFrom, Narrow, 20.0);
	TestEqual(TEXT("the middle avenue fenced, south of the junction, up to where its street line meets the one aslant's"), SouthTo, -Wide, 20.0);
	TestEqual(TEXT("north of it, on to the town's edge"), NorthFenced, 15000.0 - Narrow, 50.0);
	TestEqual(TEXT("south of it, on to the town's edge"), SouthFenced, 15000.0 - Wide, 50.0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityShortBlockadeTest, "DreamCity.Regions.Blockades.ARoadTooShortToStopPastTheCornerIsFencedBackToIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityShortBlockadeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Short.dct"), ShortTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Short.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	// Along the lane from the avenue, and its street line on the side of the block south of it, 4 m out.
	const FVector2D Along(FMath::Sin(FMath::DegreesToRadians(50.0)), -FMath::Cos(FMath::DegreesToRadians(50.0)));
	const FVector2D South(Along.Y, -Along.X);
	const double LaneLine = 400.0;
	const double AvenueLine = 1500.0;
	// Stopped up at its other end too: its blockade from the avenue at half its length, 20 m; the corner, where its street line
	// meets the avenue's: (15 m + 4 m cos 50) / sin 50.
	const double Stop = 2000.0;
	const double Corner = (AvenueLine + LaneLine * -Along.Y) / Along.X;
	const FVector2D FromBlockade = Along * Stop + South * LaneLine;
	const FVector2D ToCorner = Along * Corner + South * LaneLine;
	int32 Roads = 0;
	bool bHalfway = false;
	bool bBack = false;
	for (const FDreamCityBlockade& Blockade : Built.Layout.Blockades)
	{
		if (Blockade.Inside != TEXT("Old"))
		{
			continue;
		}
		if (Blockade.Kind == EDreamCityBlockadeKind::Road)
		{
			++Roads;
			bHalfway |= FVector2D(Blockade.Location).Equals(Along * Stop, 20.0);
			continue;
		}
		const FVector2D Way(-Blockade.Across.Y, Blockade.Across.X);
		const FVector2D A = FVector2D(Blockade.Location) - Way * (Blockade.Width * 0.5);
		const FVector2D B = FVector2D(Blockade.Location) + Way * (Blockade.Width * 0.5);
		bBack |= (A.Equals(FromBlockade, 20.0) && B.Equals(ToCorner, 20.0)) || (B.Equals(FromBlockade, 20.0) && A.Equals(ToCorner, 20.0));
	}
	TestEqual(TEXT("the lane stopped up from Old at both its ends"), Roads, 2);
	TestTrue(TEXT("the lane's blockade from the avenue at half its length"), bHalfway);
	TestTrue(FString::Printf(TEXT("a fence along the lane's street line from its blockade's end (%s) back to the corner (%s)"), *FromBlockade.ToString(), *ToCorner.ToString()), bBack);

	// Stopped up at one end alone, past the corner, the length of it beyond the street lines at the other its own.
	DreamCityTests::FFileTable Open = DreamCityTests::SmallFiles();
	Open.Texts.Add(TEXT("Cities/Short.dct"), FString(ShortTown).Replace(TEXT(" || block.x > 31m"), TEXT("")));
	const FDreamCityCompiledCity OneEnd = DreamCity::Project::CompileCity(TEXT("Cities/Short.dct"), DreamCityTests::SmallSources(Open));
	if (TestFalse(TEXT("the town stopped up at one end compiles"), OneEnd.HasErrors()))
	{
		const FDreamCityBuiltCity OneBuilt = DreamCity::Project::BuildCity(OneEnd);
		int32 OneRoads = 0;
		for (const FDreamCityBlockade& Blockade : OneBuilt.Layout.Blockades)
		{
			if (Blockade.Inside == TEXT("Old") && Blockade.Kind == EDreamCityBlockadeKind::Road)
			{
				++OneRoads;
				const FVector2D Expected = Along * (Corner + DreamCity::Regions::RoadBlockadeIn);
				TestTrue(FString::Printf(TEXT("the lane's blockade past the corner (%s, %s)"), *Blockade.Location.ToString(), *Expected.ToString()), FVector2D(Blockade.Location).Equals(Expected, 20.0));
			}
		}
		TestEqual(TEXT("the lane stopped up from Old at the avenue alone"), OneRoads, 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAslantBankBlockadeTest, "DreamCity.Regions.Blockades.ABankBesideABridgeAslantIsStoppedPastItsStreetLineAtTheWatersEdge",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAslantBankBlockadeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/AslantBanked.dct"), AslantBankTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/AslantBanked.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityNetwork& Network = Built.Layout.Network;
	// The bridge comes off the south shore, 16 m south of the river's middle, where the avenue crosses it; the bank there is 8 m
	// out to the water's edge. East of the bridge, leaning over it, its street line meets the water's edge (9 m + 8 m cos 45)
	// / sin 45 along; west of it, the shore, 9 m / sin 45.
	const double Foot = -7600.0 + 6000.0;
	const double East = (StreetLine + 800.0 * UE_INV_SQRT_2) / UE_INV_SQRT_2 + DreamCity::Regions::RoadBlockadeIn;
	const double West = StreetLine / UE_INV_SQRT_2 + DreamCity::Regions::RoadBlockadeIn;
	bool bEast = false;
	bool bWest = false;
	for (const FDreamCityBlockade& Blockade : Built.Layout.Blockades)
	{
		const int32 SubEdge = Network.FindSubEdge(Blockade.Way);
		const int32 Parent = Network.SubEdges.IsValidIndex(SubEdge) ? Network.SubEdges[SubEdge].ParentIndex : INDEX_NONE;
		if (!Network.ParentEdges.IsValidIndex(Parent) || Network.ParentEdges[Parent].Kind != EDreamCityRoadKind::Water || Blockade.Inside != TEXT("Old")
			|| !FMath::IsNearlyEqual(Blockade.Location.Y, SouthBank, 30.0))
		{
			continue;
		}
		bEast |= FMath::IsNearlyEqual(Blockade.Location.X, Foot + East, 30.0);
		bWest |= FMath::IsNearlyEqual(Blockade.Location.X, Foot - West, 30.0);
	}
	TestTrue(FString::Printf(TEXT("the south bank east of the bridge, past where its street line meets the water's edge (%.0f)"), Foot + East), bEast);
	TestTrue(FString::Printf(TEXT("the south bank west of the bridge, past where its street line meets the shore (%.0f)"), Foot - West), bWest);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityEdgeRoadBlockadeTest, "DreamCity.Regions.Blockades.ARoadWithItsKerbPastTheEdgeOpensTheGroundBeyondWithItsRegion",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityEdgeRoadBlockadeTest::RunTest(const FString& Parameters)
{
	// An avenue north to south At in from the town's west edge, Old's between two cross roads, its block east of it and the
	// cross roads' between them: Old's blocks touch no edge; New's, the sliver west of the avenue and the rest, do.
	const auto FencedFromNone = [this](const TCHAR* At, int32& OutNoneOpens)
	{
		const FString Town = FString(TEXT(R"DCT(city EdgeRoad(Seed = 7)
{
    Boundary = rect(Size = (600m, 300m), Center = (0m, 0m));
    network {
        Edge   = line((AT, -160m), (AT, 160m), Class = Avenue);
        North  = line((-310m, 100m), (310m, 100m), Class = Avenue);
        South  = line((-310m, -100m), (310m, -100m), Class = Avenue);
        Middle = line((0m, -160m), (0m, 160m), Class = Avenue);
        class Avenue { Width = 12m; Sidewalk = 3m; Lanes = (1, 1); Crossing = 3m; }
    }
    district All { Where = block.area > 0m2; Fill = none; Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m); Use = Shop; }
    region Old { Where = block.x < 0m && block.x > -280m && block.y > -90m && block.y < 90m; Opens = 1; }
    region New { Where = block.area > 0m2; Opens = 2; }
}
)DCT")).Replace(TEXT("AT"), At, ESearchCase::CaseSensitive);
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts.Add(TEXT("Cities/EdgeRoad.dct"), Town);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/EdgeRoad.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				AddError(Diagnostic.ToString());
			}
		}
		// New's fenced from the ground of no region, and of them those along the avenue, New's north and south of the cross
		// roads, beyond its kerb: 9 m and half a blockade's depth west of it.
		TPair<int32, int32> Fences(0, 0);
		OutNoneOpens = -2;
		if (!City.HasErrors())
		{
			const double Kerb = FCString::Atod(At) * 100.0 - StreetLine - DreamCity::Regions::BlockadeDepth * 0.5;
			const FDreamCityLayout Layout = DreamCity::Project::BuildCity(City).Layout;
			OutNoneOpens = Layout.NoneOpens;
			for (const FDreamCityBlockade& Blockade : Layout.Blockades)
			{
				if (Blockade.Kind == EDreamCityBlockadeKind::Fence && Blockade.Inside.IsNone() && Blockade.Outside == TEXT("New"))
				{
					++Fences.Key;
					Fences.Value += FMath::IsNearlyEqual(Blockade.Location.X, Kerb, 10.0) && FMath::Abs(Blockade.Location.Y) > 10000.0 ? 1 : 0;
				}
			}
		}
		return Fences;
	};
	// 8 m in, its street line 9 m out: its kerb a metre past the edge, Old's road on the ground beyond it.
	int32 NoneOpens = -2;
	const TPair<int32, int32> Past = FencedFromNone(TEXT("-292m"), NoneOpens);
	TestEqual(TEXT("the avenue's kerb past the edge: the ground beyond kept opening with Old"), NoneOpens, 1);
	TestTrue(TEXT("the avenue's kerb past the edge: New fenced from the ground beyond it"), Past.Key > 0);
	TestTrue(TEXT("the avenue's kerb past the edge: New's stretches of it fenced beyond their kerb"), Past.Value >= 2);
	// 10 m in: its kerb a metre short of it, New's sliver between.
	TestEqual(TEXT("the avenue's kerb short of the edge: New opens the ground beyond it, nothing fenced from it"), FencedFromNone(TEXT("-290m"), NoneOpens).Key, 0);
	TestEqual(TEXT("and the ground beyond kept opening with New"), NoneOpens, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBentBlockadeTest, "DreamCity.Regions.Blockades.AFenceRoundTheOutsideOfABendLeavesNoGap",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBentBlockadeTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Bent.dct"), BentTown);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Bent.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	// The fence along the middle avenue, New's side: the ends of its pieces.
	TArray<FVector2D> Ends;
	for (const FDreamCityBlockade& Blockade : Built.Layout.Blockades)
	{
		if (Blockade.Kind == EDreamCityBlockadeKind::Fence && Blockade.Inside == TEXT("Old"))
		{
			const FVector2D Along(-Blockade.Across.Y, Blockade.Across.X);
			Ends.Add(FVector2D(Blockade.Location) - Along * (Blockade.Width * 0.5));
			Ends.Add(FVector2D(Blockade.Location) + Along * (Blockade.Width * 0.5));
		}
	}
	// Where the two lines of its street line meet round the bend: east of the avenue going north, and of it going on
	// north-west from the bend.
	const FVector2D South(1.0, 0.0);
	const FVector2D North = FVector2D(160.0, 40.0).GetSafeNormal();
	const FVector2D Bend = (South + North) * (StreetLine / (1.0 + FVector2D::DotProduct(South, North)));
	int32 AtBend = 0;
	int32 Loose = 0;
	for (int32 Index = 0; Index < Ends.Num(); ++Index)
	{
		AtBend += FVector2D::Distance(Ends[Index], Bend) < 5.0 ? 1 : 0;
		bool bMet = false;
		for (int32 Other = 0; Other < Ends.Num() && !bMet; ++Other)
		{
			bMet = Other != Index && (Other / 2 != Index / 2) && FVector2D::Distance(Ends[Index], Ends[Other]) < 5.0;
		}
		Loose += bMet ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("the fence along the middle avenue, in pieces (%d)"), Ends.Num() / 2), Ends.Num() >= 4);
	TestEqual(FString::Printf(TEXT("two of its pieces meet where its street lines do round the bend (%s)"), *Bend.ToString()), AtBend, 2);
	TestEqual(TEXT("each of its pieces meets the next: no ends loose but at the town's edge"), Loose, 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBlockadeDressingTest, "DreamCity.Regions.Blockades.EachIsDressedByTheProfileItsCityNamesForItsKind",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBlockadeDressingTest::RunTest(const FString& Parameters)
{
	// The town, its blockades dressed with the library's profiles.
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	for (const TCHAR* Library : { TEXT("grammars/Blockades.dcg"), TEXT("kits/Blockade.dck") })
	{
		FString Read;
		if (!TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid()
			&& FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library))))
		{
			return false;
		}
		Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
	}
	FString Town = FString(TEXT("import \"@dreamcity/grammars/Blockades.dcg\";\n")) + BlockadeTown;
	Town.ReplaceInline(TEXT("    Boundary = rect"),
		TEXT("    RoadBlockade = RoadBlockade;\n    WalkwayBlockade = RoadBlockade;\n    FenceBlockade = FenceBlockade;\n    GateBlockade = GateBlockade;\n    Boundary = rect"));
	Files.Texts.Add(TEXT("Cities/Blockaded.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Blockaded.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error || Diagnostic.Message.Contains(TEXT("Blockade")))
		{
			AddError(Diagnostic.ToString());
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	// Where each street piece went, and under what.
	TMap<FDreamCityId, TPair<FDreamCityId, FVector>> Placed;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (int32 Index = 0; Index < Group.Instances.Num() && Index < Group.Transforms.Num(); ++Index)
		{
			Placed.Add(Group.Instances[Index], { Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId(), Group.Transforms[Index].GetLocation() });
		}
	}
	TSet<EDreamCityBlockadeKind> Kinds;
	for (const FDreamCityBlockade& Blockade : Data->Blockades)
	{
		const FString What = FString::Printf(TEXT("the blockade at %s"), *Blockade.Location.ToString());
		if (!TestTrue(*(What + TEXT(" is dressed")), Blockade.Pieces.Num() > 0))
		{
			continue;
		}
		Kinds.Add(Blockade.Kind);
		const FVector2D Along = Blockade.Across;
		const FVector2D Side(-Along.Y, Along.X);
		bool bInGap = false;
		for (const FDreamCityId& Piece : Blockade.Pieces)
		{
			const TPair<FDreamCityId, FVector>* Where = Placed.Find(Piece);
			if (!TestNotNull(*(What + TEXT("'s piece is among the street pieces")), Where))
			{
				continue;
			}
			TestTrue(*(What + TEXT("'s piece is kept under it")), Where->Key == Blockade.Id);
			const FVector2D Off(Where->Value - Blockade.Location);
			TestTrue(FString::Printf(TEXT("%s's piece stands across it (%s off)"), *What, *Off.ToString()),
				FMath::Abs(FVector2D::DotProduct(Off, Along)) <= DreamCity::Regions::BlockadeDepth * 0.5 + 1.0
				&& FMath::Abs(FVector2D::DotProduct(Off, Side)) <= Blockade.Width * 0.5 + 1.0);
			bInGap |= FMath::Abs(FVector2D::DotProduct(Off, Side)) < 40.0;
		}
		if (Blockade.Kind == EDreamCityBlockadeKind::Road || Blockade.Kind == EDreamCityBlockadeKind::Walkway)
		{
			TestFalse(*(What + TEXT(" leaves a gap a person wide in its middle")), bInGap);
			TestTrue(FString::Printf(TEXT("%s has barriers all across (%d pieces)"), *What, Blockade.Pieces.Num()), Blockade.Pieces.Num() >= 3);
		}
	}
	TestTrue(TEXT("a road's, a fence's and a walkway's dressed"), Kinds.Contains(EDreamCityBlockadeKind::Road) && Kinds.Contains(EDreamCityBlockadeKind::Fence)
		&& Kinds.Contains(EDreamCityBlockadeKind::Walkway));

	// A station's: on a row of four fare gates a board over its middle cabinet; at the foot of a way out, barriers across it.
	const FDreamCityGrammarIR* Gate = City.Grammars.Find(TEXT("GateBlockade"));
	const FDreamCityKit* Kit = Gate ? City.Kits.Find(Gate->Kit) : nullptr;
	if (!TestNotNull(TEXT("the gate's profile"), Gate) || !TestNotNull(TEXT("the blockade kit"), Kit))
	{
		return false;
	}
	FDreamCityBlockade Row;
	Row.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("row")).Build();
	Row.Kind = EDreamCityBlockadeKind::Gate;
	Row.Location = FVector(1000.0, 2000.0, 50.0);
	Row.Across = FVector2D(0.0, 1.0);
	Row.Width = 390.0f;
	FDreamCityStreetPiece Piece;
	if (TestTrue(TEXT("a row's piece"), DreamCity::Regions::BlockadePiece(Row, 4, 1, Piece)))
	{
		const FDreamCityGrammarOutput Dressed = DreamCity::DressStreet(Piece, *Gate, *Kit);
		if (TestEqual(TEXT("one board on a row of gates"), Dressed.Instances.Num(), 1))
		{
			const FVector At = Dressed.Instances[0].Transform.GetLocation();
			TestEqual(TEXT("the board is the gates'"), Dressed.Instances[0].Slot, FName(TEXT("GateBoard")));
			TestTrue(FString::Printf(TEXT("the board stands over the middle cabinet (%s)"), *At.ToString()), FVector2D::Distance(FVector2D(At), FVector2D(Row.Location)) < 5.0 && FMath::IsNearlyEqual(At.Z, Row.Location.Z + 100.0, 5.0));
		}
	}
	FDreamCityBlockade Foot = Row;
	Foot.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("foot")).Build();
	Foot.Width = 240.0f;
	if (TestTrue(TEXT("a way out's piece"), DreamCity::Regions::BlockadePiece(Foot, 0, 1, Piece)))
	{
		const FDreamCityGrammarOutput Dressed = DreamCity::DressStreet(Piece, *Gate, *Kit);
		int32 Barriers = 0;
		int32 Boards = 0;
		for (const FDreamCityGrammarInstance& Instance : Dressed.Instances)
		{
			Barriers += Instance.Slot == TEXT("Barrier") ? 1 : 0;
			Boards += Instance.Slot == TEXT("Board") ? 1 : 0;
		}
		TestTrue(FString::Printf(TEXT("barriers either side of the gap across a way out (%d) and a board (%d)"), Barriers, Boards), Barriers >= 2 && Boards == 1);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStationBlockadeTest, "DreamCity.Regions.Blockades.AStationIsShutAtItsGatesOrWithNoneAtTheFootOfEachWayOut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStationBlockadeTest::RunTest(const FString& Parameters)
{
	const TArray<FDreamCityRegion> Regions = {
		Square(TEXT("Old"), 1, FVector2D(-10000.0, -10000.0), FVector2D(0.0, 10000.0)),
		Square(TEXT("New"), 2, FVector2D(0.0, -10000.0), FVector2D(10000.0, 10000.0)) };

	// Gated: a row of four facing south out of its hall and a row of two facing east, on one lot, in New.
	FDreamCityTransit Transit;
	FDreamCityStation& Gated = Transit.Stations.AddDefaulted_GetRef();
	Gated.Name = TEXT("Gated");
	Gated.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("Gated")).Build();
	const FDreamCityId Hall = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("hall")).Build();
	for (int32 Index = 0; Index < 4; ++Index)
	{
		FDreamCityStationGate& Gate = Gated.Gates.AddDefaulted_GetRef();
		Gate.Location = FVector(1000.0 + 100.0 * Index, 5000.0, 20.0);
		Gate.Facing = FVector(0.0, -1.0, 0.0);
		Gate.Width = 60.0f;
		Gate.Lot = Hall;
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FDreamCityStationGate& Gate = Gated.Gates.AddDefaulted_GetRef();
		Gate.Location = FVector(2000.0, 6000.0 + 100.0 * Index, 20.0);
		Gate.Facing = FVector(1.0, 0.0, 0.0);
		Gate.Width = 60.0f;
		Gate.Lot = Hall;
	}
	// Ungated: a stair landing west in Old and one landing east in New.
	FDreamCityStation& Ungated = Transit.Stations.AddDefaulted_GetRef();
	Ungated.Name = TEXT("Ungated");
	Ungated.Id = FDreamCityIdBuilder(EDreamCityIdKind::Blockade).Text(TEXT("Ungated")).Build();
	for (const double Side : { -1.0, 1.0 })
	{
		FDreamCityStationExit& Exit = Ungated.Exits.AddDefaulted_GetRef();
		Exit.Kind = EDreamCityStationExitKind::Stair;
		Exit.Ground = FVector(3000.0 * Side, -5000.0, 0.0);
		Exit.Top = FVector(2000.0 * Side, -5000.0, 1200.0);
		Exit.Facing = FVector(Side, 0.0, 0.0);
		Exit.Width = 240.0f;
	}

	TArray<FDreamCityBlockade> None;
	DreamCity::Regions::StationBlockades(Transit, {}, [](const FDreamCityStationGate& Gate) { return TArray<FDreamCityId>{ PieceAt(Gate.Location) }; }, None);
	TestTrue(TEXT("a city with no regions has no station shut"), None.IsEmpty());

	TArray<FDreamCityBlockade> Blockades;
	DreamCity::Regions::StationBlockades(Transit, Regions, [](const FDreamCityStationGate& Gate) { return TArray<FDreamCityId>{ PieceAt(Gate.Location) }; }, Blockades);
	if (!TestEqual(TEXT("two rows of gates and two ways out"), Blockades.Num(), 4))
	{
		return false;
	}
	TSet<FDreamCityId> Ids;
	for (const FDreamCityBlockade& Blockade : Blockades)
	{
		Ids.Add(Blockade.Id);
		TestEqual(TEXT("a station's blockade is a gate"), Blockade.Kind, EDreamCityBlockadeKind::Gate);
		TestTrue(TEXT("a station's blockade has nothing beyond it"), Blockade.Outside.IsNone());
	}
	TestEqual(TEXT("each its own"), Ids.Num(), 4);

	// The south row: across the four, into the hall, in New, a flap of each gate's.
	const FDreamCityBlockade& South = Blockades[0];
	TestTrue(TEXT("the south row is the gated station's"), South.Way == Gated.Id);
	TestTrue(FString::Printf(TEXT("the south row's middle (%s)"), *South.Location.ToString()), South.Location.Equals(FVector(1150.0, 5000.0, 20.0), 1.0));
	TestEqual(TEXT("the south row is as wide as its four gates"), South.Width, 360.0f, 1.0f);
	TestTrue(FString::Printf(TEXT("the south row faces into the hall (%s)"), *South.Across.ToString()), South.Across.Equals(FVector2D(0.0, 1.0), 0.01));
	TestEqual(TEXT("the south row is in New"), South.Inside, FName(TEXT("New")));
	TestEqual(TEXT("the south row's pieces: a flap each"), South.Pieces.Num(), 4);
	TestTrue(TEXT("the south row's first flap"), South.Pieces.Contains(PieceAt(FVector(1000.0, 5000.0, 0.0))));
	const FDreamCityBlockade& East = Blockades[1];
	TestTrue(TEXT("the east row is the gated station's"), East.Way == Gated.Id);
	TestTrue(FString::Printf(TEXT("the east row faces into the hall (%s)"), *East.Across.ToString()), East.Across.Equals(FVector2D(-1.0, 0.0), 0.01));
	TestEqual(TEXT("the east row's pieces"), East.Pieces.Num(), 2);
	TestEqual(TEXT("the east row is as wide as its two gates"), East.Width, 160.0f, 1.0f);

	// The ways out: at each foot, across it, back up it; in the region it lands in; no pieces.
	for (int32 Index = 0; Index < 2; ++Index)
	{
		const FDreamCityBlockade& Foot = Blockades[2 + Index];
		const FDreamCityStationExit& Exit = Ungated.Exits[Index];
		TestTrue(TEXT("a way out's blockade is its station's"), Foot.Way == Ungated.Id);
		TestTrue(FString::Printf(TEXT("a way out's blockade stands at its foot (%s)"), *Foot.Location.ToString()), Foot.Location.Equals(Exit.Ground, 1.0));
		TestTrue(TEXT("a way out's blockade faces back up it"), Foot.Across.Equals(-FVector2D(Exit.Facing), 0.01));
		TestEqual(TEXT("a way out's blockade is as wide as it"), Foot.Width, 240.0f, 1.0f);
		TestEqual(TEXT("a way out's blockade is in the region it lands in"), Foot.Inside, FName(Index == 0 ? TEXT("Old") : TEXT("New")));
		TestTrue(TEXT("a way out's blockade has no pieces of its own yet"), Foot.Pieces.IsEmpty());
	}
	return true;
}
}

#endif
