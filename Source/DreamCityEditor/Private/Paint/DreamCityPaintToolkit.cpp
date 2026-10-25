// Copyright DreamMoon. All Rights Reserved.

#include "Paint/DreamCityPaintToolkit.h"

#include "DreamCityLevelSplines.h"
#include "DreamCityPaint.h"
#include "Editor.h"
#include "Paint/DreamCityPaintMode.h"
#include "ScopedTransaction.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"

#define LOCTEXT_NAMESPACE "DreamCityPaintToolkit"

namespace DreamCityPaintToolkitPrivate
{
	/** The colours new layers take in turn, linear: muted, deep enough to show over a pale city, and far enough
	 *  apart to tell. The first is a layer's own. */
	const FLinearColor Colours[] =
	{
		FLinearColor(0.43f, 0.15f, 0.07f),
		FLinearColor(0.09f, 0.19f, 0.30f),
		FLinearColor(0.16f, 0.26f, 0.10f),
		FLinearColor(0.26f, 0.10f, 0.19f),
		FLinearColor(0.46f, 0.30f, 0.06f),
		FLinearColor(0.12f, 0.13f, 0.30f),
	};

	void Changed(ADreamCityPaintActor& Actor)
	{
		FPropertyChangedEvent Event(FindFProperty<FProperty>(ADreamCityPaintActor::StaticClass(), GET_MEMBER_NAME_CHECKED(ADreamCityPaintActor, Paint)), EPropertyChangeType::ValueSet);
		Actor.PostEditChangeProperty(Event);
	}

