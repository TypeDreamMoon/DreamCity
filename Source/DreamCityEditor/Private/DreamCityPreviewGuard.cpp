// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPreviewGuard.h"

#include "DreamCityActor.h"
#include "DreamCityCellBake.h"
#include "DreamCityData.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Logging/MessageLog.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "DreamCityPreviewGuard"

namespace DreamCityPreviewGuardPrivate
{
	FDelegateHandle Changed;

	/** Runs inside the actor's own PostEditChangeProperty, whose base class sends this before the actor draws: a
	 *  preview turned off here is never drawn. */
	void OnPropertyChanged(UObject* Object, FPropertyChangedEvent& Event)
	{
		ADreamCityActor* Actor = Cast<ADreamCityActor>(Object);
		if (!Actor || !Actor->bPreview || !Actor->City || Actor->IsTemplate())
		{
			return;
		}
		const FName Member = Event.GetMemberPropertyName();
		if (Member != GET_MEMBER_NAME_CHECKED(ADreamCityActor, bPreview) && Member != GET_MEMBER_NAME_CHECKED(ADreamCityActor, City))
		{
			return;
		}
		UWorld* World = Actor->GetWorld();
		FString Why;
		if (!World || World->IsGameWorld() || DreamCityEditor::CanPreviewCity(*World, Actor->City->GetOutermost()->GetName(), Why))
		{
			return;
		}

		Actor->bPreview = false;
		const FText Message = FText::Format(LOCTEXT("NotPreviewed", "{0} is not drawn as a preview: {1}"), FText::FromString(Actor->GetActorLabel()), FText::FromString(Why));
		FMessageLog(TEXT("DreamCity")).Warning(Message);
		if (FSlateApplication::IsInitialized())
		{
			FNotificationInfo Info(Message);
			Info.ExpireDuration = 8.0f;
			Info.bUseSuccessFailIcons = false;
			FSlateNotificationManager::Get().AddNotification(Info);
		}
	}
}

namespace DreamCityEditor
{
	bool RegisterPreviewGuard()
	{
		using namespace DreamCityPreviewGuardPrivate;
		if (Changed.IsValid())
		{
			return false;
		}
		Changed = FCoreUObjectDelegates::OnObjectPropertyChanged.AddStatic(&OnPropertyChanged);
		return true;
	}

	void UnregisterPreviewGuard()
	{
		using namespace DreamCityPreviewGuardPrivate;
		FCoreUObjectDelegates::OnObjectPropertyChanged.Remove(Changed);
		Changed.Reset();
	}
}

#undef LOCTEXT_NAMESPACE
