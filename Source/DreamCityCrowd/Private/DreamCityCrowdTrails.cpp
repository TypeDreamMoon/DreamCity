// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdTrails.h"

#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityTrails.h"
#include "Engine/World.h"

namespace DreamCity::CrowdTrails
{
	void Add(UDreamCityCrowdComponent& Crowd, const FName Name)
	{
		const TWeakObjectPtr<UDreamCityCrowdComponent> Weak(&Crowd);
		DreamCity::Trails::AddWriter(Crowd.GetWorld(), Name, [Weak](const UWorld& World, const FVector2D& Centre, const double Extent, TArray<FDreamCityTrailStamp>& Out)
		{
			const UDreamCityCrowdComponent* Of = Weak.Get();
			const FDreamCityCrowdSim* Sim = Of ? Of->GetSim() : nullptr;
			if (!Sim || !DreamCity::Trails::CrowdWrites())
			{
				return;
			}
			// Those walking, as their stirring of the leaves is: a person standing or sitting treads on nothing new.
			const double Half = Extent * 0.5;
			const double Dt = World.GetDeltaSeconds();
			TArray<FDreamCityTrailStamp> People;
			Sim->GetPeople().ForEach([Sim, &Centre, Half, Dt, &People](const int32 Slot, const FDreamCityPerson& Person)
			{
				if (Person.Speed <= 10.0)
				{
					return;
				}
				const FTransform Place = Sim->TransformOf(Slot, 1.0);
				const FVector2D At(Place.GetLocation());
				if (FMath::Abs(At.X - Centre.X) > Half || FMath::Abs(At.Y - Centre.Y) > Half)
				{
					return;
				}
				People.Add(DreamCity::Trails::WalkerStamp(Place, Person.Speed, Dt));
			});
			DreamCity::Trails::KeepNearest(People, Centre, DreamCity::Trails::MaxPeople());
			Out.Append(People);
		});
	}

	void Remove(const UWorld* World, const FName Name)
	{
		DreamCity::Trails::RemoveWriter(World, Name);
	}
}
