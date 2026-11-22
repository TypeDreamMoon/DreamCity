// Copyright DreamMoon. All Rights Reserved.

// What the city's dressing keeps of each piece for settling it: what a street profile placed keeps where it stood before it
// was bent onto its road, and the street it was laid along; ground dressed as a lot of its own -- a yard's, a park's -- keeps
// what stands on any of its rings and in none of its holes, and what it was dressed for.

#include "DreamCityGroundDressing.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityTerrain.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDressingRecordTests
{
	using namespace DreamCityTests::Grammar;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStraightKeptTest, "DreamCity.Streets.Profile.WhatAProfilePlacedKeepsWhereItStoodBeforeItWasBent",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStraightKeptTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(DreamCityTests::DressedFiles()));
	if (!TestFalse(TEXT("the dressed town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Streets = 0;
	int32 Pieces = 0;
	int32 Astray = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		if (Street.Source != EDreamCityDressingSource::Street)
		{
			continue;
		}
		++Streets;
		TestTrue(TEXT("each piece's place along and across its street is kept"), Street.InstanceAlong.Num() == Street.Output.Instances.Num()
			&& Street.InstanceAcross.Num() == Street.Output.Instances.Num() && Street.PointAlong.Num() == Street.Output.Points.Num());
		TestTrue(TEXT("with the street it was laid along"), Street.Piece.Points.Num() >= 2 && Street.Piece.SubEdge == Street.SubEdge);
		for (int32 Index = 0; Index < Street.Output.Instances.Num() && Index < Street.InstanceAlong.Num(); ++Index)
		{
			++Pieces;
			const FVector Bent = Street.Piece.Bend(FTransform(FVector(Street.InstanceAcross[Index], Street.InstanceAlong[Index], 0.0))).GetLocation();
			Astray += FVector2D::Distance(FVector2D(Bent), FVector2D(Street.Output.Instances[Index].Transform.GetLocation())) < 0.01 ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the town's streets are dressed (%d streets, %d pieces)"), Streets, Pieces), Streets > 0 && Pieces > 0);
	TestEqual(TEXT("bent on from where it stood, each piece is where it lies"), Astray, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityGroundRingsTest, "DreamCity.City.Parks.GroundOfSeveralRingsKeepsWhatStandsOnAnyAndInNoHole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityGroundRingsTest::RunTest(const FString& Parameters)
{
	// Ten cells 2 m wide across a lot 20 m by 10 m, a piece and a point in the middle of each.
	FDreamCityKit Kit;
	Kit.Name = TEXT("Yard");
	Kit.AddSlot(TEXT("Panel"), FVector(100, 100, 100));
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, TEXT("grammar Yard\n{\n    Lot -> split(X) \"[Cell]10\"\n    Cell(Size = 2m) -> Piece Mark\n    Piece -> mesh(Kit.Panel, Fit = Center, Stage = Filler)\n    Mark -> point(\"seat\", Stage = Filler)\n}\n"),
		TEXT("Yard"), Grammar, &Kit))
	{
		return false;
	}
	const FDreamCityLot Lot = MakeRectLot(TEXT("Yard"), FVector2D::ZeroVector, 0, 2000, 1000, 0);
	// Two strips of it, the second with a hole: the middles at 1, 3, 5, 7, 13, 17 and 19 m stand on it; 9 and 11 m between
	// the strips and 15 m in the hole do not.
	FDreamCityDressingGround Ground;
	Ground.Rings.Add({ FVector2D(0, 0), FVector2D(800, 0), FVector2D(800, 1000), FVector2D(0, 1000) });
	Ground.Rings.Add({ FVector2D(1200, 1000), FVector2D(2000, 1000), FVector2D(2000, 0), FVector2D(1200, 0) });
	Ground.Holes.Add({ FVector2D(1450, 0), FVector2D(1550, 0), FVector2D(1550, 1000), FVector2D(1450, 1000) });
	const FDreamCityLayout Layout;
	const FDreamCityFittedGround Fitted(Layout);
	FDreamCityExpandOptions Options;
	Options.bRecordPaths = true;
	const FDreamCityDressedStreet Dressed = DreamCity::DressGround(Layout, Fitted, Lot, Ground, INDEX_NONE, false, EDreamCityDressingSource::Yard, Grammar, Kit, Options);
	TestTrue(TEXT("a yard's, of its lot, on its ground"), Dressed.Source == EDreamCityDressingSource::Yard && Dressed.IsGround() && Dressed.Lot == Lot.Id
		&& Dressed.Ground.Rings.Num() == 2 && Dressed.Ground.Holes.Num() == 1 && Dressed.Profile == TEXT("Yard"));
	TArray<int32> Metres;
	for (const FDreamCityGrammarPoint& Point : Dressed.Output.Points)
	{
		Metres.Add(FMath::RoundToInt32(Point.Transform.GetLocation().X / 100.0));
	}
	Metres.Sort();
	TestTrue(FString::Printf(TEXT("the points on either strip and out of the hole (%s)"), *FString::JoinBy(Metres, TEXT(" "), [](const int32 Each) { return FString::FromInt(Each); })),
		Metres == TArray<int32>{ 1, 3, 5, 7, 13, 17, 19 });
	TestEqual(TEXT("as many pieces"), Dressed.Output.Instances.Num(), 7);
	TestEqual(TEXT("what was said for settling those left out goes with them"), Dressed.Output.Settles.Num(), 14);
	return true;
}
}

#endif
