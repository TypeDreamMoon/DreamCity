// Copyright DreamMoon. All Rights Reserved.

// Names tables (City.md, Streets and names): what a names table holds as it is read -- its stems, how each class of road is
// named, how doors are numbered, the classes it names no street of, how stops are called -- and each thing written wrong of
// one, said.

#include "DreamCityDcgCompiler.h"
#include "DreamCityGrammarCodes.h"
#include "DreamCityLoc.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityNamesTableTests
{
	int32 Count(const TArray<FDreamCityDiagnostic>& Diagnostics, const TCHAR* Code)
	{
		int32 Out = 0;
		for (const FDreamCityDiagnostic& Each : Diagnostics)
		{
			Out += Each.Code == Code ? 1 : 0;
		}
		return Out;
	}

	/** What a names table of this body says as it is read. */
	TArray<FDreamCityDiagnostic> Said(const TCHAR* Body)
	{
		return DreamCity::Dcg::Compile(FString::Printf(TEXT("names T\n{\n    %s\n}\n"), Body), TEXT("T.dcg")).Diagnostics;
	}
}

using namespace DreamCityNamesTableTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamesTableReadTest, "DreamCity.Grammar.Names.ATableIsReadAsItIsWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamesTableReadTest::RunTest(const FString& Parameters)
{
	const TCHAR* const Source = TEXT(R"DCG(
names Harbour
{
    Stems = { "Qingshi", "Yingqiao", "Liuhe" };
    Skip = { Ramp };
    Formats {
        Arterial = "{stem} Avenue";
        Local = "{stem} Street{seq}";
        Lane = "{parent} Lane {n}";
    }
    Numbers {
        Format = "{n} {street}";
        Sub = "{n}{sub}";
        Odd = Right;
        Step = 20m;
    }
    Stops { Cross = "{street} & {cross}"; Along = "{street}"; }
}
)DCG");
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(Source, TEXT("Harbour.dcg"));
	TestEqual(TEXT("read without a word said"), Read.Diagnostics.Num(), 0);
	if (!TestEqual(TEXT("one table"), Read.Grammars.Num(), 1))
	{
		return false;
	}
	const FDreamCityGrammarIR& Table = Read.Grammars[0];
	TestTrue(TEXT("a names table, named Harbour"), Table.bNames && Table.Name == TEXT("Harbour"));
	TestTrue(TEXT("no grammar, profile or table of another kind"), !Table.bProfile && !Table.bBrands && !Table.bAdverts);
	const FDreamCityNameTable& Names = Table.Names;
	TestEqual(TEXT("its stems, in order"), Names.Stems, TArray<FString>({ TEXT("Qingshi"), TEXT("Yingqiao"), TEXT("Liuhe") }));
	TestEqual(TEXT("a format for each of three classes"), Names.Formats.Num(), 3);
	const FString* Arterial = Names.FormatOf(TEXT("Arterial"));
	const FString* Lane = Names.FormatOf(TEXT("Lane"));
	TestTrue(TEXT("an arterial's"), Arterial && *Arterial == TEXT("{stem} Avenue"));
	TestTrue(TEXT("a lane's, by the street it branches off"), Lane && *Lane == TEXT("{parent} Lane {n}"));
	TestNull(TEXT("none for a class it does not say"), Names.FormatOf(TEXT("Collector")));
	TestEqual(TEXT("ramps given no name"), Names.Skip, TArray<FName>({ TEXT("Ramp") }));
	TestTrue(TEXT("its doors numbered as it says"), Names.NumberFormat == TEXT("{n} {street}") && Names.SubFormat == TEXT("{n}{sub}") && !Names.bOddLeft
		&& FMath::IsNearlyEqual(Names.Step, 2000.0));
	TestTrue(TEXT("its stops called as it says"), Names.StopCross == TEXT("{street} & {cross}") && Names.StopAlong == TEXT("{street}"));

	// Saying only its stems, a table numbers doors as a street's name and a number, odd on the left, a pair every 10 m.
	const FDreamCityDcgResult Plain = DreamCity::Dcg::Compile(TEXT("names P { Stems = { \"A\" }; }"), TEXT("P.dcg"));
	const FDreamCityNameTable Default = Plain.Grammars.IsEmpty() ? FDreamCityNameTable() : Plain.Grammars[0].Names;
	TestTrue(TEXT("a table of stems alone"), Plain.Diagnostics.IsEmpty() && Default.Stems.Num() == 1 && Default.Formats.IsEmpty());
	TestTrue(TEXT("and calls no stop"), Default.StopCross.IsEmpty() && Default.StopAlong.IsEmpty());
	TestTrue(TEXT("numbers its doors by default"), Default.NumberFormat == TEXT("{street}{n}") && Default.SubFormat == TEXT("{n}-{sub}") && Default.bOddLeft
		&& FMath::IsNearlyEqual(Default.Step, 1000.0));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamesTableWrongTest, "DreamCity.Grammar.Names.WhatIsWrongOfATableIsSaid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamesTableWrongTest::RunTest(const FString& Parameters)
{
	using namespace DreamCity::GrammarCodes;
	TestEqual(TEXT("a table of no stems"), Count(Said(TEXT("Formats { Local = \"{stem} Street\"; }")), NamesWithoutStems), 1);
	TestEqual(TEXT("a table of an empty set of them"), Count(Said(TEXT("Stems = { };")), NamesWithoutStems), 1);
	TestEqual(TEXT("a format filling what a table does not"), Count(Said(TEXT("Stems = { \"A\" }; Formats { Local = \"{stem} {district}\"; }")), NamesUnknownPlaceholder), 1);
	TestEqual(TEXT("one left open"), Count(Said(TEXT("Stems = { \"A\" }; Formats { Local = \"{stem\"; }")), NamesUnknownPlaceholder), 1);
	TestEqual(TEXT("a door's number filling what it does not"), Count(Said(TEXT("Stems = { \"A\" }; Numbers { Format = \"{stem}{n}\"; }")), NamesUnknownPlaceholder), 1);
	TestEqual(TEXT("the odd numbers on no side"), Count(Said(TEXT("Stems = { \"A\" }; Numbers { Odd = Up; }")), NamesNumbersWrong), 1);
	TestEqual(TEXT("a pair of numbers along nothing"), Count(Said(TEXT("Stems = { \"A\" }; Numbers { Step = 0m; }")), NamesNumbersWrong), 1);
	TestEqual(TEXT("a stem that is no string"), Count(Said(TEXT("Stems = { A };")), WrongArgument), 1);
	TestEqual(TEXT("a format that is no string"), Count(Said(TEXT("Stems = { \"A\" }; Formats { Local = 3; }")), WrongArgument), 1);
	TestEqual(TEXT("a property a table has not"), Count(Said(TEXT("Stems = { \"A\" }; Colour = Red;")), UnknownArgument), 1);

	// A stem given twice is drawn once, and said; it is no error.
	const FDreamCityDcgResult Twice = DreamCity::Dcg::Compile(TEXT("names T { Stems = { \"A\", \"B\", \"A\" }; }"), TEXT("T.dcg"));
	TestEqual(TEXT("a stem given twice"), Count(Twice.Diagnostics, NamesStemTwice), 1);
	TestTrue(TEXT("as a warning"), Twice.Diagnostics.Num() == 1 && Twice.Diagnostics[0].Severity == EDreamCityDiagnosticSeverity::Warning);
	TestTrue(TEXT("the table keeps it once"), !Twice.Grammars.IsEmpty() && Twice.Grammars[0].Names.Stems == TArray<FString>({ TEXT("A"), TEXT("B") }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityNamesTableLocTest, "DreamCity.Loc.ANamesTablesStemsAndFormatsAreWrittenForDreamLoc",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityNamesTableLocTest::RunTest(const FString& Parameters)
{
	// A street named from a table is its stem in its class's format: what a localization translates are those parts, by keys
	// of the table and the stem or the class, so a city laid otherwise, its streets named again, needs nothing translated anew.
	const FDreamCityDcgResult Read = DreamCity::Dcg::Compile(TEXT(R"DCG(
names Harbour
{
    Stems = { "Qingshi", "Yingqiao" };
    Formats { Local = "{stem} Street"; Lane = "{parent} Lane {n}"; }
    Numbers { Format = "{n} {street}"; }
    Stops { Cross = "{street} & {cross}"; Station = "{district} Station"; }
}
)DCG"), TEXT("Harbour.dcg"));
	if (!TestEqual(TEXT("one table"), Read.Grammars.Num(), 1))
	{
		return false;
	}
	const FDreamCityGrammarIR* Table = &Read.Grammars[0];
	const TArray<DreamCity::Loc::FEntry> Entries = DreamCity::Loc::EntriesOf(MakeArrayView(&Table, 1));
	TMap<FString, const DreamCity::Loc::FEntry*> ByKey;
	for (const DreamCity::Loc::FEntry& Entry : Entries)
	{
		ByKey.Add(Entry.Key, &Entry);
	}
	const auto Is = [&ByKey](const TCHAR* Key, const TCHAR* Source, const TCHAR* Kind)
	{
		const DreamCity::Loc::FEntry* const* Found = ByKey.Find(Key);
		return Found && (*Found)->Source == Source && (*Found)->Kind == Kind;
	};
	TestTrue(TEXT("each stem, by the table and the stem"), Is(TEXT("names.Harbour.stem.Qingshi"), TEXT("Qingshi"), TEXT("street-stem"))
		&& Is(TEXT("names.Harbour.stem.Yingqiao"), TEXT("Yingqiao"), TEXT("street-stem")));
	TestTrue(TEXT("each class's format, by the table and the class"), Is(TEXT("names.Harbour.format.Local"), TEXT("{stem} Street"), TEXT("street-format"))
		&& Is(TEXT("names.Harbour.format.Lane"), TEXT("{parent} Lane {n}"), TEXT("street-format")));
	TestTrue(TEXT("how its doors are addressed, and a number shared"), Is(TEXT("names.Harbour.number"), TEXT("{n} {street}"), TEXT("street-format"))
		&& Is(TEXT("names.Harbour.sub"), TEXT("{n}-{sub}"), TEXT("street-format")));
	TestTrue(TEXT("how its stops and stations are called, where it says"), Is(TEXT("names.Harbour.stop.cross"), TEXT("{street} & {cross}"), TEXT("place-format"))
		&& Is(TEXT("names.Harbour.stop.station"), TEXT("{district} Station"), TEXT("place-format")) && !ByKey.Contains(TEXT("names.Harbour.stop.along")));
	TestEqual(TEXT("and nothing else: no name whole"), Entries.Num(), 8);
	const DreamCity::Loc::FEntry* const* Stem = ByKey.Find(TEXT("names.Harbour.stem.Qingshi"));
	TestTrue(TEXT("a stem says which classes it names"), Stem && (*Stem)->Context.ContainsByPredicate([](const TPair<FString, FString>& Each)
	{
		return Each.Key == TEXT("classes") && Each.Value == TEXT("Local, Lane");
	}));
	const FString List = DreamCity::Loc::ListOf(TEXT("Library/grammars/Harbour.dcg"), /*bPlugin=*/true, Entries);
	TestTrue(TEXT("in the file's list, of its namespace"), List.Contains(TEXT("\"namespace\": \"DCity/Harbour\"")) && List.Contains(TEXT("\"key\": \"names.Harbour.stem.Qingshi\"")));
	return true;
}

#endif
