// Copyright DreamMoon. All Rights Reserved.

#include "Audit/DreamCityAuditTab.h"

#include "Audit/SDreamCityAudit.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Docking/TabManager.h"
#include "HAL/IConsoleManager.h"
#include "Styling/AppStyle.h"
#include "Widgets/Docking/SDockTab.h"
#include "WorkspaceMenuStructure.h"
#include "WorkspaceMenuStructureModule.h"

#define LOCTEXT_NAMESPACE "DreamCityAudit"

namespace DreamCity::AuditPanel
{
	const FName TabName(TEXT("DreamCityAudit"));

	namespace
	{
		TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args)
		{
			return SNew(SDockTab)
				.TabRole(ETabRole::NomadTab)
				[
					SNew(SDreamCityAudit)
				];
		}

		/** The same from the console, or from -ExecCmds. */
		FAutoConsoleCommand OpenTabCommand(
			TEXT("DreamCity.Audit"),
			TEXT("Opens the Dream City Audit tab: what the level's city holds, and what of it no one can see."),
			FConsoleCommandDelegate::CreateLambda([] { FGlobalTabmanager::Get()->TryInvokeTab(FTabId(TabName)); }));
	}

	void RegisterTab()
	{
		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(TabName, FOnSpawnTab::CreateStatic(&SpawnTab))
			.SetDisplayName(LOCTEXT("TabTitle", "Dream City Audit"))
			.SetTooltipText(LOCTEXT("TabTooltip", "What a city holds, by mesh, slot, source and cell, and what of it is hidden; a hidden piece clicked takes the viewports to it"))
			.SetGroup(WorkspaceMenu::GetMenuStructure().GetToolsCategory())
			.SetIcon(FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.Tabs.StatsViewer"));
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
