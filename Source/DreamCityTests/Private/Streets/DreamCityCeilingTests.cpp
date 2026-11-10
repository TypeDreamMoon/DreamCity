// Copyright DreamMoon. All Rights Reserved.

// What is over the streets: a building joined over its street, a raised road's deck. What a profile stands on a street under
// one keeps clear of it -- a pole that would reach it goes, and the lamp on its arm and the points marked on it with it -- while
// what stands elsewhere, and on the raised road's own deck, stays; and no wire is hung through one.

#include "DreamCityCeilings.h"
#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStreetProfiles.h"
#include "DreamCityViaducts.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityCeilingTests
{
	/** A pole every 8 m or so on each sidewalk, 8 m tall: a lamp on an arm 4.4 m up, its light marked at 7 m, its wire at 7.5 m. */
	const TCHAR* const Profiles = TEXT(R"DCG(profile Poles(Kit = "@dreamcity/kits/Tall")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Pole]*[Gap]"
    Gap(Size = 8m, Scalable) -> nil
    Pole(Size = 60cm) -> Post Arm Glow Wire
    Post -> mesh(Kit.Post, Fit = Center, Place = 0.5)
    Arm -> translate(0, 0, 4.4m) mesh(Kit.Arm, Fit = None, Place = 0.5)
    Glow -> point("light", Offset = (0, 0, 7m))
    Wire -> point(("wire", "power"), Offset = (0, 0, 7.5m))
}
)DCG");

	const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Tall"
{
    Post { Mesh = "/Game/Street/SM_TallPost"; Size = (30cm, 30cm, 800cm); }
    Arm  { Mesh = "/Game/Street/SM_Arm"; Size = (100cm, 30cm, 30cm); }
}
)DCK");

	/** Three streets, the buildings along them joined over them two floors up, and a road raised 9 m crossing all three. */
	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Poles.dcg";

city Ceilings(Seed = 9)
{
    Boundary = rect(Size = (300m, 200m), Center = (0m, 0m));
    network {
        Avenue = line((-160m, 0m), (160m, 0m), Class = Street);
        South  = line((-160m, -60m), (160m, -60m), Class = Street);
        North  = line((-160m, 60m), (160m, 60m), Class = Street);
        Skyway = line((-20m, -110m, 9m), (-20m, 110m, 9m), Class = Elevated, Level = 1);
        class Street   { Width = 10m; Sidewalk = 3m; Profile = Poles; }
        class Elevated { Width = 8m; Sidewalk = 2m; Profile = Poles; }
    }
    district All {
        Fill = none; Lots = subdivide(Frontage = 14m .. 20m, MaxDepth = 25m, MinArea = 60m2); Height = 30m; Grammar = Box;
        Spans = spans(Chance = 100%, Floors = 2..2, Width = 10m, Spacing = 30m);
    }
}
)DCT");

	/** The skyway's deck: half its width, its sidewalks too, and its surface, cm. */
	constexpr double SkywayX = -2000.0;
	constexpr double SkywayHalf = 600.0;
	constexpr double SkywayZ = 900.0;

	/** How many posts and lamps there are; of the posts on the ground, how many stand under a building over the street and
	 *  reach it, or under the skyway; how many on it; and how many points of each kind, and up under either. */
	struct FCount
	{
		int32 Posts = 0;
		int32 Arms = 0;
		int32 UnderSpans = 0;
		int32 UnderSkyway = 0;
		int32 OnSkyway = 0;
		int32 Lights = 0;
		int32 Wires = 0;
		int32 PointsUnder = 0;
	};

	bool InRing(const TArray<FVector2D>& Ring, const FVector2D& Point)
	{
		bool bIn = false;
		for (int32 Index = 0, Last = Ring.Num() - 1; Index < Ring.Num(); Last = Index++)
		{
			const FVector2D& A = Ring[Index];
			const FVector2D& B = Ring[Last];
			if ((A.Y > Point.Y) != (B.Y > Point.Y) && Point.X < (B.X - A.X) * (Point.Y - A.Y) / (B.Y - A.Y) + A.X)
			{
				bIn = !bIn;
			}
		}
		return bIn;
	}

	/** The pieces of buildings over the streets that a point is in or just under. */
	bool UnderSpan(const TArray<FDreamCityLot>& Lots, const FVector& At)
	{
		return Lots.ContainsByPredicate([&At](const FDreamCityLot& Lot)
		{
			return Lot.Values.Contains(DreamCity::LotValues::Over) && At.Z > Lot.BaseZ - DreamCity::CeilingRoom
				&& At.Z < Lot.BaseZ + Lot.Values.FindRef(DreamCity::LotValues::Height) && InRing(Lot.Polygon, FVector2D(At));
		});
	}

	FCount Count(const TArray<FDreamCityDressedStreet>& Streets, const TArray<FDreamCityLot>& Lots)
	{
		FCount Out;
		for (const FDreamCityDressedStreet& Street : Streets)
		{
			for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
			{
				if (Instance.Slot == TEXT("Arm"))
				{
					++Out.Arms;
				}
				if (Instance.Slot != TEXT("Post"))
				{
					continue;
				}
				++Out.Posts;
				// Its middle, its top, and the square it stands on: under a ceiling is any of that square under it, as what
				// keeps clear of one has it, not its middle only -- a pole astride a span's edge reaches it too.
				const FVector Middle = Instance.Transform.TransformPosition(FVector(15.0, 15.0, 0.0));
				const FVector Top = Instance.Transform.TransformPosition(FVector(15.0, 15.0, 800.0));
				if (Middle.Z > SkywayZ - 100.0)
				{
					++Out.OnSkyway;
					continue;
				}
				const TArray<FVector2D> Foot = { FVector2D(Instance.Transform.TransformPosition(FVector(0.0, 0.0, 0.0))), FVector2D(Instance.Transform.TransformPosition(FVector(30.0, 0.0, 0.0))),
					FVector2D(Instance.Transform.TransformPosition(FVector(30.0, 30.0, 0.0))), FVector2D(Instance.Transform.TransformPosition(FVector(0.0, 30.0, 0.0))) };
				Out.UnderSpans += Lots.ContainsByPredicate([&](const FDreamCityLot& Lot)
				{
					return Lot.Values.Contains(DreamCity::LotValues::Over) && Middle.Z < Lot.BaseZ && Top.Z > Lot.BaseZ - DreamCity::CeilingRoom
						&& (Foot.ContainsByPredicate([&Lot](const FVector2D& Corner) { return InRing(Lot.Polygon, Corner); })
							|| Lot.Polygon.ContainsByPredicate([&Foot](const FVector2D& Corner) { return InRing(Foot, Corner); }));
				}) ? 1 : 0;
				double Least = TNumericLimits<double>::Max();
				for (const FVector2D& Corner : Foot)
				{
					Least = FMath::Min(Least, FMath::Abs(Corner.X - SkywayX));
				}
				Out.UnderSkyway += Least < SkywayHalf ? 1 : 0;
			}
			for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
			{
				const FVector At = Point.Transform.GetLocation();
				Out.Lights += Point.Tags.Contains(TEXT("light")) ? 1 : 0;
				Out.Wires += Point.Tags.Contains(TEXT("wire")) ? 1 : 0;
				Out.PointsUnder += UnderSpan(Lots, At) || (At.Z < SkywayZ - DreamCity::DeckThickness && FMath::Abs(At.X - SkywayX) < SkywayHalf - 30.0) ? 1 : 0;
			}
		}
		return Out;
	}
}

