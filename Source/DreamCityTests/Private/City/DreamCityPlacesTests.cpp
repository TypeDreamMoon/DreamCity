// Copyright DreamMoon. All Rights Reserved.

// The places people and vehicles go to: each lot draws what it is for from its district's Use, a reservation is for what it
// is named and a landmark for what it says.

#include "DreamCityCity.h"
#include "DreamCityDctCompiler.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlacesTests
{
	/** A town of homes and shops along a road, a share of its blocks parks, and a hall by it. */
	const TCHAR* const UsesTown = TEXT(R"DCT(city Uses(Seed = 5)
{
    Boundary = rect(Size = (300m, 200m));

    network {
        Main = line((-160m, 0m), (160m, 0m), Class = Road);
        class Road { Width = 8m; Sidewalk = 2m; }
    }

    district Town {
        Fill    = grid(Cell = (60m, 40m), Class = Road);
        Lots    = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
        Grammar = Box;
        Use     = %USE%;
        Reserve = { Park: 10% };
    }

    landmark Hall {
        Footprint = rect(Size = (20m, 20m), Center = (100m, 60m));
        Use       = %HALL%;
    }
}
)DCT");

	FDreamCityDctResult CompileUses(const TCHAR* Use, const TCHAR* Hall = TEXT("Station"))
	{
		return DreamCity::Dct::Compile(FString(UsesTown).Replace(TEXT("%USE%"), Use).Replace(TEXT("%HALL%"), Hall));
	}
}

using namespace DreamCityPlacesTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlacesUseTest, "DreamCity.City.Uses.EachLotDrawsWhatItIsForAndAReservationOrALandmarkSaysItsOwn",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlacesUseTest::RunTest(const FString& Parameters)
{
	const FDreamCityDctResult Compiled = CompileUses(TEXT("{ Home: 3, Shop: 1 }"));
	for (const FDreamCityDiagnostic& Diagnostic : Compiled.Diagnostics)
	{
		AddInfo(Diagnostic.ToString());
	}
	if (!TestFalse(TEXT("it compiles"), Compiled.HasErrors()))
	{
		return true;
	}
	const FDreamCityLayout City = DreamCity::BuildCity(Compiled.City);
	int32 Homes = 0;
	int32 Shops = 0;
	int32 Parks = 0;
	int32 Halls = 0;
	int32 Other = 0;
	for (const FDreamCityLot& Lot : City.Lots)
	{
		if (Lot.Values.FindRef(DreamCity::LotValues::Landmark) == 1.0)
		{
			Halls += Lot.Use == TEXT("Station") ? 1 : 0;
			Other += Lot.Use == TEXT("Station") ? 0 : 1;
		}
		else if (Lot.Grammar == TEXT("Park"))
		{
			Parks += Lot.Use == TEXT("Park") ? 1 : 0;
			Other += Lot.Use == TEXT("Park") ? 0 : 1;
		}
		else if (Lot.Values.FindRef(DreamCity::LotValues::Reserved) != 1.0)
		{
			Homes += Lot.Use == TEXT("Home") ? 1 : 0;
			Shops += Lot.Use == TEXT("Shop") ? 1 : 0;
			Other += Lot.Use == TEXT("Home") || Lot.Use == TEXT("Shop") ? 0 : 1;
		}
	}
	TestTrue(FString::Printf(TEXT("the town's lots are homes and shops, three to one or so: %d homes, %d shops"), Homes, Shops), Shops > 0 && Homes > Shops * 2);
	TestTrue(FString::Printf(TEXT("a park is for a park: %d"), Parks), Parks > 0);
	TestEqual(TEXT("the hall is a station"), Halls, 1);
	TestEqual(TEXT("and no lot is for anything else"), Other, 0);

	const FDreamCityLayout Again = DreamCity::BuildCity(Compiled.City);
	bool bSame = Again.Lots.Num() == City.Lots.Num();
	for (int32 Index = 0; bSame && Index < City.Lots.Num(); ++Index)
	{
		bSame = Again.Lots[Index].Use == City.Lots[Index].Use;
	}
	TestTrue(TEXT("each lot draws its own, the same every time"), bSame);

	const FDreamCityLayout Plain = DreamCity::BuildCity(CompileUses(TEXT("Office")).City);
	bool bOffices = true;
	for (const FDreamCityLot& Lot : Plain.Lots)
	{
		if (Lot.Values.FindRef(DreamCity::LotValues::Landmark) != 1.0 && Lot.Values.FindRef(DreamCity::LotValues::Reserved) != 1.0)
		{
			bOffices &= Lot.Use == TEXT("Office");
		}
	}
	TestTrue(TEXT("one use is every lot's"), bOffices);

	TestTrue(TEXT("a weighted set names a use"), CompileUses(TEXT("{ }")).HasErrors());
	TestTrue(TEXT("a use is a word"), CompileUses(TEXT("3")).HasErrors());
	TestTrue(TEXT("a landmark's use is one word"), CompileUses(TEXT("Home"), TEXT("{ Station: 1 }")).HasErrors());
	return true;
}

#endif
