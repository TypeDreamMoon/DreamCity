// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityIdentityTools.h"

#include "Containers/Ticker.h"
#include "DreamCitySplineActor.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/World.h"
#include "Framework/Notifications/NotificationManager.h"
#include "ToolMenus.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "DreamCityIdentityTools"

namespace DreamCityIdentityToolsPrivate
{
	const FName OwnerName(TEXT("DreamCityIdentityTools"));
	FDelegateHandle Issued;
	FDelegateHandle MenusStarted;

	/** The copies given an identity of their own since the last frame, and the tick that tells of them. */
	TArray<TWeakObjectPtr<ADreamCitySplineActor>> Copies;
	FTSTicker::FDelegateHandle Telling;

	FText LabelOf(const AActor& Actor)
	{
		return FText::FromString(Actor.GetActorLabel().IsEmpty() ? Actor.GetName() : Actor.GetActorLabel());
	}

	TArray<ADreamCitySplineActor*> SelectedSplines()
	{
		TArray<ADreamCitySplineActor*> Splines;
		if (GEditor)
		{
			for (FSelectionIterator It(*GEditor->GetSelectedActors()); It; ++It)
			{
				if (ADreamCitySplineActor* Spline = Cast<ADreamCitySplineActor>(*It))
				{
					Splines.Add(Spline);
				}
			}
		}
		return Splines;
	}

	/** The copies of the last frame told of, once each, by the names the editor gave them once they were pasted. */
	bool Tell(float)
	{
		Telling.Reset();
		TArray<FString> Labels;
		for (const TWeakObjectPtr<ADreamCitySplineActor>& Copy : Copies)
		{
			if (Copy.IsValid())
			{
				Labels.Add(LabelOf(*Copy).ToString());
			}
		}
		Copies.Reset();
		if (Labels.IsEmpty())
		{
			return false;
		}
		const FText Names = FText::FromString(FString::Join(Labels, TEXT(", ")));
		FNotificationInfo Info(Labels.Num() == 1
			? FText::Format(LOCTEXT("IssuedOne", "{0} is a new road with an identity of its own: what a city hangs off it is new. To have it stand for the road it was copied from, select both and choose Dream City in their context menu."), Names)
			: FText::Format(LOCTEXT("IssuedMany", "{0} are new roads, each with an identity of its own: what a city hangs off them is new. To have one stand for the road it was copied from, select both and choose Dream City in their context menu."), Names));
		Info.ExpireDuration = 8.0f;
		Info.bUseSuccessFailIcons = false;
		FSlateNotificationManager::Get().AddNotification(Info);
		return false;
	}

	/** A copy has been given an identity of its own: told of on the next tick, however often a paste says so. */
	void OnIssued(ADreamCitySplineActor& Actor, const FGuid&)
	{
		const UWorld* World = Actor.GetWorld();
		if (!World || World->WorldType != EWorldType::Editor || IsRunningCommandlet())
		{
			return;
		}
		Copies.AddUnique(&Actor);
		if (!Telling.IsValid())
		{
			Telling = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&Tell));
		}
	}

	void ExtendContextMenu()
	{
		const FToolMenuOwnerScoped Owner(OwnerName);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.ActorContextMenu"));
		FToolMenuSection& Section = Menu->AddSection(TEXT("DreamCityIdentity"), LOCTEXT("Section", "Dream City"));
		Section.AddDynamicEntry(TEXT("DreamCityIdentityEntries"), FNewToolMenuSectionDelegate::CreateLambda([](FToolMenuSection& InSection)
		{
			const TArray<ADreamCitySplineActor*> Splines = SelectedSplines();
			if (Splines.IsEmpty())
			{
				return;
			}
			TArray<TWeakObjectPtr<ADreamCitySplineActor>> Weak(Splines);
			InSection.AddMenuEntry(TEXT("DreamCityIssueNewIdentity"),
				Splines.Num() == 1 ? LOCTEXT("IssueOne", "Give It a New Identity") : LOCTEXT("IssueMany", "Give Each a New Identity"),
				LOCTEXT("IssueTip", "Make the road a new one: what a city hangs off it -- its blocks, lots and buildings -- is new. For two roads that share one identity (DCT8004)."),
				FSlateIcon(),
				FUIAction(FExecuteAction::CreateLambda([Weak]()
				{
					for (const TWeakObjectPtr<ADreamCitySplineActor>& Spline : Weak)
					{
						if (Spline.IsValid())
						{
							Spline->IssueNewIdentity();
						}
					}
				})));
			if (Splines.Num() != 2)
			{
				return;
			}
			for (int32 Index = 0; Index < 2; ++Index)
			{
				const TWeakObjectPtr<ADreamCitySplineActor> From = Splines[Index];
				const TWeakObjectPtr<ADreamCitySplineActor> To = Splines[1 - Index];
				InSection.AddMenuEntry(*FString::Printf(TEXT("DreamCityTakeIdentity%d"), Index),
					FText::Format(LOCTEXT("Give", "Give {0}'s Identity to {1}"), LabelOf(*Splines[Index]), LabelOf(*Splines[1 - Index])),
					FText::Format(LOCTEXT("GiveTip", "{1} stands for {0} from now on: what a city hung off {0} hangs off {1}, and {0} is a new road."),
						LabelOf(*Splines[Index]), LabelOf(*Splines[1 - Index])),
					FSlateIcon(),
					FUIAction(FExecuteAction::CreateLambda([From, To]()
					{
						if (From.IsValid() && To.IsValid())
						{
							To->TakeIdentityFrom(*From);
						}
					})));
			}
		}));
	}
}

namespace DreamCityEditor
{
	void RegisterIdentityTools()
	{
		using namespace DreamCityIdentityToolsPrivate;
		Issued = UDreamCitySourceRegistry::OnIssued.AddStatic(&OnIssued);
		MenusStarted = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&ExtendContextMenu));
	}

	void UnregisterIdentityTools()
	{
		using namespace DreamCityIdentityToolsPrivate;
		UDreamCitySourceRegistry::OnIssued.Remove(Issued);
		FTSTicker::GetCoreTicker().RemoveTicker(Telling);
		Copies.Reset();
		if (UToolMenus::TryGet())
		{
			UToolMenus::UnRegisterStartupCallback(MenusStarted);
			UToolMenus::UnregisterOwner(OwnerName);
		}
	}
}

#undef LOCTEXT_NAMESPACE
