// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityElements : ModuleRules
{
	public DreamCityElements(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The city elements: identity derivation, junction shaping, lot subdivision, zoning, building
		// expansion. Each one runs as a PCG element inside a graph and is also called directly by the
		// compiler, and both callers must get bit-identical results. A compiled city's asset keeps the
		// grammars and kits its lots are grown with, so buildings grow again at run time without the
		// compiler.
		//
		// Geometry comes from PCGEx: roads are fused and split by Path : To Clusters (PCGExElementsClusters,
		// whose settings carry PCGExBlending's intersection details), and blocks are the faces of PCGExGraphs'
		// planar face enumerator. Polygon booleans and offsets come from the engine's GeometryAlgorithms:
		// PCGEx bundles Clipper2 too, but does not export it to other modules.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"PCG",
			"DreamCityCore",
			"DreamCityGrammar",
			// A cell's marks on its navigation mesh are a navigation-relevant component of its own (DreamCityNavMarks.h).
			"NavigationSystem",
			// The far view's project settings (UDreamCityFarSettings, DreamCityFarComponent.h).
			"DeveloperSettings",
			// The trodden ground's compute shader and its rules (DreamCityTrails.h).
			"DreamCityShaders",
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			// The far view's box and roof meshes, made as it starts (DreamCityFarComponent.cpp).
			"MeshDescription",
			"StaticMeshDescription",
			"Json",
			"PCGExCore",
			"PCGExFoundations",
			"PCGExBlending",
			"PCGExGraphs",
			"PCGExElementsClusters",
			"GeometryCore",
			"GeometryAlgorithms",
			"GeometryFramework",
			// Its font cache shapes a sign's words as the engine writes text (DreamCity::Lettering::ShapeWithEngine).
			"SlateCore",
			// Where the plugin stands, for a face of its own, "@dreamcity/..." (DreamCity::Lettering::FontFileOf).
			"Projects",
			// Whether the renderer can light the night with MegaLights, asked as it asks itself (DreamCity::Night::CanUseMegaLights).
			"RenderCore",
			"RHI",
			// The fallen leaves near the view are Niagara systems (DreamCityLeaves.h).
			"Niagara",
			// How a mesh collides, as its body says, for its pieces to be merged into their lots' bodies (DreamCityCollision.h).
			"PhysicsCore",
		});

		// Glyph outlines for the lettering the bake writes (DreamCityLettering.h); FreeType links the PNG and zlib it reads with.
		AddEngineThirdPartyPrivateStaticDependencies(Target, "FreeType2", "zlib", "UElibPNG");
	}
}
