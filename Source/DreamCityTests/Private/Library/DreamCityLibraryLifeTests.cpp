// Copyright DreamMoon. All Rights Reserved.

// The library's life (Life.dcg, kits/Life.dck) on a town of shops round a square a street ends on at each side, its yards
// behind the shops, settled by New York's table: the shops set
// out cafes on their own ground before their doors, stacked at night; stalls and carts stand where people come by, a stop or
// a crossing near; washing hangs in the yards; and the square tells two tales at most in its district, each tale once, the
// most conspicuous places first -- the same, to the bit, every time it is built.

#include "DreamCityNodes.h"
#include "DreamCityProject.h"
#include "DreamCitySettle.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryLifeTests
{
	const TCHAR* const Shops = TEXT(R"DCG(grammar Shop(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(lot.height) Mass
    Mass  -> comp(Faces) { Front: Front  Side: Wall  Back: Wall  Top: Roof }
    Front -> Wall Door
    Door  -> point(("door", "shop"))
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
    Roof  -> poly(Material = "/Game/M_Roof")
}
)DCG");

	const TCHAR* const Town = TEXT(R"DCT(import "@dreamcity/grammars/Streets.dcg";
import "@dreamcity/grammars/Life.dcg";
import "@dreamcity/grammars/Shops.dcg";

city Lived(Seed = 21)
{
    Settle       = NYC;
    PlazaGrammar = MarketSquare;
    Boundary     = rect(Size = (260m, 220m), Center = (0m, -35m));

    network {
        Main  = line((-140m, 0m), (140m, 0m), Class = Shops);
        North = line((-140m, 60m), (140m, 60m), Class = Shops);
        South = line((-140m, -60m), (140m, -60m), Class = Shops);
        West  = line((-80m, -80m), (-80m, 80m), Class = Shops);
        Mid   = line((0m, -80m), (0m, 80m), Class = Shops);
        East  = line((80m, -80m), (80m, 80m), Class = Shops);
        Below = line((-40m, -60m), (-40m, -150m), Class = Shops);
        Aside = line((-80m, -30m), (-140m, -30m), Class = Shops);
        Above = line((-40m, 0m), (-40m, 60m), Class = Shops);
        Along = line((0m, -30m), (80m, -30m), Class = Shops);
        class Shops { Width = 12m; Sidewalk = 7m; Lanes = (1, 1); Crossing = 3m; Corner = 6m; Profile = CafeStreet; Corners = StreetCorner; }
        transit {
            bus Shuttle {
                Stop = BusStop;
                Vehicles = 1;
                stop WestStop = (-40m, -9m);
                stop EastStop = (40m, -9m);
            }
        }
    }

    area WestSquare = rect(Size = (60m, 40m), Center = (-40m, -30m));
    district Square {
        Where   = inside(WestSquare);
        Fill    = none;
        Reserve = { Plaza: 100% };
    }

    district Shops {
        Where   = else;
        Fill    = none;
        Lots    = subdivide(Frontage = 6m .. 9m, MaxDepth = 24m);
        Setback = setback(Street = 0m, Sides = 0m, Rear = 6m);
        Height  = 7m .. 12m;
        Grammar = Shop;
        Yard    = Washing;
    }
}
)DCT");

	FDreamCityCompiledCity Compile(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
		for (const TCHAR* Library : { TEXT("grammars/Streets.dcg"), TEXT("grammars/Life.dcg"), TEXT("kits/Street.dck"), TEXT("kits/Life.dck") })
		{
			FString Read;
			Test.TestTrue(FString::Printf(TEXT("the library's %s"), Library), Plugin.IsValid() && FFileHelper::LoadFileToString(Read, *FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"), Library)));
			Files.Texts.Add(FString(TEXT("Lib/")) + Library, Read);
		}
		Files.Texts.Add(TEXT("Lib/grammars/Shops.dcg"), Shops);
		Files.Texts.Add(TEXT("Cities/Lived.dct"), Town);
		return DreamCity::Project::CompileCity(TEXT("Cities/Lived.dct"), DreamCityTests::SmallSources(Files));
	}
}

using namespace DreamCityLibraryLifeTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryLifeTest, "DreamCity.Library.Life.ShopsSetOutAndASquareTellsTwoTalesAtMostNoneTwice",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryLifeTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity City = Compile(*this);
	for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
	{
		if (Diagnostic.Severity != EDreamCityDiagnosticSeverity::Info)
		{
			AddError(FString::Printf(TEXT("the town compiles as it is: %s"), *Diagnostic.ToString()));
		}
	}
	if (City.HasErrors())
	{
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	const FDreamCityNodes Nodes(Built.Layout, City.Definition.bKeepRight, City.Definition.Classes);
	AddInfo(Built.Settled.Summary());

	// What each piece of the dressing is, and whose ground it stands on.
	int32 Cafes = 0;
	int32 Stacked = 0;
	int32 CafesHeld = 0;
	int32 Carts = 0;
	int32 CartsAway = 0;
	int32 Washing = 0;
	int32 WashingAway = 0;
	// A tale is one pack, laid on ground of its own: by the dressing it is of and that ground.
	TMap<TPair<int32, int32>, FName> Tales;
	for (int32 Entry = 0; Entry < Built.Streets.Num(); ++Entry)
	{
		const FDreamCityDressedStreet& Street = Built.Streets[Entry];
		TMap<FDreamCityId, int32> HeldBy;
		for (const FDreamCityGrammarSettle& Settle : Street.Output.Settles)
		{
			HeldBy.Add(Settle.Of, Settle.Territory);
		}
		for (const FDreamCityGrammarInstance& Piece : Street.Output.Instances)
		{
			const int32* Held = HeldBy.Find(Piece.Instance);
			const bool bHeld = Held && Street.Output.Territories.IsValidIndex(*Held);
			if (Piece.Slot == TEXT("CafeSet"))
			{
				++Cafes;
				CafesHeld += bHeld && Street.Output.Territories[*Held].Kind == EDreamCityTerritoryKind::Door && Piece.Shown == EDreamCityShown::Day ? 1 : 0;
			}
			else if (Piece.Slot == TEXT("CafeSetStacked"))
			{
				Stacked += Piece.Shown == EDreamCityShown::Night ? 1 : 0;
			}
			else if (Piece.Slot == TEXT("CartStall"))
			{
				++Carts;
				const FVector At = Piece.Transform.GetLocation();
				CartsAway += Nodes.Near(EDreamCityNear::Stop, At, 0) < 3100.0 || Nodes.Near(EDreamCityNear::Crossing, At, 0) < 1600.0 ? 0 : 1;
			}
			else if (Piece.Slot == TEXT("LaundryRack"))
			{
				++Washing;
				WashingAway += Street.Source == EDreamCityDressingSource::Yard && bHeld ? 0 : 1;
			}
			else if (Piece.Rule == TEXT("Moving") || Piece.Rule == TEXT("Accident") || Piece.Rule == TEXT("Memorial") || Piece.Rule == TEXT("Works"))
			{
				Tales.Add({ Entry, Held ? *Held : INDEX_NONE }, Piece.Rule);
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the shops set out cafes on their own ground (%d of %d)"), CafesHeld, Cafes), Cafes > 4 && CafesHeld == Cafes);
	TestTrue(FString::Printf(TEXT("stacked by night (%d)"), Stacked), Stacked > 4);
	TestTrue(FString::Printf(TEXT("carts by the stops and crossings (%d, %d away)"), Carts, CartsAway), Carts > 0 && CartsAway == 0);
	TestTrue(FString::Printf(TEXT("washing in the yards (%d, %d elsewhere)"), Washing, WashingAway), Washing > 0 && WashingAway == 0);

	// Of the tales the square could tell, two at most, each once; a tale left out for the limit.
	TSet<FName> Themes;
	for (const TPair<TPair<int32, int32>, FName>& Tale : Tales)
	{
		Themes.Add(Tale.Value);
	}
	TArray<FString> Told;
	for (const TPair<TPair<int32, int32>, FName>& Tale : Tales)
	{
		Told.Add(Tale.Value.ToString());
	}
	int32 Untold = 0;
	TArray<FString> Held;
	for (const FDreamCitySettleLeft& Left : Built.Settled.Left)
	{
		if (Left.Tags.Contains(TEXT("story")))
		{
			Held.Add(Left.Reason == EDreamCitySettleReason::Limit ? Left.What.ToString() : TEXT("not for a limit"));
			Untold += Left.Reason == EDreamCitySettleReason::Limit && Left.What == TEXT("Story") ? 1 : 0;
		}
	}
	AddInfo(FString::Printf(TEXT("told %s; held back by %s"), *FString::Join(Told, TEXT(", ")), *FString::Join(Held, TEXT(", "))));
	TestTrue(FString::Printf(TEXT("one tale or two told (%d)"), Tales.Num()), Tales.Num() >= 1 && Tales.Num() <= 2);
	TestEqual(TEXT("no tale told twice"), Themes.Num(), Tales.Num());
	TestTrue(FString::Printf(TEXT("more could have been told: the district's two held them (%d)"), Untold), Untold > 0);

	// The same every time.
	const FDreamCityBuiltCity Again = DreamCity::Project::BuildCity(City);
	bool bSame = Again.Streets.Num() == Built.Streets.Num();
	for (int32 Entry = 0; bSame && Entry < Built.Streets.Num(); ++Entry)
	{
		const TArray<FDreamCityGrammarInstance>& A = Built.Streets[Entry].Output.Instances;
		const TArray<FDreamCityGrammarInstance>& B = Again.Streets[Entry].Output.Instances;
		bSame = A.Num() == B.Num();
		for (int32 Index = 0; bSame && Index < A.Num(); ++Index)
		{
			bSame = A[Index].Instance == B[Index].Instance && A[Index].Transform.Equals(B[Index].Transform, 0.0);
		}
	}
	TestTrue(TEXT("built again, the same to the bit"), bSame);
	return true;
}

#endif
