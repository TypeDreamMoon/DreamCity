// Copyright DreamMoon. All Rights Reserved.

// A city's asset says why it should be baked again: a source changed or gone since the bake, grammars baked in a form
// this build no longer reads, or what an older DreamCity did not bake that a bake now would give it -- not merely being
// older. An older city keeps what made it when saved again, as a cook saves it. Grammars written beside their schema
// read back by it when the structs have changed since; written before there was one, they are marked unreadable, not
// merely left empty.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityWorldCompile.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/CustomVersion.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UObject/StrongObjectPtr.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStatusReasonsTest, "DreamCity.Editor.Status.AnAssetSaysWhyItShouldBeBakedAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStatusReasonsTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/Status") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT { DreamCityEditorTests::DeleteFixtureDirectory(Directory); };
	const FString Kept = Directory / TEXT("Kept.dct");
	const FString Edited = Directory / TEXT("Edited.dct");
	const FString Gone = Directory / TEXT("Gone.dct");
	const FString Text = TEXT("city Town(Seed = 1) { }\n");
	FFileHelper::SaveStringToFile(Text, *Kept);
	FFileHelper::SaveStringToFile(Text, *Edited);

	UDreamCityData* Data = NewObject<UDreamCityData>();
	Data->Sources.Add(Kept, DreamCity::Project::Fingerprint(Text));
	TestEqual(TEXT("an asset whose sources are as baked has nothing to say"), DreamCityEditor::WhyToBakeAgain(*Data).Num(), 0);

	Data->Sources.Add(Edited, DreamCity::Project::Fingerprint(TEXT("city Town(Seed = 2) { }\n")));
	Data->Sources.Add(Gone, DreamCity::Project::Fingerprint(Text));
	Data->Expansion.bUnreadable = true;
	const TArray<FString> Why = DreamCityEditor::WhyToBakeAgain(*Data);
	const auto Says = [&Why](const FString& What) { return Why.ContainsByPredicate([&What](const FString& Reason) { return Reason.Contains(What); }); };
	TestEqual(TEXT("one reason each"), Why.Num(), 3);
	TestTrue(TEXT("a source edited since the bake"), Says(Edited + TEXT(" changed")));
	TestTrue(TEXT("a source gone since the bake"), Says(Gone + TEXT(" gone")));
	TestTrue(TEXT("grammars this build cannot read"), Says(TEXT("no longer reads")));
	TestFalse(TEXT("an asset made in memory has no saved version to be old"), Says(TEXT("older DreamCity")));

	// Saved by an older DreamCity, it lacks what a bake now would add: what every city has, and what it has itself asks for.
	UDreamCityData* Plain = NewObject<UDreamCityData>();
	TestFalse(TEXT("a city with no bus lines saved before the stops' places does not lack them"), Plain->LackingSince(27).Contains(TEXT("the places people wait at its stops")));
	TestTrue(TEXT("one saved before the junctions' controls lacks them"), Plain->LackingSince(21).Contains(TEXT("how its roads come into junctions")));
	Plain->Traffic.Lines.AddDefaulted();
	TestTrue(TEXT("one with bus lines lacks the places people wait at its stops"), Plain->LackingSince(27).Contains(TEXT("the places people wait at its stops")));

	// What it read of its level, the ways out of its lots, what its fills laid: lacking where it has a level, lots, blocks.
	TestEqual(TEXT("a city of none of them saved before them lacks nothing"), Plain->LackingSince(30).Num(), 0);
	Plain->LevelPaths.Add(TEXT("Town/Main"));
	Plain->Lots.AddDefaulted();
	Plain->Blocks.AddDefaulted();
	const TArray<FString> Since = Plain->LackingSince(30);
	TestTrue(TEXT("one that read its level lacks what it read"), Since.Contains(TEXT("what it read of its level, for telling when it falls behind it")));
	TestTrue(TEXT("one with lots lacks their ways out"), Since.Contains(TEXT("the ways from its garages and doors to its streets")));
	TestTrue(TEXT("one with blocks lacks what its fills laid"), Since.Contains(TEXT("what its fills laid, for keeping its small roads")));
	// Its signs' words: lacking where it has words or brands to write, saved before there were atlases of them.
	const TCHAR* const Atlas = TEXT("its signs' and ads' words drawn once each in an atlas");
	TestFalse(TEXT("a city with no words or brands lacks no atlas of them"), Plain->LackingSince(41).Contains(Atlas));
	Plain->Expansion.SignWords.Add({ FDreamCityId(), { TEXT("Inn") } });
	TestTrue(TEXT("one with words saved before atlases lacks one"), Plain->LackingSince(41).Contains(Atlas));
	TestEqual(TEXT("nothing at the latest version"), Plain->LackingSince(UDreamCityData::LatestVersion()).Num(), 0);

	// Made in memory -- or baked since it was read -- it is this build's, and keeps what its fills laid.
	TestTrue(TEXT("an asset made in memory is made at the latest version"), Plain->MadeVersion() == UDreamCityData::LatestVersion() && Plain->KeepsFills());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStatusMadeAtTest, "DreamCity.Editor.Status.AnOlderCityKeepsWhatMadeItWhenSavedAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStatusMadeAtTest::RunTest(const FString& Parameters)
{
	const int32 Latest = UDreamCityData::LatestVersion();
	// Read from a package an older DreamCity saved, at 43, saying nothing of what made it: made at 43.
	const TStrongObjectPtr<UDreamCityData> Older(NewObject<UDreamCityData>());
	Older->StreetPieces.AddDefaulted();
	Older->NoteRead(43);
	TestEqual(TEXT("read from a package saved at 43, it was made at 43"), Older->MadeVersion(), 43);

	// Saved again at this build's version -- as the cook saves every package -- and read back from that: still 43.
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes, /*bIsPersistent*/ true);
	FObjectAndNameAsStringProxyArchive Save(Writer, false);
	Older->Serialize(Save);
	const TStrongObjectPtr<UDreamCityData> Again(NewObject<UDreamCityData>());
	FMemoryReader Reader(Bytes, /*bIsPersistent*/ true);
	FObjectAndNameAsStringProxyArchive Load(Reader, false);
	Load.SetCustomVersions(Save.GetCustomVersions());
	Again->Serialize(Load);
	Again->NoteRead(Latest);
	TestEqual(TEXT("saved again at the latest version and read back, it was still made at 43"), Again->MadeVersion(), 43);
	TestTrue(TEXT("and lacks what came after it: with pieces along its streets, where its trees stand"),
		Again->LackingSince(Again->MadeVersion()).Contains(TEXT("where its trees stand, for their leaves to fall from")));

	// Baked again, it holds this build's.
	++Again->Revision;
	TestEqual(TEXT("baked again, it is made at the latest version"), Again->MadeVersion(), Latest);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityUnreadableExpansionTest, "DreamCity.Editor.Status.GrammarsBakedInAnotherFormReadAsUnreadable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityUnreadableExpansionTest::RunTest(const FString& Parameters)
{
	FDreamCityExpansion Expansion;
	Expansion.Grammars.AddDefaulted();
	Expansion.MissingMeshes.Add(TEXT("/Game/Missing"));
	TArray<uint8> Bytes;
	FMemoryWriter Writer(Bytes);
	Expansion.Serialize(Writer);
	const auto Read = [this, &Bytes, &Writer]()
	{
		FMemoryReader Reader(Bytes);
		Reader.SetCustomVersions(Writer.GetCustomVersions());
		FDreamCityExpansion Out;
		Out.Serialize(Reader);
		return Out;
	};
	const FDreamCityExpansion Same = Read();
	TestFalse(TEXT("read back as written, it reads"), Same.bUnreadable);
	TestEqual(TEXT("with its grammars"), Same.Grammars.Num(), 1);

	// The layout fingerprint leads what is written: one written by a build whose structs differed reads by the schema
	// written beside it.
	if (!TestTrue(TEXT("a fingerprint was written"), Bytes.Num() > 8))
	{
		return false;
	}
	Bytes[0] ^= 0xFF;
	const FDreamCityExpansion Other = Read();
	TestFalse(TEXT("another form reads by its schema"), Other.bUnreadable);
	TestTrue(TEXT("with its grammars and missing meshes"), Other.Grammars.Num() == 1 && Other.MissingMeshes.Num() == 1);

	// Written before there was a schema: a fingerprint, the names and the bytes, nothing beside them.
	TArray<uint8> Older;
	FMemoryWriter OlderWriter(Older);
	uint64 Fingerprint = 1;
	TArray<FString> Names;
	TArray<uint8> Properties = { 1, 2, 3 };
	OlderWriter << Fingerprint << Names;
	Properties.BulkSerialize(OlderWriter);
	FMemoryReader OlderReader(Older);
	// 28: the data version before grammars were written beside their schema.
	for (const FCustomVersion& Version : Writer.GetCustomVersions().GetAllVersions())
	{
		OlderReader.SetCustomVersion(Version.Key, Version.GetFriendlyName() == TEXT("DreamCityData") ? 28 : Version.Version, Version.GetFriendlyName());
	}
	AddExpectedMessage(TEXT("baked in a form this build no longer reads"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	FDreamCityExpansion Unread;
	Unread.Serialize(OlderReader);
	TestTrue(TEXT("another form with no schema reads as unreadable"), Unread.bUnreadable);
	TestTrue(TEXT("and empty"), Unread.IsEmpty() && Unread.MissingMeshes.IsEmpty());
	return true;
}

#endif
