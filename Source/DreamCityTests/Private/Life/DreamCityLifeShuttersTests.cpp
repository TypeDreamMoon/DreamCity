// Copyright DreamMoon. All Rights Reserved.

// A shop's shutters (Life.md, Shutters): a piece shown while its shop is shut, rolled up into its box over three minutes as it
// opens and down over the last three before it shuts, as its material draws it from its shop's hours -- a shutter of no shop
// rolled up, and said -- what is out while a shop is open the other way about; and, where a game has the shop open or shut
// otherwise, or holds it open, its shutters hidden or drawn down, and put back as its hours have it again.

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityAmbience.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityLife.h"
#include "DreamCityNight.h"
#include "DreamCityProject.h"
#include "DreamCityShopsSubsystem.h"
#include "Engine/World.h"
#include "Fixtures/DreamCityPhysicsWorld.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeShuttersTests
{
	/** The door town, each shop's door with a shutter over it shown while the shop is shut; its lots shops, or not. */
	FDreamCityCompiledCity CompileShutterTown(const bool bShops)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Grammar = DreamCityTests::Doors::Grammar;
		Grammar = Grammar.Replace(TEXT("ShopDoor(Size = 100cm) -> ShopLeaf ShopWay"),
			TEXT("ShopDoor(Size = 100cm) -> ShopLeaf ShopWay ShopShutter\n    ShopShutter -> mesh(Kit.Shutter, Fit = Stretch, Shown = Closed)"));
		FString Kit = DreamCityTests::Doors::Kit;
		Kit = Kit.Replace(TEXT("    Panel   { Size = (3m, 3m, 20cm); }"), TEXT("    Panel   { Size = (3m, 3m, 20cm); }\n")
			TEXT("    Shutter { Mesh = \"/DreamCity/Kits/Tower/SM_Shutter\"; Size = (300cm, 380cm, 30cm); Pivot = (0, 380cm, 0); Collision = None; Tags = \"shutter\"; }"));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Grammar;
		Files.Texts[TEXT("Lib/kits/Box.dck")] = Kit;
		if (bShops)
		{
			FString& City = Files.Texts[TEXT("Cities/Small.dct")];
			City = City.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };"));
		}
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	}

	UDreamCityData* BakeShutterTown(FAutomationTestBase& Test, const bool bShops, TArray<FDreamCityDiagnostic>* OutSaid = nullptr)
	{
		const FDreamCityCompiledCity City = CompileShutterTown(bShops);
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (City.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		if (OutSaid)
		{
			*OutSaid = Built.Diagnostics;
		}
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	/** The town's shutters: each group's pieces shown by their shop's hours, with their lights and lots. */
	struct FShutters
	{
		int32 Count = 0;
		TArray<FVector3f> Lights;
		TArray<FDreamCityId> Lots;
		TArray<FDreamCityId> Pieces;
	};

	FShutters ShuttersOf(const UDreamCityData& Data)
	{
		FShutters Out;
		for (const FDreamCityInstanceGroup& Group : Data.Instances)
		{
			if (Group.Shown != EDreamCityShown::Closed)
			{
				continue;
			}
			for (int32 Index = 0; Index < Group.Transforms.Num(); ++Index)
			{
				++Out.Count;
				Out.Lights.Add(Group.Lights.IsValidIndex(Index) ? Group.Lights[Index] : FVector3f::ZeroVector);
				Out.Lots.Add(Group.Lots.IsValidIndex(Index) ? Group.Lots[Index] : FDreamCityId());
				Out.Pieces.Add(Group.Instances.IsValidIndex(Index) ? Group.Instances[Index] : FDreamCityId());
			}
		}
		return Out;
	}
}

namespace DreamCityLifeShuttersTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShutterRollTest, "DreamCity.Life.Shutters.AShutterRollsUpAsItsShopOpensAndDownAsItShuts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShutterRollTest::RunTest(const FString& Parameters)
{
	using DreamCity::Life::ShownAt;
	namespace Windows = DreamCity::Windows;
	const float Hours = static_cast<float>(DreamCity::Life::HoursCode({ { 10.0f, 21.0f } }));
	const FVector3f Shutter(Windows::WhileShut, 0.3f, Hours);
	const FVector3f Out(Windows::WhileOpen, 0.3f, Hours);
	const double Roll = DreamCity::Life::RollHours;
	TestEqual(TEXT("down all night"), ShownAt(Shutter, 23.0), 1.0f);
	TestEqual(TEXT("down just before it opens"), ShownAt(Shutter, 9.99), 1.0f);
	TestEqual(TEXT("half up halfway through rolling up"), ShownAt(Shutter, 10.0 + 0.5 * Roll), 0.5f, 1e-3f);
	TestEqual(TEXT("up once rolled"), ShownAt(Shutter, 10.0 + Roll), 0.0f, 1e-4f);
	TestEqual(TEXT("up all day"), ShownAt(Shutter, 15.0), 0.0f);
	TestEqual(TEXT("half down halfway through rolling down"), ShownAt(Shutter, 21.0 - 0.5 * Roll), 0.5f, 1e-3f);
	TestEqual(TEXT("down as it shuts"), ShownAt(Shutter, 21.0), 1.0f);
	TestEqual(TEXT("what is out while it is open, out at noon"), ShownAt(Out, 15.0), 1.0f);
	TestEqual(TEXT("and in at night"), ShownAt(Out, 23.0), 0.0f);
	TestEqual(TEXT("a shutter of no shop rolled up"), ShownAt(FVector3f(Windows::WhileShut, 0.0f, 0.0f), 23.0), 0.0f);
	TestEqual(TEXT("what is out of no shop out"), ShownAt(FVector3f(Windows::WhileOpen, 0.0f, 0.0f), 23.0), 1.0f);
	TestEqual(TEXT("a shop open all day never down"), ShownAt(FVector3f(Windows::WhileShut, 0.0f, static_cast<float>(DreamCity::Life::HoursCode({ { 0.0f, 24.0f } }))), 0.0),
		0.0f);
	TestEqual(TEXT("any other piece all of it"), ShownAt(FVector3f(Windows::Shop, 0.3f, Hours), 23.0), 1.0f);
	TestFalse(TEXT("a shutter is no window"), DreamCity::Night::WindowLit(Shutter, 0.0f, 23.0));
	TestTrue(TEXT("its material reads the same"), DreamCity::Life::ShownCode().Contains(TEXT("saturate(Since /")));
	TestTrue(TEXT("the masters' night code takes it for no window"), DreamCity::Night::WindowLitCode().Contains(TEXT("Light.x < 4.5")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShutterBakeTest, "DreamCity.Life.Shutters.TheBakeGivesEachShuttersShopsHoursAndSaysAShutterOfNoShop",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShutterBakeTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeShuttersTests;
	namespace Codes = DreamCity::DctCodes;
	const TStrongObjectPtr<UDreamCityData> Data(BakeShutterTown(*this, true));
	if (!Data)
	{
		return false;
	}
	// Each shop's door's shutter: its own group, shown while its shop is shut, its light its shop's hours.
	const FShutters Shutters = ShuttersOf(*Data);
	int32 Wrong = 0;
	for (int32 Index = 0; Index < Shutters.Count; ++Index)
	{
		const FDreamCityShop* Shop = DreamCity::Life::ShopOf(*Data, Shutters.Lots[Index]);
		Wrong += Shop && Shutters.Lights[Index] == FVector3f(DreamCity::Windows::WhileShut, DreamCity::Life::SignRandom(Shop->Shop.Lot), static_cast<float>(Shop->Hours)) ? 0 : 1;
	}
	TestTrue(FString::Printf(TEXT("the town's shutters (%d)"), Shutters.Count), Shutters.Count > 0);
	TestEqual(TEXT("each its shop's hours"), Wrong, 0);
	TestTrue(TEXT("its material keeps them: down at night, up at noon"), Shutters.Count > 0 && DreamCity::Life::ShownAt(Shutters.Lights[0], 23.5) == 1.0f
		&& DreamCity::Life::ShownAt(Shutters.Lights[0], 12.0) == 0.0f);

	// A town of no shops: its shutters keep no hours, rolled up, and it is said.
	TArray<FDreamCityDiagnostic> Said;
	const TStrongObjectPtr<UDreamCityData> None(BakeShutterTown(*this, false, &Said));
	if (!None)
	{
		return false;
	}
	const FShutters Astray = ShuttersOf(*None);
	TestTrue(TEXT("shutters of no shop keep no hours"), Astray.Count > 0 && !Astray.Lights.ContainsByPredicate([](const FVector3f& Light)
		{ return Light != FVector3f(DreamCity::Windows::WhileShut, 0.0f, 0.0f); }));
	TestTrue(TEXT("rolled up"), Astray.Count > 0 && DreamCity::Life::ShownAt(Astray.Lights[0], 23.0) == 0.0f);
	TestTrue(TEXT("and said: DCT3013"), Said.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Code == Codes::LifeShownNoShop; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShutterOtherwiseTest, "DreamCity.Life.Shutters.AShopAGameHasOtherwiseHasItsShuttersDrawnSo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShutterOtherwiseTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeShuttersTests;
	const TStrongObjectPtr<UDreamCityData> Data(BakeShutterTown(*this, true));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityShopsSubsystem* Shops = UDreamCityShopsSubsystem::Get(&World.Get());
	const FShutters Shutters = ShuttersOf(*Data);
	if (!TestTrue(TEXT("a game world's agents, interaction and shops, and the town's shutters"), Agents && Interaction && Shops && Shutters.Count > 0))
	{
		return false;
	}
	const FDreamCityShop* Shop = DreamCity::Life::ShopOf(*Data, Shutters.Lots[0]);
	if (!TestNotNull(TEXT("the first shutter's shop"), Shop))
	{
		return false;
	}
	const FDreamCityShopId Id = Shop->Shop;
	int32 Its = 0;
	for (const FDreamCityId& Lot : Shutters.Lots)
	{
		Its += Lot == Id.Lot ? 1 : 0;
	}
	const FDreamCityId Piece = Shutters.Pieces[Shutters.Lots.IndexOfByKey(Id.Lot)];
	const auto Hidden = [&]() { const FDreamCityPieceState* State = Interaction->PieceStateOf(*Data, Piece); return State && State->Where == EDreamCityPieceWhere::Hidden; };

	// Its hours its own: drawn as its material has them, nothing here.
	Agents->SetHourOfDay(23.0f);
	TestTrue(TEXT("as its hours have it, drawn so"), Shops->NumShuttersHidden() == 0 && Shops->NumShuttersDown() == 0 && !Interaction->PieceStateOf(*Data, Piece));

	// Open at night as a game set it: its shutters hidden.
	Shops->SetShopState(*Data, Id, EDreamCityShopState::Open);
	TestEqual(TEXT("set open at night: its shutters hidden"), Shops->NumShuttersHidden(), Its);
	TestTrue(TEXT("hidden as a piece of the city"), Hidden());

	// Shut at noon as a game set it: drawn down in the steel that keeps no hours.
	Agents->SetHourOfDay(12.0f);
	Shops->SetShopState(*Data, Id, EDreamCityShopState::Closed);
	TestTrue(FString::Printf(TEXT("set shut at noon: its shutters down (%d hidden, %d down)"), Shops->NumShuttersHidden(), Shops->NumShuttersDown()),
		Shops->NumShuttersHidden() == 0 && Shops->NumShuttersDown() == Its);
	const FDreamCityPieceState* Down = Interaction->PieceStateOf(*Data, Piece);
	TestTrue(TEXT("drawn with another material"), Down && Down->bReplaced && Down->Materials.ContainsByPredicate([](const TSoftObjectPtr<UMaterialInterface>& Each)
		{ return Each.ToSoftObjectPath().ToString().Contains(TEXT("MI_ShutterDown")); }));

	// As its hours have it again: put back.
	Shops->SetShopState(*Data, Id, EDreamCityShopState::Auto);
	TestTrue(TEXT("as its hours again: put back"), Shops->NumShuttersHidden() == 0 && Shops->NumShuttersDown() == 0 && !Interaction->PieceStateOf(*Data, Piece));

	// Held open by a room after it shut: hidden, and put back as the room lets it go.
	Agents->SetHourOfDay(23.0f);
	Shops->HoldOpen(*Data, Id, true);
	TestTrue(TEXT("held open after hours: hidden"), Shops->NumShuttersHidden() == Its && Hidden());
	Shops->HoldOpen(*Data, Id, false);
	TestTrue(TEXT("let go: put back"), Shops->NumShuttersHidden() == 0 && !Interaction->PieceStateOf(*Data, Piece));

	// Held open while it is open: nothing to draw otherwise -- and as it shuts in the room's hold, the minute's look hides them,
	// of the cities the world draws.
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	City->City = Data.Get();
	Agents->SetHourOfDay(20.9f);
	Shops->HoldOpen(*Data, Id, true);
	TestEqual(TEXT("held while open: nothing otherwise"), Shops->NumShuttersHidden(), 0);
	Shops->Tick(0.0f);
	for (float Hour = 20.9f; Hour < 21.7f; Hour += 0.05f)
	{
		Agents->SetHourOfDay(Hour);
		Shops->Tick(0.0f);
	}
	TestEqual(TEXT("past its hours in the hold: hidden"), Shops->NumShuttersHidden(), Its);
	Shops->HoldOpen(*Data, Id, false);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShopsAlwaysOpenTest, "DreamCity.Life.Ambience.EveryShopOpenAtEveryHourItsSignsLitAndShuttersUp",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShopsAlwaysOpenTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeShuttersTests;
	namespace Windows = DreamCity::Windows;
	const TStrongObjectPtr<UDreamCityData> Data(BakeShutterTown(*this, true));
	if (!Data)
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	UDreamCityShopsSubsystem* Shops = UDreamCityShopsSubsystem::Get(&World.Get());
	UDreamCityAmbienceSubsystem* Ambience = UDreamCityAmbienceSubsystem::Get(&World.Get());
	const FShutters Shutters = ShuttersOf(*Data);
	const TConstArrayView<FDreamCityShop> Each = DreamCity::Life::ShopsOf(*Data);
	if (!TestTrue(TEXT("a game world's agents, shops and ambience, and the town's shops and shutters"), Agents && Shops && Ambience && Shutters.Count > 0 && Each.Num() > 0))
	{
		return false;
	}
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	City->City = Data.Get();
	const auto OpenNow = [&](const double Hour)
	{
		int32 Open = 0;
		for (const FDreamCityShop& Shop : Each)
		{
			Open += DreamCity::Life::IsOpen(&World.Get(), *Data, Shop.Shop, Hour) ? 1 : 0;
		}
		return Open;
	};

	// Three in the morning, by their hours: shut, as their material draws them.
	Agents->SetHourOfDay(3.0f);
	Shops->Tick(0.0f);
	Shops->Tick(0.0f);
	TestEqual(TEXT("by their hours, at three in the morning none open"), OpenNow(3.0), 0);
	TestTrue(TEXT("their shutters as their material has them"), Shops->NumShuttersHidden() == 0 && Shops->NumShuttersDown() == 0);

	// Every one open at every hour: open, and their shutters up -- over their material, where it draws them by their hours alone.
	FDreamCityAmbience Open = Ambience->GetAmbience();
	Open.bShopsAlwaysOpen = true;
	Ambience->SetAmbience(Open);
	Shops->Tick(0.0f);
	TestEqual(TEXT("every shop open at three in the morning"), OpenNow(3.0), Each.Num());
	const bool bKnown = DreamCity::Ambience::MaterialsKnowShopsAlwaysOpen();
	TestEqual(FString::Printf(TEXT("their shutters up (%s)"), bKnown ? TEXT("as their materials draw them") : TEXT("hidden over their materials")),
		Shops->NumShuttersHidden(), bKnown ? 0 : Shutters.Count);
	TestEqual(TEXT("none down"), Shops->NumShuttersDown(), 0);
	// One a game set shut stays shut.
	Shops->SetShopState(*Data, Each[0].Shop, EDreamCityShopState::Closed);
	TestFalse(TEXT("but one a game set shut"), DreamCity::Life::IsOpen(&World.Get(), *Data, Each[0].Shop, 3.0));
	Shops->SetShopState(*Data, Each[0].Shop, EDreamCityShopState::Auto);

	// Their signs and fronts lit as open, on the CPU and in what the materials are made with.
	const float Hours = static_cast<float>(DreamCity::Life::HoursCode({ { 10.0f, 21.0f } }));
	const FVector3f Sign(0.0f, 0.9f, Hours);
	const FVector3f Front(Windows::Shop, 0.5f, Hours);
	TestTrue(TEXT("by its hours its sign dark at three and its front"), !DreamCity::Night::WindowLit(Sign, 0.0f, 3.0) && !DreamCity::Night::WindowLit(Front, 0.0f, 3.0));
	TestTrue(TEXT("every shop open: lit"), DreamCity::Night::WindowLit(Sign, 0.0f, 3.0, true) && DreamCity::Night::WindowLit(Front, 0.0f, 3.0, true));
	const FVector3f Shutter(Windows::WhileShut, 0.3f, Hours);
	const FVector3f Out(Windows::WhileOpen, 0.3f, Hours);
	TestTrue(TEXT("by its hours its shutter down at three, what is out while open in"), DreamCity::Life::ShownAt(Shutter, 3.0) == 1.0f && DreamCity::Life::ShownAt(Out, 3.0) == 0.0f);
	TestTrue(TEXT("every shop open: its shutter up, what is out out"), DreamCity::Life::ShownAt(Shutter, 3.0, true) == 0.0f && DreamCity::Life::ShownAt(Out, 3.0, true) == 1.0f);
	TestTrue(TEXT("the material code asks the collection, as made with it"), DreamCity::Night::WindowLitCode(true).Contains(TEXT("ShopsAlwaysOpen > 0.5"))
		&& DreamCity::Life::ShownCode(true).Contains(TEXT("ShopsAlwaysOpen > 0.5")));
	TestFalse(TEXT("and not unless made with it, as v3"), DreamCity::Night::WindowLitCode().Contains(TEXT("ShopsAlwaysOpen")) || DreamCity::Life::ShownCode().Contains(TEXT("ShopsAlwaysOpen")));

	// By their hours again: shut, the shutters put back.
	Open.bShopsAlwaysOpen = false;
	Ambience->SetAmbience(Open);
	Shops->Tick(0.0f);
	TestEqual(TEXT("by their hours again: none open"), OpenNow(3.0), 0);
	TestTrue(TEXT("the shutters put back"), Shops->NumShuttersHidden() == 0 && Shops->NumShuttersDown() == 0);
	return true;
}
}

#endif
