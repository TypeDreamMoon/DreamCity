// Copyright DreamMoon. All Rights Reserved.

#include "Roads/DreamCityRoadsToolkit.h"

#include "DreamCityActor.h"
#include "DreamCityDctCompiler.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "Roads/DreamCityRoadsMode.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/STextComboBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DreamCityRoadsToolkit"

namespace DreamCityRoadsToolkitPrivate
{
	/** One edit of the city's, as the panel lists it. */
	struct FRow
	{
		FString Label;
		FDreamCityId Id;
		FString Street;
		FVector2D Near = FVector2D::ZeroVector;
	};

	class SRoadsPanel final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRoadsPanel) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& Args, FDreamCityRoadsMode& InMode)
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
						SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]() { return TargetText(); })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
					[
						SNew(STextBlock).AutoWrapText(true).ColorAndOpacity(FSlateColor::UseSubduedForeground())
						.Text(LOCTEXT("Help", "Drag a junction to move it. Click a road to pick it; drag one of its points, or a green one between two, to bend it there. Delete takes the point picked out, or the road picked. Each is one step to undo, written into the city's .dct, and the city is made again."))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 8)
					[
						SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]() { return FText::FromString(Mode->Status); })
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
					[
						SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont")).Text(LOCTEXT("Lane", "A lane"))
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 12)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 4, 0)
						[
							SNew(SButton)
							.Text_Lambda([this]() { return Mode->bDrawingLane ? LOCTEXT("Finish", "Finish the Lane (Enter)") : LOCTEXT("Draw", "Draw a Lane"); })
							.ToolTipText(LOCTEXT("DrawTip", "Click where the lane runs, point by point; Enter ends it, Backspace takes its last point back, Escape gives it up"))
							.OnClicked_Lambda([this]()
							{
								if (Mode->bDrawingLane)
								{
									Mode->FinishLane();
								}
								else
								{
									Mode->bDrawingLane = true;
								}
								return FReply::Handled();
							})
						]
						+ SHorizontalBox::Slot().FillWidth(1.0f)
						[
							SAssignNew(Classes, STextComboBox)
							.OptionsSource(&ClassNames)
							.ToolTipText(LOCTEXT("ClassTip", "The road class the lane is of"))
							.OnSelectionChanged_Lambda([this](const TSharedPtr<FString> Chosen, ESelectInfo::Type)
							{
								Mode->LaneClass = Chosen.IsValid() ? FName(**Chosen) : NAME_None;
							})
						]
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0, 0, 0, 4)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
						[
							SNew(STextBlock).Font(FAppStyle::GetFontStyle("BoldFont")).Text(LOCTEXT("Edits", "The city's edits"))
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							SNew(SButton).Text(LOCTEXT("Unmet", "Take Out Those That Meet Nothing"))
							.ToolTipText(LOCTEXT("UnmetTip", "Every edit the city's last compile said meets no road or junction (DCT5210) taken out of its .dct, in one step"))
							.OnClicked_Lambda([this]() { Mode->RemoveUnmet(); return FReply::Handled(); })
						]
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SAssignNew(List, SVerticalBox)
					]
				]
			];
		}

		virtual void Tick(const FGeometry& AllottedGeometry, const double CurrentTime, const float DeltaTime) override
		{
			SCompoundWidget::Tick(AllottedGeometry, CurrentTime, DeltaTime);
			// Made again whenever the city's text, or what its last compile said, is another.
			const DreamCityEditor::Roads::FIndex& Index = Mode->Index();
			const ADreamCityActor* City = Mode->Target();
			const FDreamCityCompileRecord* Last = City ? DreamCityEditor::LastCompile(*City) : nullptr;
			const uint32 Key = HashCombine(GetTypeHash(Index.Text), Last ? GetTypeHash(Last->When.GetTicks()) : 0u);
			if (Key != Built)
			{
				Built = Key;
				Rebuild(Index);
			}
		}

	private:
		FDreamCityRoadsMode* Mode = nullptr;
		TSharedPtr<SVerticalBox> List;
		TSharedPtr<STextComboBox> Classes;
		TArray<TSharedPtr<FString>> ClassNames;
		uint32 Built = 0;

		FText TargetText() const
		{
			const ADreamCityActor* City = Mode->Target();
			const DreamCityEditor::Roads::FIndex& Index = Mode->Index();
			if (!City)
			{
				return LOCTEXT("NoCity", "The level has no Dream City actor.");
			}
			if (!Index.IsValid())
			{
				return FText::Format(LOCTEXT("NotRead", "{0}: {1}"), FText::FromString(City->GetActorLabel()), FText::FromString(Index.Error));
			}
			return FText::Format(LOCTEXT("City", "Moving the roads of {0}, written into {1}"), FText::FromString(City->GetActorLabel()), FText::FromString(Index.File));
		}

		FText StateText(const FDreamCityId& Id) const
		{
			FString Message;
			const FString Code = Mode->StateOf(Id, &Message);
			if (Code == TEXT("DCT5210"))
			{
				return LOCTEXT("StateUnmet", "meets nothing");
			}
			if (Code == TEXT("DCT5211"))
			{
				return LOCTEXT("StateFollows", "follows another");
			}
			if (Code == TEXT("DCT5212"))
			{
				return LOCTEXT("StateRefused", "left out");
			}
			return LOCTEXT("StateApplied", "applied");
		}

		void Rebuild(const DreamCityEditor::Roads::FIndex& Index)
		{
			// The classes a lane can be of.
			const FName Chosen = DreamCityEditor::Roads::LaneClassOf(Index.Definition, Mode->LaneClass);
			ClassNames.Reset();
			TSharedPtr<FString> Selected;
			for (const FDreamCityRoadClass& Class : Index.Definition.Classes)
			{
				ClassNames.Add(MakeShared<FString>(Class.Name.ToString()));
				if (Class.Name == Chosen)
				{
					Selected = ClassNames.Last();
				}
			}
			if (Classes.IsValid())
			{
				Classes->RefreshOptions();
				if (Selected.IsValid())
				{
					Classes->SetSelectedItem(Selected);
				}
			}

			TArray<FRow> Rows;
			for (const FDreamCityJunctionEdit& Edit : Index.Definition.RoadEdits.Junctions)
			{
				Rows.Add({ FString::Printf(TEXT("Junction %s, moved %.1f m"), *Edit.Node.ToString().Right(6), Edit.By.Size() / 100.0), Edit.Node, FString(), Edit.Near });
			}
			for (const FDreamCityRoadEdit& Edit : Index.Definition.RoadEdits.Roads)
			{
				Rows.Add({ Edit.bRemove ? FString::Printf(TEXT("Road %s, taken out"), *Edit.Road.ToString().Right(6))
					: FString::Printf(TEXT("Road %s, bent at %d"), *Edit.Road.ToString().Right(6), Edit.Bends.Num()), Edit.Road, FString(), Edit.Near });
			}
			for (const TPair<FGuid, FString>& Named : Index.Definition.DrawnNames)
			{
				// The streets the edits add, by the identity their name gives them.
				if (Named.Key == DreamCity::Dct::InlineGuid(TEXT("edits/") + Named.Value))
				{
					const FDreamCityId Id = DreamCity::Kept::DrawnId(Named.Key);
					const FDreamCityKeptStreet* Street = Index.Definition.DrawnStreets.FindByPredicate([&Id](const FDreamCityKeptStreet& Each) { return Each.Id == Id; });
					Rows.Add({ FString::Printf(TEXT("Lane %s"), *Named.Value), FDreamCityId(), Named.Value, Street && !Street->Points.IsEmpty() ? Street->Points[0] : FVector2D::ZeroVector });
				}
			}

			List->ClearChildren();
			if (Rows.IsEmpty())
			{
				List->AddSlot().AutoHeight()
				[
					SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(LOCTEXT("None", "None yet."))
				];
				return;
			}
			for (const FRow& Row : Rows)
			{
				List->AddSlot().AutoHeight().Padding(0, 1)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.0f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(Row.Label))
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(6, 0)
					[
						SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground()).Text(Row.Id.IsValid() ? StateText(Row.Id) : LOCTEXT("Added", "added"))
						.ToolTipText_Lambda([this, Id = Row.Id]()
						{
							FString Message;
							Mode->StateOf(Id, &Message);
							return FText::FromString(Message);
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
					[
						SNew(SButton).Text(LOCTEXT("GoTo", "Go To"))
						.OnClicked_Lambda([this, Near = Row.Near]()
						{
							const ADreamCityActor* City = Mode->Target();
							if (GEditor && City)
							{
								const FVector At(Near, City->GetActorLocation().Z);
								GEditor->MoveViewportCamerasToBox(FBox(At - FVector(5000.0), At + FVector(5000.0)), true);
							}
							return FReply::Handled();
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2, 0)
					[
						SNew(SButton).Text(LOCTEXT("TakeOut", "Take Out"))
						.ToolTipText(LOCTEXT("TakeOutTip", "Take the edit out of the city's .dct: the city lays what it moved as its fills lay it"))
						.OnClicked_Lambda([this, Id = Row.Id, Street = Row.Street]()
						{
							if (Id.IsValid())
							{
								Mode->RemoveEdit(Id);
							}
							else
							{
								Mode->RemoveStreet(Street);
							}
							return FReply::Handled();
						})
					]
				];
			}
		}
	};
}

FDreamCityRoadsToolkit::FDreamCityRoadsToolkit(FDreamCityRoadsMode& InMode)
	: Mode(InMode)
{
}

FText FDreamCityRoadsToolkit::GetBaseToolkitName() const
{
	return LOCTEXT("ToolkitName", "Dream City Roads");
}

FName FDreamCityRoadsToolkit::GetToolkitFName() const
{
	return TEXT("DreamCityRoads");
}

FEdMode* FDreamCityRoadsToolkit::GetEditorMode() const
{
	return &Mode;
}

void FDreamCityRoadsToolkit::Init(const TSharedPtr<IToolkitHost>& InitToolkitHost)
{
	Panel = SNew(DreamCityRoadsToolkitPrivate::SRoadsPanel, Mode);
	FModeToolkit::Init(InitToolkitHost);
}

#undef LOCTEXT_NAMESPACE
