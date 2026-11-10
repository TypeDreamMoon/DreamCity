// Copyright DreamMoon. All Rights Reserved.

// A district's Infill lays roads of a class of its own inside the blocks its Fill closes -- ways on foot through them, lanes --
// numbered apart from the fill's, the same every build; the lots face them as any road; and it is a grid or an old town's
// lanes, nothing else.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityInfillTests
{
	using namespace DreamCityTests;

	/** The small town with a way on foot 3 m wide, Passage, and its district's Infill as given. */
	FFileTable InfillFiles(const TCHAR* Infill)
	{
		FFileTable Files = SmallFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("class Road { Width = 10m; Sidewalk = 2m; }"),
			TEXT("class Road { Width = 10m; Sidewalk = 2m; }\n        class Passage { Width = 3m; Sidewalk = 0m; Foot = true; }"));
		City = City.Replace(TEXT("Fill    = grid(Cell = (60m, 40m), Class = Road);"),
			*FString::Printf(TEXT("Fill    = grid(Cell = (60m, 40m), Class = Road);\n        Infill  = %s;"), Infill));
		return Files;
	}

	TSet<FDreamCityId> EdgesOf(const FDreamCityLayout& Layout, const FName Class)
	{
		TSet<FDreamCityId> Out;
		for (const FDreamCityParentEdge& Edge : Layout.Network.ParentEdges)
		{
			if (Edge.Class == Class)
			{
				Out.Add(Edge.Id);
			}
		}
		return Out;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInfillTest, "DreamCity.City.Infill.ADistrictsInfillLaysWaysOnFootThroughTheBlocksItsFillCloses",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInfillTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityInfillTests;
	const FFileTable PlainFiles = InfillFiles(TEXT("none"));
	const FFileTable ThroughFiles = InfillFiles(TEXT("grid(Cell = (20m, 400m), Class = Passage)"));
	const FDreamCityCompiledCity Plain = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(PlainFiles));
	const FDreamCityCompiledCity Through = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(ThroughFiles));
	if (!TestFalse(TEXT("the town compiles without an infill"), Plain.HasErrors()) || !TestFalse(TEXT("and with one"), Through.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Without = DreamCity::Project::BuildCity(Plain);
	const FDreamCityBuiltCity With = DreamCity::Project::BuildCity(Through);

	// Ways on foot through the blocks, closing smaller blocks; the fill's own streets all still there.
	const TSet<FDreamCityId> Passages = EdgesOf(With.Layout, TEXT("Passage"));
	TestTrue(FString::Printf(TEXT("ways on foot laid through the blocks (%d)"), Passages.Num()), Passages.Num() >= 2);
	TestTrue(FString::Printf(TEXT("closing smaller blocks (%d, %d without)"), With.Layout.Blocks.Num(), Without.Layout.Blocks.Num()),
		With.Layout.Blocks.Num() > Without.Layout.Blocks.Num());
	const TSet<FDreamCityId> Streets = EdgesOf(Without.Layout, TEXT("Road"));
	TestTrue(TEXT("the fill's streets are the same streets"), EdgesOf(With.Layout, TEXT("Road")).Includes(Streets) && Streets.Num() > 0);
	TestTrue(TEXT("numbered apart from them"), Passages.Intersect(Streets).IsEmpty());
	TSet<FDreamCityId> Every;
	for (const FDreamCityParentEdge& Edge : With.Layout.Network.ParentEdges)
	{
		Every.Add(Edge.Id);
	}
	TestEqual(TEXT("each road its own identity"), Every.Num(), With.Layout.Network.ParentEdges.Num());

	// Lots face them.
	TestTrue(TEXT("lots face the ways on foot"), With.Layout.Lots.ContainsByPredicate([&Passages](const FDreamCityLot& Lot) { return Passages.Contains(Lot.FrontageEdge); }));

	// The same ways and lots every build.
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(Through);
	TestTrue(TEXT("the same ways again"), EdgesOf(Again.Layout, TEXT("Passage")).Num() == Passages.Num() && EdgesOf(Again.Layout, TEXT("Passage")).Includes(Passages));
	bool bSameLots = Again.Layout.Lots.Num() == With.Layout.Lots.Num();
	for (int32 Index = 0; bSameLots && Index < With.Layout.Lots.Num(); ++Index)
	{
		bSameLots = Again.Layout.Lots[Index].Id == With.Layout.Lots[Index].Id;
	}
	TestTrue(TEXT("and the same lots"), bSameLots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityInfillKindsTest, "DreamCity.City.Infill.AnInfillIsAGridOrAnOldTownsLanes",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityInfillKindsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityInfillTests;
	const FFileTable Lanes = InfillFiles(TEXT("organic(Spacing = 25m, Class = Passage)"));
	const FDreamCityCompiledCity Organic = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Lanes));
	TestFalse(TEXT("an old town's lanes are an infill"), Organic.HasErrors());
	TestTrue(TEXT("laid"), !EdgesOf(DreamCity::Project::BuildCity(Organic).Layout, TEXT("Passage")).IsEmpty());

	const FFileTable Patches = InfillFiles(TEXT("patchwork(Spacing = 30m, Class = Passage)"));
	const FDreamCityCompiledCity Patchwork = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Patches));
	TestTrue(TEXT("a patchwork is not"), Patchwork.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error && Diagnostic.Message.Contains(TEXT("Infill is grid(...), organic(...), loop(...) or none"));
	}));
	return true;
}

#endif
