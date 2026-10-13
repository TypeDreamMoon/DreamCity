// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/SDreamCityKitFitPreview.h"

#include "Styling/AppStyle.h"
#include "Styling/StyleColors.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Input/SSegmentedControl.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "DreamCityKitEditor"

namespace DreamCityKitFitPreviewPrivate
{
	/** Pieces alternate between two muted tones; a scalable piece has a third. */
	const FLinearColor PieceColors[] = { FLinearColor(0.16f, 0.24f, 0.31f), FLinearColor(0.21f, 0.29f, 0.25f) };
	const FLinearColor ScalableColor(0.33f, 0.27f, 0.19f);

	TSharedRef<SWidget> Label(const FText& Text)
	{
		return SNew(STextBlock)
			.Text(Text)
			.ColorAndOpacity(FSlateColor::UseSubduedForeground());
	}
}

void SDreamCityKitFitPreview::Construct(const FArguments& InArgs)
{
	using namespace DreamCityKitFitPreviewPrivate;
	OnEdited = InArgs._OnEdited;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 0.0f, 0.0f, 4.0f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("FitTitle", "Fit preview"))
			.Font(FAppStyle::GetFontStyle("BoldFont"))
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				Label(LOCTEXT("FitLabel", "Fit"))
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(SEditableTextBox)
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
				.HintText(LOCTEXT("FitHint", "[Post][Lattice]+[Post]"))
				.ToolTipText(LOCTEXT("FitTip", "A fit string over the kit's slots and categories, as a split writes it: [A] once, [A]3, [A]*, [A]+, [A, B], <A, B>, {A: 2, B: 1}"))
				.Text_Lambda([this] { return FText::FromString(Fit); })
				.OnTextChanged_Lambda([this](const FText& Text) { Fit = Text.ToString(); Edited(); })
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 4.0f, 0.0f)
			[
				Label(LOCTEXT("WidthLabel", "Width (cm)"))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(90.0f)
				[
					SNew(SSpinBox<double>)
					.MinValue(0.0)
					.MaxSliderValue(5000.0)
					.Delta(1.0)
					.Value_Lambda([this] { return Width; })
					.OnValueChanged_Lambda([this](const double Value) { Width = Value; Edited(); })
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 0.0f, 0.0f)
			[
				SNew(SSegmentedControl<EDreamCityFitMode>)
				.Value_Lambda([this] { return Mode; })
				.OnValueChanged_Lambda([this](const EDreamCityFitMode Value) { Mode = Value; Edited(); })
				+ SSegmentedControl<EDreamCityFitMode>::Slot(EDreamCityFitMode::Center)
					.Text(LOCTEXT("Center", "Center"))
					.ToolTip(LOCTEXT("CenterTip", "Scalable pieces take up the rest; without any, the row is centred"))
				+ SSegmentedControl<EDreamCityFitMode>::Slot(EDreamCityFitMode::Start)
					.Text(LOCTEXT("Start", "Start"))
					.ToolTip(LOCTEXT("StartTip", "As Center, but a row that does not fill starts at the beginning"))
				+ SSegmentedControl<EDreamCityFitMode>::Slot(EDreamCityFitMode::End)
					.Text(LOCTEXT("End", "End"))
					.ToolTip(LOCTEXT("EndTip", "As Center, but a row that does not fill ends at the end"))
				+ SSegmentedControl<EDreamCityFitMode>::Slot(EDreamCityFitMode::Pitch)
					.Text(LOCTEXT("Pitch", "Pitch"))
					.ToolTip(LOCTEXT("PitchTip", "Every piece scaled by one factor so the row fills the width exactly"))
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 4.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				Label(LOCTEXT("ScalableLabel", "Scalable"))
			]
			+ SHorizontalBox::Slot()
			.FillWidth(1.0f)
			[
				SNew(SEditableTextBox)
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
				.HintText(LOCTEXT("ScalableHint", "Lattice, Panel"))
				.ToolTipText(LOCTEXT("ScalableTip", "The symbols that stretch or shrink to take up what is left, as a grammar's symbols marked Scalable; the kit's slots marked Scalable do so without being listed"))
				.Text_Lambda([this] { return FText::FromString(Scalable); })
				.OnTextChanged_Lambda([this](const FText& Text) { Scalable = Text.ToString(); Edited(); })
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 4.0f, 0.0f)
			[
				Label(LOCTEXT("SeedLabel", "Seed"))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(64.0f)
				.ToolTipText(LOCTEXT("SeedTip", "What the string's weighted choices draw from"))
				[
					SNew(SSpinBox<int32>)
					.MinValue(0)
					.MaxSliderValue(1000)
					.Value_Lambda([this] { return Seed; })
					.OnValueChanged_Lambda([this](const int32 Value) { Seed = Value; Edited(); })
				]
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 4.0f, 0.0f, 0.0f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(0.0f, 0.0f, 4.0f, 0.0f)
			[
				Label(LOCTEXT("HeightLabel", "Face height (cm)"))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			[
				SNew(SBox)
				.WidthOverride(90.0f)
				.ToolTipText(LOCTEXT("HeightTip", "How tall the face the row stands in is, as a storey would be; 0 is the tallest piece's"))
				[
					SNew(SSpinBox<double>)
					.MinValue(0.0)
					.MaxSliderValue(2000.0)
					.Delta(1.0)
					.Value_Lambda([this] { return Height; })
					.OnValueChanged_Lambda([this](const double Value) { Height = Value; Edited(); })
				]
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			.Padding(8.0f, 0.0f, 4.0f, 0.0f)
			[
				Label(LOCTEXT("MeshFitLabel", "Mesh fit"))
			]
			+ SHorizontalBox::Slot()
			.AutoWidth()
			.VAlign(VAlign_Center)
			[
				SNew(SSegmentedControl<EDreamCityMeshFit>)
				.Value_Lambda([this] { return MeshFit; })
				.OnValueChanged_Lambda([this](const EDreamCityMeshFit Value) { MeshFit = Value; Edited(); })
				+ SSegmentedControl<EDreamCityMeshFit>::Slot(EDreamCityMeshFit::Stretch)
					.Text(LOCTEXT("MeshStretch", "Stretch"))
					.ToolTip(LOCTEXT("MeshStretchTip", "Each piece scaled to its cell, along the face and up it, as mesh(...) does by default"))
				+ SSegmentedControl<EDreamCityMeshFit>::Slot(EDreamCityMeshFit::None)
					.Text(LOCTEXT("MeshNone", "None"))
					.ToolTip(LOCTEXT("MeshNoneTip", "Each piece at its own size, where its cell starts: mesh(..., Fit = None)"))
				+ SSegmentedControl<EDreamCityMeshFit>::Slot(EDreamCityMeshFit::Center)
					.Text(LOCTEXT("MeshCenter", "Center"))
					.ToolTip(LOCTEXT("MeshCenterTip", "Each piece at its own size, centred in its cell: mesh(..., Fit = Center)"))
			]
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 6.0f, 0.0f, 0.0f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.02f, 0.02f, 0.02f))
			.Padding(1.0f)
			[
				SNew(SBox)
				.HeightOverride(34.0f)
				[
					SAssignNew(Bar, SHorizontalBox)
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
			.ColorAndOpacity_Lambda([this] { return bStatusIsError ? FStyleColors::Error : FSlateColor::UseForeground(); })
		]
		+ SVerticalBox::Slot()
		.AutoHeight()
		.Padding(0.0f, 2.0f, 0.0f, 0.0f)
		[
			SNew(STextBlock)
			.Text_Lambda([this] { return Pieces; })
			.Font(FCoreStyle::GetDefaultFontStyle("Mono", 9))
			.ColorAndOpacity(FSlateColor::UseSubduedForeground())
		]
	];
	Update();
}

void SDreamCityKitFitPreview::SetKit(const FDreamCityKit* InKit)
{
	if (InKit)
	{
		Kit = *InKit;
	}
	else
	{
		Kit.Reset();
	}
	Update();
}

const FDreamCityKitFit* SDreamCityKitFitPreview::GetFit() const
{
	return Kit && Fitted.Error.IsEmpty() && !Fitted.Result.Pieces.IsEmpty() ? &Fitted : nullptr;
}

const FDreamCityKitRow& SDreamCityKitFitPreview::GetRow() const
{
	return Row;
}

FText SDreamCityKitFitPreview::GetStatus() const
{
	return Status;
}

void SDreamCityKitFitPreview::Edited()
{
	Update();
	OnEdited.ExecuteIfBound();
}

void SDreamCityKitFitPreview::Update()
{
	using namespace DreamCityKitFitPreviewPrivate;
	Bar->ClearChildren();
	Pieces = FText::GetEmpty();
	bStatusIsError = false;
	Fitted = FDreamCityKitFit();
	Row = FDreamCityKitRow();
	if (!Kit)
	{
		Status = LOCTEXT("NothingToFit", "Nothing to fit: the kit does not compile");
		return;
	}
	if (Fit.TrimStartAndEnd().IsEmpty())
	{
		Status = LOCTEXT("TypeAFit", "Type a fit string over the kit's slots to see the row a split makes of them");
		return;
	}

	TArray<FString> Words;
	Scalable.ParseIntoArrayWS(Words, TEXT(","));
	TArray<FName> ScalableNames;
	for (const FString& Word : Words)
	{
		ScalableNames.Add(FName(Word));
	}
	Fitted = DreamCity::Dck::FitKit(*Kit, Fit, Width, Mode, ScalableNames, static_cast<uint64>(Seed));
	if (!Fitted.Error.IsEmpty())
	{
		Status = FText::FromString(Fitted.Error);
		bStatusIsError = true;
		return;
	}

	const FDreamCityFitResult& Result = Fitted.Result;
	Row = DreamCity::Dck::PlaceKitRow(*Kit, Fitted, Height, MeshFit, static_cast<uint64>(Seed));
	FString Said;
	switch (Result.Status)
	{
	case EDreamCityFitStatus::Filled:
		Said = FString::Printf(TEXT("%d pieces fill %g cm"), Result.Pieces.Num(), Width);
		break;
	case EDreamCityFitStatus::Gap:
		Said = FString::Printf(TEXT("%d pieces, %.1f cm left unfilled: no scalable piece takes it up"), Result.Pieces.Num(), Result.Leftover);
		break;
	case EDreamCityFitStatus::TooShort:
		Said = FString::Printf(TEXT("Too short: what the string requires needs %.1f cm, so nothing is placed"), Result.Required);
		break;
	case EDreamCityFitStatus::Empty:
		Said = TEXT("Nothing to place");
		break;
	default:
		Said = TEXT("A slot has no size along the face, so nothing is placed");
		break;
	}
	if (Mode == EDreamCityFitMode::Pitch && !Result.Pieces.IsEmpty())
	{
		Said += FString::Printf(TEXT("; every piece scaled by %.3f"), Result.Scale);
	}
	if (Result.bTooManyRepeats)
	{
		Said += FString::Printf(TEXT("; a repetition stopped after %d pieces"), DreamCity::Fit::MaxIterations);
	}
	Status = FText::FromString(Said);
	bStatusIsError = Result.Status == EDreamCityFitStatus::TooShort || Result.Status == EDreamCityFitStatus::Invalid;

	// The row to scale: gaps as the bar's background, each piece a box with its name.
	TArray<FString> Lines;
	double At = 0.0;
	for (int32 Index = 0; Index < Result.Pieces.Num(); ++Index)
	{
		const FDreamCityFitPiece& Piece = Result.Pieces[Index];
		const FName Symbol = Fitted.Pattern.Symbols[Piece.Symbol];
		if (Piece.Start > At + UE_KINDA_SMALL_NUMBER)
		{
			Bar->AddSlot().FillWidth(static_cast<float>(Piece.Start - At))[SNew(SSpacer)];
		}
		const FString Line = FString::Printf(TEXT("%-20s %8.1f cm at %8.1f cm   x%.3f"), *Symbol.ToString(), Piece.Size, Piece.Start, Piece.Scale);
		Lines.Add(Line);
		Bar->AddSlot()
			.FillWidth(static_cast<float>(FMath::Max(Piece.Size, UE_KINDA_SMALL_NUMBER)))
			.Padding(FMargin(0.5f, 0.0f))
			[
				SNew(SBorder)
				.BorderImage(FAppStyle::GetBrush("WhiteBrush"))
				.BorderBackgroundColor(ScalableNames.Contains(Symbol) ? ScalableColor : PieceColors[Index % UE_ARRAY_COUNT(PieceColors)])
				.HAlign(HAlign_Center)
				.VAlign(VAlign_Center)
				.Clipping(EWidgetClipping::ClipToBounds)
				.ToolTipText(FText::FromString(Line.TrimStartAndEnd()))
				[
					SNew(STextBlock)
					.Text(FText::FromName(Symbol))
					.ColorAndOpacity(FLinearColor(0.85f, 0.85f, 0.82f))
				]
			];
		At = Piece.Start + Piece.Size;
	}
	if (Width > At + UE_KINDA_SMALL_NUMBER)
	{
		Bar->AddSlot().FillWidth(static_cast<float>(Width - At))[SNew(SSpacer)];
	}
	Pieces = FText::FromString(FString::Join(Lines, TEXT("\n")));
}

#undef LOCTEXT_NAMESPACE
