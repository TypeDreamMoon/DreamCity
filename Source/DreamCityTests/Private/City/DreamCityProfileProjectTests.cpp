// Copyright DreamMoon. All Rights Reserved.

// A road class dressed with the profile its city imports: the compile finds the profile and its kit, the build lays it
// along every road of the class, the bake keeps what it placed apart from the lots' pieces, grouped by mesh and
// materials, and a profile no import holds -- or a grammar where a profile belongs, or a profile where a grammar does --
// is an error said where the .dct names it.

#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityProfileProjectTests
{
	using namespace DreamCityTests;

	/** Where Needle first stands in Text, 1-based. */
	void PositionOf(const FString& Text, const TCHAR* Needle, int32& OutLine, int32& OutColumn)
	{
		const int32 At = Text.Find(Needle, ESearchCase::CaseSensitive);
		OutLine = 1;
		int32 LineStart = 0;
		for (int32 Index = 0; Index < At; ++Index)
		{
			if (Text[Index] == TEXT('\n'))
			{
				++OutLine;
				LineStart = Index + 1;
			}
		}
		OutColumn = At - LineStart + 1;
	}

	/** The town, its road class's text Edit replaced in it. */
	FDreamCityCompiledCity CompileWith(const TCHAR* From, const TCHAR* To, FFileTable& Files)
	{
		Files = DressedFiles();
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(From, To);
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	}
}

