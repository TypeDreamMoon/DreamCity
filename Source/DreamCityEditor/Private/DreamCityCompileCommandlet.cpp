// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCompileCommandlet.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "DreamCityWorldCompile.h"
#include "EditorWorldUtils.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityCompileCommandletPrivate
{
	/** How many warnings are printed before the rest are only counted. */
	constexpr int32 WarningsShown = 20;

	bool SaveAsset(UObject& Asset)
	{
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		UPackage* Package = Asset.GetOutermost();
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), FPackageName::GetAssetPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, &Asset, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
		return bSaved;
	}

	UWorld::InitializationValues WorldValues()
	{
		UWorld::InitializationValues Values;
		Values.RequiresHitProxies(false);
		Values.ShouldSimulatePhysics(false);
		Values.EnableTraceCollision(true);
		Values.CreateNavigation(false);
		Values.CreateAISystem(false);
		Values.AllowAudioPlayback(false);
		Values.CreatePhysicsScene(true);
		return Values;
	}

	/** A new map with a sun, a sky and the city drawn in it. */
	bool CreateMap(const FString& Path, UDreamCityData& Data, const FString& City)
	{
		UPackage* Package = CreatePackage(*Path);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, FName(FPackageName::GetShortName(Path)), Package);
		World->SetFlags(RF_Public | RF_Standalone);
		DreamCityEditor::FurnishNewMap(*World, Data);
		DreamCityEditor::PlaceCity(*World, Data, City);

		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(Path, FPackageName::GetMapPackageExtension());
		const bool bSaved = UPackage::SavePackage(Package, World, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
		World->DestroyWorld(false);
		return bSaved;
	}
}

UDreamCityCompileCommandlet::UDreamCityCompileCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityCompileCommandlet::Main(const FString& Params)
{
	using namespace DreamCityCompileCommandletPrivate;

	FString CityArgument;
	if (!FParse::Value(*Params, TEXT("City="), CityArgument))
	{
		UE_LOG(LogDreamCity, Error, TEXT("Usage: -run=DreamCityCompile -City=<file.dct | @scope/package> [-Asset=/Game/...] [-Map=/Game/...] [-NoMap]"));
		return 1;
	}
	const FString File = DreamCity::Project::ResolveCity(CityArgument);
	const FString Name = FPaths::GetBaseFilename(File);
	FString AssetPath = FString::Printf(TEXT("/Game/DreamCity/%s"), *Name);
	FParse::Value(*Params, TEXT("Asset="), AssetPath);
	FString MapPath = AssetPath + TEXT("_Map");
	FParse::Value(*Params, TEXT("Map="), MapPath);
	const bool bMap = !FParse::Param(*Params, TEXT("NoMap"));
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(AssetPath, false, &Reason) || !FPackageName::IsValidLongPackageName(MapPath, false, &Reason))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s"), *Reason.ToString());
		return 1;
	}

	// A map that is already there is read from -- its splines -- and drawn into.
	TUniquePtr<FScopedEditorWorld> Existing;
	if (bMap && FPackageName::DoesPackageExist(MapPath))
	{
		Existing = MakeUnique<FScopedEditorWorld>(MapPath, WorldValues());
		if (!Existing->GetWorld())
		{
			UE_LOG(LogDreamCity, Error, TEXT("Could not load %s"), *MapPath);
			return 1;
		}
	}
	UWorld* World = Existing ? Existing->GetWorld() : nullptr;

	// Compile and build.
	UE_LOG(LogDreamCity, Display, TEXT("Compiling %s%s"), *File, World ? *FString::Printf(TEXT(" with the splines of %s"), *MapPath) : TEXT(""));
	const double Started = FPlatformTime::Seconds();
	FDreamCityCompiledCity City;
	FDreamCityBuiltCity Built;
	if (!DreamCity::Project::CompileAndBuild(File, World, City, Built))
	{
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s"), *Diagnostic.ToString());
		}
		return 1;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Built %d blocks and %d lots in %.1f s"), Built.Layout.Blocks.Num(), Built.Layout.Lots.Num(), FPlatformTime::Seconds() - Started);
	TArray<FDreamCityDiagnostic> Diagnostics = City.Diagnostics;
	Diagnostics.Append(Built.Diagnostics);
	DreamCityEditor::LogDiagnostics(Diagnostics, WarningsShown);

	// Bake into the asset, and draw it in the map.
	UDreamCityData* Data = DreamCity::Project::LoadOrCreateData(AssetPath);
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return DreamCity::Project::MeshExists(Mesh); });
	int32 Triangles = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		Triangles += Surface.Indices.Num() / 3;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Baked %d triangles in %d surfaces, %d pieces of %d meshes; %d errors, %d warnings"),
		Triangles, Data->Surfaces.Num(), Data->InstanceCount(), Data->Instances.Num(), Data->Errors, Data->Warnings);
	Data->MarkPackageDirty();
	if (!SaveAsset(*Data))
	{
		return 1;
	}
	if (!bMap)
	{
		return 0;
	}
	if (World)
	{
		DreamCityEditor::PlaceCity(*World, *Data, CityArgument);
		return DreamCityEditor::SaveWorld(*World) ? 0 : 1;
	}
	return CreateMap(MapPath, *Data, CityArgument) ? 0 : 1;
}
