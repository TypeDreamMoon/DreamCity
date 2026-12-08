// Copyright DreamMoon. All Rights Reserved.

// A city baked again through a bake cache takes the lots and junctions whose baking reads what it read before, and comes
// out the same as baked from nothing: the same surfaces, pieces and identities in the same order. Unchanged, every lot
// is taken; with a street nudged only the lots and junctions it reaches are made again; with hands added to it and taken
// away, only the lots they touch; with a grammar, a kit or a mesh changed, the lots that read it; and a cache used for
// one city and then another keeps nothing of the first in the second.

#include "DreamCityBakeCache.h"
#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityDeform.h"
#include "DreamCityLayout.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityCacheFixture.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBakeCacheTests
{
	using namespace DreamCityTests;

	/** Everything a bake wrote of a city, as bytes. */
	TArray<uint8> BytesOf(const UDreamCityData& Data)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		FString City = Data.City;
		Writer << City;
		FDreamCityNetwork Network = Data.Network;
		FDreamCityNetwork::StaticStruct()->SerializeBin(Writer, &Network);
		WriteStructs(Writer, Data.Blocks);
		WriteStructs(Writer, Data.Lots);
		WriteStructs(Writer, Data.Surfaces);
		WriteStructs(Writer, Data.Instances);
		WriteStructs(Writer, Data.StreetPieces);
		WriteStructs(Writer, Data.Detached);
		WriteStructs(Writer, Data.MadePieces);
		WriteStructs(Writer, Data.Expansion.Grammars);
		WriteStructs(Writer, Data.Expansion.Kits);
		WriteStructs(Writer, Data.Expansion.Pieces);
		TArray<FString> Missing = Data.Expansion.MissingMeshes;
		Writer << Missing;
		TArray<FString> Assets;
		for (const FSoftObjectPath& Path : Data.RuntimeAssets)
		{
			Assets.Add(Path.ToString());
		}
		Writer << Assets;
		TMap<FString, FString> Sources = Data.Sources;
		Writer << Sources;
		TArray<FString> LevelPaths = Data.LevelPaths;
		Writer << LevelPaths;
		int32 Errors = Data.Errors;
		int32 Warnings = Data.Warnings;
		FBox Bounds = Data.Bounds;
		Writer << Errors << Warnings << Bounds;
		return Bytes;
	}

	/** A city baked through a cache again and again, each time compared with the same bake from nothing. */
	struct FBakes
	{
		explicit FBakes(FAutomationTestBase& InTest)
			: Test(InTest)
		{
		}

		FAutomationTestBase& Test;
		FDreamCityBuildCache Cache;

		/** What the editor keeps for a city: one asset, baked into again and again. */
		UDreamCityData* Cached = NewObject<UDreamCityData>(GetTransientPackage());

		/** Bakes Built through the cache, and from nothing, and says whether the two are the same to the bit. */
		bool Bake(const FString& What, const FDreamCityCompiledCity& City, const FDreamCityBuiltCity& Built, TFunctionRef<bool(const FString&)> MeshExists, const UDreamCityOverrides* Overrides = nullptr)
		{
			DreamCity::Project::Bake(City, Built, *Cached, MeshExists, Overrides, &Cache);
			UDreamCityData* Plain = NewObject<UDreamCityData>(GetTransientPackage());
			DreamCity::Project::Bake(City, Built, *Plain, MeshExists, Overrides);
			const bool bSame = BytesOf(*Cached) == BytesOf(*Plain);
			Test.TestTrue(FString::Printf(TEXT("%s: baked through the cache, the city is the same to the bit as baked from nothing"), *What), bSame);
			return bSame;
		}

		/** The lots the last bake took from the cache, and made. */
		int32 Kept() const
		{
			return Cache.Baked.LotsKept;
		}

		int32 Made() const
		{
			return Cache.Baked.LotsMade;
		}
	};

	/** The mesh the small town's kit names once its text says so. */
	const TCHAR* const PanelMesh = TEXT("/Game/Kit/SM_Panel");

	FDreamCityCompiledCity CompileSmall(const FFileTable& Files)
	{
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
	}

	/** Lots with a building, in layout order. */
	TArray<int32> BuiltLots(const FDreamCityBuiltCity& Built)
	{
		TArray<int32> Lots;
		for (int32 Index = 0; Index < Built.Buildings.Num(); ++Index)
		{
			if (!Built.Buildings[Index].Instances.IsEmpty())
			{
				Lots.Add(Index);
			}
		}
		return Lots;
	}
}

