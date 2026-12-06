// Copyright DreamMoon. All Rights Reserved.

using System.IO;
using UnrealBuildTool;

public class DreamCityShaders : ModuleRules
{
	public DreamCityShaders(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The plugin's shaders: loaded at PostConfigInit, before any material or global shader is compiled, so its virtual
		// shader directory (/Plugin/DreamCity, the plugin's Shaders) is there for both. It holds what must load that early
		// alone -- the directory's mapping, the trodden ground's compute shader and the call that adds its pass -- and
		// depends on nothing of the plugin's; the rest of the trodden ground is DreamCityElements'.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"RenderCore",
			"RHI",
		});
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Projects",
		});

		// The trodden ground's rules, one file the compute shader, the materials and the CPU's twin all include
		// (DreamCityTrailsRules.ush; C++ through DreamCityTrailsRulesCpp.h).
		PublicIncludePaths.Add(Path.Combine(PluginDirectory, "Shaders", "Shared"));
	}
}
