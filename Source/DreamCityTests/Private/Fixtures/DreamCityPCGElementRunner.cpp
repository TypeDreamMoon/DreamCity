// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityPCGElementRunner.h"

namespace DreamCityTests
{
	void AddInput(FPCGDataCollection& Collection, const FName Pin, const UPCGData* Data)
	{
		FDreamCityPCGRunner::AddInput(Collection, Pin, Data);
	}

	FPCGElementRun RunPCGElement(UPCGSettings* Settings, const FPCGDataCollection& Inputs, const double TimeoutSeconds)
	{
		FDreamCityPCGRunner Runner(FDreamCityPCGRunner::EWorldSource::PreferEditor);
		return Runner.Run(Settings, Inputs, TimeoutSeconds);
	}
}
