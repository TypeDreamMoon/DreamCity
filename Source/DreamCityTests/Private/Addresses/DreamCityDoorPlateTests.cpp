// Copyright DreamMoon. All Rights Reserved.

// Door plates (City.md, Addresses): a building's point("number") is the plate of its door nearest it, and says that door's
// number as its street's table writes a plate -- the number alone unless it says, a number shared as Sub writes it.

#include "Addresses/DreamCityAddressFixture.h"
#include "DreamCityAddresses.h"
#include "DreamCityBuildings.h"
#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityLayout.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityDoorPlateTests
{
	using namespace DreamCityTests::Addresses;

	/** What each lot's plates write (DreamCity::PlateTextsOf), and how many lots write any; and, in OutSigns, how many words
	 *  their signs write (DreamCity::SignWordsOf). */
	TSet<FString> WordsOf(const FNumbered& Numbered, const TConstArrayView<FDreamCityDoorPlate> Plates, int32& OutLots, int32* OutSigns = nullptr)
	{
		TSet<FString> Out;
		OutLots = 0;
		const FDreamCityLayout& Layout = Numbered.Built.Layout;
		for (int32 Index = 0; Index < Layout.Lots.Num() && Index < Numbered.Built.Buildings.Num(); ++Index)
		{
			TArray<TPair<FString, FString>> Texts;
			DreamCity::PlateTextsOf(Numbered.Built.Buildings[Index].Points, Plates, Texts);
			OutLots += Texts.IsEmpty() ? 0 : 1;
			for (const TPair<FString, FString>& Text : Texts)
			{
				Out.Add(Text.Key);
			}
			if (OutSigns)
			{
				TArray<DreamCity::Words::FWord> Words;
				DreamCity::SignWordsOf(Layout.Lots[Index], Numbered.Built.Buildings[Index].Points, {}, {}, Words);
				*OutSigns += Words.Num();
			}
		}
		return Out;
	}
}

namespace DreamCityDoorPlateTests
{
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDoorPlateTest, "DreamCity.Addresses.ADoorsPlateSaysItsNumberAsItsStreetsTableWritesAPlate",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDoorPlateTest::RunTest(const FString& Parameters)
{
	const FNumbered Written = Build(*this, Files(TEXT("Odd = Left; Step = 10m; Plate = \"No. {n}\";"), TEXT(""), TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"), TEXT("Plated")));
	if (Written.City.HasErrors())
	{
		return false;
	}
	const FDreamCityLayout& Layout = Written.Built.Layout;
	const TArray<FDreamCityDoorPlate> Plates = DreamCity::Addresses::PlatesOf(Layout.Connections, Layout.Addresses, Layout.NamedStreets);
	TestTrue(TEXT("a plate for each door with an address"), Plates.Num() >= 8);
	TSet<FString> Expected;
	for (const FDreamCityAddress& Address : Layout.Addresses)
	{
		if (Layout.Connections.IsValidIndex(Address.Connection))
		{
			const FString Number = Address.Sub > 0 ? FString::Printf(TEXT("%d-%d"), Address.Number, Address.Sub) : FString::FromInt(Address.Number);
			Expected.Add(TEXT("No. ") + Number);
			const FDreamCityDoorPlate* Plate = DreamCity::Addresses::FindPlate(Plates, Layout.Connections[Address.Connection].Source);
			TestTrue(FString::Printf(TEXT("door %d's plate says No. %s"), Address.Connection, *Number), Plate && Plate->Text == TEXT("No. ") + Number);
		}
	}
	int32 Lots = 0;
	int32 Signs = 0;
	const TSet<FString> Words = WordsOf(Written, Plates, Lots, &Signs);
	TestTrue(FString::Printf(TEXT("each building writes its door's plate (%d of %d lots; %s)"), Lots, Layout.Lots.Num(), *FString::Join(Words.Array(), TEXT(", "))),
		Lots > 0 && Words.Num() == Expected.Num() && Words.Includes(Expected));
	TestEqual(TEXT("and no plate is a sign's word"), Signs, 0);
	int32 Lettered = 0;
	for (int32 Index = 0; Index < Layout.Lots.Num() && Index < Written.Built.Buildings.Num(); ++Index)
	{
		Lettered += DreamCity::LetterSigns(Layout.Lots[Index], Written.Built.Buildings[Index].Points, {}, {}, nullptr, {}, {}, DreamCity::FDreamCitySignStyle(),
			DreamCity::FDreamCityPlates{ Plates }).Num();
	}
	TestTrue(FString::Printf(TEXT("and the plates are lettered (%d)"), Lettered), Lettered >= Lots && Lettered > 0);
	int32 None = 0;
	TestTrue(TEXT("with no plates given, none is written"), WordsOf(Written, {}, None).IsEmpty() && None == 0);

	// Unless its table says, a plate says the number alone.
	const FNumbered Plain = Build(*this, Files(TEXT("Odd = Left; Step = 10m;"), TEXT(""), TEXT("subdivide(Frontage = 18m .. 22m, MaxDepth = 25m)"), TEXT("Plated")));
	const TArray<FDreamCityDoorPlate> Bare = DreamCity::Addresses::PlatesOf(Plain.Built.Layout.Connections, Plain.Built.Layout.Addresses, Plain.Built.Layout.NamedStreets);
	TestTrue(TEXT("plates of the number alone"), !Bare.IsEmpty() && !Bare.ContainsByPredicate([](const FDreamCityDoorPlate& Each)
	{
		return Each.Text.IsEmpty() || !Each.Text.Replace(TEXT("-"), TEXT("")).IsNumeric();
	}));

	// A plate says how big it is.
	const FDreamCityDcgResult Sizeless = DreamCity::Dcg::Compile(TEXT("grammar G(Kit = \"@dreamcity/kits/Doors\") { Lot -> point(\"number\") }"), TEXT("G.dcg"));
	TestTrue(TEXT("a plate of no Size is an error"), Sizeless.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each)
	{
		return Each.Code == DreamCity::GrammarCodes::MissingArgument;
	}));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
