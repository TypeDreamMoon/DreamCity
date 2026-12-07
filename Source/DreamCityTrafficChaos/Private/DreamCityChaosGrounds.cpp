// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityChaosGrounds.h"

#include "Chaos/PBDSuspensionConstraintData.h"
#include "Chaos/PBDSuspensionConstraints.h"
#include "ChaosWheeledVehicleMovementComponent.h"
#include "DreamCityChaosVehicle.h"
#include "Engine/World.h"
#include "PBDRigidsSolver.h"
#include "Physics/Experimental/PhysScene_Chaos.h"
#include "PhysicsProxy/SuspensionConstraintProxy.h"

namespace DreamCityChaosGroundsPrivate
{
	/** The engine's suspension constraints of a wheeled vehicle, private to it, and with no way to them from outside: named
	 *  in an explicit instantiation, where access is not checked, the member's pointer is handed out through a friend. */
	struct FHandlesOf
	{
		using FMember = TArray<FPhysicsConstraintHandle> UChaosWheeledVehicleMovementComponent::*;
		friend FMember MemberOf(FHandlesOf);
	};

	template <typename FTag, typename FTag::FMember Member>
	struct THandOut
	{
		friend typename FTag::FMember MemberOf(FTag)
		{
			return Member;
		}
	};

	template struct THandOut<FHandlesOf, &UChaosWheeledVehicleMovementComponent::ConstraintHandles>;

	struct FOpenMovement
	{
		static FHandlesOf::FMember Handles()
		{
			return MemberOf(FHandlesOf());
		}
	};

	/** A world's physics scene watched, and the vehicles in it. */
	struct FWatched
	{
		TObjectKey<UWorld> World;
		Chaos::FPBDRigidsSolver* Solver = nullptr;
		FDelegateHandle Unregistered;
		TArray<TWeakObjectPtr<ADreamCityChaosVehicle>> Vehicles;
		/** The solver's step from the game, as it last forgot: once for all the bodies leaving before that step is pushed. */
		int32 ForgotAt = INDEX_NONE;
	};

	TArray<FWatched>& Watched()
	{
		static TArray<FWatched> Each;
		return Each;
	}

	FDelegateHandle& Cleanup()
	{
		static FDelegateHandle Handle;
		return Handle;
	}

	Chaos::FPBDRigidsSolver* SolverOf(const UWorld* World)
	{
		const FPhysScene* Scene = World ? World->GetPhysicsScene() : nullptr;
		return Scene ? Scene->GetSolver() : nullptr;
	}

	void StopWatching(FWatched& Each)
	{
		if (Each.Solver && Each.Unregistered.IsValid())
		{
			PRAGMA_DISABLE_DEPRECATION_WARNINGS
			Each.Solver->RemoveParticleUnregisteredGTCallback(Each.Unregistered);
			PRAGMA_ENABLE_DEPRECATION_WARNINGS
		}
		Each.Unregistered.Reset();
	}

	/** Every suspension of the vehicles watched in World's scene stands on nothing, as the step after this begins. */
	void Forget(const TObjectKey<UWorld> World)
	{
		FWatched* Each = Watched().FindByPredicate([World](const FWatched& Of) { return Of.World == World; });
		if (!Each || !Each->Solver)
		{
			return;
		}
		// Once a step: every body leaving before it is pushed leaves in it, and the suspensions told so before then are told in
		// time, in that step, before it puts them in its graph.
		const int32 Step = Each->Solver->GetMarshallingManager().GetExternalTimestamp_External();
		if (Each->ForgotAt == Step)
		{
			return;
		}
		Each->ForgotAt = Step;
		TArray<Chaos::FSuspensionConstraintPhysicsProxy*> Proxies;
		for (const TWeakObjectPtr<ADreamCityChaosVehicle>& Vehicle : Each->Vehicles)
		{
			const UChaosWheeledVehicleMovementComponent* Movement = Vehicle.IsValid() ? Vehicle->GetWheeledMovement() : nullptr;
			if (!Movement)
			{
				continue;
			}
			for (const FPhysicsConstraintHandle& Handle : Movement->*FOpenMovement::Handles())
			{
				if (Handle.IsValid() && Handle.Constraint->IsType(Chaos::EConstraintType::SuspensionConstraintType))
				{
					if (Chaos::FSuspensionConstraintPhysicsProxy* Proxy = static_cast<Chaos::FSuspensionConstraint*>(Handle.Constraint)->GetProxy<Chaos::FSuspensionConstraintPhysicsProxy>())
					{
						Proxies.Add(Proxy);
					}
				}
			}
		}
		if (Proxies.IsEmpty())
		{
			return;
		}
		// A proxy let go of later than this is deleted after this has run: these are all still there as it runs.
		Chaos::FPBDRigidsSolver* Solver = Each->Solver;
		Solver->EnqueueCommandImmediate([Solver, Proxies = MoveTemp(Proxies)]()
		{
			for (Chaos::FSuspensionConstraintPhysicsProxy* Proxy : Proxies)
			{
				const Chaos::FPBDSuspensionConstraintHandle* Constraint = Proxy->GetHandle();
				if (Constraint && Constraint->IsValid())
				{
					// As it was set, on nothing.
					const Chaos::FPBDSuspensionSettings& Settings = Constraint->GetSettings();
					Proxy->UpdateTargetOnPhysicsThread(Solver, Settings.Target, nullptr, Settings.Normal, Settings.Enabled);
				}
			}
		});
	}
}

