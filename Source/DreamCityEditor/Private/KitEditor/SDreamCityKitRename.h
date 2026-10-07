// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCitySlotRename.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Views/SListView.h"

class SWindow;

/**
 * What renaming a slot everywhere will change, before it does: the new name, every file that names the slot with how
 * many names change in it, and each place, which opens in VS Code at its line. A name that cannot be given says why
 * and cannot be confirmed. Shown in a window of its own; the kit editor makes the rename once it is confirmed.
 */
class SDreamCityKitRename : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SDreamCityKitRename) {}
		/** The .dck holding the kit, as it was read. */
		SLATE_ARGUMENT(FDreamCitySourceFile, KitFile)
		SLATE_ARGUMENT(FString, Kit)
		SLATE_ARGUMENT(FString, SlotName)
		/** The name first proposed. */
		SLATE_ARGUMENT(FString, NewName)
		/** Every grammar file under the package roots, as it was read. */
		SLATE_ARGUMENT(TArray<FDreamCitySourceFile>, Grammars)
		/** How a file is named in the list: by its package; its path when that is empty. */
		SLATE_ARGUMENT(TFunction<FString(const FString&)>, DisplayName)
		SLATE_ARGUMENT(TWeakPtr<SWindow>, Window)
	SLATE_END_ARGS()

	/** One line of the list: a file, or a place in it. */
	struct FEntry
	{
		FString Path;
		bool bFile = false;
		FText Label;
		FText Detail;
		int32 Line = 0;
		int32 Column = 0;
	};

	void Construct(const FArguments& InArgs);

	/** Whether the rename was confirmed, and what it is then. */
	bool IsConfirmed() const;
	const FDreamCitySlotRename& GetRename() const;
	const FString& GetName() const;

private:
	FDreamCitySourceFile KitFile;
	FString Kit;
	FString Slot;
	TArray<FDreamCitySourceFile> Grammars;
	TFunction<FString(const FString&)> DisplayName;
	TWeakPtr<SWindow> Window;

	FString Name;
	FDreamCitySlotRename Rename;
	bool bConfirmed = false;

	TArray<TSharedPtr<FEntry>> Entries;
	TSharedPtr<SListView<TSharedPtr<FEntry>>> List;

	/** Works the rename out again for Name, and lists it. */
	void Update();

	bool CanConfirm() const;
	FReply Confirm();
	FReply Cancel();
	void Close();

	TSharedRef<ITableRow> MakeRow(TSharedPtr<FEntry> Entry, const TSharedRef<STableViewBase>& Owner);
	void Open(TSharedPtr<FEntry> Entry) const;
};
