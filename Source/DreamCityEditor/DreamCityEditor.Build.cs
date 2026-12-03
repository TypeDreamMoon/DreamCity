// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityEditor : ModuleRules
{
	public DreamCityEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// Editor-only tooling: compiling a city into a level (the commandlet and a city actor's Compile),
		// the kit editor bound both ways to .dck files, the override workflow (revert, adopt, detach),
		// diagnostics that point back at source lines.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"DreamCityCore",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"UnrealEd",
			"EditorFramework",
			"AdvancedPreviewScene",
			"Slate",
			"SlateCore",
			"MessageLog",
			"AssetRegistry",
			"MeshDescription",
			"StaticMeshDescription",
			"WorkspaceMenuStructure",
			"ToolMenus",
			"InputCore",
			"RenderCore",
			// The shader platform the trodden ground's materials are compiled for in their tests (GMaxRHIShaderPlatform).
			"RHI",
			"MaterialEditor",
			"ImageCore",
			"DreamCityGrammar",
			"DreamCityElements",
			// The trodden ground's compute pass and the rules its materials include (DreamCityTrailsShaders.h).
			"DreamCityShaders",
			// The shader formats a cook compiles with, for the trodden ground's shader compiled for every platform in its test.
			"TargetPlatform",
			"DreamCityCompiler",
			"DirectoryWatcher",
			"ContentBrowser",
			"PropertyEditor",
			"Json",
			"PCG",
			"GameplayTags",
			"StateTreeModule",
			"StateTreeEditorModule",
			"PropertyBindingUtils",
			"DreamCityAgents",
			"DreamCityInteraction",
			"DreamCityInteriors",
			"DreamCityTraffic",
			"DreamCityCrowd",
			"Landscape",
			"NavigationSystem",
			"SourceControl",
			"AssetTools",
			"Projects",
			"DreamCityTrafficChaos",
			"ChaosVehicles",
			"ChaosVehiclesCore",
			"PhysicsCore",
			"GeometryCore",
			"DynamicMesh",
			"MeshConversion",
			"InterchangeCore",
			"InterchangeEngine",
			"InterchangePipelines",
		});
	}
}
