// Copyright DreamMoon. All Rights Reserved.

// Street names (City.md, Streets and names): a city that names no table names no street but those it writes; one that does
// names every street of a class its table formats, the same each time, from the table of the district it fronts most along,
// else the city's, else its preset's. What the city writes comes first. A street takes a name only from the streets after it
// in the order of their identities, and none from a street its stem was frozen for. A lane is named by the street it
// branches off, and its number along it.

#include "DreamCityData.h"
#include "DreamCityDctCodes.h"
#include "DreamCityDctPatch.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityLayout.h"
#include "DreamCityLoc.h"
#include "DreamCityNamedStreets.h"
#include "DreamCityProject.h"
#include "DreamCityStreetNames.h"
#include "Fixtures/DreamCityProjectFixture.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityStreetNameTests
{
	/** Town, a stem for each of twelve trees; Other, two stems for more streets than that; Wide, a format for a class the
	 *  town has not; and a preset naming its streets from Other. */
	const TCHAR* const Tables = TEXT(R"DCG(
names Town
{
    Stems = { "Ash", "Birch", "Cedar", "Elm", "Fir", "Hazel", "Larch", "Maple", "Oak", "Pine", "Rowan", "Yew" };
    Formats { Road = "{stem} Road"; Lane = "{parent} Lane {n}"; }
}

names Other
{
    Stems = { "North", "South" };
    Formats { Road = "{stem} Way"; }
}

names Wide
{
    Stems = { "Long" };
    Formats { Road = "{stem} Road"; Avenue = "{stem} Avenue"; }
}

preset Named
{
    Names = Other;
}
)DCG");

	const TCHAR* const CityFile = TEXT("Cities/Small.dct");

	/** The small town importing the tables; Says written among its own properties, DistrictSays among its district's,
	 *  Streets before its district. */
	DreamCityTests::FFileTable Files(const TCHAR* Says, const TCHAR* DistrictSays = TEXT(""), const TCHAR* Streets = TEXT(""))
	{
		DreamCityTests::FFileTable Out = DreamCityTests::SmallFiles();
		FString& City = Out.Texts[CityFile];
		City = City.Replace(TEXT("import \"@dreamcity/grammars/Box.dcg\";"), TEXT("import \"@dreamcity/grammars/Box.dcg\";\nimport \"@dreamcity/grammars/Names.dcg\";"));
		City = City.Replace(TEXT("    Boundary ="), *FString::Printf(TEXT("    %s\n    Boundary ="), Says), ESearchCase::CaseSensitive);
		City = City.Replace(TEXT("        Grammar = Box;"), *FString::Printf(TEXT("        Grammar = Box;\n        %s"), DistrictSays), ESearchCase::CaseSensitive);
		City = City.Replace(TEXT("    district All {"), *FString::Printf(TEXT("    %s\n\n    district All {"), Streets), ESearchCase::CaseSensitive);
		Out.Texts.Add(TEXT("Lib/grammars/Names.dcg"), Tables);
		return Out;
	}

	/** Its main road titled. */
	DreamCityTests::FFileTable Titled(DreamCityTests::FFileTable Files, const TCHAR* Title)
	{
		FString& City = Files.Texts[CityFile];
		City = City.Replace(TEXT("(210m, 75m), Class = Road)"), *FString::Printf(TEXT("(210m, 75m), Class = Road, Title = \"%s\")"), Title), ESearchCase::CaseSensitive);
		return Files;
	}

	struct FNamed
	{
		FDreamCityCompiledCity City;
		FDreamCityBuiltCity Built;
	};

	FNamed Build(const DreamCityTests::FFileTable& Table)
	{
		FNamed Out;
		Out.City = DreamCity::Project::CompileCity(CityFile, DreamCityTests::SmallSources(Table));
		if (!Out.City.HasErrors())
		{
			Out.Built = DreamCity::Project::BuildCity(Out.City);
		}
		return Out;
	}

	/** Each street's name, by its identity. */
	TMap<FDreamCityId, FString> NamesOf(const FDreamCityLayout& Layout)
	{
		TMap<FDreamCityId, FString> Out;
		for (const FDreamCityNamedStreet& Street : Layout.NamedStreets)
		{
			Out.Add(Street.Id, Street.Name);
		}
		return Out;
	}

	int32 Count(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		int32 Out = 0;
		for (const FDreamCityDiagnostic& Each : Diagnostics)
		{
			Out += Each.Code == Code ? 1 : 0;
		}
		return Out;
	}

	bool HasErrors(const TArray<FDreamCityDiagnostic>& Diagnostics)
	{
		return Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Each) { return Each.Severity == EDreamCityDiagnosticSeverity::Error; });
	}

	const FDreamCityNamedStreet* Drawn(const FDreamCityLayout& Layout)
	{
		return Layout.NamedStreets.FindByPredicate([](const FDreamCityNamedStreet& Each) { return Each.bDrawn; });
	}

	/** The street laid by a fill of the smallest identity. */
	const FDreamCityNamedStreet* FirstLaid(const FDreamCityLayout& Layout)
	{
		return Layout.NamedStreets.FindByPredicate([](const FDreamCityNamedStreet& Each) { return !Each.bDrawn; });
	}
}

