// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/SDreamCityKitEditor.h"

#include "ContentBrowserModule.h"
#include "DragAndDrop/AssetDragDropOp.h"
#include "DreamCityDckImport.h"
#include "DreamCityDckPatch.h"
#include "DreamCitySlotRename.h"
#include "DreamCitySourceLinks.h"
#include "EditorModeManager.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/MultiBox/MultiBoxBuilder.h"
#include "HAL/FileManager.h"
#include "IContentBrowserSingleton.h"
#include "KitEditor/DreamCityKitFiles.h"
#include "KitEditor/DreamCityPackActors.h"
#include "KitEditor/SDreamCityKitFitPreview.h"
#include "KitEditor/SDreamCityKitRename.h"
#include "KitEditor/SDreamCityKitViewport.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Styling/AppStyle.h"
#include "Styling/StyleColors.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"

#define LOCTEXT_NAMESPACE "DreamCityKitEditor"

const TCHAR* const SDreamCityKitEditor::Properties[10] =
{
	TEXT("Mesh"), TEXT("Size"), TEXT("Pivot"), TEXT("Forward"), TEXT("Up"), TEXT("Flip"), TEXT("Scalable"), TEXT("Tileable"), TEXT("Mirrorable"), TEXT("Tags"),
};

namespace DreamCityKitEditorPrivate
{
	using FSlotRow = SDreamCityKitEditor::FSlotRow;

	const FName SelectColumn(TEXT("Select"));
	const FName NameColumn(TEXT("Name"));
	const FName RevealColumn(TEXT("Reveal"));
	const FName RemoveColumn(TEXT("Remove"));
	const FName UsedColumn(TEXT("Used"));
	const FName SeverityColumn(TEXT("Severity"));
	const FName CodeColumn(TEXT("Code"));
	const FName WhereColumn(TEXT("Where"));
	const FName MessageColumn(TEXT("Message"));

	constexpr int32 MeshProperty = 0;
	constexpr int32 PropertyCount = UE_ARRAY_COUNT(SDreamCityKitEditor::Properties);

	/** 0 for the name column, 1 + the property's index for a property's. */
	int32 ColumnIndexOf(const FName Column)
	{
		for (int32 Index = 0; Index < PropertyCount; ++Index)
		{
			if (Column == FName(SDreamCityKitEditor::Properties[Index]))
			{
				return Index + 1;
			}
		}
		return 0;
	}

	FString Number(const double Value)
	{
		return FString::SanitizeFloat(Value, 0);
	}

	FString VectorText(const FVector& Value)
	{
		return FString::Printf(TEXT("(%scm, %scm, %scm)"), *Number(Value.X), *Number(Value.Y), *Number(Value.Z));
	}

