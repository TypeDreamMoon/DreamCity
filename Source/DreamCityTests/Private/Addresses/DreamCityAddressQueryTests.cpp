// Copyright DreamMoon. All Rights Reserved.

// A baked city's addresses asked after (DreamCity::Address): a lot's street and address, a street by its name, an address by
// its street and number, the door it is, the addresses along a street, a street's name and an address written as its street's
// numbering writes it; none of anything a city does not have, nor of a city made before addresses.

#include "Addresses/DreamCityAddressFixture.h"
#include "DreamCityAddresses.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAddressQueryTests
{
	using namespace DreamCityTests;
	using namespace DreamCityTests::Addresses;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressQueryTest, "DreamCity.Addresses.Query.EachAddressIsFoundByItsLotItsStreetAndItsNumber",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressQueryTest::RunTest(const FString& Parameters)
{
	// Two streets, 50 m a pair of numbers so that some are shared, written "12 Main Road", "12-1 Main Road".
	const FNumbered Numbered = Build(*this, Files(TEXT("Format = \"{n} {street}\"; Sub = \"{n}-{sub}\"; Odd = Left; Step = 50m;"),
		TEXT("Cross = line((0m, -50m), (0m, 50m), Class = Road);")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Numbered.City, Numbered.Built, *City, [](const FString&) { return false; });
	if (!TestTrue(TEXT("two streets and their addresses"), City->Streets.Num() == 2 && City->Addresses.Num() > 10))
	{
		return false;
	}

	// A lot's street and address.
	int32 Lots = 0;
	int32 Right = 0;
	for (int32 Lot = 0; Lot < City->Lots.Num(); ++Lot)
	{
		const FDreamCityAddress* Address = DreamCity::Address::AddressOf(*City, Lot);
		if (!Address)
		{
			continue;
		}
		++Lots;
		Right += Address == &City->Addresses[City->Lots[Lot].Address] && Address->Lot == City->Lots[Lot].Id && DreamCity::Address::StreetOf(*City, Lot) == Address->Street ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("each lot's address and street (%d of %d)"), Right, Lots), Lots > 10 && Right == Lots);

	// A street by its name.
	for (int32 Street = 0; Street < City->Streets.Num(); ++Street)
	{
		const FString& Name = City->Streets[Street].Name;
		TestEqual(FString::Printf(TEXT("street \"%s\" by its name"), *Name), DreamCity::Address::FindStreet(*City, Name), Street);
		TestEqual(TEXT("and its name"), DreamCity::Address::StreetName(*City, Street).ToString(), Name);
	}

	// Each address by its street, number and sub; its door; written.
	int32 Found = 0;
	int32 Doors = 0;
	int32 Shared = 0;
	int32 Written = 0;
	for (int32 Index = 0; Index < City->Addresses.Num(); ++Index)
	{
		const FDreamCityAddress& Address = City->Addresses[Index];
		Found += DreamCity::Address::FindAddress(*City, Address.Street, Address.Number, Address.Sub) == Index ? 1 : 0;
		const int32 Door = DreamCity::Address::DoorOf(*City, Index);
		Doors += Door == Address.Connection && (Door == INDEX_NONE || City->Connections[Door].Lot == Address.Lot) ? 1 : 0;
		const FString Want = Address.Sub > 0 ? FString::Printf(TEXT("%d-%d %s"), Address.Number, Address.Sub, *City->Streets[Address.Street].Name)
			: FString::Printf(TEXT("%d %s"), Address.Number, *City->Streets[Address.Street].Name);
		Written += DreamCity::Address::FormatAddress(*City, Index).ToString() == Want ? 1 : 0;
		Shared += Address.Sub > 0 ? 1 : 0;
	}
	const int32 All = City->Addresses.Num();
	TestEqual(TEXT("each address by its street, number and sub"), Found, All);
	TestEqual(TEXT("each address's door, of its lot"), Doors, All);
	TestTrue(FString::Printf(TEXT("each written as its street's numbering writes it, the shared too (%d)"), Shared), Written == All && Shared > 0);

	// The addresses along a street, between two numbers.
	const int32 Main = MainStreet(Numbered.Built.Layout);
	const TArray<int32> Along = DreamCity::Address::AddressesAlong(*City, Main, 3, 6);
	TArray<int32> Want;
	for (int32 Index = 0; Index < All; ++Index)
	{
		const FDreamCityAddress& Address = City->Addresses[Index];
		if (Address.Street == Main && Address.Number >= 3 && Address.Number <= 6)
		{
			Want.Add(Index);
		}
	}
	TestTrue(FString::Printf(TEXT("the addresses numbered 3 to 6 on the main road (%d)"), Along.Num()), !Along.IsEmpty() && Along == Want);

	// None of what it does not have.
	TestEqual(TEXT("no street of a name it has not"), DreamCity::Address::FindStreet(*City, TEXT("No Such Road")), INDEX_NONE);
	TestEqual(TEXT("nor of no name"), DreamCity::Address::FindStreet(*City, FString()), INDEX_NONE);
	TestEqual(TEXT("no address of a number it has not"), DreamCity::Address::FindAddress(*City, Main, 9999), INDEX_NONE);
	TestEqual(TEXT("nor on a street it has not"), DreamCity::Address::FindAddress(*City, 99, 1), INDEX_NONE);
	TestTrue(TEXT("no lot's of a lot it has not"), DreamCity::Address::AddressOf(*City, City->Lots.Num()) == nullptr && DreamCity::Address::StreetOf(*City, -1) == INDEX_NONE);
	TestEqual(TEXT("no door of an address it has not"), DreamCity::Address::DoorOf(*City, All), INDEX_NONE);
	TestTrue(TEXT("no name of a street it has not, nor writing of an address"), DreamCity::Address::StreetName(*City, 7).IsEmpty() && DreamCity::Address::FormatAddress(*City, -1).IsEmpty());

	// A city made before addresses: none of anything.
	City->Streets.Empty();
	City->Addresses.Empty();
	for (FDreamCityLot& Lot : City->Lots)
	{
		Lot.Address = INDEX_NONE;
	}
	TestTrue(TEXT("a city made before has no lot's address"), DreamCity::Address::AddressOf(*City, 0) == nullptr && DreamCity::Address::StreetOf(*City, 0) == INDEX_NONE);
	TestTrue(TEXT("no street by a name it had"), DreamCity::Address::FindStreet(*City, Numbered.Built.Layout.NamedStreets[0].Name) == INDEX_NONE);
	TestTrue(TEXT("no address, no door, none along"), DreamCity::Address::FindAddress(*City, 0, 1) == INDEX_NONE && DreamCity::Address::DoorOf(*City, 0) == INDEX_NONE
		&& DreamCity::Address::AddressesAlong(*City, 0, 0, 100).IsEmpty());
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
