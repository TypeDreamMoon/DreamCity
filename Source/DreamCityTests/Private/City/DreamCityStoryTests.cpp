// Copyright DreamMoon. All Rights Reserved.

// What a game's story finds of a city (City.md, Story pieces; Anchors, Gate): an anchor bound to a gate in a wall, the one
// nearest where it says or else the wall's first; the tagged pieces grown on its anchors' lots, kept once a lot, the nearest
// first; and the gate's doors opened by the story whatever their lock, and shut and locked by it again.

#include "DreamCityActor.h"
#include "DreamCityAnchors.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDoorLocks.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityLayout.h"
#include "DreamCityProject.h"
#include "DreamCityStory.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStoryTests
{
	/** A walled square the road runs through east to west, a gate where it passes the wall either side; the wall's gatehouses
	 *  two leaves of a sliding gate each, the left one tagged for the story too. %ANCHORS% the anchors. */
	const TCHAR* const GatedCity = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";

city Gated(Seed = 3)
{
    Boundary = rect(Size = (300m, 200m));

    network {
        Fence = wall(polygon((-60m, -50m), (60m, -50m), (60m, 50m), (-60m, 50m)), Width = 2m, Height = 5m, Gates = Road, Grammar = Gatehouse);
        Main  = line((-150m, 0m), (150m, 0m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Where   = inside(Fence);
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 12m;
        Grammar = Box;
    }

%ANCHORS%
}
)DCT");

	const TCHAR* const Gatehouse = TEXT(R"DCG(
grammar Gatehouse(Kit = "@dreamcity/kits/Box")
{
    Lot when lot.gate -> split(X) "[Tower][Gateway][Tower]"
    Lot -> extrude(lot.height) comp(Faces) { Front: Wall  Side: Wall  Back: Wall }
    Tower(Size = (lot.frontage - lot.opening) * 0.5) -> extrude(lot.height) comp(Faces) { Front: Wall  Side: Wall  Back: Wall }
    Gateway(Size = lot.opening) -> extrude(lot.height) comp(Faces) { Front: Leaves }
    Leaves -> split(X) "[LeftLeaf][RightLeaf]"
    LeftLeaf(Size = 1cm, Scalable)  -> size(1, 3m, 1) mesh(Kit.Leaf, Fit = Stretch, Tags = "story")
    RightLeaf(Size = 1cm, Scalable) -> size(1, 3m, 1) mesh(Kit.Leaf, Fit = Stretch, Mirror = true)
    Wall -> mesh(Kit.Panel, Fit = Stretch)
}
)DCG");

	const TCHAR* const GateKit = TEXT(R"DCK(kit "@dreamcity/kits/Box"
{
    Panel { Size = (3m, 3m, 20cm); }
    Leaf  { Size = (3m, 3m, 20cm); Tags = "gate"; door { Kind = Slide; Close = 0s; Time = 0.5s; } react { Knock = Fixed; Kick = Fixed; } }
}
)DCK");

	const TCHAR* const TwoAnchors = TEXT("    anchor EAST_GATE { Gate = Fence; Near = (70m, 0m); }\n    anchor SOME_GATE { Gate = Fence; }\n    anchor ALSO_EAST { Lot = EAST_GATE; }\n");

	FDreamCityCompiledCity Compile(const TCHAR* Anchors, const bool bGates = true)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Town = FString(GatedCity).Replace(TEXT("%ANCHORS%"), Anchors);
		if (!bGates)
		{
			Town.ReplaceInline(TEXT(", Gates = Road"), TEXT(""));
		}
		Files.Texts[TEXT("Cities/Small.dct")] = Town;
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] += Gatehouse;
		Files.Texts[TEXT("Lib/kits/Box.dck")] = GateKit;
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	}

	const FDreamCityDiagnostic* Find(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		return Diagnostics.FindByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; });
	}

	bool NoErrors(FAutomationTestBase& Test, const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		bool bClean = true;
		for (const FDreamCityDiagnostic& Each : Diagnostics)
		{
			if (Each.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Each.ToString());
				bClean = false;
			}
		}
		return bClean;
	}

	/** The gated city baked, with its layout; null, said, where it does not compile. */
	UDreamCityData* Bake(FAutomationTestBase& Test, FDreamCityLayout* OutLayout = nullptr)
	{
		const FDreamCityCompiledCity City = Compile(TwoAnchors);
		if (!NoErrors(Test, City.Diagnostics))
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		if (!NoErrors(Test, Built.Diagnostics))
		{
			return nullptr;
		}
		if (OutLayout)
		{
			*OutLayout = Built.Layout;
		}
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStoryGateAnchorTest, "DreamCity.Story.AGatesAnchorIsItsGatehouseAndItsTaggedPiecesAreKept",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStoryGateAnchorTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityStoryTests;

	FDreamCityLayout Layout;
	UDreamCityData* Data = Bake(*this, &Layout);
	if (!Data)
	{
		return false;
	}
	TArray<const FDreamCityGate*> Gates;
	for (const FDreamCityGate& Gate : Layout.Gates)
	{
		if (Gate.Wall == TEXT("Fence"))
		{
			Gates.Add(&Gate);
		}
	}
	if (!TestEqual(TEXT("the road passes the wall twice"), Gates.Num(), 2))
	{
		return false;
	}
	const FDreamCityGate* East = Gates[0]->Position.X > Gates[1]->Position.X ? Gates[0] : Gates[1];
	const FDreamCityAnchor* EastGate = DreamCity::Anchors::Find(*Data, TEXT("EAST_GATE"));
	const FDreamCityAnchor* SomeGate = DreamCity::Anchors::Find(*Data, TEXT("SOME_GATE"));
	const FDreamCityAnchor* AlsoEast = DreamCity::Anchors::Find(*Data, TEXT("ALSO_EAST"));
	if (!TestTrue(TEXT("all three bound"), EastGate && SomeGate && AlsoEast))
	{
		return false;
	}
	TestTrue(TEXT("Near picks the gate nearest it, the gatehouse lot under the gate's identity"), EastGate->Kind == EDreamCityAnchorKind::Gate && EastGate->Lot == East->Id);
	TestTrue(TEXT("without Near, the wall's first gate"), SomeGate->Lot == Gates[0]->Id);
	TestTrue(TEXT("where the road crosses the wall"), FVector2D::Distance(FVector2D(EastGate->World.GetLocation()), FVector2D(East->Position)) < 1.0);

	// Each anchored lot's tagged pieces once, though two anchors share it; the other gatehouse's too, as SOME_GATE's.
	TArray<const FDreamCityStoryPiece*> OnEast;
	for (const FDreamCityStoryPiece& Piece : Data->StoryPieces)
	{
		if (Piece.Lot == East->Id)
		{
			OnEast.Add(&Piece);
		}
	}
	TestEqual(TEXT("its two leaves, kept once"), OnEast.Num(), 2);
	TestTrue(TEXT("both tagged gate by their slot"), OnEast.Num() == 2 && OnEast[0]->Tags.Contains(TEXT("gate")) && OnEast[1]->Tags.Contains(TEXT("gate")));
	TestEqual(TEXT("one tagged story by its grammar"), OnEast.FilterByPredicate([](const FDreamCityStoryPiece* Each) { return Each->Tags.Contains(TEXT("story")); }).Num(), 1);
	TestTrue(TEXT("nothing kept of a lot no anchor is bound to"), Data->StoryPieces.FindByPredicate([&](const FDreamCityStoryPiece& Each) { return Each.Lot != East->Id && Each.Lot != Gates[0]->Id; }) == nullptr);

	const TArray<FDreamCityId> Leaves = DreamCity::Story::FindPieces(*Data, TEXT("EAST_GATE"), TEXT("gate"));
	TestEqual(TEXT("both leaves found by the anchor and the tag"), Leaves.Num(), 2);
	const FDreamCityId Story = DreamCity::Story::FindPiece(*Data, TEXT("ALSO_EAST"), TEXT("story"));
	TestTrue(TEXT("the story's leaf found by an anchor sharing the lot"), Story.IsValid() && OnEast.ContainsByPredicate([&](const FDreamCityStoryPiece* Each) { return Each->Piece == Story && Each->Tags.Contains(TEXT("story")); }));
	TestTrue(TEXT("none by a tag none has, nor by an anchor the city has not"), DreamCity::Story::FindPieces(*Data, TEXT("EAST_GATE"), TEXT("kiosk")).IsEmpty()
		&& DreamCity::Story::FindPieces(*Data, TEXT("NO_SUCH"), TEXT("gate")).IsEmpty());

	// What a gate's anchor cannot be.
	const FDreamCityCompiledCity Unknown = Compile(TEXT("    anchor A { Gate = Moat; }\n"));
	TestNotNull(TEXT("a wall the city has not (DCT unknown name)"), Find(Unknown.Diagnostics, DreamCity::DctCodes::UnknownName));
	const FDreamCityCompiledCity Shut = Compile(TEXT("    anchor A { Gate = Fence; }\n"), false);
	if (!Shut.HasErrors())
	{
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Shut);
		TestNotNull(TEXT("a wall no road passes through binds it to nothing"), Find(Built.Diagnostics, DreamCity::DctCodes::AnchorUnbound));
	}
	else
	{
		TestNotNull(TEXT("a wall no road passes through binds it to nothing"), Find(Shut.Diagnostics, DreamCity::DctCodes::AnchorUnbound));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStoryGateOpenTest, "DreamCity.Story.AStoryOpensAGateWhateverItsLockAndShutsAndLocksIt",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStoryGateOpenTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityStoryTests;

	UDreamCityData* Data = Bake(*this);
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	ADreamCityActor* CityActor = World.Get().SpawnActor<ADreamCityActor>();
	CityActor->City = Data;
	CityActor->Redraw();
	const TArray<FDreamCityId> Leaves = DreamCity::Story::FindPieces(*Data, TEXT("EAST_GATE"), TEXT("gate"));
	if (!TestTrue(TEXT("the interaction, the gate's leaves"), Interaction && Leaves.Num() == 2))
	{
		return false;
	}
	TArray<int32> Items;
	for (const FDreamCityId& Leaf : Leaves)
	{
		const int32 Item = Data->Interaction.Items.Pieces.IndexOfByKey(Leaf);
		TestTrue(TEXT("each leaf a door"), Item != INDEX_NONE && Interaction->IsDoor(*Data, Item));
		Items.Add(Item);
	}
	if (Items.Contains(INDEX_NONE))
	{
		return false;
	}
	const auto Tick = [&World](const double Seconds)
	{
		for (double Done = 0.0; Done < Seconds; Done += 0.05)
		{
			World.Tick(0.05f);
		}
	};

	// Locked by the game first: the story opens it all the same, and takes its lock off.
	for (const int32 Item : Items)
	{
		Interaction->SetDoorAccess(*Data, Item, EDreamCityDoorAccess::Locked, TEXT("Game"));
	}
	TestEqual(TEXT("both leaves opened"), DreamCity::Story::SetGateOpen(*Interaction, *Data, TEXT("EAST_GATE"), true), 2);
	for (const FDreamCityId& Leaf : Leaves)
	{
		TestTrue(TEXT("each leaf the story's, kept: not put back as the city puts back the oldest of the pieces it changed"), Interaction->IsPieceKept(*Data, Leaf));
	}
	Tick(1.0);
	for (const int32 Item : Items)
	{
		TestTrue(TEXT("slid open, and stays so"), FMath::Abs(Interaction->DoorOpenOf(*Data, Item)) > 0.9f);
		TestTrue(TEXT("nobody's lock on it now"), Interaction->IsDoorLocked(*Data, Item) != EDreamCityDoorAccess::Locked);
	}
	Tick(3.0);
	TestTrue(TEXT("it does not shut of itself"), FMath::Abs(Interaction->DoorOpenOf(*Data, Items[0])) > 0.9f);

	TestEqual(TEXT("both leaves shut"), DreamCity::Story::SetGateOpen(*Interaction, *Data, TEXT("EAST_GATE"), false), 2);
	Tick(1.0);
	for (const int32 Item : Items)
	{
		TestTrue(TEXT("slid shut"), FMath::IsNearlyZero(Interaction->DoorOpenOf(*Data, Item), 0.01f));
		TestTrue(TEXT("and locked, the story's"), Interaction->IsDoorLocked(*Data, Item) == EDreamCityDoorAccess::Locked);
	}
	TestFalse(TEXT("a player cannot open it now"), Interaction->OpenDoor(*Data, Items[0], FDreamCitySpotUser(), EDreamCityDoorSide::Outside));
	TestEqual(TEXT("an anchor that is no gate's moves nothing"), DreamCity::Story::SetGateOpen(*Interaction, *Data, TEXT("NO_SUCH"), true), 0);

	// Found from a blueprint by the world's cities: the story's leaf kept over rounds, and let go.
	TestTrue(TEXT("the library keeps the story's leaf"), UDreamCityStoryLibrary::KeepStoryPiece(&World.Get(), TEXT("EAST_GATE"), TEXT("story"), true)
		&& Interaction->IsPieceKept(*Data, DreamCity::Story::FindPiece(*Data, TEXT("EAST_GATE"), TEXT("story"))));
	TestTrue(TEXT("and lets it go"), UDreamCityStoryLibrary::KeepStoryPiece(&World.Get(), TEXT("EAST_GATE"), TEXT("story"), false)
		&& !Interaction->IsPieceKept(*Data, DreamCity::Story::FindPiece(*Data, TEXT("EAST_GATE"), TEXT("story"))));
	return true;
}

#endif
