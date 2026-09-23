// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "PCGData.h"
#include "UObject/StrongObjectPtr.h"

class UPCGBasePointData;
class UPCGSettings;

namespace DreamCityTests
{
	/** What one element run produced. The output data is held strongly, so a garbage collection between
	 *  two elements of a chain cannot take it away. */
	struct FPCGElementRun
	{
		bool bCompleted = false;
		int32 ExecuteCalls = 0;
		double Seconds = 0;
		FPCGDataCollection Output;
		TArray<TStrongObjectPtr<const UPCGData>> Keep;

		/** The point data of every output on one pin, in output order. */
		TArray<const UPCGBasePointData*> PointsOn(FName Pin) const;
	};

	/**
	 * Runs one PCG element to completion on the given inputs, without a graph: the element is asked for a
	 * context and executed until it says it is done, the way PCG's own element tests do. The settings object
	 * travels in the input collection, which is where a context without a node looks for it.
	 *
	 * The context's execution source is a transient PCG component in the editor world: PCGEx contexts ask it
	 * for the world, so a null source is not an option.
	 */
	FPCGElementRun RunPCGElement(UPCGSettings* Settings, const FPCGDataCollection& Inputs, double TimeoutSeconds = 120.0);

	/** Adds one point data to a collection on the given pin. */
	void AddInput(FPCGDataCollection& Collection, FName Pin, const UPCGData* Data);
}
