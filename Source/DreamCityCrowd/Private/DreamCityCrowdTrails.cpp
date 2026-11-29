// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityCrowdTrails.h"

#include "DreamCityCrowdComponent.h"
#include "DreamCityCrowdSim.h"
#include "DreamCityTrails.h"
#include "CoreGlobals.h"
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
			// Those walking, as their stirring of the leaves is: a person standing or sitting treads on nothing new. Each treads
			// every Every frames, a share of them a frame, a piece of that many frames' walk, so the trail is as unbroken; and of
			// those a frame the nearest MaxPeople / Every, so it is the nearest MaxPeople over the frames.
			const int32 Every = DreamCity::Trails::CrowdEvery();
			const int32 Turn = static_cast<int32>(GFrameCounter % static_cast<uint64>(Every));
			const double Half = Extent * 0.5;
			const double Dt = World.GetDeltaSeconds() * Every;
			TArray<FDreamCityTrailStamp> People;
			Sim->GetPeople().ForEach([Sim, &Centre, Half, Dt, Every, Turn, &People](const int32 Slot, const FDreamCityPerson& Person)
			{
				if (Person.Speed <= 10.0 || Slot % Every != Turn)
				{
					return;
				}
				// Where they stand first, which is where their transform puts one on their way: only those over the map turned to
				// face it, the rest of the crowd -- most of it, out of 64 m -- left without.
				const FVector2D Near(Person.AtSpot.Stage == EDreamCityAtSpot::None ? Sim->LocationOf(Person.Place) : Sim->TransformOf(Slot, 1.0).GetLocation());
				if (FMath::Abs(Near.X - Centre.X) > Half || FMath::Abs(Near.Y - Centre.Y) > Half)
				{
					return;
				}
				People.Add(DreamCity::Trails::WalkerStamp(Sim->TransformOf(Slot, 1.0), Person.Speed, Dt));
			});
			DreamCity::Trails::KeepNearest(People, Centre, FMath::DivideAndRoundUp(DreamCity::Trails::MaxPeople(), Every));
			Out.Append(People);
		});
	}

	void Remove(const UWorld* World, const FName Name)
	{
		DreamCity::Trails::RemoveWriter(World, Name);
	}
}
