// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityDiagnostic.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STreeView.h"

class FDreamCityKitFiles;
class SDreamCityKitFitPreview;
class SDreamCityKitViewport;
enum class EDreamCityKitFileEncoding : uint8;
enum class EDreamCityPivotAnchor : uint8;
struct FDreamCityDckEdit;
struct FDreamCityKit;
struct FDreamCityKitFile;
struct FDreamCitySlotRename;

/**
 * The kit editor: the .dck files under the package roots and their kits on the left; the chosen kit's slots in a table
 * on the right, the file's diagnostics and the fit preview under it, and a 3D view of the chosen slot or the fitted row
 * beside it. Committing a cell is a field-level edit of the file's text, written at once and read back, so the table
 * never holds anything the file does not say.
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
		/** Whether the slot compiles to a mesh, or to a box alone. */
		bool bHasMesh = false;
		/** How the slot is used, in a few words (DreamCity::KitEditor::DescribeUse); empty for one only seen. */
		FString Used;
	};

	/** The properties of the table's columns after the name, in order. */
	static const TCHAR* const Properties[10];

	void Construct(const FArguments& InArgs);

	/**
	 * A cell committed: column 0 renames the slot, in its kit and in the grammars built from the kit; the others set a
	 * property, or remove it when left empty.
	 */
	void CommitCell(const TSharedPtr<FSlotRow>& Row, int32 Column, const FString& Text);

	/** A static mesh dropped on a slot's row. */
	void SetMesh(const TSharedPtr<FSlotRow>& Row, const FString& MeshPath);

	void RemoveSlot(const TSharedPtr<FSlotRow>& Row);

	/** A row clicked into: its slot is shown, and the row selected unless it is among those selected already. */
	void FocusRow(const TSharedPtr<FSlotRow>& Row);

	/** Opens the slot's line of the .dck in VS Code. */
	void RevealSlot(const TSharedPtr<FSlotRow>& Row) const;

	/** Shows what renaming the slot in its kit and its kit's grammars will change, and renames it once confirmed. */
	void RenameEverywhere(const TSharedPtr<FSlotRow>& Row);

	/** Puts back what the last edit wrote, or writes again what was put back (FDreamCityKitFiles::Undo, Redo); Ctrl+Z and
	 *  Ctrl+Y (or Ctrl+Shift+Z) in the tab. */
	void Undo();
	void Redo();

	virtual bool SupportsKeyboardFocus() const override
	{
		return true;
	}

	virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;

private:
	/** A grammar file as read for a rename, so it is written back in its encoding. */
	struct FGrammarText
	{
		FString Path;
		FString Text;
		EDreamCityKitFileEncoding Encoding{};
	};

	/** What the 3D view shows: the slot last chosen, or the fit preview's row. */
	enum class EView : uint8
	{
		Slot,
		Row,
	};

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
	TSharedPtr<SDreamCityKitViewport> Viewport;
	EView View = EView::Slot;
	FString ShownSlot;

	TSharedPtr<FDreamCityKitFile> SelectedKitFile() const;

	/** The chosen kit as its file compiles; null when it does not compile into it. */
	const FDreamCityKit* SelectedCompiledKit() const;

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

	/** The static mesh actors selected in the level written as a pack of the kit: the pack they were placed as when they all
	 *  were, else one named as asked; its origin the last one selected's place, at their lowest foot. */
	FReply SaveSelectionAsPack();

	/** The kit's packs, each to place in the level at the editor's pivot, to arrange by hand and save again. */
	TSharedRef<SWidget> MakePlacePackMenu();
	void PlacePack(const FString& Pack);

	/** A name for a new pack, asked in a small window; empty when none is given. */
	FString AskPackName(const FString& Suggested);

	/** Opens the chosen file in VS Code, at Line and Column. */
	void OpenFile(int32 Line, int32 Column = 0) const;

	/** Shows the chosen slot, or the fit row, in the 3D view as they are now. */
	void UpdateViewport();
	void SetView(EView NewView);

	/** The slots whose rows are selected, in the table's order. */
	TArray<FString> SelectedSlots() const;

	/** Sets the Pivot of the selected slots to Anchor of each one's box, in one edit. */
	void SetPivots(EDreamCityPivotAnchor Anchor);
	TSharedRef<SWidget> MakePivotMenu();

	/**
	 * Renames a slot to NewName in its kit and the grammars built from it: at once when only the kit names it,
	 * otherwise once what will change has been shown and confirmed; always after asking when bAsk.
	 */
	void RenameSlot(const TSharedPtr<FSlotRow>& Row, const FString& NewName, bool bAsk);

	/** Every grammar file under the package roots, as it is on disk. */
	TArray<FGrammarText> ReadGrammars() const;

	/** Writes a confirmed rename into the kit and the grammar files, after checking none changed since it was worked out. */
	void ApplyRename(FDreamCityKitFile& File, const FString& KitText, const FDreamCitySlotRename& Rename, const TArray<FGrammarText>& Grammars,
		const TSharedPtr<FSlotRow>& Row, const FString& NewName);

	TSharedRef<ITableRow> MakeTreeRow(TSharedPtr<FTreeItem> Item, const TSharedRef<STableViewBase>& Owner);
	void GetTreeChildren(TSharedPtr<FTreeItem> Item, TArray<TSharedPtr<FTreeItem>>& OutChildren);
	void OnTreeSelection(TSharedPtr<FTreeItem> Item, ESelectInfo::Type How);
	TSharedRef<ITableRow> MakeSlotRow(TSharedPtr<FSlotRow> Row, const TSharedRef<STableViewBase>& Owner);
	void OnSlotSelection(TSharedPtr<FSlotRow> Row, ESelectInfo::Type How);
	TSharedPtr<SWidget> MakeSlotContextMenu();
	TSharedRef<ITableRow> MakeDiagnosticRow(TSharedPtr<FDreamCityDiagnostic> Diagnostic, const TSharedRef<STableViewBase>& Owner);
	void OnDiagnosticOpened(TSharedPtr<FDreamCityDiagnostic> Diagnostic);
};
