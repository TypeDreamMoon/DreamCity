// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityCore : ModuleRules
{
	public DreamCityCore(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// What every other module shares and none of it needs geometry: stable identities and the
		// hashing they are derived with, seeds and random streams, the compiled city data, the log.
		//
		// It depends on neither PCG nor PCGEx on purpose, so the identity rules can be tested
		// without a world and without a cluster.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
		});
	}
}
