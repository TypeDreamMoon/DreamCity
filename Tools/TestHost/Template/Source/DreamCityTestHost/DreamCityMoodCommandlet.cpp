// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityMoodCommandlet.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/VolumetricCloudComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"

#if WITH_EDITOR
#include "EditorWorldUtils.h"
#include "FileHelpers.h"
#endif

DEFINE_LOG_CATEGORY_STATIC(LogDreamCityMood, Log, All);

namespace DreamCityMoodPrivate
{
#if WITH_EDITOR
	template <typename T>
	T* FindOrSpawn(UWorld& World, const TCHAR* Label, bool& bSpawned)
	{
		for (TActorIterator<T> It(&World); It; ++It)
		{
			if (It->GetActorLabel() == Label || Label[0] == 0)
			{
				return *It;
			}
		}
		T* Actor = World.SpawnActor<T>(FVector::ZeroVector, FRotator::ZeroRotator);
		if (Actor && Label[0] != 0)
		{
			Actor->SetActorLabel(Label);
		}
		if (Actor)
		{
			Actor->SetIsSpatiallyLoaded(false);
		}
		bSpawned = true;
		return Actor;
	}

	void Touch(AActor& Actor, TArray<UPackage*>& Packages)
	{
		Actor.Modify();
		Actor.MarkPackageDirty();
		Packages.AddUnique(Actor.GetPackage());
	}
#endif
}

UDreamCityMoodCommandlet::UDreamCityMoodCommandlet()
{
	IsClient = false;
	IsEditor = true;
	IsServer = false;
	LogToConsole = true;
}

int32 UDreamCityMoodCommandlet::Main(const FString& Params)
{
#if WITH_EDITOR
	using namespace DreamCityMoodPrivate;

	FString MapPath;
	FParse::Value(*Params, TEXT("Map="), MapPath);
	FString Mood = TEXT("Morning");
	FParse::Value(*Params, TEXT("Mood="), Mood);
	if (!MapPath.StartsWith(TEXT("/")) || Mood != TEXT("Morning"))
	{
		UE_LOG(LogDreamCityMood, Error, TEXT("Usage: -run=DreamCityMood -Map=/Game/<map> [-Mood=Morning]"));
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
		UE_LOG(LogDreamCityMood, Error, TEXT("%s did not load"), *MapPath);
		return 1;
	}

	TArray<UPackage*> Packages;
	bool bSpawned = false;

	// A low morning sun, a little warm against the cool sky, with wide soft shadows.
	if (ADirectionalLight* Sun = FindOrSpawn<ADirectionalLight>(*World, TEXT(""), bSpawned))
	{
		Touch(*Sun, Packages);
		Sun->SetActorRotation(FRotator(-28.0, -62.0, 0.0));
		UDirectionalLightComponent* Light = CastChecked<UDirectionalLightComponent>(Sun->GetLightComponent());
		Light->SetIntensity(6.5f);
		Light->SetUseTemperature(true);
		Light->SetTemperature(5900.0f);
		Light->LightSourceAngle = 2.2f;
		Light->SetAtmosphereSunLight(true);
		Light->MarkRenderStateDirty();
	}

	// More of the light from the sky, so shade is soft rather than dark.
	if (ASkyLight* Sky = FindOrSpawn<ASkyLight>(*World, TEXT(""), bSpawned))
	{
		Touch(*Sky, Packages);
		Sky->GetLightComponent()->SetIntensity(1.35f);
		Sky->GetLightComponent()->bRealTimeCapture = true;
		Sky->GetLightComponent()->MarkRenderStateDirty();
	}

	// A paler, hazier sky: more Mie scattering, a little less Rayleigh.
	for (TActorIterator<ASkyAtmosphere> It(World); It; ++It)
	{
		Touch(**It, Packages);
		USkyAtmosphereComponent* Atmosphere = It->GetComponent();
		Atmosphere->SetMieScatteringScale(0.012f);
		Atmosphere->SetRayleighScatteringScale(0.027f);
	}

	// A little height fog: the far blocks fade, the near ones do not.
	if (AExponentialHeightFog* Fog = FindOrSpawn<AExponentialHeightFog>(*World, TEXT(""), bSpawned))
	{
		Touch(*Fog, Packages);
		UExponentialHeightFogComponent* Component = Fog->GetComponent();
		Component->SetFogDensity(0.035f);
		Component->SetFogHeightFalloff(0.18f);
		Component->SetStartDistance(2500.0f);
	}

	// A thin layer of cloud, the engine's own.
	if (AVolumetricCloud* Cloud = FindOrSpawn<AVolumetricCloud>(*World, TEXT("DreamCity Mood Clouds"), bSpawned))
	{
		Touch(*Cloud, Packages);
	}

	// Over the whole map: softer contrast, a little less saturation, a cooler white, deeper ambient occlusion, less bloom.
	if (APostProcessVolume* Volume = FindOrSpawn<APostProcessVolume>(*World, TEXT("DreamCity Mood"), bSpawned))
	{
		Touch(*Volume, Packages);
		Volume->bUnbound = true;
		FPostProcessSettings& Post = Volume->Settings;
		Post.bOverride_ColorSaturation = true;
		Post.ColorSaturation = FVector4(0.88, 0.88, 0.88, 1.0);
		Post.bOverride_ColorContrast = true;
		Post.ColorContrast = FVector4(0.94, 0.94, 0.94, 1.0);
		Post.bOverride_WhiteTemp = true;
		Post.WhiteTemp = 7000.0f;
		Post.bOverride_AmbientOcclusionIntensity = true;
		Post.AmbientOcclusionIntensity = 0.8f;
		Post.bOverride_AmbientOcclusionRadius = true;
		Post.AmbientOcclusionRadius = 220.0f;
		Post.bOverride_BloomIntensity = true;
		Post.BloomIntensity = 0.25f;
		Post.bOverride_AutoExposureBias = true;
		Post.AutoExposureBias = 0.3f;
	}

	Packages.AddUnique(World->GetPackage());
	const bool bSaved = UEditorLoadingAndSavingUtils::SavePackages(Packages, false);
	UE_LOG(LogDreamCityMood, Display, TEXT("%s %s in the %s mood (%d packages)"), bSaved ? TEXT("Lit") : TEXT("Could not save"), *MapPath, *Mood, Packages.Num());
	return bSaved ? 0 : 1;
#else
	return 1;
#endif
}