	/** An axis of the mesh as a .dck writes it: X, -Y and so on. */
	FString AxisText(const FVector& Axis)
	{
		static const TCHAR* const Names[] = { TEXT("X"), TEXT("Y"), TEXT("Z") };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			if (FMath::IsNearlyEqual(FMath::Abs(Axis[Index]), 1.0, 1e-6))
			{
				return Axis[Index] < 0 ? FString(TEXT("-")) + Names[Index] : FString(Names[Index]);
			}
		}
		return VectorText(Axis);
	}

	/** What a slot compiles to, for one of the table's properties. */
	FString CompiledText(const FDreamCityKitSlot& Slot, const int32 Property)
	{
		switch (Property)
		{
		case 0:
			return Slot.Mesh.IsEmpty() ? FString(TEXT("none: a box of its size")) : Slot.Mesh;
		case 1:
			return VectorText(Slot.Size);
		case 2:
			return VectorText(Slot.Pivot);
		case 3:
			return AxisText(Slot.MeshRotation.Inverse().RotateVector(FVector::XAxisVector));
		case 4:
			return AxisText(Slot.MeshRotation.Inverse().RotateVector(FVector::YAxisVector));
		case 5:
			// Flip is folded into Forward, which shows it.
			return FString();
		case 6:
			return Slot.bScalable ? FString(TEXT("true")) : FString();
		case 7:
			return Slot.bTileable ? FString(TEXT("true")) : FString();
		case 8:
			return Slot.bMirrorable ? FString(TEXT("true")) : FString();
		default:
			return Slot.Tags.IsEmpty() ? FString() : FString::Printf(TEXT("(\"%s\")"), *FString::Join(Slot.Tags, TEXT("\", \"")));
		}
	}

	/** The pivots the kit editor sets, with what the menu calls them and says of them. */
	struct FPivotChoice
	{
		EDreamCityPivotAnchor Anchor;
		FText Label;
		FText Tip;
	};

	TArray<FPivotChoice> PivotChoices()
	{
		return {
			{ EDreamCityPivotAnchor::Auto, LOCTEXT("PivotAuto", "From the bounds (auto)"),
				LOCTEXT("PivotAutoTip", "Pivot = auto: the box is the mesh's bounds, wherever the mesh has its origin") },
			{ EDreamCityPivotAnchor::MinCorner, LOCTEXT("PivotCorner", "Minimum corner"),
				LOCTEXT("PivotCornerTip", "The mesh is modelled from the corner of its box: Pivot = (0, 0, 0)") },
			{ EDreamCityPivotAnchor::BottomCenter, LOCTEXT("PivotFoot", "Bottom centre"),
				LOCTEXT("PivotFootTip", "The mesh has its origin at the middle of its foot, as posts and doors are modelled: half along, at the bottom, half out of the face") },
			{ EDreamCityPivotAnchor::Center, LOCTEXT("PivotMiddle", "Centre"),
				LOCTEXT("PivotMiddleTip", "The mesh has its origin at the middle of its box") },
		};
	}

	/**
	 * A mesh as a .dck names it, by its package, from a path as the Content Browser copies it
	 * ("/Script/Engine.StaticMesh'/Game/Kit/SM_Wall.SM_Wall'") or an object path ("/Game/Kit/SM_Wall.SM_Wall").
	 */
	FString MeshPathOf(FString Text)
	{
		int32 First = INDEX_NONE;
		int32 Last = INDEX_NONE;
		if (Text.FindChar(TEXT('\''), First) && Text.FindLastChar(TEXT('\''), Last) && Last > First)
		{
			Text = Text.Mid(First + 1, Last - First - 1);
		}
		int32 Dot = INDEX_NONE;
		if (Text.FindLastChar(TEXT('.'), Dot) && Text.Mid(Dot + 1) == FPackageName::GetShortName(Text.Left(Dot)))
		{
			Text.LeftInline(Dot);
		}
		return Text;
	}

	/** The first static mesh an asset drag carries, as its package; empty for anything else. */
	FString DraggedMesh(const FDragDropEvent& Event)
	{
		if (const TSharedPtr<FAssetDragDropOp> Operation = Event.GetOperationAs<FAssetDragDropOp>())
		{
			for (const FAssetData& Asset : Operation->GetAssets())
			{
				if (Asset.IsInstanceOf<UStaticMesh>())
				{
					return Asset.PackageName.ToString();
				}
			}
		}
		return FString();
	}

	/** A slot's row: its name and properties as editable text; a static mesh dropped on it becomes its Mesh. */
	class SSlotRow final : public SMultiColumnTableRow<TSharedPtr<FSlotRow>>
	{
	public:
		SLATE_BEGIN_ARGS(SSlotRow) {}
			SLATE_ARGUMENT(TSharedPtr<FSlotRow>, Row)
			SLATE_ARGUMENT(TWeakPtr<SDreamCityKitEditor>, Editor)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner)
		{
			Row = InArgs._Row;
			Editor = InArgs._Editor;
			FSuperRowType::Construct(FSuperRowType::FArguments()
				.OnCanAcceptDrop(this, &SSlotRow::CanAcceptDrop)
				.OnAcceptDrop(this, &SSlotRow::AcceptDrop), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			if (Column == SelectColumn)
			{
				// Nothing to edit here: a click selects the row, with Ctrl or Shift several, and a right click opens its menu.
				const TSharedPtr<FSlotRow> Item = Row;
				return SNew(SBox)
					.HAlign(HAlign_Center)
					.VAlign(VAlign_Center)
					.ToolTipText(LOCTEXT("SelectTip", "Click to show the slot in the 3D view; Ctrl or Shift to select several; right-click for what can be done with them"))
					[
						SNew(SImage)
						.Image_Lambda([Item] { return FAppStyle::GetBrush(Item->bHasMesh ? "ClassIcon.StaticMesh" : "ClassIcon.BoxComponent"); })
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					];
			}
			if (Column == RevealColumn)
			{
				return SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.ToolTipText(LOCTEXT("RevealSlotTip", "Open the .dck in VS Code at the slot's line"))
					.VAlign(VAlign_Center)
					.OnClicked_Lambda([this]
					{
						if (const TSharedPtr<SDreamCityKitEditor> Pinned = Editor.Pin())
						{
							Pinned->RevealSlot(Row);
						}
						return FReply::Handled();
					})
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush("Icons.OpenSourceLocation"))
						.ColorAndOpacity(FSlateColor::UseForeground())
					];
			}
			if (Column == UsedColumn)
			{
				const TSharedPtr<FSlotRow> Item = Row;
				return SNew(SBox)
					.Padding(FMargin(4.0f, 1.0f))
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text_Lambda([Item] { return FText::FromString(Item->Used); })
						.ToolTipText_Lambda([Item] { return FText::FromString(Item->Used); })
						.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					];
			}
			if (Column == RemoveColumn)
			{
				return SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "SimpleButton")
					.ToolTipText(LOCTEXT("RemoveSlotTip", "Remove the slot from the file, with its doc comment"))
					.VAlign(VAlign_Center)
					.OnClicked_Lambda([this]
					{
						if (const TSharedPtr<SDreamCityKitEditor> Pinned = Editor.Pin())
						{
							Pinned->RemoveSlot(Row);
						}
						return FReply::Handled();
					})
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush("Icons.Delete"))
						.ColorAndOpacity(FSlateColor::UseForeground())
					];
			}
			const int32 Index = ColumnIndexOf(Column);
			const TSharedPtr<FSlotRow> Item = Row;
			return SNew(SBox)
				.Padding(FMargin(1.0f))
				[
					SNew(SEditableTextBox)
					.Text_Lambda([Item, Index] { return FText::FromString(Index == 0 ? Item->Name : Item->Cells[Index - 1]); })
					.HintText_Lambda([Item, Index] { return Index == 0 ? FText::GetEmpty() : Item->Hints[Index - 1]; })
					.ToolTipText_Lambda([Item, Index] { return Index == 0 ? FText::GetEmpty() : Item->Tips[Index - 1]; })
					.Font(Index == 0 ? FAppStyle::GetFontStyle("NormalFont") : FCoreStyle::GetDefaultFontStyle("Mono", 9))
					.SelectAllTextWhenFocused(true)
					.RevertTextOnEscape(true)
					.OnTextCommitted_Lambda([this, Index](const FText& Text, const ETextCommit::Type How)
					{
						const TSharedPtr<SDreamCityKitEditor> Pinned = Editor.Pin();
						if (Pinned && (How == ETextCommit::OnEnter || How == ETextCommit::OnUserMovedFocus))
						{
							Pinned->CommitCell(Row, Index, Text.ToString());
						}
					})
				];
		}

		virtual FReply OnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override
		{
			// A click into a cell goes to the cell; the row learns of it first, so the slot being edited is the one shown.
			const TSharedPtr<SDreamCityKitEditor> Pinned = Editor.Pin();
			if (Pinned && Event.GetEffectingButton() == EKeys::LeftMouseButton && !Event.IsControlDown() && !Event.IsShiftDown())
			{
				Pinned->FocusRow(Row);
			}
			return FReply::Unhandled();
		}

	private:
		TSharedPtr<FSlotRow> Row;
		TWeakPtr<SDreamCityKitEditor> Editor;

		TOptional<EItemDropZone> CanAcceptDrop(const FDragDropEvent& Event, EItemDropZone, TSharedPtr<FSlotRow>) const
		{
			return DraggedMesh(Event).IsEmpty() ? TOptional<EItemDropZone>() : TOptional<EItemDropZone>(EItemDropZone::OntoItem);
		}

		FReply AcceptDrop(const FDragDropEvent& Event, EItemDropZone, TSharedPtr<FSlotRow> Item)
		{
			const FString Mesh = DraggedMesh(Event);
			const TSharedPtr<SDreamCityKitEditor> Pinned = Editor.Pin();
			if (Mesh.IsEmpty() || !Pinned)
			{
				return FReply::Unhandled();
			}
			Pinned->SetMesh(Item, Mesh);
			return FReply::Handled();
		}
	};

	/** A diagnostic of the chosen file: severity, code, line:column and message. */
	class SDiagnosticRow final : public SMultiColumnTableRow<TSharedPtr<FDreamCityDiagnostic>>
	{
	public:
		SLATE_BEGIN_ARGS(SDiagnosticRow) {}
			SLATE_ARGUMENT(TSharedPtr<FDreamCityDiagnostic>, Diagnostic)
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs, const TSharedRef<STableViewBase>& Owner)
		{
			Diagnostic = InArgs._Diagnostic;
			FSuperRowType::Construct(FSuperRowType::FArguments(), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			if (Column == SeverityColumn)
			{
				const bool bError = Diagnostic->Severity == EDreamCityDiagnosticSeverity::Error;
				const bool bWarning = Diagnostic->Severity == EDreamCityDiagnosticSeverity::Warning;
				return SNew(SBox)
					.Padding(FMargin(4.0f, 1.0f))
					.HAlign(HAlign_Center)
					[
						SNew(SImage)
						.Image(FAppStyle::GetBrush(bError ? "Icons.Error" : bWarning ? "Icons.Warning" : "Icons.Info"))
						.ColorAndOpacity(bError ? FStyleColors::Error : bWarning ? FStyleColors::Warning : FSlateColor::UseForeground())
						.ToolTipText(FText::FromString(FDreamCityDiagnostic::SeverityName(Diagnostic->Severity)))
					];
			}
			FString Text;
			if (Column == CodeColumn)
			{
				Text = Diagnostic->Code;
			}
			else if (Column == WhereColumn)
			{
				Text = Diagnostic->Line > 0 ? FString::Printf(TEXT("%d:%d"), Diagnostic->Line, Diagnostic->Column) : FString();
			}
			else
			{
				Text = Diagnostic->Message;
			}
			return SNew(SBox)
				.Padding(FMargin(4.0f, 1.0f))
				[
					SNew(STextBlock)
					.Text(FText::FromString(Text))
					.ToolTipText(FText::FromString(Diagnostic->ToString()))
				];
		}

	private:
		TSharedPtr<FDreamCityDiagnostic> Diagnostic;
	};
}

