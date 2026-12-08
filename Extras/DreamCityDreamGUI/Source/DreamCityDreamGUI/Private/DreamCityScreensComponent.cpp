// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityScreensComponent.h"

#include "Core/DreamUserWidget.h"
#include "Core/DreamWorldWidgetComponent.h"
#include "DreamCityActor.h"
#include "DreamCityBoards.h"
#include "DreamCityData.h"
#include "DreamCityScreens.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

namespace DreamCityScreensPrivate
{
	TAutoConsoleVariable<int32> CVarMax(TEXT("DreamCity.Screens.Max"), -1,
		TEXT("How many of each city's screens show a page at once; below 0, as its screens component says."));
	TAutoConsoleVariable<float> CVarReach(TEXT("DreamCity.Screens.Reach"), -1.0f,
		TEXT("How far off, cm, a city's screen shows a page, fading out as far into it as its component's does; below 0, as the component says."));
}

UDreamCityScreensComponent::UDreamCityScreensComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = true;
}

void UDreamCityScreensComponent::Refresh(const FVector& View, const FVector& Facing)
{
	// The screens that have a page to show, and the page each shows, in the city's space.
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	const UDreamCityData* Data = Owner ? Owner->City.Get() : nullptr;
	TArray<int32> Screens;
	TArray<TSubclassOf<UDreamUserWidget>> Pages;
	TArray<FVector> Faces;
	TArray<FVector> Outs;
	if (Data && (!Widgets.IsEmpty() || !BrandWidgets.IsEmpty() || !BoardWidgets.IsEmpty()))
	{
		// The boards' screens, each its board's page; a screen that could carry a board but carries none is an ad screen.
		TMap<int32, TSubclassOf<UDreamUserWidget>> BoardPages;
		for (const TPair<FName, TSubclassOf<UDreamUserWidget>>& Board : BoardWidgets)
		{
			const int32 Index = Board.Value ? DreamCity::Boards::FindScreen(*Data, Board.Key) : INDEX_NONE;
			if (Index != INDEX_NONE)
			{
				BoardPages.Add(Index, Board.Value);
			}
		}
		for (int32 Index = 0; Index < Data->Points.Num(); ++Index)
		{
			const FDreamCityPoint& Point = Data->Points[Index];
			if (!Point.HasTag(DreamCity::PointTags::Screen) || Point.Size.X <= 0.0 || Point.Size.Y <= 0.0)
			{
				continue;
			}
			const TSubclassOf<UDreamUserWidget>* BoardPage = BoardPages.Find(Index);
			if (const TSubclassOf<UDreamUserWidget> Page = BoardPage ? *BoardPage
				: DreamCity::Screens::PageFor(Point, Data->Expansion, Widgets, BrandWidgets))
			{
				Screens.Add(Index);
				Pages.Add(Page);
				Faces.Add(Point.Location);
				Outs.Add(Point.Forward);
			}
		}
	}
	const FTransform CitySpace = GetOwner() ? GetOwner()->GetActorTransform() : FTransform::Identity;
	const int32 Count = DreamCityScreensPrivate::CVarMax.GetValueOnGameThread() >= 0 ? DreamCityScreensPrivate::CVarMax.GetValueOnGameThread() : MaxScreens;
	const float HeldReach = DreamCityScreensPrivate::CVarReach.GetValueOnGameThread();
	const double ReachNow = HeldReach >= 0.0f ? HeldReach : Reach;
	const double FadeNow = Reach > 0.0f ? FadeFrom / Reach * ReachNow : 0.0;
	const TArray<DreamCity::Screens::FShown> Chosen = Screens.IsEmpty() ? TArray<DreamCity::Screens::FShown>()
		: DreamCity::Screens::Choose(Faces, Outs, CitySpace.InverseTransformPosition(View), CitySpace.InverseTransformVectorNoScale(Facing), Count, ReachNow, FadeNow);

	// A screen still shown keeps its widget; the others take the widgets left, one already of the page they show where there
	// is one, so a widget's tree is built again only when it must be.
	Showing.SetNum(Pool.Num());
	TArray<int32> SlotOf;
	SlotOf.Init(INDEX_NONE, Chosen.Num());
	TArray<bool> Taken;
	Taken.Init(false, Pool.Num());
	for (int32 Each = 0; Each < Chosen.Num(); ++Each)
	{
		const int32 Slot = Showing.Find(Screens[Chosen[Each].Screen]);
		if (Slot != INDEX_NONE)
		{
			SlotOf[Each] = Slot;
			Taken[Slot] = true;
		}
	}
	for (int32 Each = 0; Each < Chosen.Num(); ++Each)
	{
		if (SlotOf[Each] != INDEX_NONE)
		{
			continue;
		}
		const TSubclassOf<UDreamUserWidget> Page = Pages[Chosen[Each].Screen];
		int32 Free = INDEX_NONE;
		for (int32 Slot = 0; Slot < Pool.Num(); ++Slot)
		{
			if (!Taken[Slot] && (Free == INDEX_NONE || Pool[Slot]->GetWidgetClass() == Page))
			{
				Free = Slot;
			}
		}
		if (Free == INDEX_NONE)
		{
			UDreamWorldWidgetComponent* Widget = NewObject<UDreamWorldWidgetComponent>(GetOwner() ? static_cast<UObject*>(GetOwner()) : this, NAME_None, RF_Transient);
			Widget->SetupAttachment(this);
			Widget->SetBackend(EDreamWorldWidgetBackend::DreamUIRenderer);
			Widget->SetUseDesignSize(false);
			Widget->RegisterComponent();
			Free = Pool.Add(Widget);
			Showing.Add(INDEX_NONE);
			Taken.Add(false);
		}
		SlotOf[Each] = Free;
		Taken[Free] = true;
	}
	for (int32 Slot = 0; Slot < Pool.Num(); ++Slot)
	{
		if (!Taken[Slot])
		{
			Showing[Slot] = INDEX_NONE;
			Pool[Slot]->SetWidgetVisible(false);
		}
	}
	for (int32 Each = 0; Each < Chosen.Num(); ++Each)
	{
		UDreamWorldWidgetComponent* Widget = Pool[SlotOf[Each]];
		const int32 Point = Screens[Chosen[Each].Screen];
		const FDreamCityPoint& Screen = Data->Points[Point];
		Showing[SlotOf[Each]] = Point;
		Widget->SetWorldTransform(DreamCity::Screens::Placement(Screen.Location, Screen.Forward, 1.0 / Density) * CitySpace);
		const TSubclassOf<UDreamUserWidget> Page = Pages[Chosen[Each].Screen];
		if (Widget->GetWidgetClass() != Page)
		{
			Widget->SetWidgetClass(Page);
		}
		const FVector2D Size = Screen.Size * Density;
		if (!Widget->GetDrawSize().Equals(Size, 0.01))
		{
			Widget->SetDrawSize(Size);
		}
		Widget->SetWidgetOpacity(Chosen[Each].Opacity);
		Widget->SetWidgetVisible(true);
	}
	Shown = Chosen.Num();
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
	FRotator Looking;
	Player->GetPlayerViewPoint(View, Looking);
	Refresh(View, Looking.Vector());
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
	Showing.Reset();
	Shown = 0;
	Super::OnUnregister();
}
