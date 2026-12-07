// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityRideStreaming.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityFarNear.h"
#include "DreamCityLog.h"
#include "DreamCityTransit.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "WorldPartition/WorldPartitionSubsystem.h"

namespace DreamCityRideStreamingPrivate
{
	TAutoConsoleVariable<float> CVarRideLead(TEXT("DreamCity.Far.RideLead"), DreamCity::Far::RideLead,
		TEXT("How long ahead of a train riding a city's line its cells are loaded, s (Far.md, Riding a line): more costs memory, less shows them loading from the window."),
		ECVF_Default);
	TAutoConsoleVariable<float> CVarRideRange(TEXT("DreamCity.Far.RideRange"), DreamCity::Far::RideRange,
		TEXT("How far round each point ahead of a train riding a city's line its cells are loaded, m (Far.md, Riding a line)."), ECVF_Default);
}

namespace DreamCity::Far
{
	TArray<FVector> RideAheadOf(const FDreamCityRail& Line, const double Along, const int32 Direction, const double Speed, const double Lead, const double Spacing)
	{
		TArray<FVector> Out;
		const double Length = DreamCity::Transit::LengthOf(Line);
		if (Line.Points.Num() < 2 || Length <= 0.0)
		{
			return Out;
		}
		const double Sign = Direction < 0 ? -1.0 : 1.0;
		const double Start = Line.bLoop ? FMath::Fmod(FMath::Fmod(Along, Length) + Length, Length) : FMath::Clamp(Along, 0.0, Length);
		// As far as it runs in Lead -- no further than once round a loop, or than an open line's end.
		double Reach = FMath::Max(Speed, 0.0) * FMath::Max(Lead, 0.0);
		Reach = Line.bLoop ? FMath::Min(Reach, Length) : FMath::Min(Reach, Sign > 0.0 ? Length - Start : Start);
		const int32 Steps = Spacing > 0.0 ? FMath::CeilToInt32(Reach / Spacing) : 0;
		for (int32 Step = 0; Step <= Steps; ++Step)
		{
			double At = Start + Sign * (Steps > 0 ? Reach * Step / Steps : 0.0);
			if (Line.bLoop)
			{
				At = FMath::Fmod(At + Length, Length);
			}
			Out.Add(DreamCity::Transit::PointAt(Line, At));
		}
		return Out;
	}
}

bool UDreamCityRideStreaming::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UDreamCityRideStreaming::OnWorldBeginPlay(UWorld& World)
{
	Super::OnWorldBeginPlay(World);
	if (UWorldPartitionSubsystem* Partition = World.GetSubsystem<UWorldPartitionSubsystem>())
	{
		Partition->RegisterStreamingSourceProvider(this);
		bRegistered = true;
	}
}

void UDreamCityRideStreaming::Deinitialize()
{
	if (bRegistered)
	{
		if (UWorld* World = GetWorld())
		{
			if (UWorldPartitionSubsystem* Partition = World->GetSubsystem<UWorldPartitionSubsystem>())
			{
				Partition->UnregisterStreamingSourceProvider(this);
			}
		}
		bRegistered = false;
	}
	Rides.Reset();
	Super::Deinitialize();
}

double UDreamCityRideStreaming::Now() const
{
	return FPlatformTime::Seconds();
}

bool UDreamCityRideStreaming::SetRide(const FName Ride, const ADreamCityActor* City, const FName Line, const float Along, const float Speed, const int32 Direction)
{
	using namespace DreamCityRideStreamingPrivate;
	const UDreamCityData* Data = City ? City->City.Get() : nullptr;
	const FDreamCityRail* Rail = Data ? Data->Transit.Lines.FindByPredicate([Line](const FDreamCityRail& Each) { return Each.Name == Line; }) : nullptr;
	if (!Rail)
	{
		EndRide(Ride);
		return false;
	}
	const double Range = FMath::Max(CVarRideRange.GetValueOnGameThread(), 1.0f) * 100.0;
	FRide& Each = Rides.FindOrAdd(Ride);
	// A point every radius: each sphere reaching the middle of the next.
	Each.Ahead = DreamCity::Far::RideAheadOf(*Rail, Along, Direction, Speed, CVarRideLead.GetValueOnGameThread(), Range);
	FVector Way = FVector::ForwardVector;
	DreamCity::Transit::PointAt(*Rail, Along, &Way);
	Each.Facing = (Direction < 0 ? -Way : Way).Rotation();
	Each.Told = Now();
	return true;
}

void UDreamCityRideStreaming::EndRide(const FName Ride)
{
	Rides.Remove(Ride);
}

void UDreamCityRideStreaming::SourcesNow(TArray<FWorldPartitionStreamingSource>& Sources) const
{
	using namespace DreamCityRideStreamingPrivate;
	const float Range = FMath::Max(CVarRideRange.GetValueOnGameThread(), 1.0f);
	const double Time = Now();
	for (const TPair<FName, FRide>& Each : Rides)
	{
		if (Time - Each.Value.Told > DreamCity::Far::RideStale)
		{
			continue;
		}
		for (int32 Index = 0; Index < Each.Value.Ahead.Num(); ++Index)
		{
			FWorldPartitionStreamingSource Source = DreamCity::Far::NearSourceOf(Each.Value.Ahead[Index], Each.Value.Facing, Range, Index);
			Source.Name = FName(*FString::Printf(TEXT("DreamCityRide_%s_%d"), *Each.Key.ToString(), Index));
			Sources.Add(MoveTemp(Source));
		}
	}
}

bool UDreamCityRideStreaming::GetStreamingSources(TArray<FWorldPartitionStreamingSource>& Sources) const
{
	const UWorld* World = GetWorld();
	if (Rides.IsEmpty() || !World)
	{
		return false;
	}
	if (!World->IsPartitionedWorld())
	{
		if (!bToldNoPartition)
		{
			bToldNoPartition = true;
			UE_LOG(LogDreamCity, Warning, TEXT("DCF1013: %s has no world partition: a ride along its lines loads nothing ahead"), *World->GetName());
		}
		return false;
	}
	const int32 Had = Sources.Num();
	SourcesNow(Sources);
	return Sources.Num() > Had;
}
