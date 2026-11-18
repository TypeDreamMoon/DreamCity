// Copyright DreamMoon. All Rights Reserved.

// The season a city is dressed for: written in its .dct, read by its grammars and profiles as season.<Season>, and a kit's
// slot drawn for it -- another mesh, other materials -- never placed elsewhere. Dressed for another season, a city changes only
// what reads the season or is drawn for it; dressed for none, it is as it always was.

#include "DreamCityCity.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityDckCodes.h"
#include "DreamCityDckCompiler.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCitySeasonTests
{
	const TCHAR* const SeasonalCity = TEXT(R"DCT(import "@dreamcity/grammars/Leafy.dcg";

city Seasonal(Seed = 3)
{
    SEASON
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; Profile = Verge; }
    }

    district All {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 15m;
        Grammar = Leafy;
    }
}
)DCT");

	/** A box of a building with a tree on its roof and, in autumn, a leaf by it; along each sidewalk a tree every 8 m or so and,
	 *  in winter, a pile of snow by each. */
	const TCHAR* const Grammars = TEXT(R"DCG(grammar Leafy(Kit = "@dreamcity/kits/Leafy")
{
    Lot    -> extrude(lot.height) Mass
    Mass   -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall  Top: Roof }
    Wall   -> mesh(Kit.Panel, Fit = Stretch)
    Roof   -> Tree Fallen
    Tree   -> mesh(Kit.Tree, Fit = Center)
    Fallen when season.Autumn > 0 -> mesh(Kit.Leaf, Fit = Center)
    Fallen -> nil
}

profile Verge(Kit = "@dreamcity/kits/Leafy")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Post]*[Gap]"
    Gap(Size = 8m, Scalable) -> nil
    Post(Size = 1m) -> Tree Pile
    Tree -> mesh(Kit.Tree, Fit = Center, Place = 0.5)
    Pile when season.Winter > 0 -> mesh(Kit.Pile, Fit = Center, Place = 0.5)
    Pile -> nil
}
)DCG");

	const TCHAR* const Kit = TEXT(R"DCK(kit "@dreamcity/kits/Leafy"
{
    Panel { Size = (3m, 3m, 20cm); }
    Tree  { Mesh = "/Game/Leafy/SM_Tree"; Size = (1m, 1m, 3m); Materials = ("/Game/Leafy/MI_Green");
            Autumn { Materials = ("/Game/Leafy/MI_Red"); }
            Winter { Mesh = "/Game/Leafy/SM_Bare"; } }
    Leaf  { Mesh = "/Game/Leafy/SM_Leaf"; Size = (20cm, 20cm, 2cm); }
    Pile  { Mesh = "/Game/Leafy/SM_Pile"; Size = (60cm, 60cm, 30cm); }
}
)DCK");

	struct FPiece
	{
		FName Slot;
		FTransform Transform;
		TArray<FName> Materials;
	};

	struct FDressed
	{
		FDreamCityCompiledCity City;
		TMap<FString, FPiece> Pieces;
	};

	/** The city dressed for Season (none for none): every piece it lays, by identity, its buildings' and its streets'. */
	FDressed Dress(const TCHAR* Season)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Seasonal.dct"), FString(SeasonalCity).Replace(TEXT("SEASON"), Season, ESearchCase::CaseSensitive));
		Files.Texts.Add(TEXT("Lib/grammars/Leafy.dcg"), Grammars);
		Files.Texts.Add(TEXT("Lib/kits/Leafy.dck"), Kit);
		FDressed Out;
		Out.City = DreamCity::Project::CompileCity(TEXT("Cities/Seasonal.dct"), DreamCityTests::SmallSources(Files));
		if (Out.City.HasErrors())
		{
			return Out;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Out.City);
		const auto Gather = [&Out](const FDreamCityGrammarOutput& Output)
		{
			for (const FDreamCityGrammarInstance& Instance : Output.Instances)
			{
				Out.Pieces.Add(Instance.Instance.ToString(), { Instance.Slot, Instance.Transform, Instance.Materials });
			}
		};
		for (const FDreamCityGrammarOutput& Building : Built.Buildings)
		{
			Gather(Building);
		}
		for (const FDreamCityDressedStreet& Street : Built.Streets)
		{
			Gather(Street.Output);
		}
		return Out;
	}

	const FDreamCityKitSlot* SlotOf(const FDreamCityCompiledCity& City, const TCHAR* Name)
	{
		const FDreamCityKit* Leafy = City.Kits.Find(TEXT("@dreamcity/kits/Leafy"));
		const int32 Index = Leafy ? Leafy->FindSlot(Name) : INDEX_NONE;
		return Index != INDEX_NONE ? &Leafy->Slots[Index] : nullptr;
	}

	int32 CountOf(const FDressed& Dressed, const FName Slot)
	{
		int32 Count = 0;
		for (const TPair<FString, FPiece>& Each : Dressed.Pieces)
		{
			Count += Each.Value.Slot == Slot ? 1 : 0;
		}
		return Count;
	}
}

