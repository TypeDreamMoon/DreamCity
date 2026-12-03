// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityTests : ModuleRules
{
	public DreamCityTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Every automated test of the plugin and the fixtures they share. Tests drive PCGEx directly
		// (clusters, planar faces, and whole elements run without a graph) as well as through DreamCity's
		// own modules, so they link both.
		//
		// UncookedOnly, not Editor: an Editor module is not loaded when the editor binary runs with
		// -game, and a runtime check of streaming and runtime generation will run in exactly that
		// process. A packaged game never carries this module.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"GameplayTags",
			"StateTreeModule",
			"Projects",
			"Json",
			"MeshDescription",
			"GeometryCore",
			"GeometryAlgorithms",
			"GeometryFramework",
			"StaticMeshDescription",
			"PCG",
			"PCGExCore",
			"PCGExFoundations",
			"PCGExBlending",
			"PCGExGraphs",
			"PCGExElementsClusters",
			"PCGExElementsPathfinding",
			"PCGExElementsClipper2",
			"DreamCityCore",
			"DreamCityGrammar",
			"DreamCityElements",
			// The fallen leaves' systems (DreamCityLeavesAssetsTests.cpp).
			"Niagara",
			"DreamCityAgents",
			"NavigationSystem",
			"DreamCityInteraction",
			"DreamCityInteriors",
			"DreamCityTraffic",
			"DreamCityTrafficChaos",
			"DreamCityCrowd",
			"DreamCityLife",
			"ChaosVehicles",
			"ChaosVehiclesCore",
			// Whether a world's physics step is running (DreamCityTestStepCar.h).
			"PhysicsCore",
			"DreamCityCompiler",
		});
	}
}
