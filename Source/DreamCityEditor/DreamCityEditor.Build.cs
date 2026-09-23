// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityEditor : ModuleRules
{
	public DreamCityEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Editor-only tooling: the kit editor bound both ways to .dck files, the override workflow
		// (revert, adopt, detach), diagnostics that point back at source lines.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DreamCityCore",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"Slate",
			"SlateCore",
		});
	}
}
