// Copyright DreamMoon. All Rights Reserved.

// A city built again with a layout cache takes the networks and layouts it made from the same roads and settings, and
// comes out the same to the bit as built afresh: unchanged, nothing is made again; with a road moved, removed and put back,
// or its class widened, everything is, and still comes out as built afresh; with only a rule changed, the roads are the
// same and so is everything made from them. A road moved on one level fuses only that level again.

#include "DreamCityCity.h"
#include "DreamCityLayout.h"
#include "DreamCityLayoutCache.h"
#include "DreamCityLots.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityLayoutBytes.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLayoutCacheTests
{
	/** The disk, but one file with a piece of its text changed. */
	class FNudged final : public IDreamCityTextFiles
	{
	public:
		FString File;
		FString From;
		FString To;

		virtual bool Read(const FString& Path, FString& OutText) const override
		{
			if (!FFileHelper::LoadFileToString(OutText, *Path))
			{
				return false;
			}
			if (!From.IsEmpty() && FPaths::IsSamePath(Path, File))
			{
				OutText.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
			}
			return true;
		}
	};

	FDreamCityCompiledCity Compiled(FAutomationTestBase& Test, const FString& File, const FString& From = FString(), const FString& To = FString())
	{
		FNudged Nudged;
		Nudged.File = File;
		Nudged.From = From;
		Nudged.To = To;
		FDreamCityProjectSources Sources;
		Sources.Files = &Nudged;
		Sources.Meshes = &DreamCity::Project::AssetMeshes();
		FString Text;
		Test.TestTrue(TEXT("the nudge is in the city's text"), From.IsEmpty() || (FFileHelper::LoadFileToString(Text, *File) && Text.Contains(From, ESearchCase::CaseSensitive)));
		return DreamCity::Project::CompileCity(File, Sources);
	}

	/** What a city's builds keep for the next. */
	struct FCaches
	{
		FDreamCityLotCache Lots;
		FDreamCityLayoutCache Layout;
	};

	FDreamCityLayout Build(const FDreamCityDefinition& Definition, FCaches* Caches = nullptr)
	{
		return Caches ? DreamCity::BuildCity(Definition, nullptr, nullptr, nullptr, &Caches->Lots, &Caches->Layout) : DreamCity::BuildCity(Definition);
	}

	void CheckSame(FAutomationTestBase& Test, const FString& What, const FDreamCityLayout& Got, const FDreamCityLayout& Want)
	{
		const uint64 GotHash = DreamCityTests::LayoutHash(Got);
		const uint64 WantHash = DreamCityTests::LayoutHash(Want);
		Test.TestTrue(FString::Printf(TEXT("%s: the same to the bit (%016llx, %016llx)"), *What, GotHash, WantHash), GotHash == WantHash);
	}

	struct FCity
	{
		const TCHAR* Package;
		const TCHAR* From;
		const TCHAR* To;
	};

	const FCity Cities[] = { FCity{ TEXT("@dreamcity/cities/Island"), TEXT("(235.3m, 27.7m)"), TEXT("(235.3m, 31.7m)") },
		FCity{ TEXT("@dreamcity/cities/Medieval"), TEXT("(190m, -25m)"), TEXT("(190m, -21m)") } };
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutCacheTest, "DreamCity.City.LayoutCache.ACityBuiltAgainTakesWhatItCanAndComesOutTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutCacheTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLayoutCacheTests;
	for (const FCity& Case : Cities)
	{
		const FString Name = Case.Package;
		const FString File = DreamCity::Project::ResolveCity(Case.Package);
		const FDreamCityDefinition Before = Compiled(*this, File).Definition;
		FCaches Caches;
		const FDreamCityLayout Fresh = Build(Before);

		Build(Before, &Caches);
		TestTrue(*FString::Printf(TEXT("%s: the first build lays the city out"), *Name), Caches.Layout.LayoutsMade > 0 && Caches.Layout.NetworksMade > 0);

		// (a) Built again unchanged: no network and no layout is made again.
		CheckSame(*this, Name + TEXT(" unchanged"), Build(Before, &Caches), Fresh);
		TestEqual(*FString::Printf(TEXT("%s: unchanged, no network is fused again"), *Name), Caches.Layout.NetworksMade, 0);
		TestEqual(*FString::Printf(TEXT("%s: unchanged, no layout is made again"), *Name), Caches.Layout.LayoutsMade, 0);
		TestTrue(*FString::Printf(TEXT("%s: unchanged, the layouts are taken"), *Name), Caches.Layout.LayoutsKept > 0);

		// (b) A point of a road moved: everything is made again, and the city is what it is built afresh.
		const FDreamCityDefinition Moved = Compiled(*this, File, Case.From, Case.To).Definition;
		const FDreamCityLayout MovedFresh = Build(Moved);
		CheckSame(*this, Name + TEXT(" moved"), Build(Moved, &Caches), MovedFresh);
		TestTrue(*FString::Printf(TEXT("%s: moved, the layouts are made again"), *Name), Caches.Layout.LayoutsMade > 0);
		TestTrue(*FString::Printf(TEXT("%s: and the move changed the city"), *Name), DreamCityTests::LayoutHash(MovedFresh) != DreamCityTests::LayoutHash(Fresh));

		// (c) A road taken out and put back.
		FDreamCityDefinition Without = Before;
		const int32 Road = Without.Roads.IndexOfByPredicate([](const FDreamCityRoad& Item) { return Item.Kind == EDreamCityRoadKind::Road && !Item.ParentEdge.IsValid(); });
		if (TestTrue(*FString::Printf(TEXT("%s: has a road to take out"), *Name), Road != INDEX_NONE))
		{
			Without.Roads.RemoveAt(Road);
			CheckSame(*this, Name + TEXT(" without a road"), Build(Without, &Caches), Build(Without));
			CheckSame(*this, Name + TEXT(" with the road put back"), Build(Before, &Caches), Fresh);
			CheckSame(*this, Name + TEXT(" with the road put back again"), Build(Before, &Caches), Fresh);
			TestEqual(*FString::Printf(TEXT("%s: put back and built again, nothing is made again"), *Name), Caches.Layout.LayoutsMade, 0);
		}

		// (d) What a road class gives its roads changed: its width, then how round its corners are, then a step of the
		// pipeline.
		if (TestFalse(*FString::Printf(TEXT("%s: has a road class"), *Name), Before.Classes.IsEmpty()))
		{
			FDreamCityDefinition Wider = Before;
			Wider.Classes[0].Width += 200.0;
			const FDreamCityLayout WiderFresh = Build(Wider);
			CheckSame(*this, Name + TEXT(" with a wider class"), Build(Wider, &Caches), WiderFresh);
			TestTrue(*FString::Printf(TEXT("%s: wider, the layouts are made again"), *Name), Caches.Layout.LayoutsMade > 0);
			TestTrue(*FString::Printf(TEXT("%s: and the width changed the city"), *Name), DreamCityTests::LayoutHash(WiderFresh) != DreamCityTests::LayoutHash(Fresh));

			FDreamCityDefinition Rounder = Before;
			Rounder.Classes[0].Street.CornerRadius += 300.0;
			CheckSame(*this, Name + TEXT(" with rounder corners"), Build(Rounder, &Caches), Build(Rounder));
			TestTrue(*FString::Printf(TEXT("%s: rounder, the layouts are made again"), *Name), Caches.Layout.LayoutsMade > 0);
		}
		FDreamCityDefinition Piped = Before;
		for (FDreamCityPipelineStep& Step : Piped.Pipeline.Steps)
		{
			Step.MinAngle += 0.01;
			Step.MinSpacing += 100.0;
			Step.MinLength += 100.0;
		}
		CheckSame(*this, Name + TEXT(" with a step changed"), Build(Piped, &Caches), Build(Piped));
		TestTrue(*FString::Printf(TEXT("%s: a step changed, the layouts are made again"), *Name), Piped.Pipeline.Steps.IsEmpty() || Caches.Layout.LayoutsMade > 0);

		// (e) A rule changed that leaves the roads alone: the network and the layouts are as they were, the lots are not.
		Build(Before, &Caches);
		FDreamCityDefinition Ruled = Before;
		for (FDreamCityDistrictRules& District : Ruled.Districts)
		{
			District.Lots.FrontageMin += 100.0;
			District.Lots.FrontageMax += 100.0;
		}
		const FDreamCityLayout RuledFresh = Build(Ruled);
		CheckSame(*this, Name + TEXT(" with a rule changed"), Build(Ruled, &Caches), RuledFresh);
		TestEqual(*FString::Printf(TEXT("%s: a rule changed, no network is fused again"), *Name), Caches.Layout.NetworksMade, 0);
		TestEqual(*FString::Printf(TEXT("%s: a rule changed, no layout is made again"), *Name), Caches.Layout.LayoutsMade, 0);
		TestTrue(*FString::Printf(TEXT("%s: and the rule changed the city"), *Name), DreamCityTests::LayoutHash(RuledFresh) != DreamCityTests::LayoutHash(Fresh));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutCacheLevelsTest, "DreamCity.City.LayoutCache.ARoadMovedFusesOnlyItsOwnLevelAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutCacheLevelsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLayoutCacheTests;
	// Streets on the ground, a road raised over them and one sunken under them.
	DreamCityTests::FFileTable Files;
	Files.Texts.Add(TEXT("Cities/Levels.dct"), TEXT(R"DCT(city Levels(Seed = 5)
{
    Boundary = rect(Size = (400m, 400m), Center = (0m, 0m));
    network {
        Main  = line((-190m, 0m), (190m, 0m), Class = Street);
        Cross = line((0m, -190m), (0m, 190m), Class = Street);
        High  = line((-190m, 50m, 8m), (190m, 60m, 8m), Class = Raised, Level = 1);
        Low   = line((-190m, -50m, -8m), (190m, -50m, -8m), Class = Sunk, Level = -1);
        class Street { Width = 10m; Sidewalk = 2m; }
        class Raised { Width = 10m; Sidewalk = 0m; }
        class Sunk   { Width = 8m; Sidewalk = 0m; }
    }
    district Town {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT"));
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Levels.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	FCaches Caches;
	Build(City.Definition, &Caches);
	TestTrue(TEXT("the first build fuses every level"), Caches.Layout.Levels.LevelsMade >= 3);

	// The raised road moved: the network is fused again, the ground and the sunken level taken as they were.
	FDreamCityDefinition Moved = City.Definition;
	FDreamCityRoad* High = Moved.Roads.FindByPredicate([](const FDreamCityRoad& Road) { return Road.Layer == 1; });
	if (!TestNotNull(TEXT("the raised road"), High))
	{
		return false;
	}
	High->Points.Last().Y += 2000.0;
	CheckSame(*this, TEXT("the raised road moved"), Build(Moved, &Caches), Build(Moved));
	TestTrue(TEXT("the network is fused again"), Caches.Layout.NetworksMade > 0);
	TestTrue(FString::Printf(TEXT("only the raised level is fused again (%d made, %d taken)"), Caches.Layout.Levels.LevelsMade, Caches.Layout.Levels.LevelsKept),
		Caches.Layout.Levels.LevelsKept >= 2 && Caches.Layout.Levels.LevelsKept >= 2 * Caches.Layout.Levels.LevelsMade);

	// Built again unchanged, the networks are taken whole, and the levels kept for the next move.
	Build(Moved, &Caches);
	TestEqual(TEXT("unchanged, no network is fused again"), Caches.Layout.NetworksMade, 0);
	TestTrue(TEXT("and the levels are still kept"), Caches.Layout.Levels.Num() >= 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutCacheBuildingsTest, "DreamCity.City.LayoutCache.TheBuildingsGrownOnACityBuiltAgainAreTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutCacheBuildingsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLayoutCacheTests;
	for (const FCity& Case : Cities)
	{
		const FString Name = Case.Package;
		const FString File = DreamCity::Project::ResolveCity(Case.Package);
		FDreamCityBuildCache Cache;
		for (const bool bMoved : { false, false, true, false })
		{
			const FDreamCityCompiledCity City = Compiled(*this, File, bMoved ? Case.From : FString(), bMoved ? Case.To : FString());
			const FDreamCityBuiltCity Cached = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Cache);
			const FDreamCityBuiltCity Fresh = DreamCity::Project::BuildCity(City);
			const FString What = FString::Printf(TEXT("%s%s"), *Name, bMoved ? TEXT(" with a point moved") : TEXT(""));
			CheckSame(*this, What, Cached.Layout, Fresh.Layout);
			const uint64 CachedBuildings = DreamCityTests::BuildingsHash(Cached);
			const uint64 FreshBuildings = DreamCityTests::BuildingsHash(Fresh);
			TestTrue(*FString::Printf(TEXT("%s: its buildings and streets are the same to the bit (%016llx, %016llx)"), *What, CachedBuildings, FreshBuildings), CachedBuildings == FreshBuildings);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutCacheLeakTest, "DreamCity.City.LayoutCache.EntriesDoNotLeakBetweenCities",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutCacheLeakTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLayoutCacheTests;
	const FDreamCityDefinition Island = Compiled(*this, DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Island"))).Definition;
	const FDreamCityDefinition Medieval = Compiled(*this, DreamCity::Project::ResolveCity(TEXT("@dreamcity/cities/Medieval"))).Definition;

	// One cache for the island, then the town; and one for the town alone.
	FCaches Shared;
	Build(Island, &Shared);
	const int32 OfIsland = Shared.Layout.Num();
	TestTrue(TEXT("the island's build kept something"), OfIsland > 0);
	const FDreamCityLayout Town = Build(Medieval, &Shared);
	FCaches Alone;
	const FDreamCityLayout TownAlone = Build(Medieval, &Alone);
	CheckSame(*this, TEXT("the town after the island"), Town, TownAlone);
	CheckSame(*this, TEXT("the town after the island, fresh"), Town, Build(Medieval));
	TestEqual(TEXT("nothing of the island stays in the cache once the town is built"), Shared.Layout.Num(), Alone.Layout.Num());
	TestEqual(TEXT("and none of the island's lots"), Shared.Lots.Blocks.Num(), Alone.Lots.Blocks.Num());

	// And the island again: nothing of it was kept, so it is all made.
	const FDreamCityLayout Again = Build(Island, &Shared);
	CheckSame(*this, TEXT("the island after the town"), Again, Build(Island));
	TestEqual(TEXT("nothing of the town was an island's"), Shared.Layout.LayoutsKept, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLayoutCacheKeyTest, "DreamCity.City.LayoutCache.EverythingALayoutReadsIsInItsKey",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLayoutCacheKeyTest::RunTest(const FString& Parameters)
{
	// A road that gains a property the keys do not write would be taken for one without it.
	int32 Properties = 0;
	for (TFieldIterator<FProperty> It(FDreamCityRoad::StaticStruct()); It; ++It)
	{
		++Properties;
	}
	TestEqual(TEXT("every property of a road is written in the keys"), Properties, FDreamCityLayoutCache::KeyedRoadProperties);

	FDreamCityRoad Road;
	Road.Source = FGuid(1, 2, 3, 4);
	Road.Points = { FVector(0, 0, 0), FVector(1000, 0, 0) };
	Road.Class = TEXT("Road");
	FDreamCityLayoutInput Input;
	Input.Roads = { Road };
	Input.Pipeline.Steps.AddDefaulted();
	FDreamCityStreetClass Class;
	Input.Streets.Classes.Add(TEXT("Road"), Class);
	const TArray<uint8> Plain = FDreamCityLayoutCache::LayoutKey(Input);
	TestTrue(TEXT("the same input has the same key"), Plain == FDreamCityLayoutCache::LayoutKey(Input));

	const auto Differs = [this, &Input, &Plain](const TCHAR* What, const TFunctionRef<void(FDreamCityLayoutInput&)> Change)
	{
		FDreamCityLayoutInput Changed = Input;
		Change(Changed);
		TestTrue(*FString::Printf(TEXT("a changed %s changes the key"), What), FDreamCityLayoutCache::LayoutKey(Changed) != Plain);
	};
	Differs(TEXT("road source"), [](FDreamCityLayoutInput& In) { In.Roads[0].Source = FGuid(5, 6, 7, 8); });
	Differs(TEXT("road parent edge"), [](FDreamCityLayoutInput& In) { In.Roads[0].ParentEdge = FDreamCityId(EDreamCityIdKind::Edge, 7); });
	Differs(TEXT("road parent recipe"), [](FDreamCityLayoutInput& In) { In.Roads[0].ParentRecipe = TEXT("recipe"); });
	Differs(TEXT("road point"), [](FDreamCityLayoutInput& In) { In.Roads[0].Points[1].Y += 1.0; });
	Differs(TEXT("road point count"), [](FDreamCityLayoutInput& In) { In.Roads[0].Points.Add(FVector(2000, 0, 0)); });
	Differs(TEXT("road closed"), [](FDreamCityLayoutInput& In) { In.Roads[0].bClosed = true; });
	Differs(TEXT("road class"), [](FDreamCityLayoutInput& In) { In.Roads[0].Class = TEXT("Lane"); });
	Differs(TEXT("road width"), [](FDreamCityLayoutInput& In) { In.Roads[0].Width += 1.0; });
	Differs(TEXT("road sidewalk"), [](FDreamCityLayoutInput& In) { In.Roads[0].Sidewalk += 1.0; });
	Differs(TEXT("road own width"), [](FDreamCityLayoutInput& In) { In.Roads[0].bOwnWidth = true; });
	Differs(TEXT("road own sidewalk"), [](FDreamCityLayoutInput& In) { In.Roads[0].bOwnSidewalk = true; });
	Differs(TEXT("road forward lanes"), [](FDreamCityLayoutInput& In) { In.Roads[0].ForwardLanes = 2; });
	Differs(TEXT("road backward lanes"), [](FDreamCityLayoutInput& In) { In.Roads[0].BackwardLanes = 2; });
	Differs(TEXT("road median"), [](FDreamCityLayoutInput& In) { In.Roads[0].Median = 100.0; });
	Differs(TEXT("road layer"), [](FDreamCityLayoutInput& In) { In.Roads[0].Layer = 1; });
	Differs(TEXT("road kind"), [](FDreamCityLayoutInput& In) { In.Roads[0].Kind = EDreamCityRoadKind::Boundary; });
	Differs(TEXT("road roundabout"), [](FDreamCityLayoutInput& In) { In.Roads[0].bRoundabout = true; });
	Differs(TEXT("road held"), [](FDreamCityLayoutInput& In) { In.Roads[0].bHeld = true; });
	Differs(TEXT("road count"), [](FDreamCityLayoutInput& In)
	{
		const FDreamCityRoad Twin = In.Roads[0];
		In.Roads.Add(Twin);
	});
	Differs(TEXT("fuse tolerance"), [](FDreamCityLayoutInput& In) { In.FuseTolerance += 1.0; });
	Differs(TEXT("recipe recording"), [](FDreamCityLayoutInput& In) { In.bRecordRecipes = true; });
	Differs(TEXT("street shaping"), [](FDreamCityLayoutInput& In) { In.bShapeStreets = false; });
	Differs(TEXT("junction merging"), [](FDreamCityLayoutInput& In) { In.bMergeJunctions = false; });
	// The junctions a hand moved (DreamCityRoadEdits.h), moved once the roads are fused: each of what an edit says, from an input
	// that moves one.
	Differs(TEXT("junction moved"), [](FDreamCityLayoutInput& In) { In.Edits.Junctions.AddDefaulted(); });
	FDreamCityLayoutInput Edited = Input;
	Edited.Edits.Junctions.AddDefaulted();
	const TArray<uint8> WithJunction = FDreamCityLayoutCache::LayoutKey(Edited);
	const auto DiffersEdited = [this, &Edited, &WithJunction](const TCHAR* What, const TFunctionRef<void(FDreamCityLayoutInput&)> Change)
	{
		FDreamCityLayoutInput Changed = Edited;
		Change(Changed);
		TestTrue(*FString::Printf(TEXT("a changed %s changes the key"), What), FDreamCityLayoutCache::LayoutKey(Changed) != WithJunction);
	};
	DiffersEdited(TEXT("moved junction's node"), [](FDreamCityLayoutInput& In) { In.Edits.Junctions[0].Node = FDreamCityId(EDreamCityIdKind::Node, 3); });
	DiffersEdited(TEXT("moved junction's place"), [](FDreamCityLayoutInput& In) { In.Edits.Junctions[0].Near.X += 1.0; });
	DiffersEdited(TEXT("moved junction's move"), [](FDreamCityLayoutInput& In) { In.Edits.Junctions[0].By.Y += 1.0; });
	DiffersEdited(TEXT("moved junction's line"), [](FDreamCityLayoutInput& In) { In.Edits.Junctions[0].Position.Line += 1; });
	DiffersEdited(TEXT("how near an edit follows"), [](FDreamCityLayoutInput& In) { In.Edits.FollowNear += 1.0; });
	DiffersEdited(TEXT("how nearly an edit follows"), [](FDreamCityLayoutInput& In) { In.Edits.FollowTurn += 0.01; });
	Differs(TEXT("traffic side"), [](FDreamCityLayoutInput& In) { In.Streets.bKeepRight = false; });
	Differs(TEXT("class forward lanes"), [](FDreamCityLayoutInput& In) { In.Streets.Classes.FindChecked(TEXT("Road")).ForwardLanes += 1; });
	Differs(TEXT("class backward lanes"), [](FDreamCityLayoutInput& In) { In.Streets.Classes.FindChecked(TEXT("Road")).BackwardLanes += 1; });
	Differs(TEXT("class median"), [](FDreamCityLayoutInput& In) { In.Streets.Classes.FindChecked(TEXT("Road")).Median += 1.0; });
	Differs(TEXT("class corner radius"), [](FDreamCityLayoutInput& In) { In.Streets.Classes.FindChecked(TEXT("Road")).CornerRadius += 1.0; });
	Differs(TEXT("class crossing depth"), [](FDreamCityLayoutInput& In) { In.Streets.Classes.FindChecked(TEXT("Road")).CrossingDepth += 1.0; });
	Differs(TEXT("class rank"), [](FDreamCityLayoutInput& In) { In.Streets.Classes.FindChecked(TEXT("Road")).Rank += 1; });
	Differs(TEXT("class name"), [](FDreamCityLayoutInput& In)
	{
		const FDreamCityStreetClass Moved = In.Streets.Classes.FindChecked(TEXT("Road"));
		In.Streets.Classes.Reset();
		In.Streets.Classes.Add(TEXT("Lane"), Moved);
	});
	Differs(TEXT("default class"), [](FDreamCityLayoutInput& In) { In.Streets.Default.Rank += 1; });
	Differs(TEXT("step count"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps.AddDefaulted(); });
	Differs(TEXT("step operator"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].Op = EDreamCityPipelineOp::Thin; });
	Differs(TEXT("step minimum angle"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].MinAngle += 0.1; });
	Differs(TEXT("step reach"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].Reach += 1.0; });
	Differs(TEXT("step minimum length"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].MinLength += 1.0; });
	Differs(TEXT("step recursion"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].bRecursive = !In.Pipeline.Steps[0].bRecursive; });
	Differs(TEXT("step kept classes"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].Keep.Add(TEXT("Road")); });
	Differs(TEXT("step maximum turn"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].MaxTurn += 0.1; });
	Differs(TEXT("step damping"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].Damping += 0.1; });
	Differs(TEXT("step iterations"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].Iterations += 1; });
	Differs(TEXT("step strength"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].Strength += 0.1; });
	Differs(TEXT("step minimum spacing"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].MinSpacing += 1.0; });
	Differs(TEXT("step told hand"), [](FDreamCityLayoutInput& In) { In.Pipeline.Steps[0].bHand = !In.Pipeline.Steps[0].bHand; });

	// What a layout does not read is not in the key: the city, its seed and its lot rules only matter once the blocks are cut.
	FDreamCityLayoutInput Elsewhere = Input;
	Elsewhere.City = TEXT("Elsewhere");
	Elsewhere.Seed = 99;
	Elsewhere.Lots.FrontageMin += 100.0;
	TestTrue(TEXT("a city, a seed and lot rules the streets do not read are not in the key"), FDreamCityLayoutCache::LayoutKey(Elsewhere) == Plain);
	return true;
}

#endif
