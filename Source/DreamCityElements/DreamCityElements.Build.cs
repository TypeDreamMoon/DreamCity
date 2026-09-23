// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityElements : ModuleRules
{
	public DreamCityElements(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The city elements: identity derivation, junction shaping, lot subdivision, zoning, building
		// expansion. Each one runs as a PCG element inside a graph and is also called directly by the
		// compiler, and both callers must get bit-identical results.
		//
		// Geometry comes from PCGEx: clusters from PCGExCore, planar faces and cells from PCGExGraphs.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"PCG",
			"DreamCityCore",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"PCGExCore",
			"PCGExGraphs",
		});
	}
}
