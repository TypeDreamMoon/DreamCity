// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavigation.h"
#include "DreamCityNavMarks.h"
#include "Modules/ModuleManager.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "DreamCityAgentsDebugger.h"
#include "DreamCityFarDebugger.h"
#include "GameplayDebugger.h"
#endif

class FDreamCityAgentsModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		// The areas the cells' navigation marks are of (Navigation.md, What each part is).
		DreamCity::Navigation::SetAreas(UDreamCityNavAreaRoad::StaticClass(), UDreamCityNavAreaCrossing::StaticClass(), UDreamCityNavAreaLift::StaticClass());
#if WITH_GAMEPLAY_DEBUGGER
		IGameplayDebugger& Debugger = IGameplayDebugger::Get();
		Debugger.RegisterCategory(Category, IGameplayDebugger::FOnGetCategory::CreateStatic(&FDreamCityAgentsDebuggerCategory::MakeInstance),
			EGameplayDebuggerCategoryState::EnabledInGameAndSimulate);
		// What the baked cities' far views cost (Far.md, What it costs).
		Debugger.RegisterCategory(FarCategory, IGameplayDebugger::FOnGetCategory::CreateStatic(&FDreamCityFarDebuggerCategory::MakeInstance),
			EGameplayDebuggerCategoryState::Disabled);
		Debugger.NotifyCategoriesChanged();
#endif
	}

	virtual void ShutdownModule() override
	{
		DreamCity::Navigation::SetAreas(nullptr, nullptr, nullptr);
#if WITH_GAMEPLAY_DEBUGGER
		if (IGameplayDebugger::IsAvailable())
		{
			IGameplayDebugger& Debugger = IGameplayDebugger::Get();
			Debugger.UnregisterCategory(Category);
			Debugger.UnregisterCategory(FarCategory);
			Debugger.NotifyCategoriesChanged();
		}
#endif
	}

private:
	const FName Category = TEXT("DreamCity");
	const FName FarCategory = TEXT("DreamCityFar");
};

IMPLEMENT_MODULE(FDreamCityAgentsModule, DreamCityAgents);
