// Copyright DreamMoon. All Rights Reserved.

#include "Fixtures/DreamCityPCGElementRunner.h"

#include "Async/TaskGraphInterfaces.h"
#include "Data/PCGBasePointData.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"
#include "PCGContext.h"
#include "PCGElement.h"
#include "PCGSettings.h"
#include "Tests/PCGTestsCommon.h"

namespace DreamCityTests
{
	TArray<const UPCGBasePointData*> FPCGElementRun::PointsOn(const FName Pin) const
	{
		TArray<const UPCGBasePointData*> Result;
		for (const FPCGTaggedData& Tagged : Output.TaggedData)
		{
			if (Tagged.Pin == Pin)
			{
				if (const UPCGBasePointData* Points = Cast<UPCGBasePointData>(Tagged.Data))
				{
					Result.Add(Points);
				}
			}
		}
		return Result;
	}

	void AddInput(FPCGDataCollection& Collection, const FName Pin, const UPCGData* Data)
	{
		FPCGTaggedData& Tagged = Collection.TaggedData.Emplace_GetRef();
		Tagged.Data = Data;
		Tagged.Pin = Pin;
	}

	FPCGElementRun RunPCGElement(UPCGSettings* Settings, const FPCGDataCollection& Inputs, const double TimeoutSeconds)
	{
		FPCGElementRun Run;
		check(Settings);

		// A transient actor with a PCG component in the editor world, removed again when this returns.
		PCGTestsCommon::FTestData TestData(42, Settings);
		TestData.InputData = Inputs;
		AddInput(TestData.InputData, TEXT("Settings"), Settings);

		const FPCGElementPtr Element = Settings->GetElement();
		// Contexts that own a handle (every PCGEx context does) must go through Release, not delete.
		FPCGContext* Context = TestData.InitializeTestContext().Release();
		ON_SCOPE_EXIT
		{
			FPCGContext::Release(Context);
		};

		const double Started = FPlatformTime::Seconds();
		while (true)
		{
			if (FPlatformTime::Seconds() - Started > TimeoutSeconds)
			{
				Run.Seconds = FPlatformTime::Seconds() - Started;
				return Run;
			}
			// A paused context is waiting on its own async tasks, which may still be moving their results into
			// the output; they unpause it when they are done. PCG's executor never runs a paused context, and
			// neither may this loop: executing it now would validate an output array a worker is still filling.
			// Some PCGEx work is sent back to the game thread -- this thread -- so run whatever is queued there,
			// or an element waiting on it would never wake.
			if (Context->bIsPaused)
			{
				FTaskGraphInterface::Get().ProcessThreadUntilIdle(ENamedThreads::GameThread);
				FPlatformProcess::Sleep(0.0005f);
				continue;
			}
			++Run.ExecuteCalls;
			if (Element->Execute(Context))
			{
				break;
			}
		}
		Run.Seconds = FPlatformTime::Seconds() - Started;
		Run.bCompleted = true;
		Run.Output = Context->OutputData;
		for (const FPCGTaggedData& Tagged : Run.Output.TaggedData)
		{
			if (Tagged.Data)
			{
				Run.Keep.Emplace(Tagged.Data.Get());
			}
		}
		return Run;
	}
}