using namespace DreamCityCeilingTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCeilingReachTest, "DreamCity.Streets.Ceilings.WhatStandsUnderACeilingAndReachesIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCeilingReachTest::RunTest(const FString& Parameters)
{
	// A level one, 10 m square, its underside 5 m up, 1 m deep; and a way's deck rising from 10 m to 20 m over 10 m.
	TArray<FDreamCityCeiling> Made;
	Made.Add(FDreamCityCeiling::Level({ FVector2D(0, 0), FVector2D(1000, 0), FVector2D(1000, 1000), FVector2D(0, 1000) }, 500.0, 100.0));
	Made.Add(FDreamCityCeiling::Stretch(FVector(5000, 500, 1000), FVector(5000, -500, 1000), FVector(6000, -500, 2000), FVector(6000, 500, 2000), -120.0, 120.0));
	const FDreamCityCeilings Ceilings(MoveTemp(Made));

	const FVector2D Under[] = { FVector2D(500, 500) };
	TestTrue(TEXT("reaching within CeilingRoom under it"), Ceilings.Reaches(Under, 0.0, 455.0));
	TestFalse(TEXT("short of that"), Ceilings.Reaches(Under, 0.0, 440.0));
	TestFalse(TEXT("standing on it"), Ceilings.Reaches(Under, 600.0, 900.0));
	const FVector2D Beside[] = { FVector2D(1500, 500) };
	TestFalse(TEXT("beside it"), Ceilings.Reaches(Beside, 0.0, 900.0));
	// A box across its edge, its corners outside; and one round a corner of it.
	const FVector2D Across[] = { FVector2D(980, 400), FVector2D(1100, 400), FVector2D(1100, 420), FVector2D(980, 420) };
	TestTrue(TEXT("a box across its edge"), Ceilings.Reaches(Across, 0.0, 900.0));
	const FVector2D Round[] = { FVector2D(-50, 950), FVector2D(50, 950), FVector2D(50, 1050), FVector2D(-50, 1050) };
	TestTrue(TEXT("a box round its corner"), Ceilings.Reaches(Round, 0.0, 900.0));

	// Under the sloping deck, its underside at 13.8 m half way along.
	const FVector2D Middle[] = { FVector2D(5500, 0) };
	TestTrue(TEXT("under the slope, reaching it"), Ceilings.Reaches(Middle, 0.0, 1335.0));
	TestFalse(TEXT("under the slope, short of it"), Ceilings.Reaches(Middle, 0.0, 1320.0));
	const FVector2D Low[] = { FVector2D(5100, 0) };
	TestTrue(TEXT("lower down the slope"), Ceilings.Reaches(Low, 0.0, 1000.0));
	TestTrue(TEXT("in its slab"), Ceilings.Holds(FVector(5500, 0, 1400)));
	TestFalse(TEXT("over it"), Ceilings.Holds(FVector(5500, 0, 1600)));
	TestFalse(TEXT("well under it"), Ceilings.Holds(FVector(5500, 0, 1320)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityCeilingStreetsTest, "DreamCity.Streets.Ceilings.APoleUnderABuildingOverTheStreetGoesWithItsLamp",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityCeilingStreetsTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Cities/Ceilings.dct"), Town);
	Files.Texts.Add(TEXT("Lib/grammars/Poles.dcg"), Profiles);
	Files.Texts.Add(TEXT("Lib/kits/Tall.dck"), Kit);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Ceilings.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddError(Diagnostic.ToString());
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TArray<FDreamCityLot>& Lots = Built.Layout.Lots;
	TestTrue(TEXT("buildings joined over the streets"), Lots.ContainsByPredicate([](const FDreamCityLot& Lot) { return Lot.Values.Contains(DreamCity::LotValues::Over); }));

	// Dressed as they are, with nothing kept clear: poles stand under the buildings over the streets and under the skyway.
	const auto ProfileOf = [&City](const FName Profile) { return City.Grammars.Find(Profile); };
	const auto KitOf = [&City](const FString& Name) { return City.Kits.Find(Name); };
	TArray<FDreamCityDressedStreet> Raw = DreamCity::DressStreets(Built.Layout, City.Definition.Classes, ProfileOf, KitOf);
	Raw.Append(DreamCity::DressCorners(Built.Layout, City.Definition.Classes, ProfileOf, KitOf));
	const FCount Before = Count(Raw, Lots);
	TestTrue(FString::Printf(TEXT("as dressed, poles under the buildings over the streets (%d)"), Before.UnderSpans), Before.UnderSpans > 0);
	TestTrue(FString::Printf(TEXT("as dressed, poles under the skyway (%d)"), Before.UnderSkyway), Before.UnderSkyway > 0);
	TestTrue(FString::Printf(TEXT("as dressed, their points up there (%d)"), Before.PointsUnder), Before.PointsUnder > 0);

	// As built: none of them, nor their points; each pole that is left still with its lamp, its light and its wire.
	const FCount After = Count(Built.Streets, Lots);
	TestEqual(TEXT("no pole under a building over the street"), After.UnderSpans, 0);
	TestEqual(TEXT("no pole under the skyway"), After.UnderSkyway, 0);
	TestEqual(TEXT("no point up there"), After.PointsUnder, 0);
	TestTrue(FString::Printf(TEXT("the rest stand (%d of %d, %d under the buildings, %d under the skyway)"), After.Posts, Before.Posts, Before.UnderSpans, Before.UnderSkyway),
		After.Posts > 0 && After.Posts + Before.UnderSpans + Before.UnderSkyway >= Before.Posts);
	TestEqual(TEXT("as many poles on the skyway"), After.OnSkyway, Before.OnSkyway);
	TestTrue(FString::Printf(TEXT("poles on the skyway (%d)"), After.OnSkyway), After.OnSkyway > 0);
	TestEqual(TEXT("each pole with its lamp"), After.Arms, After.Posts);
	TestEqual(TEXT("each with its light"), After.Lights, After.Posts);
	TestEqual(TEXT("each with its wire"), After.Wires, After.Posts);
	TestTrue(TEXT("the paths let go"), !Built.Streets.ContainsByPredicate([](const FDreamCityDressedStreet& Street)
	{
		return Street.Output.Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Instance) { return !Instance.Path.IsEmpty(); });
	}));

	// No wire hung through them.
	const TArray<FDreamCityWire> Wires = DreamCity::HangWires(Built.Layout, Built.Streets);
	TestTrue(FString::Printf(TEXT("wires hung (%d)"), Wires.Num()), Wires.Num() > 0);
	int32 Through = 0;
	for (const FDreamCityWire& Wire : Wires)
	{
		bool bThrough = false;
		for (int32 Step = 0; Step <= 50 && !bThrough; ++Step)
		{
			const FVector At = Wire.At(Step / 50.0);
			bThrough = UnderSpan(Lots, At) || (FMath::Abs(At.X - SkywayX) < SkywayHalf - 30.0 && At.Z > SkywayZ - DreamCity::DeckThickness - DreamCity::CeilingRoom && At.Z < SkywayZ);
		}
		Through += bThrough ? 1 : 0;
	}
	TestEqual(TEXT("no wire through them"), Through, 0);
	return true;
}

#endif
