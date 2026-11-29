// Copyright DreamMoon. All Rights Reserved.

// How the crowd's people take the rain (Life.md, Rain): fewer out at leisure, most under an umbrella and the rest quicker,
// and none sat or stood out in it -- all of it the crowd's, by the density, the orders and the trips it already has.

#include "DreamCityAgentsSubsystem.h"
#include "DreamCityCrowdComponent.h"
#include "DreamCityData.h"
#include "DreamCityLife.h"
#include "DreamCityPlaces.h"
#include "DreamCityRandom.h"
#include "Hash/CityHash.h"

namespace DreamCityCrowdRainPrivate
{
	/** What a seed of who someone is is for, apart from every other the crowd draws by. */
	constexpr uint32 UmbrellaSeed = 0x52a1u;

	/** Of those out, how many are at leisure or walking about where the city's life does not say. */
	constexpr float IdleShareUnsaid = 0.5f;

	/** The tag of a point under a shelter; and the start of a shop's points' tags (DreamCity::Rooms::PointTagOf). */
	const FName ShelteredTag(TEXT("sheltered"));
	const TCHAR* const ShopTagStart = TEXT("shop:");

	/** Where an instance drawing nothing waits: far below, too small to see. */
	const FTransform Hidden(FQuat::Identity, FVector(0.0, 0.0, -1.0e7), FVector(0.001));

	/** New people's paces looked at in the rain every so many steps. */
	constexpr int64 PacedEvery = 5;
}

bool UDreamCityCrowdComponent::HasUmbrella(const uint32 Number) const
{
	using namespace DreamCityCrowdRainPrivate;
	const uint32 Of[2] = { UmbrellaSeed, Number };
	FDreamCityRandom Random(CityHash64WithSeed(reinterpret_cast<const char*>(Of), sizeof(Of), TripSeed));
	return Random.Fraction() < UmbrellaShare;
}

bool UDreamCityCrowdComponent::CarriesUmbrella(const FDreamCityPerson& Person, const uint8 Pose) const
{
	// In the rain, those with one, walking or standing -- not at a point they use, nor cowering.
	const EDreamCityAtSpot Stage = Person.AtSpot.Stage;
	const bool bAtSpot = Stage == EDreamCityAtSpot::Settling || Stage == EDreamCityAtSpot::There || Stage == EDreamCityAtSpot::Rising;
	return bRaining && KindUmbrellas.IsValidIndex(Person.Kind) && KindUmbrellas[Person.Kind] != INDEX_NONE && !bAtSpot && ReactionPoseKind(Pose) != TEXT("cower")
		&& HasUmbrella(Person.Number);
}

void UDreamCityCrowdComponent::PutUmbrellaAway(FDrawn& Instance)
{
	using namespace DreamCityCrowdRainPrivate;
	if (Instance.Umbrella == INDEX_NONE)
	{
		return;
	}
	const int32 Carried = KindUmbrellas[Instance.Kind];
	UmbrellaPlaced[Carried][Instance.Umbrella] = Hidden;
	UmbrellaSpare[Carried].Add(Instance.Umbrella);
	Instance.Umbrella = INDEX_NONE;
}

bool UDreamCityCrowdComponent::IsUnderUmbrella(const int32 Number) const
{
	bool bUnder = false;
	if (Sim)
	{
		Sim->GetPeople().ForEach([&](const int32, const FDreamCityPerson& Person)
		{
			bUnder |= Person.Number == uint32(Number) && CarriesUmbrella(Person, ReactionPoseOf(Person.Number));
		});
	}
	return bUnder;
}

bool UDreamCityCrowdComponent::IsOpenToRain(const int32 Place) const
{
	using namespace DreamCityCrowdRainPrivate;
	// A door, a stop, a way into somewhere: not out in it.
	const FDreamCityPlace* At = FindPlace(Place);
	if (!At || !SpotOfPlace(Place).IsValid())
	{
		return false;
	}
	for (const FName& Tag : At->Tags)
	{
		if (Tag == ShelteredTag || Tag.ToString().StartsWith(ShopTagStart))
		{
			return false;
		}
	}
	return true;
}

float UDreamCityCrowdComponent::GetLifeDensityNow() const
{
	const double Hour = HourNow();
	return LifeDensityAt(Hour) * RainDensityAt(Hour);
}

