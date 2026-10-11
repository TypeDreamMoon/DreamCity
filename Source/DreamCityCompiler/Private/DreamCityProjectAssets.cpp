// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityData.h"
#include "DreamCityLevelSplines.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"

namespace DreamCityProjectAssetsPrivate
{
	UStaticMesh* LoadMesh(const FString& Path)
	{
		return LoadObject<UStaticMesh>(nullptr, *DreamCity::ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet);
	}

	class FAssetMeshes final : public IDreamCityDckMeshes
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

		virtual bool MaterialExists(const FString& Path) const override
		{
			return LoadObject<UMaterialInterface>(nullptr, *DreamCity::ObjectPathOf(Path), nullptr, LOAD_NoWarn | LOAD_Quiet) != nullptr;
		}
	};
}

namespace DreamCity::Project
{
	using namespace DreamCityProjectAssetsPrivate;

	FString ResolveCity(const FString& City, const FDreamCityPackages& Packages)
	{
		FString File;
		if ((City.StartsWith(TEXT("@")) || City.StartsWith(TEXT("/Game/"))) && Packages.Resolve(City, TEXT(".dct"), File))
		{
			return File;
		}
		return FPaths::IsRelative(City) ? FPaths::ConvertRelativePathToFull(FPaths::ProjectDir(), City) : City;
	}

	const IDreamCityDckMeshes& AssetMeshes()
	{
		static const FAssetMeshes Meshes;
		return Meshes;
	}

	bool MeshExists(const FString& Path)
	{
		return LoadMesh(Path) != nullptr;
	}

	bool CompileAndBuild(const FString& File, const UWorld* World, const UDreamCityOverrides* Overrides, FDreamCityCompiledCity& OutCity, FDreamCityBuiltCity& OutBuilt,
		const bool bOffline)
	{
		TUniquePtr<FDreamCityLevelSplines> Splines;
		FDreamCityProjectSources Sources;
		Sources.Meshes = &AssetMeshes();
		if (World)
		{
			Splines = MakeUnique<FDreamCityLevelSplines>(*World);
			Sources.Splines = Splines.Get();
		}
		OutCity = CompileCity(File, Sources);
		if (Splines)
		{
			OutCity.LevelPaths = Splines->PathsRead().Array();
		}
		if (!OutCity.Definition.Ground.IsEmpty())
		{
			OutCity.LevelPaths.AddUnique(FDreamCityLevelSplines::Normalize(OutCity.Definition.Ground));
		}
		OutCity.LevelPaths.Sort();
		if (OutCity.HasErrors())
		{
			return false;
		}
		const FString& Path = OutCity.Definition.Ground;
		if (Path.IsEmpty())
		{
			OutBuilt = BuildCity(OutCity, nullptr, nullptr, Overrides, bOffline);
			return true;
		}
		const TUniquePtr<FDreamCityLevelGround> Ground = World ? MakeUnique<FDreamCityLevelGround>(*World, Path) : nullptr;
		if (!Ground || Ground->IsEmpty())
		{
			FDreamCityDiagnostic& Diagnostic = OutCity.Diagnostics.AddDefaulted_GetRef();
			Diagnostic.Code = DreamCity::DctCodes::GroundNotFound;
			Diagnostic.Severity = EDreamCityDiagnosticSeverity::Error;
			Diagnostic.File = File;
			Diagnostic.Line = OutCity.Definition.GroundPosition.Line;
			Diagnostic.Column = OutCity.Definition.GroundPosition.Column;
			Diagnostic.Message = World
				? FString::Printf(TEXT("the city stands on %s, and the level has no actor there with collision to stand on"), *Path)
				: FString::Printf(TEXT("the city stands on %s: compile it in the level that holds it"), *Path);
			return false;
		}
		OutBuilt = BuildCity(OutCity, nullptr, Ground.Get(), Overrides, bOffline);
		return true;
	}

	template <typename T>
	T* LoadOrCreate(const FString& Path)
	{
		const FString Name = FPackageName::GetShortName(Path);
		if (FPackageName::DoesPackageExist(Path))
		{
			if (UPackage* Package = LoadPackage(nullptr, *Path, LOAD_None))
			{
				if (T* Found = FindObject<T>(Package, *Name))
				{
					return Found;
				}
			}
		}
		UPackage* Package = CreatePackage(*Path);
		Package->FullyLoad();
		if (T* Found = FindObject<T>(Package, *Name))
		{
			return Found;
		}
		return NewObject<T>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
	}

	UDreamCityOverrides* LoadOrCreateOverrides(const FString& Path)
	{
		return LoadOrCreate<UDreamCityOverrides>(Path);
	}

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
		if (UDreamCityData* Found = FindObject<UDreamCityData>(Package, *Name))
		{
			return Found;
		}
		return NewObject<UDreamCityData>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
	}
}
