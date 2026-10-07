// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCompileCommandlet.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLog.h"
#include "DreamCityProject.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

namespace DreamCityCompileCommandletPrivate
{
	/** How many warnings are printed before the rest are only counted. */
	constexpr int32 WarningsShown = 20;

	/** "/Game/Kit/SM_Wall" names the asset "/Game/Kit/SM_Wall.SM_Wall". */
	FString ObjectPathOf(const FString& Path)
	{
		return Path.Contains(TEXT(".")) ? Path : Path + TEXT(".") + FPackageName::GetShortName(Path);
	}

	UStaticMesh* LoadMesh(const FString& Path)
	{
		return LoadObject<UStaticMesh>(nullptr, *ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	/** Mesh bounds from the assets themselves. */
	class FEngineMeshes final : public IDreamCityDckMeshes
	{
	public:
		virtual bool Bounds(const FString& Path, FBox& OutBounds) const override
		{
			const UStaticMesh* Mesh = LoadMesh(Path);
			if (Mesh)
			{
				OutBounds = Mesh->GetBoundingBox();
			}
			return Mesh != nullptr;
		}
	};

	/** A package ("@scope/rest", "/Game/rest") through the package roots, anything else relative to the project. */
	FString ResolveCity(const FString& City, const FDreamCityPackages& Packages)
	{
		FString File;
		if ((City.StartsWith(TEXT("@")) || City.StartsWith(TEXT("/Game/"))) && Packages.Resolve(City, TEXT(".dct"), File))
		{
			return File;
		}
		return FPaths::IsRelative(City) ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), City) : City;
	}

	bool Save(UPackage* Package, UObject* Asset, const FString& Extension)
	{
		FSavePackageArgs Args;
		Args.TopLevelFlags = RF_Public | RF_Standalone;
		Args.SaveFlags = SAVE_NoError;
		const FString Filename = FPackageName::LongPackageNameToFilename(Package->GetName(), Extension);
		const bool bSaved = UPackage::SavePackage(Package, Asset, *Filename, Args);
		UE_LOG(LogDreamCity, Display, TEXT("%s %s"), bSaved ? TEXT("Saved") : TEXT("Could not save"), *Filename);
		return bSaved;
	}

	/** The city's asset: the one already saved at Path, or a new one. */
	UDreamCityData* LoadOrCreateData(const FString& Path)
	{
		const FString Name = FPackageName::GetShortName(Path);
		if (FPackageName::DoesPackageExist(Path))
		{
			if (UPackage* Package = LoadPackage(nullptr, *Path, LOAD_None))
			{
				if (UDreamCityData* Found = FindObject<UDreamCityData>(Package, *Name))
				{
					return Found;
				}
			}
		}
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		return NewObject<UDreamCityData>(Package, *Name, RF_Public | RF_Standalone);
	}

	/** A new map with a sun, a sky and the city drawn in it. */
	bool CreateMap(const FString& Path, UDreamCityData* Data)
	{
		UPackage* Package = CreatePackage(*Path);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, FName(FPackageName::GetShortName(Path)), Package);
		World->SetFlags(RF_Public | RF_Standalone);

		// Everything movable, so nothing waits on a lighting build.
		ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(FVector(0, 0, 10000), FRotator(-38, -50, 0));
		Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		Sun->GetComponent()->SetAtmosphereSunLight(true);
		ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0, 0, 10000), FRotator::ZeroRotator);
		Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Sky->GetLightComponent()->bRealTimeCapture = true;
		World->SpawnActor<ASkyAtmosphere>(FVector::ZeroVector, FRotator::ZeroRotator);
		World->SpawnActor<AExponentialHeightFog>(FVector::ZeroVector, FRotator::ZeroRotator);

		ADreamCityActor* City = World->SpawnActor<ADreamCityActor>(FVector::ZeroVector, FRotator::ZeroRotator);
#if WITH_EDITOR
		City->SetActorLabel(Data->City.IsEmpty() ? TEXT("City") : Data->City);
#endif
		City->City = Data;

