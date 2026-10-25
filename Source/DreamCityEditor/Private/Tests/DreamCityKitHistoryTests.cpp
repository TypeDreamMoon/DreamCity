// Copyright DreamMoon. All Rights Reserved.

// The kit editor's undo: each edit a step, undone and done again on the files; a rename's kit and grammar one step; a
// file changed since by something else left as it is, nothing undone; a new edit forgetting what was undone.

#include "HAL/FileManager.h"
#include "KitEditor/DreamCityKitFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityKitHistoryTest, "DreamCity.Editor.Kits.EditsAreUndoneAndDoneAgainOnTheFiles",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityKitHistoryTest::RunTest(const FString& Parameters)
{
	const FString Root = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/KitHistory") / FGuid::NewGuid().ToString(EGuidFormats::Digits));
	ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Root, false, true); };
	const FString KitPath = FPaths::ConvertRelativePathToFull(Root / TEXT("kits/Test.dck")).Replace(TEXT("\\"), TEXT("/"));
	const FString GrammarPath = Root / TEXT("grammars/Test.dcg");
	const FString Original = TEXT("kit \"@test/kits/Test\"\n{\n    Wall { Size = (3m, 3m, 20cm); }\n}\n");
	const FString GrammarText = TEXT("// Kit.Wall\n");
	TestTrue(TEXT("a kit to edit"), FFileHelper::SaveStringToFile(Original, *KitPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));
	TestTrue(TEXT("a grammar naming it"), FFileHelper::SaveStringToFile(GrammarText, *GrammarPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM));

	FDreamCityPackages Packages;
	Packages.Roots.Add(TEXT("test"), Root);
	FDreamCityKitFiles Files(Packages);
	Files.Scan();
	const TSharedPtr<FDreamCityKitFile> File = Files.Find(KitPath);
	if (!TestTrue(TEXT("the kit is found"), File.IsValid()))
	{
		return false;
	}
	const auto OnDisk = [](const FString& Path)
	{
		FString Text;
		FFileHelper::LoadFileToString(Text, *Path);
		return Text;
	};
	TestTrue(TEXT("nothing to undo yet"), Files.UndoName().IsEmpty());

	// Two edits, each a step.
	const FString Taller = Original.Replace(TEXT("(3m, 3m, 20cm)"), TEXT("(3m, 4m, 20cm)"));
	const FString Wider = Taller.Replace(TEXT("(3m, 4m, 20cm)"), TEXT("(5m, 4m, 20cm)"));
	FString Error;
	Files.BeginStep(TEXT("set Size of Wall"));
	TestTrue(TEXT("an edit is written"), Files.Write(*File, Taller, Error));
	Files.EndStep();
	TestTrue(TEXT("another, outside a step, is one of its own"), Files.Write(*File, Wider, Error));
	TestEqual(TEXT("the last step is undone first"), Files.UndoName(), FString(TEXT("edit of Test.dck")));

	FString What;
	TestTrue(TEXT("undone"), Files.Undo(What, Error));
	TestEqual(TEXT("the file as it was before the last edit"), OnDisk(KitPath), Taller);
	TestEqual(TEXT("and the kit editor's text with it"), File->Text, Taller);
	TestTrue(TEXT("undone again"), Files.Undo(What, Error) && What == TEXT("set Size of Wall"));
	TestEqual(TEXT("the file as it was"), OnDisk(KitPath), Original);
	TestFalse(TEXT("nothing more to undo"), Files.Undo(What, Error));
	TestTrue(TEXT("done again"), Files.Redo(What, Error));
	TestEqual(TEXT("the first edit's text"), OnDisk(KitPath), Taller);

	// A new edit forgets what was undone.
	Files.BeginStep(TEXT("set Size of Wall"));
	Files.Write(*File, Wider, Error);
	Files.EndStep();
	TestTrue(TEXT("a new edit forgets what was undone"), Files.RedoName().IsEmpty());

	// A rename: the kit and a grammar written in one step, and undone as one.
	const FString Renamed = Wider.Replace(TEXT("Wall {"), TEXT("Pier {"));
	Files.BeginStep(TEXT("renamed Wall to Pier"));
	Files.Write(*File, Renamed, Error);
	TestTrue(TEXT("the grammar is written in the step"), Files.WriteSource(GrammarPath, GrammarText, TEXT("// Kit.Pier\n"), EDreamCityKitFileEncoding::Utf8));
	Files.EndStep();
	TestTrue(TEXT("the rename is undone"), Files.Undo(What, Error) && What == TEXT("renamed Wall to Pier"));
	TestTrue(TEXT("the kit and the grammar both as they were"), OnDisk(KitPath) == Wider && OnDisk(GrammarPath) == GrammarText);

	// A file changed since by something else: nothing is done again, and it stays as it is.
	const FString Elsewhere = Wider + TEXT("// a note\n");
	FFileHelper::SaveStringToFile(Elsewhere, *KitPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
	Files.Reload(*File);
	TestFalse(TEXT("a file changed since is not written over"), Files.Redo(What, Error));
	TestTrue(FString::Printf(TEXT("and it is said (%s)"), *Error), Error.Contains(TEXT("changed since")));
	TestTrue(TEXT("the kit and the grammar as they are"), OnDisk(KitPath) == Elsewhere && OnDisk(GrammarPath) == GrammarText);
	return true;
}

#endif