using namespace DreamCityStreetNameTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesFillTest, "DreamCity.NamedStreets.Names.AFormatIsFilledWithItsStemParentNumberAndSequence",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesFillTest::RunTest(const FString& Parameters)
{
	using DreamCity::StreetNames::Fill;
	// 青石街, 青石街7巷, 号.
	const FString Qingshi = TEXT("青石");
	const FString Street = TEXT("街");
	TestEqual(TEXT("a stem"), Fill(TEXT("{stem} Road"), TEXT("Ash"), FString(), 0, 0), FString(TEXT("Ash Road")));
	TestEqual(TEXT("a sequence number it has no {seq} for follows, after a space"), Fill(TEXT("{stem} Road"), TEXT("Ash"), FString(), 0, 2), FString(TEXT("Ash Road 2")));
	TestEqual(TEXT("after a script of no spaces, none"), Fill(TEXT("{stem}") + Street, Qingshi, FString(), 0, 2), Qingshi + Street + TEXT("2"));
	TestEqual(TEXT("{seq} is nothing where there is none"), Fill(TEXT("{stem}{seq}号"), TEXT("A"), FString(), 0, 0), FString(TEXT("A号")));
	TestEqual(TEXT("and where it is"), Fill(TEXT("{stem}{seq}号"), TEXT("A"), FString(), 0, 3), FString(TEXT("A3号")));
	TestEqual(TEXT("a lane by its street and number"), Fill(TEXT("{parent}{n}巷"), FString(), Qingshi + Street, 7, 0), Qingshi + Street + TEXT("7巷"));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesNoneTest, "DreamCity.NamedStreets.Names.ACityOfNoTableNamesOnlyTheStreetsItTitles",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesNoneTest::RunTest(const FString& Parameters)
{
	const FNamed Plain = Build(DreamCityTests::SmallFiles());
	if (!TestFalse(TEXT("the town compiles"), Plain.City.HasErrors()))
	{
		return false;
	}
	TestTrue(TEXT("a few streets"), Plain.Built.Layout.NamedStreets.Num() >= 3);
	for (const FDreamCityNamedStreet& Street : Plain.Built.Layout.NamedStreets)
	{
		TestTrue(FString::Printf(TEXT("%s has no name"), *Street.Id.ToString()), Street.Name.IsEmpty() && Street.NameSource == EDreamCityStreetNameSource::None);
	}

	const FNamed Main = Build(Titled(DreamCityTests::SmallFiles(), TEXT("High Street")));
	const FDreamCityNamedStreet* High = Drawn(Main.Built.Layout);
	TestTrue(TEXT("its main road titled is named so"), High && High->Name == TEXT("High Street") && High->NameSource == EDreamCityStreetNameSource::Written);
	for (const FDreamCityNamedStreet& Street : Main.Built.Layout.NamedStreets)
	{
		TestTrue(FString::Printf(TEXT("%s, laid by a fill, has none"), *Street.Id.ToString()), Street.bDrawn || Street.Name.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesTableTest, "DreamCity.NamedStreets.Names.ACityNamesEveryStreetFromItsTableTheSameEachTime",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesTableTest::RunTest(const FString& Parameters)
{
	const FNamed Named = Build(Files(TEXT("Names = Town;")));
	if (!TestFalse(TEXT("the town compiles"), Named.City.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Named.Built.Layout;
	const FDreamCityGrammarIR* Table = Named.City.Grammars.Find(TEXT("Town"));
	if (!TestTrue(TEXT("it holds the table"), Table && Table->bNames))
	{
		return false;
	}
	TSet<FString> Seen;
	for (const FDreamCityNamedStreet& Street : Layout.NamedStreets)
	{
		const FString Id = Street.Id.ToString();
		TestEqual(FString::Printf(TEXT("%s is named from the table"), *Id), Street.NameSource, EDreamCityStreetNameSource::Auto);
		TestEqual(FString::Printf(TEXT("%s: from Town"), *Id), Street.Table, FName(TEXT("Town")));
		if (TestTrue(FString::Printf(TEXT("%s: of a stem of it"), *Id), Table->Names.Stems.IsValidIndex(Street.Stem)))
		{
			TestEqual(FString::Printf(TEXT("%s: its stem and Road"), *Id), Street.Name,
				DreamCity::StreetNames::Fill(TEXT("{stem} Road"), Table->Names.Stems[Street.Stem], FString(), 0, Street.Seq));
		}
		TestFalse(FString::Printf(TEXT("%s: no street named as another (%s)"), *Id, *Street.Name), Seen.Contains(Street.Name));
		Seen.Add(Street.Name);
	}
	AddInfo(FString::Printf(TEXT("%d streets: %s"), Seen.Num(), *FString::Join(Seen.Array(), TEXT(", "))));

	const FNamed Again = Build(Files(TEXT("Names = Town;")));
	TestTrue(TEXT("built again, every street is named the same"), NamesOf(Layout).OrderIndependentCompareEqual(NamesOf(Again.Built.Layout)));

	// Naming changes nothing but the names.
	const FNamed Plain = Build(DreamCityTests::SmallFiles());
	TestEqual(TEXT("as many streets as with no table"), Layout.NamedStreets.Num(), Plain.Built.Layout.NamedStreets.Num());
	bool bSame = Layout.Lots.Num() == Plain.Built.Layout.Lots.Num();
	for (int32 Lot = 0; bSame && Lot < Layout.Lots.Num(); ++Lot)
	{
		bSame = Layout.Lots[Lot].Id == Plain.Built.Layout.Lots[Lot].Id && Layout.Lots[Lot].Polygon == Plain.Built.Layout.Lots[Lot].Polygon;
	}
	TestTrue(TEXT("and the lots, each where it was"), bSame);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesTitledTest, "DreamCity.NamedStreets.Names.AStreetsNameIsOnItsPlatesAsATitleDrawnByHandIs",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesTitledTest::RunTest(const FString& Parameters)
{
	// Its name plates, its ways out and road.titled read the title of each of a street's parent edges: a named street's edges with
	// no title of their own are titled with its name, so the plates of every named street say it.
	const auto TitlesOf = [](const FDreamCityLayout& Layout, const FDreamCityNamedStreet& Street)
	{
		TSet<FString> Titles;
		for (const int32 Parent : Street.Parents)
		{
			Titles.Add(Layout.Network.ParentEdges.IsValidIndex(Parent) ? Layout.Network.ParentEdges[Parent].Title : TEXT("(no edge)"));
		}
		return Titles;
	};
	const FNamed Named = Build(Titled(Files(TEXT("Names = Town;")), TEXT("High Street")));
	if (!TestFalse(TEXT("the town compiles"), Named.City.HasErrors()))
	{
		return false;
	}
	int32 Streets = 0;
	for (const FDreamCityNamedStreet& Street : Named.Built.Layout.NamedStreets)
	{
		++Streets;
		const TSet<FString> Titles = TitlesOf(Named.Built.Layout, Street);
		TestTrue(FString::Printf(TEXT("%s, named %s, has its name on each of its edges (%s)"), *Street.Id.ToString(), *Street.Name, *FString::Join(Titles.Array(), TEXT(", "))),
			!Street.Name.IsEmpty() && Titles.Num() == 1 && Titles.Contains(Street.Name));
	}
	TestTrue(TEXT("a few streets"), Streets >= 3);
	const FDreamCityNamedStreet* High = Drawn(Named.Built.Layout);
	TestTrue(TEXT("the road titled by hand keeps its title"), High && TitlesOf(Named.Built.Layout, *High).Contains(TEXT("High Street")));

	// With no table, only the road titled by hand is titled; and a class the table skips has no name, so no title.
	const FNamed Plain = Build(Titled(DreamCityTests::SmallFiles(), TEXT("High Street")));
	for (const FDreamCityNamedStreet& Street : Plain.Built.Layout.NamedStreets)
	{
		const TSet<FString> Titles = TitlesOf(Plain.Built.Layout, Street);
		TestTrue(FString::Printf(TEXT("with no table, %s is titled only if titled by hand"), *Street.Id.ToString()),
			Street.bDrawn ? Titles.Contains(TEXT("High Street")) : Titles.Num() == 1 && Titles.Contains(FString()));
	}
	DreamCityTests::FFileTable Quiet = Files(TEXT("Names = Quiet;"));
	Quiet.Texts[TEXT("Lib/grammars/Names.dcg")] += TEXT("\nnames Quiet\n{\n    Stems = { \"Still\" };\n    Formats { Road = \"{stem} Road\"; }\n    Skip = { Road };\n}\n");
	const FNamed Skipped = Build(Quiet);
	if (TestFalse(TEXT("the town naming from a table that skips its roads compiles"), Skipped.City.HasErrors()))
	{
		for (const FDreamCityNamedStreet& Street : Skipped.Built.Layout.NamedStreets)
		{
			TestTrue(FString::Printf(TEXT("%s, of a class the table skips, is neither named nor titled"), *Street.Id.ToString()),
				Street.Name.IsEmpty() && TitlesOf(Skipped.Built.Layout, Street).Array() == TArray<FString>{ FString() });
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesWrittenTest, "DreamCity.NamedStreets.Names.WhatTheCityWritesComesFirst",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesWrittenTest::RunTest(const FString& Parameters)
{
	const FNamed First = Build(Files(TEXT("Names = Town;")));
	const FDreamCityNamedStreet* Laid = FirstLaid(First.Built.Layout);
	if (!TestNotNull(TEXT("a street laid by a fill"), Laid))
	{
		return false;
	}
	// Its main road titled with one name the table makes, a street laid by a fill given another; and a street the town has not.
	const FDreamCityId Gone = FDreamCityIdBuilder(EDreamCityIdKind::Street).Text(TEXT("no such street")).Build();
	const FString Streets = FString::Printf(TEXT("streets { street \"%s\" { Name = \"Birch Road\"; } street \"%s\" { Name = \"Nowhere Road\"; } }"),
		*Laid->Id.ToString(), *Gone.ToString());
	const FNamed Named = Build(Titled(Files(TEXT("Names = Town;"), TEXT(""), *Streets), TEXT("Ash Road")));
	if (!TestFalse(TEXT("the town compiles"), Named.City.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Named.Built.Layout;
	const FDreamCityNamedStreet* Main = Drawn(Layout);
	TestTrue(TEXT("the main road takes its title"), Main && Main->Name == TEXT("Ash Road") && Main->NameSource == EDreamCityStreetNameSource::Written);
	const FDreamCityNamedStreet* Pinned = Layout.NamedStreets.FindByPredicate([Laid](const FDreamCityNamedStreet& Each) { return Each.Id == Laid->Id; });
	TestTrue(TEXT("the street the block names, its name"), Pinned && Pinned->Name == TEXT("Birch Road") && Pinned->NameSource == EDreamCityStreetNameSource::Pinned);
	int32 Ash = 0;
	int32 Birch = 0;
	for (const FDreamCityNamedStreet& Street : Layout.NamedStreets)
	{
		Ash += Street.Name == TEXT("Ash Road") ? 1 : 0;
		Birch += Street.Name == TEXT("Birch Road") ? 1 : 0;
		TestFalse(FString::Printf(TEXT("%s is named"), *Street.Id.ToString()), Street.Name.IsEmpty());
	}
	TestTrue(TEXT("no street the table names takes either name"), Ash == 1 && Birch == 1);
	TestEqual(TEXT("a street the town has not is said"), Count(Named.Built.Diagnostics, DreamCity::DctCodes::PinnedStreetGone), 1);
	TestFalse(TEXT("as no error"), HasErrors(Named.Built.Diagnostics));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesBlockTest, "DreamCity.NamedStreets.Names.WhatIsWrongOfTheStreetsBlockIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesBlockTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const FNamed First = Build(Files(TEXT("Names = Town;")));
	const FDreamCityNamedStreet* Laid = FirstLaid(First.Built.Layout);
	if (!TestNotNull(TEXT("a street laid by a fill"), Laid))
	{
		return false;
	}
	const FString Id = Laid->Id.ToString();
	const auto Compiled = [&](const FString& Streets)
	{
		return DreamCity::Project::CompileCity(CityFile, DreamCityTests::SmallSources(Files(TEXT("Names = Town;"), TEXT(""), *Streets)));
	};
	TestEqual(TEXT("a street named twice"), Count(Compiled(FString::Printf(TEXT("streets { street \"%s\" { Name = \"A\"; } street \"%s\" { Name = \"B\"; } }"), *Id, *Id)).Diagnostics,
		StreetPinnedTwice), 1);
	TestEqual(TEXT("a street given a name and a stem"), Count(Compiled(FString::Printf(TEXT("streets { street \"%s\" { Name = \"A\"; Stem = \"Ash\"; } }"), *Id)).Diagnostics,
		StreetPinWrong), 1);
	TestEqual(TEXT("a street given neither"), Count(Compiled(FString::Printf(TEXT("streets { street \"%s\" { } }"), *Id)).Diagnostics, StreetPinWrong), 1);
	TestTrue(TEXT("a street by no identity"), Compiled(TEXT("streets { street \"Main\" { Name = \"A\"; } }")).HasErrors());

	// A stem its table has not is said as the streets are named, and the street is named from the table.
	const FNamed Wrong = Build(Files(TEXT("Names = Town;"), TEXT(""), *FString::Printf(TEXT("streets { street \"%s\" { Stem = \"Willow\"; } }"), *Id)));
	TestFalse(TEXT("which compiles"), Wrong.City.HasErrors());
	TestEqual(TEXT("a stem the table has not"), Count(Wrong.Built.Diagnostics, StreetPinWrong), 1);
	const FDreamCityNamedStreet* Street = Wrong.Built.Layout.NamedStreets.FindByPredicate([Laid](const FDreamCityNamedStreet& Each) { return Each.Id == Laid->Id; });
	TestTrue(TEXT("the street named from the table"), Street && !Street->Name.IsEmpty() && Street->NameSource == EDreamCityStreetNameSource::Auto);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesOrderTest, "DreamCity.NamedStreets.Names.ADistrictsTableStandsOverTheCitysAndTheCitysOverItsPresets",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesOrderTest::RunTest(const FString& Parameters)
{
	const auto From = [this](const DreamCityTests::FFileTable& Table, const TCHAR* What) -> FName
	{
		const FNamed Named = Build(Table);
		TSet<FName> Used;
		for (const FDreamCityNamedStreet& Street : Named.Built.Layout.NamedStreets)
		{
			Used.Add(Street.Table);
		}
		const bool bOne = !Named.City.HasErrors() && Used.Num() == 1;
		TestTrue(FString::Printf(TEXT("%s: every street named from one table"), What), bOne);
		return bOne ? *Used.CreateConstIterator() : NAME_None;
	};
	TestEqual(TEXT("the district's over the city's"), From(Files(TEXT("Names = Town;"), TEXT("Names = Other;")), TEXT("a district's")), FName(TEXT("Other")));
	TestEqual(TEXT("the city's over its preset's"), From(Files(TEXT("Preset = Named;\n    Names = Town;")), TEXT("a city's")), FName(TEXT("Town")));
	TestEqual(TEXT("its preset's, where it says none"), From(Files(TEXT("Preset = Named;")), TEXT("a preset's")), FName(TEXT("Other")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesSaidTest, "DreamCity.NamedStreets.Names.ATableNotThereOrAClassTheCityHasNotIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesSaidTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::DctCodes;
	const auto Said = [](const DreamCityTests::FFileTable& Table)
	{
		return DreamCity::Project::CompileCity(CityFile, DreamCityTests::SmallSources(Table)).Diagnostics;
	};
	TestEqual(TEXT("a city's table no import holds"), Count(Said(Files(TEXT("Names = Nowhere;"))), NamesNotFound), 1);
	TestEqual(TEXT("a district's"), Count(Said(Files(TEXT(""), TEXT("Names = Nowhere;"))), NamesNotFound), 1);
	TestEqual(TEXT("a grammar named as a table"), Count(Said(Files(TEXT("Names = Box;"))), NamesNotFound), 1);
	const TArray<FDreamCityDiagnostic> Wide = Said(Files(TEXT("Names = Wide;")));
	TestEqual(TEXT("a table's format for a class the city has not"), Count(Wide, NamesClassUnknown), 1);
	TestFalse(TEXT("as no error"), HasErrors(Wide));

	// More streets than stems: told apart by a number, and said.
	const FNamed Few = Build(Files(TEXT("Names = Other;")));
	TestEqual(TEXT("a table that runs out of stems"), Count(Few.Built.Diagnostics, StemsRanOut), 1);
	TSet<FString> Seen;
	for (const FDreamCityNamedStreet& Street : Few.Built.Layout.NamedStreets)
	{
		TestFalse(FString::Printf(TEXT("%s is named as no other (%s)"), *Street.Id.ToString(), *Street.Name), Street.Name.IsEmpty() || Seen.Contains(Street.Name));
		Seen.Add(Street.Name);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesAfterTest, "DreamCity.NamedStreets.Names.AStreetTakesANameOnlyFromTheStreetsAfterIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesAfterTest::RunTest(const FString& Parameters)
{
	// Two stems for the town's streets, so each takes something from those after it.
	const FNamed Named = Build(Files(TEXT("Names = Other;")));
	if (!TestFalse(TEXT("the town compiles"), Named.City.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Named.Built.Layout;
	const TMap<FDreamCityId, FString> All = NamesOf(Layout);
	bool bTaken = false;
	for (int32 Gone = 0; Gone < Layout.NamedStreets.Num(); ++Gone)
	{
		// The town without that street: those before it in the order of their identities named as they were.
		FDreamCityLayout Without = Layout;
		const FDreamCityId Id = Without.NamedStreets[Gone].Id;
		Without.NamedStreets.RemoveAt(Gone);
		TArray<FDreamCityDiagnostic> Ignored;
		DreamCity::StreetNames::Name(Named.City, Without, Ignored);
		int32 Changed = 0;
		for (const FDreamCityNamedStreet& Street : Without.NamedStreets)
		{
			const bool bChanged = All[Street.Id] != Street.Name;
			Changed += bChanged ? 1 : 0;
			if (Street.Id < Id)
			{
				TestFalse(FString::Printf(TEXT("without %s, %s before it keeps its name"), *Id.ToString(), *Street.Id.ToString()), bChanged);
			}
		}
		bTaken |= Changed > 0;
		if (Gone == Layout.NamedStreets.Num() - 1)
		{
			TestEqual(TEXT("without the last, every street keeps its name"), Changed, 0);
		}
	}
	TestTrue(TEXT("some street took a name from one after it"), bTaken);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesFreezeTest, "DreamCity.NamedStreets.Names.FrozenStreetsKeepTheirNamesWhateverIsLaidBeforeThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesFreezeTest::RunTest(const FString& Parameters)
{
	const DreamCityTests::FFileTable Table = Files(TEXT("Names = Other;"));
	const FNamed Named = Build(Table);
	if (!TestFalse(TEXT("the town compiles"), Named.City.HasErrors()))
	{
		return false;
	}
	const FString& Source = Table.Texts[CityFile];
	const auto Rebuilt = [&Table](const FString& Text)
	{
		DreamCityTests::FFileTable Frozen = Table;
		Frozen.Texts[CityFile] = Text;
		return Build(Frozen);
	};

	// Frozen as it is, the town is named as it was, every street now by the stem it keeps.
	int32 Written = 0;
	const FDreamCityDctEdit Frozen = DreamCity::StreetNames::Freeze(Source, Named.City, Named.Built.Layout, Written);
	if (!TestTrue(FString::Printf(TEXT("it freezes (%s)"), *Frozen.Error), Frozen.Succeeded()))
	{
		return false;
	}
	TestEqual(TEXT("every street written"), Written, Named.Built.Layout.NamedStreets.Num());
	const FNamed Again = Rebuilt(Frozen.Text);
	TestFalse(TEXT("which compiles"), Again.City.HasErrors() || HasErrors(Again.Built.Diagnostics));
	TestTrue(TEXT("and names its streets as they were"), NamesOf(Named.Built.Layout).OrderIndependentCompareEqual(NamesOf(Again.Built.Layout)));
	TestTrue(TEXT("each by the stem it keeps"), !Again.Built.Layout.NamedStreets.ContainsByPredicate([](const FDreamCityNamedStreet& Each)
	{
		return Each.NameSource != EDreamCityStreetNameSource::Pinned;
	}));
	int32 Twice = -1;
	const FDreamCityDctEdit Refrozen = DreamCity::StreetNames::Freeze(Frozen.Text, Again.City, Again.Built.Layout, Twice);
	TestTrue(TEXT("frozen again, nothing written"), Refrozen.Succeeded() && Twice == 0 && Refrozen.Text == Frozen.Text);

	// The town frozen without its first street, then laid with it: that street takes a name from those after it if they are
	// not frozen, and none if they are.
	FDreamCityLayout Without = Named.Built.Layout;
	const FDreamCityId First = Without.NamedStreets[0].Id;
	Without.NamedStreets.RemoveAt(0);
	TArray<FDreamCityDiagnostic> Ignored;
	DreamCity::StreetNames::Name(Named.City, Without, Ignored);
	const TMap<FDreamCityId, FString> Before = NamesOf(Without);
	int32 Taken = 0;
	for (const FDreamCityNamedStreet& Street : Named.Built.Layout.NamedStreets)
	{
		Taken += Street.Id != First && Before[Street.Id] != Street.Name ? 1 : 0;
	}
	TestTrue(FString::Printf(TEXT("unfrozen, it takes a name from a street after it (%d)"), Taken), Taken > 0);
	const FDreamCityDctEdit Kept = DreamCity::StreetNames::Freeze(Source, Named.City, Without, Written);
	TestTrue(TEXT("frozen without it"), Kept.Succeeded() && Written == Without.NamedStreets.Num());
	const FNamed Laid = Rebuilt(Kept.Text);
	TestFalse(TEXT("which compiles"), Laid.City.HasErrors() || HasErrors(Laid.Built.Diagnostics));
	TSet<FString> Seen;
	for (const FDreamCityNamedStreet& Street : Laid.Built.Layout.NamedStreets)
	{
		if (Street.Id == First)
		{
			TestEqual(TEXT("the street laid is named from the table"), Street.NameSource, EDreamCityStreetNameSource::Auto);
		}
		else
		{
			TestEqual(FString::Printf(TEXT("frozen, %s keeps its name"), *Street.Id.ToString()), Street.Name, Before[Street.Id]);
		}
		TestFalse(FString::Printf(TEXT("%s is named as no other (%s)"), *Street.Id.ToString(), *Street.Name), Seen.Contains(Street.Name));
		Seen.Add(Street.Name);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesLaneTest, "DreamCity.NamedStreets.Names.ALaneIsNamedByTheStreetItBranchesOffAndItsNumberAlongIt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesLaneTest::RunTest(const FString& Parameters)
{
	// A main road west to east, and a lane off it either side, 105 m along it from the town's west edge.
	DreamCityTests::FFileTable Table = DreamCityTests::SmallFiles();
	Table.Texts[CityFile] = TEXT(R"DCT(import "@dreamcity/grammars/Box.dcg";
import "@dreamcity/grammars/Names.dcg";

city Small(Seed = 3)
{
    Names = Town;
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main  = line((-10m, 75m), (210m, 75m), Class = Road);
        North = line((105m, 75m), (105m, 160m), Class = Lane);
        South = line((105m, 75m), (105m, -10m), Class = Lane);
        class Road { Width = 10m; Sidewalk = 2m; }
        class Lane { Width = 6m; Sidewalk = 1m; }
    }

    district All {
        Fill    = none;
        Lots    = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height  = 9m .. 15m;
        Grammar = Box;
    }
}
)DCT");
	Table.Texts.Add(TEXT("Lib/grammars/Names.dcg"), Tables);
	const FNamed Named = Build(Table);
	if (!TestFalse(TEXT("the town compiles"), Named.City.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Named.Built.Layout;
	const FDreamCityNamedStreet* Main = Layout.NamedStreets.FindByPredicate([](const FDreamCityNamedStreet& Each) { return Each.Class == TEXT("Road"); });
	TArray<const FDreamCityNamedStreet*> Lanes;
	for (const FDreamCityNamedStreet& Street : Layout.NamedStreets)
	{
		if (Street.Class == TEXT("Lane"))
		{
			Lanes.Add(&Street);
		}
	}
	if (!TestTrue(TEXT("a main road and two lanes"), Main && !Main->Name.IsEmpty() && Lanes.Num() == 2))
	{
		return false;
	}
	// The lane running north is on the main road's left, looking along it from where it starts: odd; the one south, even.
	const FDreamCityNamedStreet* North = Lanes[0]->Start.Y > 7000.0 ? Lanes[0] : Lanes[1];
	const FDreamCityNamedStreet* South = North == Lanes[0] ? Lanes[1] : Lanes[0];
	const FString Prefix = Main->Name + TEXT(" Lane ");
	const auto Number = [&Prefix](const FDreamCityNamedStreet& Lane)
	{
		return Lane.Name.StartsWith(Prefix, ESearchCase::CaseSensitive) ? FCString::Atoi(*Lane.Name.Mid(Prefix.Len())) : 0;
	};
	const int32 Pair = 2 * FMath::FloorToInt32((10500.0 - Main->Start.X) / 1000.0);
	TestEqual(FString::Printf(TEXT("north: %s"), *North->Name), Number(*North), Pair + 1);
	TestEqual(FString::Printf(TEXT("south: %s"), *South->Name), Number(*South), Pair + 2);
	TestTrue(TEXT("both named from the table"), North->NameSource == EDreamCityStreetNameSource::Auto && South->NameSource == EDreamCityStreetNameSource::Auto);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesStopsTest, "DreamCity.NamedStreets.Names.AStopTheCityGivesNoTitleIsCalledByItsStreetsAsTheTableSays",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesStopsTest::RunTest(const FString& Parameters)
{
	// A square of four avenues, a bus round it stopping halfway along each: one stop titled by the city, three not. Stops says
	// how those three are called: by the street they stand on and one crossing it, or along it; a city that names no table, or
	// one whose table says nothing of stops, leaves them their names.
	const auto Square = [](const TCHAR* Stops)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Square.dct"), TEXT(R"DCT(import "@dreamcity/grammars/Names.dcg";

city Square(Seed = 12)
{
    Names = Square;
    Boundary = rect(Size = (330m, 330m), Center = (100m, 100m));
    network {
        South = line((-70m, 0m), (270m, 0m), Class = Avenue);
        North = line((-70m, 200m), (270m, 200m), Class = Avenue);
        West = line((0m, -70m), (0m, 270m), Class = Avenue);
        East = line((200m, -70m), (200m, 270m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        transit {
            bus Loop {
                stop Westside = (8m, 100m);
                stop Southside = (100m, 8m);
                stop Eastside { At = (192m, 100m); Title = "East Gate"; }
                stop Northside = (100m, 192m);
            }
        }
    }
    district Market {
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT"));
		Files.Texts.Add(TEXT("Lib/grammars/Names.dcg"), FString::Printf(TEXT(R"DCG(names Square
{
    Stems = { "Ash", "Birch", "Cedar", "Elm" };
    Formats { Avenue = "{stem} Avenue"; }
    %s
}
)DCG"), Stops));
		FNamed Out;
		Out.City = DreamCity::Project::CompileCity(TEXT("Cities/Square.dct"), DreamCityTests::SmallSources(Files));
		if (!Out.City.HasErrors())
		{
			Out.Built = DreamCity::Project::BuildCity(Out.City);
		}
		return Out;
	};
	const auto TitlesOf = [](const FDreamCityLayout& Layout)
	{
		TMap<FName, FString> Out;
		for (const FDreamCityLine& Line : Layout.Traffic.Lines)
		{
			for (const FDreamCityLineStop& Stop : Line.Stops)
			{
				Out.Add(Stop.Name, Stop.Title);
			}
		}
		return Out;
	};

	const FNamed Crossed = Square(TEXT("Stops { Cross = \"{street} & {cross}\"; Along = \"{street} Stop\"; }"));
	if (!TestFalse(TEXT("the square compiles"), Crossed.City.HasErrors()))
	{
		return false;
	}
	TSet<FString> Names;
	for (const FDreamCityNamedStreet& Street : Crossed.Built.Layout.NamedStreets)
	{
		Names.Add(Street.Name);
	}
	const TMap<FName, FString> Titles = TitlesOf(Crossed.Built.Layout);
	TestEqual(TEXT("four stops"), Titles.Num(), 4);
	for (const TPair<FName, FString>& Each : Titles)
	{
		if (Each.Key == TEXT("Eastside"))
		{
			TestEqual(TEXT("the stop the city titles keeps its title"), Each.Value, FString(TEXT("East Gate")));
			continue;
		}
		FString Own;
		FString Cross;
		const bool bSplit = Each.Value.Split(TEXT(" & "), &Own, &Cross);
		TestTrue(FString::Printf(TEXT("%s is called by its street and a street crossing it, both named (%s)"), *Each.Key.ToString(), *Each.Value),
			bSplit && Own != Cross && Names.Contains(Own) && Names.Contains(Cross));
	}
	const FNamed Again = Square(TEXT("Stops { Cross = \"{street} & {cross}\"; Along = \"{street} Stop\"; }"));
	TestTrue(TEXT("built again, called the same"), TitlesOf(Again.Built.Layout).OrderIndependentCompareEqual(Titles));

	const FNamed Along = Square(TEXT("Stops { Along = \"{street} Stop\"; }"));
	for (const TPair<FName, FString>& Each : TitlesOf(Along.Built.Layout))
	{
		TestTrue(FString::Printf(TEXT("with no Cross, %s is called along its street (%s)"), *Each.Key.ToString(), *Each.Value),
			Each.Key == TEXT("Eastside") ? Each.Value == TEXT("East Gate") : Each.Value.EndsWith(TEXT(" Stop")) && Names.Contains(Each.Value.LeftChop(5)));
	}
	const FNamed Silent = Square(TEXT(""));
	for (const TPair<FName, FString>& Each : TitlesOf(Silent.Built.Layout))
	{
		TestEqual(FString::Printf(TEXT("a table saying nothing of stops leaves %s its name"), *Each.Key.ToString()), Each.Value,
			Each.Key == TEXT("Eastside") ? FString(TEXT("East Gate")) : Each.Key.ToString());
	}

	const FNamed Wrong = Square(TEXT("Stops { Cross = \"{street} by {corner}\"; Near = \"x\"; }"));
	TestTrue(TEXT("a placeholder Stops does not fill, and a key it has not, are errors"), Wrong.City.HasErrors()
		&& Count(Wrong.City.Diagnostics, DreamCity::GrammarCodes::NamesUnknownPlaceholder) == 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesStationsTest, "DreamCity.NamedStreets.Names.ARailStationTheCityGivesNoTitleIsCalledByItsDistrictElseItsStreet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesStationsTest::RunTest(const FString& Parameters)
{
	// A raised line across a square of avenues, two stations on it: one the city titles, one it does not. Stops { Station } calls
	// the one it does not by the title of the district it stands in, else by the named street nearest it.
	const auto Square = [](const TCHAR* DistrictTitle, const TCHAR* Stops)
	{
		DreamCityTests::FFileTable Files;
		Files.Texts.Add(TEXT("Cities/Rails.dct"), FString::Printf(TEXT(R"DCT(import "@dreamcity/grammars/Names.dcg";

city Rails(Seed = 12)
{
    Names = Square;
    Boundary = rect(Size = (330m, 330m), Center = (100m, 100m));
    network {
        South = line((-70m, 0m), (270m, 0m), Class = Avenue);
        North = line((-70m, 200m), (270m, 200m), Class = Avenue);
        West = line((0m, -70m), (0m, 270m), Class = Avenue);
        East = line((200m, -70m), (200m, 270m), Class = Avenue);
        class Avenue { Width = 14m; Sidewalk = 4m; Lanes = (1, 1); Crossing = 3m; }
        transit {
            class Light { Tracks = 2; Spacing = 3.6m; Width = 8m; Platform = 40m; PlatformWidth = 3m; Through = true; }
            Rail = line((-70m, 100m, 12m), (270m, 100m, 12m), Class = Light, Level = 1);
            station Middle { Line = Rail; Near = (100m, 100m); }
            station Far { Line = Rail; Near = (240m, 100m); Title = "East End"; }
        }
    }
    district Market {
        %s
        Fill = none;
        Lots = subdivide(Frontage = 12m .. 18m, MaxDepth = 20m);
    }
}
)DCT"), DistrictTitle));
		Files.Texts.Add(TEXT("Lib/grammars/Names.dcg"), FString::Printf(TEXT(R"DCG(names Square
{
    Stems = { "Ash", "Birch", "Cedar", "Elm" };
    Formats { Avenue = "{stem} Avenue"; }
    %s
}
)DCG"), Stops));
		FNamed Out;
		Out.City = DreamCity::Project::CompileCity(TEXT("Cities/Rails.dct"), DreamCityTests::SmallSources(Files));
		if (!Out.City.HasErrors())
		{
			Out.Built = DreamCity::Project::BuildCity(Out.City);
		}
		return Out;
	};
	const auto TitleOf = [](const FNamed& Named, const TCHAR* Station)
	{
		const FDreamCityStation* Found = Named.Built.Layout.Transit.Stations.FindByPredicate([Station](const FDreamCityStation& Each) { return Each.Name == Station; });
		return Found ? Found->Title : FString(TEXT("(no station)"));
	};

	const FNamed Titled = Square(TEXT("Title = \"Market\";"), TEXT("Stops { Station = \"{district} Station\"; }"));
	if (!TestFalse(TEXT("the square compiles"), Titled.City.HasErrors()))
	{
		return false;
	}
	TestEqual(TEXT("a station the city does not title is called by the title of its district"), TitleOf(Titled, TEXT("Middle")), FString(TEXT("Market Station")));
	TestEqual(TEXT("one it titles keeps its title"), TitleOf(Titled, TEXT("Far")), FString(TEXT("East End")));

	TSet<FString> Names;
	const FNamed Untitled = Square(TEXT(""), TEXT("Stops { Station = \"{district} Station\"; }"));
	for (const FDreamCityNamedStreet& Street : Untitled.Built.Layout.NamedStreets)
	{
		Names.Add(Street.Name);
	}
	const FString ByStreet = TitleOf(Untitled, TEXT("Middle"));
	TestTrue(FString::Printf(TEXT("its district untitled, by the named street nearest it (%s)"), *ByStreet),
		ByStreet.EndsWith(TEXT(" Station")) && Names.Contains(ByStreet.LeftChop(8)));

	const FNamed Silent = Square(TEXT("Title = \"Market\";"), TEXT(""));
	TestEqual(TEXT("a table saying nothing of stations leaves it its name"), TitleOf(Silent, TEXT("Middle")), FString(TEXT("Middle")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesMadeBeforeTest, "DreamCity.NamedStreets.Names.ACityMadeBeforeItsNamesWereOnItsPlatesSaysItLacksThem",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesMadeBeforeTest::RunTest(const FString& Parameters)
{
	// Made before data version 51 (Signs), a city with roads or stations says it lacks its names on its plates and its stops and
	// stations called by them, so the editor says to bake it again; one made at 51, or with neither, does not.
	const TCHAR* const Lacking = TEXT("its streets' names on their plates, and its stops and stations called by them");
	UDreamCityData* City = NewObject<UDreamCityData>();
	TestFalse(TEXT("a city of no roads and no stations lacks nothing of them"), City->LackingSince(50).Contains(Lacking));
	City->Network.ParentEdges.AddDefaulted();
	TestTrue(TEXT("one with a road made at 50 lacks them"), City->LackingSince(50).Contains(Lacking));
	TestFalse(TEXT("made at 51, it does not"), City->LackingSince(51).Contains(Lacking));
	UDreamCityData* Rails = NewObject<UDreamCityData>();
	Rails->Transit.Stations.AddDefaulted();
	TestTrue(TEXT("and one with a station made at 50 lacks them too"), Rails->LackingSince(50).Contains(Lacking));
	TestTrue(TEXT("this build makes 51 or later"), UDreamCityData::LatestVersion() >= 51);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStreetNamesLocTest, "DreamCity.Loc.ACitysOwnWordsAreWrittenForDreamLocByKeysThatStand",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityStreetNamesLocTest::RunTest(const FString& Parameters)
{
	// A city's own words are its streets' names it writes itself -- a road drawn by hand's Title, its streets block's Name -- and
	// its places' titles, each by a key of what it names: a street's identity, a district's name. Its streets named from a table
	// are their table's parts, not here. A street whose identity changed is said renamed from the key it was known by, found by
	// an edge of its own.
	const FNamed Named = Build(Titled(Files(TEXT("Names = Town;"), TEXT("Title = \"Old Town\";")), TEXT("High Street")));
	if (!TestFalse(TEXT("the town compiles"), Named.City.HasErrors()))
	{
		return false;
	}
	const FDreamCityLayout& Layout = Named.Built.Layout;
	const FDreamCityNamedStreet* High = Drawn(Layout);
	if (!TestNotNull(TEXT("its road drawn by hand"), High))
	{
		return false;
	}
	const TArray<DreamCity::Loc::FEntry> Entries = DreamCity::Loc::CityEntriesOf(Named.City, Layout);
	const DreamCity::Loc::FEntry* Street = Entries.FindByPredicate([](const DreamCity::Loc::FEntry& Each) { return Each.Kind == TEXT("street"); });
	TestTrue(TEXT("the road drawn by hand, by its street's identity, its anchor said"), Street && Street->Key == TEXT("street.") + High->Id.ToString()
		&& Street->Source == TEXT("High Street") && Street->ContextOf(TEXT("anchor")) == High->Anchor.ToString() && Street->ContextOf(TEXT("drawn")) == TEXT("true"));
	TestEqual(TEXT("one street: those named from the table are its parts"), Entries.FilterByPredicate([](const DreamCity::Loc::FEntry& Each) { return Each.Kind == TEXT("street"); }).Num(), 1);
	TestTrue(TEXT("and its district's title, by its name"), Entries.ContainsByPredicate([](const DreamCity::Loc::FEntry& Each)
	{
		return Each.Key == TEXT("district.All") && Each.Source == TEXT("Old Town") && Each.Kind == TEXT("place");
	}));

	// Known before by another key, one of its edges that street's anchor: renamed from it. Said renamed before, still so.
	const FString EdgeId = Layout.Network.ParentEdges.IsValidIndex(High->Parents[0]) ? Layout.Network.ParentEdges[High->Parents[0]].Id.ToString() : FString();
	DreamCity::Loc::FEntry Before;
	Before.Key = TEXT("street.DC:street:0000000000000001");
	Before.Source = TEXT("High Street");
	Before.Kind = TEXT("street");
	Before.Context.Emplace(TEXT("anchor"), EdgeId);
	const TArray<DreamCity::Loc::FEntry> Renamed = DreamCity::Loc::CityEntriesOf(Named.City, Layout, MakeArrayView(&Before, 1));
	const DreamCity::Loc::FEntry* Now = Renamed.FindByPredicate([](const DreamCity::Loc::FEntry& Each) { return Each.Kind == TEXT("street"); });
	TestTrue(TEXT("renamed from the key it had"), Now && Now->RenamedFrom == Before.Key);
	const FString List = DreamCity::Loc::ListOf(TEXT("Cities/Small.dct"), /*bPlugin=*/false, Renamed);
	TestTrue(TEXT("which the list says"), List.Contains(FString::Printf(TEXT("\"renamedFrom\": \"%s\""), *Before.Key)) && List.Contains(TEXT("\"namespace\": \"DCity/Small\"")));
	const TArray<DreamCity::Loc::FEntry> Read = DreamCity::Loc::ReadList(List);
	TestTrue(TEXT("and reads back"), Read.Num() == Renamed.Num() && Read.ContainsByPredicate([&Before](const DreamCity::Loc::FEntry& Each)
	{
		return Each.RenamedFrom == Before.Key && !Each.ContextOf(TEXT("anchor")).IsEmpty();
	}));
	const TArray<DreamCity::Loc::FEntry> Again = DreamCity::Loc::CityEntriesOf(Named.City, Layout, Read);
	const DreamCity::Loc::FEntry* Still = Again.FindByPredicate([](const DreamCity::Loc::FEntry& Each) { return Each.Kind == TEXT("street"); });
	TestTrue(TEXT("and written again, still renamed"), Still && Still->RenamedFrom == Before.Key);
	const TArray<DreamCity::Loc::FEntry> Fresh = DreamCity::Loc::CityEntriesOf(Named.City, Layout, Entries);
	TestTrue(TEXT("one never renamed is not"), !Fresh.ContainsByPredicate([](const DreamCity::Loc::FEntry& Each) { return !Each.RenamedFrom.IsEmpty(); }));

	// Written beside the project's sources, its .dct's path under the project, once while it says the same.
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Intermediate/DLoc/extract/DreamCity"), Named.City.File + TEXT(".json"));
	IFileManager::Get().Delete(*Path);
	bool bFirst = false;
	bool bSecond = true;
	TestTrue(TEXT("the city's list written"), DreamCity::Loc::WriteCityList(Named.City, Layout, &bFirst) && bFirst && FPaths::FileExists(Path));
	TestTrue(TEXT("and not again"), DreamCity::Loc::WriteCityList(Named.City, Layout, &bSecond) && !bSecond);
	IFileManager::Get().Delete(*Path);
	return true;
}

#endif
