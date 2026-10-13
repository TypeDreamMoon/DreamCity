// Copyright DreamMoon. All Rights Reserved.

// The walls lots share, on a small city built from text: both lots of a wall carry one identity and one seed, two walls
// never carry the same seed, and the city's seed moves every wall's seed and leaves the walls where they are.

#include "DreamCityProject.h"
#include "DreamCityRandom.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPartySeedTests
{
	/** Each shared wall of a built city, by identity, with the seed its lots draw it from. */
	using FWallSeeds = TMap<FDreamCityId, uint64>;

	/** The town of Small.dct, every district built against its neighbours, with the seed given. */
	bool BuildTown(FAutomationTestBase& Test, const int32 Seed, FDreamCityBuiltCity& OutBuilt)
	{
		using namespace DreamCityTests;
		FFileTable Files = SmallFiles();
		Files.Texts[TEXT("Cities/Small.dct")] = FString(SmallCity).Replace(TEXT("Height  = 9m .. 15m;"), TEXT("Height  = 10m;\n        Party = Shared;"))
			.Replace(TEXT("Seed = 3"), *FString::Printf(TEXT("Seed = %d"), Seed));
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), SmallSources(Files));
		if (!Test.TestFalse(TEXT("the shared-wall city compiles"), City.HasErrors()))
		{
			return false;
		}
		OutBuilt = DreamCity::Project::BuildCity(City);
		return true;
	}

	/** The seed of every wall; the walls on one lot only, a lot's side that does not match the other's, and any wall
	 *  whose two sides disagree are errors. */
	FWallSeeds WallsOf(FAutomationTestBase& Test, const FDreamCityBuiltCity& Built, const TCHAR* Context)
	{
		FWallSeeds Walls;
		for (const FDreamCityLot& Lot : Built.Layout.Lots)
		{
			for (const FDreamCityLotEdge& Edge : Lot.Edges)
			{
				if (Edge.Category != EDreamCityEdgeCategory::Party)
				{
					continue;
				}
				if (!Test.TestTrue(FString::Printf(TEXT("%s: a shared edge names its wall"), Context), Edge.Party.IsValid()))
				{
					continue;
				}
				const int32 OtherIndex = Built.Layout.FindLot(Edge.Neighbor);
				if (!Test.TestTrue(FString::Printf(TEXT("%s: the lot across a wall is there"), Context), OtherIndex != INDEX_NONE))
				{
					continue;
				}
				const FDreamCityLot& Other = Built.Layout.Lots[OtherIndex];
				const FDreamCityLotEdge* Back = Other.Edges.FindByPredicate([&Edge](const FDreamCityLotEdge& Candidate) { return Candidate.Party == Edge.Party; });
				if (!Test.TestNotNull(FString::Printf(TEXT("%s: a wall is on both lots"), Context), Back))
				{
					continue;
				}
				Test.TestEqual(FString::Printf(TEXT("%s: the other side faces this lot"), Context), Back->Neighbor, Lot.Id);
				Test.TestEqual(FString::Printf(TEXT("%s: both sides carry the wall's seed"), Context), Back->PartySeed, Edge.PartySeed);
				Test.TestTrue(FString::Printf(TEXT("%s: one of the two builds the wall"), Context), Back->bOwnsParty != Edge.bOwnsParty);
				Test.TestNotEqual(FString::Printf(TEXT("%s: a wall has a seed"), Context), Edge.PartySeed, static_cast<uint64>(0));
				Test.TestEqual(FString::Printf(TEXT("%s: it is drawn from the city's seed and the wall"), Context), Edge.PartySeed, DreamCity::SeedFor(Built.Layout.SeedRoot, Edge.Party));
				Walls.Add(Edge.Party, Edge.PartySeed);
			}
		}
		return Walls;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPartySeedsTest, "DreamCity.City.PartyWalls.EachSharedWallHasItsOwnSeedBothLotsAgreeOn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPartySeedsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPartySeedTests;
	FDreamCityBuiltCity Built;
	FDreamCityBuiltCity Reseeded;
	if (!BuildTown(*this, 3, Built) || !BuildTown(*this, 4, Reseeded))
	{
		return false;
	}

	const FWallSeeds Walls = WallsOf(*this, Built, TEXT("seed 3"));
	if (!TestTrue(FString::Printf(TEXT("the town shares walls (%d)"), Walls.Num()), Walls.Num() > 20))
	{
		return false;
	}
	TSet<uint64> Seeds;
	for (const TPair<FDreamCityId, uint64>& Wall : Walls)
	{
		Seeds.Add(Wall.Value);
	}
	TestEqual(TEXT("no two walls draw from one seed"), Seeds.Num(), Walls.Num());

	// Another seed for the city: the same walls, drawn from other seeds.
	const FWallSeeds OtherWalls = WallsOf(*this, Reseeded, TEXT("seed 4"));
	TestNotEqual(TEXT("the cities are of different seeds"), Built.Layout.SeedRoot, Reseeded.Layout.SeedRoot);
	TestEqual(TEXT("the same number of walls"), OtherWalls.Num(), Walls.Num());
	int32 Moved = 0;
	int32 Missing = 0;
	for (const TPair<FDreamCityId, uint64>& Wall : Walls)
	{
		const uint64* Other = OtherWalls.Find(Wall.Key);
		Missing += Other ? 0 : 1;
		Moved += Other && *Other != Wall.Value ? 1 : 0;
	}
	TestEqual(TEXT("every wall keeps its identity"), Missing, 0);
	TestEqual(TEXT("and none keeps its seed"), Moved, Walls.Num());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
