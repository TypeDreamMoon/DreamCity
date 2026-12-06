// Copyright DreamMoon. All Rights Reserved.

// A city's shops (Life.md, Shops): each shop keeps its category's hours as the library, the city's life block and its district
// give them, a little late as its seed says, past midnight and in two spans; one answer for its doors, its light and the
// crowd on its street -- set open or shut by a game over its hours, kept over a save -- and its doors told as it opens and
// shuts, a frame's at once; and a life block written wrong said so.

#include "DreamCityActor.h"
#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdLevels.h"
#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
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
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeShopsTests
{
	/** The door town, its lots shops selling Sells, with Life and District added to its .dct: its compile, and its bake. */
	FDreamCityCompiledCity CompileTown(const TCHAR* Sells, const TCHAR* Life, const TCHAR* District)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = DreamCityTests::Doors::Grammar;
		Files.Texts[TEXT("Lib/kits/Box.dck")] = DreamCityTests::Doors::Kit;
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("        Grammar = Box;"), *FString::Printf(TEXT("        Grammar = Box;\n        Shops = { %s: 1 };\n%s"), Sells, District));
		const int32 End = City.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		City.InsertAt(End, FString(Life) + TEXT("\n"));
		return DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
	}

	UDreamCityData* BakeTown(FAutomationTestBase& Test, const TCHAR* Sells = TEXT("Cafe"), const TCHAR* Life = TEXT(""), const TCHAR* District = TEXT(""))
	{
		const FDreamCityCompiledCity City = CompileTown(Sells, Life, District);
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
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(City, Built, *Data, [](const FString&) { return true; });
		return Data;
	}

	/** Whether every shop of a city keeps From .. To, each a little late as its seed says, and sells Category. */
	bool AllKeep(const UDreamCityData& Data, const FName Category, const float From, const float To, int32& OutShops)
	{
		OutShops = Data.Shops.Num();
		bool bAll = OutShops > 0;
		for (const FDreamCityShop& Shop : Data.Shops)
		{
			const float Late = DreamCity::Life::LateQuarters(Shop.Seed) * 0.25f;
			const TArray<FVector2f, TInlineAllocator<2>> Spans = DreamCity::Life::SpansOf(Shop.Hours);
			bAll &= Shop.Category == Category && Spans.Num() == 1 && FMath::IsNearlyEqual(Spans[0].X, FMath::Fmod(From + Late, 24.0f), 1e-3f)
				&& FMath::IsNearlyEqual(Spans[0].Y - Spans[0].X, To - From, 1e-3f) && !Shop.Doors.IsEmpty();
			for (const int32 Door : Shop.Doors)
			{
				bAll &= Data.Connections.IsValidIndex(Door) && Data.Connections[Door].Door == EDreamCityDoorKind::Shop && Data.Connections[Door].Lot == Shop.Shop.Lot;
			}
		}
		return bAll;
	}
}

