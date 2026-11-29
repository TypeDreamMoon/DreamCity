// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityZonesSubsystem.h"

#include "Engine/World.h"

UDreamCityZonesSubsystem* UDreamCityZonesSubsystem::Get(const UObject* Context)
{
	const UWorld* World = Context ? Context->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UDreamCityZonesSubsystem>() : nullptr;
}

void UDreamCityZonesSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	if (const UWorld* World = GetWorld())
	{
		DreamCity::Regions::SetState(*World, this);
	}
}

void UDreamCityZonesSubsystem::Deinitialize()
{
	if (const UWorld* World = GetWorld(); World && DreamCity::Regions::StateOf(*World) == this)
	{
		DreamCity::Regions::SetState(*World, nullptr);
	}
	Super::Deinitialize();
}

void UDreamCityZonesSubsystem::SetOpenZones(const TArray<FName>& Zones)
{
	TSet<FName> Now(Zones);
	Now.Remove(NAME_None);
	if (!bAllOpen && Now.Num() == Open.Num() && Now.Includes(Open))
	{
		return;
	}
	Open = MoveTemp(Now);
	bAllOpen = false;
	Changed();
}

void UDreamCityZonesSubsystem::OpenAllZones()
{
	if (bAllOpen)
	{
		return;
	}
	Open.Reset();
	bAllOpen = true;
	Changed();
}

TArray<FName> UDreamCityZonesSubsystem::GetOpenZones() const
{
	TArray<FName> Out = Open.Array();
	Out.Sort(FNameLexicalLess());
	return Out;
}

bool UDreamCityZonesSubsystem::IsRegionOpen(const FName Region) const
{
	return bAllOpen || Region.IsNone() || Open.Contains(Region);
}

void UDreamCityZonesSubsystem::Changed()
{
	// The version moved on before anyone is told, so what keeps something of the regions finds it changed as it is told.
	++Version;
	if (const UWorld* World = GetWorld())
	{
		DreamCity::Regions::TellChanged(*World);
	}
}
