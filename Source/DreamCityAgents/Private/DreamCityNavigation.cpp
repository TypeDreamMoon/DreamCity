// Copyright DreamMoon. All Rights Reserved.

#include "DreamCityNavigation.h"

#include "AI/Navigation/NavigationRelevantData.h"
#include "DreamCityActor.h"
#include "DreamCityData.h"
#include "DreamCityLaneGraph.h"

UDreamCityNavAreaRoad::UDreamCityNavAreaRoad()
{
	DefaultCost = 10.0f;
	DrawColor = FColor(150, 96, 88);
}

UDreamCityNavAreaCrossing::UDreamCityNavAreaCrossing()
{
	DefaultCost = 1.0f;
	DrawColor = FColor(176, 172, 150);
}

UDreamCityNavAreaLift::UDreamCityNavAreaLift()
{
	DefaultCost = 1.0f;
	FixedAreaEnteringCost = static_cast<float>(FDreamCityWalkGraph::LiftWait);
	DrawColor = FColor(120, 150, 176);
}

UDreamCityNavigationComponent::UDreamCityNavigationComponent()
{
	RoadArea = UDreamCityNavAreaRoad::StaticClass();
	CrossingArea = UDreamCityNavAreaCrossing::StaticClass();
	// An element of its own on the navigation mesh, whatever the actor's root is.
	bAttachToOwnersRoot = false;
}

UDreamCityData* UDreamCityNavigationComponent::SourceCity() const
{
	if (City)
	{
		return City;
	}
	const ADreamCityActor* Owner = Cast<ADreamCityActor>(GetOwner());
	return Owner ? Owner->City.Get() : nullptr;
}

void UDreamCityNavigationComponent::GatherAreas(TArray<FAreaNavModifier>& Out) const
{
	const UDreamCityData* Data = SourceCity();
	if (!Data)
	{
		return;
	}
	// Each triangle as a hull Reach above and below it: the roads first, the crossings over them after.
	const auto Mark = [this, &Out](const FDreamCitySurfaceMesh& Surface, const TSubclassOf<UNavArea> Area, const TSubclassOf<UNavArea> Over)
	{
		for (int32 Index = 0; Index + 2 < Surface.Indices.Num(); Index += 3)
		{
			TArray<FVector, TInlineAllocator<6>> Points;
			for (int32 Corner = 0; Corner < 3; ++Corner)
			{
				const int32 Vertex = Surface.Indices[Index + Corner];
				if (!Surface.Positions.IsValidIndex(Vertex))
				{
					return;
				}
				const FVector At(Surface.Positions[Vertex]);
				Points.Add(At + FVector(0.0, 0.0, Reach));
				Points.Add(At - FVector(0.0, 0.0, Reach));
			}
			FAreaNavModifier& Modifier = Out.Emplace_GetRef(TConstArrayView<FVector>(Points), ENavigationCoordSystem::Unreal, FTransform::Identity, Area);
			if (Over)
			{
				Modifier.SetAreaClassToReplace(Over);
			}
		}
	};
	if (RoadArea)
	{
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Surface.Kind == EDreamCitySurfaceKind::Carriageway || Surface.Kind == EDreamCitySurfaceKind::BusLane || Surface.Kind == EDreamCitySurfaceKind::BikeLane || Surface.Kind == EDreamCitySurfaceKind::ColourPaving)
			{
				Mark(Surface, RoadArea, nullptr);
			}
		}
	}
	if (CrossingArea)
	{
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Surface.Kind == EDreamCitySurfaceKind::Crossing)
			{
				Mark(Surface, CrossingArea, RoadArea);
			}
		}
	}
}

void UDreamCityNavigationComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	TArray<FAreaNavModifier> Areas;
	GatherAreas(Areas);
	for (const FAreaNavModifier& Area : Areas)
	{
		Data.Modifiers.Add(Area);
	}
}

void UDreamCityNavigationComponent::CalcAndCacheBounds() const
{
	Bounds = FBox(ForceInit);
	if (const UDreamCityData* Data = SourceCity())
	{
		for (const FDreamCitySurfaceMesh& Surface : Data->Surfaces)
		{
			if (Surface.Kind == EDreamCitySurfaceKind::Carriageway || Surface.Kind == EDreamCitySurfaceKind::BusLane || Surface.Kind == EDreamCitySurfaceKind::BikeLane || Surface.Kind == EDreamCitySurfaceKind::ColourPaving || Surface.Kind == EDreamCitySurfaceKind::Crossing)
			{
				for (const FVector3f& Position : Surface.Positions)
				{
					Bounds += FVector(Position);
				}
			}
		}
	}
	if (Bounds.IsValid)
	{
		Bounds = Bounds.ExpandBy(FVector(0.0, 0.0, Reach));
	}
	bBoundsInitialized = true;
}

void UDreamCityNavigationComponent::Refresh()
{
	bBoundsInitialized = false;
	RefreshNavigationModifiers();
}