using namespace DreamCityProfileProjectTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProfileProjectBuildTest, "DreamCity.City.Project.ARoadClassIsDressedWithTheProfileItsCityImports",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProfileProjectBuildTest::RunTest(const FString& Parameters)
{
	const FFileTable Files = DressedFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityGrammarIR* Walks = City.Grammars.Find(TEXT("Walks"));
	TestTrue(TEXT("with the profile it imports"), Walks && Walks->bProfile);
	TestTrue(TEXT("and the profile's kit"), City.Kits.Contains(TEXT("@dreamcity/kits/Street")));

	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	int32 Posts = 0;
	int32 OtherClass = 0;
	int32 Errors = 0;
	TSet<int32> Dressed;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		Dressed.Add(Street.SubEdge);
		OtherClass += Built.Layout.Network.SubEdges[Street.SubEdge].Class == FName(TEXT("Road")) && Street.Profile == FName(TEXT("Walks")) ? 0 : 1;
		Errors += Street.Output.HasErrors() ? 1 : 0;
		for (const FDreamCityGrammarInstance& Instance : Street.Output.Instances)
		{
			Posts += Instance.Slot == FName(TEXT("Post")) ? 1 : 0;
		}
	}
	int32 Roads = 0;
	for (int32 SubEdge = 0; SubEdge < Built.Layout.Network.SubEdges.Num(); ++SubEdge)
	{
		Roads += Built.Layout.Streets.Roads.IsValidIndex(SubEdge) && !Built.Layout.Streets.Roads[SubEdge].Carriageway.IsEmpty() ? 1 : 0;
	}
	TestEqual(TEXT("every road with a surface is dressed"), Dressed.Num(), Roads);
	TestEqual(TEXT("each by its class's profile"), OtherClass, 0);
	TestEqual(TEXT("without errors"), Errors, 0);
	TestTrue(FString::Printf(TEXT("posts stand along them (%d)"), Posts), Posts > 50);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProfileProjectBakeTest, "DreamCity.City.Project.StreetPiecesAreBakedApartByMeshAndMaterials",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProfileProjectBakeTest::RunTest(const FString& Parameters)
{
	const FFileTable Files = DressedFiles();
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage());
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return Mesh == PostMesh; });

	int32 Placed = 0;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		Placed += Street.Output.Instances.Num();
	}
	TestTrue(FString::Printf(TEXT("every post placed is baked (%d)"), Placed), Placed > 0 && Data->StreetPieceCount() == Placed);
	TestFalse(TEXT("none among the lots' pieces"), Data->Instances.ContainsByPredicate([](const FDreamCityInstanceGroup& Group) { return Group.Mesh == PostMesh; }));

	// A group per mesh and materials: the post painted with what each road drew from the palette, its cap as the slot
	// says. Every road draws once, so all its posts are in one group, and the roads between them draw both colours.
	const TSet<FString> Paints = { TEXT("/Game/Street/MI_Green"), TEXT("/Game/Street/MI_Black") };
	TMap<FDreamCityId, int32> GroupOfRoad;
	int32 Mixed = 0;
	int32 NotRoads = 0;
	int32 Outside = 0;
	for (int32 Group = 0; Group < Data->StreetPieces.Num(); ++Group)
	{
		const FDreamCityInstanceGroup& Pieces = Data->StreetPieces[Group];
		TestTrue(FString::Printf(TEXT("group %d is the post, painted and capped (%s)"), Group, *FString::Join(Pieces.Materials, TEXT(", "))), Pieces.Mesh == PostMesh
			&& Pieces.Materials.Num() == 2 && Paints.Contains(Pieces.Materials[0]) && Pieces.Materials[1] == TEXT("/Game/Street/MI_Cap"));
		TestTrue(TEXT("an identity and a road per piece"), Pieces.Instances.Num() == Pieces.Transforms.Num() && Pieces.Lots.Num() == Pieces.Transforms.Num());
		for (int32 Index = 0; Index < Pieces.Lots.Num(); ++Index)
		{
			const FDreamCityId& Road = Pieces.Lots[Index];
			NotRoads += Road.Kind == EDreamCityIdKind::Edge && Data->Network.FindSubEdge(Road) != INDEX_NONE ? 0 : 1;
			Mixed += GroupOfRoad.FindOrAdd(Road, Group) == Group ? 0 : 1;
			Outside += Data->Bounds.IsInsideOrOn(Pieces.Transforms[Index].GetLocation()) ? 0 : 1;
		}
	}
	TestEqual(TEXT("both colours drawn"), Data->StreetPieces.Num(), 2);
	TestEqual(TEXT("each piece under the road it stands on"), NotRoads, 0);
	TestEqual(TEXT("one colour to a road"), Mixed, 0);
	TestEqual(TEXT("within the city's bounds"), Outside, 0);

	// Into cells, apart from the lots' pieces, each in the cell of its origin.
	constexpr double CellSize = 5000.0;
	int32 InCells = 0;
	int32 Misplaced = 0;
	for (const FDreamCityCell& Cell : Data->SplitIntoCells(CellSize))
	{
		Misplaced += Cell.Instances.ContainsByPredicate([](const FDreamCityInstanceGroup& Group) { return Group.Mesh == PostMesh; }) ? 1 : 0;
		for (const FDreamCityInstanceGroup& Group : Cell.StreetPieces)
		{
			for (const FTransform& Transform : Group.Transforms)
			{
				++InCells;
				Misplaced += UDreamCityData::CellOf(Transform.GetLocation(), CellSize) == Cell.Cell ? 0 : 1;
			}
		}
	}
	TestEqual(TEXT("every street piece in a cell"), InCells, Placed);
	TestEqual(TEXT("each where it stands, none among the lots'"), Misplaced, 0);

	// What grows the lots again keeps the grammar and its kit, and leaves out the profile and the kit only it names.
	TestNotNull(TEXT("the grammar is kept to grow the lots"), Data->Expansion.FindGrammar(TEXT("Box")));
	TestNotNull(TEXT("and its kit"), Data->Expansion.FindKit(TEXT("@dreamcity/kits/Box")));
	TestNull(TEXT("the profile is not"), Data->Expansion.FindGrammar(TEXT("Walks")));
	TestNull(TEXT("nor the street kit"), Data->Expansion.FindKit(TEXT("@dreamcity/kits/Street")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityProfileProjectProblemsTest, "DreamCity.City.Project.AProfileTheCityDoesNotHoldIsReportedWhereItIsNamed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityProfileProjectProblemsTest::RunTest(const FString& Parameters)
{
	namespace Codes = DreamCity::DctCodes;
	struct FCase
	{
		const TCHAR* What;
		const TCHAR* From;
		const TCHAR* To;
		const TCHAR* Named;
	};
	const FCase Cases[] = {
		{ TEXT("a profile no import holds"), TEXT("Profile = Walks;"), TEXT("Profile = Nope;"), TEXT("Nope;") },
		{ TEXT("a grammar named as a profile"), TEXT("Profile = Walks;"), TEXT("Profile = Box;"), TEXT("Box;") },
		{ TEXT("a profile whose import is gone"), TEXT("import \"@dreamcity/grammars/Streets.dcg\";"), TEXT(""), TEXT("Walks;") },
	};
	for (const FCase& Case : Cases)
	{
		FFileTable Files;
		const FDreamCityCompiledCity City = CompileWith(Case.From, Case.To, Files);
		int32 Line = 0;
		int32 Column = 0;
		PositionOf(Files.Texts[TEXT("Cities/Small.dct")], Case.Named, Line, Column);
		const FDreamCityDiagnostic* Said = City.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == Codes::ProfileNotFound; });
		if (TestNotNull(FString::Printf(TEXT("%s is DCT2093"), Case.What), Said))
		{
			TestTrue(FString::Printf(TEXT("%s: an error at %d:%d in the .dct (%s)"), Case.What, Line, Column, *Said->ToString()),
				Said->Severity == EDreamCityDiagnosticSeverity::Error && Said->File == TEXT("Cities/Small.dct") && Said->Line == Line && Said->Column == Column);
		}
	}

	// A profile where a district names its grammar.
	FFileTable Files;
	const FDreamCityCompiledCity City = CompileWith(TEXT("Grammar = Box;"), TEXT("Grammar = Walks;"), Files);
	TestTrue(TEXT("a profile named as a district's grammar is an error"), City.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
	{
		return Diagnostic.Code == Codes::ProfileNotFound && Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error;
	}));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
