// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCitySmartObjects : ModuleRules
{
	public DreamCitySmartObjects(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "DeveloperSettings", "GameplayTags", "SmartObjectsModule", "DreamCityCore", "DreamCityElements", "DreamCityInteraction" });
		PrivateDependencyModuleNames.AddRange(new string[] { "DreamCityGrammar", "WorldConditions" });
	}
}
