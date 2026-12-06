// Copyright DreamMoon. All Rights Reserved.

// interior() in a grammar (Grammar.md, Interiors): a level scope's polygon kept as a room's floor, seen from above, at its foot,
// as high and its walls as thick as it says; nothing drawn; and what is wrong with one said.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityPolygon.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInteriorGrammarTests
{
	/** A building of 9 m whose bottom is a shop's room 4 m high, its walls 25 cm in, and a door in the middle of each front. */
	const TCHAR* const ShopGrammar = TEXT(R"DCG(grammar Shop(Kit = "@test/kits/Rooms")
{
    Lot  -> extrude(9m) Mass
    Mass -> comp(Faces) { Front: F  Side: S  Back: S  Top: S  Bottom: Room }
    Room -> interior("shop", Height = 4m, Wall = 25cm)
    F    -> point("door")
    S    -> nil
}
)DCG");

	FDreamCityKit RoomsKit()
	{
		FDreamCityKit Kit;
		Kit.Name = TEXT("@test/kits/Rooms");
		Kit.AddSlot(TEXT("Wall"), FVector(100, 100, 10));
		return Kit;
	}

	/** A grammar whose rules are Body, compiled: its diagnostics' codes. */
	TArray<FString> CodesOf(const FString& Body)
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(FString::Printf(TEXT("grammar G(Kit = \"@dreamcity/kits/Doors\")\n{\n%s\n}\n"), *Body), TEXT("G.dcg"));
		TArray<FString> Codes;
		for (const FDreamCityDiagnostic& Each : Result.Diagnostics)
		{
			Codes.Add(Each.Code);
		}
		return Codes;
	}
}

namespace DreamCityInteriorGrammarTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorGrammarFloorTest, "DreamCity.Interior.Grammar.AnInteriorKeepsALevelScopesPolygonAsAFloor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorGrammarFloorTest::RunTest(const FString& Parameters)
{
	const FDreamCityKit Kit = RoomsKit();
	FDreamCityGrammarIR Grammar;
	if (!DreamCityTests::Grammar::CompileGrammar(*this, ShopGrammar, TEXT("Shop"), Grammar, &Kit))
	{
		return false;
	}
	using E = EDreamCityEdgeCategory;
	struct FShape
	{
		const TCHAR* Name;
		TArray<FVector2D> Polygon;
		TArray<E> Categories;
	};
	const FShape Shapes[] = {
		{ TEXT("Rectangle"), { { 0, 0 }, { 1200, 0 }, { 1200, 2000 }, { 0, 2000 } }, { E::Front, E::Side, E::Back, E::Side } },
		{ TEXT("L"), { { 0, 0 }, { 1600, 0 }, { 1600, 800 }, { 800, 800 }, { 800, 2000 }, { 0, 2000 } }, { E::Front, E::Side, E::Side, E::Side, E::Back, E::Side } },
		{ TEXT("Trapezoid"), { { 0, 0 }, { 1400, 0 }, { 1100, 1800 }, { 200, 1800 } }, { E::Front, E::Side, E::Back, E::Side } },
		{ TEXT("Notched"), { { 0, 0 }, { 1500, 0 }, { 1500, 1800 }, { 1000, 1800 }, { 1000, 1200 }, { 500, 1200 }, { 500, 1800 }, { 0, 1800 } },
			{ E::Front, E::Side, E::Back, E::Side, E::Back, E::Side, E::Back, E::Side } },
	};
	for (const FShape& Shape : Shapes)
	{
		const FDreamCityLot Lot = DreamCityTests::Grammar::MakeLot(Shape.Name, Shape.Polygon, Shape.Categories, 900.0);
		const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, Kit);
		TestFalse(FString::Printf(TEXT("%s: expands"), Shape.Name), Out.HasErrors());
		if (!TestEqual(FString::Printf(TEXT("%s: one room"), Shape.Name), Out.Rooms.Num(), 1))
		{
			continue;
		}
		// The mass's bottom, seen from above, at its foot -- the footprint -- as high and as thick as it says; nothing drawn of it.
		const FDreamCityGrammarRoom& Room = Out.Rooms[0];
		TestTrue(FString::Printf(TEXT("%s: a shop's"), Shape.Name), Room.Kind == TEXT("shop"));
		TestEqual(FString::Printf(TEXT("%s: the footprint, counter-clockwise"), Shape.Name), DreamCity::Polygon::SignedArea(Room.Polygon), DreamCity::Polygon::SignedArea(Lot.Polygon), 1.0);
		int32 Off = 0;
		for (const FVector2D& Point : Room.Polygon)
		{
			Off += Lot.Polygon.ContainsByPredicate([&Point](const FVector2D& Corner) { return FVector2D::Distance(Corner, Point) < 0.01; }) ? 0 : 1;
		}
		TestEqual(FString::Printf(TEXT("%s: its corners the footprint's"), Shape.Name), Off, 0);
		TestEqual(FString::Printf(TEXT("%s: at the lot's foot"), Shape.Name), Room.Base, Lot.BaseZ, 0.01);
		TestTrue(FString::Printf(TEXT("%s: as high and as thick as it says"), Shape.Name), FMath::IsNearlyEqual(Room.Height, 400.0) && FMath::IsNearlyEqual(Room.Wall, 25.0));
		TestTrue(FString::Printf(TEXT("%s: marked by its scope"), Shape.Name), Room.Scope.IsValid());
		TestEqual(FString::Printf(TEXT("%s: nothing drawn"), Shape.Name), Out.Instances.Num() + Out.Polygons.Num(), 0);
	}

	// Unsaid, as high as a shop's front, its walls 25 cm in.
	FDreamCityGrammarIR Unsaid;
	if (DreamCityTests::Grammar::CompileGrammar(*this, FString(ShopGrammar).Replace(TEXT("interior(\"shop\", Height = 4m, Wall = 25cm)"), TEXT("interior(\"shop\")")), TEXT("Shop"), Unsaid, &Kit))
	{
		const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(DreamCityTests::Grammar::MakeLot(TEXT("Unsaid"), Shapes[0].Polygon, Shapes[0].Categories, 900.0), Unsaid, Kit);
		TestTrue(TEXT("unsaid, 4.5 m and 25 cm"), Out.Rooms.Num() == 1 && FMath::IsNearlyEqual(Out.Rooms[0].Height, 450.0) && FMath::IsNearlyEqual(Out.Rooms[0].Wall, 25.0));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInteriorGrammarSaidTest, "DreamCity.Interior.Grammar.WhatIsWrongWithAnInteriorIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInteriorGrammarSaidTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	// Its kind no word, its height or walls written out of what a room can be; one read of a constant is not checked till it grows.
	TestTrue(TEXT("a kind of two words"), CodesOf(TEXT("    Lot -> interior(\"a shop\")")).Contains(InteriorOutOfRange));
	TestTrue(TEXT("a room 50 cm high"), CodesOf(TEXT("    Lot -> interior(\"shop\", Height = 50cm)")).Contains(InteriorOutOfRange));
	TestTrue(TEXT("walls 2 m thick"), CodesOf(TEXT("    Lot -> interior(\"shop\", Wall = 2m)")).Contains(InteriorOutOfRange));
	TestFalse(TEXT("a room of no kind"), CodesOf(TEXT("    Lot -> interior()")).IsEmpty());
	TestTrue(TEXT("a room as high as its storey"), CodesOf(TEXT("    const Storey = 3.5m;\n    Lot -> interior(\"shop\", Height = Storey)")).IsEmpty());

	// On a side face: no room, said. Two of a kind on one building: the first kept, said. Read out of its range: clamped, said.
	const FDreamCityKit Kit = RoomsKit();
	using E = EDreamCityEdgeCategory;
	const FDreamCityLot Lot = DreamCityTests::Grammar::MakeLot(TEXT("Said"), { { 0, 0 }, { 1200, 0 }, { 1200, 2000 }, { 0, 2000 } }, { E::Front, E::Side, E::Back, E::Side }, 900.0);
	const auto Expand = [&](const FString& From, const FString& To, const TCHAR* Code, const TCHAR* What, const int32 Rooms)
	{
		FDreamCityGrammarIR Grammar;
		if (DreamCityTests::Grammar::CompileGrammar(*this, FString(ShopGrammar).Replace(*From, *To), TEXT("Shop"), Grammar, &Kit))
		{
			const FDreamCityGrammarOutput Out = DreamCityTests::Grammar::ExpandForTest(Lot, Grammar, Kit);
			TestTrue(FString::Printf(TEXT("%s is said"), What), Out.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; }));
			TestEqual(FString::Printf(TEXT("%s: the rooms kept"), What), Out.Rooms.Num(), Rooms);
		}
	};
	Expand(TEXT("F    -> point(\"door\")"), TEXT("F    -> interior(\"shop\")"), InteriorNotLevel, TEXT("a room on a front"), 1);
	Expand(TEXT("Top: S"), TEXT("Top: Room"), InteriorTwice, TEXT("a second room of a shop"), 1);
	Expand(TEXT("Height = 4m"), TEXT("Height = scope.size.x * 2"), InteriorOutOfRange, TEXT("a room read 24 m high"), 1);
	return true;
}
}

#endif
