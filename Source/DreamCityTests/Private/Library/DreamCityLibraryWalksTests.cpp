// Copyright DreamMoon. All Rights Reserved.

// Nothing the library's cities stand stands in a walk, nor leaves one narrower than it asks: a bus shelter by the kerb, in
// the street's furniture, the walk behind it the stop's own, the boulevard's giving way to it where a stop stands.

#include "DreamCityDckCompiler.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityLibraryWalksTests
{
	/** Mesh bounds from the assets, as a bake has them. */
	class FAssetMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const FString Object = Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
			const UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Object, nullptr, LOAD_NoWarn | LOAD_Quiet);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};
}

using namespace DreamCityLibraryWalksTests;

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityLibraryWalksTest, "DreamCity.Library.Walks.NothingStandsInTheWalksOfTheLibrarysCities",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityLibraryWalksTest::RunTest(const FString& Parameters)
{
	const FAssetMeshes Meshes;
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	for (const TCHAR* Package : { TEXT("@dreamcity/cities/Island"), TEXT("@dreamcity/cities/Medieval"), TEXT("@dreamcity/cities/Night"), TEXT("@dreamcity/cities/Wards") })
	{
		FString File;
		FDreamCityPackages::Default().Resolve(Package, TEXT(".dct"), File);
		const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
		if (!TestFalse(FString::Printf(TEXT("%s compiles"), Package), City.HasErrors()))
		{
			continue;
		}
		const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
		int32 InTheWalk = 0;
		int32 Narrow = 0;
		for (const FDreamCityDiagnostic& Each : Built.Diagnostics)
		{
			const bool bIn = Each.Code == TEXT("DCG5070");
			const bool bNarrow = Each.Code == TEXT("DCG5071");
			InTheWalk += bIn ? 1 : 0;
			Narrow += bNarrow ? 1 : 0;
			if (bIn || bNarrow)
			{
				AddInfo(FString::Printf(TEXT("%s: %s %s"), Package, *Each.Code, *Each.Message));
			}
		}
		TestEqual(FString::Printf(TEXT("%s: nothing stands in a walk"), Package), InTheWalk, 0);
		TestEqual(FString::Printf(TEXT("%s: no walk narrower than it asks"), Package), Narrow, 0);
	}
	return true;
}

#endif
