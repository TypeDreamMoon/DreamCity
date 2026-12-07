// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityScreens.h"

#include "Core/DreamUserWidget.h"
#include "DreamCityActor.h"
#include "DreamCityAdverts.h"
#include "DreamCityData.h"
#include "DreamCityScreensComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Modules/ModuleManager.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, DreamCityDreamGUI)

namespace DreamCity::Screens
{
	TArray<FShown> Choose(const TConstArrayView<FVector> Faces, const TConstArrayView<FVector> Outs, const FVector& View, const FVector& Facing,
		const int32 Count, const double Reach, const double FadeFrom)
	{
		struct FCandidate
		{
			bool bAside = false;
			double Distance = 0.0;
			int32 Index = INDEX_NONE;
		};
		TArray<FCandidate> Candidates;
		const FVector Along = Facing.GetSafeNormal();
		for (int32 Index = 0; Index < Faces.Num() && Index < Outs.Num(); ++Index)
		{
			const FVector ToView = View - Faces[Index];
			const double Distance = ToView.Size();
			if (Distance <= Reach)
			{
				// Turned away from the view, or behind it: shown only while there are pictures to spare, unseen.
				const bool bTurnedAway = FVector::DotProduct(Outs[Index], ToView) <= 0.0;
				const bool bBehind = !Along.IsZero() && FVector::DotProduct(Along, -ToView) < 0.0;
				Candidates.Add({ bTurnedAway || bBehind, Distance, Index });
			}
		}
		Candidates.Sort([](const FCandidate& A, const FCandidate& B)
		{
			return A.bAside != B.bAside ? B.bAside : A.Distance != B.Distance ? A.Distance < B.Distance : A.Index < B.Index;
		});
		// Where the pictures are gone by: the nearest screen turned to the view and left out, else the reach; faded over as
		// much of that as the reach is past FadeFrom.
		double Edge = Reach;
		for (int32 Index = FMath::Max(Count, 0); Index < Candidates.Num(); ++Index)
		{
			if (!Candidates[Index].bAside)
			{
				Edge = Candidates[Index].Distance;
				break;
			}
		}
		const double Share = Reach > 0.0 ? 1.0 - FMath::Clamp(FadeFrom / Reach, 0.0, 1.0) : 1.0;
		const double Fade = FMath::Max(Edge * Share, 1.0);
		TArray<FShown> Out;
		for (int32 Index = 0; Index < Candidates.Num() && Index < Count; ++Index)
		{
			Out.Add({ Candidates[Index].Index, static_cast<float>(FMath::Clamp((Edge - Candidates[Index].Distance) / Fade, 0.0, 1.0)) });
		}
		return Out;
	}

	FTransform Placement(const FVector& Face, const FVector& Out, const double Scale)
	{
		const FVector Outward = Out.GetSafeNormal();
		return FTransform((-Outward).ToOrientationQuat(), Face + Outward, FVector(Scale));
	}

	TSubclassOf<UDreamUserWidget> PageFor(const FDreamCityPoint& Point, const FDreamCityExpansion& Expansion, const TConstArrayView<TSubclassOf<UDreamUserWidget>> Widgets,
		const TMap<FName, TSubclassOf<UDreamUserWidget>>& BrandWidgets)
	{
		// An ad's face showing its picture: its brand's page, or none, so no other brand's page stands over the picture.
		if (Point.AdTable != INDEX_NONE && Point.Ad != INDEX_NONE)
		{
			const FDreamCityBrand* Brand = DreamCity::Adverts::BrandOf(Expansion.Adverts, Expansion.Brands, Point.AdTable, Point.Ad);
			const TSubclassOf<UDreamUserWidget>* Page = Brand ? BrandWidgets.Find(Brand->Name) : nullptr;
			return Page ? *Page : TSubclassOf<UDreamUserWidget>();
		}
		return Widgets.IsEmpty() ? TSubclassOf<UDreamUserWidget>() : Widgets[static_cast<int32>(GetTypeHash(Point.Id.Value) % static_cast<uint32>(Widgets.Num()))];
	}
}

bool UDreamCityScreensSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return Super::ShouldCreateSubsystem(Outer) && World && World->IsGameWorld();
}

void UDreamCityScreensSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Widgets.Reset();
	BrandWidgets.Reset();
	for (const TSoftClassPtr<UDreamUserWidget>& Each : GetDefault<UDreamCityScreensSettings>()->Widgets)
	{
		if (UClass* Class = Each.LoadSynchronous())
		{
			Widgets.Add(Class);
		}
	}
	for (const TPair<FName, TSoftClassPtr<UDreamUserWidget>>& Each : GetDefault<UDreamCityScreensSettings>()->BrandWidgets)
	{
		if (UClass* Class = Each.Value.LoadSynchronous())
		{
			BrandWidgets.Add(Each.Key, Class);
		}
	}
	BoardWidgets.Reset();
	for (const TPair<FName, TSoftClassPtr<UDreamUserWidget>>& Each : GetDefault<UDreamCityScreensSettings>()->BoardWidgets)
	{
		if (UClass* Class = Each.Value.LoadSynchronous())
		{
			BoardWidgets.Add(Each.Key, Class);
		}
	}
	if (Widgets.IsEmpty() && BrandWidgets.IsEmpty() && BoardWidgets.IsEmpty())
	{
		return;
	}
	for (TActorIterator<ADreamCityActor> It(&InWorld); It; ++It)
	{
		Dress(*It);
	}
	Spawned = InWorld.AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &UDreamCityScreensSubsystem::Dress));
}

void UDreamCityScreensSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld(); World && Spawned.IsValid())
	{
		World->RemoveOnActorSpawnedHandler(Spawned);
	}
	Spawned.Reset();
	Super::Deinitialize();
}

void UDreamCityScreensSubsystem::Dress(AActor* Actor)
{
	ADreamCityActor* City = Cast<ADreamCityActor>(Actor);
	if (!City || !City->GetRootComponent() || City->FindComponentByClass<UDreamCityScreensComponent>())
	{
		return;
	}
	const UDreamCityScreensSettings* Settings = GetDefault<UDreamCityScreensSettings>();
	UDreamCityScreensComponent* Screens = NewObject<UDreamCityScreensComponent>(City, TEXT("DreamCityScreens"), RF_Transient);
	Screens->Widgets = Widgets;
	Screens->BrandWidgets = BrandWidgets;
	Screens->BoardWidgets = BoardWidgets;
	Screens->MaxScreens = Settings->MaxScreens;
	Screens->Reach = Settings->Reach;
	Screens->FadeFrom = Settings->FadeFrom;
	Screens->Density = Settings->Density;
	Screens->SetupAttachment(City->GetRootComponent());
	Screens->RegisterComponent();
}
