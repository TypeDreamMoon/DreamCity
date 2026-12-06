// Copyright DreamMoon. All Rights Reserved.

// Where a city numbers its streets from (AddressFrom = (x, y); City.md, Addresses): each street starts at its end nearer the
// point, and its doors are numbered from there; no street's identity changes. Anything but a point of two lengths, or one in a
// district, is said (DCT4007).

#include "Addresses/DreamCityAddressFixture.h"
#include "DreamCityAddresses.h"
#include "DreamCityDctCodes.h"
#include "DreamCityLayout.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAddressFromTests
{
	using namespace DreamCityTests;
	using namespace DreamCityTests::Addresses;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressFromTest, "DreamCity.Addresses.From.ACityNumbersItsStreetsFromWhereItSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressFromTest::RunTest(const FString& Parameters)
{
	const TCHAR* const Numbers = TEXT("Odd = Left; Step = 10m;");
	const TCHAR* const Lots = TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)");
	const FNumbered West = Build(*this, Files(Numbers));
	const FNumbered East = Build(*this, Files(Numbers, TEXT(""), Lots, TEXT("Doors"), TEXT("Names = Plain;"), TEXT("AddressFrom = (110m, 0m);")));
	if (West.City.HasErrors() || East.City.HasErrors())
	{
		return false;
	}
	TestTrue(TEXT("the city says where"), East.City.Definition.bAddressFrom && East.City.Definition.AddressFrom.Equals(FVector2D(11000.0, 0.0)));

	// The same streets, the main road now starting at its east end.
	const FDreamCityLayout& Was = West.Built.Layout;
	const FDreamCityLayout& Is = East.Built.Layout;
	bool bSame = Was.NamedStreets.Num() == Is.NamedStreets.Num();
	for (int32 Index = 0; bSame && Index < Was.NamedStreets.Num(); ++Index)
	{
		bSame = Was.NamedStreets[Index].Id == Is.NamedStreets[Index].Id && Was.NamedStreets[Index].Name == Is.NamedStreets[Index].Name;
	}
	TestTrue(TEXT("the same streets, of the same names"), bSame);
	const int32 Main = MainStreet(Was);
	if (!TestTrue(TEXT("the main road"), Main != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityNamedStreet& Street = Is.NamedStreets[Main];
	TestTrue(FString::Printf(TEXT("it starts at its east end (%.1f, %.1f m)"), Street.Start.X / 100.0, Street.Start.Y / 100.0), Street.Start.X > 5000.0);
	TestTrue(TEXT("its parent edge walked the other way"), Street.Forward.Num() == 1 && Was.NamedStreets[Main].Forward.Num() == 1 && Street.Forward[0] != Was.NamedStreets[Main].Forward[0]);

	// Its doors numbered from there: looking west, the south side is on the left, so odd.
	int32 Doors = 0;
	int32 Right = 0;
	for (const FDreamCityAddress* Address : DoorsAlong(Is, Main))
	{
		++Doors;
		const FDreamCityConnection& Door = Is.Connections[Address->Connection];
		const double FromEast = Street.Start.X - Door.StreetLine.X;
		const bool bSouth = Door.From.Y < 0.0;
		const int32 Want = 2 * FMath::FloorToInt32(FromEast / 1000.0) + (bSouth ? 1 : 2);
		Right += Address->Number == Want && Address->bOdd == bSouth && FMath::IsNearlyEqual(Address->Along, FromEast, 50.0) ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("each door numbered from the east end, odd on the south (%d of %d)"), Right, Doors), Doors >= 16 && Right == Doors);

	// And the lots are as they were.
	bool bLots = Was.Lots.Num() == Is.Lots.Num();
	for (int32 Index = 0; bLots && Index < Was.Lots.Num(); ++Index)
	{
		bLots = Was.Lots[Index].Id == Is.Lots[Index].Id && Was.Lots[Index].Polygon == Is.Lots[Index].Polygon;
	}
	TestTrue(TEXT("every lot as it was"), bLots);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressFromWrongTest, "DreamCity.Addresses.From.AnythingButAPointOfTheCitysIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressFromWrongTest::RunTest(const FString& Parameters)
{
	const TCHAR* const Numbers = TEXT("Odd = Left; Step = 10m;");
	const TCHAR* const Lots = TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)");
	const auto Said = [Numbers, Lots](const TCHAR* Says, const bool bInDistrict)
	{
		FFileTable Table = Files(Numbers, TEXT(""), Lots, TEXT("Doors"), TEXT("Names = Plain;"), bInDistrict ? TEXT("") : Says);
		if (bInDistrict)
		{
			FString& City = Table.Texts[CityFile];
			City = City.Replace(TEXT("        Fill    = none;"), *FString::Printf(TEXT("        %s\n        Fill    = none;"), Says), ESearchCase::CaseSensitive);
		}
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(CityFile, SmallSources(Table));
		return City.Diagnostics.FilterByPredicate([](const FDreamCityDiagnostic& Each)
		{
			return Each.Code == DreamCity::DctCodes::AddressFromWrong && Each.Severity == EDreamCityDiagnosticSeverity::Error;
		}).Num();
	};
	TestEqual(TEXT("a length is no point"), Said(TEXT("AddressFrom = 5m;"), false), 1);
	TestEqual(TEXT("nor three of them"), Said(TEXT("AddressFrom = (1m, 2m, 3m);"), false), 1);
	TestEqual(TEXT("nor a word"), Said(TEXT("AddressFrom = Station;"), false), 1);
	TestEqual(TEXT("a district's is said"), Said(TEXT("AddressFrom = (0m, 0m);"), true), 1);
	TestEqual(TEXT("a point of two lengths is not"), Said(TEXT("AddressFrom = (-30m, 12m);"), false), 0);
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
