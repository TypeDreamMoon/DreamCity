// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/SDreamCityKitRename.h"

#include "DreamCitySourceLinks.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Styling/AppStyle.h"
#include "Styling/StyleColors.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SWindow.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DreamCityKitEditor"

namespace DreamCityKitRenamePrivate
{
	/** Line Line of Text (1-based), without its line break and leading blanks. */
	FString LineOf(const FString& Text, const int32 Line)
	{
		int32 Start = 0;
		for (int32 At = 1; At < Line && Start < Text.Len(); ++At)
		{
			int32 Break = INDEX_NONE;
			if (!Text.Mid(Start).FindChar(TEXT('\n'), Break))
			{
				return FString();
			}
			Start += Break + 1;
		}
		int32 End = Start;
		while (End < Text.Len() && Text[End] != TEXT('\n') && Text[End] != TEXT('\r'))
		{
			++End;
		}
		return Text.Mid(Start, End - Start).TrimStart();
	}
}

void SDreamCityKitRename::Construct(const FArguments& InArgs)
{
	KitFile = InArgs._KitFile;
	Kit = InArgs._Kit;
	Slot = InArgs._SlotName;
	Name = InArgs._NewName.IsEmpty() ? InArgs._SlotName : InArgs._NewName;
	Grammars = InArgs._Grammars;
	DisplayName = InArgs._DisplayName;
	Window = InArgs._Window;

	TSharedPtr<SEditableTextBox> NameBox;
	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(8.0f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(STextBlock)
					.Text(FText::Format(LOCTEXT("RenameFrom", "Rename {0} to"), FText::FromString(Slot)))
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.0f)
				[
					SAssignNew(NameBox, SEditableTextBox)
					.Text_Lambda([this] { return FText::FromString(Name); })
					.SelectAllTextWhenFocused(true)
					.OnTextChanged_Lambda([this](const FText& Text) { Name = Text.ToString(); Update(); })
					.OnTextCommitted_Lambda([this](const FText& Text, const ETextCommit::Type How)
					{
						Name = Text.ToString();
						Update();
						if (How == ETextCommit::OnEnter && CanConfirm())
						{
							Confirm();
						}
					})
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.Padding(0.0f, 6.0f)
			[
				SNew(STextBlock)
				.AutoWrapText(true)
				.Text_Lambda([this]
				{
					if (!Rename.Succeeded())
					{
						return FText::FromString(Rename.Error);
					}
					if (Rename.Files.IsEmpty())
					{
						return LOCTEXT("RenameNothing", "The slot is called that already.");
					}
					return FText::Format(LOCTEXT("RenameSummary", "{0} {0}|plural(one=name,other=names) in {1} {1}|plural(one=file,other=files): the kit, and {2} {2}|plural(one=grammar file,other=grammar files) built from it. Double-click a line to open it in VS Code."),
						FText::AsNumber(Rename.Count()), FText::AsNumber(Rename.Files.Num()), FText::AsNumber(Rename.Files.Num() - 1));
				})
				.ColorAndOpacity_Lambda([this] { return Rename.Succeeded() ? FSlateColor::UseForeground() : FStyleColors::Error; })
			]
			+ SVerticalBox::Slot()
			.FillHeight(1.0f)
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("Brushes.Recessed"))
				.Padding(2.0f)
				[
					SAssignNew(List, SListView<TSharedPtr<FEntry>>)
					.ListItemsSource(&Entries)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow(this, &SDreamCityKitRename::MakeRow)
					.OnMouseButtonDoubleClick(this, &SDreamCityKitRename::Open)
				]
			]
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Right)
			.Padding(0.0f, 8.0f, 0.0f, 0.0f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.Padding(0.0f, 0.0f, 6.0f, 0.0f)
				[
					SNew(SButton)
					.ButtonStyle(FAppStyle::Get(), "PrimaryButton")
					.Text(LOCTEXT("RenameConfirm", "Rename"))
					.ToolTipText(LOCTEXT("RenameConfirmTip", "Write the new name into every file listed, and nothing else"))
					.IsEnabled_Lambda([this] { return CanConfirm(); })
					.OnClicked(this, &SDreamCityKitRename::Confirm)
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.Text(LOCTEXT("RenameCancel", "Cancel"))
					.OnClicked(this, &SDreamCityKitRename::Cancel)
				]
			]
		]
	];
	Update();
	if (const TSharedPtr<SWindow> Pinned = Window.Pin())
	{
		Pinned->SetWidgetToFocusOnActivate(NameBox);
	}
}

bool SDreamCityKitRename::IsConfirmed() const
{
	return bConfirmed;
}

const FDreamCitySlotRename& SDreamCityKitRename::GetRename() const
{
	return Rename;
}