void SDreamCityKitEditor::Construct(const FArguments& InArgs)
{
	using namespace DreamCityKitEditorPrivate;
	const FDreamCityPackages Packages = FDreamCityPackages::Default();
	Files = MakeShared<FDreamCityKitFiles>(Packages);
	TArray<FString> Roots;
	for (const TPair<FString, FString>& Root : Packages.Roots)
	{
		Roots.Add(FString::Printf(TEXT("%s (%s)"), *FPaths::ConvertRelativePathToFull(Root.Value), *Root.Key));
	}
	Roots.Sort();
	EmptyText = FText::Format(LOCTEXT("NoFiles", "No .dck files under the package roots:\n{0}"), FText::FromString(FString::Join(Roots, TEXT("\n"))));

	TSharedRef<SHeaderRow> SlotHeader = SNew(SHeaderRow)
		+ SHeaderRow::Column(SelectColumn)
			.DefaultLabel(FText::GetEmpty())
			.FixedWidth(24.0f)
		+ SHeaderRow::Column(NameColumn)
			.DefaultLabel(LOCTEXT("NameColumn", "Name"))
			.DefaultTooltip(LOCTEXT("NameTip", "The slot's name: renaming it renames the kit's category entries and every Kit.<Slot> of the grammars built from the kit, after showing what will change when a grammar names it"))
			.FillWidth(0.15f)
		+ SHeaderRow::Column(Properties[0])
			.DefaultLabel(LOCTEXT("MeshColumn", "Mesh"))
			.DefaultTooltip(LOCTEXT("MeshTip", "The static mesh's path; drop a mesh from the Content Browser on a row to set it"))
			.FillWidth(0.24f)
		+ SHeaderRow::Column(Properties[1])
			.DefaultLabel(LOCTEXT("SizeColumn", "Size"))
			.DefaultTooltip(LOCTEXT("SizeTip", "auto, a length along the face, (x, y) or (x, y, z): along the face, up it and out of it"))
			.FillWidth(0.23f)
		+ SHeaderRow::Column(Properties[2])
			.DefaultLabel(LOCTEXT("PivotColumn", "Pivot"))
			.DefaultTooltip(LOCTEXT("PivotTip", "auto or (x, y, z): where the mesh's origin sits, from the box's minimum corner"))
			.FillWidth(0.21f)
		+ SHeaderRow::Column(Properties[3])
			.DefaultLabel(LOCTEXT("ForwardColumn", "Forward"))
			.DefaultTooltip(LOCTEXT("ForwardTip", "The mesh's axis along the face: X, Y, Z, -X, -Y or -Z"))
			.FillWidth(0.08f)
		+ SHeaderRow::Column(Properties[4])
			.DefaultLabel(LOCTEXT("UpColumn", "Up"))
			.DefaultTooltip(LOCTEXT("UpTip", "The mesh's axis up the face: X, Y, Z, -X, -Y or -Z"))
			.FillWidth(0.08f)
		+ SHeaderRow::Column(Properties[5])
			.DefaultLabel(LOCTEXT("FlipColumn", "Flip"))
			.DefaultTooltip(LOCTEXT("FlipTip", "true turns Forward the other way, as writing the opposite axis does"))
			.FillWidth(0.05f)
		+ SHeaderRow::Column(Properties[6])
			.DefaultLabel(LOCTEXT("ScalableColumn", "Scalable"))
			.DefaultTooltip(LOCTEXT("ScalableSlotTip", "true lets the piece stretch to fill what a fit leaves over: a symbol sized from the slot is Scalable unless its rule says Scalable = false"))
			.FillWidth(0.06f)
		+ SHeaderRow::Column(Properties[7])
			.DefaultLabel(LOCTEXT("TileableColumn", "Tileable"))
			.DefaultTooltip(LOCTEXT("TileableTip", "true says the piece tiles a surface; kept for tools, not read by the grammar"))
			.FillWidth(0.06f)
		+ SHeaderRow::Column(Properties[8])
			.DefaultLabel(LOCTEXT("MirrorableColumn", "Mirrorable"))
			.DefaultTooltip(LOCTEXT("MirrorableTip", "true says the piece may be placed mirrored; kept for tools, not read by the grammar"))
			.FillWidth(0.06f)
		+ SHeaderRow::Column(Properties[9])
			.DefaultLabel(LOCTEXT("TagsColumn", "Tags"))
			.DefaultTooltip(LOCTEXT("TagsTip", "A word or a list of them, as in (\"window\", \"glass\"); kept for tools, not read by the grammar"))
			.FillWidth(0.1f)
		+ SHeaderRow::Column(UsedColumn)
			.DefaultLabel(LOCTEXT("UsedColumn", "Used"))
			.DefaultTooltip(LOCTEXT("UsedTip", "How the slot is used, as its point, react, carry and door blocks say: written in the .dck, shown here"))
			.FillWidth(0.12f)
		+ SHeaderRow::Column(RevealColumn)
			.DefaultLabel(FText::GetEmpty())
			.FixedWidth(28.0f)
		+ SHeaderRow::Column(RemoveColumn)
			.DefaultLabel(FText::GetEmpty())
			.FixedWidth(28.0f);

	TSharedRef<SHeaderRow> DiagnosticHeader = SNew(SHeaderRow)
		+ SHeaderRow::Column(SeverityColumn).DefaultLabel(FText::GetEmpty()).FixedWidth(28.0f)
		+ SHeaderRow::Column(CodeColumn).DefaultLabel(LOCTEXT("CodeColumn", "Code")).FixedWidth(76.0f)
		+ SHeaderRow::Column(WhereColumn).DefaultLabel(LOCTEXT("WhereColumn", "Line:Col")).FixedWidth(64.0f)
		+ SHeaderRow::Column(MessageColumn).DefaultLabel(LOCTEXT("MessageColumn", "Message")).FillWidth(1.0f);

	ChildSlot
	[
		SNew(SSplitter)
		+ SSplitter::Slot()
		.Value(0.22f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(4.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Text(LOCTEXT("FilesTitle", "Kit files"))
						.Font(FAppStyle::GetFontStyle("BoldFont"))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					[
						SNew(SButton)
						.ButtonStyle(FAppStyle::Get(), "SimpleButton")
						.ToolTipText(LOCTEXT("RescanTip", "Look for .dck files under the package roots again"))
						.OnClicked_Lambda([this] { Rescan(); return FReply::Handled(); })
						[
							SNew(SImage)
							.Image(FAppStyle::GetBrush("Icons.Refresh"))
							.ColorAndOpacity(FSlateColor::UseForeground())
						]
					]
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					SAssignNew(Tree, STreeView<TSharedPtr<FTreeItem>>)
					.TreeItemsSource(&TreeItems)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow(this, &SDreamCityKitEditor::MakeTreeRow)
					.OnGetChildren(this, &SDreamCityKitEditor::GetTreeChildren)
					.OnSelectionChanged(this, &SDreamCityKitEditor::OnTreeSelection)
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				[
					SNew(STextBlock)
					.Text_Lambda([this] { return EmptyText; })
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Visibility_Lambda([this] { return TreeItems.IsEmpty() ? EVisibility::Visible : EVisibility::Collapsed; })
				]
			]
		]
		+ SSplitter::Slot()
		.Value(0.78f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.Padding(4.0f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 0.0f, 0.0f, 4.0f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.FillWidth(1.0f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text_Lambda([this] { return KitTitle; })
							.Font(FAppStyle::GetFontStyle("BoldFont"))
						]
						+ SVerticalBox::Slot()
						.AutoHeight()
						[
							SNew(STextBlock)
							.Text_Lambda([this] { return FileTitle; })
							.ToolTipText_Lambda([this] { return FileTitle; })
							.ColorAndOpacity(FSlateColor::UseSubduedForeground())
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonStyle(FAppStyle::Get(), "SimpleButton")
						.ToolTipText_Lambda([this]
						{
							const FString What = Files->UndoName();
							return What.IsEmpty() ? LOCTEXT("NothingToUndo", "Nothing to undo") : FText::Format(LOCTEXT("UndoTip", "Undo {0} (Ctrl+Z)"), FText::FromString(What));
						})
						.IsEnabled_Lambda([this] { return !Files->UndoName().IsEmpty(); })
						.OnClicked_Lambda([this] { Undo(); return FReply::Handled(); })
						[
							SNew(SImage)
							.Image(FAppStyle::GetBrush("GenericCommands.Undo"))
							.ColorAndOpacity(FSlateColor::UseForeground())
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(2.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.ButtonStyle(FAppStyle::Get(), "SimpleButton")
						.ToolTipText_Lambda([this]
						{
							const FString What = Files->RedoName();
							return What.IsEmpty() ? LOCTEXT("NothingToRedo", "Nothing to do again") : FText::Format(LOCTEXT("RedoTip", "Do {0} again (Ctrl+Y)"), FText::FromString(What));
						})
						.IsEnabled_Lambda([this] { return !Files->RedoName().IsEmpty(); })
						.OnClicked_Lambda([this] { Redo(); return FReply::Handled(); })
						[
							SNew(SImage)
							.Image(FAppStyle::GetBrush("GenericCommands.Redo"))
							.ColorAndOpacity(FSlateColor::UseForeground())
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("AddSlot", "Add slot"))
						.ToolTipText(LOCTEXT("AddSlotTip", "Add an empty slot after the kit's last one; name it in its row"))
						.IsEnabled_Lambda([this] { const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile(); return File && File->Outline.Find(SelectedKit) != nullptr; })
						.OnClicked(this, &SDreamCityKitEditor::AddSlot)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("AddFromMeshes", "Add slots from selected meshes"))
						.ToolTipText(LOCTEXT("AddFromMeshesTip", "A slot per static mesh selected in the Content Browser, named after it -- a guess, said so above it -- its size and pivot read from its bounds"))
						.IsEnabled_Lambda([this] { const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile(); return File && File->Outline.Find(SelectedKit) != nullptr; })
						.OnClicked(this, &SDreamCityKitEditor::AddSlotsFromSelectedMeshes)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("SavePack", "Save selection as pack"))
						.ToolTipText(LOCTEXT("SavePackTip", "The static mesh actors selected in the level, as a pack of this kit: each by the slot whose mesh it draws, else by its mesh's path, about the last one selected at their lowest foot. Actors placed from a pack save into that pack again"))
						.IsEnabled_Lambda([this] { const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile(); return File && File->Outline.Find(SelectedKit) != nullptr && SelectedCompiledKit() != nullptr; })
						.OnClicked(this, &SDreamCityKitEditor::SaveSelectionAsPack)
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SComboButton)
						.ToolTipText(LOCTEXT("PlacePackTip", "Place one of the kit's packs in the level at the editor's pivot, its pieces as actors to arrange by hand and save again"))
						.IsEnabled_Lambda([this] { const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile(); const FDreamCityDckOutlineKit* Kit = File ? File->Outline.Find(SelectedKit) : nullptr; return Kit && !Kit->Packs.IsEmpty() && SelectedCompiledKit() != nullptr; })
						.OnGetMenuContent(this, &SDreamCityKitEditor::MakePlacePackMenu)
						.ButtonContent()
						[
							SNew(STextBlock)
							.Text(LOCTEXT("PlacePack", "Place pack"))
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SComboButton)
						.ToolTipText(LOCTEXT("PivotButtonTip", "Set the Pivot of the selected slots -- click a row's icon, with Ctrl or Shift for several -- in one edit of the file"))
						.IsEnabled_Lambda([this] { return SlotList->GetNumItemsSelected() > 0 && SelectedCompiledKit() != nullptr; })
						.OnGetMenuContent(this, &SDreamCityKitEditor::MakePivotMenu)
						.ButtonContent()
						[
							SNew(STextBlock)
							.Text(LOCTEXT("PivotButton", "Pivot"))
						]
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					.Padding(4.0f, 0.0f, 0.0f, 0.0f)
					[
						SNew(SButton)
						.Text(LOCTEXT("OpenFile", "Open file"))
						.ToolTipText(LOCTEXT("OpenFileTip", "Open the .dck file in VS Code, at the kit"))
						.IsEnabled_Lambda([this] { return SelectedKitFile().IsValid(); })
						.OnClicked_Lambda([this]
						{
							const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
							const FDreamCityDckOutlineKit* Kit = File ? File->Outline.Find(SelectedKit) : nullptr;
							OpenFile(Kit ? Kit->Line : 1);
							return FReply::Handled();
						})
					]
				]
				+ SVerticalBox::Slot()
				.FillHeight(1.0f)
				[
					SNew(SSplitter)
					.Orientation(Orient_Horizontal)
					+ SSplitter::Slot()
					.Value(0.6f)
					[
						SNew(SSplitter)
						.Orientation(Orient_Vertical)
						+ SSplitter::Slot()
						.Value(0.5f)
						[
							SAssignNew(SlotList, SListView<TSharedPtr<FSlotRow>>)
							.ListItemsSource(&Rows)
							.SelectionMode(ESelectionMode::Multi)
							.OnGenerateRow(this, &SDreamCityKitEditor::MakeSlotRow)
							.OnSelectionChanged(this, &SDreamCityKitEditor::OnSlotSelection)
							.OnContextMenuOpening(this, &SDreamCityKitEditor::MakeSlotContextMenu)
							.HeaderRow(SlotHeader)
						]
						+ SSplitter::Slot()
						.Value(0.2f)
						[
							SAssignNew(DiagnosticList, SListView<TSharedPtr<FDreamCityDiagnostic>>)
							.ListItemsSource(&Diagnostics)
							.SelectionMode(ESelectionMode::Single)
							.OnGenerateRow(this, &SDreamCityKitEditor::MakeDiagnosticRow)
							.OnMouseButtonDoubleClick(this, &SDreamCityKitEditor::OnDiagnosticOpened)
							.HeaderRow(DiagnosticHeader)
						]
						+ SSplitter::Slot()
						.Value(0.3f)
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							.Padding(0.0f, 4.0f)
							[
								SAssignNew(FitPreview, SDreamCityKitFitPreview)
								.OnEdited_Lambda([this] { SetView(EView::Row); })
							]
						]
					]
					+ SSplitter::Slot()
					.Value(0.4f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot()
						.AutoHeight()
						.Padding(4.0f, 0.0f, 0.0f, 4.0f)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot()
							.FillWidth(1.0f)
							.VAlign(VAlign_Center)
							[
								SNew(STextBlock)
								.Text(LOCTEXT("ViewTitle", "In a face"))
								.Font(FAppStyle::GetFontStyle("BoldFont"))
								.ToolTipText(LOCTEXT("ViewTitleTip", "The chosen slot, or the fit preview's row, in a building's front face as the grammar places it: X along the face, Y up it, Z out of it"))
							]
							+ SHorizontalBox::Slot()
							.AutoWidth()
							[
								SNew(SSegmentedControl<EView>)
								.Value_Lambda([this] { return View; })
								.OnValueChanged_Lambda([this](const EView Value) { SetView(Value); })
								+ SSegmentedControl<EView>::Slot(EView::Slot)
									.Text(LOCTEXT("ViewSlot", "Slot"))
									.ToolTip(LOCTEXT("ViewSlotTip", "The slot last chosen in the table, as the kit places it, with its box, its pivot and its mesh's bounds"))
								+ SSegmentedControl<EView>::Slot(EView::Row)
									.Text(LOCTEXT("ViewRow", "Fit row"))
									.ToolTip(LOCTEXT("ViewRowTip", "The fit preview's row with the kit's meshes, each piece in its cell as the grammar places it"))
							]
						]
						+ SVerticalBox::Slot()
						.FillHeight(1.0f)
						[
							SAssignNew(Viewport, SDreamCityKitViewport)
						]
					]
				]
				+ SVerticalBox::Slot()
				.AutoHeight()
				.Padding(0.0f, 4.0f, 0.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text_Lambda([this] { return Status; })
					.AutoWrapText(true)
					.ColorAndOpacity_Lambda([this] { return bStatusIsError ? FStyleColors::Error : FSlateColor::UseSubduedForeground(); })
				]
			]
		]
	];

	Files->OnChanged.AddSP(this, &SDreamCityKitEditor::OnFilesChanged);
	Rescan();
}

