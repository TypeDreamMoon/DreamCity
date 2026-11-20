// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityLookCommandlet.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "DreamCityActor.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityTrafficComponent.h"
#include "DreamCityTrainsComponent.h"
#include "Engine/DataAsset.h"
#include "Engine/StaticMesh.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#if WITH_EDITOR
#include "EditorWorldUtils.h"
#include "FileHelpers.h"
#include "Components/VolumetricCloudComponent.h"
#endif

UDreamCityLookCommandlet::UDreamCityLookCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityLookCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	FString MapPath;
	FParse::Value(*Params, TEXT("Map="), MapPath);
	if (MapPath.IsEmpty() || !FPackageName::DoesPackageExist(MapPath))
	{
		UE_LOG(LogTemp, Error, TEXT("DreamCityLook needs -Map= naming a map that is there"));
		return 1;
	}
	UWorld::InitializationValues Values;
	Values.RequiresHitProxies(false);
	Values.ShouldSimulatePhysics(false);
	Values.CreateNavigation(false);
	Values.CreateAISystem(false);
	Values.AllowAudioPlayback(false);
	FScopedEditorWorld Scoped(MapPath, Values);
	UWorld* World = Scoped.GetWorld();
	if (!World)
	{
		UE_LOG(LogTemp, Error, TEXT("Could not load %s"), *MapPath);
		return 1;
	}
	static const FName Tag(TEXT("DreamCityLook"));

	// The fog: a fifth as dense as the engine's default, and none nearer than 60 m, so the street ends stay clear.
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		UExponentialHeightFogComponent* Fog = It->GetComponent();
		Fog->Modify();
		Fog->SetFogDensity(0.004f);
		Fog->SetFogHeightFalloff(0.15f);
		Fog->SetStartDistance(6000.0f);
		It->MarkPackageDirty();
		UE_LOG(LogTemp, Display, TEXT("Fog thinned: %s"), *It->GetName());
	}

	// Clouds: the engine's own volumetric layer, once.
	bool bClouds = false;
	for (TActorIterator<AVolumetricCloud> It(World); It; ++It)
	{
		bClouds = true;
	}
	if (!bClouds)
	{
		AVolumetricCloud* Clouds = World->SpawnActor<AVolumetricCloud>(FVector::ZeroVector, FRotator::ZeroRotator);
		Clouds->Tags.Add(Tag);
		Clouds->SetIsSpatiallyLoaded(false);
		Clouds->MarkPackageDirty();
		UE_LOG(LogTemp, Display, TEXT("Clouds added"));
	}

	// The grade: one unbound volume, the one this made before if there is one.
	APostProcessVolume* Volume = nullptr;
	for (TActorIterator<APostProcessVolume> It(World); It; ++It)
	{
		if (It->Tags.Contains(Tag))
		{
			Volume = *It;
		}
	}
	if (!Volume)
	{
		Volume = World->SpawnActor<APostProcessVolume>(FVector::ZeroVector, FRotator::ZeroRotator);
		Volume->Tags.Add(Tag);
		Volume->SetIsSpatiallyLoaded(false);
		Volume->SetActorLabel(TEXT("DreamCityLook"));
	}
	Volume->Modify();
	Volume->bUnbound = true;
	FPostProcessSettings& Settings = Volume->Settings;
	Settings.bOverride_ColorSaturation = true;
	Settings.ColorSaturation = FVector4(1.15f, 1.15f, 1.15f, 1.0f);
	Settings.bOverride_ColorContrast = true;
	Settings.ColorContrast = FVector4(1.08f, 1.08f, 1.08f, 1.0f);
	Settings.bOverride_AmbientOcclusionIntensity = true;
	Settings.AmbientOcclusionIntensity = 0.65f;
	Settings.bOverride_VignetteIntensity = true;
	Settings.VignetteIntensity = 0.3f;
	Settings.bOverride_BloomIntensity = true;
	Settings.BloomIntensity = 0.5f;
	Volume->MarkPackageDirty();
	UE_LOG(LogTemp, Display, TEXT("Graded: %s"), *Volume->GetName());

	// The city's own traffic, trains and crowd, where they are left to boxes and figures: the host's cars, van and bus, the
	// Tokyo pack's maglev car for the trams and trains, and DreamVEd's town for the people.
	UStaticMesh* Maglev = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/TokyoStylizedEnvironment/Meshes/Maglev_Train/SM_Maglev_Train01.SM_Maglev_Train01"));
	if (Maglev)
	{
		const FVector Size = Maglev->GetBoundingBox().GetSize();
		UE_LOG(LogTemp, Display, TEXT("Maglev car: %s"), *Size.ToString());
		if (Size.Y > Size.X)
		{
			// Its length along Y, where a car's front is along X: no use as one.
			Maglev = nullptr;
		}
	}
	UDataAsset* Town = LoadObject<UDataAsset>(nullptr, TEXT("/Game/DreamVEdTest/Populations/town/DA_town.DA_town"));
	for (TActorIterator<ADreamCityActor> It(World); It; ++It)
	{
		if (UDreamCityTrafficComponent* Traffic = It->FindComponentByClass<UDreamCityTrafficComponent>(); Traffic && Traffic->Vehicles.IsEmpty())
		{
			Traffic->Modify();
			const TPair<const TCHAR*, EDreamCityVehicleRole> Types[] = {
				{ TEXT("/Game/Vehicle/vehCar_vehicle02/Mesh/SM_vehCar_vehicle02.SM_vehCar_vehicle02"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehCar_vehicle03/Mesh/SM_vehCar_vehicle03.SM_vehCar_vehicle03"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehCar_vehicle05/Mesh/SM_vehCar_vehicle05.SM_vehCar_vehicle05"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehCar_vehicle06/Mesh/SM_vehCar_vehicle06.SM_vehCar_vehicle06"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehVan_vehicle01/Mesh/SM_vehVan_vehicle01.SM_vehVan_vehicle01"), EDreamCityVehicleRole::Car },
				{ TEXT("/Game/Vehicle/vehBus_vehicle10/Mesh/SM_vehBus_vehicle10.SM_vehBus_vehicle10"), EDreamCityVehicleRole::Bus },
			};
			for (const TPair<const TCHAR*, EDreamCityVehicleRole>& Type : Types)
			{
				if (UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, Type.Key))
				{
					FDreamCityVehicleType& Vehicle = Traffic->Vehicles.AddDefaulted_GetRef();
					Vehicle.Mesh = Mesh;
					Vehicle.Role = Type.Value;
				}
			}
			if (Maglev)
			{
				FDreamCityVehicleType& Tram = Traffic->Vehicles.AddDefaulted_GetRef();
				Tram.Mesh = Maglev;
				Tram.Role = EDreamCityVehicleRole::Tram;
			}
			It->MarkPackageDirty();
			UE_LOG(LogTemp, Display, TEXT("Traffic of %s: %d kinds of vehicle"), *It->GetActorLabel(), Traffic->Vehicles.Num());
		}
		if (UDreamCityTrainsComponent* Trains = It->FindComponentByClass<UDreamCityTrainsComponent>(); Trains && !Trains->CarMesh && Maglev)
		{
			Trains->Modify();
			Trains->CarMesh = Maglev;
			It->MarkPackageDirty();
			UE_LOG(LogTemp, Display, TEXT("Trains of %s: the maglev car"), *It->GetActorLabel());
		}
		if (UDreamCityCrowdComponent* Crowd = It->FindComponentByClass<UDreamCityCrowdComponent>(); Crowd && Crowd->People.IsEmpty() && !Crowd->Population && Town)
		{
			Crowd->Modify();
			Crowd->Population = Town;
			It->MarkPackageDirty();
			UE_LOG(LogTemp, Display, TEXT("Crowd of %s: %s"), *It->GetActorLabel(), *Town->GetPathName());
		}
	}

	TArray<UPackage*> Dirty;
	FEditorFileUtils::GetDirtyWorldPackages(Dirty);
	const bool bSaved = UEditorLoadingAndSavingUtils::SavePackages(Dirty, true);
	UE_LOG(LogTemp, Display, TEXT("%s %d packages"), bSaved ? TEXT("Saved") : TEXT("Could not save all of"), Dirty.Num());
	return bSaved ? 0 : 1;
#else
	return 1;
#endif
}