const FString& SDreamCityKitRename::GetName() const
{
	return Name;
}

void SDreamCityKitRename::Update()
{
	using namespace DreamCityKitRenamePrivate;
	Rename = DreamCity::Dck::RenameSlotEverywhere(KitFile, Kit, Slot, Name, Grammars);
	Entries.Reset();
	for (const FDreamCityRenamedFile& File : Rename.Files)
	{
		const FString* Before = File.Path == KitFile.Path ? &KitFile.Text : nullptr;
		for (const FDreamCitySourceFile& Grammar : Grammars)
		{
			Before = Before ? Before : Grammar.Path == File.Path ? &Grammar.Text : nullptr;
		}
		const FString Shown = DisplayName ? DisplayName(File.Path) : FString();
		const TSharedRef<FEntry> Header = MakeShared<FEntry>();
		Header->Path = File.Path;
		Header->bFile = true;
		Header->Label = FText::FromString(Shown.IsEmpty() ? FPaths::GetCleanFilename(File.Path) : Shown);
		Header->Detail = FText::Format(LOCTEXT("RenameFileCount", "{0} {0}|plural(one=name,other=names)"), FText::AsNumber(File.Names.Num()));
		Header->Line = File.Names.IsEmpty() ? 1 : File.Names[0].Line;
		Header->Column = File.Names.IsEmpty() ? 1 : File.Names[0].Column;
		Entries.Add(Header);
		for (const FDreamCityTextSpan& Span : File.Names)
		{
			const TSharedRef<FEntry> Place = MakeShared<FEntry>();
			Place->Path = File.Path;
			Place->Line = Span.Line;
			Place->Column = Span.Column;
			Place->Label = FText::FromString(FString::Printf(TEXT("%d:%d"), Span.Line, Span.Column));
			Place->Detail = FText::FromString(Before ? LineOf(*Before, Span.Line) : FString());
			Entries.Add(Place);
		}
	}
	if (List)
	{
		List->RequestListRefresh();
	}
}

bool SDreamCityKitRename::CanConfirm() const
{
	return Rename.Succeeded() && !Rename.Files.IsEmpty();
}

FReply SDreamCityKitRename::Confirm()
{
	if (CanConfirm())
	{
		bConfirmed = true;
		Close();
	}
	return FReply::Handled();
}

FReply SDreamCityKitRename::Cancel()
{
	bConfirmed = false;
	Close();
	return FReply::Handled();
}

void SDreamCityKitRename::Close()
{
	if (const TSharedPtr<SWindow> Pinned = Window.Pin())
	{
		Pinned->RequestDestroyWindow();
	}
}

TSharedRef<ITableRow> SDreamCityKitRename::MakeRow(const TSharedPtr<FEntry> Entry, const TSharedRef<STableViewBase>& Owner)
{
	return SNew(STableRow<TSharedPtr<FEntry>>, Owner)
		.ToolTipText(FText::Format(LOCTEXT("RenameOpenTip", "{0}, line {1}: double-click to open it there in VS Code"), FText::FromString(Entry->Path), FText::AsNumber(Entry->Line)))
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(Entry->bFile ? 2.0f : 18.0f, 2.0f, 8.0f, 2.0f)
			[
				SNew(SBox)
				.MinDesiredWidth(Entry->bFile ? 0.0f : 52.0f)
				[
					SNew(STextBlock)
					.Text(Entry->Label)
					.Font(Entry->bFile ? FAppStyle::GetFontStyle("BoldFont") : FCoreStyle::GetDefaultFontStyle("Mono", 9))
					.ColorAndOpacity(Entry->bFile ? FSlateColor::UseForeground() : FSlateColor::UseSubduedForeground())
				]
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			.VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(Entry->Detail)
				.Font(Entry->bFile ? FAppStyle::GetFontStyle("NormalFont") : FCoreStyle::GetDefaultFontStyle("Mono", 9))
				.ColorAndOpacity(Entry->bFile ? FSlateColor::UseSubduedForeground() : FSlateColor::UseForeground())
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SButton)
				.ButtonStyle(FAppStyle::Get(), "SimpleButton")
				.ToolTipText(LOCTEXT("RenameOpen", "Open it in VS Code at this line"))
				.OnClicked_Lambda([this, Entry] { Open(Entry); return FReply::Handled(); })
				[
					SNew(SImage)
					.Image(FAppStyle::GetBrush("Icons.OpenSourceLocation"))
					.ColorAndOpacity(FSlateColor::UseForeground())
				]
			]
		];
}

void SDreamCityKitRename::Open(const TSharedPtr<FEntry> Entry) const
{
	if (Entry)
	{
		DreamCityEditor::OpenSource(Entry->Path, Entry->Line, Entry->Column);
	}
}

#undef LOCTEXT_NAMESPACE
