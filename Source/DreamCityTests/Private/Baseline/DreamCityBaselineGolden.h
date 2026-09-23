// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Fixtures/DreamCityBaselineChain.h"

class FAutomationTestBase;

namespace DreamCityTests
{
	/**
	 * Compares a result with Tests/Baseline/<Name>.json within Tolerance centimetres. When there is no golden,
	 * or it differs, the result is written next to it as <Name>.json.actual and the test gets an error: look
	 * at the .actual, and rename it over the golden if the new result is the right one. A stale .actual is
	 * removed once the result matches again.
	 */
	bool CheckAgainstGolden(FAutomationTestBase& Test, const FString& Name, const FBaselineResult& Result, double Tolerance);
}
