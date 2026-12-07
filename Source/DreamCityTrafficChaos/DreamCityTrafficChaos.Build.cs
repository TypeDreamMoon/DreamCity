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
			"ChaosVehiclesCore",
			"DreamCityTraffic",
		});

		// Whether its world's physics step is running, as it is asked to make its physics again, and DreamCity's log to say so;
		// and its suspension told, on the physics thread, that what it stood on is gone.
		PrivateDependencyModuleNames.AddRange(new string[] { "PhysicsCore", "Chaos", "DreamCityCore" });
	}
}
