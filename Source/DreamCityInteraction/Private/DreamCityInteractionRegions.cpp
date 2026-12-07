// Copyright DreamMoon. All Rights Reserved.

// A world's regions opening and shutting (DreamCity::Regions), as its interaction keeps them: its doors asked of again, the
// ways out of its shut regions' lots that face an open one and that nothing of the city closes stopped up with boxes the
// player and a game's characters do not get through.

#include "DreamCityBlockedOpenings.h"

#include "Components/BoxComponent.h"
#include "DreamCityData.h"
#include "DreamCityInteraction.h"
#include "DreamCityInteractionSubsystem.h"
#include "DreamCityLot.h"
#include "DreamCityRegionState.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"

namespace DreamCityInteractionRegionsPrivate
{
	/** How high an opening is stopped up, cm; how deep its box is, out of it; and how wide where nothing says, cm. */
	constexpr double OpeningHeight = 250.0;
	constexpr double BoxDepth = 30.0;
	constexpr double DefaultWidth = 150.0;

	/** How near a door's own way through stands to a door point for the door to be its, cm. */
	constexpr double DoorsPoint = 150.0;
}

void UDreamCityInteractionSubsystem::RegionsChanged()
{
	DoorRulesChanged(nullptr);
	StopUpOpenings();
	if (const UWorld* World = GetWorld())
	{
		DreamCity::Interaction::OnBlockedOpeningsChanged().Broadcast(*World);
	}
}

void UDreamCityInteractionSubsystem::StopUpOpenings()
{
	using namespace DreamCityInteractionRegionsPrivate;
	using namespace DreamCity::Interaction::ItemFlags;
	BlockedOpenings.Reset();
	OpeningCities.Reset();
	UWorld* World = GetWorld();
	if (World && DreamCity::Regions::StateOf(*World))
	{
		// The cities of the world: those it was told of and those it draws.
		TSet<const UDreamCityData*> Known;
		for (const TPair<int32, FCitySource>& Each : Cities)
		{
			if (const UDreamCityData* City = Each.Value.City.Get())
			{
				Known.Add(City);
			}
		}
		for (const TPair<FDrawnKey, FDrawnCell>& Each : DrawnCells)
		{
			if (const UDreamCityData* City = Each.Value.City.Get())
			{
				Known.Add(City);
			}
		}
		for (const UDreamCityData* City : Known)
		{
			OpeningCities.Add(TObjectKey<UDreamCityData>(City));
			// Its lots shut that face a region open.
			TMap<FDreamCityId, const FDreamCityLot*> Shut;
			for (const FDreamCityLot& Lot : City->Lots)
			{
				if (!Lot.Region.IsNone() && !DreamCity::Regions::IsOpen(*World, Lot.Region)
					&& Lot.FacesRegions.ContainsByPredicate([World](const FName Faced) { return !Faced.IsNone() && DreamCity::Regions::IsOpen(*World, Faced); }))
				{
					Shut.Add(Lot.Id, &Lot);
				}
			}
			if (Shut.IsEmpty())
			{
				continue;
			}
			// Its doors there, each where its way through is: one that swings or slides closes the way itself; one walked
			// through (Pass) closes nothing, but says how wide it is.
			struct FDoorHere
			{
				FVector At;
				bool bCloses = false;
				double Width = 0.0;
			};
			TMap<FDreamCityId, TArray<FDoorHere>> DoorsOf;
			const FDreamCityInteractionItems& Items = City->Interaction.Items;
			for (int32 Item = 0; Item < Items.Num(); ++Item)
			{
				if (!(Items.Flags[Item] & Door) || !Shut.Contains(Items.Owners[Item]))
				{
					continue;
				}
				TArray<FDreamCitySpot> Spots;
				DreamCity::Interaction::SpotsOf(City->Interaction, Item, Spots);
				const FDreamCityInteractionTemplate& Kind = City->Interaction.Templates[Items.Templates[Item]];
				const FVector At = Spots.IsEmpty() ? FVector(Items.Locations[Item]) : Spots[0].Transform.GetLocation();
				const double Width = Kind.Box.IsValid ? Kind.Box.GetSize().X * FMath::Abs(Items.Scales[Item].X) : DefaultWidth;
				DoorsOf.FindOrAdd(Items.Owners[Item]).Add({ At, Kind.Interaction.Door.Kind != EDreamCityDoorOpening::Pass, Width });
			}
			for (const FDreamCityPoint& Point : City->Points)
			{
				if (!(Point.HasTag(DreamCity::PointTags::Door) || Point.HasTag(DreamCity::PointTags::Entry)) || !Shut.Contains(Point.Lot))
				{
					continue;
				}
				const TArray<FDoorHere>* Here = DoorsOf.Find(Point.Lot);
				const FDoorHere* Its = nullptr;
				for (int32 Index = 0; Here && Index < Here->Num(); ++Index)
				{
					const double Off = FVector::Dist2D((*Here)[Index].At, Point.Location);
					if (Off < DoorsPoint && (!Its || Off < FVector::Dist2D(Its->At, Point.Location)))
					{
						Its = &(*Here)[Index];
					}
				}
				if (Its && Its->bCloses)
				{
					continue;
				}
				FDreamCityBlockedOpening& Opening = BlockedOpenings.AddDefaulted_GetRef();
				Opening.City = City;
				Opening.Lot = Point.Lot;
				Opening.Point = Point.Id;
				Opening.Location = Point.Location;
				Opening.Facing = FVector(Point.Forward.X, Point.Forward.Y, 0.0).GetSafeNormal(UE_SMALL_NUMBER, FVector::ForwardVector);
				Opening.Width = Its ? Its->Width : FMath::Max(Point.Size.X, DefaultWidth);
				Opening.Height = OpeningHeight;
			}
		}
	}
	MakeOpeningBoxes();
}

