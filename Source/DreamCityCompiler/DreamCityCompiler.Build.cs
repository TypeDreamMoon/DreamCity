// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityCompiler : ModuleRules
{
	public DreamCityCompiler(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// dcc: text sources in (.dct, .dcg, .dck), compiled city data out: the front ends, the
		// project compile, the bake, and reading a level's splines. Putting a city into a level --
		// the commandlet, a city actor's Compile -- is the editor module's.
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
			"Json",
			"AssetRegistry",
			"GeometryCore",
			"DynamicMesh",
			"MeshBuilder",
			"MeshDescription",
			"StaticMeshDescription",
		});
	}
}
