// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPlotDetails.h"

#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "DreamCityPlotActor.h"
#include "DreamCityPlotClaims.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DreamCityPlotDetails"

namespace DreamCityEditor
{
	TSharedRef<IDetailCustomization> FDreamCityPlotDetails::MakeInstance()
	{
		return MakeShared<FDreamCityPlotDetails>();
	}

	void FDreamCityPlotDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
	{
		TArray<TWeakObjectPtr<UObject>> Objects;
		DetailBuilder.GetObjectsBeingCustomized(Objects);
		TArray<TWeakObjectPtr<ADreamCityPlotActor>> Claimed;
		bool bDrawn = false;
		for (const TWeakObjectPtr<UObject>& Object : Objects)
		{
			if (ADreamCityPlotActor* Plot = Cast<ADreamCityPlotActor>(Object.Get()))
			{
				if (Plot->IsClaimed())
				{
					Claimed.Add(Plot);
				}
				else
				{
					bDrawn = true;
				}
			}
		}

		// A claimed plot's footprint is its lot's, and the city grows nothing on it: it has no shape, setback or stand-in.
		if (!bDrawn)
		{
			for (const FName Name : { GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Shape), GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Extent), GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Setback),
				GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Grammar), GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, Height) })
			{
				DetailBuilder.HideProperty(Name);
			}
		}
		// A drawn plot claims no lot.
		if (Claimed.IsEmpty())
		{
			for (const FName Name : { GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, ClaimedLot), GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, LotState),
				GET_MEMBER_NAME_CHECKED(ADreamCityPlotActor, LotOutline) })
			{
				DetailBuilder.HideProperty(Name);
			}
			return;
		}

		DetailBuilder.EditCategory(TEXT("Dream City"))
			.AddCustomRow(LOCTEXT("GiveBackFilter", "Give the Lot Back to the City"))
			.WholeRowContent()
			.HAlign(HAlign_Left)
			[
				SNew(SButton)
				.ToolTipText(LOCTEXT("GiveBackTip", "The generator grows the lot again, and the plot is removed. Undoable; deleting the plot does the same."))
				.OnClicked_Lambda([Claimed]()
				{
					const FScopedTransaction Transaction(LOCTEXT("GiveBack", "Give Lots Back to the City"));
					for (const TWeakObjectPtr<ADreamCityPlotActor>& Plot : Claimed)
					{
						if (Plot.IsValid())
						{
							Unclaim(*Plot);
						}
					}
					return FReply::Handled();
				})
				[
					SNew(STextBlock)
					.Font(DetailBuilder.GetDetailFont())
					.Text(Claimed.Num() == 1 ? LOCTEXT("GiveBackOne", "Give the Lot Back to the City") : LOCTEXT("GiveBackSome", "Give the Lots Back to the City"))
				]
			];
	}

	void RegisterPlotDetails()
	{
		FPropertyEditorModule& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		Properties.RegisterCustomClassLayout(ADreamCityPlotActor::StaticClass()->GetFName(), FOnGetDetailCustomizationInstance::CreateStatic(&FDreamCityPlotDetails::MakeInstance));
		Properties.NotifyCustomizationModuleChanged();
	}

	void UnregisterPlotDetails()
	{
		if (FPropertyEditorModule* Properties = FModuleManager::GetModulePtr<FPropertyEditorModule>(TEXT("PropertyEditor")))
		{
			Properties->UnregisterCustomClassLayout(ADreamCityPlotActor::StaticClass()->GetFName());
			Properties->NotifyCustomizationModuleChanged();
		}
	}
}

#undef LOCTEXT_NAMESPACE
