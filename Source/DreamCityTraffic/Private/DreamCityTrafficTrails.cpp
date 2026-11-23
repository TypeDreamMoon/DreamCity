// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityTrafficTrails.h"

#include "DreamCityTrafficComponent.h"
#include "DreamCityTrails.h"
#include "DreamCityVehicleSim.h"
#include "Engine/World.h"

namespace DreamCityTrafficTrailsPrivate
{
	/** A vehicle within the map: where it is, how fast, its kind, and how far from the player. */
	struct FNear
	{
		FTransform Place;
		double Speed = 0.0;
		int32 Kind = 0;
		double Away = 0.0;
	};
}

namespace DreamCity::TrafficTrails
{
	void Add(UDreamCityTrafficComponent& Traffic, const FName Name)
	{
		using namespace DreamCityTrafficTrailsPrivate;
		const TWeakObjectPtr<UDreamCityTrafficComponent> Weak(&Traffic);
		DreamCity::Trails::AddWriter(Traffic.GetWorld(), Name, [Weak](const UWorld& World, const FVector2D& Centre, const double Extent, TArray<FDreamCityTrailStamp>& Out)
		{
			const UDreamCityTrafficComponent* Of = Weak.Get();
			const FDreamCityVehicleSim* Sim = Of ? Of->GetSim() : nullptr;
			if (!Sim || !DreamCity::Trails::VehiclesWrite())
			{
				return;
			}
			// The vehicles nearest the player, then their wheels: a stopped one's press where they stand.
			const double Half = Extent * 0.5;
			TArray<FNear> Near;
			Sim->GetVehicles().ForEach([Sim, &Centre, Half, &Near](const int32 Slot, const FDreamCityVehicle& Vehicle)
			{
				const FTransform Place = Sim->TransformOf(Slot, 1.0);
				const FVector2D At(Place.GetLocation());
				if (FMath::Abs(At.X - Centre.X) > Half || FMath::Abs(At.Y - Centre.Y) > Half)
				{
					return;
				}
				Near.Add({ Place, Vehicle.Speed, Vehicle.Kind, FVector2D::DistSquared(At, Centre) });
			});
			Near.StableSort([](const FNear& A, const FNear& B) { return A.Away < B.Away; });
			Near.SetNum(FMath::Min(Near.Num(), DreamCity::Trails::MaxVehicles()));
			const TConstArrayView<FDreamCityVehicleKind> Kinds = Sim->GetKinds();
			const double Dt = World.GetDeltaSeconds();
			for (const FNear& Each : Near)
			{
				const FDreamCityVehicleKind Kind = Kinds.IsValidIndex(Each.Kind) ? Kinds[Each.Kind] : FDreamCityVehicleKind();
				DreamCity::Trails::WheelStamps(Each.Place, Kind.Length, Kind.Width, Each.Speed, Dt, Out);
			}
		});
	}

	void Remove(const UWorld* World, const FName Name)
	{
		DreamCity::Trails::RemoveWriter(World, Name);
	}
}
