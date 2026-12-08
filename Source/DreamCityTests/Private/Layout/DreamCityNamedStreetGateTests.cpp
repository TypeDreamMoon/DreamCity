// Copyright DreamMoon. All Rights Reserved.

// Naming the streets changes nothing of the layout: the library's cities and the test town keep every lot, road, node and
// block identity, hashed in order, and every lot's outline to the millimetre -- a lot keeps its identity however it is cut, so
// identities alone do not say it was cut otherwise -- as they were measured before named streets were made. A change that means to move lots or
// roads updates these in the same commit and says why; none updates them to make this pass.

#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityLayoutFixture.h"
#include "Hash/xxhash.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNamedStreetGateTests
{
	struct FHashes
	{
		uint64 Lots = 0;
		uint64 Roads = 0;
		uint64 Nodes = 0;
		uint64 Blocks = 0;
		uint64 Outlines = 0;
	};

	template <typename T, typename F>
	uint64 HashOf(const TArray<T>& Items, F&& IdOf)
	{
		FXxHash64Builder Builder;
		for (const T& Item : Items)
		{
			const FString Id = IdOf(Item).ToString();
			Builder.Update(*Id, Id.Len() * sizeof(TCHAR));
		}
		return Builder.Finalize().Hash;
	}

	/** Every lot's corners, in order, to the millimetre. */
	uint64 OutlinesOf(const TArray<FDreamCityLot>& Lots)
	{
		FXxHash64Builder Builder;
		for (const FDreamCityLot& Lot : Lots)
		{
			for (const FVector2D& Corner : Lot.Polygon)
			{
				const int64 Millimetres[2] = { FMath::RoundToInt64(Corner.X * 10.0), FMath::RoundToInt64(Corner.Y * 10.0) };
				Builder.Update(Millimetres, sizeof(Millimetres));
			}
			const int32 Corners = Lot.Polygon.Num();
			Builder.Update(&Corners, sizeof(Corners));
		}
		return Builder.Finalize().Hash;
	}

	FHashes HashesOf(const FDreamCityLayout& Layout)
	{
		return { HashOf(Layout.Lots, [](const FDreamCityLot& Lot) { return Lot.Id; }),
			HashOf(Layout.Network.ParentEdges, [](const FDreamCityParentEdge& Edge) { return Edge.Id; }),
			HashOf(Layout.Network.Nodes, [](const FDreamCityNode& Node) { return Node.Id; }),
			HashOf(Layout.Blocks, [](const FDreamCityBlock& Block) { return Block.Id; }),
			OutlinesOf(Layout.Lots) };
	}

	struct FCase
	{
		const TCHAR* Name;
		/** As v2 (3921ad68) lays it out. */
		FHashes Was;
	};

	// Measured before streets were named (lots, roads, nodes, blocks, outlines). Island: 315 lots, 48 roads, 90 nodes, 43 blocks; Medieval
	// 1526, 403, 548, 198; Night 124, 13, 25, 15; Wards 142, 15, 31, 24; the test town 170, 13, 63, 33, merged 159 lots.
	// Outlines since a hairline the mesh pinches off a lot goes to a lot beside it -- the island's one and three of the medieval town's
	// four -- each lot that took one and those its boundaries were straightened with after: 2 of the island's lots, 9 of the medieval
	// town's, all in its old town. The medieval town's again since a scrap no lot takes whole is shared among the lots round it.
	// And every city's but Night's and Wards' since a cut between two lots that would land within Notch of a corner of land claimed
	// before is turned onto it: 25 of the island's lots, 257 of the medieval town's, its old town's, cut otherwise; and one of the
	// medieval town's lots named otherwise, 50 m2 to 38 m2 (about -121, -1 m), where a turned cut changes the land the lots of a
	// street cut after it are cut from. Outlines of the island, the medieval town and the test town, merged or not, again since a
	// cut landing sharper than MinCorner is turned to land at it; every lot keeps its name. The island's and Wards' since a block
	// sharing its roads with another is named by its corners rather than where it lies: each such block filled again by its new
	// name, the island's 315 lots 332 now in 48 blocks, Wards' 142 149.
	const FCase Cases[] = {
		{ TEXT("@dreamcity/cities/Island"), { 0x49f513cf73587f54ull, 0x3a653b740e8b6fbcull, 0x5ca4a2a37a7616bcull, 0x97fd5de60161e7a9ull, 0x38c91a2119ffbd25ull } },
		{ TEXT("@dreamcity/cities/Medieval"), { 0xfd3b27d9ed2a88e0ull, 0x3ff74aa353912943ull, 0xc04f9eb77a678d2full, 0x96a1414292cc2e89ull, 0x57a1c89a7c2209e8ull } },
		{ TEXT("@dreamcity/cities/Night"), { 0xbe7e62d20f27f477ull, 0x52435be093e5f495ull, 0xd61b59c96958151aull, 0x670e2d5f23d8f6feull, 0x47ccf06d1d449d3dull } },
		{ TEXT("@dreamcity/cities/Wards"), { 0xa5b9358f408a00afull, 0xc201eb72405f82edull, 0x3bbd3c58dc219805ull, 0xddb4d2d979dfe110ull, 0x34fb3b068ead9312ull } },
		{ TEXT("MixedInput"), { 0x7cd65efbd82b804aull, 0x846305d1906f12fcull, 0x4f45f0df36ff4702ull, 0xeb14e4e02d4275afull, 0x4e23e9b29decd68aull } },
		// The test town again, its inner land merged into the lots round it (Inner = Merge), as most of a city's districts do.
		{ TEXT("MixedInput, Inner = Merge"), { 0xba42b7792bb58de1ull, 0x846305d1906f12fcull, 0x4f45f0df36ff4702ull, 0xeb14e4e02d4275afull, 0x7d27b03a2e8d0d39ull } },
	};
}

namespace DreamCityNamedStreetGateTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamedStreetGateTest, "DreamCity.NamedStreets.ChainingChangesNoIdentityOfTheLayout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamedStreetGateTest::RunTest(const FString& Parameters)
{
	for (const FCase& Case : Cases)
	{
		FDreamCityLayout Layout;
		if (FCString::Strcmp(Case.Name, TEXT("MixedInput")) == 0)
		{
			Layout = DreamCityTests::RunLayout(*this, DreamCityTests::MixedInput());
		}
		else if (FCString::Strcmp(Case.Name, TEXT("MixedInput, Inner = Merge")) == 0)
		{
			FDreamCityLayoutInput Input = DreamCityTests::MixedInput();
			Input.Lots.Inner = EDreamCityInnerLand::Merge;
			Layout = DreamCityTests::RunLayout(*this, Input);
		}
		else
		{
			const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(DreamCity::Project::ResolveCity(Case.Name));
			if (!TestFalse(FString::Printf(TEXT("%s compiles"), Case.Name), City.HasErrors()))
			{
				continue;
			}
			Layout = DreamCity::Project::BuildCity(City).Layout;
		}
		const FHashes Now = HashesOf(Layout);
		AddInfo(FString::Printf(TEXT("%s: { 0x%016llx, 0x%016llx, 0x%016llx, 0x%016llx, 0x%016llx } (%d lots, %d roads, %d nodes, %d blocks)"), Case.Name, Now.Lots,
			Now.Roads, Now.Nodes, Now.Blocks, Now.Outlines, Layout.Lots.Num(), Layout.Network.ParentEdges.Num(), Layout.Network.Nodes.Num(), Layout.Blocks.Num()));
		TestEqual(FString::Printf(TEXT("%s keeps every lot"), Case.Name), Now.Lots, Case.Was.Lots);
		TestEqual(FString::Printf(TEXT("%s keeps every road"), Case.Name), Now.Roads, Case.Was.Roads);
		TestEqual(FString::Printf(TEXT("%s keeps every node"), Case.Name), Now.Nodes, Case.Was.Nodes);
		TestEqual(FString::Printf(TEXT("%s keeps every block"), Case.Name), Now.Blocks, Case.Was.Blocks);
		TestEqual(FString::Printf(TEXT("%s cuts every lot as it was"), Case.Name), Now.Outlines, Case.Was.Outlines);
	}
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
