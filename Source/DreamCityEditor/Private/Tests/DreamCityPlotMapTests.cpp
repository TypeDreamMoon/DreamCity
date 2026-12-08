// Copyright DreamMoon. All Rights Reserved.

// A headless compile of a map reads the plots drawn in it: the commandlet loads the map, finds the city actor and compiles with
// its level, as the editor does, and a plot on a road drawn by hand is reported as a landmark there is.

#include "DreamCityCompileCommandlet.h"

#include "Dom/JsonObject.h"
#include "DreamCityPlotActor.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "DreamCityFixtureFiles.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "PackageTools.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UObjectIterator.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace DreamCityPlotMapTests
{
	const TCHAR* const TownText = TEXT(R"DCT(city Town(Seed = 3)
{
    Boundary = rect(Size = (200m, 150m), Center = (100m, 75m));

    network {
        Main = line((-10m, 75m), (210m, 75m), Class = Road);
        class Road { Width = 10m; Sidewalk = 2m; }
    }

    district All {
        Fill = grid(Cell = (60m, 40m), Class = Road);
        Lots = subdivide(Frontage = 10m .. 16m, MaxDepth = 20m, MinArea = 60m2);
        Height = 9m .. 15m;
    }
}
)DCT");

	/** What a verify run reported: whether it compiled, and the codes it said. */
	struct FReport
	{
		bool bRead = false;
		int32 Lots = 0;
		int32 Pieces = 0;
		FString LotIds;
		TArray<FString> Codes;
	};

	FReport ReadReport(const FString& File)
	{
		FReport Report;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *File) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return Report;
		}
		Report.bRead = true;
		Report.Lots = Root->GetIntegerField(TEXT("lots"));
		Report.Pieces = Root->GetIntegerField(TEXT("pieces"));
		Report.LotIds = Root->GetStringField(TEXT("lotIds"));
		const TArray<TSharedPtr<FJsonValue>>* Diagnostics = nullptr;
		if (Root->TryGetArrayField(TEXT("diagnostics"), Diagnostics))
		{
			for (const TSharedPtr<FJsonValue>& Value : *Diagnostics)
			{
				const TSharedPtr<FJsonObject>* Object = nullptr;
				if (Value->TryGetObject(Object))
				{
					Report.Codes.Add((*Object)->GetStringField(TEXT("code")));
				}
			}
		}
		return Report;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPlotMapTest, "DreamCity.Editor.Plots.AHeadlessCompileOfAMapReadsItsPlots",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityPlotMapTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityPlotMapTests;
	// A private mount writes only to this test's unique Saved directory, never to project content.
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityPlotMap_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/PlotMap") / Token) + TEXT("/");
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPackageName::RegisterMountPoint(Mount, Directory);
	const auto Unload = [&Mount]()
	{
		TArray<UPackage*> Packages;
		for (TObjectIterator<UPackage> It; It; ++It)
		{
			if (It->GetName().StartsWith(Mount))
			{
				It->SetDirtyFlag(false);
				Packages.Add(*It);
			}
		}
		UPackageTools::FUnloadPackageParams Params(Packages);
		Params.bUnloadDirtyPackages = true;
		Params.bResetTransBuffer = false;
		UPackageTools::UnloadPackages(Params);
	};
	ON_SCOPE_EXIT
	{
		Unload();
		FPackageName::UnRegisterMountPoint(Mount, Directory);
		TestTrue(TEXT("removed the private fixture directory"), DreamCityEditorTests::DeleteFixtureDirectory(Directory));
	};

	// A map with two plots in it: one on the town's main road, one in the open.
	const FString MapPath = Mount + TEXT("Map");
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*MapPath));
		if (!TestNotNull(TEXT("a map"), World))
		{
			return false;
		}
		World->SetFlags(RF_Public | RF_Standalone);
		ADreamCityPlotActor* OnRoad = World->SpawnActor<ADreamCityPlotActor>(FVector(5000, 7500, 0), FRotator::ZeroRotator);
		OnRoad->Extent = FVector2D(1000, 1000);
		OnRoad->SetActorLabel(TEXT("Bridge House"));
		ADreamCityPlotActor* Fine = World->SpawnActor<ADreamCityPlotActor>(FVector(14000, 2500, 0), FRotator::ZeroRotator);
		Fine->Extent = FVector2D(800, 800);
		Fine->SetActorLabel(TEXT("Cottage"));
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(MapPath, FPackageName::GetMapPackageExtension());
		const bool bSaved = UPackage::SavePackage(World->GetPackage(), World, *Filename, Args);
		World->DestroyWorld(false);
		if (!TestTrue(TEXT("saved the map"), bSaved))
		{
			return false;
		}
	}
	Unload();

	const FString City = Directory / TEXT("Town.dct");
	if (!TestTrue(TEXT("wrote the city"), FFileHelper::SaveStringToFile(FString(TownText), *City)))
	{
		return false;
	}

	// The commandlet as `dcc.ps1 verify` runs it: compile and build, with the map's level, and write the report.
	const auto Verify = [&](const TCHAR* Where, const FString& Report)
	{
		UDreamCityCompileCommandlet* Commandlet = NewObject<UDreamCityCompileCommandlet>();
		const FString Params = FString::Printf(TEXT("-City=\"%s\" -Asset=%sAsset %s -Verify -Report=\"%s\""), *City, *Mount, Where, *Report);
		return Commandlet->Main(Params);
	};
	const FString WithMap = Directory / TEXT("WithMap.json");
	const FString WithoutMap = Directory / TEXT("WithoutMap.json");
	TestEqual(TEXT("the city compiles with the map's level"), Verify(*FString::Printf(TEXT("-Map=%s"), *MapPath), WithMap), 0);
	TestEqual(TEXT("and without a map"), Verify(TEXT("-NoMap"), WithoutMap), 0);
	const FReport Read = ReadReport(WithMap);
	const FReport Plain = ReadReport(WithoutMap);
	if (!TestTrue(TEXT("both runs reported"), Read.bRead && Plain.bRead))
	{
		return false;
	}
	TestTrue(TEXT("the plot on the main road is reported as a landmark on a road is"), Read.Codes.Contains(TEXT("DCT5301")));
	TestFalse(TEXT("a city compiled with no level has no plots to report"), Plain.Codes.Contains(TEXT("DCT5301")));
	TestTrue(TEXT("and the plots change the lots the city is made of"), !Read.LotIds.IsEmpty() && Read.LotIds != Plain.LotIds);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
