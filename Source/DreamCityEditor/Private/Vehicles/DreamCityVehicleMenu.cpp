// Copyright DreamMoon. All Rights Reserved.

#include "AssetRegistry/AssetData.h"
#include "ContentBrowserMenuContexts.h"
#include "Engine/SkeletalMesh.h"
#include "Logging/MessageLog.h"
#include "Misc/ScopedSlowTask.h"
#include "ToolMenus.h"
#include "Vehicles/DreamCityVehicleImport.h"

#define LOCTEXT_NAMESPACE "DreamCityVehicle"

namespace DreamCityVehicleMenuPrivate
{
	const FName OwnerName(TEXT("DreamCityVehicle"));
	FDelegateHandle MenusStarted;

	/** Makes what the traffic needs of each mesh as the commandlet does by default, saved, and says in the message log what it did. */
	void MakeVehicles(const TArray<USkeletalMesh*>& Meshes)
	{
		using namespace DreamCity::Vehicles;
		FScopedSlowTask Task(static_cast<float>(Meshes.Num()), LOCTEXT("Making", "Making DreamCity vehicles"));
		Task.MakeDialog();
		FMessageLog Log(TEXT("DreamCity"));
		Log.NewPage(LOCTEXT("Page", "Make DreamCity Vehicle"));
		bool bFailed = false;
		for (USkeletalMesh* Mesh : Meshes)
		{
			Task.EnterProgressFrame(1.0f);
			TArray<FDreamCityDiagnostic> Diagnostics;
			FMade Made;
			const bool bMade = Make(*Mesh, FOptions(), Made, Diagnostics) && Save(Made.Assets);
			bFailed |= !bMade;
			for (const FDreamCityDiagnostic& Diagnostic : Diagnostics)
			{
				if (Diagnostic.Severity == EDreamCityDiagnosticSeverity::Error)
				{
					Log.Error(FText::FromString(Diagnostic.ToString()));
				}
				else
				{
					Log.Warning(FText::FromString(Diagnostic.ToString()));
				}
			}
			for (const FString& Line : Made.Lines)
			{
				Log.Info(FText::FromString(Line));
			}
		}
		Log.Open(bFailed ? EMessageSeverity::Error : EMessageSeverity::Info, /*bForce*/ true);
	}

	void ExtendMenus()
	{
		const FToolMenuOwnerScoped Owner(OwnerName);
		UToolMenu* Menu = UToolMenus::Get()->ExtendMenu(TEXT("ContentBrowser.AssetContextMenu.SkeletalMesh"));
		if (!Menu)
		{
			return;
		}
		FToolUIAction Action;
		Action.ExecuteAction = FToolMenuExecuteAction::CreateLambda([](const FToolMenuContext& Context)
		{
			TArray<USkeletalMesh*> Meshes;
			if (const UContentBrowserAssetContextMenuContext* Assets = Context.FindContext<UContentBrowserAssetContextMenuContext>())
			{
				for (const FAssetData& Asset : Assets->SelectedAssets)
				{
					if (USkeletalMesh* Mesh = Asset.IsInstanceOf(USkeletalMesh::StaticClass()) ? Cast<USkeletalMesh>(Asset.GetAsset()) : nullptr)
					{
						Meshes.Add(Mesh);
					}
				}
			}
			MakeVehicles(Meshes);
		});
		FToolMenuSection& Section = Menu->FindOrAddSection(TEXT("DreamCity"), LOCTEXT("Section", "Dream City"));
		Section.AddMenuEntry(TEXT("DreamCityMakeVehicle"), LOCTEXT("Make", "Make DreamCity Vehicle"),
			LOCTEXT("MakeTip", "From a vehicle made as DreamCity's are made, make beside it what the traffic needs of it: its physics asset, its wheels, a Chaos vehicle "
				"Blueprint and the static mesh it is drawn with far off; and say in the message log the line a traffic's Vehicles takes for it."),
			FSlateIcon(), Action);
	}
}

namespace DreamCityEditor
{
	void RegisterVehicleMenu()
	{
		using namespace DreamCityVehicleMenuPrivate;
		MenusStarted = UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&ExtendMenus));
	}

	void UnregisterVehicleMenu()
	{
		using namespace DreamCityVehicleMenuPrivate;
		if (UToolMenus::TryGet())
		{
			UToolMenus::UnRegisterStartupCallback(MenusStarted);
			UToolMenus::UnregisterOwner(OwnerName);
		}
	}
}

#undef LOCTEXT_NAMESPACE
