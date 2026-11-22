// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityActor.h"
#include "DreamCityBehaviourChecks.h"
#include "DreamCityCellBake.h"
#include "DreamCityFarCellsBuild.h"
#include "DreamCityHandEditsTab.h"
#include "DreamCityIdentityTools.h"
#include "DreamCityLandscapeWrite.h"
#include "DreamCityLevelWatch.h"
#include "DreamCityNavigationBuilder.h"
#include "DreamCityPanel.h"
#include "DreamCityPlotClaims.h"
#include "DreamCityPlotDetails.h"
#include "DreamCityPreviewGuard.h"
#include "DreamCityReevaluation.h"
#include "DreamCitySeamsReport.h"
#include "DreamCitySmallRoads.h"
#include "DreamCitySpotVisualizer.h"
#include "DreamCityStaleSources.h"
#include "DreamCityStationHandles.h"
#include "DreamCityWorldCompile.h"
#include "DreamCityZoneDetails.h"
#include "EditorModeRegistry.h"
#include "Audit/DreamCityAuditTab.h"
#include "KitEditor/DreamCityKitEditorTab.h"
#include "MessageLogModule.h"
#include "Modules/ModuleManager.h"
#include "Paint/DreamCityPaintMode.h"
#include "Roads/DreamCityRoadsMode.h"
#include "Styling/AppStyle.h"
#include "Vehicles/DreamCityVehicleImport.h"
#include "Weathered/DreamCityWeathering.h"

#define LOCTEXT_NAMESPACE "DreamCityEditor"

class FDreamCityEditorModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FMessageLogModule& MessageLog = FModuleManager::LoadModuleChecked<FMessageLogModule>(TEXT("MessageLog"));
		FMessageLogInitializationOptions Options;
		Options.bShowPages = true;
		Options.bAllowClear = true;
		MessageLog.RegisterLogListing(TEXT("DreamCity"), LOCTEXT("Log", "Dream City"), Options);
		ADreamCityActor::CompileHandler = [](ADreamCityActor& Actor) { DreamCityEditor::CompileActor(Actor); };
		ADreamCityActor::BakeHandler = [](ADreamCityActor& Actor) { DreamCityEditor::BakeActor(Actor); };
		ADreamCityActor::LandscapeHandler = [](ADreamCityActor& Actor) { DreamCityEditor::WriteActorToLandscape(Actor); };
		ADreamCityActor::SeamsHandler = [](ADreamCityActor& Actor) { DreamCityEditor::ReportSeams(Actor); };
		ADreamCityActor::FarCellsHandler = [](ADreamCityActor& Actor) { DreamCityEditor::BuildFarCells(Actor); };
		ADreamCityActor::NavigationHandler = [](ADreamCityActor& Actor) { DreamCityEditor::Navigation::BuildFromEditor(Actor); };
		ADreamCityActor::LetGoRoadsHandler = [](ADreamCityActor& Actor) { DreamCityEditor::LetKeptSmallRoadsGo(Actor); };
		// A city whose preview is off is baked into cells: those are what it is made again into. Following a change, it
		// is made quietly: no progress shown, nothing to the message log, every frame of a drag.
		DreamCity::Reevaluation::SetHandler([](ADreamCityActor& Actor)
		{
			if (Actor.bPreview)
			{
				DreamCityEditor::CompileActor(Actor, true);
			}
			else
			{
				DreamCityEditor::BakeActor(Actor, true);
			}
		});
		DreamCityEditor::RegisterPreviewGuard();
		DreamCityEditor::RegisterHandEditsTab();
		DreamCityEditor::RegisterPanel();
		DreamCityEditor::RegisterIdentityTools();
		DreamCityEditor::RegisterWeatheredMenu();
		DreamCityEditor::RegisterVehicleMenu();
		DreamCityEditor::RegisterZoneDetails();
		DreamCityEditor::RegisterPlotDetails();
		DreamCityEditor::RegisterBehaviourChecks();
		DreamCity::KitEditor::RegisterTab();
		DreamCity::AuditPanel::RegisterTab();
		FEditorModeRegistry::Get().RegisterMode<FDreamCityPaintMode>(FDreamCityPaintMode::Id, LOCTEXT("PaintMode", "Dream City Paint"),
			FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.MeshPaintMode", "LevelEditor.MeshPaintMode.Small"), true, 6000);
			FEditorModeRegistry::Get().RegisterMode<FDreamCityRoadsMode>(FDreamCityRoadsMode::Id, LOCTEXT("RoadsMode", "Dream City Roads"),
				FSlateIcon(FAppStyle::GetAppStyleSetName(), "LevelEditor.GeometryMode", "LevelEditor.GeometryMode.Small"), true, 6001);
		// A commandlet compiles what it is told to; only someone at the editor wants to hear a city fell behind.
		if (!IsRunningCommandlet())
		{
			DreamCityEditor::RegisterStaleSourceWatch();
			DreamCityEditor::RegisterLevelWatch();
			DreamCityEditor::RegisterPlotClaims();
			DreamCityEditor::RegisterStationHandles();
			DreamCityEditor::RegisterSpotVisualizer();
		}
	}

	virtual void ShutdownModule() override
	{
		DreamCityEditor::UnregisterStationHandles();
		DreamCityEditor::UnregisterSpotVisualizer();
		DreamCityEditor::UnregisterWeatheredMenu();
		DreamCityEditor::UnregisterVehicleMenu();
		DreamCityEditor::UnregisterPlotClaims();
		DreamCityEditor::UnregisterLevelWatch();
		DreamCityEditor::UnregisterStaleSourceWatch();
		DreamCity::KitEditor::UnregisterTab();
		DreamCity::AuditPanel::UnregisterTab();
		FEditorModeRegistry::Get().UnregisterMode(FDreamCityPaintMode::Id);
		FEditorModeRegistry::Get().UnregisterMode(FDreamCityRoadsMode::Id);
		ADreamCityActor::CompileHandler = nullptr;
		ADreamCityActor::BakeHandler = nullptr;
		ADreamCityActor::LandscapeHandler = nullptr;
		ADreamCityActor::SeamsHandler = nullptr;
		ADreamCityActor::FarCellsHandler = nullptr;
		ADreamCityActor::NavigationHandler = nullptr;
		ADreamCityActor::LetGoRoadsHandler = nullptr;
		DreamCity::Reevaluation::SetHandler(nullptr);
		DreamCityEditor::UnregisterPreviewGuard();
		DreamCityEditor::ShutdownCellBake();
		DreamCityEditor::UnregisterHandEditsTab();
		DreamCityEditor::UnregisterPanel();
		DreamCityEditor::UnregisterIdentityTools();
		DreamCityEditor::UnregisterZoneDetails();
		DreamCityEditor::UnregisterPlotDetails();
		DreamCityEditor::UnregisterBehaviourChecks();
		if (FMessageLogModule* MessageLog = FModuleManager::GetModulePtr<FMessageLogModule>(TEXT("MessageLog")))
		{
			MessageLog->UnregisterLogListing(TEXT("DreamCity"));
		}
	}
};

IMPLEMENT_MODULE(FDreamCityEditorModule, DreamCityEditor);

#undef LOCTEXT_NAMESPACE
