// Copyright DreamMoon. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class UWorld;

namespace DreamCityTests
{
	/**
	 * A game world whose physics scene steps, with a context of the engine's so it can be ticked, and a floor 400 m square,
	 * its top at Z = 0. Each tick moves the engine's frame counter on, as a frame of a game does: tick functions run once a
	 * frame, and would not run again in a test's loop otherwise. Gone, it puts the counter back and takes the world away.
	 */
	class FPhysicsWorld
	{
	public:
		FPhysicsWorld();
		~FPhysicsWorld();

		FPhysicsWorld(const FPhysicsWorld&) = delete;
		FPhysicsWorld& operator=(const FPhysicsWorld&) = delete;

		UWorld& Get() const
		{
			return *World;
		}

		void Tick(float DeltaSeconds);

	private:
		UWorld* World = nullptr;
		uint64 FrameCounter = 0;
	};
}
