// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityZoneDetails.h"

#include "DetailCategoryBuilder.h"
#include "DetailLayoutBuilder.h"
#include "DetailWidgetRow.h"
#include "DreamCityWorldCompile.h"
#include "DreamCityZoneActor.h"
#include "Editor.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "Modules/ModuleManager.h"
#include "PropertyEditorModule.h"
#include "ScopedTransaction.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DreamCityZoneDetails"

namespace DreamCityEditor
{
	void PickDistrict(ADreamCityZoneActor& Zone, const FName District)
	{
		FProperty* Rules = FindFProperty<FProperty>(ADreamCityZoneActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityZoneActor, Rules));
		const FScopedTransaction Transaction(LOCTEXT("PickDistrict", "Pick a Zone's District"));
		Zone.Modify();
		Zone.PreEditChange(Rules);
		Zone.Rules.bDistrict = true;
		Zone.Rules.District = District;
		// What follows a zone follows this as it follows any edit of its details.
		FPropertyChangedEvent Event(Rules, EPropertyChangeType::ValueSet);
		Zone.PostEditChangeProperty(Event);
	}

	TSharedRef<IDetailCustomization> FDreamCityZoneDetails::MakeInstance()
	{
		return MakeShared<FDreamCityZoneDetails>();
	}

	void FDreamCityZoneDetails::CustomizeDetails(IDetailLayoutBuilder& DetailBuilder)
	{
		TArray<TWeakObjectPtr<UObject>> Objects;
		DetailBuilder.GetObjectsBeingCustomized(Objects);
		// Several zones at once have no one city to pick from.
		const TWeakObjectPtr<ADreamCityZoneActor> Zone = Objects.Num() == 1 ? Cast<ADreamCityZoneActor>(Objects[0].Get()) : nullptr;

		// Under the rules, where the district is typed: a button that lists what the city last compiled has.
		DetailBuilder.EditCategory(TEXT("Zone"))
			.AddCustomRow(LOCTEXT("PickFilter", "Pick District"))
			.NameContent()
			[
				SNew(STextBlock)
				.Font(DetailBuilder.GetDetailFont())
				.Text(LOCTEXT("PickName", "Pick District"))
				.ToolTipText(LOCTEXT("PickNameTip", "Sets the District above to one of the city's own, and ticks it in"))
			]
			.ValueContent()
			.MinDesiredWidth(160.0f)
			[
				SNew(SComboButton)
				.ButtonContent()
				[
					SNew(STextBlock)
					.Font(DetailBuilder.GetDetailFont())
					.Text(LOCTEXT("PickButton", "Districts of the city"))
				]
				.OnGetMenuContent_Lambda([Zone]()
				{
					FMenuBuilder Menu(true, nullptr);
					const TArray<FName> Districts = Zone.IsValid() ? DistrictsFor(*Zone) : TArray<FName>();
					for (const FName Named : Districts)
					{
						Menu.AddMenuEntry(FText::FromName(Named), FText::GetEmpty(), FSlateIcon(), FUIAction(FExecuteAction::CreateLambda([Zone, Named]()
						{
							if (Zone.IsValid())
							{
								PickDistrict(*Zone, Named);
							}
						})));
					}
					if (Districts.IsEmpty())
					{
						Menu.AddMenuEntry(LOCTEXT("NoneKnown", "Compile the city to list its districts: until then, type one above"), FText::GetEmpty(), FSlateIcon(),
							FUIAction(FExecuteAction(), FCanExecuteAction::CreateLambda([]() { return false; })));
					}
					return Menu.MakeWidget();
				})
			];

		// What the last compile said when it left the zone out, as it is now: a compile that follows an edit changes it.
		DetailBuilder.EditCategory(TEXT("Zone"))
			.AddCustomRow(LOCTEXT("LeftOutFilter", "Left Out"))
			.Visibility(TAttribute<EVisibility>::CreateLambda([Zone]()
			{
				return Zone.IsValid() && !Zone->GetLeftOutMessage().IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed;
			}))
			.NameContent()
			[
				SNew(STextBlock)
				.Font(DetailBuilder.GetDetailFont())
				.Text(LOCTEXT("LeftOutName", "Left Out"))
				.ToolTipText(LOCTEXT("LeftOutTip", "The last compile of the city this zone is for left it out, and said why"))
			]
			.ValueContent()
			.MinDesiredWidth(250.0f)
			[
				SNew(STextBlock)
				.Font(DetailBuilder.GetDetailFont())
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(FLinearColor(0.85f, 0.55f, 0.35f)))
				.Text_Lambda([Zone]()
				{
					return Zone.IsValid() ? FText::FromString(Zone->GetLeftOutMessage()) : FText::GetEmpty();
				})
			];
	}

	void RegisterZoneDetails()
	{
		FPropertyEditorModule& Properties = FModuleManager::LoadModuleChecked<FPropertyEditorModule>(TEXT("PropertyEditor"));
		Properties.RegisterCustomClassLayout(ADreamCityZoneActor::StaticClass()->GetFName(), FOnGetDetailCustomizationInstance::CreateStatic(&FDreamCityZoneDetails::MakeInstance));
		Properties.NotifyCustomizationModuleChanged();
	}

	void UnregisterZoneDetails()
	{
		if (FPropertyEditorModule* Properties = FModuleManager::GetModulePtr<FPropertyEditorModule>(TEXT("PropertyEditor")))
		{
			Properties->UnregisterCustomClassLayout(ADreamCityZoneActor::StaticClass()->GetFName());
			Properties->NotifyCustomizationModuleChanged();
		}
	}
}

#undef LOCTEXT_NAMESPACE
