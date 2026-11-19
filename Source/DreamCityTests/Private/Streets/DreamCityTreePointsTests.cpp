// Copyright DreamMoon. All Rights Reserved.

// Where a city's trees stand, as the bake marks them for their leaves to fall from (DreamCity::PointTags::Tree): a point at
// the root of every piece a slot tagged "tree" draws, of its kind, with its crown's width and height.

#include "DreamCityCity.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityWeather.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTreePointsTests
{
	/** The library's street tree -- its slot tagged "tree" -- and bollard, its slot tagged otherwise, as its street kit has them. */
	const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Street"
{
    Tree    { Mesh = "/DreamCity/Kits/Street/SM_Tree"; Size = (400cm, 400cm, 760cm); Pivot = (200cm, 200cm, 0); Up = Y; Tags = "tree"; }
    Bollard { Mesh = "/DreamCity/Kits/Street/SM_Bollard"; Size = (24cm, 24cm, 100cm); Pivot = (12cm, 12cm, 0); Up = Y; Tags = "bollard"; }
}
)DCK");

	/** A tree on each sidewalk and a bollard beside it. */
	const TCHAR* const Profiles = TEXT(R"DCG(profile Treed(Kit = "@dreamcity/kits/Street")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> point("road")
    Walk(Size = road.sidewalk) -> Tree Bollard
    Tree -> mesh(Kit.Tree, Fit = Center, Place = 0.3)
    Bollard -> mesh(Kit.Bollard, Fit = Center, Place = 0.7)
}
)DCG");
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTreePointsTest, "DreamCity.Streets.Trees.TheBakeMarksWhereEachTreeStands",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTreePointsTest::RunTest(const FString& Parameters)
{
	// Its kind: the first of a slot's tags that names one of the library's, else Deciduous.
	using DreamCity::Season::KindOf;
	TestTrue(TEXT("a tree of no kind said Deciduous"), KindOf(TArray<FString>{ TEXT("tree") }) == FName(TEXT("Deciduous")));
	TestTrue(TEXT("its kind by name, as names are compared"), KindOf(TArray<FString>{ TEXT("tree"), TEXT("gold") }) == FName(TEXT("Gold")));
	TestTrue(TEXT("by the library's own spelling"), KindOf(TArray<FString>{ TEXT("evergreen"), TEXT("tree") }).ToString() == TEXT("Evergreen"));
	TestTrue(TEXT("a kind it has not, Deciduous"), KindOf(TArray<FString>{ TEXT("tree"), TEXT("Oak") }) == FName(TEXT("Deciduous")));

	DreamCityTests::FFileTable Files = DreamCityTests::DressedFiles();
	FString& Text = Files.Texts[TEXT("Cities/Small.dct")];
	Text = Text.Replace(TEXT("Profile = Walks;"), TEXT("Profile = Treed;"));
	Files.Texts[TEXT("Lib/grammars/Streets.dcg")] = DreamCityTreePointsTests::Profiles;
	Files.Texts[TEXT("Lib/kits/Street.dck")] = DreamCityTreePointsTests::Kit;
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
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
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });

	// The trees laid and the bollards beside them, as pieces.
	TArray<FVector> Trees;
	int32 Bollards = 0;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		for (const FTransform& Placed : Group.Transforms)
		{
			if (Group.Mesh == TEXT("/DreamCity/Kits/Street/SM_Tree"))
			{
				Trees.Add(Placed.GetLocation());
			}
			Bollards += Group.Mesh == TEXT("/DreamCity/Kits/Street/SM_Bollard") ? 1 : 0;
		}
	}
	TArray<const FDreamCityPoint*> Marked;
	for (const FDreamCityPoint& Point : Data->Points)
	{
		if (Point.HasTag(DreamCity::PointTags::Tree))
		{
			Marked.Add(&Point);
		}
	}
	TestTrue(FString::Printf(TEXT("trees laid (%d) and bollards (%d)"), Trees.Num(), Bollards), Trees.Num() > 8 && Bollards > 8);
	TestEqual(TEXT("a point for every tree, none for a bollard"), Marked.Num(), Trees.Num());
	bool bAtRoots = true;
	bool bKinds = true;
	bool bCrowns = true;
	for (const FDreamCityPoint* Point : Marked)
	{
		bAtRoots &= Trees.ContainsByPredicate([Point](const FVector& Root) { return Root.Equals(Point->Location, 0.01); });
		bKinds &= Point->HasTag(TEXT("Deciduous"));
		// The street kit's tree: a crown 4 m across and 7.6 m high, as its slot is.
		bCrowns &= Point->Size.X > 300.0 && Point->Size.X < 600.0 && Point->Size.Y > 600.0 && Point->Size.Y < 900.0;
	}
	TestTrue(TEXT("each at a tree's root"), bAtRoots);
	TestTrue(TEXT("each of its kind, Deciduous, its slot naming none"), bKinds);
	TestTrue(TEXT("each its crown's width and height"), bCrowns);
	TestTrue(TEXT("the city knows to say it lacks them when baked before"), Data->LackingSince(44).Contains(TEXT("where its trees stand, for their leaves to fall from")));
	return true;
}

#endif
