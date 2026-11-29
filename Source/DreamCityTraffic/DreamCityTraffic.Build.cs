// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityTraffic : ModuleRules
{
	public DreamCityTraffic(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The city's traffic: vehicles moved along its lanes a fixed step at a time, through junctions run by lights, round
		// the players; and the component that keeps them going in a world and draws them.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DreamCityCore",
			"DreamCityElements",
			"DreamCityAgents",
			"StateTreeModule",
			"PropertyBindingUtils",
			"GameplayTags",
		});

		// The vehicle that needs nothing but a mesh slides on a frictionless body of its own, driven each step of the physics
		// scene.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"PhysicsCore",
			"Chaos",
		});
	}
}
