// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityInteriors : ModuleRules
{
	public DreamCityInteriors(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The shops' rooms near the player, as the city runs (City.md, Rooms): grown on worker threads from what the city's asset
		// keeps, drawn a few pieces a frame, let go once left behind; their shops' fronts shown through as glass, a light in each,
		// what is sat on and used in them among the points the world's interaction keeps, their doors answered for while they are
		// made, and their coming and going told. It stands over the elements, the agents and the interaction, which know nothing
		// of it; and over the city's life, whose shops it holds open while a player is still in their room after hours.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayTags",
			"DreamCityCore",
			"DreamCityGrammar",
			"DreamCityElements",
			"DreamCityAgents",
			"DreamCityInteraction",
		});
		PrivateDependencyModuleNames.AddRange(new string[] { "DreamCityLife" });
	}
}