float UDreamCityCrowdComponent::RainDensityAt(const double Hour) const
{
	using namespace DreamCityCrowdRainPrivate;
	if (!bRaining || Rain <= 0.0f || RainStayIn <= 0.0f)
	{
		return 1.0f;
	}
	// Those out at leisure or walking about, RainStayIn of them kept in as hard as it rains; those on their way anywhere out as
	// they would be.
	float Idle = IdleShareUnsaid;
	if (const UDreamCityData* Data = SourceCity())
	{
		const FDreamCityLife& Life = DreamCity::Life::LifeOf(*Data);
		const float Out = DreamCity::Life::StreetShare(Life, NAME_None, Hour);
		Idle = Out > 0.0f ? DreamCity::Life::IdleStreetShare(Life, NAME_None, Hour) / Out : IdleShareUnsaid;
	}
	return FMath::Clamp(1.0f - RainStayIn * Rain * Idle, 0.1f, 1.0f);
}

void UDreamCityCrowdComponent::TendRain()
{
	using namespace DreamCityCrowdRainPrivate;
	UDreamCityAgentsSubsystem* Agents = UDreamCityAgentsSubsystem::Get(this);
	if (!Sim || !Agents)
	{
		return;
	}
	const bool bNow = Agents->IsRaining();
	Rain = bNow ? FMath::Clamp(Agents->GetRain(), 0.0f, 1.0f) : 0.0f;
	const TDreamCityAgentPool<FDreamCityPerson>& Crowd = Sim->GetPeople();
	if (bNow == bRaining)
	{
		// Those come since, their paces as the rain has them: now and then.
		if (bRaining && ReactionSteps % PacedEvery == 0)
		{
			uint32 Newest = RainPacedFrom;
			Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
			{
				if (Person.Number >= RainPacedFrom)
				{
					Newest = FMath::Max(Newest, Person.Number + 1);
					if (!HasUmbrella(Person.Number))
					{
						ApplyOrders(Crowd.HandleOf(Slot), Person.Number);
					}
				}
			});
			RainPacedFrom = Newest;
		}
		return;
	}
	bRaining = bNow;

	// The density again at once, as the rain has it -- what was being worked out for the dry let go.
	if (bDensityTask)
	{
		DensityTask.Wait();
		bDensityTask = false;
	}
	bDensityMade = false;

	// Everyone's pace again: those with no umbrella quicker in it, as they were out of it. And, as it starts, those sat or stood
	// out in it -- or on their way to such a place, or looking on -- gone somewhere dry, their day sending them on (Life.md,
	// Rain); those waiting for a bus or tram to stand under its shelter where there is room.
	struct FOne
	{
		FDreamCityAgentHandle Handle;
		uint32 Number = 0;
	};
	TArray<FOne> All;
	All.Reserve(Crowd.Num());
	uint32 Newest = 0;
	Crowd.ForEach([&](const int32 Slot, const FDreamCityPerson& Person)
	{
		All.Add({ Crowd.HandleOf(Slot), Person.Number });
		Newest = FMath::Max(Newest, Person.Number + 1);
	});
	RainPacedFrom = Newest;
	for (const FOne& One : All)
	{
		const FReaction* Reaction = Reactions.Find(One.Number);
		if (bRaining && Reaction && Reaction->Kind == EDreamCityStimulusReaction::Gawk)
		{
			EndReaction(One.Handle, One.Number);
		}
		else if (!HasUmbrella(One.Number))
		{
			ApplyOrders(One.Handle, One.Number);
		}
		FTrip* Trip = TripsByNumber.Find(One.Number);
		if (!bRaining || CastNumbers.Contains(One.Number) || !Trip || Trip->bByBehaviour)
		{
			continue;
		}
		const FHeldSpot* Held = Holding.Find(One.Number);
		const int32 Place = Held ? Held->Place : Trip->Place;
		if (!IsOpenToRain(Place))
		{
			continue;
		}
		const FDreamCityPerson* Person = Crowd.Find(One.Handle);
		if (Seated.Contains(One.Number))
		{
			Sim->GetUp(One.Handle);
			Seated.Remove(One.Number);
		}
		LetGoOf(One.Number);
		if (Trip->bForLine && Person && FindPlace(Trip->Place))
		{
			// Waiting at a stop all the same: under its shelter, or by it.
			SitToWait(One.Handle, *Person, PlaceAt(Trip->Place), *Trip);
			continue;
		}
		TripsByNumber.Remove(One.Number);
		Sim->ClearGoal(One.Handle);
	}
}
