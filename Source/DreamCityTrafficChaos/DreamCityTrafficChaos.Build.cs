// Copyright DreamMoon. All Rights Reserved.

using UnrealBuildTool;

public class DreamCityTrafficChaos : ModuleRules
{
	public DreamCityTrafficChaos(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = ModuleRules.PCHUsageMode.UseExplicitOrSharedPCHs;

		// The traffic's vehicles as the engine's wheeled vehicles: Chaos, with wheels, suspension, an engine and gears. Apart
		// from DreamCityTraffic, so that the traffic itself links nothing of Chaos Vehicles.
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core",
			"CoreUObject",
			"Engine",
			"ChaosVehicles",
			"DreamCityTraffic",
		});
	}
}