	class SPaintPanel final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SPaintPanel) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& Args, FDreamCityPaintMode& InMode)
		{
			Mode = &InMode;
			ChildSlot
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot().Padding(8)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 6)
					[
						SNew(STextBlock).AutoWrapText(true).Text(this, &SPaintPanel::TargetText)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 10)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
						[
							SNew(SButton).Text(LOCTEXT("AddPaint", "Add Paint to the Level"))
							.ToolTipText(LOCTEXT("AddPaintTip", "A new Dream City Paint at the origin, labelled Zoning, with one layer: move it, put it in a folder, and name it in the city's .dct"))
							.OnClicked_Lambda([this]() { Mode->AddPaint(); Refresh(); return FReply::Handled(); })
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).Text(LOCTEXT("Select", "Select"))
							.IsEnabled_Lambda([this]() { return Mode->Target() != nullptr; })
							.OnClicked_Lambda([this]()
							{
								if (ADreamCityPaintActor* Paint = Mode->Target(); Paint && GEditor)
								{
									GEditor->SelectNone(false, true);
									GEditor->SelectActor(Paint, true, true);
								}
								return FReply::Handled();
							})
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
					[
						SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont")).Text(LOCTEXT("Layers", "Layers"))
					]
					+ SVerticalBox::Slot().AutoHeight().MaxHeight(220.0f)
					[
						SAssignNew(LayerList, SListView<TSharedPtr<int32>>)
						.ListItemsSource(&Layers)
						.SelectionMode(ESelectionMode::None)
						.OnGenerateRow(this, &SPaintPanel::LayerRow)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 4, 0, 12)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(0, 0, 4, 0)
						[
							SAssignNew(NewLayer, SEditableTextBox).HintText(LOCTEXT("NewLayerHint", "New layer's name, as paint() reads it"))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).Text(LOCTEXT("AddLayer", "Add Layer"))
							.IsEnabled_Lambda([this]() { return Mode->Target() != nullptr; })
							.OnClicked(this, &SPaintPanel::OnAddLayer)
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
					[
						SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont")).Text(LOCTEXT("Brush", "Brush"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						Setting(LOCTEXT("Radius", "Radius, m"), 1.0f, 200.0f, [this]() { return static_cast<float>(Mode->Radius / 100.0); }, [this](const float Value) { Mode->Radius = Value * 100.0; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						Setting(LOCTEXT("Strength", "Strength"), 0.01f, 1.0f, [this]() { return static_cast<float>(Mode->Strength); }, [this](const float Value) { Mode->Strength = Value; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						Setting(LOCTEXT("Hardness", "Hardness"), 0.0f, 1.0f, [this]() { return static_cast<float>(Mode->Hardness); }, [this](const float Value) { Mode->Hardness = Value; })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 2)
					[
						SNew(SBox)
						.Visibility_Lambda([this]() { return ChosenKind() == EDreamCityPaintKind::Weight ? EVisibility::Collapsed : EVisibility::Visible; })
						.ToolTipText(LOCTEXT("ValueTip", "What the brush paints a field's layer to: an amount from 0 to 1 on an Amount layer, a kind's number on a Kind layer, as the city's .dct numbers its kinds"))
						[
							Setting(LOCTEXT("Value", "Value"), 0.0f, 255.0f, [this]() { return static_cast<float>(Mode->Value); },
								[this](const float Value) { Mode->Value = ChosenKind() == EDreamCityPaintKind::Kind ? FMath::RoundToDouble(Value) : FMath::Min(Value, 1.0f); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 12, 0, 0)
					[
						SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Text(LOCTEXT("Help", "The left mouse button paints the chosen layer; with Shift, it rubs it out. A Weight layer is what paint(Name) reads. An Amount or a Kind layer paints the city's field of its name over what the city gives it -- rubbed out, the city's own shows again, while a value of 0 painted stays 0 -- for the roads on its Level. Each stroke is one edit to undo. A city whose .dct names this paint follows each stroke as it is made."))
					]
				]
			];
			RegisterActiveTimer(0.5f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
			{
				Refresh();
				return EActiveTimerReturnType::Continue;
			}));
			Refresh();
		}

	private:
		FDreamCityPaintMode* Mode = nullptr;
		TArray<TSharedPtr<int32>> Layers;
		TSharedPtr<SListView<TSharedPtr<int32>>> LayerList;
		TSharedPtr<SEditableTextBox> NewLayer;
		TArray<FName> Shown;

		/** What the chosen layer holds. */
		EDreamCityPaintKind ChosenKind() const
		{
			const ADreamCityPaintActor* Paint = Mode->Target();
			return Paint && Paint->Paint.Layers.IsValidIndex(Mode->Layer) ? Paint->Paint.Layers[Mode->Layer].Kind : EDreamCityPaintKind::Weight;
		}

		static FText KindText(const EDreamCityPaintKind Kind)
		{
			switch (Kind)
			{
			case EDreamCityPaintKind::Amount: return LOCTEXT("KindAmount", "Amount");
			case EDreamCityPaintKind::Kind: return LOCTEXT("KindKind", "Kind");
			default: return LOCTEXT("KindWeight", "Weight");
			}
		}

		TSharedRef<SWidget> Setting(const FText& Label, const float Low, const float High, TFunction<float()> Get, TFunction<void(float)> Set)
		{
			return SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(0.4f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(Label)
				]
				+ SHorizontalBox::Slot().FillWidth(0.6f)
				[
					SNew(SSpinBox<float>).MinValue(Low).MaxValue(High)
					.Value_Lambda([Get]() { return Get(); })
					.OnValueChanged_Lambda([Set](const float Value) { Set(Value); })
				];
		}

		FText TargetText() const
		{
			const ADreamCityPaintActor* Paint = Mode->Target();
			if (!Paint)
			{
				return LOCTEXT("NoPaint", "The level has no Dream City Paint: add one, then name it in the city's .dct, as in city Town(Paint = \"Zoning\").");
			}
			return FText::Format(LOCTEXT("Painting", "Painting {0}. A .dct reads it as city Town(Paint = \"{0}\"), each layer as paint(Name)."),
				FText::FromString(FDreamCityLevelSplines::PathOf(*Paint)));
		}

		/** The layers as the paint has them now, the rows made again only when they changed. */
		void Refresh()
		{
			const ADreamCityPaintActor* Paint = Mode->Target();
			TArray<FName> Names;
			if (Paint)
			{
				for (const FDreamCityPaintLayer& Layer : Paint->Paint.Layers)
				{
					Names.Add(Layer.Name);
				}
			}
			if (Names == Shown && Layers.Num() == Names.Num())
			{
				return;
			}
			Shown = Names;
			Layers.Reset();
			for (int32 Index = 0; Index < Names.Num(); ++Index)
			{
				Layers.Add(MakeShared<int32>(Index));
			}
			Mode->Layer = FMath::Clamp(Mode->Layer, 0, FMath::Max(0, Names.Num() - 1));
			if (LayerList.IsValid())
			{
				LayerList->RequestListRefresh();
			}
		}

		TSharedRef<ITableRow> LayerRow(TSharedPtr<int32> Item, const TSharedRef<STableViewBase>& Owner)
		{
			const int32 Index = *Item;
			return SNew(STableRow<TSharedPtr<int32>>, Owner)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2)
				[
					SNew(SCheckBox).Style(FAppStyle::Get(), "RadioButton")
					.ToolTipText(LOCTEXT("ChooseTip", "Paint this layer"))
					.IsChecked_Lambda([this, Index]() { return Mode->Layer == Index ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this, Index](ECheckBoxState) { Mode->Layer = Index; })
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2)
				[
					SNew(SBox).WidthOverride(14).HeightOverride(14)
					[
						SNew(SBorder).BorderImage(FAppStyle::GetBrush("WhiteBrush"))
						.BorderBackgroundColor_Lambda([this, Index]()
						{
							const ADreamCityPaintActor* Paint = Mode->Target();
							return Paint && Paint->Paint.Layers.IsValidIndex(Index) ? FSlateColor(Paint->Paint.Layers[Index].Colour) : FSlateColor::UseSubduedForeground();
						})
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(2)
				[
					SNew(SEditableTextBox)
					.Text_Lambda([this, Index]()
					{
						const ADreamCityPaintActor* Paint = Mode->Target();
						return Paint && Paint->Paint.Layers.IsValidIndex(Index) ? FText::FromName(Paint->Paint.Layers[Index].Name) : FText::GetEmpty();
					})
					.ToolTipText(LOCTEXT("RenameTip", "The layer's name, as paint() reads it: renaming it changes what the .dct must say"))
					.OnTextCommitted_Lambda([this, Index](const FText& Text, ETextCommit::Type)
					{
						ADreamCityPaintActor* Paint = Mode->Target();
						const FName Name(*Text.ToString().TrimStartAndEnd());
						if (!Paint || !Paint->Paint.Layers.IsValidIndex(Index) || Name.IsNone() || Paint->Paint.Layers[Index].Name == Name || Paint->Paint.FindLayer(Name) != INDEX_NONE)
						{
							return;
						}
						const FScopedTransaction Transaction(LOCTEXT("RenameLayer", "Rename a Paint Layer"));
						Paint->Modify();
						Paint->Paint.Layers[Index].Name = Name;
						Changed(*Paint);
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2)
				[
					SNew(SButton)
					.Text_Lambda([this, Index]()
					{
						const ADreamCityPaintActor* Paint = Mode->Target();
						return KindText(Paint && Paint->Paint.Layers.IsValidIndex(Index) ? Paint->Paint.Layers[Index].Kind : EDreamCityPaintKind::Weight);
					})
					.ToolTipText(LOCTEXT("KindTip", "What the layer holds -- a Weight paint() reads, an Amount or a Kind of the city's field of its name -- clicked, the next"))
					.OnClicked_Lambda([this, Index]()
					{
						if (ADreamCityPaintActor* Paint = Mode->Target(); Paint && Paint->Paint.Layers.IsValidIndex(Index))
						{
							const FScopedTransaction Transaction(LOCTEXT("KindLayer", "Change What a Paint Layer Holds"));
							Paint->Modify();
							EDreamCityPaintKind& Kind = Paint->Paint.Layers[Index].Kind;
							Kind = Kind == EDreamCityPaintKind::Weight ? EDreamCityPaintKind::Amount : Kind == EDreamCityPaintKind::Amount ? EDreamCityPaintKind::Kind : EDreamCityPaintKind::Weight;
							Changed(*Paint);
						}
						return FReply::Handled();
					})
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2)
				[
					SNew(SBox).WidthOverride(48)
					.ToolTipText(LOCTEXT("LevelTip", "The roads a field's layer is painted over: those on this layer, 0 the ground's"))
					[
						SNew(SSpinBox<int32>).MinValue(-8).MaxValue(8)
						.Value_Lambda([this, Index]()
						{
							const ADreamCityPaintActor* Paint = Mode->Target();
							return Paint && Paint->Paint.Layers.IsValidIndex(Index) ? Paint->Paint.Layers[Index].Level : 0;
						})
						.OnValueCommitted_Lambda([this, Index](const int32 Level, ETextCommit::Type)
						{
							if (ADreamCityPaintActor* Paint = Mode->Target(); Paint && Paint->Paint.Layers.IsValidIndex(Index) && Paint->Paint.Layers[Index].Level != Level)
							{
								const FScopedTransaction Transaction(LOCTEXT("LevelLayer", "Change a Paint Layer's Level"));
								Paint->Modify();
								Paint->Paint.Layers[Index].Level = Level;
								Changed(*Paint);
							}
						})
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2)
				[
					SNew(SButton).Text(LOCTEXT("Remove", "Remove"))
					.ToolTipText(LOCTEXT("RemoveTip", "Remove the layer and everything painted on it"))
					.OnClicked_Lambda([this, Index]()
					{
						if (ADreamCityPaintActor* Paint = Mode->Target(); Paint && Paint->Paint.Layers.IsValidIndex(Index))
						{
							const FScopedTransaction Transaction(LOCTEXT("RemoveLayer", "Remove a Paint Layer"));
							Paint->Modify();
							Paint->Paint.Layers.RemoveAt(Index);
							Changed(*Paint);
							Refresh();
						}
						return FReply::Handled();
					})
				]
			];
		}

		FReply OnAddLayer()
		{
			ADreamCityPaintActor* Paint = Mode->Target();
			if (!Paint)
			{
				return FReply::Handled();
			}
			FString Name = NewLayer->GetText().ToString().TrimStartAndEnd();
			for (int32 Number = Paint->Paint.Layers.Num() + 1; Name.IsEmpty() || Paint->Paint.FindLayer(FName(*Name)) != INDEX_NONE; ++Number)
			{
				Name = FString::Printf(TEXT("Layer%d"), Number);
			}
			const FScopedTransaction Transaction(LOCTEXT("AddLayerEdit", "Add a Paint Layer"));
			Paint->Modify();
			FDreamCityPaintLayer& Layer = Paint->Paint.Layers.AddDefaulted_GetRef();
			Layer.Name = FName(*Name);
			Layer.Colour = Colours[(Paint->Paint.Layers.Num() - 1) % UE_ARRAY_COUNT(Colours)];
			Mode->Layer = Paint->Paint.Layers.Num() - 1;
			Changed(*Paint);
			NewLayer->SetText(FText::GetEmpty());
			Refresh();
			return FReply::Handled();
		}
	};
}

FDreamCityPaintToolkit::FDreamCityPaintToolkit(FDreamCityPaintMode& InMode)
	: Mode(InMode)
{
}

FText FDreamCityPaintToolkit::GetBaseToolkitName() const
{
	return LOCTEXT("ToolkitName", "Dream City Paint");
}

FName FDreamCityPaintToolkit::GetToolkitFName() const
{
	return TEXT("DreamCityPaint");
}

FEdMode* FDreamCityPaintToolkit::GetEditorMode() const
{
	return &Mode;
}

void FDreamCityPaintToolkit::Init(const TSharedPtr<IToolkitHost>& InitToolkitHost)
{
	Panel = SNew(DreamCityPaintToolkitPrivate::SPaintPanel, Mode);
	FModeToolkit::Init(InitToolkitHost);
}

#undef LOCTEXT_NAMESPACE