TSharedPtr<FDreamCityKitFile> SDreamCityKitEditor::SelectedKitFile() const
{
	return SelectedFile.IsEmpty() ? nullptr : Files->Find(SelectedFile);
}

const FDreamCityKit* SDreamCityKitEditor::SelectedCompiledKit() const
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	return File ? File->Compiled.Find(SelectedKit) : nullptr;
}

void SDreamCityKitEditor::Rescan()
{
	Files->Scan();
	Files->Watch();
	Refresh();
}

void SDreamCityKitEditor::OnFilesChanged()
{
	SetStatus(TEXT("Read again: a file changed on disk"), false);
	Refresh();
}

void SDreamCityKitEditor::Refresh()
{
	RefreshTree();
	RefreshKit();
}

void SDreamCityKitEditor::RefreshTree()
{
	TreeItems.Reset();
	TSharedPtr<FTreeItem> Selected;
	TSharedPtr<FTreeItem> SelectedFileItem;
	for (const TSharedRef<FDreamCityKitFile>& File : Files->Files())
	{
		const TSharedRef<FTreeItem> Item = MakeShared<FTreeItem>();
		Item->File = File->Path;
		Item->Label = FText::FromString(File->Package + TEXT(".dck"));
		Item->bProblem = !File->ReadError.IsEmpty() || File->Compiled.HasErrors();
		for (const FDreamCityDckOutlineKit& Kit : File->Outline.Kits)
		{
			const TSharedRef<FTreeItem> Child = MakeShared<FTreeItem>();
			Child->File = File->Path;
			Child->Kit = Kit.Name;
			Child->Label = FText::FromString(Kit.Name);
			Item->Children.Add(Child);
			if (File->Path == SelectedFile && Kit.Name.Equals(SelectedKit, ESearchCase::CaseSensitive))
			{
				Selected = Child;
			}
		}
		if (File->Path == SelectedFile)
		{
			SelectedFileItem = Item;
		}
		TreeItems.Add(Item);
	}

	// What was chosen and is still there stays chosen, even when its file no longer parses into the kit; otherwise the
	// first kit there is.
	if (!Selected)
	{
		Selected = SelectedFileItem;
	}
	if (!Selected)
	{
		for (const TSharedPtr<FTreeItem>& Item : TreeItems)
		{
			if (!Item->Children.IsEmpty())
			{
				Selected = Item->Children[0];
				break;
			}
		}
		if (!Selected && !TreeItems.IsEmpty())
		{
			Selected = TreeItems[0];
		}
		SelectedFile = Selected ? Selected->File : FString();
		SelectedKit = Selected ? Selected->Kit : FString();
	}

	TGuardValue<bool> Syncing(bSyncingSelection, true);
	Tree->RequestTreeRefresh();
	for (const TSharedPtr<FTreeItem>& Item : TreeItems)
	{
		Tree->SetItemExpansion(Item, true);
	}
	if (Selected)
	{
		Tree->SetSelection(Selected);
	}
	else
	{
		Tree->ClearSelection();
	}
}

