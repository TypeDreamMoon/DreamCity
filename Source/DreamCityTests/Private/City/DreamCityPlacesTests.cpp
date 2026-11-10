// Copyright DreamMoon. All Rights Reserved.

// The places people and vehicles go to: each lot draws what it is for from its district's Use, a reservation is for what it
// is named and a landmark for what it says; point(...) marks a place on the ground of its scope, facing out of a side face
// or along a level one; and the bake keeps every point a grammar or a street profile marked, with a door on every built lot
// that marked none and an entry on every street side of open ground.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlacesTests
{
	/** A town of homes and shops along a road, a share of its blocks parks, and a hall by it. */
	const TCHAR* const UsesTown = TEXT(R"DCT(city Uses(Seed = 5)
{
    Boundary = rect(Size = (300m, 200m));

    network {
        Main = line((-160m, 0m), (160m, 0m), Class = Road);
        class Road { Width = 8m; Sidewalk = 2m; }
    }

    district Town {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Grammar = Box;
        Use     = %USE%;
        Reserve = { Park: 10% };
    }

    landmark Hall {
        Footprint = rect(Size = (20m, 20m), Center = (100m, 60m));
        Use       = %HALL%;
    }
}
)DCT");

	FDreamCityDctResult CompileUses(const TCHAR* Use, const TCHAR* Hall = TEXT("Station"))
	{
		return DreamCity::Dct::Compile(FString(UsesTown).Replace(TEXT("%USE%"), Use).Replace(TEXT("%HALL%"), Hall));
	}

	/** A seat a quarter of the way across the lot, a sign at its start, and a door in the middle of the building's front. */
	const TCHAR* const PointsGrammar = TEXT(R"DCG(grammar Points(Kit = "@dreamcity/kits/Box")
{
    Lot      -> Yard Sign Building
    Yard     -> point(("seat", "shade"), Place = 0.25)
    Sign     -> point("post", Place = 0, Offset = (1m, 0, 0), Facing = (1, 0, 0))
    Building -> extrude(6m) Mass
    Mass     -> comp(Faces) { Front: Front }
    Front    -> split(X) "[Wall][Door][Wall]"
    Wall(Size = 4m, Scalable) -> nil
    Door(Size = 2m) -> %DOOR%
}
)DCG");

	/** The Box town, half its lots built by a grammar that marks its door, homes and shops and parks, its roads dressed with
	 *  a stop at every post. */
	DreamCityTests::FFileTable PlacesFiles()
	{
		DreamCityTests::FFileTable Files = DreamCityTests::DressedFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("Grammar = Box;"), TEXT("Grammar = { Box: 1, DoorBox: 1 };\n        Use     = { Home: 3, Shop: 1 };\n        Reserve = { Park: 15% };"));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] += TEXT(R"DCG(
grammar DoorBox(Kit = "@dreamcity/kits/Box")
{
    Lot       -> extrude(lot.height) Mass
    Mass      -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front     -> Wall DoorPoint
    DoorPoint -> point("door")
    Wall      -> mesh(Kit.Panel, Fit = Stretch)
    Roof      -> poly(Material = "/Game/M_Roof")
}
)DCG");
		FString& Streets = Files.Texts[TEXT("Lib/grammars/Streets.dcg")];
		Streets = Streets.Replace(TEXT("Post(Size = auto) -> mesh(Kit.Post, Fit = Center, Place = 0.5)"),
			TEXT("Post(Size = 30cm) -> PostMesh Stop\n    PostMesh -> mesh(Kit.Post, Fit = Center, Place = 0.5)\n    Stop -> point(\"stop\")"));
		return Files;
	}

	double DistanceToSegment(const FVector2D& Point, const FVector2D& A, const FVector2D& B)
	{
		const FVector2D Along = B - A;
		const double T = FMath::Clamp(FVector2D::DotProduct(Point - A, Along) / FMath::Max(Along.SizeSquared(), 1e-9), 0.0, 1.0);
		return FVector2D::Distance(Point, A + Along * T);
	}
}

