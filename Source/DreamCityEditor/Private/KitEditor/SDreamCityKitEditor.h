// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STreeView.h"

class FDreamCityKitFiles;
class SDreamCityKitFitPreview;
struct FDreamCityDckEdit;
struct FDreamCityKitFile;

/**
 * The kit editor: the .dck files under the package roots and their kits on the left; the chosen kit's slots in a table
 * on the right, the file's diagnostics under it. Committing a cell is a field-level edit of the file's text, written at
 * once and read back, so the table never holds anything the file does not say.
 */
class SDreamCityKitEditor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDreamCityKitEditor) {}
	SLATE_END_ARGS()

	/** A file, or one of its kits. */
	struct FTreeItem
	{
		FString File;
		/** Empty for the file itself. */
		FString Kit;
		FText Label;
		bool bProblem = false;
		TArray<TSharedPtr<FTreeItem>> Children;
	};

	/** One slot of the chosen kit as its file writes it. */
	struct FSlotRow
	{
		FString Name;
		/** Per property column: the value as written (a mesh's path without its quotes), or empty when it is not. */
		TArray<FString> Cells;
		TArray<bool> Written;
		/** Per property column: what the slot compiles to, shown greyed in an empty cell and as the cell's tooltip. */
		TArray<FText> Hints;
		TArray<FText> Tips;
	};

	/** The properties of the table's columns after the name, in order. */
	static const TCHAR* const Properties[5];

	void Construct(const FArguments& InArgs);

	/** A cell committed: column 0 renames the slot; the others set a property, or remove it when left empty. */
	void CommitCell(const TSharedPtr<FSlotRow>& Row, int32 Column, const FString& Text);

	/** A static mesh dropped on a slot's row. */
	void SetMesh(const TSharedPtr<FSlotRow>& Row, const FString& MeshPath);

	void RemoveSlot(const TSharedPtr<FSlotRow>& Row);

	/** Opens the slot's line of the .dck in VS Code. */
	void RevealSlot(const TSharedPtr<FSlotRow>& Row) const;

private:
	TSharedPtr<FDreamCityKitFiles> Files;

	/** What is chosen, by name: the file's path and the kit's package. */
	FString SelectedFile;
	FString SelectedKit;

	FText Status;
	bool bStatusIsError = false;
	bool bSyncingSelection = false;

	/** The header over the table, and what the file list says when there is nothing in it. */
	FText KitTitle;
	FText FileTitle;
	FText EmptyText;

	TArray<TSharedPtr<FTreeItem>> TreeItems;
	TSharedPtr<STreeView<TSharedPtr<FTreeItem>>> Tree;
	TArray<TSharedPtr<FSlotRow>> Rows;
	TSharedPtr<SListView<TSharedPtr<FSlotRow>>> SlotList;
	TArray<TSharedPtr<FDreamCityDiagnostic>> Diagnostics;
	TSharedPtr<SListView<TSharedPtr<FDreamCityDiagnostic>>> DiagnosticList;
	TSharedPtr<SDreamCityKitFitPreview> FitPreview;

	TSharedPtr<FDreamCityKitFile> SelectedKitFile() const;

	/** Reads the roots again, then shows what they hold. */
	void Rescan();

	/** Files changed on disk by something else: shows them as they are now. */
	void OnFilesChanged();

	/** Shows the files and the chosen kit as they are now. */
	void Refresh();
	void RefreshTree();
	void RefreshKit();

	/** Writes an edit into the file; false, with the reason in the status line, when it was not made. */
	bool Write(FDreamCityKitFile& File, const FDreamCityDckEdit& Edit, const FString& Done);
	void SetStatus(const FString& Message, bool bError);

	FReply AddSlot();

	/** A slot per static mesh selected in the Content Browser, named after it as an import names it. */
	FReply AddSlotsFromSelectedMeshes();

	/** Opens the chosen file in VS Code, at Line and Column. */
	void OpenFile(int32 Line, int32 Column = 0) const;

	TSharedRef<ITableRow> MakeTreeRow(TSharedPtr<FTreeItem> Item, const TSharedRef<STableViewBase>& Owner);
	void GetTreeChildren(TSharedPtr<FTreeItem> Item, TArray<TSharedPtr<FTreeItem>>& OutChildren);
	void OnTreeSelection(TSharedPtr<FTreeItem> Item, ESelectInfo::Type How);
	TSharedRef<ITableRow> MakeSlotRow(TSharedPtr<FSlotRow> Row, const TSharedRef<STableViewBase>& Owner);
	TSharedRef<ITableRow> MakeDiagnosticRow(TSharedPtr<FDreamCityDiagnostic> Diagnostic, const TSharedRef<STableViewBase>& Owner);
	void OnDiagnosticOpened(TSharedPtr<FDreamCityDiagnostic> Diagnostic);
};