void SDreamCityKitEditor::RefreshKit()
{
	using namespace DreamCityKitEditorPrivate;
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	const FDreamCityDckOutlineKit* Kit = File ? File->Outline.Find(SelectedKit) : nullptr;
	const FDreamCityKit* Compiled = File ? File->Compiled.Find(SelectedKit) : nullptr;

	KitTitle = SelectedKit.IsEmpty() ? LOCTEXT("NoKit", "No kit") : FText::FromString(SelectedKit);
	FileTitle = !File ? FText::GetEmpty() : IFileManager::Get().IsReadOnly(*File->Path)
		? FText::Format(LOCTEXT("ReadOnlyFile", "{0} (read-only)"), FText::FromString(File->Path))
		: FText::FromString(File->Path);

	// Rows are kept by slot name, so a row being edited keeps its widgets when the file is read back.
	TArray<TSharedPtr<FSlotRow>> Next;
	if (Kit)
	{
		for (const FDreamCityDckOutlineSlot& Slot : Kit->Slots)
		{
			const TSharedPtr<FSlotRow>* Known = Rows.FindByPredicate([&Slot](const TSharedPtr<FSlotRow>& Row) { return Row->Name.Equals(Slot.Name, ESearchCase::CaseSensitive); });
			const TSharedPtr<FSlotRow> Row = Known ? *Known : MakeShared<FSlotRow>();
			Row->Name = Slot.Name;
			Row->Cells.SetNum(PropertyCount);
			Row->Written.SetNum(PropertyCount);
			Row->Hints.SetNum(PropertyCount);
			Row->Tips.SetNum(PropertyCount);
			const int32 Built = Compiled ? Compiled->FindSlot(FName(Slot.Name)) : INDEX_NONE;
			Row->bHasMesh = Built != INDEX_NONE && !Compiled->Slots[Built].Mesh.IsEmpty();
			Row->Used = Built != INDEX_NONE ? DreamCity::KitEditor::DescribeUse(Compiled->Slots[Built].Interaction) : FString();
			for (int32 Property = 0; Property < PropertyCount; ++Property)
			{
				const FDreamCityDckOutlineProperty* Written = Slot.Find(Properties[Property]);
				Row->Written[Property] = Written != nullptr;
				Row->Cells[Property] = !Written ? FString() : Property == MeshProperty && Written->bString ? Written->String : Written->Text;
				const FString Value = Built != INDEX_NONE ? CompiledText(Compiled->Slots[Built], Property) : FString();
				Row->Hints[Property] = Written || Value.IsEmpty() ? FText::GetEmpty() : FText::FromString(Value);
				Row->Tips[Property] = Value.IsEmpty() ? FText::GetEmpty() : FText::Format(LOCTEXT("CompilesTo", "Compiles to {0}"), FText::FromString(Value));
			}
			Next.Add(Row);
		}
	}
	Rows = MoveTemp(Next);
	SlotList->RequestListRefresh();
	FitPreview->SetKit(Compiled);
	UpdateViewport();

	Diagnostics.Reset();
	if (File && !File->ReadError.IsEmpty())
	{
		const TSharedRef<FDreamCityDiagnostic> Unreadable = MakeShared<FDreamCityDiagnostic>();
		Unreadable->Message = File->ReadError;
		Diagnostics.Add(Unreadable);
	}
	if (File)
	{
		for (const FDreamCityDiagnostic& Diagnostic : File->Compiled.Diagnostics)
		{
			Diagnostics.Add(MakeShared<FDreamCityDiagnostic>(Diagnostic));
		}
	}
	DiagnosticList->RequestListRefresh();
}

bool SDreamCityKitEditor::Write(FDreamCityKitFile& File, const FDreamCityDckEdit& Edit, const FString& Done)
{
	if (!Edit.Succeeded())
	{
		SetStatus(Edit.Error, true);
		return false;
	}
	if (Edit.Text.Equals(File.Text, ESearchCase::CaseSensitive))
	{
		return true;
	}
	FString Error;
	Files->BeginStep(Done);
	const bool bWritten = Files->Write(File, Edit.Text, Error);
	Files->EndStep();
	if (!bWritten)
	{
		SetStatus(Error, true);
		return false;
	}
	SetStatus(FString::Printf(TEXT("%s: %s"), *FPaths::GetCleanFilename(File.Path), *Done), false);
	return true;
}

void SDreamCityKitEditor::Undo()
{
	FString What;
	FString Error;
	if (!Files->Undo(What, Error))
	{
		SetStatus(Error, true);
		return;
	}
	Refresh();
	SetStatus(FString::Printf(TEXT("Undid %s"), *What), false);
}

void SDreamCityKitEditor::Redo()
{
	FString What;
	FString Error;
	if (!Files->Redo(What, Error))
	{
		SetStatus(Error, true);
		return;
	}
	Refresh();
	SetStatus(FString::Printf(TEXT("Did %s again"), *What), false);
}

FReply SDreamCityKitEditor::OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	// What a cell being typed in did not take: the tab's own undo.
	const FModifierKeysState& Keys = Event.GetModifierKeys();
	if (Keys.IsControlDown() && !Keys.IsAltDown())
	{
		if (Event.GetKey() == EKeys::Z && !Keys.IsShiftDown())
		{
			Undo();
			return FReply::Handled();
		}
		if (Event.GetKey() == EKeys::Y || (Event.GetKey() == EKeys::Z && Keys.IsShiftDown()))
		{
			Redo();
			return FReply::Handled();
		}
	}
	return SCompoundWidget::OnKeyDown(Geometry, Event);
}

void SDreamCityKitEditor::SetStatus(const FString& Message, const bool bError)
{
	Status = FText::FromString(Message);
	bStatusIsError = bError;
}

void SDreamCityKitEditor::CommitCell(const TSharedPtr<FSlotRow>& Row, const int32 Column, const FString& Text)
{
	using namespace DreamCityKitEditorPrivate;
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	if (!Row || !File)
	{
		return;
	}
	const FString Value = Text.TrimStartAndEnd();
	if (Column == 0)
	{
		if (Value.Equals(Row->Name, ESearchCase::CaseSensitive))
		{
			return;
		}
		RenameSlot(Row, Value, false);
		return;
	}

	const int32 Property = Column - 1;
	if (!Row->Cells.IsValidIndex(Property) || Value.Equals(Row->Cells[Property], ESearchCase::CaseSensitive))
	{
		return;
	}
	const TCHAR* const Name = Properties[Property];
	if (Value.IsEmpty())
	{
		Write(*File, DreamCity::Dck::RemoveProperty(File->Text, SelectedKit, Row->Name, Name), FString::Printf(TEXT("removed %s's %s"), *Row->Name, Name));
	}
	else
	{
		// A mesh is given as its path; a value already quoted is taken as written.
		const FString Written = Property == MeshProperty && !Value.StartsWith(TEXT("\"")) ? DreamCity::Dck::Quote(MeshPathOf(Value)) : Value;
		Write(*File, DreamCity::Dck::SetProperty(File->Text, SelectedKit, Row->Name, Name, Written), FString::Printf(TEXT("set %s's %s to %s"), *Row->Name, Name, *Written));
	}
	Refresh();
}

void SDreamCityKitEditor::SetMesh(const TSharedPtr<FSlotRow>& Row, const FString& MeshPath)
{
	CommitCell(Row, 1 + DreamCityKitEditorPrivate::MeshProperty, MeshPath);
}

void SDreamCityKitEditor::RemoveSlot(const TSharedPtr<FSlotRow>& Row)
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	if (Row && File)
	{
		Write(*File, DreamCity::Dck::RemoveSlot(File->Text, SelectedKit, Row->Name), FString::Printf(TEXT("removed slot %s"), *Row->Name));
		Refresh();
	}
}

