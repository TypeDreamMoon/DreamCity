// Copyright DreamMoon. All Rights Reserved.

#include "AssetRegistry/AssetData.h"
#include "ContentBrowserMenuContexts.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Logging/MessageLog.h"
#include "Misc/ScopedSlowTask.h"
#include "ToolMenus.h"
#include "Weathered/DreamCityWeathering.h"

#define LOCTEXT_NAMESPACE "DreamCityWeathered"

namespace DreamCityWeatheredMenuPrivate
{
	const FName OwnerName(TEXT("DreamCityWeathered"));
	FDelegateHandle MenusStarted;

	/** Hooks Meshes up as the commandlet does by default, and says in the message log what it did. */
	void HookUp(const TArray<UObject*>& Meshes)
	{
		FScopedSlowTask Task(1.0f, LOCTEXT("Hooking", "Hooking meshes up to the season and the weather"));
		Task.MakeDialog();
		const DreamCity::Weathering::FPropResult Result = DreamCity::Weathering::HookUp(Meshes, DreamCity::Weathering::FPropOptions());
		FMessageLog Log(TEXT("DreamCity"));
		Log.NewPage(LOCTEXT("Page", "Hook Up Season and Weather"));
		for (const FString& Line : Result.Lines)
		{
			Log.Info(FText::FromString(Line));
		}
		if (Result.bFailed)
		{
			Log.Error(LOCTEXT("Failed", "Some materials could not be copied, or a package did not save: see the output log."));
		}
		Log.Open(Result.bFailed ? EMessageSeverity::Error : EMessageSeverity::Info, /*bForce*/ true);
	}

	FToolUIAction ActionFor(TFunction<TArray<UObject*>(const FToolMenuContext&)> MeshesOf)
	{
		FToolUIAction Action;
		Action.ExecuteAction = FToolMenuExecuteAction::CreateLambda([MeshesOf](const FToolMenuContext& Context)
		{
			HookUp(MeshesOf(Context));
		});
		return Action;
	}

	void AddEntry(UToolMenu& Menu, TFunction<TArray<UObject*>(const FToolMenuContext&)> MeshesOf)
	{
		FToolMenuSection& Section = Menu.FindOrAddSection(TEXT("DreamCity"), LOCTEXT("Section", "Dream City"));
		Section.AddMenuEntry(TEXT("DreamCityHookUpWeather"), LOCTEXT("HookUp", "Hook Up Season and Weather"),
			LOCTEXT("HookUpTip", "Copy the materials on these meshes to take the city's season and weather -- leaves following the season, every other slot as wet as "
				"it faces the sky and snowed on from above -- and give the meshes the copies. Only the project's own meshes; the original materials are left as they are."),
			FSlateIcon(), ActionFor(MeshesOf));
	}

	void ExtendMenus()
	{
		const FToolMenuOwnerScoped Owner(OwnerName);
		const auto SelectedMeshes = [](const FToolMenuContext& Context)
		{
			TArray<UObject*> Meshes;
			if (const UContentBrowserAssetContextMenuContext* Assets = Context.FindContext<UContentBrowserAssetContextMenuContext>())
			{
				for (const FAssetData& Asset : Assets->SelectedAssets)
				{
					if (Asset.IsInstanceOf(UStaticMesh::StaticClass()) || Asset.IsInstanceOf(USkeletalMesh::StaticClass()))
					{
						if (UObject* Mesh = Asset.GetAsset())
						{
							Meshes.Add(Mesh);
						}
					}
				}
			}
			return Meshes;
		};
		for (const TCHAR* Name : { TEXT("ContentBrowser.AssetContextMenu.StaticMesh"), TEXT("ContentBrowser.AssetContextMenu.SkeletalMesh") })
		{
			if (UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(Name))
			{
				AddEntry(*Menu, SelectedMeshes);
			}
		}
		if (UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("ContentBrowser.FolderContextMenu")))
		{
			AddEntry(*Menu, [](const FToolMenuContext& Context)
			{
				TArray<UObject*> Meshes;
				if (const UContentBrowserFolderContext* Folders = Context.FindContext<UContentBrowserFolderContext>())
				{
					for (const FString& Folder : Folders->GetSelectedPackagePaths())
					{
						Meshes.Append(DreamCity::Weathering::MeshesIn(Folder));
					}
				}
				return Meshes;
			});
		}
	}
}

namespace DreamCityEditor
{
	void RegisterWeatheredMenu()
	{
		using namespace DreamCityWeatheredMenuPrivate;
		MenusStarted = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&ExtendMenus));
	}

	void UnregisterWeatheredMenu()
	{
		using namespace DreamCityWeatheredMenuPrivate;
		if (UToolMenus::TryGet())
		{
			UToolMenus::UnRegisterStartupCallback(MenusStarted);
			UToolMenus::UnregisterOwner(OwnerName);
		}
	}
}

#undef LOCTEXT_NAMESPACE
