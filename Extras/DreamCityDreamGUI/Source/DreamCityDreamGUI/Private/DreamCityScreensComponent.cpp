// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityScreensComponent.h"

#include "Core/DreamUserWidget.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityNight.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, DreamCityDreamGUI)

UDreamCityScreensComponent::UDreamCityScreensComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UDreamCityScreensComponent::Refresh(const FVector& View)
{
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	const UDreamCityData* Data = Owner ? Owner->City.Get() : nullptr;
	TArray<FVector> Places;
	TArray<const FDreamCityPoint*> Screens;
	for (const FDreamCityPoint& Point : Data ? Data->Points : TArray<FDreamCityPoint>())
	{
		if (Point.HasTag(DreamCity::PointTags::Screen) && !Point.Size.IsZero())
		{
			Places.Add(Point.Location);
			Screens.Add(&Point);
		}
	}
	// The nearest, as the night stands its lights (DreamCity::Night::Nearest).
	const FTransform& CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	const TArray<int32> Near = Widgets.IsEmpty() ? TArray<int32>() : DreamCity::Night::Nearest(Places, CitySpace.InverseTransformPosition(View), MaxScreens, Reach);
	while (Pool.Num() < Near.Num())
	{
		UDreamWorldWidgetComponent* Widget = NewObject<UDreamWorldWidgetComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
		Widget->SetupAttachment(this);
		Widget->SetBackend(EDreamWorldWidgetBackend::DreamUIRenderer);
		Widget->SetUseDesignSize(false);
		Widget->RegisterComponent();
		Pool.Add(Widget);
	}
	for (int32 Index = 0; Index < Pool.Num(); ++Index)
	{
		UDreamWorldWidgetComponent* Widget = Pool[Index];
		const bool bOn = Near.IsValidIndex(Index);
		if (bOn)
		{
			const FDreamCityPoint& Screen = *Screens[Near[Index]];
			const FVector At = CitySpace.TransformPosition(Screen.Location + Screen.Forward * 1.0);
			Widget->SetWorldLocationAndRotation(At, CitySpace.TransformRotation(Screen.Forward.ToOrientationQuat()));
			Widget->SetWidgetClass(Widgets[static_cast<int32>(GetTypeHash(Screen.Id.Value) % static_cast<uint32>(Widgets.Num()))]);
			Widget->SetDrawSize(Screen.Size);
			const double Distance = FVector::Dist(At, View);
			Widget->SetWidgetOpacity(static_cast<float>(FMath::Clamp((Reach - Distance) / FMath::Max(Reach - FadeFrom, 1.0f), 0.0, 1.0)));
		}
		Widget->SetVisibility(bOn);
	}
}

void UDreamCityScreensComponent::TickComponent(const float DeltaTime, const ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	SinceRefresh += DeltaTime;
	if (SinceRefresh < Interval)
	{
		return;
	}
	SinceRefresh = 0.0f;
	const UWorld* World = GetWorld();
	const APlayerController* Player = World ? World->GetFirstPlayerController() : nullptr;
	if (!Player)
	{
		return;
	}
	FVector View;
	FRotator Ignored;
	Player->GetPlayerViewPoint(View, Ignored);
	Refresh(View);
}

void UDreamCityScreensComponent::OnUnregister()
{
	for (UDreamWorldWidgetComponent* Widget : Pool)
	{
		if (Widget)
		{
			Widget->DestroyComponent();
		}
	}
	Pool.Reset();
	Super::OnUnregister();
}
