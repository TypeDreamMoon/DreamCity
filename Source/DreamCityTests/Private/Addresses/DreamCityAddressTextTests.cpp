// Copyright DreamMoon. All Rights Reserved.

// A baked city's streets named in the game's language (City.md, Localization): a street a table names is its table's format
// filled with its stem, an address its table's number format filled with it, each part by the key its table's extraction list
// gives it; a street the city names itself is its own words by its identity. Translate those strings and the names are
// written so; leave them, and they are the city's own words.

#include "Addresses/DreamCityAddressFixture.h"
#include "DreamCityAddresses.h"
#include "DreamCityData.h"
#include "DreamCityLayout.h"
#include "Internationalization/TextLocalizationManager.h"
#include "Internationalization/TextLocalizationResource.h"
#include "Misc/AutomationTest.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityAddressTextTests
{
	using namespace DreamCityTests;
	using namespace DreamCityTests::Addresses;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityAddressTextTest, "DreamCity.Addresses.Text.AStreetsNameAndAnAddressAreWrittenInTheGamesLanguage",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityAddressTextTest::RunTest(const FString& Parameters)
{
	// The main road named from table Plain ("{stem} Road", of Lib/grammars/Doors.dcg); a cross street titled by hand.
	const FNumbered Numbered = Build(*this, Files(TEXT("Format = \"{n} {street}\"; Odd = Left; Step = 10m;"),
		TEXT("Cross = line((0m, -50m), (0m, 50m), Class = Road, Title = \"Gate Street\");")));
	if (Numbered.City.HasErrors())
	{
		return false;
	}
	TStrongObjectPtr<UDreamCityData> City(NewObject<UDreamCityData>(GetTransientPackage(), NAME_None, RF_Transient));
	DreamCity::Project::Bake(Numbered.City, Numbered.Built, *City, [](const FString&) { return false; });
	const int32 Main = City->Streets.IndexOfByPredicate([](const FDreamCityNamedStreet& Each) { return Each.Format == TEXT("{stem} Road"); });
	const int32 Gate = City->Streets.IndexOfByPredicate([](const FDreamCityNamedStreet& Each) { return Each.Name == TEXT("Gate Street"); });
	if (!TestTrue(TEXT("a street named from the table, and one titled by hand"), Main != INDEX_NONE && Gate != INDEX_NONE))
	{
		return false;
	}
	const FDreamCityNamedStreet& Named = City->Streets[Main];
	const FDreamCityNamedStreet& Titled = City->Streets[Gate];
	TestTrue(TEXT("the one from the table keeps its parts, in its table's namespace"), Named.TextSpace == TEXT("DCity/Doors") && !Named.StemText.IsEmpty()
		&& Named.Name == Named.StemText + TEXT(" Road") && Named.Numbering.TextSpace == TEXT("DCity/Doors"));
	TestTrue(TEXT("the one titled by hand its city's"), Titled.TextSpace == TEXT("DCity/Numbered") && Titled.Format.IsEmpty());

	// Untranslated, the city's own words.
	const int32 Address = City->Addresses.IndexOfByPredicate([Main](const FDreamCityAddress& Each) { return Each.Street == Main && Each.Sub == 0; });
	if (!TestTrue(TEXT("an address on the main road"), Address != INDEX_NONE))
	{
		return false;
	}
	const FString Number = FString::FromInt(City->Addresses[Address].Number);
	TestEqual(TEXT("its name as it is"), DreamCity::Address::StreetName(*City, Main).ToString(), Named.Name);
	TestEqual(TEXT("and an address on it"), DreamCity::Address::FormatAddress(*City, Address).ToString(), Number + TEXT(" ") + Named.Name);
	TestEqual(TEXT("the street titled by hand as it is"), DreamCity::Address::StreetName(*City, Gate).ToString(), FString(TEXT("Gate Street")));

	// Translated by the keys the extraction lists give them: the stem, the format, the number format, the street's own words.
	FTextLocalizationResource Translated;
	Translated.AddEntry(FTextKey(TEXT("DCity/Doors")), FTextKey(TEXT("names.Plain.format.Road")), TEXT("{stem} Road"), TEXT("{stem}strasse"), 0);
	Translated.AddEntry(FTextKey(TEXT("DCity/Doors")), FTextKey(*FString::Printf(TEXT("names.Plain.stem.%s"), *Named.StemText)), Named.StemText, TEXT("Haupt"), 0);
	Translated.AddEntry(FTextKey(TEXT("DCity/Doors")), FTextKey(TEXT("names.Plain.number")), TEXT("{n} {street}"), TEXT("{street} {n}"), 0);
	Translated.AddEntry(FTextKey(TEXT("DCity/Numbered")), FTextKey(*FString::Printf(TEXT("street.%s"), *Titled.Id.ToString())), TEXT("Gate Street"), TEXT("Torstrasse"), 0);
	FTextLocalizationManager::Get().UpdateFromLocalizationResource(Translated);
	TestEqual(TEXT("translated, the name from its parts"), DreamCity::Address::StreetName(*City, Main).ToString(), FString(TEXT("Hauptstrasse")));
	TestEqual(TEXT("an address as the language writes it"), DreamCity::Address::FormatAddress(*City, Address).ToString(), TEXT("Hauptstrasse ") + Number);
	TestEqual(TEXT("and the street titled by hand"), DreamCity::Address::StreetName(*City, Gate).ToString(), FString(TEXT("Torstrasse")));
	// Each translated back to its own words, for the tests after this one.
	FTextLocalizationResource Untranslated;
	Untranslated.AddEntry(FTextKey(TEXT("DCity/Doors")), FTextKey(TEXT("names.Plain.format.Road")), TEXT("{stem} Road"), TEXT("{stem} Road"), 0);
	Untranslated.AddEntry(FTextKey(TEXT("DCity/Doors")), FTextKey(*FString::Printf(TEXT("names.Plain.stem.%s"), *Named.StemText)), Named.StemText, Named.StemText, 0);
	Untranslated.AddEntry(FTextKey(TEXT("DCity/Doors")), FTextKey(TEXT("names.Plain.number")), TEXT("{n} {street}"), TEXT("{n} {street}"), 0);
	Untranslated.AddEntry(FTextKey(TEXT("DCity/Numbered")), FTextKey(*FString::Printf(TEXT("street.%s"), *Titled.Id.ToString())), TEXT("Gate Street"), TEXT("Gate Street"), 0);
	FTextLocalizationManager::Get().UpdateFromLocalizationResource(Untranslated);
	TestEqual(TEXT("its own words again"), DreamCity::Address::StreetName(*City, Main).ToString(), Named.Name);

	// A city made before its streets' words were kept: their names as they are, and it says it lacks them.
	City->Streets[Main].TextSpace.Reset();
	TestEqual(TEXT("made before, as it is"), DreamCity::Address::StreetName(*City, Main).ToString(), Named.Name);
	const TCHAR* const Lacking = TEXT("its streets' names in the game's language");
	TestTrue(TEXT("made at 52, with streets, it lacks them"), City->LackingSince(52).Contains(Lacking));
	TestFalse(TEXT("made at 53, it does not"), City->LackingSince(53).Contains(Lacking));
	UDreamCityData* Empty = NewObject<UDreamCityData>();
	TestFalse(TEXT("nor one of no streets"), Empty->LackingSince(52).Contains(Lacking));
	return true;
}
}

#endif // WITH_DEV_AUTOMATION_TESTS
