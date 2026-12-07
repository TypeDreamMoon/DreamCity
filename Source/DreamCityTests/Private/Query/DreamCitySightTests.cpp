// Copyright DreamMoon. All Rights Reserved.

// What can be seen from where across a baked city (Far.md, Sightlines): a sight field stopped by its masses' boxes, turned as
// they are, a pitched roof as high as halfway up it, and by its far ground, but not by the lot looked from; and a survey of
// the small test town's landmark from round its foot, down its streets and from a window -- more of it seen the taller it is,
// what is in the way said, two landmarks side by side taken one for the other.

#include "DreamCityAnchors.h"
#include "DreamCityData.h"
#include "DreamCityFar.h"
#include "DreamCityLaneGraph.h"
#include "DreamCityProject.h"
#include "DreamCitySight.h"
#include "DreamCitySightSurvey.h"
#include "DreamCityAgents.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySightTests
{
	FDreamCityFarMass Mass(const uint64 Lot, const FVector2D& Middle, const FVector2D& Half, const double Height, const double Yaw = 0.0)
	{
		FDreamCityFarMass Out;
		Out.Lot = FDreamCityId(EDreamCityIdKind::Lot, Lot);
		Out.Base = FVector3f(static_cast<float>(Middle.X), static_cast<float>(Middle.Y), 0.0f);
		Out.Half = FVector2f(Half);
		Out.Height = static_cast<float>(Height);
		Out.Yaw = static_cast<float>(Yaw);
		return Out;
	}

	UDreamCityData* Baked(FAutomationTestBase& Test)
	{
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(DreamCityTests::SmallFiles()));
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	/** An anchor named Id at Where, of Lot. */
	void AddAnchor(UDreamCityData& Data, const FName Id, const FVector& Where, const uint64 Lot)
	{
		FDreamCityAnchor& Anchor = Data.Anchors.AddDefaulted_GetRef();
		Anchor.Id = Id;
		Anchor.Lot = FDreamCityId(EDreamCityIdKind::Lot, Lot);
		Anchor.World = FTransform(Where);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySightFieldStopsAtBoxesAsTurnedAndRoofedAndAtTheGroundButNotAtTheLotLookedFromTest,
	"DreamCity.Query.Sight.AFieldStopsAtBoxesAsTurnedAndRoofedAndAtTheGroundButNotAtTheLotLookedFrom",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCitySightFieldStopsAtBoxesAsTurnedAndRoofedAndAtTheGroundButNotAtTheLotLookedFromTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySightTests;
	TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	// A flat block 20 m square, 30 m to its eaves with a 10 m gable over them; a slab 40 m long and 2 m thick, turned 45 degrees,
	// 200 m off; and a block far down the line, 400 m off.
	FDreamCityFarMass Roofed = Mass(1, FVector2D::ZeroVector, FVector2D(1000.0, 1000.0), 3000.0);
	Roofed.Roof = EDreamCityFarRoof::Gable;
	Roofed.RoofHeight = 1000.0f;
	Data->FarMasses.Add(Roofed);
	Data->FarMasses.Add(Mass(2, FVector2D(20000.0, 0.0), FVector2D(2000.0, 100.0), 3000.0, 45.0));
	Data->FarMasses.Add(Mass(3, FVector2D(40000.0, 0.0), FVector2D(500.0, 500.0), 2000.0));
	{
		const FDreamCitySightField Field(*Data);
		TestEqual(TEXT("every mass of some height is a box"), Field.NumMasses(), 3);
		int32 Blocker = INDEX_NONE;
		TestFalse(TEXT("a line through the block at eye height is stopped"), Field.IsClear(FVector(-5000.0, 0.0, 170.0), FVector(5000.0, 0.0, 170.0), FDreamCityId(), &Blocker));
		TestEqual(TEXT("by the block"), Blocker, 0);
		TestEqual(TEXT("whose top is halfway up its roof"), Field.TopOf(0), 3500.0);
		TestFalse(TEXT("a line under halfway up the roof is stopped"), Field.IsClear(FVector(-5000.0, 0.0, 3400.0), FVector(5000.0, 0.0, 3400.0)));
		TestTrue(TEXT("one over it is not"), Field.IsClear(FVector(-5000.0, 0.0, 3600.0), FVector(5000.0, 0.0, 3600.0)));
		TestTrue(TEXT("nor one through the block looked from"), Field.IsClear(FVector(-5000.0, 0.0, 170.0), FVector(5000.0, 0.0, 170.0), FDreamCityId(EDreamCityIdKind::Lot, 1)));
		// Beside the slab, along it, inside the square it stands in but clear of it.
		const FVector2D Along = FVector2D(1.0, 1.0).GetSafeNormal();
		const FVector2D Aside = FVector2D(-1.0, 1.0).GetSafeNormal() * 600.0;
		const FVector2D Slab(20000.0, 0.0);
		TestTrue(TEXT("a line beside a turned slab, along it, passes"), Field.IsClear(FVector(Slab + Aside - Along * 3000.0, 170.0), FVector(Slab + Aside + Along * 3000.0, 170.0)));
		TestFalse(TEXT("one across it is stopped"), Field.IsClear(FVector(Slab - Aside * 5.0, 170.0), FVector(Slab + Aside * 5.0, 170.0), FDreamCityId(), &Blocker));
		TestEqual(TEXT("by the slab"), Blocker, 1);
		TestFalse(TEXT("a long line is stopped by a block far down it"), Field.IsClear(FVector(30000.0, 0.0, 170.0), FVector(60000.0, 0.0, 170.0), FDreamCityId(), &Blocker));
		TestEqual(TEXT("by that block"), Blocker, 2);
		TestTrue(TEXT("and one beside it is not"), Field.IsClear(FVector(30000.0, 5000.0, 170.0), FVector(60000.0, 5000.0, 170.0)));
		TestEqual(TEXT("a city with no far ground has none in the way"), Field.GroundAt(FVector2D(100.0, 100.0)), 0.0);
	}

	// A ridge of ground 10 m high across x = 80..88 m.
	FDreamCityFarGround& Ground = Data->FarGround;
	Ground.Origin = FVector2D(6000.0, -4000.0);
	Ground.Step = 800.0;
	Ground.Width = 10;
	Ground.Height = 10;
	Ground.Kinds.Init(static_cast<uint8>(EDreamCityFarGroundKind::Earth), 100);
	Ground.Heights.Init(0.0f, 121);
	for (int32 Row = 0; Row <= 10; ++Row)
	{
		Ground.Heights[Row * 11 + 3] = 1000.0f;
	}
	const FDreamCitySightField Field(*Data);
	TestEqual(TEXT("the ground is as high as its corners on them"), Field.GroundAt(FVector2D(8400.0, 0.0)), 1000.0);
	TestEqual(TEXT("and between them, between their heights"), Field.GroundAt(FVector2D(8000.0, 0.0)), 500.0);
	TestFalse(TEXT("a line at eye height over the ridge is stopped by it"), Field.IsClear(FVector(6500.0, 0.0, 170.0), FVector(12000.0, 0.0, 170.0)));
	TestTrue(TEXT("one well over it is not"), Field.IsClear(FVector(6500.0, 0.0, 1200.0), FVector(12000.0, 0.0, 1200.0)));
	TestTrue(TEXT("nor one ending on it"), Field.IsClear(FVector(6500.0, 0.0, 1000.0), FVector(8400.0, 0.0, 1000.0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySightSurveySeesMoreOfATallerLandmarkSaysWhatIsInTheWayAndWhenTwoMightBeConfusedTest,
	"DreamCity.Query.Sight.ASurveySeesMoreOfATallerLandmarkSaysWhatIsInTheWayAndWhenTwoMightBeConfused",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCitySightSurveySeesMoreOfATallerLandmarkSaysWhatIsInTheWayAndWhenTwoMightBeConfusedTest::RunTest(const FString& Parameters)
{
	using namespace DreamCitySightTests;
	TStrongObjectPtr<UDreamCityData> Data(Baked(*this));
	if (!Data || !TestTrue(TEXT("the town has blocks"), Data->Blocks.Num() > 0))
	{
		return false;
	}
	const FDreamCityAgentGraphs Graphs = DreamCity::Agents::GraphsOf(*Data);
	if (!TestTrue(TEXT("the town has a walk graph"), Graphs.Walks.IsValid()))
	{
		return false;
	}
	const FDreamCityWalkGraph& Walks = *Graphs.Walks;
	const FVector2D Foot = Data->Blocks[0].Centroid;
	const TArray<FDreamCityFarMass> Masses = Data->FarMasses;
	const auto Survey = [&](const double Tall, const bool bOther, const bool bWindow, const bool bWall)
	{
		Data->FarMasses = Masses;
		Data->Anchors.Reset();
		Data->FarMasses.Add(Mass(9001, Foot, FVector2D(400.0, 400.0), Tall));
		AddAnchor(*Data, TEXT("CLOCK_TOWER_TOP"), FVector(Foot, Tall), 9001);
		if (bOther)
		{
			const FVector2D Beside = Foot + FVector2D(900.0, 0.0);
			Data->FarMasses.Add(Mass(9002, Beside, FVector2D(300.0, 300.0), Tall));
			AddAnchor(*Data, TEXT("BROADCAST"), FVector(Beside, Tall), 9002);
		}
		if (bWindow)
		{
			// A window 15 m up in a block of its own beside the landmark, the block all round it.
			const FVector2D Home = Foot + FVector2D(0.0, 3000.0);
			Data->FarMasses.Add(Mass(9003, Home, FVector2D(800.0, 800.0), 2400.0));
			AddAnchor(*Data, TEXT("RIN_WINDOW"), FVector(Home, 1530.0), 9003);
		}
		if (bWall)
		{
			Data->FarMasses.Add(Mass(9004, Foot, FVector2D(3.0e5, 3.0e5), 1.0e6));
		}
		FDreamCitySightSurveyOptions Options;
		Options.Spacing = 2000.0;
		return DreamCity::Sight::Survey(*Data, Walks, Options);
	};
	using EKind = FDreamCitySightPlace::EKind;

	const FDreamCitySightReport Low = Survey(2000.0, false, false, false);
	const FDreamCitySightReport High = Survey(30000.0, false, true, false);
	TestEqual(TEXT("it looks from round the landmark's foot"), High.Count(EKind::Plaza), 36);
	TestTrue(TEXT("and down the streets"), High.Count(EKind::Street) > 50);
	TestEqual(TEXT("as many places, the landmark short or tall"), Low.Count(EKind::Street), High.Count(EKind::Street));
	TestTrue(FString::Printf(TEXT("more streets see a tall landmark than a short one (%d, %d)"), High.Seeing(EKind::Street), Low.Seeing(EKind::Street)),
		High.Seeing(EKind::Street) > Low.Seeing(EKind::Street));
	TestTrue(TEXT("its top is where its anchor is"), FVector::Dist(High.Top, FVector(Foot, 30000.0)) < 1.0);
	TestEqual(TEXT("the window is looked from"), High.Count(EKind::Window), 1);
	TestEqual(TEXT("and, the block it is in left out, sees the crown"), High.Seeing(EKind::Window), 1);
	int32 Wrong = 0;
	for (const FDreamCitySightPlace& Place : High.Places)
	{
		const bool bStreet = Place.Kind == EKind::Street || Place.Kind == EKind::MainStreet;
		Wrong += Place.bCrown && Place.Body <= 0.0f ? 1 : 0;
		Wrong += bStreet && Place.bCrown && Place.ToSeen != 0.0 ? 1 : 0;
		Wrong += bStreet && !Place.bCrown && Place.ToSeen == 0.0 ? 1 : 0;
		Wrong += Place.bCrown && Place.Blocker.IsValid() ? 1 : 0;
	}
	TestEqual(TEXT("a place seeing the crown sees some of the landmark, is no walk from where it is seen, and has nothing in its way"), Wrong, 0);
	TestTrue(TEXT("its findings are told as lines"), High.Lines().Num() >= 5 && High.Lines()[0].Contains(TEXT("PASS")));
	TestTrue(TEXT("and drawn"), DreamCity::Sight::Svg(High, *Data).StartsWith(TEXT("<svg")));

	const FDreamCitySightReport Walled = Survey(30000.0, false, false, true);
	int32 Hidden = 0;
	int32 ByWall = 0;
	for (const FDreamCitySightPlace& Place : Walled.Places)
	{
		Hidden += Place.bCrown ? 0 : 1;
		ByWall += Place.Blocker.IsValid() ? 1 : 0;
	}
	TestEqual(TEXT("in a box over all the town nothing is seen"), Hidden, Walled.Places.Num());
	TestEqual(TEXT("and a box, not the ground, is what is in the way"), ByWall, Walled.Places.Num());
	TestEqual(TEXT("none walks to where it is seen"), Walled.FurtherThan(1.0e9), Walled.Count(EKind::Street) + Walled.Count(EKind::MainStreet));

	const FDreamCitySightReport Pair = Survey(30000.0, true, false, false);
	int32 Both = 0;
	int32 Missed = 0;
	for (const FDreamCitySightPlace& Place : Pair.Places)
	{
		if (Place.bCrown && Place.bOtherCrown && FVector::Dist2D(Place.Location, Pair.Top) > 5000.0)
		{
			++Both;
			Missed += Place.bConfusable ? 0 : 1;
		}
	}
	TestTrue(TEXT("two landmarks 9 m apart are seen together from afar"), Both > 0);
	TestEqual(TEXT("and wherever they are, one may be taken for the other"), Missed, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySightARiderFindsItWithinSoFarOnAndTheLongestStretchNotSeeingItIsToldTest,
	"DreamCity.Query.Sight.ARiderFindsItWithinSoFarOnAndTheLongestStretchNotSeeingItIsTold",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCitySightARiderFindsItWithinSoFarOnAndTheLongestStretchNotSeeingItIsToldTest::RunTest(const FString& Parameters)
{
	// Ten places 100 apart: seen at the third and the seventh.
	const TArray<bool> Seen = { false, false, true, false, false, false, true, false, false, false };
	const TArray<double> Line = DreamCity::Sight::AheadAlong(Seen, 100.0, false);
	TestEqual(TEXT("a line: before the first, how far on it is"), Line[0], 200.0);
	TestEqual(TEXT("where it is seen, none"), Line[2], 0.0);
	TestEqual(TEXT("between, how far on the next is"), Line[3], 300.0);
	TestEqual(TEXT("after the last, none before the line ends"), Line[9], -1.0);
	const TArray<double> Loop = DreamCity::Sight::AheadAlong(Seen, 100.0, true);
	TestEqual(TEXT("a loop: after the last, round to the first"), Loop[9], 300.0);
	TestEqual(TEXT("and the same before it"), Loop[0], 200.0);
	TestEqual(TEXT("the longest stretch not seeing it on a line, its end"), DreamCity::Sight::LongestUnseen(Seen, 100.0, false), 300.0);
	TestEqual(TEXT("on a loop, its end and start together"), DreamCity::Sight::LongestUnseen(Seen, 100.0, true), 500.0);
	const TArray<bool> None = { false, false, false };
	TestEqual(TEXT("none seeing it, all of it"), DreamCity::Sight::LongestUnseen(None, 100.0, true), 300.0);
	TestEqual(TEXT("and none found"), DreamCity::Sight::AheadAlong(None, 100.0, true)[1], -1.0);

	// The lines judge how soon it is found: trains at 25 m/s, one stretch of 50 s not seeing it, nine in ten finding it within 30 s.
	using EKind = FDreamCitySightPlace::EKind;
	FDreamCitySightReport Report;
	Report.TrainSpeed = 2500.0;
	Report.LongestDark = 50.0 * 2500.0;
	for (int32 Index = 0; Index < 20; ++Index)
	{
		FDreamCitySightPlace& Train = Report.Places.AddDefaulted_GetRef();
		Train.Kind = EKind::Train;
		Train.bCrown = Index < 2;
		Train.Ahead = Index < 18 ? Index * 2500.0 : 40.0 * 2500.0;
	}
	for (int32 Index = 0; Index < 100; ++Index)
	{
		// Streets seeing it at one place in ten; four over 200 m on foot from one, the main streets' others under 100 m, the rest under 200 m.
		FDreamCitySightPlace& Street = Report.Places.AddDefaulted_GetRef();
		Street.Kind = Index < 20 ? EKind::MainStreet : EKind::Street;
		Street.bCrown = Index % 10 == 0;
		Street.ToSeen = Street.bCrown ? 0.0 : Index < 5 ? 30000.0 : Index < 20 ? 9000.0 : 15000.0;
	}
	TestEqual(TEXT("nine in ten trains find it within 30 s"), Report.TrainsSeeingWithin(30.0 * 2500.0), 0.9);
	TestEqual(TEXT("the main streets near it"), Report.WithinWalk(EKind::MainStreet, 10000.0), 16.0 / 20.0);
	TestEqual(TEXT("the streets within 200 m"), Report.StreetsWithin(20000.0), 0.96);
	const TArray<FString> Lines = Report.Lines();
	const auto Says = [&Lines](const TCHAR* Start, const TCHAR* Verdict)
	{
		return Lines.ContainsByPredicate([Start, Verdict](const FString& Line) { return Line.StartsWith(Start) && Line.EndsWith(Verdict); });
	};
	TestTrue(TEXT("the trains pass"), Says(TEXT("train window:"), TEXT("PASS")));
	TestTrue(TEXT("the main streets, 80% near it, fail"), Says(TEXT("main street:"), TEXT("FAIL")));
	TestTrue(TEXT("the streets pass"), Says(TEXT("streets:"), TEXT("PASS")));
	Report.LongestDark = 61.0 * 2500.0;
	TestTrue(TEXT("a stretch over a minute fails the trains"), Report.Lines().ContainsByPredicate([](const FString& Line) { return Line.StartsWith(TEXT("train window:")) && Line.EndsWith(TEXT("FAIL")); }));
	return true;
}

#endif
