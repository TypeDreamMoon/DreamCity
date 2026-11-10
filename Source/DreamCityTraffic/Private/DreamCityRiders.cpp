// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRiders.h"

#include "Components/ActorComponent.h"
#include "DreamCityAgentsSubsystem.h"

void DreamCity::Riders::Serialize(FArchive& Ar, FDreamCityPassenger& Passenger, const UDreamCityAgentsSubsystem* Agents)
{
	FString From;
	FString Who = Passenger.Who.ToString();
	uint8 State = uint8(Passenger.State);
	if (!Ar.IsLoading() && Agents && Passenger.From.IsValid())
	{
		From = Agents->KeyOf(*Passenger.From.Get());
	}
	Ar << From << Passenger.Id << Passenger.Kind << Who << State << Passenger.Line << Passenger.Station << Passenger.Destination;
	Ar << Passenger.Track << Passenger.Side << Passenger.Train << Passenger.Car << Passenger.Until;
	if (Ar.IsLoading())
	{
		Passenger.Who = Who.IsEmpty() || Who == TEXT("None") ? NAME_None : FName(*Who);
		Passenger.State = EDreamCityPassengerState(FMath::Min(State, uint8(EDreamCityPassengerState::Descending)));
		Passenger.From = Agents && !From.IsEmpty() ? Agents->FindByKey(From) : nullptr;
	}
}