namespace DreamCityBakeCacheTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBakeCacheLibraryTest, "DreamCity.City.BakeCache.ACityBakedAgainTakesWhatItCanAndComesOutTheSame",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBakeCacheLibraryTest::RunTest(const FString& Parameters)
{
	struct FCase
	{
		const TCHAR* City;
		const TCHAR* From;
		const TCHAR* To;
	};
	for (const FCase& Case : { FCase{ TEXT("@dreamcity/cities/Island"), TEXT("(235.3m, 27.7m)"), TEXT("(235.3m, 31.7m)") },
		FCase{ TEXT("@dreamcity/cities/Medieval"), TEXT("(190m, -25m)"), TEXT("(190m, -21m)") } })
	{
		const FDreamCityCompiledCity Before = CompileLibrary(*this, Case.City);
		const FDreamCityCompiledCity After = CompileLibrary(*this, Case.City, Case.From, Case.To);
		if (!TestFalse(*FString::Printf(TEXT("%s compiles"), Case.City), Before.HasErrors() || After.HasErrors()))
		{
			continue;
		}
		FBakes Bakes(*this);
		const FDreamCityBuiltCity First = DreamCity::Project::BuildCity(Before, nullptr, nullptr, nullptr, false, &Bakes.Cache);
		const int32 Lots = FMath::Min(First.Buildings.Num(), First.Layout.Lots.Num());

		// From nothing every lot and junction is made; unchanged, every one is taken.
		Bakes.Bake(FString::Printf(TEXT("%s, the first time"), Case.City), Before, First, LibraryMeshExists);
		TestEqual(*FString::Printf(TEXT("%s: the first bake makes every lot"), Case.City), Bakes.Made(), Lots);
		TestEqual(*FString::Printf(TEXT("%s: and takes none"), Case.City), Bakes.Kept(), 0);
		const int32 Junctions = Bakes.Cache.Baked.JunctionsMade;
		TestTrue(*FString::Printf(TEXT("%s: it has junctions"), Case.City), Junctions > 0);
		Bakes.Bake(FString::Printf(TEXT("%s, unchanged"), Case.City), Before, First, LibraryMeshExists);
		TestEqual(*FString::Printf(TEXT("%s: unchanged, every lot is taken"), Case.City), Bakes.Kept(), Lots);
		TestEqual(*FString::Printf(TEXT("%s: and none is made again"), Case.City), Bakes.Made(), 0);
		TestEqual(*FString::Printf(TEXT("%s: unchanged, every junction is taken"), Case.City), Bakes.Cache.Baked.JunctionsKept, Junctions);
		TestEqual(*FString::Printf(TEXT("%s: and none is made again"), Case.City), Bakes.Cache.Baked.JunctionsMade, 0);

		// A point of a road moved: the lots and junctions it reaches are made again, the rest taken.
		const FDreamCityBuiltCity Moved = DreamCity::Project::BuildCity(After, nullptr, nullptr, nullptr, false, &Bakes.Cache);
		Bakes.Bake(FString::Printf(TEXT("%s, a point moved"), Case.City), After, Moved, LibraryMeshExists);
		AddInfo(FString::Printf(TEXT("%s with a point moved: %d lots taken, %d made; %d junctions taken, %d made"), Case.City, Bakes.Kept(), Bakes.Made(),
			Bakes.Cache.Baked.JunctionsKept, Bakes.Cache.Baked.JunctionsMade));
		TestTrue(*FString::Printf(TEXT("%s: moved, some lots are taken"), Case.City), Bakes.Kept() > 0);
		TestTrue(*FString::Printf(TEXT("%s: moved, some lots are made again"), Case.City), Bakes.Made() > 0);
		TestTrue(*FString::Printf(TEXT("%s: moved, some junctions are taken"), Case.City), Bakes.Cache.Baked.JunctionsKept > 0);
		TestTrue(*FString::Printf(TEXT("%s: moved, some junctions are made again"), Case.City), Bakes.Cache.Baked.JunctionsMade > 0);

		// And moved back.
		const FDreamCityBuiltCity Back = DreamCity::Project::BuildCity(Before, nullptr, nullptr, nullptr, false, &Bakes.Cache);
		Bakes.Bake(FString::Printf(TEXT("%s, moved back"), Case.City), Before, Back, LibraryMeshExists);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBakeCacheHandsTest, "DreamCity.City.BakeCache.HandsAddedAndTakenAwayMakeOnlyTheLotsTheyTouchAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBakeCacheHandsTest::RunTest(const FString& Parameters)
{
	const FFileTable Files = SmallFiles();
	const FDreamCityCompiledCity City = CompileSmall(Files);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	const auto NoMeshes = [](const FString&) { return false; };
	const auto IsOtherMesh = [](const FString& Mesh) { return Mesh == TEXT("/Game/Kit/SM_Other"); };

	FBakes Bakes(*this);
	const FDreamCityBuiltCity Plain = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Bakes.Cache);
	const int32 Count = FMath::Min(Plain.Buildings.Num(), Plain.Layout.Lots.Num());
	Bakes.Bake(TEXT("no hands"), City, Plain, NoMeshes);
	TestEqual(TEXT("from nothing every lot is made"), Bakes.Made(), Count);
	const TArray<int32> Lots = BuiltLots(Plain);
	if (!TestTrue(TEXT("lots to override"), Lots.Num() >= 4))
	{
		return false;
	}
	const FDreamCityLot& Tall = Plain.Layout.Lots[Lots[0]];
	const FDreamCityLot& Free = Plain.Layout.Lots[Lots[1]];
	const TArray<FDreamCityGrammarInstance>& Pieces = Plain.Buildings[Lots[2]].Instances;
	if (!TestTrue(TEXT("pieces to override"), Pieces.Num() >= 3))
	{
		return false;
	}

	// A lot's height and a lot let go of, a piece hidden, moved and given another mesh.
	UDreamCityOverrides* Overrides = NewObject<UDreamCityOverrides>(GetTransientPackage());
	Overrides->FindOrAddLot(Tall.Id).Values.Add(TEXT("height"), 3000.0);
	Overrides->FindOrAddLot(Free.Id).bDetached = true;
	Overrides->FindOrAddInstance(Pieces[0].Instance).bHidden = true;
	Overrides->FindOrAddInstance(Pieces[1].Instance).Offset = FTransform(FVector(0, 0, 100));
	Overrides->FindOrAddInstance(Pieces[2].Instance).Mesh = TEXT("/Game/Kit/SM_Other");
	const FDreamCityBuiltCity Handed = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides, false, &Bakes.Cache);
	Bakes.Bake(TEXT("hands added"), City, Handed, IsOtherMesh, Overrides);
	TestTrue(TEXT("hands added: the lot let go of is apart"), Bakes.Cached->IsDetached(Free.Id));
	TestEqual(TEXT("hands added: only the lots they touch are made again"), Bakes.Made(), 2);
	TestEqual(TEXT("hands added: the rest are taken"), Bakes.Kept(), Count - 2);