namespace DreamCity::Traffic::ChaosGrounds
{
	void Add(ADreamCityChaosVehicle& Vehicle)
	{
		using namespace DreamCityChaosGroundsPrivate;
		UWorld* World = Vehicle.GetWorld();
		Chaos::FPBDRigidsSolver* Solver = SolverOf(World);
		if (!Solver)
		{
			return;
		}
		TArray<FWatched>& All = Watched();
		const TObjectKey<UWorld> Key(World);
		FWatched* Each = All.FindByPredicate([Key](const FWatched& Of) { return Of.World == Key; });
		if (Each && Each->Solver != Solver)
		{
			StopWatching(*Each);
			All.RemoveAtSwap(Each - All.GetData());
			Each = nullptr;
		}
		if (!Each)
		{
			Each = &All.AddDefaulted_GetRef();
			Each->World = Key;
			Each->Solver = Solver;
			PRAGMA_DISABLE_DEPRECATION_WARNINGS
			Each->Unregistered = Solver->AddParticleUnregisteredGTCallback(FSolverParticleUnregisteredGT::FDelegate::CreateLambda(
				[Key](Chaos::FSingleParticlePhysicsProxy*, Chaos::FUniqueIdx) { Forget(Key); }));
			PRAGMA_ENABLE_DEPRECATION_WARNINGS
		}
		Each->Vehicles.AddUnique(&Vehicle);
		// A world cleaned up before all of its vehicles have ended play, its scene still there: let go of then.
		if (!Cleanup().IsValid())
		{
			Cleanup() = FWorldDelegates::OnWorldCleanup.AddLambda([](UWorld* Gone, bool, bool)
			{
				TArray<FWatched>& Left = Watched();
				const TObjectKey<UWorld> GoneKey(Gone);
				for (int32 Index = Left.Num() - 1; Index >= 0; --Index)
				{
					if (Left[Index].World == GoneKey)
					{
						StopWatching(Left[Index]);
						Left.RemoveAtSwap(Index);
					}
				}
			});
		}
	}

	void Remove(ADreamCityChaosVehicle& Vehicle)
	{
		using namespace DreamCityChaosGroundsPrivate;
		TArray<FWatched>& All = Watched();
		const TObjectKey<UWorld> Key(Vehicle.GetWorld());
		for (int32 Index = All.Num() - 1; Index >= 0; --Index)
		{
			FWatched& Each = All[Index];
			if (Each.World != Key)
			{
				continue;
			}
			Each.Vehicles.RemoveAllSwap([&Vehicle](const TWeakObjectPtr<ADreamCityChaosVehicle>& Of) { return !Of.IsValid() || Of.Get() == &Vehicle; });
			if (Each.Vehicles.IsEmpty())
			{
				// Its scene another now, or none, the one watched is not to be reached: what it would call finds nothing.
				if (Each.Solver == SolverOf(Vehicle.GetWorld()))
				{
					StopWatching(Each);
				}
				All.RemoveAtSwap(Index);
			}
		}
	}
}
