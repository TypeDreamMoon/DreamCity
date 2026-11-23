// Copyright DreamMoon. All Rights Reserved.

// The windows and signs of a city by the hour (Life.md, Windows and signs): a home's windows lit household by household, as
// the routine the household keeps has it at home, as many homes' in all as the table always lit; a shop's front all of it
// while its shop is open and a tenth of the shut ones' still; a shop's sign's raised letters while it is open and half of them
// all night; each shop's hours given its front's windows as the bake makes them and as its lot grows again.

#include "DreamCityBuildings.h"
#include "DreamCityData.h"
#include "DreamCityGrammarVM.h"
#include "DreamCityLife.h"
#include "DreamCityNight.h"
#include "DreamCityProject.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "Interaction/DreamCityDoorFixture.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLifeWindowsTests
{
	float Unit(FRandomStream& Stream)
	{
		return static_cast<float>(Stream.GetUnsignedInt() >> 8) / 16777216.0f;
	}

	/** The door town's houses with windows: their ground floor's last bay a shop's front, and floors of 3 m panes over it. */
	UDreamCityData* BakeWindowTown(FAutomationTestBase& Test)
	{
		DreamCityTests::FFileTable Files = DreamCityTests::SmallFiles();
		FString Grammar = DreamCityTests::Doors::Grammar;
		Grammar = Grammar.Replace(TEXT("Upper(Size = 1m, Scalable) -> mesh(Kit.Panel, Fit = Stretch)"),
			TEXT("Upper(Size = 1m, Scalable) -> split(Y) \"[Storey]*\"\n    Storey(Size = 3m) -> split(X) \"[Pane]*\"\n    Pane(Size = 3m) -> mesh(Kit.Window, Fit = Stretch)"));
		Grammar = Grammar.Replace(TEXT("Rest(Size = 1m, Scalable) -> mesh(Kit.Panel, Fit = Stretch)"), TEXT("Rest(Size = 1m, Scalable) -> mesh(Kit.Window, Fit = Stretch)"));
		FString Kit = DreamCityTests::Doors::Kit;
		Kit = Kit.Replace(TEXT("    Panel   { Size = (3m, 3m, 20cm); }"), TEXT("    Panel   { Size = (3m, 3m, 20cm); }\n    Window  { Size = (3m, 3m, 10cm); Tags = \"window\"; }"));
		Files.Texts[TEXT("Lib/grammars/Box.dcg")] = Grammar;
		Files.Texts[TEXT("Lib/kits/Box.dck")] = Kit;
		FString& City = Files.Texts[TEXT("Cities/Small.dct")];
		City = City.Replace(TEXT("        Grammar = Box;"), TEXT("        Grammar = Box;\n        Shops = { Cafe: 1 };\n        Use = Shop;"));
		const FDreamCityCompiledCity Compiled = DreamCity::Project::CompileCity(TEXT("Cities/Small.dct"), DreamCityTests::SmallSources(Files));
		for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				Test.AddError(Diagnostic.ToString());
			}
		}
		if (Compiled.HasErrors())
		{
			return nullptr;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(Compiled);
		UDreamCityData* Data = NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient);
		DreamCity::Project::Bake(Compiled, Built, *Data, [](const FString&) { return true; });
		return Data;
	}
}

namespace DreamCityLifeWindowsTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeHomeWindowsTest, "DreamCity.Life.Windows.AHomesWindowsAreLitByItsHouseholdAsManyAsEver",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeHomeWindowsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Night;
	namespace Windows = DreamCity::Windows;
	// The routines a home's windows go by are the library's, in its order, by its shares.
	const FDreamCityLife& Library = DreamCity::Life::LibraryDefault();
	const TCHAR* const Names[] = { TEXT("Worker"), TEXT("Student"), TEXT("Idler"), TEXT("Staff"), TEXT("Nightowl"), TEXT("NightShift") };
	const TConstArrayView<float> Shares = RoutineShares();
	bool bLibrary = Shares.Num() == UE_ARRAY_COUNT(Names);
	for (int32 Index = 0; bLibrary && Index < Shares.Num(); ++Index)
	{
		const FDreamCityRoutine* Routine = Library.Routines.FindByPredicate([&](const FDreamCityRoutine& Each) { return Each.Name == Names[Index]; });
		bLibrary = Routine && FMath::IsNearlyEqual(Routine->Share, Shares[Index]);
	}
	TestTrue(TEXT("the library's routines, by its shares"), bLibrary);

	// As many homes lit in all, by their routines' shares, as the table lit, at every quarter of an hour.
	double Worst = 0.0;
	for (int32 Quarter = 0; Quarter < 96; ++Quarter)
	{
		const double Hour = Quarter * 0.25;
		double All = 0.0;
		for (int32 Routine = 0; Routine < Shares.Num(); ++Routine)
		{
			All += Shares[Routine] * RoutineHomeShare(Routine, Hour);
		}
		Worst = FMath::Max(Worst, FMath::Abs(All - WindowShare(Windows::Home, Hour)));
	}
	TestTrue(FString::Printf(TEXT("as many homes as the table at every hour (worst %.4f)"), Worst), Worst < 0.01);
	TestTrue(TEXT("a nightowl's lights on at two, a worker's off"), RoutineHomeShare(4, 2.0) > 0.4f && RoutineHomeShare(0, 2.0) < 0.1f);
	TestTrue(TEXT("a worker's on at eight in the evening, a night shift's off"), RoutineHomeShare(0, 20.0) > 0.7f && RoutineHomeShare(5, 21.0) < 0.1f);

	// A household's windows all lit or none -- of many households, as many lit as the table says.
	FRandomStream Stream(20261123);
	for (const double Hour : { 2.0, 8.0, 21.0 })
	{
		int32 Lit = 0;
		int32 Split = 0;
		constexpr int32 Households = 20000;
		for (int32 Index = 0; Index < Households; ++Index)
		{
			const float Household = Unit(Stream);
			int32 Windows = 0;
			for (int32 Window = 0; Window < 4; ++Window)
			{
				Windows += WindowLit(FVector3f(Windows::Home, Unit(Stream), Household), static_cast<float>(Window * 100), Hour) ? 1 : 0;
			}
			Lit += Windows == 4 ? 1 : 0;
			Split += Windows > 0 && Windows < 4 ? 1 : 0;
		}
		TestEqual(FString::Printf(TEXT("a household lit whole or not at all at %.0f"), Hour), Split, 0);
		TestEqual(FString::Printf(TEXT("as many lit at %.0f as the table"), Hour), static_cast<float>(Lit) / Households, WindowShare(Windows::Home, Hour), 0.02f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeShopWindowsTest, "DreamCity.Life.Windows.AShopsFrontAndSignsKeepItsHours",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeShopWindowsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::Night;
	namespace Windows = DreamCity::Windows;
	const uint32 Code = DreamCity::Life::HoursCode({ { 7.0f, 21.0f } });
	const float Hours = static_cast<float>(Code);
	TestTrue(TEXT("an hours code is a float to the bit, and 1 or more"), static_cast<uint32>(Hours) == Code && Hours >= 1.0f);

	// A shop's front: all of it while open; of the shut ones, a tenth by their buildings' randoms.
	FRandomStream Stream(1123);
	int32 Open = 0;
	int32 Shut = 0;
	constexpr int32 Fronts = 20000;
	for (int32 Index = 0; Index < Fronts; ++Index)
	{
		const FVector3f Light(Windows::Shop, Unit(Stream), Hours);
		Open += WindowLit(Light, 0.0f, 12.0) && WindowLit(Light, 0.0f, 7.0) && WindowLit(Light, 0.0f, 20.9) ? 1 : 0;
		Shut += WindowLit(Light, 0.0f, 21.0) ? 1 : 0;
		TestTrue(TEXT("shut as one at 23 and at 6"), WindowLit(Light, 0.0f, 23.0) == WindowLit(Light, 0.0f, 6.0));
	}
	TestEqual(TEXT("every front lit while its shop is open"), Open, Fronts);
	TestEqual(TEXT("a tenth of the shut ones' still"), static_cast<float>(Shut) / Fronts, 0.1f, 0.01f);

	// A front a city baked before keeps no hours: as the table.
	int32 Table = 0;
	for (int32 Index = 0; Index < Fronts; ++Index)
	{
		Table += WindowLit(FVector3f(Windows::Shop, Unit(Stream), Unit(Stream)), 0.0f, 22.0) ? 1 : 0;
	}
	TestEqual(TEXT("one baked before, as the table"), static_cast<float>(Table) / Fronts, WindowShare(Windows::Shop, 22.0), 0.02f);

	// A sign's raised letters keeping its hours: lit while open, half of them all night; a piece keeping none, no window.
	int32 SignsShut = 0;
	for (int32 Index = 0; Index < Fronts; ++Index)
	{
		const FVector3f Light(0.0f, Unit(Stream), Hours);
		TestTrue(TEXT("a sign lit while its shop is open"), WindowLit(Light, 0.0f, 12.0));
		SignsShut += WindowLit(Light, 0.0f, 23.5) ? 1 : 0;
	}
	TestEqual(TEXT("half of the shut ones' signs lit all night"), static_cast<float>(SignsShut) / Fronts, 0.5f, 0.02f);
	TestFalse(TEXT("a piece keeping no hours is no window"), WindowLit(FVector3f(0.0f, 0.3f, 0.0f), 0.0f, 12.0));
	const FVector3f Sign(0.0f, DreamCity::Life::SignRandom(FDreamCityId(EDreamCityIdKind::Lot, 7)), Hours);
	TestEqual(TEXT("a shop's signs one random, its lot's"), Sign.Y, DreamCity::Life::SignRandom(FDreamCityId(EDreamCityIdKind::Lot, 7)));

	// A sign's letters keep their light as a piece of a lot: the hours with no window's use.
	FDreamCityPlacedPiece Piece;
	Piece.Mesh = TEXT("/Game/Letter");
	Piece.Light = Sign;
	TArray<FDreamCityInstanceGroup> Groups;
	TArray<FDreamCitySurfaceMesh> Surfaces;
	FDreamCityBuildingTarget Target(Surfaces, Groups);
	Target.AddPiece(Piece, FDreamCityId(EDreamCityIdKind::Lot, 7));
	TestTrue(TEXT("kept as the piece's light"), Groups.Num() == 1 && Groups[0].Lights.Num() == 1 && Groups[0].Lights[0] == Sign);

	// The hours stamped on a lot's shop's front alone.
	TArray<FDreamCityGrammarInstance> Instances;
	Instances.AddDefaulted(3);
	Instances[0].Light = FVector3f(Windows::Shop, 0.4f, 0.2f);
	Instances[1].Light = FVector3f(Windows::Home, 0.4f, 0.3f);
	DreamCity::Life::StampHours(Instances, Code, FDreamCityId(EDreamCityIdKind::Lot, 7));
	TestTrue(TEXT("its front's windows keep its hours, its homes' and its walls' as they were"), Instances[0].Light.Z == Hours && Instances[1].Light.Z == 0.3f
		&& Instances[2].Light == FVector3f::ZeroVector);
	DreamCity::Life::StampHours(Instances, 0, FDreamCityId(EDreamCityIdKind::Lot, 7));
	TestEqual(TEXT("no hours, nothing stamped"), Instances[0].Light.Z, Hours);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLifeBakedWindowsTest, "DreamCity.Life.Windows.TheBakeAndALotGrownAgainGiveAShopsFrontItsHours",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLifeBakedWindowsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityLifeWindowsTests;
	namespace Windows = DreamCity::Windows;
	const TStrongObjectPtr<UDreamCityData> Data(BakeWindowTown(*this));
	if (!Data || !TestFalse(TEXT("the town has shops"), Data->Shops.IsEmpty()))
	{
		return false;
	}
	// The bake: each shop's front's windows keep its hours, every other window a random under 1; and the expansion keeps them.
	TMap<FDreamCityId, uint32> HoursOf;
	for (const FDreamCityShop& Shop : Data->Shops)
	{
		HoursOf.Add(Shop.Shop.Lot, Shop.Hours);
		TestEqual(TEXT("the expansion keeps each shop's hours"), Data->Expansion.HoursOf(Shop.Shop.Lot), Shop.Hours);
	}
	TestEqual(TEXT("and none of a lot with no shop"), Data->Expansion.HoursOf(FDreamCityId(EDreamCityIdKind::Lot, 123456789)), 0u);
	int32 Fronts = 0;
	int32 Homes = 0;
	int32 Wrong = 0;
	float Highest = 0.0f;
	for (const FDreamCityInstanceGroup& Group : Data->Instances)
	{
		for (int32 Index = 0; Index < Group.Lights.Num(); ++Index)
		{
			const FVector3f& Light = Group.Lights[Index];
			const uint32* Hours = Group.Lots.IsValidIndex(Index) ? HoursOf.Find(Group.Lots[Index]) : nullptr;
			Highest = FMath::Max(Highest, Group.Grimes.IsValidIndex(Index) ? Group.Grimes[Index].Y : 0.0f);
			// A front of a lot with no shop -- no door into one -- keeps a random of its own, as the table lights it.
			if (Light.X == Windows::Shop)
			{
				Fronts += Hours ? 1 : 0;
				Wrong += (Hours ? Light.Z == static_cast<float>(*Hours) : Light.Z < 1.0f) ? 0 : 1;
			}
			else if (Light.X == Windows::Home)
			{
				++Homes;
				Wrong += Light.Z < 1.0f ? 0 : 1;
			}
		}
	}
	TestTrue(FString::Printf(TEXT("the town's shops' fronts and homes (%d, %d, the highest window %.0f cm up)"), Fronts, Homes, Highest), Fronts > 0 && Homes > 0);
	TestEqual(TEXT("each front its shop's hours, each home a household's random"), Wrong, 0);

	// A lot grown again from the asset, as at run time: its front's windows its shop's hours, as the bake gave them.
	const FDreamCityShop& Shop = Data->Shops[0];
	const FDreamCityLot* Lot = Data->Lots.FindByPredicate([&Shop](const FDreamCityLot& Each) { return Each.Id == Shop.Shop.Lot; });
	if (TestNotNull(TEXT("the shop's lot"), Lot))
	{
		const FDreamCityBuilding Grown = DreamCity::GrowBuilding(*Lot, Data->Expansion);
		int32 Grew = 0;
		int32 Off = 0;
		for (const FDreamCityPlacedPiece& Piece : Grown.Pieces)
		{
			if (Piece.Light.X == Windows::Shop)
			{
				++Grew;
				Off += Piece.Light.Z == static_cast<float>(Shop.Hours) ? 0 : 1;
			}
		}
		TestTrue(FString::Printf(TEXT("grown again, its front's windows its shop's hours (%d)"), Grew), Grew > 0 && Off == 0);
	}

	// Lit as the shop is open: at noon every front, at 23 all but some of the shut ones'.
	int32 Noon = 0;
	int32 Late = 0;
	for (const FDreamCityInstanceGroup& Group : Data->Instances)
	{
		for (int32 Index = 0; Index < Group.Lights.Num(); ++Index)
		{
			if (Group.Lights[Index].X == Windows::Shop && Group.Lights[Index].Z >= 1.0f)
			{
				Noon += DreamCity::Night::WindowLit(Group.Lights[Index], 0.0f, 12.0) ? 1 : 0;
				Late += DreamCity::Night::WindowLit(Group.Lights[Index], 0.0f, 23.0) ? 1 : 0;
			}
		}
	}
	TestEqual(TEXT("every front lit at noon"), Noon, Fronts);
	TestTrue(FString::Printf(TEXT("few at 23 (%d of %d)"), Late, Fronts), Late < Fronts / 2);
	return true;
}
}

#endif