	// The same hands again: nothing to make.
	Bakes.Bake(TEXT("hands unchanged"), City, Handed, IsOtherMesh, Overrides);
	TestEqual(TEXT("hands unchanged: every lot is taken"), Bakes.Kept(), Count);

	// A piece's hands change in the bake alone, the lot's building as it was.
	Overrides->FindOrAddInstance(Pieces[1].Instance).Offset = FTransform(FVector(0, 50, 0));
	Bakes.Bake(TEXT("a piece moved elsewhere"), City, Handed, IsOtherMesh, Overrides);
	TestEqual(TEXT("a piece moved elsewhere: its lot alone is made again"), Bakes.Made(), 1);

	// The hands taken away.
	Overrides->Lots.Reset();
	Overrides->Instances.Reset();
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City, nullptr, nullptr, Overrides, false, &Bakes.Cache);
	Bakes.Bake(TEXT("hands taken away"), City, Again, NoMeshes, Overrides);
	TestFalse(TEXT("hands taken away: no lot is apart"), Bakes.Cached->IsDetached(Free.Id));
	TestEqual(TEXT("hands taken away: only the lots they touched are made again"), Bakes.Made(), 2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBakeCacheSourcesTest, "DreamCity.City.BakeCache.AGrammarAKitOrAMeshChangedMakesTheLotsThatReadItAgain",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBakeCacheSourcesTest::RunTest(const FString& Parameters)
{
	const auto NoMeshes = [](const FString&) { return false; };
	const auto PanelThere = [](const FString& Mesh) { return Mesh == PanelMesh; };
	FFileTable Files = SmallFiles();
	Files.Texts[TEXT("Lib/kits/Box.dck")] = Files.Texts[TEXT("Lib/kits/Box.dck")].Replace(TEXT("Size = (3m, 3m, 20cm);"), *FString::Printf(TEXT("Mesh = \"%s\"; Size = (3m, 3m, 20cm);"), PanelMesh));

	FBakes Bakes(*this);
	FDreamCityCompiledCity City = CompileSmall(Files);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Bakes.Cache);
	const int32 Count = FMath::Min(Built.Buildings.Num(), Built.Layout.Lots.Num());
	const int32 Pieced = BuiltLots(Built).Num();
	Bakes.Bake(TEXT("the first time"), City, Built, NoMeshes);
	Bakes.Bake(TEXT("unchanged"), City, Built, NoMeshes);
	TestEqual(TEXT("unchanged: every lot is taken"), Bakes.Kept(), Count);

	// A mesh that appears: every lot asked about it, and none may be served as it was without it.
	Bakes.Bake(TEXT("the mesh appears"), City, Built, PanelThere);
	TestEqual(TEXT("a mesh appears: every lot that asked about it is made again"), Bakes.Made(), Pieced);
	TestTrue(TEXT("a mesh appears: it is no longer missing"), !Bakes.Cached->Expansion.MissingMeshes.Contains(PanelMesh));
	Bakes.Bake(TEXT("the mesh stays"), City, Built, PanelThere);
	TestEqual(TEXT("a mesh stays: every lot is taken"), Bakes.Kept(), Count);
	Bakes.Bake(TEXT("the mesh goes"), City, Built, NoMeshes);
	TestEqual(TEXT("a mesh goes: every lot that asked about it is made again"), Bakes.Made(), Pieced);
	TestTrue(TEXT("a mesh goes: it is missing again"), Bakes.Cached->Expansion.MissingMeshes.Contains(PanelMesh));

	// A kit changed: its slots are what places the pieces.
	Files.Texts[TEXT("Lib/kits/Box.dck")] = Files.Texts[TEXT("Lib/kits/Box.dck")].Replace(TEXT("Size = (3m, 3m, 20cm);"), TEXT("Size = (2m, 3m, 20cm);"));
	City = CompileSmall(Files);
	Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Bakes.Cache);
	Bakes.Bake(TEXT("a kit changed"), City, Built, NoMeshes);
	TestTrue(TEXT("a kit changed: every lot with pieces is made again"), Bakes.Made() >= Pieced);

	// A grammar changed: the polygons and pieces it makes are others.
	Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Files.Texts[TEXT("Lib/grammars/Box.dcg")].Replace(TEXT("/Game/M_Roof"), TEXT("/Game/M_Slate"));
	City = CompileSmall(Files);
	Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Bakes.Cache);
	Bakes.Bake(TEXT("a grammar changed"), City, Built, NoMeshes);
	TestTrue(TEXT("a grammar changed: every lot with pieces is made again"), Bakes.Made() >= Pieced);
	Bakes.Bake(TEXT("a grammar unchanged"), City, Built, NoMeshes);
	TestEqual(TEXT("and then none"), Bakes.Made(), 0);

	// The ground a slot says its pieces take, which only settling the dressing reads: no lot is made again, as none was by a
	// slot that could not say it -- the fingerprint is the one it was.
	Files.Texts[TEXT("Lib/kits/Box.dck")] = Files.Texts[TEXT("Lib/kits/Box.dck")].Replace(TEXT("Size = (2m, 3m, 20cm);"), TEXT("Size = (2m, 3m, 20cm); Footprint = 1m;"));
	City = CompileSmall(Files);
	if (TestFalse(TEXT("its footprint compiles"), City.HasErrors()))
	{
		Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Bakes.Cache);
		Bakes.Bake(TEXT("a slot's footprint said"), City, Built, NoMeshes);
		TestEqual(TEXT("a slot's footprint said: every lot is taken"), Bakes.Kept(), Count);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBakeCacheBentTest, "DreamCity.City.BakeCache.ALotWithAPieceBentFromItsMeshIsKeptWhileTheMeshIsAsItWas",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBakeCacheBentTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	const FTestBoxMesh Box;
	if (!TestTrue(TEXT("a mesh to bend"), Box.IsValid()))
	{
		return false;
	}
	const auto BoxThere = [&Box](const FString& Mesh) { return Mesh == Box.Path(); };
	const FFileTable Files = DressedFiles();
	const FDreamCityCompiledCity City = CompileSmall(Files);
	if (!TestFalse(TEXT("it compiles"), City.HasErrors()))
	{
		return false;
	}
	FBakes Bakes(*this);
	FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City, nullptr, nullptr, nullptr, false, &Bakes.Cache);
	const int32 Count = FMath::Min(Built.Buildings.Num(), Built.Layout.Lots.Num());
	const TArray<int32> Lots = BuiltLots(Built);
	const FDreamCityDressedStreet* Street = Built.Streets.FindByPredicate([](const FDreamCityDressedStreet& Each) { return !Each.Output.Instances.IsEmpty(); });
	if (!TestTrue(TEXT("a lot and a street with pieces"), !Lots.IsEmpty() && Street != nullptr))
	{
		return false;
	}
	const auto Bend = [&Box](FDreamCityGrammarOutput& Output, const int32 Index)
	{
		// Laid as the grammar lays a piece of a mesh on a bend: its mesh, and in the output's table its curve and the space
		// the curve measures.
		FDreamCityGrammarInstance& Instance = Output.Instances[Index];
		Instance.Slot = NAME_None;
		Instance.Asset = Box.Path();
		Instance.Materials = { TEXT("/Game/Test/M_Bent") };
		Instance.Deform = Output.Deforms.Num();
		FDreamCityGrammarDeform& Deform = Output.Deforms.AddDefaulted_GetRef();
		Deform.Curve = BentCurve();
		Deform.Straight = FTransform(FQuat::Identity, FVector(100.0, 0.0, 0.0), FVector(6.0, 1.0, 1.0));
	};
	const auto Bent = [](const UDreamCityData& Data)
	{
		return Data.Surfaces.ContainsByPredicate([](const FDreamCitySurfaceMesh& Surface) { return Surface.Material == TEXT("/Game/Test/M_Bent"); });
	};
	Bakes.Bake(TEXT("straight"), City, Built, BoxThere);
	TestFalse(TEXT("straight: nothing is bent"), Bent(*Bakes.Cached));

	// A piece of a lot bent along a curve is the triangles of its mesh, which no fingerprint of the lot says: the lot is
	// kept with what the mesh was, taken while the mesh is as it was, and made again once it is not.
	FDreamCityBuiltCity Bending = Built;
	for (int32 Index = 0; Index < 3 && Index < Bending.Buildings[Lots[0]].Instances.Num(); ++Index)
	{
		Bend(Bending.Buildings[Lots[0]], Index);
	}
	Bakes.Bake(TEXT("a lot bent"), City, Bending, BoxThere);
	TestTrue(TEXT("a lot bent: its pieces are surface"), Bent(*Bakes.Cached));
	TestEqual(TEXT("a lot bent: its lot is made again"), Bakes.Made(), 1);
	TestEqual(TEXT("a lot bent: the asset keeps its bent pieces"), Bakes.Cached->MadePieces.Num(), 3);
	Bakes.Bake(TEXT("a lot bent again"), City, Bending, BoxThere);
	TestEqual(TEXT("a lot bent again: nothing is made again"), Bakes.Made(), 0);
	TestEqual(TEXT("a lot bent again: every lot is taken"), Bakes.Kept(), Count);
	TestEqual(TEXT("a lot bent again: its bent pieces with it"), Bakes.Cached->MadePieces.Num(), 3);
	TestEqual(TEXT("a lot bent again: the junctions are taken"), Bakes.Cache.Baked.JunctionsMade, 0);
	Box.Commit();
	Bakes.Bake(TEXT("its mesh edited"), City, Bending, BoxThere);
	TestEqual(TEXT("its mesh edited: its lot is made again"), Bakes.Made(), 1);
	TestEqual(TEXT("its mesh edited: the others are taken"), Bakes.Kept(), Count - 1);

	// And straight again: the lot is kept once it holds nothing bent.
	Bakes.Bake(TEXT("straight again"), City, Built, BoxThere);
	TestFalse(TEXT("straight again: nothing is bent"), Bent(*Bakes.Cached));
	TestEqual(TEXT("straight again: its lot is made again, once"), Bakes.Made(), 1);
	Bakes.Bake(TEXT("straight once more"), City, Built, BoxThere);
	TestEqual(TEXT("straight once more: every lot is taken"), Bakes.Kept(), Count);

	// A piece of a street bent along its road is surface too, which goes in after the lots' and the junctions'.
	FDreamCityBuiltCity Dressed = Built;
	FDreamCityDressedStreet& Road = Dressed.Streets[Built.Streets.IndexOfByPredicate([](const FDreamCityDressedStreet& Each) { return !Each.Output.Instances.IsEmpty(); })];
	Bend(Road.Output, 0);
	Bakes.Bake(TEXT("a street bent"), City, Dressed, BoxThere);
	TestTrue(TEXT("a street bent: its piece is surface"), Bent(*Bakes.Cached));
	TestEqual(TEXT("a street bent: every lot is taken"), Bakes.Kept(), Count);
	TestEqual(TEXT("a street bent: and every junction"), Bakes.Cache.Baked.JunctionsMade, 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBakeCacheLeakTest, "DreamCity.City.BakeCache.ACacheUsedForOneCityLeaksNothingIntoAnother",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBakeCacheLeakTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity Island = CompileLibrary(*this, TEXT("@dreamcity/cities/Island"));
	const FDreamCityCompiledCity Medieval = CompileLibrary(*this, TEXT("@dreamcity/cities/Medieval"));
	if (!TestFalse(TEXT("both compile"), Island.HasErrors() || Medieval.HasErrors()))
	{
		return false;
	}
	FBakes Bakes(*this);
	const FDreamCityBuiltCity IslandBuilt = DreamCity::Project::BuildCity(Island, nullptr, nullptr, nullptr, false, &Bakes.Cache);
	const FDreamCityBuiltCity MedievalBuilt = DreamCity::Project::BuildCity(Medieval, nullptr, nullptr, nullptr, false, &Bakes.Cache);
	Bakes.Bake(TEXT("the island"), Island, IslandBuilt, LibraryMeshExists);
	Bakes.Bake(TEXT("the island again"), Island, IslandBuilt, LibraryMeshExists);
	TestEqual(TEXT("the island again: every lot is taken"), Bakes.Made(), 0);

	// The same asset, another city: nothing of the island is in it.
	Bakes.Bake(TEXT("then the medieval town"), Medieval, MedievalBuilt, LibraryMeshExists);
	TestEqual(TEXT("the medieval town takes no lot of the island"), Bakes.Kept(), 0);
	TestEqual(TEXT("and no junction"), Bakes.Cache.Baked.JunctionsKept, 0);
	TestTrue(TEXT("the island is forgotten"), Bakes.Cache.Baked.Lots.Num() == Bakes.Made());
	Bakes.Bake(TEXT("and the island once more"), Island, IslandBuilt, LibraryMeshExists);
	TestEqual(TEXT("the island once more takes no lot of the medieval town"), Bakes.Kept(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBakeCacheFieldsTest, "DreamCity.City.BakeCache.TheFingerprintCoversEveryFieldTheBakeReads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBakeCacheFieldsTest::RunTest(const FString& Parameters)
{
	// A lot's fingerprint (DreamCityBake.cpp) puts in the fields of a piece, of its curve and of a polygon the bake reads,
	// one by one. A field added to any of them is one more to decide on: put it in the fingerprint if the bake reads it,
	// then count it here.
	const auto CountFields = [](const UScriptStruct* Type)
	{
		int32 Count = 0;
		for (TFieldIterator<FProperty> It(Type); It; ++It)
		{
			++Count;
		}
		return Count;
	};
	TestEqual(TEXT("the fields of a piece the grammar placed"), CountFields(FDreamCityGrammarInstance::StaticStruct()), 18);
	TestEqual(TEXT("the fields of what bends a piece's mesh"), CountFields(FDreamCityGrammarDeform::StaticStruct()), 2);
	TestEqual(TEXT("the fields of the curve a piece is bent along"), CountFields(FDreamCityDeformCurve::StaticStruct()), 3);
	TestEqual(TEXT("the fields of a polygon the grammar made"), CountFields(FDreamCityGrammarPolygon::StaticStruct()), 12);
	return true;
}
}

#endif
