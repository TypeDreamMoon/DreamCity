// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCitySmartObjectsEditor : ModuleRules
{
	public DreamCitySmartObjectsEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "UnrealEd", "AssetRegistry", "SmartObjectsModule", "DreamCityElements", "DreamCitySmartObjects" });
	}
}
