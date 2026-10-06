// Copyright DreamMoon. All Rights Reserved.

#include "Interfaces/IPluginManager.h"
#include "Misc/AutomationTest.h"
#include "Modules/ModuleManager.h"

#if WITH_DEV_AUTOMATION_TESTS

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityModulesLoadTest, "DreamCity.Smoke.ModulesLoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityModulesLoadTest::RunTest(const FString& Parameters)
{
	// The plugin's own modules, then the PCGEx modules the elements are built on. A module missing
	// here usually means the plugin failed to load as a whole, and the log says why.
	static const TCHAR* const ModuleNames[] =
	{
		TEXT("DreamCityCore"),
		TEXT("DreamCityGrammar"),
		TEXT("DreamCityElements"),
		TEXT("DreamCityCompiler"),
		TEXT("DreamCityTests"),
		TEXT("PCGExCore"),
		TEXT("PCGExGraphs"),
	};
	for (const TCHAR* ModuleName : ModuleNames)
	{
		TestTrue(FString::Printf(TEXT("%s is loaded"), ModuleName), FModuleManager::Get().IsModuleLoaded(ModuleName));
	}

	if (GIsEditor)
	{
		TestTrue(TEXT("DreamCityEditor is loaded"), FModuleManager::Get().IsModuleLoaded(TEXT("DreamCityEditor")));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FDreamCityPluginsEnabledTest, "DreamCity.Smoke.PluginsEnabled",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::EngineFilter)

bool FDreamCityPluginsEnabledTest::RunTest(const FString& Parameters)
{
	// DreamCity builds on PCGEx and on the engine's PCG; both have to be mounted for the elements to
	// register.
	for (const TCHAR* PluginName : { TEXT("DreamCity"), TEXT("PCGExtendedToolkit"), TEXT("PCG") })
	{
		const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(PluginName);
		if (TestNotNull(FString::Printf(TEXT("%s is known to the plugin manager"), PluginName), Plugin.Get()))
		{
			TestTrue(FString::Printf(TEXT("%s is enabled"), PluginName), Plugin->IsEnabled());
		}
	}
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
