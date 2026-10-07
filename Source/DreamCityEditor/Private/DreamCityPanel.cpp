// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityPanel.h"

#include "Dom/JsonObject.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCitySourceLinks.h"
#include "DreamCityStaleSources.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Framework/Docking/TabManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScopedTransaction.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SHeaderRow.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STableRow.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "DreamCityPanel"

namespace DreamCityPanelPrivate
{
	using namespace DreamCityEditor;

	const FName PanelTabName(TEXT("DreamCity"));

	const FName CityColumn(TEXT("City"));
	const FName SourceColumn(TEXT("Source"));
	const FName StateColumn(TEXT("State"));
	const FName ProblemsColumn(TEXT("Problems"));
	const FName CompiledColumn(TEXT("Compiled"));
	const FName LiveColumn(TEXT("Live"));
	const FName FollowColumn(TEXT("Follow"));

	const FName SeverityColumn(TEXT("Severity"));
	const FName CodeColumn(TEXT("Code"));
	const FName MessageColumn(TEXT("Message"));
	const FName WhereColumn(TEXT("Where"));

	// Muted: a city that does not compile in a dull red, one that fell behind in ochre, the rest as text is.
	const FLinearColor ErrorColour(0.72f, 0.36f, 0.32f);
	const FLinearColor WarningColour(0.74f, 0.60f, 0.34f);

	enum class EState : uint8
	{
		UpToDate,
		Behind,
		Broken,
		NotCompiled,
	};

	/** One city actor of the level, as the tab shows it. */
	struct FCityRow
	{
		TWeakObjectPtr<ADreamCityActor> Actor;
		FString Label;
		FString Source;
		EState State = EState::NotCompiled;
		FString Behind;
		int32 Errors = 0;
		int32 Warnings = 0;
		FString Compiled;
	};

	/** One thing a compile found, where it is. */
	struct FDiagnosticRow
	{
		EDreamCityDiagnosticSeverity Severity = EDreamCityDiagnosticSeverity::Error;
		FString Code;
		FString Message;
		FString File;
		int32 Line = 0;
		int32 Column = 0;
		int32 Count = 1;
	};

	FText SeverityText(const EDreamCityDiagnosticSeverity Severity)
	{
		switch (Severity)
		{
		case EDreamCityDiagnosticSeverity::Error:
			return LOCTEXT("Error", "Error");
		case EDreamCityDiagnosticSeverity::Warning:
			return LOCTEXT("Warning", "Warning");
		default:
			return LOCTEXT("Info", "Info");
		}
	}

	FSlateColor SeverityColour(const EDreamCityDiagnosticSeverity Severity)
	{
		switch (Severity)
		{
		case EDreamCityDiagnosticSeverity::Error:
			return FSlateColor(ErrorColour);
		case EDreamCityDiagnosticSeverity::Warning:
			return FSlateColor(WarningColour);
		default:
			return FSlateColor::UseSubduedForeground();
		}
	}

