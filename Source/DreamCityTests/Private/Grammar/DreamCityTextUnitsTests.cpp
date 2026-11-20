// Copyright DreamMoon. All Rights Reserved.

// The city's text reads times, masses and speeds -- 2s, 1.5min, 12kg, 2m/s, 25km/h -- each of its own measure; and every value
// written before reads as it did: a length in m, cm or mm, an angle in deg, an area in m2, a ratio in %, a length divided by a
// name that starts with s, as 4m/scope. A number written with a new unit was an unknown unit before, and no source of the
// library's writes one but where a piece says how it is used: so every other one of its .dck, .dcg and .dct reads to the token
// as it did.

#include "DreamCityDckCompiler.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTextUnitsTests
{
	/** A kit of one slot whose Size is (Value, 1m, 1m): what is said of its first length. */
	FDreamCityDckResult SizedBy(const TCHAR* Value)
	{
		return DreamCity::Dck::Compile(FString::Printf(TEXT("kit \"@test/kits/U\"\n{\n    A { Size = (%s, 1m, 1m); }\n}\n"), Value));
	}

	/** Where in Text a number is written with one of the units new to the text -- s, min, kg, m/s, km/h -- outside its strings and
	 *  comments, by line. */
	TArray<int32> NewUnitsIn(const FString& Text)
	{
		TArray<int32> Lines;
		int32 Line = 1;
		bool bString = false;
		bool bLineComment = false;
		bool bBlockComment = false;
		const auto IsLetter = [](const TCHAR C) { return FChar::IsAlpha(C) || C == TEXT('_'); };
		for (int32 At = 0; At < Text.Len(); ++At)
		{
			const TCHAR C = Text[At];
			if (C == TEXT('\n'))
			{
				++Line;
				bLineComment = false;
				continue;
			}
			if (bLineComment)
			{
				continue;
			}
			if (bBlockComment)
			{
				bBlockComment = !(C == TEXT('*') && At + 1 < Text.Len() && Text[At + 1] == TEXT('/'));
				continue;
			}
			if (bString)
			{
				bString = C != TEXT('"') || (At > 0 && Text[At - 1] == TEXT('\\'));
				continue;
			}
			if (C == TEXT('"'))
			{
				bString = true;
				continue;
			}
			if (C == TEXT('/') && At + 1 < Text.Len() && (Text[At + 1] == TEXT('/') || Text[At + 1] == TEXT('*')))
			{
				(Text[At + 1] == TEXT('/') ? bLineComment : bBlockComment) = true;
				++At;
				continue;
			}
			// A number: digits not part of a name, then its unit, the letters right after it.
			if (!FChar::IsDigit(C) || (At > 0 && (IsLetter(Text[At - 1]) || FChar::IsDigit(Text[At - 1]))))
			{
				continue;
			}
			int32 End = At;
			while (End < Text.Len() && (FChar::IsDigit(Text[End]) || Text[End] == TEXT('.')))
			{
				++End;
			}
			int32 UnitEnd = End;
			while (UnitEnd < Text.Len() && (IsLetter(Text[UnitEnd]) || FChar::IsDigit(Text[UnitEnd])))
			{
				++UnitEnd;
			}
			const FString Unit = Text.Mid(End, UnitEnd - End);
			const auto Over = [&Text, UnitEnd, &IsLetter](const TCHAR Per)
			{
				return UnitEnd + 1 < Text.Len() && Text[UnitEnd] == TEXT('/') && Text[UnitEnd + 1] == Per
					&& !(UnitEnd + 2 < Text.Len() && (IsLetter(Text[UnitEnd + 2]) || FChar::IsDigit(Text[UnitEnd + 2])));
			};
			if (Unit.Equals(TEXT("s"), ESearchCase::CaseSensitive) || Unit.Equals(TEXT("min"), ESearchCase::CaseSensitive) || Unit.Equals(TEXT("kg"), ESearchCase::CaseSensitive)
				|| (Unit.Equals(TEXT("m"), ESearchCase::CaseSensitive) && Over(TEXT('s'))) || (Unit.Equals(TEXT("km"), ESearchCase::CaseSensitive) && Over(TEXT('h'))))
			{
				Lines.AddUnique(Line);
			}
			At = UnitEnd - 1;
		}
		return Lines;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTextNewUnitsTest, "DreamCity.Text.Units.TimesMassesAndSpeedsAreReadEachOfItsOwnMeasure",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTextNewUnitsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTextUnitsTests;
	// Each read, and of its measure: none of them a length, so a Size says which it is.
	struct FMeasure
	{
		const TCHAR* Value;
		const TCHAR* Measure;
	};
	const FMeasure Measures[] = {
		{ TEXT("2s"), TEXT("a time") },
		{ TEXT("1.5min"), TEXT("a time") },
		{ TEXT("12kg"), TEXT("a mass") },
		{ TEXT("2m/s"), TEXT("a speed") },
		{ TEXT("25km/h"), TEXT("a speed") },
		{ TEXT("(2m/s) * 1s"), TEXT("") },
		{ TEXT("3m / 2s"), TEXT("a speed") },
	};
	for (const FMeasure& Each : Measures)
	{
		const FDreamCityDckResult Result = SizedBy(Each.Value);
		if (FString(Each.Measure).IsEmpty())
		{
			TestFalse(FString::Printf(TEXT("%s is a length, a speed times a time"), Each.Value), Result.HasErrors());
			TestTrue(FString::Printf(TEXT("%s is 200 cm"), Each.Value), !Result.HasErrors() && FMath::IsNearlyEqual(Result.Kits[0].Slots[0].Size.X, 200.0));
			continue;
		}
		const FDreamCityDiagnostic* Said = Result.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DckCodes::Dimension; });
		TestTrue(FString::Printf(TEXT("%s is read as %s, and is no length"), Each.Value, Each.Measure), Said && Said->Message.Contains(Each.Measure));
		TestFalse(FString::Printf(TEXT("%s is no unknown unit"), Each.Value), Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Code == DreamCity::DckCodes::BadNumber; }));
	}
	// What is still no unit.
	for (const TCHAR* Unknown : { TEXT("3ms"), TEXT("2mi"), TEXT("5sec"), TEXT("4kmh") })
	{
		TestTrue(FString::Printf(TEXT("%s is an unknown unit, as it was"), Unknown), SizedBy(Unknown).Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == DreamCity::DckCodes::BadNumber;
		}));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityTextOldUnitsTest, "DreamCity.Text.Units.WhatWasWrittenBeforeReadsAsItDid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityTextOldUnitsTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTextUnitsTests;
	struct FLength
	{
		const TCHAR* Value;
		double Centimetres;
	};
	const FLength Lengths[] = {
		{ TEXT("5m"), 500.0 }, { TEXT("5cm"), 5.0 }, { TEXT("5mm"), 0.5 }, { TEXT("1m/2"), 50.0 }, { TEXT("1m / 4"), 25.0 }, { TEXT("2m * 50%"), 100.0 },
		{ TEXT("90deg / 90deg * 1m"), 100.0 }, { TEXT("2m2 / 1m"), 200.0 }, { TEXT("0"), 0.0 }, { TEXT("1m/2/2"), 25.0 },
	};
	for (const FLength& Each : Lengths)
	{
		const FDreamCityDckResult Result = SizedBy(Each.Value);
		TestTrue(FString::Printf(TEXT("%s reads as %g cm"), Each.Value, Each.Centimetres), !Result.HasErrors() && FMath::IsNearlyEqual(Result.Kits[0].Slots[0].Size.X, Each.Centimetres));
	}
	// A length over a name that starts with s, or with a slash's h, is divided by the name, as it was: a kit has no names.
	for (const TCHAR* Divided : { TEXT("4m/scope"), TEXT("4m/s2"), TEXT("4km/half"), TEXT("4m/ s") })
	{
		const FDreamCityDckResult Result = SizedBy(Divided);
		TestTrue(FString::Printf(TEXT("%s divides by a name the kit does not know, as it did"), Divided), Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic)
		{
			return Diagnostic.Code == DreamCity::DckCodes::UnknownName || Diagnostic.Code == DreamCity::DckCodes::BadNumber;
		}));
		TestFalse(FString::Printf(TEXT("%s is no speed"), Divided), Result.Diagnostics.ContainsByPredicate([](const FDreamCityDiagnostic& Diagnostic) { return Diagnostic.Message.Contains(TEXT("a speed")); }));
	}

	// The library's every source: a number written with a new unit only where a piece says how it is used -- in a kit's react,
	// carry and door blocks -- so every other line reads to the token as it did.
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	if (!TestTrue(TEXT("the plugin"), Plugin.IsValid()))
	{
		return false;
	}
	TArray<FString> Files;
	const FString Library = FPaths::Combine(Plugin->GetBaseDir(), TEXT("Library"));
	for (const TCHAR* Extension : { TEXT("*.dck"), TEXT("*.dcg"), TEXT("*.dct") })
	{
		TArray<FString> Found;
		IFileManager::Get().FindFilesRecursive(Found, *Library, Extension, true, false);
		Files.Append(Found);
	}
	TestTrue(FString::Printf(TEXT("the library's sources (%d)"), Files.Num()), Files.Num() > 10);
	for (const FString& File : Files)
	{
		FString Text;
		if (!TestTrue(FString::Printf(TEXT("%s reads"), *File), FFileHelper::LoadFileToString(Text, *File)))
		{
			continue;
		}
		TArray<FString> Lines;
		Text.ParseIntoArrayLines(Lines, false);
		for (const int32 Line : NewUnitsIn(Text))
		{
			const FString& Written = Lines.IsValidIndex(Line - 1) ? Lines[Line - 1] : FString();
			const bool bUsed = File.EndsWith(TEXT(".dck")) && (Written.Contains(TEXT("react {")) || Written.Contains(TEXT("carry {")) || Written.Contains(TEXT("door {")));
			TestTrue(FString::Printf(TEXT("%s:%d writes a new unit only where a piece says how it is used: %s"), *FPaths::GetCleanFilename(File), Line, *Written.TrimStartAndEnd()), bUsed);
		}
	}
	return true;
}

#endif
