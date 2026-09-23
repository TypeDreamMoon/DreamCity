// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

/*
 * The test host's only module, and it does nothing.
 *
 * A project needs a primary game module to be a code project, and a code project is what gives the
 * host its own DreamCityTestHostEditor target -- which is what builds DreamCity and the PCGEx fork
 * sitting in Plugins/. Everything the tests need comes from the plugins themselves.
 *
 * It depends on no more than a module has to: a dependency here would be a second, silent way for a
 * plugin's own dependencies to be satisfied, and the host exists partly to prove DreamCity declares
 * everything it uses.
 */
public class DreamCityTestHost : ModuleRules
{
	public DreamCityTestHost(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
	}
}
