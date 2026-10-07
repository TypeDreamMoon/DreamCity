// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityHandEditsTab.h"

#include "AssetRegistry/AssetRegistryModule.h"
#include "DreamCityActor.h"
#include "DreamCityCellActor.h"
#include "DreamCityData.h"
#include "DreamCityHandEdits.h"
#include "DreamCityOverrides.h"
#include "DreamCityProject.h"
#include "DreamCityReevaluation.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Framework/Docking/TabManager.h"
#include "ScopedTransaction.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "DreamCityHandEdits"

namespace DreamCityHandEditsTabPrivate
{
	const FName TabName(TEXT("DreamCityHandEdits"));

	/** One edit, and the city actor whose cells it is in. */
	struct FRow
	{
		TWeakObjectPtr<ADreamCityActor> City;
		FDreamCityHandEdit Edit;
	};

	FText KindText(const EDreamCityHandEdit Kind)
	{
		switch (Kind)
		{
		case EDreamCityHandEdit::Moved:
			return LOCTEXT("Moved", "Moved");
		case EDreamCityHandEdit::Removed:
			return LOCTEXT("Removed", "Removed");
		case EDreamCityHandEdit::Added:
			return LOCTEXT("Added", "Added");
		default:
			return LOCTEXT("MeshChanged", "Mesh changed");
		}
	}

