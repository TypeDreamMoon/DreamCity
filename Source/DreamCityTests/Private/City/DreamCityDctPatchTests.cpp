// Copyright DreamMoon. All Rights Reserved.

// Edits of .dct text (DreamCityDctPatch.h): a road drawn in the text moved point by point where its points are written, every
// other character kept -- comments, blank lines, line endings -- and a point not written as numbers alone left to the hand; a
// point added or taken out as the road is written, one line or several; and the city's edits written edit by edit, the block
// made where there is none and gone with its last edit, what is written reading back as the same edits.

#include "DreamCityDctCompiler.h"
#include "DreamCityDctPatch.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDctPatchTests
{
	/** A city whose main road is written a point a line and its cross road on one line, with comments, in CRLF. */
	FString Town()
	{
		return FString(TEXT(
			"// A town.\r\n"
			"city Patched(Seed = 1)\r\n"
			"{\r\n"
			"    Boundary = rect(Size = (400m, 300m), Center = (200m, 150m));\r\n"
			"    network {\r\n"
			"        // The high street, west to east.\r\n"
			"        High = line(\r\n"
			"            (-10m, 150m),   // the west gate\r\n"
			"            (200m, 150m),\r\n"
			"            (410m, 150m),\r\n"
			"            Class = Avenue);\r\n"
			"        Cross = line((200m, -10m), (200m, 310m), Class = Avenue);\r\n"
			"        Raised = line((0m, 0m, 6m), (100m, 0m, 10m), Class = Avenue, Level = 1);\r\n"
			"        Bent = line((0m, 20m + 1m), (100m, 20m), Class = Avenue);\r\n"
			"        class Avenue { Width = 12m; Sidewalk = 4m; }\r\n"
			"        class Lane { Width = 6m; Sidewalk = 2m; }\r\n"
			"    }\r\n"
			"    district All { Fill = grid(Cell = (60m, 45m), Class = Lane); }\r\n"
			"}\r\n"));
	}

	FDreamCityJunctionEdit Junction(const uint64 Value, const FVector2D& Near, const FVector2D& By)
	{
		FDreamCityJunctionEdit Edit;
		Edit.Node = FDreamCityId(EDreamCityIdKind::Node, Value);
		Edit.Near = Near;
		Edit.By = By;
		return Edit;
	}
}

