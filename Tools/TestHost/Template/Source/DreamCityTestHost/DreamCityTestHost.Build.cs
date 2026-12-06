// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

/*
 * The test host's only module, and the tools DreamCity is tried with:
 *
 *   - the smoke run of a game over a city (DreamCitySmokeRun.h), which only -DreamCitySmoke=<seconds> starts;
 *   - a tour of a map's places for pictures of them (DreamCityShotTour.h), which only -DreamCityShots=<file> starts --
 *     its traffic and people, its cars and their wheels, the city's night and its leaves, as it says;
 *   - commandlets: one that sets a map's game mode override (DreamCityMapGameModeCommandlet.h), one that draws a baked
 *     city from above into a picture (DreamCityPlanCommandlet.h), one that times a city made again as the editor makes
 *     it when a source changes (DreamCityRemakeCommandlet.h), one that imports a folder of FBX files as a kit's meshes
 *     (DreamCityImportMeshesCommandlet.h), one that lights a baked city's map for a mood (DreamCityMoodCommandlet.h), one
 *     that gives a city's map the host's look -- fog, clouds, grading (DreamCityLookCommandlet.h), one that takes a
 *     machine's paths out of assets' metadata (DreamCityScrubPathsCommandlet.h), and one that lays a landscape of hills
 *     under a city's map and writes the city into it (DreamCityLandscapeCommandlet.h);
 *   - tests that play a city in the editor (DreamCityPlayInEditorTest.cpp), one of them an ambulance with a body sent where
 *     one once stuck (DreamCityStuckPlaceBodyTest.cpp);
 *   - a placeholder player that sits on what is before it, and poses of the mannequins made by code for it and for the
 *     crowd's people near the players (DreamCityTestPlayer.h, DreamCityTestPoses.h), which only -DreamCityPoses or
 *     -DreamCitySitDemo= puts to work.
 *
 * A project needs a primary game module to be a code project, and a code project is what gives the host its own
 * DreamCityTestHostEditor target -- which is what builds DreamCity and the PCGEx fork sitting in Plugins/.
 *
 * It depends on no more than its tools use: a dependency here would be a second, silent way for a plugin's own
 * dependencies to be satisfied, and the host exists partly to prove DreamCity declares everything it uses. What only the
 * editor has -- the editor itself, DreamCity's compiler (UncookedOnly) -- only an editor build depends on, and what uses
 * it is inside WITH_EDITOR: the game target, which packages the host for a smoke run, builds without them.
 */
public class DreamCityTestHost : ModuleRules
{
	public DreamCityTestHost(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine" });
		// The smoke run: DreamCityElements, RenderCore and RHI for the frame's times, Json for its report. The tour and the
		// commandlets: the traffic, the crowd and the agents, their navigation, Chaos's vehicles and Niagara's systems for
		// what the tour tells of them, the asset registry and the meshes' descriptions; the interiors for the rooms it shows. The
		// city day's NPC: the engine's AI, that walks it on the navigation.
		PrivateDependencyModuleNames.AddRange(new string[] { "DreamCityCore", "DreamCityGrammar", "DreamCityElements", "DreamCityTraffic", "DreamCityCrowd", "DreamCityAgents", "DreamCityInteraction", "DreamCityInteriors", "NavigationSystem", "AIModule", "AssetRegistry", "RenderCore", "RHI", "Json", "MeshDescription", "StaticMeshDescription", "ChaosVehicles", "Niagara", "InputCore", "GameplayTags" });

		// The play-in-editor test: the editor that plays, and the behaviour trees it compiles; the commandlet that imports a
		// modelled kit's meshes: the asset tools, and DreamCity's editor for the boxes its pieces collide with; the ones that
		// plan and remake a city: DreamCity's compiler; the one that lays a landscape: the landscape's own. None of them is in a
		// game, which builds without them.
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.AddRange(new string[] { "UnrealEd", "AssetTools", "StateTreeModule", "StateTreeEditorModule", "PropertyBindingUtils", "MaterialEditor", "DreamCityCompiler", "DreamCityEditor", "Landscape" });
		}
	}
}