	class SHandEdits final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHandEdits) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& Args)
		{
			ChildSlot
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(4)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("Refresh", "Refresh")).OnClicked(this, &SHandEdits::OnRefresh)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("Adopt", "Adopt"))
						.ToolTipText(LOCTEXT("AdoptTip", "Keep the edits as overrides, so every compile makes them again"))
						.OnClicked(this, &SHandEdits::OnAct, 0)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("Revert", "Revert"))
						.ToolTipText(LOCTEXT("RevertTip", "Put the cells back as the bake left them"))
						.OnClicked(this, &SHandEdits::OnAct, 1)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("LetGo", "Let Go"))
						.ToolTipText(LOCTEXT("LetGoTip", "Keep the edits, and let their lots go: the next compile grows each into a lot actor of its own, never touched again"))
						.OnClicked(this, &SHandEdits::OnAct, 2)
					]
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).Padding(8, 0)
					[
						SNew(STextBlock).Text_Lambda([this] { return Summary; })
					]
				]
				+ SVerticalBox::Slot().FillHeight(1)
				[
					SAssignNew(List, SListView<TSharedPtr<FRow>>)
					.ListItemsSource(&Rows)
					.SelectionMode(ESelectionMode::Multi)
					.OnGenerateRow(this, &SHandEdits::MakeRow)
					.HeaderRow
					(
						SNew(SHeaderRow)
						+ SHeaderRow::Column(TEXT("City")).DefaultLabel(LOCTEXT("City", "City")).FillWidth(0.2f)
						+ SHeaderRow::Column(TEXT("Cell")).DefaultLabel(LOCTEXT("Cell", "Cell")).FillWidth(0.2f)
						+ SHeaderRow::Column(TEXT("Kind")).DefaultLabel(LOCTEXT("Kind", "Edit")).FillWidth(0.15f)
						+ SHeaderRow::Column(TEXT("Piece")).DefaultLabel(LOCTEXT("Piece", "Piece")).FillWidth(0.25f)
						+ SHeaderRow::Column(TEXT("Lot")).DefaultLabel(LOCTEXT("Lot", "Lot")).FillWidth(0.2f)
					)
				]
			];
			Refresh();
		}

	private:
		TArray<TSharedPtr<FRow>> Rows;
		TSharedPtr<SListView<TSharedPtr<FRow>>> List;
		FText Summary;

		TSharedRef<ITableRow> MakeRow(TSharedPtr<FRow> Row, const TSharedRef<STableViewBase>& Owner)
		{
			const auto Cell = [Row](const FName Column) -> FText
			{
				if (Column == TEXT("City"))
				{
					return FText::FromString(Row->City.IsValid() && Row->City->City ? Row->City->City->City : FString());
				}
				if (Column == TEXT("Cell"))
				{
					return FText::FromString(Row->Edit.Cell.IsValid() ? Row->Edit.Cell->GetActorNameOrLabel() : FString());
				}
				if (Column == TEXT("Kind"))
				{
					return KindText(Row->Edit.Kind);
				}
				if (Column == TEXT("Piece"))
				{
					return FText::FromString(Row->Edit.Instance.IsValid() ? Row->Edit.Instance.ToString() : TEXT("(no identity)"));
				}
				return FText::FromString(Row->Edit.Lot.IsValid() ? Row->Edit.Lot.ToString() : FString());
			};

			class SRow final : public SMultiColumnTableRow<TSharedPtr<FRow>>
			{
			public:
				TFunction<FText(FName)> Text;

				void Construct(const FTableRowArgs& Args, const TSharedRef<STableViewBase>& Owner, TFunction<FText(FName)> InText)
				{
					Text = MoveTemp(InText);
					SMultiColumnTableRow::Construct(Args, Owner);
				}

				virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
				{
					return SNew(STextBlock).Text(Text(Column));
				}
			};
			return SNew(SRow, Owner, Cell);
		}

		FReply OnRefresh()
		{
			Refresh();
			return FReply::Handled();
		}

		void Refresh()
		{
			Rows.Reset();
			UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
			if (World)
			{
				for (TActorIterator<ADreamCityActor> It(World); It; ++It)
				{
					if (!It->City)
					{
						continue;
					}
					for (const FDreamCityHandEdit& Edit : DreamCity::HandEdits::Find(*World, It->City->GetOutermost()->GetName()))
					{
						Rows.Add(MakeShared<FRow>(FRow{ *It, Edit }));
					}
				}
			}
			Summary = FText::Format(LOCTEXT("Summary", "{0} hand edits in the level's cells"), Rows.Num());
			if (List)
			{
				List->RequestListRefresh();
			}
		}

		/** The overrides of a city actor, made beside its asset the first time. */
		static UDreamCityOverrides* OverridesOf(ADreamCityActor& City)
		{
			if (!City.Overrides && City.City)
			{
				const FString Path = City.City->GetOutermost()->GetName() + TEXT("_Overrides");
				const bool bNew = !FPackageName::DoesPackageExist(Path);
				City.Modify();
				City.Overrides = DreamCity::Project::LoadOrCreateOverrides(Path);
				if (bNew)
				{
					FAssetRegistryModule::AssetCreated(City.Overrides);
				}
				City.Overrides->MarkPackageDirty();
			}
			return City.Overrides;
		}

		/** 0 adopts, 1 reverts, 2 lets go: the selected rows, or all of them. */
		FReply OnAct(const int32 Action)
		{
			TArray<TSharedPtr<FRow>> Chosen = List ? List->GetSelectedItems() : TArray<TSharedPtr<FRow>>();
			if (Chosen.IsEmpty())
			{
				Chosen = Rows;
			}
			TMap<ADreamCityActor*, TArray<FDreamCityHandEdit>> ByCity;
			for (const TSharedPtr<FRow>& Row : Chosen)
			{
				if (Row->City.IsValid())
				{
					ByCity.FindOrAdd(Row->City.Get()).Add(Row->Edit);
				}
			}
			const FScopedTransaction Transaction(Action == 0 ? LOCTEXT("AdoptEdits", "Adopt Hand Edits") : Action == 1 ? LOCTEXT("RevertEdits", "Revert Hand Edits") : LOCTEXT("LetGoEdits", "Let Go of Lots"));
			for (TPair<ADreamCityActor*, TArray<FDreamCityHandEdit>>& Entry : ByCity)
			{
				if (Action == 1)
				{
					DreamCity::HandEdits::Revert(Entry.Value);
					continue;
				}
				UDreamCityOverrides* Overrides = OverridesOf(*Entry.Key);
				if (!Overrides)
				{
					continue;
				}
				if (Action == 0)
				{
					DreamCity::HandEdits::Adopt(Entry.Value, *Overrides);
				}
				else
				{
					DreamCity::HandEdits::LetGo(Entry.Value, *Overrides);
				}
				Overrides->MarkPackageDirty();
				// The asset is made again with them, so the city grown at run time keeps them too.
				DreamCity::Reevaluation::MarkDirty(*Overrides);
			}
			Refresh();
			return FReply::Handled();
		}
	};
}

namespace DreamCityEditor
{
	using namespace DreamCityHandEditsTabPrivate;

	void RegisterHandEditsTab()
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SHandEdits)];
		}))
		.SetDisplayName(LOCTEXT("TabTitle", "Dream City Hand Edits"))
		.SetTooltipText(LOCTEXT("TabTip", "Changes made by hand to a baked city's cells: adopt them as overrides, revert them, or let their lots go"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());
	}

	void UnregisterHandEditsTab()
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabName);
		}
	}

	void OpenHandEdits()
	{
		FGlobalTabmanager::Get()->TryInvokeTab(TabName);
	}
}

#undef LOCTEXT_NAMESPACE