namespace DreamCityLifeShopsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShopHoursTest, "DreamCity.Life.Shops.AShopKeepsItsCategorysHoursAsTheCityAndItsDistrictGiveThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShopHoursTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Life;
	// Hours as a code and back: a span, one past midnight, two, the whole day, one longer than a span holds, a little late.
	const auto Open = [](const TArray<FVector2f>& Spans, const double Hour, const int32 Late = 0) { return IsOpenAt(HoursCode(Spans, Late), Hour); };
	TestTrue(TEXT("7 to 21: open at 7 and just before 21"), Open({ { 7.0f, 21.0f } }, 7.0) && Open({ { 7.0f, 21.0f } }, 20.99));
	TestFalse(TEXT("shut at 21 and just before 7"), Open({ { 7.0f, 21.0f } }, 21.0) || Open({ { 7.0f, 21.0f } }, 6.99));
	TestTrue(TEXT("18 to 2: open at half past one"), Open({ { 18.0f, 26.0f } }, 1.5) && Open({ { 18.0f, 2.0f } }, 1.5));
	TestFalse(TEXT("shut at 2 and at 17"), Open({ { 18.0f, 26.0f } }, 2.0) || Open({ { 18.0f, 26.0f } }, 17.0));
	TestTrue(TEXT("11 to 14 and 17 to 22: open at noon and at 8"), Open({ { 11.0f, 14.0f }, { 17.0f, 22.0f } }, 12.0) && Open({ { 11.0f, 14.0f }, { 17.0f, 22.0f } }, 20.0));
	TestFalse(TEXT("shut between"), Open({ { 11.0f, 14.0f }, { 17.0f, 22.0f } }, 15.0));
	TestTrue(TEXT("the whole day, at 4 in the morning"), Open({ { 0.0f, 24.0f } }, 4.0));
	TestTrue(TEXT("6 to 23, longer than a span holds: open at 22"), Open({ { 6.0f, 23.0f } }, 22.5) && !Open({ { 6.0f, 23.0f } }, 23.25));
	TestTrue(TEXT("half an hour late: open at 21:15, shut at 7:15"), Open({ { 7.0f, 21.0f } }, 21.25, 2) && !Open({ { 7.0f, 21.0f } }, 7.25, 2));
	TestTrue(TEXT("a code is 24 bits"), HoursCode({ { 18.0f, 26.0f }, { 11.0f, 14.0f } }, 2) < (1u << 24));
	TestEqual(TEXT("no hours, no code"), static_cast<int64>(HoursCode({})), int64(0));
	int32 Lates[3] = { 0, 0, 0 };
	for (int32 Seed = 0; Seed < 300; ++Seed)
	{
		FDreamCityShopId Each;
		Each.Lot = FDreamCityId(EDreamCityIdKind::Lot, Seed);
		++Lates[LateQuarters(ShopSeed(Each))];
	}
	TestTrue(FString::Printf(TEXT("shops late by none, a quarter and a half hour alike (%d, %d, %d)"), Lates[0], Lates[1], Lates[2]), Lates[0] > 60 && Lates[1] > 60 && Lates[2] > 60);

	// The hours a category keeps: the district's, else the city's, else the library's, else Retail's.
	FDreamCityLife Life = LibraryDefault();
	TestTrue(TEXT("the library's cafes 7 to 21"), HoursOf(Life, TEXT("Cafe")) && HoursOf(Life, TEXT("Cafe"))->Spans == TArray<FVector2f>({ { 7.0f, 21.0f } }));
	FDreamCityLife Given;
	Given.Hours.Add({ TEXT("Cafe"), { { 8.0f, 20.0f } } });
	FDreamCityLifeDistrict& Old = Given.Districts.AddDefaulted_GetRef();
	Old.District = TEXT("Old");
	Old.Hours.Add({ TEXT("Cafe"), { { 9.0f, 18.0f } } });
	Over(Life, Given);
	TestTrue(TEXT("the city's over the library's"), HoursOf(Life, TEXT("Cafe"))->Spans == TArray<FVector2f>({ { 8.0f, 20.0f } }));
	TestTrue(TEXT("a district's over the city's"), HoursOf(Life, TEXT("Cafe"), TEXT("Old"))->Spans == TArray<FVector2f>({ { 9.0f, 18.0f } }));
	TestTrue(TEXT("a bar still the library's"), HoursOf(Life, TEXT("Bar"))->Spans == TArray<FVector2f>({ { 18.0f, 26.0f } }));
	TestTrue(TEXT("what none gives hours keeps Retail's"), HoursOf(Life, TEXT("Hatter")) && HoursOf(Life, TEXT("Hatter"))->Category == Retail);

	// Baked: each shop of the town what it sells, its hours as the city, its district and the library give them, its doors.
	int32 Shops = 0;
	const TStrongObjectPtr<UDreamCityData> Library(DreamCityLifeShopsTests::BakeTown(*this));
	TestTrue(FString::Printf(TEXT("the library's hours (%d shops)"), Library ? Library->Shops.Num() : 0), Library && AllKeep(*Library, TEXT("Cafe"), 7.0f, 21.0f, Shops));
	TestTrue(TEXT("and its life kept with it, the library's whole"), Library && HoursOf(Library->Life, TEXT("Bar")) && !Library->Life.Routines.IsEmpty());
	const TStrongObjectPtr<UDreamCityData> Citys(DreamCityLifeShopsTests::BakeTown(*this, TEXT("Cafe"), TEXT("    life { Hours = { Cafe: 8 .. 20 }; }")));
	TestTrue(TEXT("the city's hours"), Citys && AllKeep(*Citys, TEXT("Cafe"), 8.0f, 20.0f, Shops));
	const TStrongObjectPtr<UDreamCityData> Districts(DreamCityLifeShopsTests::BakeTown(*this, TEXT("Cafe"), TEXT("    life { Hours = { Cafe: 8 .. 20 }; }"), TEXT("        Hours = { Cafe: 9 .. 18 };\n")));
	TestTrue(TEXT("its district's"), Districts && AllKeep(*Districts, TEXT("Cafe"), 9.0f, 18.0f, Shops));
	const TStrongObjectPtr<UDreamCityData> Hatters(DreamCityLifeShopsTests::BakeTown(*this, TEXT("Hatter")));
	TestTrue(TEXT("a category none gives hours keeps Retail's"), Hatters && AllKeep(*Hatters, TEXT("Hatter"), 10.0f, 21.0f, Shops));
	if (Citys)
	{
		const FDreamCityShop& First = Citys->Shops[0];
		TestTrue(TEXT("a shop found by its lot and its door"), ShopOf(*Citys, First.Shop.Lot) == &First && ShopOfDoor(*Citys, First.Doors[0]) == &First);
		TestTrue(TEXT("open at noon, shut at 10 at night"), IsOpen(nullptr, *Citys, First.Shop, 12.0) && !IsOpen(nullptr, *Citys, First.Shop, 22.0));
	}

	// A city baked before shops were: its shops made up from its lots with shops, of Retail's hours; it says it lacks them.
	if (Citys)
	{
		UDreamCityData* Before = DuplicateObject(Citys.Get(), GetTransientPackage());
		Before->Shops.Reset();
		Before->Life = FDreamCityLife();
		++Before->Revision;
		const TConstArrayView<FDreamCityShop> MadeUp = ShopsOf(*Before);
		TestEqual(TEXT("as many shops made up"), MadeUp.Num(), Citys->Shops.Num());
		TestTrue(TEXT("each of Retail's hours"), !MadeUp.IsEmpty() && SpansOf(MadeUp[0].Hours).Num() == 1 && MadeUp[0].Category == Retail);
		TestTrue(TEXT("going by the library's life"), &LifeOf(*Before) == &LibraryDefault());
		TestTrue(TEXT("and an old asset says it lacks them"), Before->LackingSince(57).ContainsByPredicate([](const FString& Each) { return Each.Contains(TEXT("routines")); }));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShopAnswerTest, "DreamCity.Life.Shops.TheDoorsTheLightsAndTheCrowdTakeOneAnswer",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShopAnswerTest::RunTest(const FString& Parameters)
{
	const TStrongObjectPtr<UDreamCityData> Data(DreamCityLifeShopsTests::BakeTown(*this));
	if (!Data || !TestTrue(TEXT("the town has shops"), !Data->Shops.IsEmpty()))
	{
		return false;
	}
	DreamCityTests::FPhysicsWorld World;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(&World.Get());
	UDreamCityInteractionSubsystem* Interaction = UDreamCityInteractionSubsystem::Get(&World.Get());
	UDreamCityShopsSubsystem* Shops = UDreamCityShopsSubsystem::Get(&World.Get());
	const TArray<int32> Doors = DreamCityTests::Doors::ItemsOf(*Data, TEXT("Door"));
	if (!TestTrue(TEXT("a game world has the city's agents, interaction and shops"), Agents && Interaction && Shops) || !TestFalse(TEXT("and the town its shops' doors"), Doors.IsEmpty()))
	{
		return false;
	}
	FDreamCityDoorQuery Query;
	TestTrue(TEXT("a shop's door"), Interaction->QueryDoor(*Data, Doors[0], Query) && Query.Kind == EDreamCityDoorKind::Shop);
	const FDreamCityShop* Shop = DreamCity::Life::ShopOfDoor(*Data, Query.Connection);
	if (!TestNotNull(TEXT("its shop"), Shop))
	{
		return false;
	}
	const FDreamCityShopId Id = Shop->Shop;

	// Its door as its hours say, the shop's say; from inside, the interaction's own.
	const FDreamCitySpotUser Player = FDreamCitySpotUser::OfPlayer(0);
	EDreamCityDoorLayer SaidBy = EDreamCityDoorLayer::Game;
	Agents->SetHourOfDay(12.0f);
	TestTrue(TEXT("open at noon, the shop saying so"), Interaction->IsDoorLocked(*Data, Doors[0], Player, EDreamCityDoorSide::Outside, &SaidBy) == EDreamCityDoorAccess::Open
		&& SaidBy == EDreamCityDoorLayer::Shop);
	TestTrue(TEXT("and the shop open now"), Shops->IsOpenNow(*Data, Id));
	Agents->SetHourOfDay(22.5f);
	TestTrue(TEXT("locked at half past ten at night"), Interaction->IsDoorLocked(*Data, Doors[0], Player, EDreamCityDoorSide::Outside, &SaidBy) == EDreamCityDoorAccess::Locked
		&& SaidBy == EDreamCityDoorLayer::Shop);
	TestTrue(TEXT("from inside, out, as the interaction has it"), Interaction->IsDoorLocked(*Data, Doors[0], Player, EDreamCityDoorSide::Inside, &SaidBy) == EDreamCityDoorAccess::Open
		&& SaidBy == EDreamCityDoorLayer::Default);
	Shops->HoldOpen(*Data, Id, true);
	TestTrue(TEXT("held open by a room, still shut"), Shops->IsHeldOpen(Id) && !Shops->IsOpenNow(*Data, Id)
		&& Interaction->IsDoorLocked(*Data, Doors[0], Player) == EDreamCityDoorAccess::Locked);
	Shops->HoldOpen(*Data, Id, false);

	// Set by a game over its hours: every answer the same.
	Shops->SetShopState(*Data, Id, EDreamCityShopState::Open);
	TestTrue(TEXT("set open at night: its door open"), Interaction->IsDoorLocked(*Data, Doors[0], Player) == EDreamCityDoorAccess::Open && Shops->IsOpenNow(*Data, Id)
		&& DreamCity::Life::IsOpen(&World.Get(), *Data, Id, 22.5));
	Agents->SetHourOfDay(12.0f);
	Shops->SetShopState(*Data, Id, EDreamCityShopState::Closed);
	TestTrue(TEXT("set shut at noon: its door locked"), Interaction->IsDoorLocked(*Data, Doors[0], Player) == EDreamCityDoorAccess::Locked && !Shops->IsOpenNow(*Data, Id));
	TestEqual(TEXT("as it was set"), Shops->GetShopState(Id), EDreamCityShopState::Closed);

	// Kept over a save, written as a game writes it.
	FDreamCityAgentsState State = Agents->CaptureState();
	TArray<uint8> Bytes;
	{
		FMemoryWriter Writer(Bytes);
		FObjectAndNameAsStringProxyArchive Names(Writer, false);
		Names.ArIsSaveGame = true;
		FDreamCityAgentsState::StaticStruct()->SerializeItem(Names, &State, nullptr);
	}
	Shops->SetShopState(*Data, Id, EDreamCityShopState::Auto);
	TestEqual(TEXT("as its hours say again"), Shops->GetShopState(Id), EDreamCityShopState::Auto);
	FDreamCityAgentsState Back;
	{
		FMemoryReader Reader(Bytes);
		FObjectAndNameAsStringProxyArchive Names(Reader, false);
		Names.ArIsSaveGame = true;
		FDreamCityAgentsState::StaticStruct()->SerializeItem(Names, &Back, nullptr);
	}
	Agents->RestoreState(Back);
	TestEqual(TEXT("taken back from the save: shut as set"), Shops->GetShopState(Id), EDreamCityShopState::Closed);
	Shops->SetShopState(*Data, Id, EDreamCityShopState::Auto);

	// The crowd of a street with its shops: as many of them open as are.
	FDreamCityCrowdLevels Levels;
	Levels.Night = 0.6f;
	const uint32 Day = DreamCity::Life::HoursCode({ { 7.0f, 21.0f } });
	const uint32 Late = DreamCity::Life::HoursCode({ { 18.0f, 26.0f } });
	TestEqual(TEXT("both open at 7 in the evening: all of it"), DreamCity::CrowdLevels::AtHour(Levels, { Day, Late }, 19.0), 1.0, 1e-6);
	TestEqual(TEXT("one open at 10 at night: 0.4 and half 0.6"), DreamCity::CrowdLevels::AtHour(Levels, { Day, Late }, 22.0), 0.7, 1e-6);
	TestEqual(TEXT("none at 4 in the morning: 0.4"), DreamCity::CrowdLevels::AtHour(Levels, { Day, Late }, 4.0), 0.4, 1e-6);

	// Its doors told as it shuts: a frame's at once, the ones that shut alone.
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	City->City = Data.Get();
	int32 Told = 0;
	int32 Wholes = 0;
	const FDelegateHandle Listening = Interaction->OnDoorAccessChanged.AddLambda([&](const UDreamCityData*, const TConstArrayView<int32> Items) { (Items.IsEmpty() ? Wholes : Told) += 1; });
	Agents->SetHourOfDay(20.9f);
	Shops->Tick(0.0f);
	const int32 Before = Shops->GetDoorsTold();
	Told = Wholes = 0;
	int32 Frames = 0;
	for (float Hour = 20.9f; Hour < 21.6f; Hour += 0.05f)
	{
		Agents->SetHourOfDay(Hour);
		Shops->Tick(0.0f);
		++Frames;
	}
	int32 ShopDoors = 0;
	for (const FDreamCityShop& Each : Data->Shops)
	{
		ShopDoors += Each.Doors.Num();
	}
	TestEqual(TEXT("every shop's doors told once as it shut, between 9 and half past"), Shops->GetDoorsTold() - Before, ShopDoors);
	TestTrue(FString::Printf(TEXT("told a frame at a time, never every door (%d of %d frames, %d whole)"), Told, Frames, Wholes), Told > 0 && Told <= Frames && Wholes == 0);
	Agents->SetHourOfDay(3.0f);
	Shops->Tick(0.0f);
	TestEqual(TEXT("the time jumped: every door told at once"), Wholes, 1);
	Interaction->OnDoorAccessChanged.Remove(Listening);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShopLightTest, "DreamCity.Life.Shops.AShopShutGivesItsFrontsLightToTheStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShopLightTest::RunTest(const FString& Parameters)
{
	// Two shops' fronts, one open late and one not, and street lights along the way.
	DreamCityTests::FPhysicsWorld World;
	UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
	for (int32 Index = 0; Index < 6; ++Index)
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(1000.0 * Index, 0.0, 600.0);
	}
	for (int32 Index = 0; Index < 2; ++Index)
	{
		FDreamCityPoint& Point = Data->Points.AddDefaulted_GetRef();
		Point.Tags = { DreamCity::PointTags::Light };
		Point.Location = FVector(500.0 + 1000.0 * Index, 600.0, 360.0);
		Point.Lot = FDreamCityId(EDreamCityIdKind::Lot, 100 + Index);
		FDreamCityShop& Shop = Data->Shops.AddDefaulted_GetRef();
		Shop.Shop.Lot = Point.Lot;
		Shop.Hours = DreamCity::Life::HoursCode({ { 10.0f, Index == 0 ? 23.0f : 21.0f } });
	}
	Data->NightLight = FDreamCityNightLight{ 1.0f, 1.0f, 1.0f, 2 };
	ADreamCityActor* City = World.Get().SpawnActor<ADreamCityActor>();
	if (!TestNotNull(TEXT("a city"), City) || !TestNotNull(TEXT("its night"), City->Night.Get()))
	{
		return false;
	}
	City->City = Data;
	UDreamCityNightComponent& Night = *City->Night;
	Night.bFollowSun = false;
	Night.bFollowClock = false;
	Night.bSetMaterials = false;
	Night.MaxLights = 5;
	Night.Hour = 20.75f;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TestEqual(TEXT("both shops open at a quarter to nine: both their fronts lit"), Night.ShopLightsShown(), 2);
	Night.Hour = 22.0f;
	Night.Refresh(FVector(-500.0, 0.0, 200.0));
	TestEqual(TEXT("at ten one shut: its front dark"), Night.ShopLightsShown(), 1);
	TestEqual(TEXT("and its light the street's"), Night.LightsShown(), 5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeBlockTest, "DreamCity.Life.Shops.ALifeBlockWrittenWrongIsSaidSo",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeBlockTest::RunTest(const FString& Parameters)
{
	namespace Codes = DreamCity::DctCodes;
	const auto Said = [](const FDreamCityCompiledCity& City, const TCHAR* Code)
	{
		return City.Diagnostics.ContainsByPredicate([Code](const FDreamCityDiagnostic& Each) { return Each.Code == Code; });
	};
	// Written right: none said, and the city's life its own over the library's.
	const FDreamCityCompiledCity Right = DreamCityLifeShopsTests::CompileTown(TEXT("Cafe"), TEXT(R"(    life {
        Hours = { Cafe: 8 .. 20, Noodles: (11 .. 14, 17 .. 22) };
        Parking = { Home: (30%, 90%) };
        routine Worker {
            Share = 45%;
            Jitter = 40min;
            commute(7 .. 9, Office, Station);
            work(9 .. 17);
            night(17 .. 22, Bar, Share = 20%);
            home(17 .. 7);
        }
    })"), TEXT("        Routines = { Worker: 30% };\n"));
	for (const FDreamCityDiagnostic& Each : Right.Diagnostics)
	{
		if (Each.Code.StartsWith(TEXT("DCT30")) && Each.Code != Codes::LifeHoursUnsold)
		{
			AddError(FString::Printf(TEXT("a life block written right says nothing, not: %s"), *Each.ToString()));
		}
	}
	const FDreamCityRoutine* Worker = Right.Definition.Life.Routines.FindByPredicate([](const FDreamCityRoutine& Each) { return Each.Name == TEXT("Worker"); });
	TestTrue(TEXT("its routine read: four stretches, the last past midnight, 40 minutes' jitter"), Worker && Worker->Day.Num() == 4 && Worker->Day[3].To == 31.0f
		&& FMath::IsNearlyEqual(Worker->Jitter, 40.0f) && Worker->Day[0].Goals == TArray<FName>({ TEXT("Office"), TEXT("Station") }) && FMath::IsNearlyEqual(Worker->Day[2].Share, 0.2f));
	TestTrue(TEXT("its hours and parking read"), Right.Definition.Life.Hours.Num() == 2 && Right.Definition.Life.Parking.Num() == 1
		&& Right.Definition.Life.Parking[0].Night == 0.9f);
	TestTrue(TEXT("and the district's share"), Right.Definition.Life.Districts.Num() == 1 && Right.Definition.Life.Districts[0].Shares.Num() == 1);

	// Written wrong, each said.
	const FDreamCityCompiledCity Wrong = DreamCityLifeShopsTests::CompileTown(TEXT("Cafe"), TEXT(R"(    life {
        Hours = { Cafe: 25 .. 27, Bar: (1 .. 2, 3 .. 4, 5 .. 6), Bakery: 6 .. 20, Bakery: 7 .. 21 };
        Parking = { Home: 40% };
        Weather = 3;
        routine Napper {
            Share = 120%;
            Jitter = 150min;
            nap(1 .. 2);
            home(0 .. 12);
            work(11 .. 13);
        }
        routine Napper { Share = 1%; home(0 .. 24); }
        routine Clerk { Share = 1%; staff(Before = 30min); work(9 .. 17); }
    })"), TEXT("        Routines = { Ghost: 10% };\n"));
	TestTrue(TEXT("hours of no hour, and three spans: DCT3001"), Said(Wrong, Codes::LifeHours));
	TestTrue(TEXT("a category's hours twice: DCT3008"), Said(Wrong, Codes::LifeTwice));
	TestTrue(TEXT("parking of one share: DCT3010"), Said(Wrong, Codes::LifeParking));
	TestTrue(TEXT("what a life block does not take: DCT3000"), Said(Wrong, Codes::LifeUnknown));
	TestTrue(TEXT("a jitter of two and a half hours: DCT3007"), Said(Wrong, Codes::LifeJitter));
	TestTrue(TEXT("no activity nap: DCT3005"), Said(Wrong, Codes::LifeActivity));
	TestTrue(TEXT("a day with hours bare and two things at once: DCT3004"), Said(Wrong, Codes::LifeDay));
	TestTrue(TEXT("shares not the whole: DCT3003"), Said(Wrong, Codes::LifeShares));
	TestTrue(TEXT("staff with stretches of their own: DCT3011"), Said(Wrong, Codes::LifeStaff));
	TestTrue(TEXT("a district sharing no routine there is: DCT3009"), Said(Wrong, Codes::LifeNoRoutine));
	return true;
}
}

#endif
