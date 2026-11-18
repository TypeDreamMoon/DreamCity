// Copyright DreamMoon. All Rights Reserved.

// What a door's ground reads as lot.*: the lot the door leads out of, so what a shop sets out before its door can follow the
// shop -- two doors of two lots of different heights read their own lots' heights, and of different brands their own lots'
// brands. Read only by what nothing but a door's ground reaches: anywhere else along a road there is no lot, and a profile
// that reads it there is told so.

#include "DreamCityConnections.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeDoorLotTests
{
	const TCHAR* const Fronts = TEXT(R"DCG(grammar Shop(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Door
    Door  -> point(("door", "shop"))
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}

// On each sidewalk the ground before the shops, each shop's door holding it either side: marked with how high and how wide
// at the front the shop is, and with its brand and how high its sign stands.
profile Fronts(Kit = "@dreamcity/kits/Box")
{
    Section -> split(X) "[RightWalk][Road][LeftWalk]"
    Road(Size = road.width, Scalable) -> nil
    RightWalk(Size = road.sidewalk) -> split(X) "[RightFront][RightRest]"
    LeftWalk(Size = road.sidewalk)  -> split(X) "[LeftRest][LeftFront]"
    RightFront(Size = 2m) -> occupy(Of = Shop) Front
    LeftFront(Size = 2m)  -> occupy(Of = Shop) Front
    RightRest(Size = 1m, Scalable) -> nil
    LeftRest(Size = 1m, Scalable)  -> nil
    Front -> Built Named
    Built -> point("front", Size = (lot.height, lot.frontage))
    Named -> point("brand", Size = (lot.brand * 1m, lot.sign_band))
}

brands Town
{
    brand Lumen { Category = Cafe; Colour = "#A88452"; Font = Bold; Chain = true; }
    brand Petal { Category = Florist; Colour = "#A07A86"; Font = Light; Chain = true; }
}
)DCG");

	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Fronts.dcg";

city Fronted(Seed = 3)
{
    Brands   = Town;
    Boundary = rect(Size = (200m, 120m));

    network {
        Main = line((-100m, 0m), (100m, 0m), Class = Shops);
        class Shops { Width = 10m; Sidewalk = 5m; Lanes = (1, 1); Profile = Fronts; }
    }

    district Shops {
        Lots    = subdivide(Frontage = 8m .. 14m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 6m .. 18m;
        Grammar = Shop;
        Shops   = { Cafe: 1, Florist: 1 };
    }
}
)DCT");
}

using namespace DreamCityLifeDoorLotTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDoorLotTest, "DreamCity.Life.Occupy.ADoorsGroundReadsTheLotItsDoorLeadsOutOf",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDoorLotTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Lib/grammars/Fronts.dcg"), Fronts);
	Files.Texts.Add(TEXT("Cities/Fronted.dct"), Town);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(TEXT("Cities/Fronted.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the town compiles"), City.HasErrors()))
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);

	// Each mark by the lot its door leads out of: what it read against what that lot is.
	int32 Marks = 0;
	int32 Right = 0;
	TSet<FDreamCityId> Lots;
	TSet<int32> Heights;
	int32 Named = 0;
	int32 RightlyNamed = 0;
	TSet<int32> Brands;
	for (const FDreamCityDressedStreet& Street : Built.Streets)
	{
		TMap<FDreamCityId, int32> HeldBy;
		for (const FDreamCityGrammarSettle& Settle : Street.Output.Settles)
		{
			HeldBy.Add(Settle.Of, Settle.Territory);
		}
		for (const FDreamCityGrammarPoint& Point : Street.Output.Points)
		{
			const int32* Held = HeldBy.Find(Point.Instance);
			const bool bBrand = Point.Tags.Contains(TEXT("brand"));
			if (!(bBrand || Point.Tags.Contains(TEXT("front"))) || !Held || !Street.Output.Territories.IsValidIndex(*Held))
			{
				continue;
			}
			++(bBrand ? Named : Marks);
			const FDreamCityId& Door = Street.Output.Territories[*Held].Owner;
			const FDreamCityConnection* Way = Built.Layout.Connections.FindByPredicate([&Door](const FDreamCityConnection& Each) { return Each.Id == Door; });
			const int32 LotIndex = Way ? Built.Layout.FindLot(Way->Lot) : INDEX_NONE;
			if (!Built.Layout.Lots.IsValidIndex(LotIndex))
			{
				continue;
			}
			const TMap<FName, double> Its = DreamCity::Grammar::LotValuesOf(Built.Layout.Lots[LotIndex]);
			if (bBrand)
			{
				// A shop the city gave no brand -- the one before it of the brand it would have had -- reads none.
				const double Brand = Its.FindRef(DreamCity::LotValues::Brand);
				if (FMath::IsNearlyEqual(Point.Size.X, Brand * 100.0, 0.01) && FMath::IsNearlyEqual(Point.Size.Y, Its.FindRef(DreamCity::LotValues::SignBand), 0.01))
				{
					++RightlyNamed;
					if (Brand > 0.0)
					{
						Brands.Add(FMath::RoundToInt32(Brand));
					}
				}
				continue;
			}
			const double Height = Its.FindRef(DreamCity::LotValues::Height);
			const double Frontage = Its.FindRef(DreamCity::LotValues::Frontage);
			if (Height > 0.0 && FMath::IsNearlyEqual(Point.Size.X, Height, 0.01) && FMath::IsNearlyEqual(Point.Size.Y, Frontage, 0.01))
			{
				++Right;
				Lots.Add(Way->Lot);
				Heights.Add(FMath::RoundToInt32(Height));
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the doors' ground is marked (%d)"), Marks), Marks > 10);
	TestEqual(TEXT("each mark reads how high and how wide its own door's lot is"), Right, Marks);
	TestTrue(FString::Printf(TEXT("doors of different lots read different heights (%d lots, %d heights)"), Lots.Num(), Heights.Num()), Lots.Num() > 2 && Heights.Num() > 1);
	TestTrue(FString::Printf(TEXT("each reads its own shop's brand and sign band (%d of %d)"), RightlyNamed, Named), Named == Marks && RightlyNamed == Named);
	TestTrue(FString::Printf(TEXT("doors of shops of different brands read different brands (%d)"), Brands.Num()), Brands.Num() > 1);

	// Read only where nothing but a door's ground reaches.
	FDreamCityKit Kit;
	Kit.Name = TEXT("Box");
	const auto Says = [&Kit](const TCHAR* Text)
	{
		return DreamCityTests::Grammar::HasDiagnostic(DreamCity::Dcg::Compile(Text, TEXT("P.dcg"), &Kit).Diagnostics, DreamCity::GrammarCodes::NotConstant);
	};
	TestFalse(TEXT("on a door's ground, read"), Says(TEXT("profile P\n{\n    Section -> split(X) \"[Front][Rest]\"\n    Front(Size = 2m) -> occupy(Of = Door) Mark\n    Rest(Size = 1m, Scalable) -> nil\n    Mark -> point(\"m\", Size = (lot.height, 1m))\n}")));
	TestTrue(TEXT("along the road, no lot to read"), Says(TEXT("profile P\n{\n    Section -> split(X) \"[Front][Rest]\"\n    Front(Size = 2m) -> occupy(Of = Door) Mark\n    Rest(Size = 1m, Scalable) -> Mark\n    Mark -> point(\"m\", Size = (lot.height, 1m))\n}")));
	TestTrue(TEXT("on a scope's own ground, no lot either"), Says(TEXT("profile P\n{\n    Section -> occupy() Mark\n    Mark -> point(\"m\", Size = (lot.height, 1m))\n}")));
	return true;
}

#endif
