// Copyright DreamMoon. All Rights Reserved.

// A kit slot's footprint (Kits.md, Footprint): the ground its piece takes as a city's dressing is settled where the
// terminal placing it says none. A park's trees on a grid closer than their crowns, settled by the city's table, each
// taking its trunk's ground, not one of them left out for standing too near another -- each taking its crown's, as a slot
// that says none does, a good part of them; and a terminal's footprint takes the place of its slot's.

#include "DreamCityProject.h"
#include "DreamCitySettle.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySettleTrunkTests
{
	/** A block between four streets, all of it park, settled by a table of its own. */
	const TCHAR* const City = TEXT(R"DCT(import "@dreamcity/grammars/Woods.dcg";

city Wooded(Seed = 7)
{
    Boundary = rect(Size = (320m, 220m));
    ParkGrammar = Woods;
    Settle = Parkish;

    network {
        South = line((-150m, -50m), (150m, -50m), Class = Street);
        North = line((-150m, 50m), (150m, 50m), Class = Street);
        West  = line((-110m, -100m), (-110m, 100m), Class = Street);
        East  = line((110m, -100m), (110m, 100m), Class = Street);
        class Street { Width = 8m; Sidewalk = 2m; Lanes = (1, 1); Priority = 1; Corner = 4m; Crossing = 3m; }
    }

    district Green {
        Fill    = none;
        Reserve = { Park: 100% };
    }
}
)DCT");

	/** The TokyoDay park's (TokyoDayOpen.dcg): a 6 m grid, a tree or a bench or nothing by weight; settled as East Asia's
	 *  streets are (Streets.dcg) -- half a metre between things, a tree a metre clear. TREE is how its trees are laid. */
	const TCHAR* const Woods = TEXT(R"DCG(settle Parkish
{
    Default  = 0.5m;
    Headroom = 2.1m;
    class "tree"  { Clear = 1m; Stage = Filler; }
    class "bench" { Stage = Filler; }
}

grammar Woods(Kit = "@dreamcity/kits/Park")
{
    Lot   -> offset(-2.5m) Field
    Field -> split(X) "[Strip]*"
    Strip(Size = 6m, Scalable) -> split(Y) "[Spot]*"
    Spot(Size = 6m, Scalable) -> { Tree: 5, Bench: 3, nil: 1 }
    Tree  -> TREE
    Bench -> mesh(Kit.Bench, Fit = Center)
}
)DCG");

	/** A tree whose crown is 7 m across and 8 m high, its mesh's origin the middle of its foot; a bench of 2 m. FOOTPRINT
	 *  is what its slot says of the ground it takes. */
	const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Park"
{
    Tree  { Mesh = "/Game/Park/SM_Tree";  Size = (7m, 7m, 8m); Pivot = (3.5m, 3.5m, 0); FOOTPRINT Tags = "tree"; }
    Bench { Mesh = "/Game/Park/SM_Bench"; Size = (2m, 60cm, 80cm); Pivot = (1m, 30cm, 0); Tags = "bench"; }
}
)DCK");

	/** Of the park's pieces, how many there were, and of its trees how many were left out for standing too near another. */
	struct FWooded
	{
		int32 Pieces = 0;
		int32 TreesTooNear = 0;
		int32 TooNear = 0;
	};

	bool Settle(FAutomationTestBase& Test, const TCHAR* Tree, const TCHAR* Footprint, FWooded& Out)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Wooded.dct"), City);
		Files.Texts.Add(TEXT("Lib/grammars/Woods.dcg"), FString(Woods).Replace(TEXT("TREE"), Tree, ESearchCase::CaseSensitive));
		Files.Texts.Add(TEXT("Lib/kits/Park.dck"), FString(Kit).Replace(TEXT("FOOTPRINT"), Footprint, ESearchCase::CaseSensitive));
		const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Wooded.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (Compiled.HasErrors())
		{
			return false;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
		const FDreamCitySettleReport& Report = Built.Settled;
		Out.Pieces = Report.Pieces;
		Out.TooNear = Report.LeftFor(EDreamCitySettleReason::Apart);
		for (const FDreamCitySettleLeft& Left : Report.Left)
		{
			Out.TreesTooNear += Left.Reason == EDreamCitySettleReason::Apart && Left.Tags.Contains(FName(TEXT("tree"))) ? 1 : 0;
		}
		Test.AddInfo(FString::Printf(TEXT("%s, %s: %s"), Tree, *FString(Footprint).TrimStartAndEnd(), *Report.Summary()));
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrunkTest, "DreamCity.Settle.Footprint.ATreeTakesTheGroundItsSlotSaysOnAGridCloserThanItsCrown",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityTrunkTest::RunTest(const FString& Parameters)
	{
		FWooded Crowns;
		FWooded Trunks;
		if (!Settle(*this, TEXT("mesh(Kit.Tree, Fit = Center)"), TEXT(""), Crowns)
			|| !Settle(*this, TEXT("mesh(Kit.Tree, Fit = Center)"), TEXT("Footprint = (1m, 1m);"), Trunks))
		{
			return false;
		}
		TestTrue(FString::Printf(TEXT("a park laid (%d pieces)"), Trunks.Pieces), Trunks.Pieces > 500);
		TestEqual(TEXT("as many pieces laid either way"), Trunks.Pieces, Crowns.Pieces);
		// Its crown for its ground: trees 7 m across 6 m apart, a good part of them too near another.
		TestTrue(FString::Printf(TEXT("each tree taking its crown's ground, many left out (%d)"), Crowns.TreesTooNear), Crowns.TreesTooNear > 100);
		TestEqual(TEXT("each taking its trunk's, none of the trees left out for standing too near"), Trunks.TreesTooNear, 0);
		TestEqual(TEXT("nor anything else"), Trunks.TooNear, 0);
		return true;
	}

	IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTrunkSaidTest, "DreamCity.Settle.Footprint.ATerminalsFootprintTakesThePlaceOfItsSlots",
		EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

	bool FDreamCityTrunkSaidTest::RunTest(const FString& Parameters)
	{
		FWooded Crowns;
		FWooded Said;
		FWooded None;
		// A slot taking its trunk's ground, its terminal saying it takes as much as its crown -- and saying it takes none.
		if (!Settle(*this, TEXT("mesh(Kit.Tree, Fit = Center)"), TEXT(""), Crowns)
			|| !Settle(*this, TEXT("mesh(Kit.Tree, Fit = Center, Footprint = 7m)"), TEXT("Footprint = (1m, 1m);"), Said)
			|| !Settle(*this, TEXT("mesh(Kit.Tree, Fit = Center)"), TEXT("Footprint = 0;"), None))
		{
			return false;
		}
		// The terminal's square and the box's base are the same 7 m, drawn two ways: where two trees' only just touch, one may
		// be found to and the other not -- within a hundredth of each other.
		TestTrue(FString::Printf(TEXT("its terminal's crown is its ground: as many trees left out as its box would (%d, %d)"), Said.TreesTooNear, Crowns.TreesTooNear),
			Said.TreesTooNear > 100 && FMath::Abs(Said.TreesTooNear - Crowns.TreesTooNear) <= Crowns.TreesTooNear / 100);
		TestEqual(TEXT("a slot that takes no ground: no tree left out for standing too near"), None.TreesTooNear, 0);
		return true;
	}
}

#endif
