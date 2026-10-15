// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityAgents : ModuleRules
{
	public DreamCityAgents(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// What the city's traffic and its people share at run time: the lanes and walkways a baked city keeps, made into
		// graphs to move along and ask of; the step agents are moved at; the pool they are kept in; and how near the
		// players they are, which decides what each is -- lines of numbers far off, actors near. No physics and no
		// rendering here: the traffic and the crowd bring their own.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DreamCityCore",
			"DreamCityElements",
		});
	}
}