using namespace DreamCitySeasonTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonWrittenTest, "DreamCity.Season.ACitysSeasonIsWrittenReadAndDrawnFor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonWrittenTest::RunTest(const FString& Parameters)
{
	// The city says it, one of four.
	const FDreamCityDctResult Autumn = DreamCity::Dct::Compile(TEXT("city C(Seed = 1) { Season = Autumn; Boundary = rect(Size = (10m, 10m), Center = (0, 0)); }"));
	TestEqual(TEXT("a city dressed for autumn"), Autumn.City.Season, DreamCity::Seasons::Autumn);
	const FDreamCityDctResult None = DreamCity::Dct::Compile(TEXT("city C(Seed = 1) { Boundary = rect(Size = (10m, 10m), Center = (0, 0)); }"));
	TestTrue(TEXT("one dressed for none"), None.City.Season.IsNone());
	const FDreamCityDctResult Fall = DreamCity::Dct::Compile(TEXT("city C(Seed = 1) { Season = Fall; Boundary = rect(Size = (10m, 10m), Center = (0, 0)); }"));
	TestTrue(TEXT("a season that is none of them is an error"), Fall.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == TEXT("DCT2006"); }));

	// A grammar reads it as season.<Season>, a field of its lot's.
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Grammars);
	if (TestEqual(TEXT("the grammars compile"), Read.Grammars.Num(), 2))
	{
		const TArray<FName> Fields = DreamCity::Grammar::FieldsRead(Read.Grammars[0]);
		TestTrue(TEXT("the season is among the fields its lots read"), Fields.Contains(DreamCity::Seasons::FieldOf(DreamCity::Seasons::Autumn)));
	}
	const FDreamCityDcgResult Unknown = DreamCity::Dcg::Compile(TEXT("grammar G { Lot when season.Fall > 0 -> nil  Lot -> nil }"));
	TestTrue(TEXT("a season that is none of them is unknown"), Unknown.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::GrammarCodes::UnknownName; }));

	// A kit's slot says how it is drawn in a season: another mesh, other materials -- never where it stands.
	FDreamCityDckResult Kits = DreamCity::Dck::Compile(Kit);
	if (TestEqual(TEXT("the kit compiles"), Kits.Kits.Num(), 1))
	{
		const int32 Tree = Kits.Kits[0].FindSlot(TEXT("Tree"));
		TestTrue(TEXT("its tree says two seasons"), Tree != INDEX_NONE && Kits.Kits[0].Slots[Tree].Seasons.Num() == 2);
		FDreamCityKit InAutumn = Kits.Kits[0];
		DreamCity::Kit::InSeason(InAutumn, DreamCity::Seasons::Autumn);
		TestTrue(TEXT("in autumn its materials"), InAutumn.Slots[Tree].Materials == TArray<FString>({ TEXT("/Game/Leafy/MI_Red") }) && InAutumn.Slots[Tree].Mesh == TEXT("/Game/Leafy/SM_Tree"));
		FDreamCityKit InWinter = Kits.Kits[0];
		DreamCity::Kit::InSeason(InWinter, DreamCity::Seasons::Winter);
		TestTrue(TEXT("in winter its mesh"), InWinter.Slots[Tree].Mesh == TEXT("/Game/Leafy/SM_Bare") && InWinter.Slots[Tree].Materials == TArray<FString>({ TEXT("/Game/Leafy/MI_Green") }));
		FDreamCityKit InSummer = Kits.Kits[0];
		DreamCity::Kit::InSeason(InSummer, DreamCity::Seasons::Summer);
		TestTrue(TEXT("in a season it does not name, as it is"), InSummer.Slots[Tree].Mesh == TEXT("/Game/Leafy/SM_Tree") && InSummer.Slots[Tree].Materials == TArray<FString>({ TEXT("/Game/Leafy/MI_Green") }));
		TestTrue(TEXT("and none says any more of seasons"), InAutumn.Slots[Tree].Seasons.IsEmpty() && InSummer.Slots[Tree].Seasons.IsEmpty());
	}
	const FDreamCityDckResult Placed = DreamCity::Dck::Compile(TEXT("kit \"@t/k\" { Tree { Size = (1m, 1m, 3m); Autumn { Size = (2m, 2m, 3m); } } }"));
	TestTrue(TEXT("a season that would place the piece elsewhere is said"), Placed.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DckCodes::SeasonPlaces; }));
	const FDreamCityDckResult Twice = DreamCity::Dck::Compile(TEXT("kit \"@t/k\" { Tree { Size = (1m, 1m, 3m); Autumn { Mesh = \"/A\"; } Autumn { Mesh = \"/B\"; } } }"));
	TestTrue(TEXT("and one said twice"), Twice.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == DreamCity::DckCodes::DuplicateName; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCitySeasonChangesTest, "DreamCity.Season.AnotherSeasonChangesOnlyWhatReadsItOrIsDrawnForIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCitySeasonChangesTest::RunTest(const FString& Parameters)
{
	const FDressed None = Dress(TEXT(""));
	const FDressed Summer = Dress(TEXT("Season = Summer;"));
	const FDressed Autumn = Dress(TEXT("Season = Autumn;"));
	const FDressed Winter = Dress(TEXT("Season = Winter;"));
	for (const FDressed* Each : { &None, &Summer, &Autumn, &Winter })
	{
		for (const FDreamCityDiagnostic& Diagnostic : Each->City.Diagnostics)
		{
			AddInfo(Diagnostic.ToString());
		}
		if (!TestFalse(TEXT("the city compiles"), Each->City.HasErrors()))
		{
			return false;
		}
	}
	const FName Tree(TEXT("Tree"));
	const FName Leaf(TEXT("Leaf"));
	const FName Pile(TEXT("Pile"));
	TestTrue(TEXT("trees on roofs and along the streets"), CountOf(None, Tree) > 10);

	// What nothing reads or draws for a season is the same piece in the same place whatever the city is dressed for.
	const auto Same = [this](const FDressed& A, const FDressed& B, const TCHAR* What, TFunctionRef<bool(FName Slot)> Changes)
	{
		int32 Kept = 0;
		int32 Moved = 0;
		int32 Gone = 0;
		for (const TPair<FString, FPiece>& Each : A.Pieces)
		{
			if (Changes(Each.Value.Slot))
			{
				continue;
			}
			const FPiece* Other = B.Pieces.Find(Each.Key);
			if (!Other || Other->Slot != Each.Value.Slot)
			{
				++Gone;
			}
			else if (!Other->Transform.Equals(Each.Value.Transform, 0.0))
			{
				++Moved;
			}
			else
			{
				++Kept;
			}
		}
		TestTrue(FString::Printf(TEXT("%s: %d pieces each where it was, %d moved, %d gone"), What, Kept, Moved, Gone), Kept > 0 && Moved == 0 && Gone == 0);
	};
	Same(None, Summer, TEXT("dressed for summer, the city dressed for none"), [](FName) { return false; });
	Same(Summer, None, TEXT("and back"), [](FName) { return false; });
	TestEqual(TEXT("summer lays as many as none"), Summer.Pieces.Num(), None.Pieces.Num());
	Same(Summer, Autumn, TEXT("in autumn"), [Leaf](const FName Slot) { return Slot == Leaf; });
	Same(Summer, Winter, TEXT("in winter"), [Pile](const FName Slot) { return Slot == Pile; });

	// What reads the season changes with it.
	TestEqual(TEXT("no leaf in summer"), CountOf(Summer, Leaf), 0);
	TestTrue(TEXT("leaves in autumn"), CountOf(Autumn, Leaf) > 0);
	TestEqual(TEXT("autumn adds the leaves and nothing else"), Autumn.Pieces.Num(), Summer.Pieces.Num() + CountOf(Autumn, Leaf));
	TestTrue(TEXT("snow piles in winter only"), CountOf(Winter, Pile) > 0 && CountOf(Autumn, Pile) == 0 && CountOf(Summer, Pile) == 0);
	TestEqual(TEXT("winter adds the piles and nothing else"), Winter.Pieces.Num(), Summer.Pieces.Num() + CountOf(Winter, Pile));

	// And what is drawn for it is drawn so, where the kit the city keeps says.
	const FDreamCityKitSlot* SummerTree = SlotOf(Summer.City, TEXT("Tree"));
	const FDreamCityKitSlot* AutumnTree = SlotOf(Autumn.City, TEXT("Tree"));
	const FDreamCityKitSlot* WinterTree = SlotOf(Winter.City, TEXT("Tree"));
	if (TestTrue(TEXT("each city keeps its kit"), SummerTree && AutumnTree && WinterTree))
	{
		TestTrue(TEXT("a summer tree green"), SummerTree->Materials == TArray<FString>({ TEXT("/Game/Leafy/MI_Green") }) && SummerTree->Mesh == TEXT("/Game/Leafy/SM_Tree"));
		TestTrue(TEXT("an autumn tree red"), AutumnTree->Materials == TArray<FString>({ TEXT("/Game/Leafy/MI_Red") }) && AutumnTree->Mesh == TEXT("/Game/Leafy/SM_Tree"));
		TestTrue(TEXT("a winter tree bare"), WinterTree->Mesh == TEXT("/Game/Leafy/SM_Bare"));
		TestTrue(TEXT("each kept with no seasons left to say"), SummerTree->Seasons.IsEmpty() && AutumnTree->Seasons.IsEmpty() && WinterTree->Seasons.IsEmpty());
	}
	return true;
}

#endif
