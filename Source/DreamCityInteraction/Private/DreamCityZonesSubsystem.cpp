// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityZonesSubsystem.h"

#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityNavigationRuntime.h"
#include "DreamCityQuerySubsystem.h"
#include "DreamCityReachSubsystem.h"
#include "DreamCityRegions.h"
#include "Engine/World.h"
#include "EngineUtils.h"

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

void UDreamCityZonesSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Remark();
}

TArray<const UDreamCityData*> UDreamCityZonesSubsystem::Cities() const
{
	TArray<const UDreamCityData*> Out;
	UWorld* World = GetWorld();
	for (TActorIterator<ADreamCityActor> It(World); World && It; ++It)
	{
		if (const UDreamCityData* City = It->City)
		{
			Out.AddUnique(City);
		}
	}
	return Out;
}

bool UDreamCityZonesSubsystem::IsNoneOpen(const UDreamCityData& City) const
{
	return bAllOpen || DreamCity::Regions::IsNoneOpen(City.Regions, City.NoneOpens, [this](const FName Region) { return Open.Contains(Region); });
}

bool UDreamCityZonesSubsystem::IsClosed(const UDreamCityData& City, const FDreamCityBlockade& Blockade) const
{
	// A gate's none is the station's paid side, not the ground: it keeps to its region alone.
	const auto SideOpen = [this, &City, &Blockade](const FName Region)
	{
		return Region.IsNone() ? Blockade.Kind == EDreamCityBlockadeKind::Gate || IsNoneOpen(City) : IsRegionOpen(Region);
	};
	return Shut.Contains(Blockade.Id) || !(SideOpen(Blockade.Inside) && SideOpen(Blockade.Outside));
}

void UDreamCityZonesSubsystem::ForEachClosedBlockade(const UDreamCityData& City, const TFunctionRef<void(const FDreamCityBlockade&)> Visit) const
{
	if (bAllOpen && Shut.IsEmpty())
	{
		return;
	}
	for (const FDreamCityBlockade& Blockade : City.Blockades)
	{
		if (IsClosed(City, Blockade))
		{
			Visit(Blockade);
		}
	}
}

TArray<FDreamCityBlockade> UDreamCityZonesSubsystem::GetClosedBlockades() const
{
	TArray<FDreamCityBlockade> Out;
	for (const UDreamCityData* City : Cities())
	{
		ForEachClosedBlockade(*City, [&Out](const FDreamCityBlockade& Blockade) { Out.Add(Blockade); });
	}
	return Out;
}

bool UDreamCityZonesSubsystem::IsBlockadeClosed(const FDreamCityId& Id) const
{
	if ((bAllOpen && Shut.IsEmpty()) || !Id.IsValid())
	{
		return false;
	}
	for (const UDreamCityData* City : Cities())
	{
		if (const FDreamCityBlockade* Blockade = City->Blockades.FindByPredicate([&Id](const FDreamCityBlockade& Each) { return Each.Id == Id; }))
		{
			return IsClosed(*City, *Blockade);
		}
	}
	return false;
}

void UDreamCityZonesSubsystem::Remark()
{
	UDreamCityNavigationSubsystem* Navigation = UDreamCityNavigationSubsystem::Get(this);
	if (!Navigation)
	{
		return;
	}
	TArray<FDreamCityRuntimeNavMark> Marks;
	for (const UDreamCityData* City : Cities())
	{
		ForEachClosedBlockade(*City, [&Marks](const FDreamCityBlockade& Blockade)
		{
			Marks.Add(DreamCity::Navigation::BlockadeMark(Blockade.Location, FVector(Blockade.Across, 0.0), Blockade.Width, Blockade.MinZ, Blockade.MaxZ));
		});
	}
	Navigation->SetShutMarks(this, MoveTemp(Marks));
}

TArray<FDreamCityArea> UDreamCityZonesSubsystem::GetOpenOutline() const
{
	TArray<FDreamCityArea> Out;
	for (const UDreamCityData* City : Cities())
	{
		for (const FDreamCityRegion& Region : City->Regions)
		{
			if (IsRegionOpen(Region.Id))
			{
				Out.Append(Region.Outline);
			}
		}
	}
	return Out;
}

double UDreamCityZonesSubsystem::FarthestOpenFrom(const FVector Point) const
{
	// The farthest of a polygon from a point is one of its corners.
	double Farthest = 0.0;
	for (const FDreamCityArea& Area : GetOpenOutline())
	{
		for (const FVector2D& Corner : Area.Outer.Points)
		{
			Farthest = FMath::Max(Farthest, FVector2D::Distance(Corner, FVector2D(Point)));
		}
	}
	return Farthest;
}

bool UDreamCityZonesSubsystem::IsOpenAt(const FVector Point, const FName Anchor) const
{
	UDreamCityQuerySubsystem* Query = UDreamCityQuerySubsystem::Get(this);
	if (!Query)
	{
		return false;
	}
	const FDreamCityPlaceInfo Where = Query->WhereIs(Point);
	const UDreamCityData* City = Where.Region.IsNone() && Where.bInCity ? Query->CityAt(Point) : nullptr;
	if (!IsRegionOpen(Where.Region) || (City && !IsNoneOpen(*City)))
	{
		return false;
	}
	const FDreamCityAnchor* From = Anchor.IsNone() ? nullptr : Query->FindAnchor(Anchor);
	const UDreamCityReachSubsystem* Reach = UDreamCityReachSubsystem::Get(this);
	return !From || !Reach || Reach->MayReach(From->World.GetLocation(), Point);
}

void UDreamCityZonesSubsystem::Changed()
{
	// The version moved on before anyone is told, so what keeps something of the regions finds it changed as it is told; the
	// navigation marked first, so a search it starts finds the blockades as they are.
	++Version;
	Remark();
	if (const UWorld* World = GetWorld())
	{
		DreamCity::Regions::TellChanged(*World);
	}
}

void UDreamCityZonesSubsystem::SetBlockadeShut(const FDreamCityId& Blockade, const bool bShut)
{
	if (Blockade.IsValid() && (bShut ? !Shut.Contains(Blockade) : Shut.Remove(Blockade) > 0))
	{
		if (bShut)
		{
			Shut.Add(Blockade);
		}
		Changed();
	}
}

void UDreamCityZonesSubsystem::SetStationShut(const FName Station, const bool bShut)
{
	bool bChanged = false;
	for (const UDreamCityData* City : Cities())
	{
		const FDreamCityStation* Of = City->Transit.Stations.FindByPredicate([Station](const FDreamCityStation& Each) { return Each.Name == Station; });
		for (const FDreamCityBlockade& Blockade : City->Blockades)
		{
			if (Of && Blockade.Kind == EDreamCityBlockadeKind::Gate && Blockade.Way == Of->Id)
			{
				bool bWas = false;
				if (bShut)
				{
					Shut.Add(Blockade.Id, &bWas);
				}
				bChanged |= bShut ? !bWas : Shut.Remove(Blockade.Id) > 0;
			}
		}
	}
	if (bChanged)
	{
		Changed();
	}
}
