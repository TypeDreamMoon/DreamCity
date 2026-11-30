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
}
