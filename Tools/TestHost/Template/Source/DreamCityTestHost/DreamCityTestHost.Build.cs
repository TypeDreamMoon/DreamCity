// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

/*
 * The test host's only module. It does nothing but the smoke run of a game over a city
 * (DreamCitySmokeRun.h), which -DreamCitySmoke=<seconds> starts and nothing else does.
 *
 * A project needs a primary game module to be a code project, and a code project is what gives the
 * host its own DreamCityTestHostEditor target -- which is what builds DreamCity and the PCGEx fork
 * sitting in Plugins/. Everything the tests need comes from the plugins themselves.
 *
 * It depends on no more than it has to: a dependency here would be a second, silent way for a
 * plugin's own dependencies to be satisfied, and the host exists partly to prove DreamCity declares
 * everything it uses. Beside the engine's, the smoke run needs the module it drives, DreamCity's own
 * DreamCityElements, and what it measures with: RenderCore and RHI for the frame's times, Json for
 * its report.
 */
public class DreamCityTestHost : ModuleRules
{
	public DreamCityTestHost(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		PrivateDependencyModuleNames.AddRange(new string[] { "DreamCityElements", "RenderCore", "RHI", "Json" });
	}
}
