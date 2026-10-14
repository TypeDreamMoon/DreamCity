// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityCacheFixture.h"

#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityTests
{
	bool FNudgedFile::Read(const FString& Path, FString& OutText) const
	{
		if (!FFileHelper::LoadFileToString(OutText, *Path))
		{
			return false;
		}
		if (!From.IsEmpty() && FPaths::IsSamePath(Path, File))
		{
			OutText.ReplaceInline(*From, *To, ESearchCase::CaseSensitive);
		}
		return true;
	}

	FDreamCityCompiledCity CompileLibrary(FAutomationTestBase& Test, const TCHAR* Package, const FString& From, const FString& To)
	{
		FNudgedFile Nudged;
		Nudged.File = DreamCity::Project::ResolveCity(Package);
		Nudged.From = From;
		Nudged.To = To;
		FString Text;
		Test.TestTrue(TEXT("the nudge is in the city's text"), From.IsEmpty() || (FFileHelper::LoadFileToString(Text, *Nudged.File) && Text.Contains(From, ESearchCase::CaseSensitive)));
		FDreamCityProjectSources Sources;
		Sources.Files = &Nudged;
		Sources.Meshes = &DreamCity::Project::AssetMeshes();
		return DreamCity::Project::CompileCity(Nudged.File, Sources);
	}

	bool LibraryMeshExists(const FString& Mesh)
	{
		return DreamCity::Project::MeshExists(Mesh);
	}
}

#endif
