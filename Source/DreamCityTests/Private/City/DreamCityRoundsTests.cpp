// Copyright DreamMoon. All Rights Reserved.

// What a city shows in some of a game's rounds alone (Grammar.md, Rounds; City.md, Variants; Runtime.md, Rounds): a piece laid
// with Rounds baked apart and drawn while the round is one of its own, colliding only then; a lot a .dct's variant names
// growing the variant's pieces in its rounds and its own in the rest, an overlay's over them, each under an identity of its
// own; and what a variant cannot be.

#include "Components/InstancedStaticMeshComponent.h"
#include "DreamCityAnchors.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityKit.h"
#include "DreamCityNight.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "GameFramework/Actor.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityRoundsTests
{
	/** Along each sidewalk a kiosk every 6 m, whole in the first round and wrecked in the second, gone after; and a post always. */
	const TCHAR* const Kiosks = TEXT(R"DCG(profile Kiosks(Kit = "@dreamcity/kits/Box")
{
    Section -> split(X) "[Walk][Road][Walk]"
    Road(Size = road.width, Scalable) -> nil
    Walk(Size = road.sidewalk) -> split(Y) "[Gap, Set]*[Gap]"
    Gap(Size = 6m, Scalable) -> nil
    Set(Size = 1m) -> Whole Wreck Post
    Whole -> mesh(Kit.Panel, Fit = Center, Rounds = R1)
    Wreck -> mesh(Kit.Panel, Fit = Center, Rounds = R2, Scale = 0.5)
    Post  -> mesh(Kit.Panel, Fit = Center, Offset = (0, 0, 3m))
}
)DCG");

	const TCHAR* const KioskCity = TEXT(R"DCT(import "@dreamcity/grammars/Kiosks.dcg";

city Kiosked(Seed = 4)
{
    Boundary = rect(Size = (200m, 100m));

    network {
        Main = line((-100m, 0m), (100m, 0m), Class = Road);
        class Road { Width = 10m; Sidewalk = 3m; Lanes = (1, 1); Profile = Kiosks; }
    }
}
)DCT");

	/** The small city's grammar, and a stump of its kit laid as a variant and an overlay. */
	const TCHAR* const Ruin = TEXT(R"DCG(
grammar Ruin(Kit = "@dreamcity/kits/Box")
{
    Lot   -> extrude(1m) Stump
    Stump -> comp(Faces) { Front: Wall  Side: Wall  Back: Wall }
    Wall  -> mesh(Kit.Panel, Fit = Stretch)
}
)DCG");

	/** The small city with these statements in it, before its district, and Ruin beside its Box. */
	FDreamCityCompiledCity Compile(const TCHAR* Statements)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString& Town = Files.Texts[TEXT("Cities/Small.dct")];
		Town = Town.Replace(TEXT("    district All {"), *(FString(Statements) + TEXT("    district All {")));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] += Ruin;
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	}

	const FDreamCityDiagnostic* Find(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; });
	}

	constexpr uint8 R1 = 1;
	constexpr uint8 R2 = 2;
	constexpr uint8 R3 = 4;
	constexpr uint8 RF = 8;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundsMaskTest, "DreamCity.Rounds.APiecesRoundsAreKeptWithinItsLotsVariant",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundsMaskTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Rounds;
	TestEqual(TEXT("each round a bit"), Bit(EDreamCityRound::R1) | Bit(EDreamCityRound::R2) | Bit(EDreamCityRound::R3) | Bit(EDreamCityRound::Final), All);
	TestEqual(TEXT("every round is none"), Normal(All), Every);
	TestTrue(TEXT("none is shown in every round"), ShownIn(Every, EDreamCityRound::R1) && ShownIn(Every, EDreamCityRound::Final));
	TestTrue(TEXT("one round's in it alone"), ShownIn(R2, EDreamCityRound::R2) && !ShownIn(R2, EDreamCityRound::R1) && !ShownIn(R2, EDreamCityRound::R3));
	TestTrue(TEXT("never in none"), !ShownIn(Never, EDreamCityRound::R1) && !ShownIn(Never, EDreamCityRound::Final));
	TestTrue(TEXT("told apart by its rounds, every round by nothing"), Key(Every).IsEmpty() && Key(All).IsEmpty() && Key(R1) != Key(R2));
	// A lot whose variant takes the last two rounds: its own pieces keep the first two, the variant's the last two.
	TestEqual(TEXT("its own, every round: the rounds left it"), Within(Every, R3 | RF, false), static_cast<uint8>(R1 | R2));
	TestEqual(TEXT("its own, the first round alone: still that"), Within(R1, R3 | RF, false), R1);
	TestEqual(TEXT("its own, the last round alone: never"), Within(RF, R3 | RF, false), Never);
	TestEqual(TEXT("the variant's, every round: the variant's"), Within(Every, R3 | RF, true), static_cast<uint8>(R3 | RF));
	TestEqual(TEXT("the variant's, a round of its own: that"), Within(R3, R3 | RF, true), R3);
	TestEqual(TEXT("a variant of every round: its pieces in every round"), Within(Every, All, true), Every);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundsShownTest, "DreamCity.Rounds.ByRoundWhatIsShownInItShowsAndCollides",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundsShownTest::RunTest(const FString& Parameters)
{
	DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
	Files.Texts.Add(TEXT("Lib/grammars/Kiosks.dcg"), Kiosks);
	Files.Texts.Add(TEXT("Cities/Kiosked.dct"), KioskCity);
	const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Kiosked.dct"), DreamCityTests::SmallSources(Files));
	if (!TestFalse(TEXT("the city compiles"), Compiled.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : Compiled.Diagnostics)
		{
			AddInfo(Each.ToString());
		}
		return false;
	}
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
	const TStrongObjectPtr<UDreamCityData> Data(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return false; });

	// Baked apart: one mesh, three groups by their rounds.
	TMap<uint8, int32> Counts;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		Counts.FindOrAdd(Group.Rounds) += Group.Transforms.Num();
	}
	const int32 Whole = Counts.FindRef(R1);
	const int32 Wrecked = Counts.FindRef(R2);
	const int32 Always = Counts.FindRef(DreamCity::Rounds::Every);
	if (!TestTrue(FString::Printf(TEXT("as many whole as wrecked, and posts always (%d, %d, %d)"), Whole, Wrecked, Always),
		Whole > 4 && Whole == Wrecked && Always == Whole && Counts.Num() == 3))
	{
		return false;
	}

	// Kept as it was saved.
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		TArray<uint8> Bytes;
		FMemoryWriter Writer(Bytes);
		FDreamCityInstanceGroup Copy = Group;
		Copy.Serialize(Writer);
		FDreamCityInstanceGroup Read;
		FMemoryReader Reader(Bytes);
		Reader.SetCustomVersions(Writer.GetCustomVersions());
		Read.Serialize(Reader);
		TestTrue(TEXT("its rounds saved and read"), !Reader.IsError() && Reader.AtEnd() && Read.Rounds == Group.Rounds);
	}

	// Drawn in a world as a city grown at run time draws them.
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	AActor* Owner = World->SpawnActor<AActor>();
	USceneComponent* Root = NewObject<USceneComponent>(Owner);
	Owner->SetRootComponent(Root);
	Root->RegisterComponent();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	TArray<TPair<UInstancedStaticMeshComponent*, uint8>> Drawn;
	for (const FDreamCityInstanceGroup& Group : Data->StreetPieces)
	{
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Owner);
		Component->SetupAttachment(Root);
		Component->SetStaticMesh(Cube);
		Component->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		Component->RegisterComponent();
		Component->AddInstances(Group.Transforms, false, true);
		DreamCity::ApplyShown(*Component, Group.Shown, Group.Rounds);
		Drawn.Add({ Component, Group.Rounds });
	}
	UDreamCityShownSubsystem* Switch = World->GetSubsystem<UDreamCityShownSubsystem>();
	if (!TestNotNull(TEXT("the switch"), Switch))
	{
		return false;
	}
	const auto Check = [this, &Drawn](const TCHAR* What, const EDreamCityRound Round)
	{
		for (const TPair<UInstancedStaticMeshComponent*, uint8>& Each : Drawn)
		{
			const bool bShown = DreamCity::Rounds::ShownIn(Each.Value, Round);
			TestEqual(FString::Printf(TEXT("%s: rounds %d drawn"), What, Each.Value), Each.Key->IsVisible(), bShown);
			TestEqual(FString::Printf(TEXT("%s: rounds %d collides"), What, Each.Value), Each.Key->GetCollisionEnabled() != ECollisionEnabled::NoCollision, bShown);
			TestEqual(FString::Printf(TEXT("%s: rounds %d no part of the navigation baked"), What, Each.Value),
				Each.Key->CanEverAffectNavigation(), Each.Value == DreamCity::Rounds::Every);
		}
	};
	Check(TEXT("the first round, till a game says"), EDreamCityRound::R1);
	Switch->SetRound(EDreamCityRound::R2);
	Check(TEXT("the second"), EDreamCityRound::R2);
	TestEqual(TEXT("two switched"), Switch->SwitchedLast(), 2);
	Switch->SetRound(EDreamCityRound::R3);
	Check(TEXT("the third"), EDreamCityRound::R3);
	Switch->SetRound(EDreamCityRound::R1);
	Check(TEXT("the first again"), EDreamCityRound::R1);

	// A round that is no round.
	Files.Texts[TEXT("Lib/grammars/Kiosks.dcg")] = FString(Kiosks).Replace(TEXT("Rounds = R2,"), TEXT("Rounds = R5,"));
	TestTrue(TEXT("a round of no name"), DreamCity::Project::CompileCity(TEXT("Cities/Kiosked.dct"), DreamCityTests::SmallSources(Files)).HasErrors());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityVariantTest, "DreamCity.Rounds.AVariantsLotGrowsItInItsRoundsAndItsOwnInTheRest",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityVariantTest::RunTest(const FString& Parameters)
{
	const FDreamCityCompiledCity Plain = Compile(TEXT("    anchor HOME { At = (40m, 50m); }\n"));
	const FDreamCityCompiledCity Varied = Compile(TEXT(R"(    anchor HOME { At = (40m, 50m); }
    variant HOME_RUIN  { Anchor = HOME; Rounds = (R3, RF); Grammar = Ruin; }
    variant HOME_SCARS { Anchor = HOME; Rounds = R2; Overlay = Ruin; }
)"));
	if (!TestFalse(TEXT("both compile"), Plain.HasErrors() || Varied.HasErrors()))
	{
		for (const FDreamCityDiagnostic& Each : Varied.Diagnostics)
		{
			AddInfo(Each.ToString());
		}
		return false;
	}
	const FDreamCityBuiltCity Before = DreamCity::Project::BuildCity(Plain);
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Varied);
	TestNull(TEXT("its lot varied"), Find(Built.Diagnostics, DreamCity::DctCodes::VariantUnbound));
	TestNull(TEXT("its grammars laid"), Find(Built.Diagnostics, DreamCity::DctCodes::VariantGrammar));
	if (!TestEqual(TEXT("one anchor"), Built.Anchors.Num(), 1) || !TestEqual(TEXT("as many lots"), Built.Layout.Lots.Num(), Before.Layout.Lots.Num()))
	{
		return false;
	}
	const int32 Index = Built.Layout.FindLot(Built.Anchors[0].Lot);
	if (!TestTrue(TEXT("a lot"), Index != INDEX_NONE && Built.Buildings.IsValidIndex(Index) && Before.Buildings.IsValidIndex(Index)))
	{
		return false;
	}
	const FDreamCityLot& Lot = Built.Layout.Lots[Index];
	TestTrue(TEXT("its variant and overlay on it"), Lot.VariantGrammar == TEXT("Ruin") && Lot.VariantRounds == (R3 | RF)
		&& Lot.OverlayGrammar == TEXT("Ruin") && Lot.OverlayRounds == R2);

	// Its own pieces, as many as without, in the first two rounds; the stump's in the last two and, again, in the second.
	const TArray<FDreamCityGrammarInstance>& Own = Before.Buildings[Index].Instances;
	const TArray<FDreamCityGrammarInstance>& Grown = Built.Buildings[Index].Instances;
	TMap<uint8, int32> Counts;
	TSet<FDreamCityId> Ids;
	for (const FDreamCityGrammarInstance& Instance : Grown)
	{
		Counts.FindOrAdd(Instance.Rounds) += 1;
		Ids.Add(Instance.Instance);
	}
	const int32 Stumps = Counts.FindRef(R3 | RF);
	TestTrue(FString::Printf(TEXT("its own pieces in the first two rounds (%d of %d)"), Counts.FindRef(R1 | R2), Own.Num()), Own.Num() > 0 && Counts.FindRef(R1 | R2) == Own.Num());
	TestTrue(FString::Printf(TEXT("the variant's in the last two, the overlay's as many in the second (%d, %d)"), Stumps, Counts.FindRef(R2)),
		Stumps > 0 && Counts.FindRef(R2) == Stumps && Counts.Num() == 3);
	TestEqual(TEXT("each its own identity"), Ids.Num(), Grown.Num());
	TestTrue(TEXT("its own pieces under the identities they had"), Own.IsEmpty() || Ids.Contains(Own[0].Instance));

	// The lots beside it as they were.
	bool bBesideAsBefore = true;
	for (int32 Other = 0; Other < Built.Buildings.Num(); ++Other)
	{
		if (Other != Index)
		{
			bBesideAsBefore &= Built.Buildings[Other].Instances.Num() == Before.Buildings[Other].Instances.Num()
				&& !Built.Buildings[Other].Instances.ContainsByPredicate([](const FDreamCityGrammarInstance& Each) { return Each.Rounds != DreamCity::Rounds::Every; });
		}
	}
	TestTrue(TEXT("the lots beside it grow as they did"), bBesideAsBefore);

	// Grown again as a city grown at run time grows it: the same pieces.
	const FDreamCityKit* Kit = Varied.Kits.Find(Varied.Grammars[Lot.Grammar].Kit);
	const FDreamCityGrammarOutput Again = DreamCity::Grammar::ExpandLot(Lot, Varied.Grammars[Lot.Grammar], Kit ? *Kit : FDreamCityKit(),
		[&Varied](const FName Name) { return Varied.Grammars.Find(Name); });
	bool bSame = Again.Instances.Num() == Grown.Num();
	for (int32 Each = 0; bSame && Each < Grown.Num(); ++Each)
	{
		bSame = Again.Instances[Each].Instance == Grown[Each].Instance && Again.Instances[Each].Rounds == Grown[Each].Rounds;
	}
	TestTrue(TEXT("grown again, the same"), bSame);

	// What it cannot be.
	TestTrue(TEXT("a variant of no anchor"), Compile(TEXT("    variant V { Anchor = NOWHERE; Rounds = R2; Grammar = Ruin; }\n")).HasErrors());
	TestTrue(TEXT("a variant of no rounds"), Compile(TEXT("    anchor A { At = (40m, 50m); }\n    variant V { Anchor = A; Grammar = Ruin; }\n")).HasErrors());
	TestTrue(TEXT("a variant laying nothing"), Compile(TEXT("    anchor A { At = (40m, 50m); }\n    variant V { Anchor = A; Rounds = R2; }\n")).HasErrors());
	TestTrue(TEXT("a round of no name"), Compile(TEXT("    anchor A { At = (40m, 50m); }\n    variant V { Anchor = A; Rounds = R5; Grammar = Ruin; }\n")).HasErrors());
	const FDreamCityCompiledCity NoGrammar = Compile(TEXT("    anchor A { At = (40m, 50m); }\n    variant V { Anchor = A; Rounds = R2; Grammar = Nothing; }\n"));
	TestNotNull(TEXT("a grammar the city has not"), Find(DreamCity::Project::BuildCity(NoGrammar).Diagnostics, DreamCity::DctCodes::VariantGrammar));
	const FDreamCityCompiledCity Reserved = Compile(TEXT("    anchor A { At = (40m, 50m); }\n    reserve R { Anchor = A; Height = 10m; }\n    variant V { Anchor = A; Rounds = R2; Grammar = Ruin; }\n"));
	TestNotNull(TEXT("a lot nothing grows on"), Find(DreamCity::Project::BuildCity(Reserved).Diagnostics, DreamCity::DctCodes::VariantUnbound));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityRoundsCellLoadedTest, "DreamCity.Rounds.ACellLoadedInARoundShowsWhatThatRoundShowsHoweverTheBakeLeftIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityRoundsCellLoadedTest::RunTest(const FString& Parameters)
{
	UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
	if (!TestNotNull(TEXT("a world"), World))
	{
		return false;
	}
	ON_SCOPE_EXIT
	{
		World->DestroyWorld(false);
	};
	UDreamCityShownSubsystem* Switch = World->GetSubsystem<UDreamCityShownSubsystem>();
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!TestNotNull(TEXT("the switch"), Switch) || !TestNotNull(TEXT("a mesh"), Cube))
	{
		return false;
	}
	// A cell's pieces of the second round alone, saved as a bake in the first round leaves them -- hidden, colliding with nothing --
	// its actor loaded (its components registered) in the round given.
	const auto Load = [World, Cube](const EDreamCityRound Round)
	{
		ADreamCityCellActor* Cell = World->SpawnActor<ADreamCityCellActor>();
		Cell->UnregisterAllComponents();
		UInstancedStaticMeshComponent* Component = NewObject<UInstancedStaticMeshComponent>(Cell);
		Component->SetupAttachment(Cell->GetRootComponent());
		Component->SetStaticMesh(Cube);
		Component->AddInstance(FTransform::Identity);
		Component->SetVisibility(false);
		Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Cell->AddInstanceComponent(Component);
		FDreamCityCellPieces& Pieces = Cell->Pieces.AddDefaulted_GetRef();
		Pieces.Component = Component;
		Pieces.Rounds = DreamCity::Rounds::Bit(EDreamCityRound::R2);
		Pieces.Collision = EDreamCityCollision::Own;
		World->GetSubsystem<UDreamCityShownSubsystem>()->SetRound(Round);
		Cell->RegisterAllComponents();
		return Component;
	};
	const UInstancedStaticMeshComponent* InTheSecond = Load(EDreamCityRound::R2);
	TestTrue(TEXT("loaded in the second round: drawn"), InTheSecond->IsVisible());
	TestTrue(TEXT("and colliding as its own"), InTheSecond->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	const UInstancedStaticMeshComponent* InTheFirst = Load(EDreamCityRound::R1);
	TestFalse(TEXT("loaded in the first: hidden"), InTheFirst->IsVisible());
	TestTrue(TEXT("colliding with nothing"), InTheFirst->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	TestFalse(TEXT("the one loaded in the second hidden as the first comes back"), InTheSecond->IsVisible());
	Switch->SetRound(EDreamCityRound::R2);
	TestTrue(TEXT("the one loaded in the first drawn as the second comes"), InTheFirst->IsVisible() && InTheFirst->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	return true;
}
}

#endif