using namespace DreamCityPlacesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlacesUseTest, "DreamCity.City.Uses.EachLotDrawsWhatItIsForAndAReservationOrALandmarkSaysItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlacesUseTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = CompileUses(TEXT("{ Home: 3, Shop: 1 }"));
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return true;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	int32 Homes = 0;
	int32 Shops = 0;
	int32 Parks = 0;
	int32 Halls = 0;
	int32 Other = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		if (Lot.Values.FindRef(DreamCity::LotValues::Landmark) == 1.0)
		{
			Halls += Lot.Use == TEXT("Station") ? 1 : 0;
			Other += Lot.Use == TEXT("Station") ? 0 : 1;
		}
		else if (Lot.Grammar == TEXT("Park"))
		{
			Parks += Lot.Use == TEXT("Park") ? 1 : 0;
			Other += Lot.Use == TEXT("Park") ? 0 : 1;
		}
		else if (Lot.Values.FindRef(DreamCity::LotValues::Reserved) != 1.0)
		{
			Homes += Lot.Use == TEXT("Home") ? 1 : 0;
			Shops += Lot.Use == TEXT("Shop") ? 1 : 0;
			Other += Lot.Use == TEXT("Home") || Lot.Use == TEXT("Shop") ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the town's lots are homes and shops, three to one or so: %d homes, %d shops"), Homes, Shops), Shops > 0 && Homes > Shops * 2);
	TestTrue(FString::Printf(TEXT("a park is for a park: %d"), Parks), Parks > 0);
	TestEqual(TEXT("the hall is a station"), Halls, 1);
	TestEqual(TEXT("and no lot is for anything else"), Other, 0);

	const FDreamCityLayout Again = DreamCity::BuildCity(Compiled.City);
	bool bSame = Again.Lots.Num() == City.Lots.Num();
	for (int32 Index = 0; bSame && Index < City.Lots.Num(); ++Index)
	{
		bSame = Again.Lots[Index].Use == City.Lots[Index].Use;
	}
	TestTrue(TEXT("each lot draws its own, the same every time"), bSame);

	const FDreamCityLayout Plain = DreamCity::BuildCity(CompileUses(TEXT("Office")).City);
	bool bOffices = true;
	for (const FDreamCityLot& Lot : Plain.Lots)
	{
		if (Lot.Values.FindRef(DreamCity::LotValues::Landmark) != 1.0 && Lot.Values.FindRef(DreamCity::LotValues::Reserved) != 1.0)
		{
			bOffices &= Lot.Use == TEXT("Office");
		}
	}
	TestTrue(TEXT("one use is every lot's"), bOffices);

	TestTrue(TEXT("a weighted set names a use"), CompileUses(TEXT("{ }")).HasErrors());
	TestTrue(TEXT("a use is a word"), CompileUses(TEXT("3")).HasErrors());
	TestTrue(TEXT("a landmark's use is one word"), CompileUses(TEXT("Home"), TEXT("{ Station: 1 }")).HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlacesPointTest, "DreamCity.Grammar.Point.APointStandsOnTheGroundOfItsScopeFacingOutOfAFaceOrAlongALevelOne",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlacesPointTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, FString(PointsGrammar).Replace(TEXT("%DOOR%"), TEXT("point(\"door\")")), TEXT("Points"), Grammar))
	{
		return true;
	}
	FDreamCityKit Kit;
	Kit.Name = TEXT("@dreamcity/kits/Box");
	// 20 m along the front, 15 m deep, the front along X at Y = 0 and the lot to +Y of it.
	const FDreamCityLot Lot = MakeRectLot(TEXT("Points"), FVector2D::ZeroVector, 0.0, 2000.0, 1500.0, 600.0);
	const FDreamCityGrammarOutput Output = ExpandForTest(Lot, Grammar, Kit);
	if (!TestEqual(TEXT("three points"), Output.Points.Num(), 3))
	{
		return true;
	}
	const auto Find = [&Output](const FName Tag) -> const FDreamCityGrammarPoint*
	{
		return Output.Points.FindByPredicate([Tag](const FDreamCityGrammarPoint& Point) { return Point.Tags.Contains(Tag); });
	};
	const FDreamCityGrammarPoint* Seat = Find(TEXT("seat"));
	const FDreamCityGrammarPoint* Sign = Find(TEXT("post"));
	const FDreamCityGrammarPoint* Door = Find(TEXT("door"));
	if (!TestTrue(TEXT("a seat, a post and a door"), Seat && Sign && Door))
	{
		return true;
	}
	TestTrue(TEXT("the seat is a seat and shade"), Seat->Tags.Num() == 2 && Seat->Tags.Contains(TEXT("shade")));
	TestTrue(FString::Printf(TEXT("on the ground of the lot, a quarter of the way along it and half way across: %s"), *Seat->Transform.GetLocation().ToString()),
		Seat->Transform.GetLocation().Equals(FVector(500.0, 750.0, 0.0), 0.5));
	TestTrue(TEXT("facing across the lot"), FMath::Abs(Seat->Transform.GetUnitAxis(EAxis::X).Y) > 0.999);
	TestTrue(FString::Printf(TEXT("the post a metre from the lot's start, facing along it: %s"), *Sign->Transform.GetLocation().ToString()),
		Sign->Transform.GetLocation().Equals(FVector(100.0, 750.0, 0.0), 0.5) && Sign->Transform.GetUnitAxis(EAxis::X).Equals(FVector::ForwardVector, 1e-6));
	TestTrue(FString::Printf(TEXT("the door at the foot of the front, in its middle: %s"), *Door->Transform.GetLocation().ToString()),
		Door->Transform.GetLocation().Equals(FVector(1000.0, 0.0, 0.0), 0.5));
	TestTrue(FString::Printf(TEXT("facing out of the building: %s"), *Door->Transform.GetUnitAxis(EAxis::X).ToString()),
		Door->Transform.GetUnitAxis(EAxis::X).Equals(-FVector::YAxisVector, 1e-6));
	TestTrue(TEXT("upright"), Door->Transform.GetUnitAxis(EAxis::Z).Equals(FVector::UpVector, 1e-6));
	TestTrue(TEXT("each its own"), Seat->Instance != Door->Instance && Seat->Instance != Sign->Instance);
	const FDreamCityGrammarOutput Again = ExpandForTest(Lot, Grammar, Kit);
	TestTrue(TEXT("the same every time"), Again.Points.Num() == 3 && Again.Points[2].Instance == Output.Points[2].Instance
		&& Again.Points[2].Transform.Equals(Output.Points[2].Transform));

	// Facing into the building, 50 cm out of it.
	FDreamCityGrammarIR Inward;
	if (CompileGrammar(*this, FString(PointsGrammar).Replace(TEXT("%DOOR%"), TEXT("point(\"door\", Offset = (0, 0, 50cm), Facing = (0, 0, -1))")), TEXT("Points"), Inward))
	{
		const FDreamCityGrammarOutput Turned = ExpandForTest(Lot, Inward, Kit);
		const FDreamCityGrammarPoint* In = Turned.Points.FindByPredicate([](const FDreamCityGrammarPoint& Point) { return Point.Tags.Contains(TEXT("door")); });
		TestTrue(TEXT("Facing turns it, Offset moves it out of the face"), In && In->Transform.GetUnitAxis(EAxis::X).Equals(FVector::YAxisVector, 1e-6)
			&& In->Transform.GetLocation().Equals(FVector(1000.0, -50.0, 0.0), 0.5));
	}

	for (const TCHAR* Wrong : { TEXT("point()"), TEXT("point(\"two words\")"), TEXT("point(3)"), TEXT("point(\"door\", Facing = 1)") })
	{
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(FString(PointsGrammar).Replace(TEXT("%DOOR%"), Wrong));
		TestTrue(FString::Printf(TEXT("%s does not compile"), Wrong), Result.HasErrors());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlacesBakeTest, "DreamCity.City.Points.TheBakeKeepsEveryPointMarkedAndADoorOnEveryLotThatMarksNone",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlacesBakeTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::FFileTable Files = PlacesFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
		{
			AddError(Diagnostic.ToString());
		}
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return false; });

	TMap<FDreamCityId, TArray<const FDreamCityPoint*>> ByLot;
	int32 Stops = 0;
	int32 StopsOnRoads = 0;
	for (const FDreamCityPoint& Point : Data->Points)
	{
		if (Point.Lot.IsValid())
		{
			ByLot.FindOrAdd(Point.Lot).Add(&Point);
		}
		else if (Point.HasTag(TEXT("stop")))
		{
			++Stops;
			StopsOnRoads += Point.Road.IsValid() ? 1 : 0;
		}
	}
	TestTrue(FString::Printf(TEXT("a stop at every post along the roads, each on its road: %d"), Stops), Stops > 0 && StopsOnRoads == Stops);

	int32 Made = 0;
	int32 Marked = 0;
	int32 Parks = 0;
	int32 Wrong = 0;
	for (const FDreamCityLot& Lot : Data->Lots)
	{
		const TArray<const FDreamCityPoint*>* Points = ByLot.Find(Lot.Id);
		const int32 Count = Points ? Points->Num() : 0;
		bool bFront = false;
		for (const FDreamCityLotEdge& Edge : Lot.Edges)
		{
			bFront |= Edge.Category == EDreamCityEdgeCategory::Front;
		}
		if (Lot.Grammar == TEXT("Box") || (Lot.Grammar == TEXT("DoorBox") && !bFront))
		{
			// One door the bake made: on the lot's front, the town's lots standing to their lines; an inner lot's, whose
			// grammar has no front to mark one on, on its longest side.
			bool bOne = Count == 1 && (*Points)[0]->bMade && (*Points)[0]->HasTag(DreamCity::PointTags::Door)
				&& FMath::IsNearlyEqual((*Points)[0]->Location.Z, Lot.BaseZ, 0.01);
			if (bOne && Lot.Edges[0].Category == EDreamCityEdgeCategory::Front)
			{
				bOne = DistanceToSegment(FVector2D((*Points)[0]->Location), Lot.Polygon[0], Lot.Polygon[1]) < 1.0;
			}
			Made += bOne ? 1 : 0;
			Wrong += bOne ? 0 : 1;
		}
		else if (Lot.Grammar == TEXT("DoorBox"))
		{
			// The doors the grammar marked, one on each front, and none made.
			bool bMarked = Count >= 1;
			for (int32 Index = 0; bMarked && Index < Count; ++Index)
			{
				bMarked = !(*Points)[Index]->bMade && (*Points)[Index]->HasTag(DreamCity::PointTags::Door);
			}
			Marked += bMarked ? 1 : 0;
			Wrong += bMarked ? 0 : 1;
		}
		else if (Lot.Use == TEXT("Park"))
		{
			int32 Fronts = 0;
			for (const FDreamCityLotEdge& Edge : Lot.Edges)
			{
				Fronts += Edge.Category == EDreamCityEdgeCategory::Front ? 1 : 0;
			}
			bool bEntries = Count == Fronts && Fronts > 0;
			for (int32 Index = 0; bEntries && Index < Count; ++Index)
			{
				bEntries = (*Points)[Index]->bMade && (*Points)[Index]->HasTag(DreamCity::PointTags::Entry);
			}
			Parks += bEntries ? 1 : 0;
			Wrong += bEntries ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("a door made on every lot whose grammar marks none: %d"), Made), Made > 0);
	TestTrue(FString::Printf(TEXT("the doors marked on every lot whose grammar marks them, and none made: %d"), Marked), Marked > 0);
	TestTrue(FString::Printf(TEXT("an entry on every street side of a park: %d"), Parks), Parks > 0);
	TestEqual(TEXT("and no lot otherwise"), Wrong, 0);

	int32 Uses = 0;
	for (const FDreamCityLot& Lot : Data->Lots)
	{
		Uses += Lot.Use == TEXT("Home") || Lot.Use == TEXT("Shop") || Lot.Use == TEXT("Park") ? 1 : 0;
	}
	TestEqual(TEXT("the asset keeps what every lot is for"), Uses, Data->Lots.Num());
	return true;
}

#endif