void UDreamCityInteractionSubsystem::MakeOpeningBoxes()
{
	using namespace DreamCityInteractionRegionsPrivate;
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	if (!OpeningsHolder.IsValid() && !BlockedOpenings.IsEmpty())
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		Params.Name = MakeUniqueObjectName(World, AActor::StaticClass(), TEXT("DreamCityStoppedOpenings"));
		AActor* Holder = World->SpawnActor<AActor>(Params);
		if (!Holder)
		{
			return;
		}
		USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"), RF_Transient);
		Holder->SetRootComponent(Root);
		Root->RegisterComponent();
		OpeningsHolder = Holder;
	}
	AActor* Holder = OpeningsHolder.Get();
	if (!Holder)
	{
		return;
	}
	// One box an opening, as many kept as were made, those over put away.
	for (int32 Index = 0; Index < FMath::Max(BlockedOpenings.Num(), OpeningBoxes.Num()); ++Index)
	{
		if (!OpeningBoxes.IsValidIndex(Index))
		{
			UBoxComponent* Box = NewObject<UBoxComponent>(Holder, NAME_None, RF_Transient);
			Box->SetMobility(EComponentMobility::Movable);
			Box->SetCanEverAffectNavigation(false);
			Box->SetGenerateOverlapEvents(false);
			Box->SetHiddenInGame(true);
			Box->SetCollisionObjectType(ECC_WorldStatic);
			Box->SetCollisionResponseToAllChannels(ECR_Ignore);
			Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
			Box->SetupAttachment(Holder->GetRootComponent());
			Box->RegisterComponent();
			OpeningBoxes.Add(Box);
		}
		UBoxComponent* Box = OpeningBoxes[Index].Get();
		if (!Box)
		{
			continue;
		}
		if (!BlockedOpenings.IsValidIndex(Index))
		{
			Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			continue;
		}
		const FDreamCityBlockedOpening& Opening = BlockedOpenings[Index];
		Box->SetBoxExtent(FVector(BoxDepth * 0.5, Opening.Width * 0.5, Opening.Height * 0.5), false);
		Box->SetWorldLocationAndRotation(Opening.Location + Opening.Facing * (BoxDepth * 0.5) + FVector(0.0, 0.0, Opening.Height * 0.5), Opening.Facing.Rotation());
		Box->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	}
}

namespace DreamCity::Interaction
{
	void ForEachBlockedOpening(const UWorld& World, const TFunctionRef<void(const FDreamCityBlockedOpening& Opening)> Each)
	{
		check(IsInGameThread());
		if (const UDreamCityInteractionSubsystem* Interaction = World.GetSubsystem<UDreamCityInteractionSubsystem>())
		{
			for (const FDreamCityBlockedOpening& Opening : Interaction->GetBlockedOpenings())
			{
				Each(Opening);
			}
		}
	}

	TMulticastDelegate<void(const UWorld&)>& OnBlockedOpeningsChanged()
	{
		static TMulticastDelegate<void(const UWorld&)> Listeners;
		return Listeners;
	}
}
