// Copyright DreamMoon. All Rights Reserved.

#include "Audit/SDreamCityAudit.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "EngineUtils.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SMultiLineEditableTextBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"

#define LOCTEXT_NAMESPACE "DreamCityAudit"

namespace DreamCityAuditPanelPrivate
{
	const FName Why(TEXT("Why"));
	const FName Source(TEXT("Source"));
	const FName Mesh(TEXT("Mesh"));
	const FName Where(TEXT("Where"));

	/** The city to audit: the selected city actor's, else the first in the editor's level. */
	UDreamCityData* CityOfLevel()
	{
		if (!GEditor)
		{
			return nullptr;
		}
		for (FSelectionIterator It(GEditor->GetSelectedActorIterator()); It; ++It)
		{
			if (const ADreamCityActor* Actor = Cast<ADreamCityActor>(*It); Actor && Actor->City)
			{
				return Actor->City;
			}
		}
		if (UWorld* World = GEditor->GetEditorWorldContext().World())
		{
			for (TActorIterator<ADreamCityActor> It(World); It; ++It)
			{
				if (It->City)
				{
					return It->City;
				}
			}
		}
		return nullptr;
	}

	class SHiddenRow final : public SMultiColumnTableRow<TSharedPtr<FDreamCityAuditHidden>>
	{
	public:
		SLATE_BEGIN_ARGS(SHiddenRow) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner, TSharedPtr<FDreamCityAuditHidden> InHidden)
		{
			Hidden = InHidden;
			SMultiColumnTableRow::Construct(FSuperRowType::FArguments(), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			FString Text;
			if (Column == Why)
			{
				Text = Hidden->Why == EDreamCityAuditHiding::InBuilding ? TEXT("in a building") : TEXT("under the ground");
			}
			else if (Column == Source)
			{
				Text = DreamCity::Project::AuditSourceName(Hidden->Source);
			}
			else if (Column == Mesh)
			{
				Text = Hidden->Mesh.IsEmpty() ? FString(TEXT("(the engine's cube)")) : Hidden->Mesh;
			}
			else
			{
				Text = FString::Printf(TEXT("%.0f, %.0f, %.0f"), Hidden->Location.X, Hidden->Location.Y, Hidden->Location.Z);
			}
			return SNew(STextBlock).Text(FText::FromString(Text));
		}

	private:
		TSharedPtr<FDreamCityAuditHidden> Hidden;
	};
}

void SDreamCityAudit::Construct(const FArguments& InArgs)
{
	using namespace DreamCityAuditPanelPrivate;
	Summary = LOCTEXT("NoneYet", "Select a city in the level, or have one there, and audit it: what it holds, and what of it no one can see.");
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.0f)
		[
			SNew(SButton)
			.Text(LOCTEXT("Audit", "Audit the city"))
			.ToolTipText(LOCTEXT("AuditTip", "Audits the selected city actor's city, else the first in the level (-run=DreamCityAudit does the same from the command line)"))
			.OnClicked(this, &SDreamCityAudit::AuditLevel)
		]
		+ SVerticalBox::Slot().FillHeight(1.0f)
		[
			SNew(SSplitter).Orientation(Orient_Vertical)
			+ SSplitter::Slot().Value(0.45f)
			[
				SNew(SMultiLineEditableTextBox)
				.IsReadOnly(true)
				.Font(FAppStyle::GetFontStyle("MonoFont"))
				.Text_Lambda([this] { return Summary; })
			]
			+ SSplitter::Slot().Value(0.55f)
			[
				SAssignNew(List, SListView<TSharedPtr<FDreamCityAuditHidden>>)
				.ListItemsSource(&Rows)
				.SelectionMode(ESelectionMode::Single)
				.OnGenerateRow(this, &SDreamCityAudit::MakeRow)
				.OnSelectionChanged(this, &SDreamCityAudit::Jump)
				.HeaderRow
				(
					SNew(SHeaderRow)
					+ SHeaderRow::Column(Why).DefaultLabel(LOCTEXT("Why", "Hidden")).FillWidth(0.15f)
					+ SHeaderRow::Column(Source).DefaultLabel(LOCTEXT("Source", "Of")).FillWidth(0.1f)
					+ SHeaderRow::Column(Mesh).DefaultLabel(LOCTEXT("Mesh", "Mesh")).FillWidth(0.5f)
					+ SHeaderRow::Column(Where).DefaultLabel(LOCTEXT("Where", "Where, cm")).FillWidth(0.25f)
				)
			]
		]
	];
}

void SDreamCityAudit::Audit(const UDreamCityData& City)
{
	Last = DreamCity::Project::AuditCity(City);
	Summary = FText::FromString(Last.Summary(20));
	Rows.Reset();
	for (const FDreamCityAuditHidden& Each : Last.Hidden)
	{
		Rows.Add(MakeShared<FDreamCityAuditHidden>(Each));
	}
	if (List)
	{
		List->RequestListRefresh();
	}
}

FBox SDreamCityAudit::JumpBox(const FDreamCityAuditHidden& Hidden)
{
	return FBox(Hidden.Location - FVector(300.0), Hidden.Location + FVector(300.0));
}

FReply SDreamCityAudit::AuditLevel()
{
	if (const UDreamCityData* City = DreamCityAuditPanelPrivate::CityOfLevel())
	{
		Audit(*City);
	}
	else
	{
		Summary = LOCTEXT("NoCity", "No city in the level has an asset to audit: compile one first.");
	}
	return FReply::Handled();
}

void SDreamCityAudit::Jump(const TSharedPtr<FDreamCityAuditHidden> Hidden, ESelectInfo::Type How)
{
	if (Hidden && GEditor)
	{
		GEditor->MoveViewportCamerasToBox(JumpBox(*Hidden), true);
	}
}

TSharedRef<ITableRow> SDreamCityAudit::MakeRow(const TSharedPtr<FDreamCityAuditHidden> Hidden, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(DreamCityAuditPanelPrivate::SHiddenRow, Owner, Hidden);
}

#undef LOCTEXT_NAMESPACE
