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
		// rendering here: the traffic and the crowd bring their own. And what the agents of a world share: one clock, finding
		// one another, the players' views, and events told as gameplay tags. And what runs a behaviour for each of them -- a
		// StateTree -- and what every behaviour can use, whatever it moves.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DeveloperSettings",
			"GameplayTags",
			"StateTreeModule",
			"PropertyBindingUtils",
			"DreamCityCore",
			"DreamCityElements",
			// The city on the navigation mesh: its roads and crossings marked on it.
			"NavigationSystem",
		});

		// A category of the gameplay debugger: the behaviour of the agent looked at.
		SetupGameplayDebuggerSupport(Target);
	}
}