#if WITH_EDITORONLY_DATA
		// The editor opens the map looking down over the whole city from its south-west.
		constexpr int32 PerspectiveView = 3; // ELevelViewportType::LVT_Perspective, an editor type
		if (Data->Bounds.IsValid && World->EditorViews.IsValidIndex(PerspectiveView))
		{
			const FVector Centre = Data->Bounds.GetCenter();
			const double Span = FMath::Max(Data->Bounds.GetSize().X, Data->Bounds.GetSize().Y);
			const FVector Eye = Centre + FVector(-0.55, -0.55, 0.45) * Span;
			World->EditorViews[PerspectiveView] = FLevelViewportInfo(Eye, (Centre - Eye).Rotation(), World->EditorViews[PerspectiveView].CamOrthoZoom);
		}
#endif

		const bool bSaved = Save(Package, World, FPackageName::GetMapPackageExtension());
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

	// Compile: the city, its grammars, their kits.
	const FEngineMeshes Meshes;
	FDreamCityProjectSources Sources;
	Sources.Meshes = &Meshes;
	const FString File = ResolveCity(CityArgument, Sources.Packages);
	UE_LOG(LogDreamCity, Display, TEXT("Compiling %s"), *File);
	const FDreamCityCompiledCity City = DreamCity::Project::CompileCity(File, Sources);
	if (City.HasErrors())
	{
		for (const FDreamCityDiagnostic& Diagnostic : City.Diagnostics)
		{
			UE_LOG(LogDreamCity, Error, TEXT("%s"), *Diagnostic.ToString());
		}
		return 1;
	}

	// Build: the layout, then every lot.
	const double Started = FPlatformTime::Seconds();
	const FDreamCityBuiltCity Built = DreamCity::Project::BuildCity(City);
	UE_LOG(LogDreamCity, Display, TEXT("Built %d blocks and %d lots in %.1f s"), Built.Layout.Blocks.Num(), Built.Layout.Lots.Num(), FPlatformTime::Seconds() - Started);
	int32 Warnings = 0;
	for (const TArray<FDreamCityDiagnostic>* Diagnostics : { &City.Diagnostics, &Built.Diagnostics })
	{
		for (const FDreamCityDiagnostic& Diagnostic : *Diagnostics)
		{
			if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
			{
				UE_LOG(LogDreamCity, Warning, TEXT("%s"), *Diagnostic.ToString());
			}
			else if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning && Warnings++ < WarningsShown)
			{
				UE_LOG(LogDreamCity, Display, TEXT("%s"), *Diagnostic.ToString());
			}
		}
	}
	if (Warnings > WarningsShown)
	{
		UE_LOG(LogDreamCity, Display, TEXT("... and %d more warnings"), Warnings - WarningsShown);
	}

	// Bake into the asset, and give it a map.
	const FString Name = City.Definition.City.IsEmpty() ? FPaths::GetBaseFilename(File) : City.Definition.City;
	FString AssetPath = FString::Printf(TEXT("/Game/DreamCity/%s"), *Name);
	FParse::Value(*Params, TEXT("Asset="), AssetPath);
	FString MapPath = AssetPath + TEXT("_Map");
	FParse::Value(*Params, TEXT("Map="), MapPath);
	FText Reason;
	if (!FPackageName::IsValidLongPackageName(AssetPath, false, &Reason) || !FPackageName::IsValidLongPackageName(MapPath, false, &Reason))
	{
		UE_LOG(LogDreamCity, Error, TEXT("%s"), *Reason.ToString());
		return 1;
	}

	UDreamCityData* Data = LoadOrCreateData(AssetPath);
	DreamCity::Project::Bake(City, Built, *Data, [](const FString& Mesh) { return LoadMesh(Mesh) != nullptr; });
	int32 Triangles = 0;
	for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
	{
		Triangles += Surface.Indices.Num() / 3;
	}
	UE_LOG(LogDreamCity, Display, TEXT("Baked %d triangles in %d surfaces, %d pieces of %d meshes; %d errors, %d warnings"),
		Triangles, Data->Surfaces.Num(), Data->InstanceCount(), Data->Instances.Num(), Data->Errors, Data->Warnings);
	Data->MarkPackageDirty();
	if (!Save(Data->GetOutermost(), Data, FPackageName::GetAssetPackageExtension()))
	{
		return 1;
	}

	if (!FParse::Param(*Params, TEXT("NoMap")))
	{
		if (FPackageName::DoesPackageExist(MapPath))
		{
			UE_LOG(LogDreamCity, Display, TEXT("%s is already there; left as it is"), *MapPath);
		}
		else if (!CreateMap(MapPath, Data))
		{
			return 1;
		}
	}
	return 0;
}