FReply SDreamCityKitEditor::AddSlot()
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	const FDreamCityDckOutlineKit* Kit = File ? File->Outline.Find(SelectedKit) : nullptr;
	if (!Kit)
	{
		return FReply::Handled();
	}
	FString Name = TEXT("Slot");
	for (int32 Suffix = 2; Kit->Find(Name) || Kit->Categories.Contains(Name); ++Suffix)
	{
		Name = FString::Printf(TEXT("Slot%d"), Suffix);
	}
	Write(*File, DreamCity::Dck::AddSlot(File->Text, SelectedKit, Name, {}), FString::Printf(TEXT("added slot %s"), *Name));
	Refresh();
	return FReply::Handled();
}

FReply SDreamCityKitEditor::AddSlotsFromSelectedMeshes()
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	const FDreamCityDckOutlineKit* Kit = File ? File->Outline.Find(SelectedKit) : nullptr;
	if (!Kit)
	{
		return FReply::Handled();
	}
	TArray<FAssetData> Selected;
	FModuleManager::LoadModuleChecked<FContentBrowserModule>(TEXT("ContentBrowser")).Get().GetSelectedAssets(Selected);
	TArray<FString> Meshes;
	for (const FAssetData& Asset : Selected)
	{
		if (Asset.IsInstanceOf<UStaticMesh>())
		{
			Meshes.AddUnique(Asset.PackageName.ToString());
		}
	}
	if (Meshes.IsEmpty())
	{
		SetStatus(TEXT("Select static meshes in the Content Browser first"), true);
		return FReply::Handled();
	}

	// Every slot added to the text in turn, then written once.
	TArray<FString> Taken = Kit->Categories;
	for (const FDreamCityDckOutlineSlot& Slot : Kit->Slots)
	{
		Taken.Add(Slot.Name);
	}
	const TArray<FString> Names = DreamCity::Dck::GuessSlotNames(Meshes, Taken);
	FDreamCityDckEdit Edit;
	Edit.Text = File->Text;
	for (int32 Index = 0; Index < Meshes.Num() && Edit.Succeeded(); ++Index)
	{
		const FDreamCityDckProperty Slot[] =
		{
			{ TEXT("Mesh"), DreamCity::Dck::Quote(Meshes[Index]) },
			{ TEXT("Size"), TEXT("auto") },
			{ TEXT("Pivot"), TEXT("auto") },
		};
		Edit = DreamCity::Dck::AddSlot(Edit.Text, SelectedKit, Names[Index], Slot, TEXT("guessed"));
	}
	Write(*File, Edit, FString::Printf(TEXT("added %s"), *FString::Join(Names, TEXT(", "))));
	Refresh();
	return FReply::Handled();
}

FReply SDreamCityKitEditor::SaveSelectionAsPack()
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	const FDreamCityKit* Compiled = SelectedCompiledKit();
	if (!File || !Compiled || !File->Outline.Find(SelectedKit) || !GEditor)
	{
		return FReply::Handled();
	}
	// In the order they were selected: the last is the pivot.
	TArray<AStaticMeshActor*> Selected;
	GEditor->GetSelectedActors()->GetSelectedObjects<AStaticMeshActor>(Selected);
	if (Selected.IsEmpty())
	{
		SetStatus(TEXT("Select static mesh actors in the level first"), true);
		return FReply::Handled();
	}
	// The pack they were placed as, when they all were, of this kit.
	FString Name;
	for (const AStaticMeshActor* Actor : Selected)
	{
		FString Kit;
		FString Pack;
		if (!DreamCityEditor::Packs::PackOf(*Actor, Kit, Pack) || !Kit.Equals(SelectedKit, ESearchCase::IgnoreCase) || (!Name.IsEmpty() && Name != Pack))
		{
			Name.Reset();
			break;
		}
		Name = Pack;
	}
	if (Name.IsEmpty())
	{
		Name = AskPackName(TEXT("Pack"));
		if (Name.IsEmpty())
		{
			SetStatus(TEXT("No pack written: no name was given"), false);
			return FReply::Handled();
		}
	}
	const TArray<const AStaticMeshActor*> Actors(Selected);
	const FVector Origin = DreamCityEditor::Packs::OriginOf(Actors);
	const TArray<FDreamCityKitPackMember> Members = DreamCityEditor::Packs::PiecesOf(Actors, *Compiled, Origin);
	// A pack written over keeps its tags.
	TArray<FString> Tags;
	const int32 Existing = Compiled->FindSlot(FName(Name));
	if (Existing != INDEX_NONE && Compiled->Slots[Existing].IsPack())
	{
		Tags = Compiled->Slots[Existing].Tags;
	}
	const FDreamCityDckEdit Edit = DreamCity::Dck::SetPack(File->Text, SelectedKit, Name, Tags, Members);
	if (Write(*File, Edit, FString::Printf(TEXT("saved pack %s, %d pieces"), *Name, Members.Num())))
	{
		const FName PackTag = DreamCityEditor::Packs::TagOf(SelectedKit, Name);
		for (AStaticMeshActor* Actor : Selected)
		{
			Actor->Modify();
			Actor->Tags.AddUnique(PackTag);
		}
	}
	Refresh();
	return FReply::Handled();
}

TSharedRef<SWidget> SDreamCityKitEditor::MakePlacePackMenu()
{
	FMenuBuilder Menu(true, nullptr);
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	const FDreamCityDckOutlineKit* Kit = File ? File->Outline.Find(SelectedKit) : nullptr;
	for (const FString& Pack : Kit ? Kit->Packs : TArray<FString>())
	{
		Menu.AddMenuEntry(FText::FromString(Pack), FText::Format(LOCTEXT("PlaceOnePackTip", "Place {0} at the editor's pivot"), FText::FromString(Pack)), FSlateIcon(),
			FUIAction(FExecuteAction::CreateLambda([this, Pack] { PlacePack(Pack); })));
	}
	return Menu.MakeWidget();
}

void SDreamCityKitEditor::PlacePack(const FString& Pack)
{
	const FDreamCityKit* Compiled = SelectedCompiledKit();
	const int32 Index = Compiled ? Compiled->FindSlot(FName(Pack)) : INDEX_NONE;
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (Index == INDEX_NONE || !Compiled->Slots[Index].IsPack() || !World)
	{
		SetStatus(FString::Printf(TEXT("%s is no pack of the kit as it compiles now"), *Pack), true);
		return;
	}
	const TArray<AStaticMeshActor*> Placed = DreamCityEditor::Packs::Spawn(*World, *Compiled, SelectedKit, Compiled->Slots[Index], GLevelEditorModeTools().PivotLocation);
	GEditor->SelectNone(false, true);
	for (AStaticMeshActor* Actor : Placed)
	{
		GEditor->SelectActor(Actor, true, false);
	}
	GEditor->NoteSelectionChange();
	SetStatus(FString::Printf(TEXT("placed %s, %d of its %d pieces"), *Pack, Placed.Num(), Compiled->Slots[Index].Members.Num()), Placed.Num() != Compiled->Slots[Index].Members.Num());
}

FString SDreamCityKitEditor::AskPackName(const FString& Suggested)
{
	FString Name;
	TSharedPtr<SEditableTextBox> Box;
	const TSharedRef<SWindow> Window = SNew(SWindow)
		.Title(LOCTEXT("PackNameTitle", "Save selection as pack"))
		.ClientSize(FVector2D(360.0, 80.0))
		.SupportsMinimize(false)
		.SupportsMaximize(false);
	Window->SetContent(SNew(SBox)
		.Padding(8.0f)
		[
			SAssignNew(Box, SEditableTextBox)
			.Text(FText::FromString(Suggested))
			.HintText(LOCTEXT("PackNameHint", "the pack's name: a letter, then letters, digits and _"))
			.OnTextCommitted_Lambda([&Name, &Window](const FText& Text, const ETextCommit::Type How)
			{
				if (How == ETextCommit::OnEnter)
				{
					Name = Text.ToString().TrimStartAndEnd();
				}
				Window->RequestDestroyWindow();
			})
		]);
	FSlateApplication::Get().AddModalWindow(Window, SharedThis(this));
	return DreamCity::Dck::IsName(Name) ? Name : FString();
}

void SDreamCityKitEditor::OpenFile(const int32 Line, const int32 Column) const
{
	if (const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile())
	{
		DreamCityEditor::OpenSource(File->Path, FMath::Max(Line, 1), Column);
	}
}

