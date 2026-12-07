// Copyright DreamMoon. All Rights Reserved.

// A headless compile of a map reads the zones drawn in it: the commandlet loads the map and compiles with its level, as the
// editor does, so a zone that reserves the town as a park changes the lots the city is made of, and a zone that names a
// district the city lacks is said and left out.

#include "Components/SplineComponent.h"
#include "DreamCityCompileCommandlet.h"
#include "Dom/JsonObject.h"
#include "DreamCityZoneActor.h"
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

namespace DreamCityZoneMapTests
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

	/** What a verify run reported: whether it was read, how many lots the city has, and the codes it said. */
	struct FReport
	{
		bool bRead = false;
		int32 Lots = 0;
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

	/** Lays a zone over Box, its corners straight. */
	ADreamCityZoneActor* Lay(UWorld& World, const TCHAR* Label, const FBox2D& Box)
	{
		ADreamCityZoneActor* Zone = World.SpawnActor<ADreamCityZoneActor>();
		Zone->SetActorLabel(Label);
		Zone->Spline->ClearSplinePoints(false);
		for (const FVector& Corner : { FVector(Box.Min.X, Box.Min.Y, 0), FVector(Box.Max.X, Box.Min.Y, 0), FVector(Box.Max.X, Box.Max.Y, 0), FVector(Box.Min.X, Box.Max.Y, 0) })
		{
			Zone->Spline->AddSplinePoint(Corner, ESplineCoordinateSpace::World, false);
		}
		for (int32 Index = 0; Index < 4; ++Index)
		{
			Zone->Spline->SetSplinePointType(Index, ESplinePointType::Linear, false);
		}
		Zone->Spline->SetClosedLoop(true, false);
		Zone->Spline->UpdateSpline();
		return Zone;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityZoneMapTest, "DreamCity.Editor.Zones.AHeadlessCompileOfAMapReadsItsZones",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FDreamCityZoneMapTest::RunTest(const FString& Parameters)
{
	using namespace DreamCityZoneMapTests;
	// A private mount writes only to this test's unique Saved directory, never to project content.
	const FString Token = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	const FString Mount = TEXT("/DreamCityZoneMap_") + Token + TEXT("/");
	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("DreamCityTests/ZoneMap") / Token) + TEXT("/");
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

	// A map with two zones in it: one that reserves the whole town as a park, one that names a district the town lacks.
	const FString MapPath = Mount + TEXT("Map");
	{
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, TEXT("Map"), CreatePackage(*MapPath));
		if (!TestNotNull(TEXT("a map"), World))
		{
			return false;
		}
		World->SetFlags(RF_Public | RF_Standalone);
		ADreamCityZoneActor* Park = Lay(*World, TEXT("Whole Town Park"), FBox2D(FVector2D(-1000.0, -1000.0), FVector2D(21000.0, 16000.0)));
		Park->Rules.bReserve = true;
		Park->Rules.Reserve = EDreamCityZoneReserve::Park;
		ADreamCityZoneActor* Nowhere = Lay(*World, TEXT("Nowhere"), FBox2D(FVector2D(100.0, 100.0), FVector2D(900.0, 900.0)));
		Nowhere->Rules.bDistrict = true;
		Nowhere->Rules.District = TEXT("Nowhere");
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
	TestEqual(TEXT("the city compiles with the map's level: a zone left out is a warning"), Verify(*FString::Printf(TEXT("-Map=%s"), *MapPath), WithMap), 0);
	TestEqual(TEXT("and without a map"), Verify(TEXT("-NoMap"), WithoutMap), 0);
	const FReport Read = ReadReport(WithMap);
	const FReport Plain = ReadReport(WithoutMap);
	if (!TestTrue(TEXT("both runs reported"), Read.bRead && Plain.bRead))
	{
		return false;
	}
	TestTrue(TEXT("the zone that names a district the town lacks is said (DCT7001)"), Read.Codes.Contains(TEXT("DCT7001")));
	TestFalse(TEXT("a city compiled with no level has no zones to say anything of"), Plain.Codes.Contains(TEXT("DCT7001")));
	TestTrue(FString::Printf(TEXT("the zone that reserves the town as a park changes its lots: one to a block (%d), where it had a street of them (%d)"), Read.Lots, Plain.Lots),
		Read.Lots > 0 && Read.Lots < Plain.Lots);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
