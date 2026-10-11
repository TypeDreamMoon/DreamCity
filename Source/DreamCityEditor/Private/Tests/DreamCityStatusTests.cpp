// Copyright DreamMoon. All Rights Reserved.

// A city's asset says why it should be baked again: a source changed or gone since the bake, or grammars baked in a
// form this build no longer reads. The expansion that does not read back is marked so, not merely left empty.

#include "DreamCityData.h"
#include "DreamCityProject.h"
#include "DreamCityWorldCompile.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityStatusReasonsTest, "DreamCity.Editor.Status.AnAssetSaysWhyItShouldBeBakedAgain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityStatusReasonsTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/Status") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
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

	// The layout fingerprint leads what is written: one written by a build whose structs differed.
	if (!TestTrue(TEXT("a fingerprint was written"), Bytes.Num() > 8))
	{
		return false;
	}
	Bytes[0] ^= 0xFF;
	AddExpectedMessage(TEXT("baked in a form this build no longer reads"), ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1, false);
	const FDreamCityExpansion Other = Read();
	TestTrue(TEXT("another form reads as unreadable"), Other.bUnreadable);
	TestTrue(TEXT("and empty"), Other.IsEmpty() && Other.MissingMeshes.IsEmpty());
	return true;
}

#endif