TSharedRef<ITableRow> SDreamCityKitEditor::MakeTreeRow(TSharedPtr<FTreeItem> Item, const TSharedRef<STableViewBase>& Owner)
{
	const bool bKit = !Item->Kit.IsEmpty();
	return SNew(STableRow<TSharedPtr<FTreeItem>>, Owner)
		.ToolTipText(FText::FromString(Item->File))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 1.0f, 4.0f, 1.0f)
			[
				SNew(SImage)
				.Image(FAppStyle::GetBrush(bKit ? "ClassIcon.StaticMesh" : "Icons.Edit"))
				.ColorAndOpacity(FSlateColor::UseForeground())
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Item->Label)
				.ColorAndOpacity(Item->bProblem ? FStyleColors::Error : FSlateColor::UseForeground())
			]
		];
}

void SDreamCityKitEditor::GetTreeChildren(TSharedPtr<FTreeItem> Item, TArray<TSharedPtr<FTreeItem>>& OutChildren)
{
	OutChildren = Item->Children;
}

void SDreamCityKitEditor::OnTreeSelection(TSharedPtr<FTreeItem> Item, ESelectInfo::Type How)
{
	if (bSyncingSelection || !Item)
	{
		return;
	}
	const FString Kit = !Item->Kit.IsEmpty() ? Item->Kit : !Item->Children.IsEmpty() ? Item->Children[0]->Kit : FString();
	if (Item->File != SelectedFile || !Kit.Equals(SelectedKit, ESearchCase::CaseSensitive))
	{
		// Another kit's slots: none of them is chosen yet.
		ShownSlot.Reset();
		SlotList->ClearSelection();
	}
	SelectedFile = Item->File;
	SelectedKit = Kit;
	SetStatus(FString(), false);
	RefreshKit();
}

TSharedRef<ITableRow> SDreamCityKitEditor::MakeSlotRow(TSharedPtr<FSlotRow> Row, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(DreamCityKitEditorPrivate::SSlotRow, Owner)
		.Row(Row)
		.Editor(SharedThis(this));
}

TSharedRef<ITableRow> SDreamCityKitEditor::MakeDiagnosticRow(TSharedPtr<FDreamCityDiagnostic> Diagnostic, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(DreamCityKitEditorPrivate::SDiagnosticRow, Owner)
		.Diagnostic(Diagnostic);
}

void SDreamCityKitEditor::OnDiagnosticOpened(TSharedPtr<FDreamCityDiagnostic> Diagnostic)
{
	if (Diagnostic)
	{
		OpenFile(Diagnostic->Line, Diagnostic->Column);
	}
}

void SDreamCityKitEditor::FocusRow(const TSharedPtr<FSlotRow>& Row)
{
	if (!Row)
	{
		return;
	}
	if (!SlotList->IsItemSelected(Row))
	{
		SlotList->SetSelection(Row, ESelectInfo::OnMouseClick);
		return;
	}
	// Among the rows selected: they stay selected, for what is done to all of them.
	ShownSlot = Row->Name;
	SetView(EView::Slot);
}

void SDreamCityKitEditor::OnSlotSelection(TSharedPtr<FSlotRow> Row, const ESelectInfo::Type How)
{
	// A selection the list makes itself -- rows that went when the file was read again -- chooses nothing.
	if (How != ESelectInfo::Direct && Row && SlotList->IsItemSelected(Row))
	{
		ShownSlot = Row->Name;
		SetView(EView::Slot);
	}
}

void SDreamCityKitEditor::RevealSlot(const TSharedPtr<FSlotRow>& Row) const
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	const FDreamCityDckOutlineKit* Kit = File ? File->Outline.Find(SelectedKit) : nullptr;
	const FDreamCityDckOutlineSlot* Slot = Kit && Row ? Kit->Find(Row->Name) : nullptr;
	if (File)
	{
		DreamCityEditor::OpenSource(File->Path, Slot ? Slot->Line : Kit ? Kit->Line : 1, Slot ? Slot->Column : 0);
	}
}

void SDreamCityKitEditor::SetView(const EView NewView)
{
	View = NewView;
	UpdateViewport();
}

void SDreamCityKitEditor::UpdateViewport()
{
	if (!Viewport)
	{
		return;
	}
	const FDreamCityKit* Kit = SelectedCompiledKit();
	if (!Kit)
	{
		Viewport->ShowNothing(SelectedKit.IsEmpty() ? LOCTEXT("ViewNoKit", "No kit is chosen") : LOCTEXT("ViewNoCompile", "The kit does not compile: its diagnostics say why"));
		return;
	}
	if (View == EView::Row)
	{
		if (const FDreamCityKitFit* Fit = FitPreview->GetFit())
		{
			Viewport->ShowRow(*Kit, *Fit, FitPreview->GetRow());
		}
		else
		{
			Viewport->ShowNothing(FitPreview->GetStatus());
		}
		return;
	}
	if (ShownSlot.IsEmpty() || Kit->FindSlot(FName(ShownSlot)) == INDEX_NONE)
	{
		Viewport->ShowNothing(LOCTEXT("ViewChooseSlot", "Click a slot's row to see it as the kit places it"));
		return;
	}
	Viewport->ShowSlot(*Kit, FName(ShownSlot));
}

TArray<FString> SDreamCityKitEditor::SelectedSlots() const
{
	TArray<FString> Names;
	for (const TSharedPtr<FSlotRow>& Row : Rows)
	{
		if (SlotList->IsItemSelected(Row))
		{
			Names.Add(Row->Name);
		}
	}
	return Names;
}

void SDreamCityKitEditor::SetPivots(const EDreamCityPivotAnchor Anchor)
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	const FDreamCityKit* Kit = SelectedCompiledKit();
	const TArray<FString> Slots = SelectedSlots();
	if (!File || !Kit || Slots.IsEmpty())
	{
		SetStatus(TEXT("Select the slots to set the pivot of first: click their rows' icons, with Ctrl or Shift for several"), true);
		return;
	}
	const TCHAR* const Words = Anchor == EDreamCityPivotAnchor::Auto ? TEXT("auto")
		: Anchor == EDreamCityPivotAnchor::MinCorner ? TEXT("the minimum corner")
		: Anchor == EDreamCityPivotAnchor::BottomCenter ? TEXT("the middle of the foot") : TEXT("the middle");
	Write(*File, DreamCity::Dck::SetPivots(File->Text, *Kit, Slots, Anchor), FString::Printf(TEXT("set the pivot of %s to %s"), *FString::Join(Slots, TEXT(", ")), Words));
	Refresh();
}

TSharedRef<SWidget> SDreamCityKitEditor::MakePivotMenu()
{
	using namespace DreamCityKitEditorPrivate;
	const int32 Count = SelectedSlots().Num();
	FMenuBuilder Menu(true, nullptr);
	Menu.BeginSection(NAME_None, FText::Format(LOCTEXT("PivotSection", "Pivot of {0} {0}|plural(one=slot,other=slots), from the box each compiles to"), FText::AsNumber(Count)));
	for (const FPivotChoice& Choice : PivotChoices())
	{
		Menu.AddMenuEntry(Choice.Label, Choice.Tip, FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SDreamCityKitEditor::SetPivots, Choice.Anchor)));
	}
	Menu.EndSection();
	return Menu.MakeWidget();
}

