// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "PCGData.h"
#include "UObject/StrongObjectPtr.h"

class AActor;
class UPCGBasePointData;
class UPCGComponent;
class UPCGNode;
class UPCGSettings;
class UWorld;

/** What one element run produced. The output data is held strongly, so a garbage collection between two
 *  elements of a chain cannot take it away. */
struct DREAMCITYELEMENTS_API FDreamCityPCGRun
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
 * Runs PCG elements to completion without a graph, the way PCG's own element tests do: the element is asked
 * for a context and executed until it says it is done. The settings object travels in the input collection,
 * which is where a context without a node looks for it.
 *
 * A context needs an execution source that answers GetWorld() -- PCGEx asks for it without checking -- so the
 * runner owns a transient actor with a PCG component, in the editor's world when there is one and in a
 * transient world of its own otherwise (a commandlet, a game, or when asked to). One runner serves any number
 * of runs; it is game-thread only.
 *
 * The rules that make this safe (see Docs/PCGEx.md): a paused context is never executed, the game thread's
 * task queue is run while waiting, and contexts are released with FPCGContext::Release, never deleted.
 */
class DREAMCITYELEMENTS_API FDreamCityPCGRunner
{
public:
	enum class EWorldSource : uint8
	{
		/** The editor's world when there is one, else a transient world. */
		PreferEditor,

		/** Always a transient world of the runner's own. */
		Transient,
	};

	explicit FDreamCityPCGRunner(EWorldSource InSource = EWorldSource::PreferEditor);
	~FDreamCityPCGRunner();

	FDreamCityPCGRunner(const FDreamCityPCGRunner&) = delete;
	FDreamCityPCGRunner& operator=(const FDreamCityPCGRunner&) = delete;

	/** Runs one element on the given inputs; given the node of a graph it is, as that node, which can see what its pins lead
	 *  to. An incomplete run (bCompleted false) timed out. */
	FDreamCityPCGRun Run(UPCGSettings* Settings, const FPCGDataCollection& Inputs, double TimeoutSeconds = 120.0, const UPCGNode* Node = nullptr);

	/** The actor elements run for, and its PCG component: what a spawner draws on and what keeps what it draws. */
	AActor* GetActor() const
	{
		return Actor.Get();
	}

	UPCGComponent* GetComponent() const
	{
		return Component.Get();
	}

	/** Whether the execution source lives in a world the runner created. */
	bool UsesTransientWorld() const
	{
		return OwnedWorld.IsValid();
	}

	/** Adds one data to a collection on the given pin. */
	static void AddInput(FPCGDataCollection& Collection, FName Pin, const UPCGData* Data);

private:
	void CreateExecutionSource(EWorldSource InSource);

	TStrongObjectPtr<UWorld> OwnedWorld;
	TStrongObjectPtr<AActor> Actor;
	TStrongObjectPtr<UPCGComponent> Component;
};
