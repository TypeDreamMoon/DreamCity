// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityDcgCompiler.h"
#include "DreamCityFit.h"
#include "DreamCityRandom.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/NameAsStringProxyArchive.h"
#include "UObject/Class.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityFitCaseIndicesTest, "DreamCity.Grammar.Fit.SymbolIndicesPreserveWrittenCase",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityFitCaseIndicesTest::RunTest(const FString& Parameters)
{
	FDreamCityFitString Pattern;
	FString Error;
	int32 Offset = 0;
	if (!TestTrue(TEXT("case variants parse"), DreamCity::Fit::Parse(TEXT("[A, a, A]"), Pattern, Error, Offset)))
	{
		return false;
	}
	TestEqual(TEXT("two distinct spellings"), Pattern.Symbols.Num(), 2);
	TestTrue(TEXT("their first offsets"), Pattern.SymbolOffsets == TArray<int32>{ 1, 4 });

	// The persisted pattern must keep its indices even where FName does not keep display case.
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	FNameAsStringProxyArchive Save(Writer);
	FDreamCityFitString::StaticStruct()->SerializeItem(Save, &Pattern, nullptr);
	FDreamCityFitString Back;
	FMemoryReader Reader(Bytes);
	FNameAsStringProxyArchive Load(Reader);
	FDreamCityFitString::StaticStruct()->SerializeItem(Load, &Back, nullptr);
	const TArray<FDreamCityFitSymbol> Symbols = { { 100.0, false }, { 200.0, false } };
	FDreamCityRandom Random(17);
	const FDreamCityFitResult Fit = DreamCity::Fit::Solve(Back, Symbols, 400.0, EDreamCityFitMode::Start, Random);
	TestEqual(TEXT("both spellings have their own size"), Fit.Status, EDreamCityFitStatus::Filled);
	if (TestEqual(TEXT("three pieces after serialization"), Fit.Pieces.Num(), 3))
	{
		TestEqual(TEXT("first uppercase index"), Fit.Pieces[0].Symbol, 0);
		TestEqual(TEXT("lowercase index"), Fit.Pieces[1].Symbol, 1);
		TestEqual(TEXT("repeated uppercase reuses its index"), Fit.Pieces[2].Symbol, 0);
		TestEqual(TEXT("lowercase keeps its separate size"), Fit.Pieces[1].Size, 200.0);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityDcgFitCaseTest, "DreamCity.Grammar.Parser.EveryFitSymbolKeepsItsWrittenCase",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityDcgFitCaseTest::RunTest(const FString& Parameters)
{
	const FString Prefix = TEXT("    Lot -> split(X) \"");
	for (const TCHAR* Pattern : { TEXT("[A][a]"), TEXT("[A, a]"), TEXT("[A]<[a], [A]>"), TEXT("[A]{a: 1, A: 1}") })
	{
		const FString Source = TEXT("grammar G {\n") + Prefix + Pattern + TEXT("\"\n    A(Size = 1m) -> nil\n}");
		const FDreamCityDcgResult Result = DreamCity::Dcg::Compile(Source, TEXT("Case.dcg"));
		TestTrue(FString::Printf(TEXT("%s rejects the lowercase reference"), Pattern), Result.HasErrors());
		const FDreamCityDiagnostic* Diagnostic = Result.Diagnostics.FindByPredicate([](const FDreamCityDiagnostic& Item)
		{
			return Item.Code == DreamCity::GrammarCodes::UnknownSymbol;
		});
		if (TestNotNull(TEXT("the missing symbol is diagnosed"), Diagnostic))
		{
			TestEqual(TEXT("the fit's line"), Diagnostic->Line, 2);
			TestEqual(TEXT("the lowercase occurrence's column"), Diagnostic->Column,
				Prefix.Len() + FString(Pattern).Find(TEXT("a"), ESearchCase::CaseSensitive) + 1);
		}
	}
	const FDreamCityDcgResult Valid = DreamCity::Dcg::Compile(TEXT("grammar G { Lot -> split(X, Override = { A: 2m }) \"[A][A]\" A(Size = 1m) -> nil }"));
	if (!TestFalse(TEXT("repeated exact spelling stays valid"), Valid.HasErrors()) || !TestEqual(TEXT("one grammar"), Valid.Grammars.Num(), 1))
	{
		return false;
	}
	const FDreamCityGrammarSplit& Split = Valid.Grammars[0].Rules[0].Split;
	TestEqual(TEXT("one symbol binding for repeated exact spelling"), Split.Symbols.Num(), 1);
	TestEqual(TEXT("one matching override"), Split.Overrides.Num(), 1);
	TestTrue(TEXT("the override is still applied"), Split.Overrides.IsValidIndex(0) && Split.Overrides[0] != INDEX_NONE);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
