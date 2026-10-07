// Copyright DreamMoon. All Rights Reserved.

#include "KitEditor/DreamCityKitEditorTab.h"

#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "KitEditor/SDreamCityKitEditor.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "DreamCityKitEditor"

namespace DreamCity::KitEditor
{
	const FName TabName(TEXT("DreamCityKits"));

	namespace
	{
		TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args)
		{
			return SNew(SDockTab)
				.TabRole(ETabRole::NomadTab)
				[
					SNew(SDreamCityKitEditor)
				];
		}
	}

	void RegisterTab()
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabName, FOnSpawnTab::CreateStatic(&SpawnTab))
			.SetDisplayName(LOCTEXT("TabTitle", "Dream City Kits"))
			.SetTooltipText(LOCTEXT("TabTooltip", "The kits of the .dck files under the package roots, edited in their text"))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
			.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "ClassIcon.StaticMesh"));
	}

	void UnregisterTab()
	{
		if (FSlateApplication::IsInitialized())
		{
			FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(TabName);
		}
	}
}

#undef LOCTEXT_NAMESPACE
