// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityGrammar : ModuleRules
{
	public DreamCityGrammar(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The building grammar at run time: the compiled grammar (plain USTRUCT data an asset will
		// hold), the kit description it is fitted against, the one-dimensional fitter, the roof solver
		// and the interpreter that expands one lot into mesh instances and polygons.
		//
		// No PCG and no PCGEx: expanding a lot is a pure function of the lot, the grammar and the kit,
		// called from the compiler, from a PCG element and from editor previews alike.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"DreamCityCore",
		});

		// Polygon booleans for insetting concave footprints.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"GeometryCore",
			"GeometryAlgorithms",
		});
	}
}