	/**
	 * What a report written before this session found: its diagnostics, the city's file where they name none. A report
	 * of other sources than Baked, the asset's -- a compile that failed since, its sources put back -- is not the city's
	 * and gives nothing.
	 */
	TArray<FDiagnosticRow> ReadReport(const FString& Path, const TMap<FString, FString>* Baked)
	{
		TArray<FDiagnosticRow> Rows;
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (!FFileHelper::LoadFileToString(Text, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root) || !Root.IsValid())
		{
			return Rows;
		}
		const TSharedPtr<FJsonObject>* Read = nullptr;
		if (Baked && Root->TryGetObjectField(TEXT("sources"), Read))
		{
			bool bSame = (*Read)->Values.Num() == Baked->Num();
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Source : (*Read)->Values)
			{
				const FString* Fingerprint = Baked->Find(Source.Key);
				bSame &= Fingerprint && *Fingerprint == Source.Value->AsString();
			}
			if (!bSame)
			{
				return Rows;
			}
		}
		const FString CityFile = Root->GetStringField(TEXT("file"));
		const TArray<TSharedPtr<FJsonValue>>* Diagnostics = nullptr;
		if (!Root->TryGetArrayField(TEXT("diagnostics"), Diagnostics))
		{
			return Rows;
		}
		for (const TSharedPtr<FJsonValue>& Value : *Diagnostics)
		{
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value->TryGetObject(Object))
			{
				continue;
			}
			FDiagnosticRow& Row = Rows.AddDefaulted_GetRef();
			const FString Severity = (*Object)->GetStringField(TEXT("severity"));
			Row.Severity = Severity == TEXT("error") ? EDreamCityDiagnosticSeverity::Error
				: Severity == TEXT("warning") ? EDreamCityDiagnosticSeverity::Warning : EDreamCityDiagnosticSeverity::Info;
			Row.Code = (*Object)->GetStringField(TEXT("code"));
			Row.Message = (*Object)->GetStringField(TEXT("message"));
			Row.File = (*Object)->GetStringField(TEXT("file"));
			Row.File = Row.File.IsEmpty() ? CityFile : Row.File;
			Row.Line = (*Object)->GetIntegerField(TEXT("line"));
			Row.Column = (*Object)->GetIntegerField(TEXT("column"));
			Row.Count = (*Object)->GetIntegerField(TEXT("count"));
		}
		return Rows;
	}

	class SCityRow final : public SMultiColumnTableRow<TSharedPtr<FCityRow>>
	{
	public:
		SLATE_BEGIN_ARGS(SCityRow) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& Args, const TSharedRef<STableViewBase>& Owner, const TSharedPtr<FCityRow>& InRow)
		{
			Row = InRow;
			SMultiColumnTableRow<TSharedPtr<FCityRow>>::Construct(FSuperRowType::FArguments().Padding(FMargin(0, 2)), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			const TSharedPtr<FCityRow> City = Row;
			if (Column == LiveColumn || Column == FollowColumn)
			{
				const bool bLive = Column == LiveColumn;
				return SNew(SCheckBox)
					.ToolTipText(bLive
						? LOCTEXT("LiveTip", "Compile again as soon as a source is written, while the city is drawn as a preview")
						: LOCTEXT("FollowTip", "Compile again when a spline or the ground it reads in the level changes"))
					.IsChecked_Lambda([City, bLive]()
					{
						const ADreamCityActor* Actor = City->Actor.Get();
						const bool bOn = Actor && (bLive ? Actor->bRemakeWhenSourcesChange : Actor->bRemakeWhenLevelChanges);
						return bOn ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;
					})
					.OnCheckStateChanged_Lambda([City, bLive](const ECheckBoxState State)
					{
						if (ADreamCityActor* Actor = City->Actor.Get())
						{
							const FScopedTransaction Transaction(bLive ? LOCTEXT("SetLive", "Set Whether a City Follows Its Sources") : LOCTEXT("SetFollow", "Set Whether a City Follows Its Level"));
							Actor->Modify();
							(bLive ? Actor->bRemakeWhenSourcesChange : Actor->bRemakeWhenLevelChanges) = State == ECheckBoxState::Checked;
						}
					});
			}
			return SNew(STextBlock).Margin(FMargin(4, 0))
				.Text_Lambda([City, Column]() { return TextOf(*City, Column); })
				.ColorAndOpacity_Lambda([City, Column]() { return ColourOf(*City, Column); })
				.ToolTipText_Lambda([City, Column]()
				{
					return Column == StateColumn && City->State == EState::Behind
						? FText::Format(LOCTEXT("BehindTip", "Changed since it was compiled: {0}"), FText::FromString(City->Behind))
						: FText::GetEmpty();
				});
		}

		static FText TextOf(const FCityRow& City, const FName& Column)
		{
			if (Column == CityColumn)
			{
				return FText::FromString(City.Label);
			}
			if (Column == SourceColumn)
			{
				return FText::FromString(City.Source);
			}
			if (Column == StateColumn)
			{
				switch (City.State)
				{
				case EState::UpToDate:
					return LOCTEXT("UpToDate", "Up to date");
				case EState::Behind:
					return LOCTEXT("Behind", "Out of date");
				case EState::Broken:
					return LOCTEXT("Broken", "Does not compile");
				default:
					return LOCTEXT("NotCompiled", "Not compiled");
				}
			}
			if (Column == ProblemsColumn)
			{
				return FText::Format(LOCTEXT("Problems", "{0} errors, {1} warnings"), City.Errors, City.Warnings);
			}
			return FText::FromString(City.Compiled);
		}

		static FSlateColor ColourOf(const FCityRow& City, const FName& Column)
		{
			if (Column == StateColumn)
			{
				return City.State == EState::Broken ? FSlateColor(ErrorColour) : City.State == EState::Behind ? FSlateColor(WarningColour)
					: City.State == EState::NotCompiled ? FSlateColor::UseSubduedForeground() : FSlateColor::UseForeground();
			}
			if (Column == ProblemsColumn)
			{
				return City.Errors > 0 ? FSlateColor(ErrorColour) : City.Warnings > 0 ? FSlateColor(WarningColour) : FSlateColor::UseSubduedForeground();
			}
			return Column == CompiledColumn ? FSlateColor::UseSubduedForeground() : FSlateColor::UseForeground();
		}

	private:
		TSharedPtr<FCityRow> Row;
	};

	class SDiagnosticRow final : public SMultiColumnTableRow<TSharedPtr<FDiagnosticRow>>
	{
	public:
		SLATE_BEGIN_ARGS(SDiagnosticRow) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& Args, const TSharedRef<STableViewBase>& Owner, const TSharedPtr<FDiagnosticRow>& InRow)
		{
			Row = InRow;
			SMultiColumnTableRow<TSharedPtr<FDiagnosticRow>>::Construct(FSuperRowType::FArguments().Padding(FMargin(0, 1)), Owner);
		}

		virtual TSharedRef<SWidget> GenerateWidgetForColumn(const FName& Column) override
		{
			FText Text;
			FSlateColor Colour = FSlateColor::UseForeground();
			if (Column == SeverityColumn)
			{
				Text = SeverityText(Row->Severity);
				Colour = SeverityColour(Row->Severity);
			}
			else if (Column == CodeColumn)
			{
				Text = FText::FromString(Row->Code);
				Colour = FSlateColor::UseSubduedForeground();
			}
			else if (Column == MessageColumn)
			{
				Text = Row->Count > 1 ? FText::Format(LOCTEXT("Counted", "{0} ({1} times)"), FText::FromString(Row->Message), Row->Count) : FText::FromString(Row->Message);
			}
			else if (Column == WhereColumn)
			{
				const FString Name = FPaths::GetCleanFilename(Row->File);
				Text = Row->Line > 0 ? FText::FromString(FString::Printf(TEXT("%s:%d:%d"), *Name, Row->Line, FMath::Max(Row->Column, 1))) : FText::FromString(Name);
				Colour = FSlateColor::UseSubduedForeground();
			}
			return SNew(STextBlock).Text(Text).ColorAndOpacity(Colour).ToolTipText(Column == MessageColumn ? Text : FText::FromString(Row->File)).Margin(FMargin(4, 0));
		}

	private:
		TSharedPtr<FDiagnosticRow> Row;
	};

	class SDreamCityPanel final : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SDreamCityPanel) {}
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
						SNew(SButton).Text(LOCTEXT("Compile", "Compile"))
						.ToolTipText(LOCTEXT("CompileTip", "Compile the city chosen with the level's splines, bake it into its asset and draw it"))
						.IsEnabled(this, &SDreamCityPanel::HasCity)
						.OnClicked(this, &SDreamCityPanel::OnCompile, false)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("Bake", "Bake Into Cells"))
						.ToolTipText(LOCTEXT("BakeTip", "Compile the city chosen and bake it into cell actors in the level"))
						.IsEnabled(this, &SDreamCityPanel::HasCity)
						.OnClicked(this, &SDreamCityPanel::OnCompile, true)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("OpenSource", "Open Source"))
						.ToolTipText(LOCTEXT("OpenSourceTip", "Open the city's .dct in VS Code"))
						.IsEnabled(this, &SDreamCityPanel::HasCity)
						.OnClicked(this, &SDreamCityPanel::OnOpenSource)
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("Select", "Select"))
						.ToolTipText(LOCTEXT("SelectTip", "Select the city's actor in the level"))
						.IsEnabled(this, &SDreamCityPanel::HasCity)
						.OnClicked(this, &SDreamCityPanel::OnSelect)
					]
					+ SHorizontalBox::Slot().FillWidth(1.0f)
					+ SHorizontalBox::Slot().AutoWidth().Padding(2)
					[
						SNew(SButton).Text(LOCTEXT("Refresh", "Refresh")).OnClicked_Lambda([this]() { Refresh(true); return FReply::Handled(); })
					]
				]
				+ SVerticalBox::Slot().FillHeight(1.0f)
				[
					SNew(SSplitter).Orientation(Orient_Vertical)
					+ SSplitter::Slot().Value(0.35f)
					[
						SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
						[
							SAssignNew(CityList, SListView<TSharedPtr<FCityRow>>)
							.ListItemsSource(&Cities)
							.SelectionMode(ESelectionMode::Single)
							.OnGenerateRow_Lambda([](TSharedPtr<FCityRow> Row, const TSharedRef<STableViewBase>& Owner)
							{
								return SNew(SCityRow, Owner, Row);
							})
							.OnSelectionChanged_Lambda([this](TSharedPtr<FCityRow>, ESelectInfo::Type) { RefreshDiagnostics(); })
							.OnMouseButtonDoubleClick_Lambda([this](TSharedPtr<FCityRow>) { OnSelect(); })
							.HeaderRow
							(
								SNew(SHeaderRow)
								+ SHeaderRow::Column(CityColumn).DefaultLabel(LOCTEXT("CityColumn", "City")).FillWidth(0.18f)
								+ SHeaderRow::Column(SourceColumn).DefaultLabel(LOCTEXT("SourceColumn", "Source")).FillWidth(0.24f)
								+ SHeaderRow::Column(StateColumn).DefaultLabel(LOCTEXT("StateColumn", "State")).FillWidth(0.14f)
								+ SHeaderRow::Column(ProblemsColumn).DefaultLabel(LOCTEXT("ProblemsColumn", "Problems")).FillWidth(0.16f)
								+ SHeaderRow::Column(CompiledColumn).DefaultLabel(LOCTEXT("CompiledColumn", "Last compile")).FillWidth(0.16f)
								+ SHeaderRow::Column(LiveColumn).DefaultLabel(LOCTEXT("LiveColumn", "Live")).FixedWidth(44.0f)
								+ SHeaderRow::Column(FollowColumn).DefaultLabel(LOCTEXT("FollowColumn", "Level")).FixedWidth(44.0f)
							)
						]
					]
					+ SSplitter::Slot().Value(0.65f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(4)
						[
							SNew(SHorizontalBox)
							+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(2, 0, 10, 0)
							[
								SNew(STextBlock).Text(this, &SDreamCityPanel::DiagnosticsTitle)
							]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2) [ SeverityFilter(EDreamCityDiagnosticSeverity::Error) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2) [ SeverityFilter(EDreamCityDiagnosticSeverity::Warning) ]
							+ SHorizontalBox::Slot().AutoWidth().Padding(2) [ SeverityFilter(EDreamCityDiagnosticSeverity::Info) ]
							+ SHorizontalBox::Slot().FillWidth(1.0f).Padding(8, 0, 2, 0)
							[
								SNew(SSearchBox)
								.HintText(LOCTEXT("Search", "Search codes, messages and files"))
								.OnTextChanged_Lambda([this](const FText& Text) { Search = Text.ToString(); Filter(); })
							]
						]
						+ SVerticalBox::Slot().FillHeight(1.0f)
						[
							SNew(SBorder).BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
							[
								SAssignNew(DiagnosticList, SListView<TSharedPtr<FDiagnosticRow>>)
								.ListItemsSource(&Shown)
								.SelectionMode(ESelectionMode::Single)
								.OnGenerateRow_Lambda([](TSharedPtr<FDiagnosticRow> Row, const TSharedRef<STableViewBase>& Owner)
								{
									return SNew(SDiagnosticRow, Owner, Row);
								})
								.OnMouseButtonDoubleClick_Lambda([](TSharedPtr<FDiagnosticRow> Row)
								{
									if (Row.IsValid() && !Row->File.IsEmpty())
									{
										OpenSource(Row->File, Row->Line, Row->Column);
									}
								})
								.HeaderRow
								(
									SNew(SHeaderRow)
									+ SHeaderRow::Column(SeverityColumn).DefaultLabel(FText::GetEmpty()).FixedWidth(70.0f)
									+ SHeaderRow::Column(CodeColumn).DefaultLabel(LOCTEXT("CodeColumn", "Code")).FixedWidth(80.0f)
									+ SHeaderRow::Column(MessageColumn).DefaultLabel(LOCTEXT("MessageColumn", "Message (double-click to open its line)")).FillWidth(0.75f)
									+ SHeaderRow::Column(WhereColumn).DefaultLabel(LOCTEXT("WhereColumn", "Where")).FillWidth(0.25f)
								)
							]
						]
					]
				]
			];

			Compiled = OnCityCompiled().AddSP(this, &SDreamCityPanel::OnCompiled);
			MapChanged = FEditorDelegates::MapChange.AddSP(this, &SDreamCityPanel::OnMapChanged);
			if (GEngine)
			{
				Added = GEngine->OnLevelActorAdded().AddSP(this, &SDreamCityPanel::OnActorAddedOrDeleted);
				Deleted = GEngine->OnLevelActorDeleted().AddSP(this, &SDreamCityPanel::OnActorAddedOrDeleted);
			}
			// Whether a city fell behind its sources is read from the disk: looked at again every few seconds.
			RegisterActiveTimer(3.0f, FWidgetActiveTimerDelegate::CreateLambda([this](double, float)
			{
				Refresh(false);
				return EActiveTimerReturnType::Continue;
			}));
			Refresh(true);
		}

		virtual ~SDreamCityPanel() override
		{
			OnCityCompiled().Remove(Compiled);
			FEditorDelegates::MapChange.Remove(MapChanged);
			if (GEngine)
			{
				GEngine->OnLevelActorAdded().Remove(Added);
				GEngine->OnLevelActorDeleted().Remove(Deleted);
			}
		}

	private:
		TArray<TSharedPtr<FCityRow>> Cities;
		TArray<FDiagnosticRow> Diagnostics;
		TArray<TSharedPtr<FDiagnosticRow>> Shown;
		TSharedPtr<SListView<TSharedPtr<FCityRow>>> CityList;
		TSharedPtr<SListView<TSharedPtr<FDiagnosticRow>>> DiagnosticList;
		TSet<EDreamCityDiagnosticSeverity> Hidden;
		FString Search;
		FString DiagnosticsOf;
		FDelegateHandle Compiled;
		FDelegateHandle MapChanged;
		FDelegateHandle Added;
		FDelegateHandle Deleted;

		TSharedRef<SWidget> SeverityFilter(const EDreamCityDiagnosticSeverity Severity)
		{
			return SNew(SCheckBox)
				.IsChecked_Lambda([this, Severity]() { return Hidden.Contains(Severity) ? ECheckBoxState::Unchecked : ECheckBoxState::Checked; })
				.OnCheckStateChanged_Lambda([this, Severity](const ECheckBoxState State)
				{
					if (State == ECheckBoxState::Checked)
					{
						Hidden.Remove(Severity);
					}
					else
					{
						Hidden.Add(Severity);
					}
					Filter();
				})
				[
					SNew(STextBlock).Text_Lambda([this, Severity]()
					{
						const int32 Count = Diagnostics.FilterByPredicate([Severity](const FDiagnosticRow& Row) { return Row.Severity == Severity; }).Num();
						return FText::Format(LOCTEXT("SeverityCount", "{0} ({1})"), SeverityText(Severity), Count);
					})
					.ColorAndOpacity(SeverityColour(Severity))
				];
		}

		ADreamCityActor* ChosenActor() const
		{
			const TArray<TSharedPtr<FCityRow>> Chosen = CityList.IsValid() ? CityList->GetSelectedItems() : TArray<TSharedPtr<FCityRow>>();
			return Chosen.Num() == 1 ? Chosen[0]->Actor.Get() : nullptr;
		}

		bool HasCity() const
		{
			return ChosenActor() != nullptr;
		}

		FText DiagnosticsTitle() const
		{
			return DiagnosticsOf.IsEmpty() ? LOCTEXT("NoCity", "Choose a city to see what its last compile found")
				: FText::Format(LOCTEXT("FoundIn", "Found compiling {0}"), FText::FromString(DiagnosticsOf));
		}

		FReply OnCompile(const bool bBake)
		{
			if (ADreamCityActor* Actor = ChosenActor())
			{
				if (bBake)
				{
					BakeActor(*Actor);
				}
				else
				{
					CompileActor(*Actor);
				}
			}
			return FReply::Handled();
		}

		FReply OnOpenSource()
		{
			if (const ADreamCityActor* Actor = ChosenActor())
			{
				OpenSource(DreamCity::Project::ResolveCity(Actor->Source));
			}
			return FReply::Handled();
		}

		FReply OnSelect()
		{
			if (ADreamCityActor* Actor = ChosenActor(); Actor && GEditor)
			{
				GEditor->SelectNone(false, true);
				GEditor->SelectActor(Actor, true, true);
			}
			return FReply::Handled();
		}

		void OnCompiled(ADreamCityActor& Actor)
		{
			Refresh(&Actor == ChosenActor());
		}

		void OnMapChanged(uint32)
		{
			Refresh(true);
		}

		void OnActorAddedOrDeleted(AActor* Actor)
		{
			if (Actor && Actor->IsA<ADreamCityActor>())
			{
				Refresh(false);
			}
		}

		/** The cities of the editor's world, each keeping its row; the chosen city's diagnostics read again when asked. */
		void Refresh(const bool bDiagnostics)
		{
			const ADreamCityActor* WasChosen = ChosenActor();
			const TArray<TSharedPtr<FCityRow>> Before = MoveTemp(Cities);
			Cities.Reset();
			UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
			if (World)
			{
				TMap<const ADreamCityActor*, FString> Behind;
				for (const FDreamCityStaleCity& Stale : StaleCities(*World))
				{
					TArray<FString> Names;
					for (const FDreamCitySourceChange& Change : Stale.Changes)
					{
						Names.Add(Change.bMissing ? FString::Printf(TEXT("%s (gone)"), *Change.Source) : Change.Source);
					}
					Behind.Add(Stale.Actor.Get(), FString::Join(Names, TEXT(", ")));
				}
				for (TActorIterator<ADreamCityActor> It(World); It; ++It)
				{
					const ADreamCityActor* Actor = *It;
					const TSharedPtr<FCityRow>* Kept = Before.FindByPredicate([Actor](const TSharedPtr<FCityRow>& Row) { return Row->Actor.Get() == Actor; });
					const TSharedPtr<FCityRow> Row = Kept ? *Kept : MakeShared<FCityRow>();
					*Row = FCityRow();
					Row->Actor = *It;
					Row->Label = Actor->GetActorLabel();
					Row->Source = Actor->Source;
					const FDreamCityCompileRecord* Record = LastCompile(*Actor);
					if (Record)
					{
						for (const FDreamCityDiagnostic& Diagnostic : Record->Diagnostics)
						{
							Row->Errors += Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error ? 1 : 0;
							Row->Warnings += Diagnostic.Severity == EDreamCityDiagnosticSeverity::Warning ? 1 : 0;
						}
						Row->Compiled = FString::Printf(TEXT("%s, %.2f s"), *Record->When.ToString(TEXT("%H:%M:%S")), Record->Seconds);
					}
					else if (Actor->City)
					{
						Row->Errors = Actor->City->Errors;
						Row->Warnings = Actor->City->Warnings;
					}
					if (Record && !Record->bBuilt)
					{
						Row->State = EState::Broken;
					}
					else if (const FString* ChangedSince = Behind.Find(Actor))
					{
						Row->State = EState::Behind;
						Row->Behind = *ChangedSince;
					}
					else
					{
						Row->State = Actor->City ? EState::UpToDate : EState::NotCompiled;
					}
					Cities.Add(Row);
				}
			}
			CityList->RequestListRefresh();
			if (!WasChosen && Cities.Num() == 1)
			{
				CityList->SetSelection(Cities[0], ESelectInfo::Direct);
			}
			else if (bDiagnostics || ChosenActor() != WasChosen)
			{
				RefreshDiagnostics();
			}
		}

		void RefreshDiagnostics()
		{
			Diagnostics.Reset();
			DiagnosticsOf.Reset();
			if (const ADreamCityActor* Actor = ChosenActor())
			{
				DiagnosticsOf = Actor->GetActorLabel();
				if (const FDreamCityCompileRecord* Record = LastCompile(*Actor))
				{
					for (const FDreamCityDiagnostic& Diagnostic : Record->Diagnostics)
					{
						FDiagnosticRow& Row = Diagnostics.AddDefaulted_GetRef();
						Row.Severity = Diagnostic.Severity;
						Row.Code = Diagnostic.Code;
						Row.Message = Diagnostic.Message;
						Row.File = Diagnostic.File.IsEmpty() ? Record->File : FPaths::ConvertRelativePathToFull(Diagnostic.File);
						Row.Line = Diagnostic.Line;
						Row.Column = Diagnostic.Column;
						Row.Count = Diagnostic.Count;
					}
				}
				else if (!Actor->Source.IsEmpty())
				{
					Diagnostics = ReadReport(ReportPathOf(Actor->Source), Actor->City ? &Actor->City->Sources : nullptr);
				}
			}
			// Errors first, then warnings, each in the order found.
			Diagnostics.StableSort([](const FDiagnosticRow& A, const FDiagnosticRow& B) { return static_cast<uint8>(A.Severity) < static_cast<uint8>(B.Severity); });
			Filter();
		}

		void Filter()
		{
			Shown.Reset();
			for (const FDiagnosticRow& Row : Diagnostics)
			{
				if (Hidden.Contains(Row.Severity))
				{
					continue;
				}
				if (!Search.IsEmpty() && !Row.Message.Contains(Search) && !Row.Code.Contains(Search) && !Row.File.Contains(Search))
				{
					continue;
				}
				Shown.Add(MakeShared<FDiagnosticRow>(Row));
			}
			if (DiagnosticList.IsValid())
			{
				DiagnosticList->RequestListRefresh();
			}
		}
	};
}

namespace DreamCityEditor
{
	using namespace DreamCityPanelPrivate;

	void RegisterPanel()
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(PanelTabName, FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&)
		{
			return SNew(SDockTab).TabRole(ETabRole::NomadTab)[SNew(SDreamCityPanel)];
		}))
		.SetDisplayName(LOCTEXT("TabTitle", "Dream City"))
		.SetTooltipText(LOCTEXT("TabTip", "The cities of the level: whether each is up to date, and what its last compile found, each to its line"))
		.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory());
	}

	void UnregisterPanel()
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(PanelTabName);
		}
	}

	void OpenPanel()
	{
		FGlobalTabmanager::Get()->TryInvokeTab(PanelTabName);
	}
}

#undef LOCTEXT_NAMESPACE
