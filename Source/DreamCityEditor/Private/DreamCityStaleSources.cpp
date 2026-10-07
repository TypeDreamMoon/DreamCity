// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityStaleSources.h"

#include "Containers/Ticker.h"
#include "DirectoryWatcherModule.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityReevaluation.h"
#include "DreamCityWorldCompile.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Framework/Notifications/NotificationManager.h"
#include "HAL/FileManager.h"
#include "IDirectoryWatcher.h"
#include "Misc/Paths.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "DreamCityStaleSources"

namespace DreamCityStaleSourcesPrivate
{
	using namespace DreamCityEditor;

	bool IsSource(const FString& File)
	{
		const FString Extension = FPaths::GetExtension(File);
		return Extension.Equals(TEXT("dct"), ESearchCase::IgnoreCase) || Extension.Equals(TEXT("dcg"), ESearchCase::IgnoreCase)
			|| Extension.Equals(TEXT("dck"), ESearchCase::IgnoreCase);
	}

	/** Watches the package roots and the maps opened, and tells of the cities that fall behind. */
	class FWatch
	{
	public:
		FWatch()
		{
			MapOpened = FEditorDelegates::OnMapOpened.AddRaw(this, &FWatch::OnMapOpened);
			FDirectoryWatcherModule& Module = FModuleManager::LoadModuleChecked<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
			IDirectoryWatcher* Watcher = Module.Get();
			if (!Watcher)
			{
				return;
			}
			for (const TPair<FString, FString>& Root : FDreamCityPackages::Default().Roots)
			{
				const FString Directory = FPaths::ConvertRelativePathToFull(Root.Value);
				FDelegateHandle Handle;
				if (IFileManager::Get().DirectoryExists(*Directory)
					&& Watcher->RegisterDirectoryChangedCallback_Handle(Directory, IDirectoryWatcher::FDirectoryChanged::CreateRaw(this, &FWatch::OnDirectoryChanged), Handle))
				{
					Watches.Emplace(Directory, Handle);
				}
			}
		}

		~FWatch()
		{
			FEditorDelegates::OnMapOpened.Remove(MapOpened);
			FTSTicker::GetCoreTicker().RemoveTicker(Pending);
			FDirectoryWatcherModule* Module = FModuleManager::GetModulePtr<FDirectoryWatcherModule>(TEXT("DirectoryWatcher"));
			if (IDirectoryWatcher* Watcher = Module ? Module->Get() : nullptr)
			{
				for (const TPair<FString, FDelegateHandle>& Watch : Watches)
				{
					Watcher->UnregisterDirectoryChangedCallback_Handle(Watch.Key, Watch.Value);
				}
			}
		}

	private:
		FDelegateHandle MapOpened;
		TArray<TPair<FString, FDelegateHandle>> Watches;
		FTSTicker::FDelegateHandle Pending;

		/** For each city told of, by its asset: the bake and the changes it was told of. */
		TMap<FString, FString> Told;

		/** Whether what is pending follows a write, which a city drawn as a preview follows by compiling again. */
		bool bWritten = false;

		void OnMapOpened(const FString& Filename, bool bAsTemplate)
		{
			Schedule(false);
		}

		void OnDirectoryChanged(const TArray<FFileChangeData>& Changes)
		{
			if (Changes.ContainsByPredicate([](const FFileChangeData& Change) { return IsSource(Change.Filename); }))
			{
				Schedule(true);
			}
		}

		/** A burst of writes, an editor saving a file in several steps, is looked at once, a moment later. */
		void Schedule(const bool bAfterWrite)
		{
			bWritten |= bAfterWrite;
			if (Pending.IsValid())
			{
				return;
			}
			Pending = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([this](float)
			{
				Pending.Reset();
				const bool bFollow = bWritten;
				bWritten = false;
				Check(bFollow);
				return false;
			}), 0.5f);
		}

		void Check(const bool bFollow)
		{
			UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
			if (!World)
			{
				return;
			}
			// A city whose last compile failed kept its asset, and a source written back as it was matches that asset
			// again: it is tried again on every write, so what is fixed shows.
			if (bFollow)
			{
				for (TActorIterator<ADreamCityActor> It(World); It; ++It)
				{
					const FDreamCityCompileRecord* Record = LastCompile(**It);
					if (Record && !Record->bBuilt && It->bPreview && It->bRemakeWhenSourcesChange)
					{
						DreamCity::Reevaluation::MarkDirty(**It);
					}
				}
			}
			for (const FDreamCityStaleCity& Stale : StaleCities(*World))
			{
				ADreamCityActor* Actor = Stale.Actor.Get();
				if (!Actor || !Actor->City)
				{
					continue;
				}
				TArray<FString> Names;
				for (const FDreamCitySourceChange& Change : Stale.Changes)
				{
					Names.Add(Change.bMissing ? FString::Printf(TEXT("%s (gone)"), *Change.Source) : Change.Source);
				}
				// Live: a city drawn as a preview compiles again on the write, quietly; what it found is in Dream City.
				if (bFollow && Actor->bPreview && Actor->bRemakeWhenSourcesChange)
				{
					DreamCity::Reevaluation::MarkDirty(*Actor);
					continue;
				}
				const FString Key = FString::Printf(TEXT("%d:%s"), Actor->City->Revision, *FString::Join(Names, TEXT(",")));
				const FString City = Actor->City->GetPathName();
				if (Told.FindRef(City) == Key)
				{
					continue;
				}
				Told.Add(City, Key);

				FNotificationInfo Info(FText::Format(LOCTEXT("Stale", "{0} is out of date: {1} changed since it was baked"),
					FText::FromString(Actor->GetActorLabel()), FText::FromString(FString::Join(Names, TEXT(", ")))));
				const TWeakObjectPtr<ADreamCityActor> Weak = Actor;
				Info.Hyperlink = FSimpleDelegate::CreateLambda([Weak]()
				{
					if (ADreamCityActor* ToCompile = Weak.Get())
					{
						DreamCityEditor::CompileActor(*ToCompile);
					}
				});
				Info.HyperlinkText = LOCTEXT("Compile", "Compile it");
				Info.ExpireDuration = 10.0f;
				Info.bUseSuccessFailIcons = false;
				FSlateNotificationManager::Get().AddNotification(Info);
			}
		}
	};

	TUniquePtr<FWatch> Watch;
}

namespace DreamCityEditor
{
	TArray<FDreamCityStaleCity> StaleCities(UWorld& World, const FDreamCityProjectSources& Sources)
	{
		TArray<FDreamCityStaleCity> Out;
		for (TActorIterator<ADreamCityActor> It(&World); It; ++It)
		{
			if (!It->City || It->City->Sources.IsEmpty())
			{
				continue;
			}
			TArray<FDreamCitySourceChange> Changes = DreamCity::Project::ChangedSources(It->City->Sources, Sources);
			if (!Changes.IsEmpty())
			{
				Out.Add({ *It, MoveTemp(Changes) });
			}
		}
		return Out;
	}

	void RegisterStaleSourceWatch()
	{
		DreamCityStaleSourcesPrivate::Watch = MakeUnique<DreamCityStaleSourcesPrivate::FWatch>();
	}

	void UnregisterStaleSourceWatch()
	{
		DreamCityStaleSourcesPrivate::Watch.Reset();
	}
}

#undef LOCTEXT_NAMESPACE
