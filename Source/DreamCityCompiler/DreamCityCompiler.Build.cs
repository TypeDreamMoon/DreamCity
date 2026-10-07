// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityCompiler : ModuleRules
{
	public DreamCityCompiler(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// dcc: text sources in (.dct, .dcg, .dck), compiled city data out. The front ends, the
		// scheduler that runs the layout stages in order, and the commandlet that runs the lot
		// headlessly all live here.
		//
		// UncookedOnly: a packaged game ships compiled city data, never the compiler.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DreamCityCore",
			"DreamCityGrammar",
			"DreamCityElements",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Projects",
		});
	}
}
