// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityLife : ModuleRules
{
	public DreamCityLife(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// A world's city life as it runs (Life.md): the shops as a game sets them over their hours and holds them open, kept
		// over a save; the shop's say on its doors among the interaction's door rules, and the doors told when the shops open
		// and shut. What a shop is and when it is open is DreamCityElements' (DreamCityLife.h), for anything to ask; this sits
		// above the agents and the interaction, which never depend on it.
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
			"DreamCityCrowd",
		});
	}
}
