// Copyright DreamMoon. All Rights Reserved.

// The plugin's behaviours as a round trip, the corpus of DreamCity's trees: every .dtr of its DTree/ folder builds into a tree
// of its own; that tree, decompiled, is the text kept for it under Tests/Corpus/ -- what DreamStateTree makes of DreamCity's
// nodes, so a node renamed, a parameter given a new default or a payload changed shows here -- and that text builds again into
// a tree that decompiles to the same text. On a miss the text made is written beside the kept one, as `.actual`.

#include "DstDriver.h"
#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "StateTree.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityBehaviourRoundTripTests
{
	/** The text without its header, which names the asset it was built into. */
	FString WithoutHeader(const FString& Text)
	{
		TArray<FString> Lines;
		Text.Replace(TEXT("\r\n"), TEXT("\n")).ParseIntoArray(Lines, TEXT("\n"), /*bCullEmpty*/ false);
		Lines.RemoveAll([](const FString& Line) { return Line.StartsWith(TEXT("StateTree(")); });
		return FString::Join(Lines, TEXT("\n"));
	}

	/** Builds Text, of the source at Path, into the scratch tree Name, and decompiles it, header and all; false, said, where
	 *  either fails. */
	bool BuildAndDecompile(FAutomationTestBase& Test, const FString& Path, const FString* Text, const FString& Name, FString& OutText)
	{
		using namespace UE::DreamStateTree::Compiler;
		FDstBuildOptions Options;
		Options.bSave = false;
		Options.OverrideAssetPath = FString::Printf(TEXT("/Game/DreamCityTests/RoundTrip/%s.%s"), *Name, *Name);
		const FDstFileResult Built = Text ? BuildDstText(Path, *Text, Options) : BuildDstFile(Path, Options);
		if (!Built.Succeeded() || !Built.Generated.IsSet() || !Built.Generated->Asset)
		{
			Test.AddError(FString::Printf(TEXT("%s does not build: %s"), *Path, *FormatDstDiagnostics(Built.Diagnostics)));
			return false;
		}
		FDstDecompileOptions Decompiling;
		Decompiling.FilePath = Path;
		UE::DreamStateTree::Lang::FDstDiagnosticSink Sink;
		if (!DecompileDstAsset(*Built.Generated->Asset, Decompiling, OutText, Sink))
		{
			Test.AddError(FString::Printf(TEXT("%s does not decompile: %s"), *Path, *FormatDstDiagnostics(Sink)));
			return false;
		}
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityBehaviourRoundTripTest, "DreamCity.Behaviour.Text.TheBehavioursComeBackAsTheyWereWritten",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityBehaviourRoundTripTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityBehaviourRoundTripTests;
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("DreamCity"));
	if (!TestTrue(TEXT("the plugin"), Plugin.IsValid()))
	{
		return false;
	}
	const FString Sources = FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), TEXT("DTree")));
	const FString Corpus = FPaths::ConvertRelativePathToFull(FPaths::Combine(Plugin->GetBaseDir(), TEXT("Tests"), TEXT("Corpus")));
	TArray<FString> Files;
	IFileManager::Get().FindFilesRecursive(Files, *Sources, TEXT("*.dtr"), /*Files*/ true, /*Directories*/ false);
	Files.Sort();
	TestTrue(TEXT("the plugin's behaviours"), Files.Num() >= 5);
	for (const FString& File : Files)
	{
		FString Relative = File;
		FPaths::MakePathRelativeTo(Relative, *(Sources + TEXT("/")));
		const FString Name = FPaths::GetBaseFilename(File);
		FString First;
		if (!BuildAndDecompile(*this, File, nullptr, Name + TEXT("_Written"), First))
		{
			continue;
		}
		// As kept.
		const FString Kept = FPaths::Combine(Corpus, Relative);
		FString KeptText;
		const bool bKept = FFileHelper::LoadFileToString(KeptText, *Kept);
		if (!bKept || WithoutHeader(KeptText) != WithoutHeader(First))
		{
			FFileHelper::SaveStringToFile(WithoutHeader(First), *(Kept + TEXT(".actual")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
			AddError(FString::Printf(TEXT("%s is not as kept in %s: what it is now is written beside it"), *Relative, *Kept));
		}
		// And back again.
		FString Second;
		if (BuildAndDecompile(*this, File, &First, Name + TEXT("_Again"), Second))
		{
			TestEqual(FString::Printf(TEXT("%s the same again"), *Relative), WithoutHeader(Second), WithoutHeader(First));
		}
	}
	return true;
}

#endif
