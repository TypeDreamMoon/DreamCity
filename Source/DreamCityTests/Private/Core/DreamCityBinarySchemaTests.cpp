// Copyright DreamMoon. All Rights Reserved.

// Binary written beside its schema reads back into structs that have changed since: by name, a field moved found where it
// was written, one added keeping its default, one gone passed over, one of another kind converted where it can be. As it
// was written, it reads straight back; a schema that does not parse reads nothing.

#include "DreamCityBinarySchema.h"
#include "DreamCityData.h"
#include "DreamCityTestSchemaTypes.h"
#include "Grammar/DreamCityGrammarTestUtils.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBinarySchemaTest, "DreamCity.Core.BinarySchema.WrittenByOtherStructsReadsBackByName",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBinarySchemaTest::RunTest(const FString& Parameters)
{
	FDreamCityTestOld Old;
	Old.Name = TEXT("Corner");
	for (const int32 Count : { 3, -4 })
	{
		FDreamCityTestInnerOld& Inner = Old.Inner.AddDefaulted_GetRef();
		Inner.Count = Count;
		Inner.Label = Count > 0 ? TEXT("A") : TEXT("B");
		Inner.Gone = 1.5;
	}
	Old.Values.Add(TEXT("Height"), 12.5);
	Old.Values.Add(TEXT("Width"), 3.0);
	Old.Shade = EDreamCityTestShade::Dark;
	Old.Where = FVector(1.0, 2.0, 3.0);
	Old.bFlag = true;
	Old.Numbers = { 5, 6, 7 };
	Old.Dropped = TEXT("gone");
	TArray<uint8> Bytes;
	TArray<FString> Names;
	TArray<FString> Schema;
	DreamCity::BinarySchema::Write(*FDreamCityTestOld::StaticStruct(), &Old, Bytes, Names, Schema);
	TestEqual(TEXT("a line for each struct reached"), Schema.Num(), 2);

	// As written: straight back.
	FDreamCityTestOld Same;
	TestTrue(TEXT("as written, it reads"), DreamCity::BinarySchema::Read(*FDreamCityTestOld::StaticStruct(), &Same, Bytes, Names, Schema));
	TestTrue(TEXT("and is what was written"), Same.Name == Old.Name && Same.Inner.Num() == 2 && Same.Inner[1].Label == TEXT("B") && Same.Values.FindRef(TEXT("Height")) == 12.5
		&& Same.Shade == EDreamCityTestShade::Dark && Same.Where == Old.Where && Same.bFlag && Same.Numbers == Old.Numbers && Same.Dropped == TEXT("gone"));

	// Into the structs as they are now.
	FDreamCityTestNew New;
	if (!TestTrue(TEXT("into other structs, it reads by the schema"), DreamCity::BinarySchema::Read(*FDreamCityTestNew::StaticStruct(), &New, Bytes, Names, Schema)))
	{
		return true;
	}
	TestEqual(TEXT("a field moved is found"), New.Numbers, Old.Numbers);
	TestTrue(TEXT("a bool"), New.bFlag);
	TestEqual(TEXT("a native struct"), New.Where, Old.Where);
	TestEqual(TEXT("a name read as a string"), New.Name, FString(TEXT("Corner")));
	TestEqual(TEXT("a map"), New.Values.Num(), 2);
	TestEqual(TEXT("its values"), New.Values.FindRef(TEXT("Width")), 3.0);
	TestEqual(TEXT("an enum"), New.Shade, EDreamCityTestShade::Dark);
	TestEqual(TEXT("a field added keeps its default"), New.Fresh, 42);
	if (TestEqual(TEXT("an array of structs"), New.Inner.Num(), 2))
	{
		TestEqual(TEXT("its fields by name"), New.Inner[0].Label, FString(TEXT("A")));
		TestEqual(TEXT("an integer read into a floating point"), New.Inner[1].Count, -4.0);
		TestEqual(TEXT("a field added to an inner struct keeps its default"), New.Inner[1].Added, 7);
	}

	// A schema that does not parse reads nothing.
	FDreamCityTestNew Broken;
	TestFalse(TEXT("a schema that does not parse"), DreamCity::BinarySchema::Read(*FDreamCityTestNew::StaticStruct(), &Broken, Bytes, Names, { TEXT("|") }));
	// Bytes cut short do not read to their end.
	TArray<uint8> Short = Bytes;
	Short.SetNum(Bytes.Num() / 2);
	FDreamCityTestNew Cut;
	TestFalse(TEXT("bytes cut short"), DreamCity::BinarySchema::Read(*FDreamCityTestNew::StaticStruct(), &Cut, Short, Names, Schema));

	// What a city's asset keeps of its grammars has a schema: every property of it is of a kind one describes.
	TestTrue(TEXT("what grows a city's lots is described"), !DreamCity::BinarySchema::SchemaOf(*FDreamCityExpansion::StaticStruct()).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBinarySchemaGrammarTest, "DreamCity.Core.BinarySchema.AGrammarWrittenByOtherStructsReadsBackWhole",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBinarySchemaGrammarTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityTests::Grammar;
	const TCHAR* const Source = TEXT(R"DCG(grammar Read
{
    Lot  -> extrude(lot.height) Mass
    Mass -> comp(Faces) { Front: Face  Side: Face  Back: Face  Top: Roof }
    Face -> split(X) "[Start][Rest]"
    Start(Size = 1m) when edge.start_turn < 0deg -> poly(Material = "inside")
    Start -> poly(Material = "outside")
    Rest(Size = 1m, Scalable) -> split(Z) "[Floor]*"
    Floor(Size = 3m, Scalable) -> poly(Material = "wall")
    Roof -> poly(Material = "roof")
}
)DCG");
	FDreamCityGrammarIR Grammar;
	if (!CompileGrammar(*this, Source, TEXT("Read"), Grammar))
	{
		return false;
	}
	// As many as a city has, so that what is read allocates as a city's does.
	FDreamCityExpansion Expansion;
	for (int32 Copy = 0; Copy < 24; ++Copy)
	{
		FDreamCityGrammarIR& Each = Expansion.Grammars.Add_GetRef(Grammar);
		Each.Name = FName(TEXT("Read"), Copy);
	}
	Expansion.MissingMeshes.Add(TEXT("/Game/Missing"));
	TArray<uint8> Bytes;
	TArray<FString> Names;
	TArray<FString> Schema;
	DreamCity::BinarySchema::Write(*FDreamCityExpansion::StaticStruct(), &Expansion, Bytes, Names, Schema);
	TestTrue(FString::Printf(TEXT("a grammar reaches many structs (%d)"), Schema.Num()), Schema.Num() > 8);

	// Written by a build that named a field of the root otherwise: everything else read by the schema, every struct a
	// grammar holds with it, each read while the ones within it are found.
	Schema[0].ReplaceInline(TEXT("|MissingMeshes="), TEXT("|MeshesMissing="));
	FDreamCityExpansion Read;
	if (!TestTrue(TEXT("it reads by the schema"), DreamCity::BinarySchema::Read(*FDreamCityExpansion::StaticStruct(), &Read, Bytes, Names, Schema)))
	{
		return true;
	}
	TestTrue(TEXT("the field named otherwise is passed over"), Read.MissingMeshes.IsEmpty());
	if (TestEqual(TEXT("the grammars"), Read.Grammars.Num(), Expansion.Grammars.Num()))
	{
		for (int32 Copy = 0; Copy < Read.Grammars.Num(); ++Copy)
		{
			const FDreamCityGrammarIR& Back = Read.Grammars[Copy];
			TestTrue(FString::Printf(TEXT("each whole (%d)"), Copy), Back.Name == Expansion.Grammars[Copy].Name && Back.Rules.Num() == Grammar.Rules.Num() && Back.Symbols.Num() == Grammar.Symbols.Num());
		}
	}
	return true;
}

#endif
