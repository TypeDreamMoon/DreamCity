// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityCrowd : ModuleRules
{
	public DreamCityCrowd(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The city's people: walking its walkways a fixed step at a time, over its roads as the traffic's lights and gaps let
		// them, round the players; and the component that keeps them going in a world, draws them, and makes those near the
		// players actors a car can knock down.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DreamCityCore",
			"DreamCityElements",
			"DreamCityAgents",
			// The points people sit on, lean on and stand at, held in the one table of the world's.
			"DreamCityInteraction",
			"StateTreeModule",
			"PropertyBindingUtils",
			"DreamCityTraffic",
			// A stimulus's tag, in what a behaviour is asked of one.
			"GameplayTags",
		});

		// The way back to the walkways from off them, over the world's navigation mesh.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"NavigationSystem",
		});
	}
}
