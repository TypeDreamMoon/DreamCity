// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityInteraction : ModuleRules
{
	public DreamCityInteraction(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Who uses the points of a world's cities and of what stands in them hand-placed -- the seats, the rails leant on, the
		// things used -- as it runs: one table of who holds each, reserved or in use, for the players, a story's people, a
		// game's characters and the crowds alike, so that nobody sits where someone else does; what a player is in front of; and
		// what is told as a point is taken, let go, taken from someone or lost. What the bake keeps of the points is
		// DreamCityElements'; the crowd, which walks its people to them, depends on this, never the other way.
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
			// What moves marked on the navigation as the game runs (DreamCityNavigationRuntime.h).
			"NavigationSystem",
		});
		// The Detour mesh a city's navigation mesh reads its pieces from (DreamCityRecastNavMesh.h).
		PrivateDependencyModuleNames.Add("Navmesh");
	}
}
