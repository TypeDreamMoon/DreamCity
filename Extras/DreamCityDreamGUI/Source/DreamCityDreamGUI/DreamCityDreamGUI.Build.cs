// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityDreamGUI : ModuleRules
{
	public DreamCityDreamGUI(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "DreamCityCore", "DreamCityElements" });
		PrivateDependencyModuleNames.AddRange(new string[] { "DreamGUI", "DreamCityGrammar", "DreamCityInteraction" });
	}
}