using namespace DreamCityDctPatchTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctPatchPointTest, "DreamCity.City.DctPatch.APointOfARoadDrawnInTheTextIsMovedWhereItIsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctPatchPointTest::RunTest(const FString& Parameters)
{
	const FString Source = Town();
	TArray<FDreamCityDctLinePoint> Points;
	FString Why;
	TestTrue(TEXT("the main road's points read as written"), DreamCity::Dct::ReadLine(Source, TEXT("High"), Points, Why) && Points.Num() == 3
		&& Points[1].bNumbers && Points[1].Point.Equals(FVector(20000, 15000, 0)) && !Points[1].bHeight);

	// Moved: its two numbers alone written again, every other character as it was.
	const FDreamCityDctEdit Moved = DreamCity::Dct::SetLinePoint(Source, TEXT("High"), 1, FVector2D(17534.4, 1500.0));
	TestTrue(*FString::Printf(TEXT("moved (%s)"), *Moved.Error), Moved.Succeeded());
	TestEqual(TEXT("only its numbers"), Moved.Text, Source.Replace(TEXT("(200m, 150m),\r\n            (410m"), TEXT("(175.34m, 15m),\r\n            (410m")));
	// A raised road's height stays as written.
	const FDreamCityDctEdit Raised = DreamCity::Dct::SetLinePoint(Source, TEXT("Raised"), 1, FVector2D(9000.0, 500.0));
	TestEqual(TEXT("its height as written"), Raised.Text, Source.Replace(TEXT("(100m, 0m, 10m)"), TEXT("(90m, 5m, 10m)")));

	// A point written as more than numbers is the hand's to move.
	const FDreamCityDctEdit Sum = DreamCity::Dct::SetLinePoint(Source, TEXT("Bent"), 0, FVector2D(0.0, 0.0));
	TestFalse(TEXT("a point that is a sum is not moved"), Sum.Succeeded());
	TestEqual(TEXT("and the text is as it was"), Sum.Text, Source);
	TestFalse(TEXT("no such road"), DreamCity::Dct::SetLinePoint(Source, TEXT("Nowhere"), 0, FVector2D::ZeroVector).Succeeded());
	TestFalse(TEXT("no such point"), DreamCity::Dct::SetLinePoint(Source, TEXT("High"), 3, FVector2D::ZeroVector).Succeeded());
	TestFalse(TEXT("a file that does not parse is not edited"), DreamCity::Dct::SetLinePoint(Source + TEXT("city {"), TEXT("High"), 0, FVector2D::ZeroVector).Succeeded());
	TestEqual(TEXT("a length to the centimetre"), DreamCity::Dct::LengthText(1234.4), FString(TEXT("12.34m")));
	TestEqual(TEXT("a short one"), DreamCity::Dct::LengthText(-50.0), FString(TEXT("-0.5m")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctPatchAddTest, "DreamCity.City.DctPatch.APointIsAddedAndTakenOutAsTheRoadIsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctPatchAddTest::RunTest(const FString& Parameters)
{
	const FString Source = Town();
	// A road a point a line: on a line of its own, as indented.
	const FDreamCityDctEdit Added = DreamCity::Dct::InsertLinePoint(Source, TEXT("High"), 2, FVector2D(30000.0, 15250.0));
	TestEqual(TEXT("a line of its own"), Added.Text, Source.Replace(TEXT("            (410m, 150m),\r\n"), TEXT("            (300m, 152.5m),\r\n            (410m, 150m),\r\n")));
	const FDreamCityDctEdit Last = DreamCity::Dct::InsertLinePoint(Source, TEXT("High"), 3, FVector2D(42000.0, 15000.0));
	TestEqual(TEXT("after the last, on a line of its own"), Last.Text, Source.Replace(TEXT("            (410m, 150m),\r\n"), TEXT("            (410m, 150m),\r\n            (420m, 150m),\r\n")));
	// A road on one line: on that line.
	const FDreamCityDctEdit OnOne = DreamCity::Dct::InsertLinePoint(Source, TEXT("Cross"), 1, FVector2D(20200.0, 15000.0));
	TestEqual(TEXT("on its line"), OnOne.Text, Source.Replace(TEXT("(200m, -10m), (200m, 310m)"), TEXT("(200m, -10m), (202m, 150m), (200m, 310m)")));
	// A raised road's height between its neighbours'.
	const FDreamCityDctEdit Raised = DreamCity::Dct::InsertLinePoint(Source, TEXT("Raised"), 1, FVector2D(5000.0, 0.0));
	TestEqual(TEXT("its height between theirs"), Raised.Text, Source.Replace(TEXT("(0m, 0m, 6m), (100m"), TEXT("(0m, 0m, 6m), (50m, 0m, 8m), (100m")));

	// Taken out: its line, where it stands alone on it; else with its comma.
	const FDreamCityDctEdit Gone = DreamCity::Dct::RemoveLinePoint(Source, TEXT("High"), 1);
	TestEqual(TEXT("its line goes"), Gone.Text, Source.Replace(TEXT("            (200m, 150m),\r\n"), TEXT("")));
	const FDreamCityDctEdit Back = DreamCity::Dct::RemoveLinePoint(OnOne.Text, TEXT("Cross"), 0);
	TestEqual(TEXT("the first of one line, with the comma after it"), Back.Text, Source.Replace(TEXT("(200m, -10m), (200m, 310m)"), TEXT("(202m, 150m), (200m, 310m)")));
	const FDreamCityDctEdit Middle = DreamCity::Dct::RemoveLinePoint(OnOne.Text, TEXT("Cross"), 1);
	TestEqual(TEXT("one after the first, with the comma before it"), Middle.Text, Source);
	TestTrue(TEXT("a zero as a length"), DreamCity::Dct::LengthText(-0.3) == TEXT("0m"));
	TestFalse(TEXT("not down to one point"), DreamCity::Dct::RemoveLinePoint(Source, TEXT("Cross"), 0).Succeeded());

	// What it wrote compiles to the road as moved.
	const FDreamCityDctResult Compiled = DreamCity::Dct::Compile(Added.Text);
	TestFalse(TEXT("what it wrote compiles"), Compiled.HasErrors());
	const FDreamCityRoad* High = Compiled.City.Roads.FindByPredicate([](const FDreamCityRoad& Road) { return Road.Source == DreamCity::Dct::InlineGuid(TEXT("High")); });
	TestTrue(TEXT("to the road with the point added"), High && High->Points.Num() == 4 && FVector2D(High->Points[2]).Equals(FVector2D(30000.0, 15250.0), 0.01));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDctPatchEditsTest, "DreamCity.City.DctPatch.TheEditsAreWrittenEditByEditAndReadBackAsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDctPatchEditsTest::RunTest(const FString& Parameters)
{
	const FString Source = Town();
	// The first: the block made at the city's end.
	const FDreamCityJunctionEdit First = Junction(0xa1, FVector2D(1200.0, 3400.0), FVector2D(400.0, -150.0));
	const FDreamCityDctEdit Made = DreamCity::Dct::SetEdit(Source, First, TEXT("the first"));
	TestTrue(*FString::Printf(TEXT("written (%s)"), *Made.Error), Made.Succeeded());
	TestEqual(TEXT("the block made at the city's end"), Made.Text, Source.Replace(TEXT("    district All { Fill = grid(Cell = (60m, 45m), Class = Lane); }\r\n}"),
		TEXT("    district All { Fill = grid(Cell = (60m, 45m), Class = Lane); }\r\n\r\n    edits {\r\n        junction(\"DC:node:00000000000000a1\", Near = (12m, 34m), By = (4m, -1.5m));  // the first\r\n    }\r\n}")));

	// A hand's comment above it stays; the edit of that identity again is written over it, its note with it.
	const FString Commented = Made.Text.Replace(TEXT("        junction("), TEXT("        // the hand's\r\n        junction("));
	FDreamCityJunctionEdit Again = First;
	Again.By = FVector2D(500.0, 0.0);
	const FDreamCityDctEdit Over = DreamCity::Dct::SetEdit(Commented, Again, TEXT("again"));
	TestEqual(TEXT("written over, the hand's comment kept"), Over.Text, Commented.Replace(TEXT("By = (4m, -1.5m));  // the first"), TEXT("By = (5m, 0m));  // again")));

	// Others after it, each on a line of its own.
	FDreamCityRoadEdit Bent;
	Bent.Road = FDreamCityId(EDreamCityIdKind::Edge, 0xb1);
	Bent.Pass = 2;
	Bent.Near = FVector2D(1200.0, 7000.0);
	Bent.Heading = UE_DOUBLE_HALF_PI;
	Bent.Bends = { { 2800.0, 350.0 }, { 5150.0, -200.0 } };
	FDreamCityRoadEdit Removed;
	Removed.Road = FDreamCityId(EDreamCityIdKind::Edge, 0xb0);
	Removed.bRemove = true;
	Removed.Near = FVector2D(6000.0, 12000.0);
	FDreamCityDctEdit Many = DreamCity::Dct::SetEdit(Over.Text, Bent, TEXT("bent"));
	Many = DreamCity::Dct::SetEdit(Many.Text, Removed);
	Many = DreamCity::Dct::SetStreet(Many.Text, TEXT("BackLane"), { FVector2D(4000.0, 2000.0), FVector2D(6100.0, 2600.0) }, TEXT("Lane"), false, TEXT("a lane"));
	TestTrue(*FString::Printf(TEXT("all written (%s)"), *Many.Error), Many.Succeeded());
	TestTrue(TEXT("each on a line of its own"), Many.Text.Contains(
		TEXT("  // again\r\n        road \"DC:edge:00000000000000b1\"(Near = (12m, 70m), Heading = 90deg, Fill = Infill) { bend(28m, 3.5m); bend(51.5m, -2m); }  // bent\r\n")
		TEXT("        remove(\"DC:edge:00000000000000b0\", Near = (60m, 120m), Heading = 0deg);\r\n")
		TEXT("        street BackLane = line((40m, 20m), (61m, 26m), Class = Lane);  // a lane\r\n    }")));

	// It reads back as the edits written.
	const FDreamCityDctResult Read = DreamCity::Dct::Compile(Many.Text);
	TestFalse(TEXT("what it wrote compiles"), Read.HasErrors());
	const FDreamCityRoadEdits& Edits = Read.City.RoadEdits;
	TestTrue(TEXT("the junction as last written"), Edits.Junctions.Num() == 1 && Edits.Junctions[0].Node == First.Node && Edits.Junctions[0].By.Equals(Again.By)
		&& Edits.Junctions[0].Near.Equals(First.Near));
	TestTrue(TEXT("the two roads"), Edits.Roads.Num() == 2 && Edits.Roads[0].bRemove && Edits.Roads[1].Pass == 2 && Edits.Roads[1].Bends.Num() == 2
		&& FMath::IsNearlyEqual(Edits.Roads[1].Bends[1].Left, -200.0));
	TestEqual(TEXT("and the street"), Read.City.DrawnStreets.Num(), 1);

	// Taken out one by one: the block with the last of them.
	FDreamCityDctEdit Less = DreamCity::Dct::RemoveEdit(Many.Text, Bent.Road);
	TestFalse(TEXT("the bent road's edit gone"), Less.Text.Contains(TEXT("00000000000000b1")));
	Less = DreamCity::Dct::RemoveEdit(Less.Text, Removed.Road);
	Less = DreamCity::Dct::RemoveStreet(Less.Text, TEXT("BackLane"));
	Less = DreamCity::Dct::RemoveEdit(Less.Text, First.Node);
	TestTrue(*FString::Printf(TEXT("all taken out (%s)"), *Less.Error), Less.Succeeded());
	TestFalse(TEXT("and the block with the last"), Less.Text.Contains(TEXT("edits")));
	TestFalse(TEXT("nothing to take out of what has none"), DreamCity::Dct::RemoveEdit(Source, First.Node).Succeeded());
	TestFalse(TEXT("a road bent nowhere is no edit"), DreamCity::Dct::SetEdit(Source, FDreamCityRoadEdit()).Succeeded());
	return true;
}

#endif
