// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "DreamCityLayout.h"

class FAutomationTestBase;
class UDreamCityData;
class UStaticMesh;

namespace DreamCityTests
{
	/** Two streets north to south and two west to east, 200 m apart and 120 m apart, through the boundary of a city 400 m by
	 *  300 m; the northern one, at Y = 60 m, runs one way, eastwards. One lane each way on the others. */
	extern const TCHAR* const AgentGridCity;

	/** The grid city laid out; its errors are the test's. */
	FDreamCityLayout LayAgentGrid(FAutomationTestBase& Test);

	/** The grid city baked into a transient asset, as a game has it. */
	UDreamCityData* BakeAgentGrid(FAutomationTestBase& Test);

	/** An avenue west to east through a city 400 m by 200 m, two lanes each way and parking by both kerbs, crossed at its
	 *  middle by a street with a lane each way. */
	extern const TCHAR* const AgentAvenueCity;

	/** The avenue city laid out; its errors are the test's. */
	FDreamCityLayout LayAgentAvenue(FAutomationTestBase& Test);

	/** The avenue city baked into a transient asset. */
	UDreamCityData* BakeAgentAvenue(FAutomationTestBase& Test);

	/** A mesh as long and wide as a car by its bounds, 5 m by 1.85 m: the traffic sizes its vehicles by them, and the engine's
	 *  cube alone is a metre. */
	UStaticMesh* MakeCarMesh();

	/** A mesh as long and wide as one asks by its bounds, cm. */
	UStaticMesh* MakeCarMesh(double Length, double Width);

	/** Vehicles as a game's are, by their meshes' bounds, length by width, cm -- not the boxes the tests mostly drive: a small
	 *  two-seater, a family car, a delivery van, a patrol car, an ambulance, a street sweeper, a lorry and a bus. */
	struct FVehicleSize
	{
		const TCHAR* Name;
		double Length;
		double Width;
	};
	inline constexpr FVehicleSize PodSize{ TEXT("a two-seater 300 by 155"), 300.0, 155.0 };
	inline constexpr FVehicleSize FamilyCarSize{ TEXT("a family car 430 by 180"), 430.0, 180.0 };
	inline constexpr FVehicleSize DeliveryVanSize{ TEXT("a delivery van 470 by 190"), 470.0, 190.0 };
	inline constexpr FVehicleSize PatrolCarSize{ TEXT("a patrol car 500 by 185"), 500.0, 185.0 };
	inline constexpr FVehicleSize AmbulanceSize{ TEXT("an ambulance 570 by 200"), 570.0, 200.0 };
	inline constexpr FVehicleSize SweeperSize{ TEXT("a street sweeper 620 by 200"), 620.0, 200.0 };
	inline constexpr FVehicleSize LorrySize{ TEXT("a lorry 910 by 245"), 910.0, 245.0 };
	inline constexpr FVehicleSize BusSize{ TEXT("a bus 1133.5 by 313.7"), 1133.5, 313.7 };
}
