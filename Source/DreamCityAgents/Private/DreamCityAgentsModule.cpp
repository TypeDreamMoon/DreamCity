// Copyright DreamMoon. All Rights Reserved.

#include "Modules/ModuleManager.h"

#if WITH_GAMEPLAY_DEBUGGER
#include "DreamCityAgentsDebugger.h"
#include "GameplayDebugger.h"
#endif

class FDreamCityAgentsModule final : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
#if WITH_GAMEPLAY_DEBUGGER
		IGameplayDebugger& Debugger = IGameplayDebugger::Get();
		Debugger.RegisterCategory(Category, IGameplayDebugger::FOnGetCategory::CreateStatic(&FDreamCityAgentsDebuggerCategory::MakeInstance),
			EGameplayDebuggerCategoryState::EnabledInGameAndSimulate);
		Debugger.NotifyCategoriesChanged();
#endif
	}

	virtual void ShutdownModule() override
	{
#if WITH_GAMEPLAY_DEBUGGER
		if (IGameplayDebugger::IsAvailable())
		{
			IGameplayDebugger& Debugger = IGameplayDebugger::Get();
			Debugger.UnregisterCategory(Category);
			Debugger.NotifyCategoriesChanged();
		}
#endif
	}

private:
	const FName Category = TEXT("DreamCity");
};

IMPLEMENT_MODULE(FDreamCityAgentsModule, DreamCityAgents);