TSharedPtr<SWidget> SDreamCityKitEditor::MakeSlotContextMenu()
{
	using namespace DreamCityKitEditorPrivate;
	TArray<TSharedPtr<FSlotRow>> Selected;
	SlotList->GetSelectedItems(Selected);
	if (Selected.IsEmpty())
	{
		return nullptr;
	}
	// The slot shown, when it is among those selected; otherwise the first.
	const TSharedPtr<FSlotRow>* Shown = Selected.FindByPredicate([this](const TSharedPtr<FSlotRow>& Row) { return Row->Name.Equals(ShownSlot, ESearchCase::CaseSensitive); });
	const TSharedPtr<FSlotRow> First = Shown ? *Shown : Selected[0];
	FMenuBuilder Menu(true, nullptr);
	Menu.BeginSection(NAME_None, FText::FromString(First->Name));
	Menu.AddMenuEntry(LOCTEXT("MenuReveal", "Open in VS Code"), LOCTEXT("MenuRevealTip", "Open the .dck in VS Code at the slot's line"),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.OpenSourceLocation"), FUIAction(FExecuteAction::CreateLambda([this, First] { RevealSlot(First); })));
	Menu.AddMenuEntry(LOCTEXT("MenuRename", "Rename everywhere..."),
		LOCTEXT("MenuRenameTip", "Rename the slot in the kit, its categories and every grammar built from the kit, after showing what will change"),
		FSlateIcon(FAppStyle::GetAppStyleSetName(), "Icons.Edit"),
		FUIAction(FExecuteAction::CreateLambda([this, First] { RenameEverywhere(First); }), FCanExecuteAction::CreateLambda([Count = Selected.Num()] { return Count == 1; })));
	Menu.EndSection();
	Menu.BeginSection(NAME_None, FText::Format(LOCTEXT("MenuPivotSection", "Pivot of {0} {0}|plural(one=slot,other=slots)"), FText::AsNumber(Selected.Num())));
	for (const FPivotChoice& Choice : PivotChoices())
	{
		Menu.AddMenuEntry(Choice.Label, Choice.Tip, FSlateIcon(), FUIAction(FExecuteAction::CreateSP(this, &SDreamCityKitEditor::SetPivots, Choice.Anchor),
			FCanExecuteAction::CreateLambda([this] { return SelectedCompiledKit() != nullptr; })));
	}
	Menu.EndSection();
	return Menu.MakeWidget();
}

void SDreamCityKitEditor::RenameEverywhere(const TSharedPtr<FSlotRow>& Row)
{
	if (Row)
	{
		RenameSlot(Row, Row->Name, true);
	}
}

TArray<SDreamCityKitEditor::FGrammarText> SDreamCityKitEditor::ReadGrammars() const
{
	TArray<FGrammarText> Out;
	for (const FString& Path : Files->GrammarFiles())
	{
		FGrammarText Grammar;
		Grammar.Path = Path;
		if (FDreamCityKitFiles::ReadText(Path, Grammar.Text, Grammar.Encoding))
		{
			Out.Add(MoveTemp(Grammar));
		}
	}
	return Out;
}

void SDreamCityKitEditor::RenameSlot(const TSharedPtr<FSlotRow>& Row, const FString& NewName, const bool bAsk)
{
	const TSharedPtr<FDreamCityKitFile> File = SelectedKitFile();
	if (!Row || !File)
	{
		return;
	}
	const TArray<FGrammarText> Grammars = ReadGrammars();
	TArray<FDreamCitySourceFile> Sources;
	for (const FGrammarText& Grammar : Grammars)
	{
		Sources.Add(FDreamCitySourceFile{ Grammar.Path, Grammar.Text });
	}
	const FDreamCitySourceFile KitSource{ File->Path, File->Text };
	FString Name = NewName.TrimStartAndEnd();
	FDreamCitySlotRename Rename = DreamCity::Dck::RenameSlotEverywhere(KitSource, SelectedKit, Row->Name, Name, Sources);

	// What only the kit says is renamed at once, as the cell was edited; what grammars say is shown first.
	if (bAsk || (Rename.Succeeded() && Rename.Files.Num() > 1))
	{
		const TSharedRef<SWindow> Window = SNew(SWindow)
			.Title(FText::Format(LOCTEXT("RenameTitle", "Rename slot {0}"), FText::FromString(Row->Name)))
			.ClientSize(FVector2D(720.0, 440.0))
			.SupportsMinimize(false)
			.SupportsMaximize(false);
		const FDreamCityPackages Packages = FDreamCityPackages::Default();
		TSharedPtr<SDreamCityKitRename> Dialog;
		Window->SetContent(SAssignNew(Dialog, SDreamCityKitRename)
			.KitFile(KitSource)
			.Kit(SelectedKit)
			.SlotName(Row->Name)
			.NewName(Name)
			.Grammars(Sources)
			.DisplayName([Packages](const FString& Path) { return Packages.PackageOf(Path); })
			.Window(Window));
		FSlateApplication::Get().AddModalWindow(Window, SharedThis(this));
		if (!Dialog->IsConfirmed())
		{
			SetStatus(FString::Printf(TEXT("%s keeps its name"), *Row->Name), false);
			Refresh();
			return;
		}
		Rename = Dialog->GetRename();
		Name = Dialog->GetName().TrimStartAndEnd();
	}
	if (!Rename.Succeeded())
	{
		SetStatus(Rename.Error, true);
	}
	else if (!Rename.Files.IsEmpty())
	{
		ApplyRename(*File, KitSource.Text, Rename, Grammars, Row, Name);
	}
	Refresh();
}

void SDreamCityKitEditor::ApplyRename(FDreamCityKitFile& File, const FString& KitText, const FDreamCitySlotRename& Rename, const TArray<FGrammarText>& Grammars,
	const TSharedPtr<FSlotRow>& Row, const FString& NewName)
{
	if (!File.Text.Equals(KitText, ESearchCase::CaseSensitive))
	{
		SetStatus(FString::Printf(TEXT("%s changed while the rename was shown; nothing was renamed, rename it again"), *FPaths::GetCleanFilename(File.Path)), true);
		return;
	}

	// Every grammar file to write is checked before anything is written, so a rename refused leaves every file as it was.
	TArray<const FGrammarText*> Targets;
	for (int32 Index = 1; Index < Rename.Files.Num(); ++Index)
	{
		const FDreamCityRenamedFile& Renamed = Rename.Files[Index];
		const FString Name = FPaths::GetCleanFilename(Renamed.Path);
		const FGrammarText* Grammar = Grammars.FindByPredicate([&Renamed](const FGrammarText& Each) { return Each.Path == Renamed.Path; });
		FString OnDisk;
		EDreamCityKitFileEncoding Encoding = EDreamCityKitFileEncoding::Utf8;
		if (!Grammar || !FDreamCityKitFiles::ReadText(Renamed.Path, OnDisk, Encoding) || !OnDisk.Equals(Grammar->Text, ESearchCase::CaseSensitive))
		{
			SetStatus(FString::Printf(TEXT("%s changed on disk since the rename was worked out; nothing was renamed, rename it again"), *Name), true);
			return;
		}
		if (IFileManager::Get().IsReadOnly(*Renamed.Path))
		{
			SetStatus(FString::Printf(TEXT("%s is read-only: check it out or make it writable, then rename again; nothing was renamed"), *Name), true);
			return;
		}
		Targets.Add(Grammar);
	}

	// The kit and its grammars written as one edit, undone and done again as one.
	const FString OldName = Row->Name;
	FDreamCityDckEdit Edit;
	Edit.Text = Rename.Files[0].Text;
	const FString Done = FString::Printf(TEXT("renamed %s to %s"), *OldName, *NewName);
	Files->BeginStep(Done);
	ON_SCOPE_EXIT
	{
		Files->EndStep();
	};
	if (!Write(File, Edit, Done))
	{
		return;
	}
	Row->Name = NewName;
	if (ShownSlot.Equals(OldName, ESearchCase::IgnoreCase))
	{
		ShownSlot = NewName;
	}

	int32 Written = 0;
	int32 Names = 0;
	TArray<FString> Failed;
	for (int32 Index = 1; Index < Rename.Files.Num(); ++Index)
	{
		const FDreamCityRenamedFile& Renamed = Rename.Files[Index];
		if (Files->WriteSource(Renamed.Path, Targets[Index - 1]->Text, Renamed.Text, Targets[Index - 1]->Encoding))
		{
			++Written;
			Names += Renamed.Names.Num();
		}
		else
		{
			Failed.Add(FPaths::GetCleanFilename(Renamed.Path));
		}
	}
	FString Said = FString::Printf(TEXT("Renamed %s to %s in %s"), *OldName, *NewName, *FPaths::GetCleanFilename(File.Path));
	if (Written > 0)
	{
		Said += FString::Printf(TEXT(", and %d %s in %d grammar %s"), Names, Names == 1 ? TEXT("reference") : TEXT("references"), Written, Written == 1 ? TEXT("file") : TEXT("files"));
	}
	if (!Failed.IsEmpty())
	{
		Said += FString::Printf(TEXT("; %s could not be written, and still %s Kit.%s"), *FString::Join(Failed, TEXT(", ")), Failed.Num() == 1 ? TEXT("names") : TEXT("name"), *OldName);
	}
	SetStatus(Said, !Failed.IsEmpty());
}

#undef LOCTEXT_NAMESPACE
