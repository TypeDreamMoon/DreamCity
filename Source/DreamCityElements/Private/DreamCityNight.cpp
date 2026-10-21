// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNight.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Materials/MaterialParameterCollectionInstance.h"

namespace DreamCity::Night
{
	double FromSunElevation(const double Elevation)
	{
		const double T = FMath::Clamp((SunsetBegins - Elevation) / (SunsetBegins - NightFalls), 0.0, 1.0);
		return T * T * (3.0 - 2.0 * T);
	}

	TArray<int32> Nearest(const TConstArrayView<FVector> Points, const FVector& From, const int32 Count, const double Reach)
	{
		TArray<TPair<double, int32>> Near;
		const double ReachSquared = Reach * Reach;
		for (int32 Index = 0; Index < Points.Num(); ++Index)
		{
			const double Distance = FVector::DistSquared(Points[Index], From);
			if (Distance <= ReachSquared)
			{
				Near.Emplace(Distance, Index);
			}
		}
		Near.Sort([](const TPair<double, int32>& A, const TPair<double, int32>& B) { return A.Key < B.Key || (A.Key == B.Key && A.Value < B.Value); });
		TArray<int32> Out;
		for (int32 Index = 0; Index < Near.Num() && Index < Count; ++Index)
		{
			Out.Add(Near[Index].Value);
		}
		return Out;
	}
}

UDreamCityNightComponent::UDreamCityNightComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
	bTickInEditor = true;
}

void UDreamCityNightComponent::ReadLights()
{
	// Read again when the city is another, or baked again.
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	const UDreamCityData* Data = Owner ? Owner->City.Get() : nullptr;
	const int32 Points = Data ? Data->Points.Num() : 0;
	if (Data == LightsOf.Get() && Points == PointsRead)
	{
		return;
	}
	LightsOf = Data;
	PointsRead = Points;
	Lights.Reset();
	for (const FDreamCityPoint& Point : Data ? Data->Points : TArray<FDreamCityPoint>())
	{
		if (Point.HasTag(DreamCity::PointTags::Light))
		{
			Lights.Add(Point.Location);
		}
	}
}

void UDreamCityNightComponent::FollowSun()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const UDirectionalLightComponent* Sun = nullptr;
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		const UDirectionalLightComponent* Light = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (Light && Light->IsVisible() && (!Sun || (Light->IsUsedAsAtmosphereSunLight() && !Sun->IsUsedAsAtmosphereSunLight())))
		{
			Sun = Light;
		}
	}
	if (Sun)
	{
		// The light shines along its forward; the sun stands the other way, as high as that points up.
		const FVector ToSun = -Sun->GetComponentTransform().GetUnitAxis(EAxis::X);
		Night = static_cast<float>(DreamCity::Night::FromSunElevation(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(ToSun.Z, -1.0, 1.0)))));
	}
}

void UDreamCityNightComponent::Refresh(const FVector& View)
{
	if (bFollowSun)
	{
		FollowSun();
	}
	UWorld* World = GetWorld();
	if (bSetMaterials && World && !FMath::IsNearlyEqual(Night, NightSet))
	{
		if (!Collection)
		{
			Collection = LoadObject<UMaterialParameterCollection>(nullptr, DreamCity::Night::CollectionPath);
		}
		if (Collection)
		{
			UKismetMaterialLibrary::SetScalarParameterValue(World, Collection, DreamCity::Night::Parameter, Night);
			NightSet = Night;
		}
	}

	// The street lights nearest the view, each a light of its own while it is dark.
	ReadLights();
	const FTransform& CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	TArray<int32> Near;
	if (Night > 0.01f && MaxLights > 0 && !Lights.IsEmpty())
	{
		Near = DreamCity::Night::Nearest(Lights, CitySpace.InverseTransformPosition(View), MaxLights, Reach);
	}
	while (Pool.Num() < Near.Num())
	{
		UPointLightComponent* Light = NewObject<UPointLightComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetCastShadows(false);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetupAttachment(this);
		Light->RegisterComponent();
		Pool.Add(Light);
	}
	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		UPointLightComponent* Light = Pool[Index];
		const bool bOn = Near.IsValidIndex(Index);
		if (bOn)
		{
			Light->SetWorldLocation(CitySpace.TransformPosition(Lights[Near[Index]]));
			Light->SetLightColor(LightColour);
			Light->SetIntensity(Intensity * Night);
			Light->SetAttenuationRadius(Radius);
			// The nearest cast shadows, as many as asked: Nearest gives them nearest first.
			const bool bShadow = Index < ShadowedLights;
			if (Light->CastShadows != bShadow)
			{
				Light->SetCastShadows(bShadow);
			}
		}
		Light->SetVisibility(bOn);
	}
	Shown = Near.Num();
}

void UDreamCityNightComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SinceRefresh += DeltaTime;
	if (SinceRefresh < Interval && NightSet >= 0.0f)
	{
		return;
	}
	SinceRefresh = 0.0f;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	// The view: the first player's camera, or in the editor the location the last view was drawn from.
	FVector View = GetComponentLocation();
	if (const APlayerController* Player = World->GetFirstPlayerController())
	{
		FRotator Ignored;
		Player->GetPlayerViewPoint(View, Ignored);
	}
	else if (!World->ViewLocationsRenderedLastFrame.IsEmpty())
	{
		View = World->ViewLocationsRenderedLastFrame[0];
	}
	Refresh(View);
}

void UDreamCityNightComponent::OnUnregister()
{
	for (UPointLightComponent* Light : Pool)
	{
		if (Light)
		{
			Light->DestroyComponent();
		}
	}
	Pool.Reset();
	Shown = 0;
	Super::OnUnregister();
}
